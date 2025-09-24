/** @file

  Numa Information Library

  Note: NVIDIA GPUs have special hardware/connections and so they and their memories are treated as special cases
  vs general PCIE devices.

  SPDX-FileCopyrightText: Copyright (c) 2024-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <PiDxe.h>

#include <Library/BaseMemoryLib.h>
#include <Library/FloorSweepingLib.h>
#include <Library/HobLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MpCoreInfoLib.h>
#include <Library/NumaInfoLib.h>
#include <Library/NVIDIADebugLib.h>
#include <Library/PcdLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/ProtocolHelperLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/UefiBootServicesTableLib.h>

#include <Protocol/CxlEntityProtocol.h>
#include <Protocol/CxlMemoryRegion.h>
#include <Protocol/PciIo.h>
#include <Protocol/PciRootBridgeConfigurationIo.h>

#include <IndustryStandard/Acpi.h>

#include <TH500/TH500Definitions.h>
#include <T410/T410Definitions.h>

// JDS TODO - remove this once development is done
#ifdef DEBUG_INFO
  #undef DEBUG_INFO
#define DEBUG_INFO  DEBUG_ERROR
#endif

#define UNSUPPORTED_CXL_NUMA_DOMAIN_START    MAX_UINT32
#define UNSUPPORTED_HV_EGM_PXM_DOMAIN_START  MAX_UINT32

#define PCI_BDF_NUMBER(Bus, Device, Function)  SwapBytes16 ((Bus) << 8 | (Device) << 3 | (Function))

#include "NumaTransferInfo.h"

// Encode the raw latency/bandwidth value as a UINT16 number in the base units.
// If base is 0, return unreachable (ACPI 6.6 Table 5.180 requires Entry Base Unit non-zero).
// If the value is unreachable, then the value is set to UNREACHABLE_LATENCY_BANDWIDTH_BASED.
// If the calculation would overflow a UINT16, then the value is set to (UNREACHABLE_LATENCY_BANDWIDTH_BASED - 1).
// A reachable value is clamped to a minimum of 1 base unit so it never encodes as 0x0000. ACPI 6.6
// Table 5.180 leaves 0x0000 undefined for HMAT SLLBI matrix entries (valid: 1-0xFFFE, 0xFFFF =
// unreachable); without the clamp a small raw value (e.g. a 1 MB/s placeholder) integer-divides to 0
// and produces an illegal 0x0000 entry.

#define GET_LATENCY_BANDWIDTH_IN_BASE(Value, BaseUnit) \
  ((Value) == UNREACHABLE_LATENCY_BANDWIDTH_RAW)? \
    UNREACHABLE_LATENCY_BANDWIDTH_BASED : \
    ((BaseUnit) == 0)? \
      UNREACHABLE_LATENCY_BANDWIDTH_BASED : \
    (UINT16)MIN(MAX((Value) / (BaseUnit), 1), UNREACHABLE_LATENCY_BANDWIDTH_BASED - 1)

// Increment the value by the increment, but cap it at the cap. Do nothing if over the cap already.
#define CAPPED_INCREMENT(Value, Increment, Cap) \
  do { \
    if ((Value) <= (Cap) - (Increment)) { \
      (Value) += (Increment); \
    } else if ((Value) < (Cap)) { \
      (Value) = (Cap); \
    } \
  } while (0)

#define LACENCY_PCD_BASE    1000
#define BANDWIDTH_PCD_BASE  1000
#define DISTANCE_PCD_BASE   1

// The actual table values will be copied into this one
NUMA_TRANSFER_INFO  mNumaTransferInfoTable[INITIATOR_MAX][TARGET_MAX][LOCALITY_MAX];

typedef struct {
  UINT32    HvEgmDomainStart;
  UINT32    CxlDomainStart;
} NUMA_INFO_DOMAIN_START;

NUMA_INFO_DOMAIN_START  mT24xDomainStartInfo = {
  .HvEgmDomainStart = TH500_HV_EGM_PXM_DOMAIN_START,
  .CxlDomainStart   = UNSUPPORTED_CXL_NUMA_DOMAIN_START
};

NUMA_INFO_DOMAIN_START  mT41xDomainStartInfo = {
  .HvEgmDomainStart = UNSUPPORTED_HV_EGM_PXM_DOMAIN_START,
  .CxlDomainStart   = T410_CXL_NUMA_DOMAIN_START
};

STATIC UINTN                  mNumberOfDomains = 0;
STATIC NUMA_INFO_DOMAIN_INFO  *mNumaInfo       = NULL;

/**
  Returns limits of the proximity domains

  @param[out]   MaxProximityDomain        Pointer to Maximum Numa domain number
  @param[out]   NumberOfInitiatorDomains  Pointer to Number of Initiator domains
  @param[out]   NumberOfTargetDomains     Pointer to Number of Target domains
  @param[out]   NumberOfGenericPorts      Pointer to Number of Generic ports

  @retval       EFI_SUCCESS     Limits returned successfully
  @retval       EFI_NOT_FOUND   Limits not found

**/
EFI_STATUS
EFIAPI
NumaInfoGetDomainLimits (
  OUT UINT32  *MaxProximityDomain,
  OUT UINT32  *NumberOfInitiatorDomains,
  OUT UINT32  *NumberOfTargetDomains,
  OUT UINT32  *NumberOfGenericPorts
  )
{
  if (mNumaInfo == NULL) {
    return EFI_NOT_FOUND;
  }

  *MaxProximityDomain       = 0;
  *NumberOfInitiatorDomains = 0;
  *NumberOfTargetDomains    = 0;
  *NumberOfGenericPorts     = 0;
  for (UINTN Index = 0; Index < mNumberOfDomains; Index++) {
    if (mNumaInfo[Index].ProximityDomain > *MaxProximityDomain) {
      *MaxProximityDomain = mNumaInfo[Index].ProximityDomain;
    }

    if (mNumaInfo[Index].InitiatorDomain) {
      (*NumberOfInitiatorDomains)++;
    }

    if (mNumaInfo[Index].TargetDomain) {
      (*NumberOfTargetDomains)++;
    }

    if (mNumaInfo[Index].IsPort) {
      (*NumberOfGenericPorts)++;
    }
  }

  return EFI_SUCCESS;
}

/**
  Returns the Numa info for a given domain

  @param[in]    ProximityDomain     Proximity domain number
  @param[out]   DomainInfo          Pointer to NUMA_INFO_DOMAIN_INFO structure

  @retval       EFI_SUCCESS     Info returned successfully
  @retval       EFI_NOT_FOUND   Domain not found

**/
EFI_STATUS
EFIAPI
NumaInfoGetDomainDetails (
  IN  UINT32                 ProximityDomain,
  OUT NUMA_INFO_DOMAIN_INFO  *DomainInfo
  )
{
  if (mNumaInfo == NULL) {
    return EFI_NOT_FOUND;
  }

  for (UINTN Index = 0; Index < mNumberOfDomains; Index++) {
    if (mNumaInfo[Index].ProximityDomain == ProximityDomain) {
      CopyMem (DomainInfo, &mNumaInfo[Index], sizeof (NUMA_INFO_DOMAIN_INFO));
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

/**
  Get type of transfer between two domains

  @param[in]    InitiatorInfo     Initiator domain info
  @param[in]    TargetInfo        Target domain info
  @param[out]   InitiatorType     Initiator type of the transfer
  @param[out]   TargetType        Target type of the transfer
  @param[out]   LocalityType      Locality type of the transfer

  @retval       EFI_SUCCESS     Locality type returned successfully
  @retval       EFI_UNSUPPORTED Locality type not supported
 */
STATIC
EFI_STATUS
EFIAPI
GetTransferType (
  IN  NUMA_INFO_DOMAIN_INFO  InitiatorInfo,
  IN  NUMA_INFO_DOMAIN_INFO  TargetInfo,
  OUT NUMA_INITIATOR_TYPE    *InitiatorType OPTIONAL,
  OUT NUMA_TARGET_TYPE       *TargetType OPTIONAL,
  OUT NUMA_LOCALITY_TYPE     *LocalityType OPTIONAL
  )
{
  NUMA_INITIATOR_TYPE  Initiator;
  NUMA_TARGET_TYPE     Target;
  NUMA_LOCALITY_TYPE   Locality;

  switch (InitiatorInfo.DeviceType) {
    case NUMA_INFO_TYPE_CPU:
      Initiator = INITIATOR_CPU;
      break;
    case NUMA_INFO_TYPE_GPU:
      Initiator = INITIATOR_GPU;
      break;
    case NUMA_INFO_TYPE_PCIE:
      Initiator = INITIATOR_PCIE;
      break;
    default:
      return EFI_UNSUPPORTED;
  }

  switch (TargetInfo.DeviceType) {
    case NUMA_INFO_TYPE_HV:
    case NUMA_INFO_TYPE_CPU:
      Target = TARGET_CPU;
      break;
    case NUMA_INFO_TYPE_GPU:
      Target = TARGET_GPU;
      break;
    case NUMA_INFO_TYPE_PCIE:
      Target = TARGET_PCIE;
      break;
    default:
      return EFI_UNSUPPORTED;
  }

  if (InitiatorInfo.SocketId == TargetInfo.SocketId) {
    // Local only if same sockt, same type, and same segment/bdf (if relevant)
    if (((Initiator == INITIATOR_CPU) && (Target == TARGET_CPU)) ||
        ((((Initiator == INITIATOR_GPU) && (Target == TARGET_GPU)) ||
          ((Initiator == INITIATOR_PCIE) && (Target == TARGET_PCIE))) &&
         (TargetInfo.DeviceHandle.Pci.PciSegment == InitiatorInfo.DeviceHandle.Pci.PciSegment) &&
         (TargetInfo.DeviceHandle.Pci.PciBdfNumber == InitiatorInfo.DeviceHandle.Pci.PciBdfNumber)))
    {
      Locality = LOCALITY_LOCAL;
    } else {
      Locality = LOCALITY_SAME_SOCKET;
    }
  } else {
    Locality = LOCALITY_REMOTE_SOCKET;
  }

  if (InitiatorType != NULL) {
    *InitiatorType = Initiator;
  }

  if (TargetType != NULL) {
    *TargetType = Target;
  }

  if (LocalityType != NULL) {
    *LocalityType = Locality;
  }

  return EFI_SUCCESS;
}

// Assigns proximity domains to regions that are either a leaf or the root of an interleave
// If this region is neither, recursively assign domains to its child regions
// Returns the number of memory regions that need proximity domains
STATIC
UINTN
AssignProximityDomainsInRegion (
  IN CXL_MEMORY_REGION  *CxlMemoryRegion,
  IN UINTN              *NextCxlProximityDomain
  )
{
  UINTN  ProximityDomainCount = 0;
  UINTN  RegionIndex;

  if ((CxlMemoryRegion == NULL) || (NextCxlProximityDomain == NULL) || (CxlMemoryRegion->ProximityDomainValid)) {
    return ProximityDomainCount;
  }

  // An interleaved region counts as one proximity domain
  // A region with no child regions counts as one proximity domain
  if ((CxlMemoryRegion->InterleaveWays > 1) || (CxlMemoryRegion->ChildRegionCount == 0)) {
    if ((CxlMemoryRegion->Attributes.Bits.HasType2Memory) && (CxlMemoryRegion->InterleaveWays == 1)) {
      // JDS TODO - Use the Generic Initiator's proximity domain for non-interleaved Type 2 memory regions
      ProximityDomainCount = 0;
    } else {
      if (!CxlMemoryRegion->ProximityDomainValid) {
        CxlMemoryRegion->ProximityDomainValid = TRUE;
        CxlMemoryRegion->ProximityDomain      = *NextCxlProximityDomain;
        (*NextCxlProximityDomain)++;
      }

      ProximityDomainCount = 1;
    }
  } else {
    for (RegionIndex = 0; RegionIndex < CxlMemoryRegion->ChildRegionCount; RegionIndex++) {
      ProximityDomainCount += AssignProximityDomainsInRegion (CxlMemoryRegion->ChildRegions[RegionIndex], NextCxlProximityDomain);
    }
  }

  return ProximityDomainCount;
}

// Assigns proximity domains to the memory regions of a CXL entity
// Returns the number of memory regions that need proximity domains
STATIC
UINTN
AssignProximityDomainsInEntity (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN UINTN                *NextCxlProximityDomain
  )
{
  EFI_STATUS         Status;
  UINTN              ProximityDomainCount = 0;
  UINTN              RegionIndex;
  CXL_MEMORY_REGION  *CxlMemoryRegion;

  if ((CxlEntityProtocol == NULL) || (NextCxlProximityDomain == NULL)) {
    return ProximityDomainCount;
  }

  for (RegionIndex = 0; RegionIndex < CxlEntityProtocol->MemoryRegionCount; RegionIndex++) {
    if (CxlEntityProtocol->MemoryRegionHandles[RegionIndex] == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Memory region handle[%u] is NULL for %s. Skipping memory region.\n", __FUNCTION__, RegionIndex, CxlEntityProtocol->Name));
      continue;
    }

    Status = gBS->HandleProtocol (CxlEntityProtocol->MemoryRegionHandles[RegionIndex], &gNVIDIACxlMemoryRegionProtocolGuid, (VOID **)&CxlMemoryRegion);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get CXL Memory Region Protocol - %r. Skipping memory region.\n", __FUNCTION__, Status));
      continue;
    }

    ProximityDomainCount += AssignProximityDomainsInRegion (CxlMemoryRegion, NextCxlProximityDomain);
  }

  DEBUG ((DEBUG_VERBOSE, "%a: ProximityDomainCount: %u for %s\n", __FUNCTION__, ProximityDomainCount, CxlEntityProtocol->Name));
  return ProximityDomainCount;
}

/**
  Returns the distance between two domains in the specified units.
  Latencies are in picoseconds, bandwidths are in MB/s, multiplied by the bases.
  If DistanceBases or Distances is NULL then only the normalized distance is valid.

  @param[in]    InitiatorDomain     Initiator domain number
  @param[in]    TargetDomain        Target domain number
  @param[out]   NormalizedDistance  Pointer to normalized distance
  @param[in]    DistanceBases       Distance bases to use when calculating distances
                                    (if any base is 0, then all distances are set to
                                    UNREACHABLE_LATENCY_BANDWIDTH_BASED, since a zero
                                    Entry Base Unit is invalid per ACPI 6.6 Table 5.180)
  @param[out]   Distances           Pointer to structure of distances
                                    in the specified units

  @retval       EFI_INVALID_PARAMETER   A distance base is 0
  @retval       EFI_NOT_READY           NumaInfoLib not initialized
  @retval       EFI_NOT_FOUND           Domain not found
  @retval       EFI_SUCCESS             Distance returned successfully

 */
EFI_STATUS
EFIAPI
NumaInfoGetDistances (
  IN  UINT32               InitiatorDomain,
  IN  UINT32               TargetDomain,
  OUT UINT8                *NormalizedDistance OPTIONAL,
  IN  NUMA_DISTANCE_BASES  *DistanceBases OPTIONAL,
  OUT NUMA_DISTANCES       *Distances OPTIONAL
  )
{
  EFI_STATUS             Status;
  NUMA_INFO_DOMAIN_INFO  InitiatorInfo;
  NUMA_INFO_DOMAIN_INFO  TargetInfo;
  UINT8                  LocalNormalizedDistance;
  UINT64                 LocalReadLatency;
  UINT64                 LocalWriteLatency;
  UINT64                 LocalReadBandwidth;
  UINT64                 LocalWriteBandwidth;
  BOOLEAN                Unreachable;
  NUMA_INITIATOR_TYPE    InitiatorType;
  NUMA_TARGET_TYPE       TargetType;
  NUMA_LOCALITY_TYPE     LocalityType;
  NUMA_TRANSFER_INFO     *TransferInfoTemplate;

  Unreachable = FALSE;
  do {
    if (mNumaInfo == NULL) {
      Unreachable = TRUE;
      Status      = EFI_NOT_READY;
      DEBUG ((DEBUG_ERROR, "%a: NumaInfoLib not initialized\n", __FUNCTION__));
      break;
    }

    if (EFI_ERROR (NumaInfoGetDomainDetails (InitiatorDomain, &InitiatorInfo))) {
      Unreachable = TRUE;
      Status      = EFI_NOT_FOUND;
      DEBUG ((DEBUG_VERBOSE, "%a: InitiatorDomain %u not found\n", __FUNCTION__, InitiatorDomain));
      break;
    }

    if (InitiatorInfo.InitiatorDomain == FALSE) {
      Unreachable = TRUE;
      Status      = EFI_NOT_FOUND;
      DEBUG ((DEBUG_VERBOSE, "%a: InitiatorDomain %u is not an initiator\n", __FUNCTION__, InitiatorDomain));
      break;
    }

    if (EFI_ERROR (NumaInfoGetDomainDetails (TargetDomain, &TargetInfo))) {
      Unreachable = TRUE;
      Status      = EFI_NOT_FOUND;
      DEBUG ((DEBUG_VERBOSE, "%a: TargetDomain %u not found\n", __FUNCTION__, TargetDomain));
      break;
    }

    if (TargetInfo.TargetDomain == FALSE) {
      Unreachable = TRUE;
      Status      = EFI_NOT_FOUND;
      DEBUG ((DEBUG_VERBOSE, "%a: TargetDomain %u is not a target\n", __FUNCTION__, TargetDomain));
      break;
    }

    Status = GetTransferType (InitiatorInfo, TargetInfo, &InitiatorType, &TargetType, &LocalityType);
    if (EFI_ERROR (Status)) {
      Unreachable = TRUE;
      DEBUG ((DEBUG_ERROR, "%a: Failed to get transfer type\n", __FUNCTION__));
      break;
    }
  } while (FALSE);

  if (Unreachable) {
    LocalReadBandwidth  = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    LocalWriteBandwidth = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    LocalReadLatency    = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    LocalWriteLatency   = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    if (InitiatorDomain == TargetDomain) {
      LocalNormalizedDistance = NORMALIZED_DISTANCE;
    } else {
      LocalNormalizedDistance = UNREACHABLE_DISTANCE;
    }
  } else {
    TransferInfoTemplate = &mNumaTransferInfoTable[InitiatorType][TargetType][LocalityType];

    LocalNormalizedDistance = TransferInfoTemplate->NormalizedDistance;
    LocalReadLatency        = TransferInfoTemplate->ReadLatency;
    LocalWriteLatency       = TransferInfoTemplate->WriteLatency;
    LocalReadBandwidth      = TransferInfoTemplate->ReadBandwidth;
    LocalWriteBandwidth     = TransferInfoTemplate->WriteBandwidth;

    // The template only contains distantces to/from PCIE ports, so add in the distance info between the port and the initiator/target
    if ((InitiatorType == INITIATOR_PCIE) || (TargetType == TARGET_PCIE)) {
      if (!InitiatorInfo.IsPort) {
        CAPPED_INCREMENT (LocalNormalizedDistance, NORMALIZED_DISTANCE, UNREACHABLE_DISTANCE - 1);
        // JDS TODO - add the CDAT info for the path between the port and the initiator
      }

      if (!TargetInfo.IsPort) {
        CAPPED_INCREMENT (LocalNormalizedDistance, NORMALIZED_DISTANCE, UNREACHABLE_DISTANCE - 1);
        // JDS TODO - add the CDAT info for the path between the port and the target
      }
    }

    // Increment the distance if the domains are different but the access is local
    if ((InitiatorDomain != TargetDomain) && (LocalNormalizedDistance == NORMALIZED_DISTANCE)) {
      LocalNormalizedDistance = NORMALIZED_DISTANCE + 1;
    }

    Status = EFI_SUCCESS;
  }

  if (NormalizedDistance != NULL) {
    *NormalizedDistance = LocalNormalizedDistance;
  }

  if ((DistanceBases != NULL) && (Distances != NULL)) {
    if ((DistanceBases->ReadLatencyBase == 0) ||
        (DistanceBases->WriteLatencyBase == 0) ||
        (DistanceBases->ReadBandwidthBase == 0) ||
        (DistanceBases->WriteBandwidthBase == 0))
    {
      DEBUG ((DEBUG_ERROR, "%a: zero HMAT Entry Base Unit\n", __FUNCTION__));
      Distances->ReadLatency    = UNREACHABLE_LATENCY_BANDWIDTH_BASED;
      Distances->WriteLatency   = UNREACHABLE_LATENCY_BANDWIDTH_BASED;
      Distances->ReadBandwidth  = UNREACHABLE_LATENCY_BANDWIDTH_BASED;
      Distances->WriteBandwidth = UNREACHABLE_LATENCY_BANDWIDTH_BASED;
      //
      // A zero base unit is invalid, but if the domains were already unreachable
      // (Status is EFI_NOT_FOUND/EFI_NOT_READY) preserve that root-cause status
      // rather than masking it with EFI_INVALID_PARAMETER.
      //
      return EFI_ERROR (Status) ? Status : EFI_INVALID_PARAMETER;
    }

    Distances->ReadLatency = GET_LATENCY_BANDWIDTH_IN_BASE (LocalReadLatency, DistanceBases->ReadLatencyBase);
    DEBUG ((DEBUG_VERBOSE, "%a: 0x%x to 0x%x, LocalReadLatency = %lu, Base = %lu, ReadLatency = %u\n", __FUNCTION__, InitiatorDomain, TargetDomain, LocalReadLatency, DistanceBases->ReadLatencyBase, Distances->ReadLatency));
    Distances->WriteLatency = GET_LATENCY_BANDWIDTH_IN_BASE (LocalWriteLatency, DistanceBases->WriteLatencyBase);
    DEBUG ((DEBUG_VERBOSE, "%a: 0x%x to 0x%x, LocalWriteLatency = %lu, Base = %lu, WriteLatency = %u\n", __FUNCTION__, InitiatorDomain, TargetDomain, LocalWriteLatency, DistanceBases->WriteLatencyBase, Distances->WriteLatency));
    Distances->ReadBandwidth = GET_LATENCY_BANDWIDTH_IN_BASE (LocalReadBandwidth, DistanceBases->ReadBandwidthBase);
    DEBUG ((DEBUG_VERBOSE, "%a: 0x%x to 0x%x, LocalReadBandwidth = %lu, Base = %lu, ReadBandwidth = %u\n", __FUNCTION__, InitiatorDomain, TargetDomain, LocalReadBandwidth, DistanceBases->ReadBandwidthBase, Distances->ReadBandwidth));
    Distances->WriteBandwidth = GET_LATENCY_BANDWIDTH_IN_BASE (LocalWriteBandwidth, DistanceBases->WriteBandwidthBase);
    DEBUG ((DEBUG_VERBOSE, "%a: 0x%x to 0x%x, LocalWriteBandwidth = %lu, Base = %lu, WriteBandwidth = %u\n", __FUNCTION__, InitiatorDomain, TargetDomain, LocalWriteBandwidth, DistanceBases->WriteBandwidthBase, Distances->WriteBandwidth));
  }

  return Status;
}

EFI_STATUS
EFIAPI
NumaInfoLibConstructor (
  VOID
  )
{
  EFI_STATUS                                        Status;
  UINTN                                             NumberOfSockets;
  UINTN                                             NumberOfGpus;
  UINTN                                             NumberOfGpuDomains;
  UINTN                                             NumberOfCxlGenericInitiators;
  UINTN                                             NumberOfCxlMemories; // Will NOT include GPU memories
  UINTN                                             NumberOfCxlGenericPorts;
  UINTN                                             GpuIndex;
  UINT32                                            SocketIndex;
  UINTN                                             NumaIndex;
  UINTN                                             DomainIndex;
  EFI_HANDLE                                        *GpuHandleBuffer = NULL;
  NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  *RootBridgeCfgIo;
  EFI_PCI_IO_PROTOCOL                               *PciIo;
  UINTN                                             SegmentNumber;
  UINTN                                             BusNumber;
  UINTN                                             DeviceNumber;
  UINTN                                             FunctionNumber;
  VOID                                              *Hob;
  TEGRA_PLATFORM_RESOURCE_INFO                      *PlatformResourceInfo;
  EFI_HANDLE                                        *CxlEntityHandles;
  UINTN                                             CxlEntityHandleCount;
  UINTN                                             CxlEntityIndex;
  CXL_ENTITY_PROTOCOL                               *CxlEntityProtocol;
  NUMA_INFO_DOMAIN_START                            *DomainStart;
  UINTN                                             ChipId                     = TegraGetChipID ();
  UINTN                                             NextCxlProximityDomain     = 0;
  EFI_HANDLE                                        *CxlMemoryRegionHandles    = NULL;
  UINTN                                             CxlMemoryRegionHandleCount = 0;
  UINTN                                             CxlMemoryRegionIndex;
  CXL_MEMORY_REGION                                 *CxlMemoryRegion;

  // JDS TODO - this should probably be moved into PlatformResourceLib
  switch (ChipId) {
    case TH500_CHIP_ID:
      DomainStart = &mT24xDomainStartInfo;
      break;

    case T410_CHIP_ID:
      DomainStart = &mT41xDomainStartInfo;
      break;

    default:
      DEBUG ((DEBUG_ERROR, "Unsupported Tegra Chip ID:  0x%x\n", ChipId));
      return EFI_UNSUPPORTED;
  }

  // Get platform resource info
  Hob = GetFirstGuidHob (&gNVIDIAPlatformResourceDataGuid);
  if ((Hob != NULL) &&
      (GET_GUID_HOB_DATA_SIZE (Hob) == sizeof (TEGRA_PLATFORM_RESOURCE_INFO)))
  {
    PlatformResourceInfo = (TEGRA_PLATFORM_RESOURCE_INFO *)GET_GUID_HOB_DATA (Hob);
  } else {
    DEBUG ((DEBUG_ERROR, "Failed to get PlatformResourceInfo\n"));
    return EFI_NOT_FOUND;
  }

  // Get all the Sockets
  NumberOfSockets = 0;
  MPCORE_FOR_EACH_ENABLED_SOCKET (SocketIndex) {
    NumberOfSockets++;
  }

  // Get all the GPUs
  NumberOfGpuDomains = 0;
  Status             = gBS->LocateHandleBuffer (
                              ByProtocol,
                              &gEfiNVIDIAGpuDSDAMLGenerationProtocolGuid,
                              NULL,
                              &NumberOfGpus,
                              &GpuHandleBuffer
                              );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to get GPU DSDAMLGeneration Protocol handles - %r\n", Status));
    NumberOfGpus = 0;
  }

  for (GpuIndex = 0; GpuIndex < NumberOfGpus; GpuIndex++) {
    RootBridgeCfgIo = NULL;
    Status          = ProtocolHelperGetParentProtocolFromHandle (
                        GpuHandleBuffer[GpuIndex],
                        &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid,
                        (VOID **)&RootBridgeCfgIo
                        );
    if (EFI_ERROR (Status) || (RootBridgeCfgIo == NULL)) {
      continue;
    }

    NumberOfGpuDomains += RootBridgeCfgIo->NumProximityDomains;
  }

  // Get all of the CXL entities and assign their proximity domain numbers
  NumberOfCxlGenericInitiators = 0; // This should be Type 2 entities
  NumberOfCxlMemories          = 0; // This should be Regions made from Type 3 entities
  NumberOfCxlGenericPorts      = 0; // This should be Host Bridges
  CxlEntityHandleCount         = 0;
  if (DomainStart->CxlDomainStart != UNSUPPORTED_CXL_NUMA_DOMAIN_START) {
    NextCxlProximityDomain = DomainStart->CxlDomainStart;
    Status                 = gBS->LocateHandleBuffer (
                                    ByProtocol,
                                    &gNVIDIACxlEntityProtocolGuid,
                                    NULL,
                                    &CxlEntityHandleCount,
                                    &CxlEntityHandles
                                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol handles - %r\n", __FUNCTION__, Status));
      CxlEntityHandleCount = 0;
    }

    for (CxlEntityIndex = 0; CxlEntityIndex < CxlEntityHandleCount; CxlEntityIndex++) {
      // Make sure this entity isn't already one of the GPUs
      for (GpuIndex = 0; GpuIndex < NumberOfGpus; GpuIndex++) {
        if (GpuHandleBuffer[GpuIndex] == CxlEntityHandles[CxlEntityIndex]) {
          DEBUG ((DEBUG_VERBOSE, "%a: Cxl Entity already in GPU list - skipping it\n", __FUNCTION__));
          CxlEntityHandles[CxlEntityIndex] = NULL;
          break;
        }
      }

      if (CxlEntityHandles[CxlEntityIndex] == NULL) {
        continue;
      }

      Status = gBS->HandleProtocol (
                      CxlEntityHandles[CxlEntityIndex],
                      &gNVIDIACxlEntityProtocolGuid,
                      (VOID **)&CxlEntityProtocol
                      );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol - %r\n", __FUNCTION__, Status));
        continue;
      }

      switch (CxlEntityProtocol->Type) {
        case CXL_HOST_BRIDGE:
          if (!CxlEntityProtocol->ProximityDomainValid) {
            CxlEntityProtocol->ProximityDomainValid = TRUE;
            CxlEntityProtocol->ProximityDomain      = NextCxlProximityDomain;
            NextCxlProximityDomain++;
          }

          NumberOfCxlGenericPorts++;

          // Handle all the memory regions associated with this host bridge
          NumberOfCxlMemories += AssignProximityDomainsInEntity (CxlEntityProtocol, &NextCxlProximityDomain);
          break;

        case CXL_ROOT_PORT:
          CxlEntityHandles[CxlEntityIndex] = NULL;
          break;

        case CXL_TYPE2_DEVICE:
          if (!CxlEntityProtocol->ProximityDomainValid) {
            CxlEntityProtocol->ProximityDomainValid = TRUE;
            CxlEntityProtocol->ProximityDomain      = NextCxlProximityDomain;
            NextCxlProximityDomain++;
          }

          NumberOfCxlGenericInitiators++;
          break;

        case CXL_TYPE3_DEVICE:
          // Type 3 devices only have memory, which we handle via memory regions rather than entities
          CxlEntityHandles[CxlEntityIndex] = NULL;
          break;

        default:
          DEBUG ((DEBUG_VERBOSE, "%a: Unknown Cxl Entity type - %d\n", __FUNCTION__, CxlEntityProtocol->Type));
          CxlEntityHandles[CxlEntityIndex] = NULL;
          break;
      }
    }
  }

  DEBUG ((DEBUG_INFO, "%a: CxlEntityCount = %u, NumberOfCxlGenericInitiators = %u, NumberOfCxlMemories = %u, NumberOfCxlGenericPorts = %u\n", __FUNCTION__, CxlEntityHandleCount, NumberOfCxlGenericInitiators, NumberOfCxlMemories, NumberOfCxlGenericPorts));

  mNumberOfDomains = NumberOfSockets + NumberOfGpuDomains + NumberOfCxlGenericInitiators + NumberOfCxlMemories + NumberOfCxlGenericPorts;
  if (PlatformResourceInfo->HypervisorMode) {
    mNumberOfDomains += NumberOfSockets;
  }

  mNumaInfo = AllocateZeroPool (sizeof (NUMA_INFO_DOMAIN_INFO) * mNumberOfDomains);
  if (mNumaInfo == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  // CPUs
  NumaIndex = 0;
  MPCORE_FOR_EACH_ENABLED_SOCKET (SocketIndex) {
    mNumaInfo[NumaIndex].ProximityDomain               = SocketIndex;
    mNumaInfo[NumaIndex].SocketId                      = SocketIndex;
    mNumaInfo[NumaIndex].DeviceType                    = NUMA_INFO_TYPE_CPU;
    mNumaInfo[NumaIndex].DeviceHandleType              = 0;
    mNumaInfo[NumaIndex].DeviceHandle.Pci.PciBdfNumber = 0;
    mNumaInfo[NumaIndex].DeviceHandle.Pci.PciSegment   = 0;
    mNumaInfo[NumaIndex].InitiatorDomain               = TRUE;
    mNumaInfo[NumaIndex].TargetDomain                  = TRUE;
    mNumaInfo[NumaIndex].IsPort                        = FALSE;
    mNumaInfo[NumaIndex].EfiHandle                     = NULL;
    NumaIndex++;
  }

  ASSERT (NumaIndex == NumberOfSockets);

  // HV EGMs
  if (PlatformResourceInfo->HypervisorMode && (DomainStart->HvEgmDomainStart != UNSUPPORTED_HV_EGM_PXM_DOMAIN_START)) {
    for (SocketIndex = 0; SocketIndex < PcdGet32 (PcdTegraMaxSockets); SocketIndex++) {
      if (IsSocketEnabled (SocketIndex)) {
        mNumaInfo[NumaIndex].ProximityDomain               = DomainStart->HvEgmDomainStart + SocketIndex;
        mNumaInfo[NumaIndex].SocketId                      = SocketIndex;
        mNumaInfo[NumaIndex].DeviceType                    = NUMA_INFO_TYPE_HV;
        mNumaInfo[NumaIndex].DeviceHandleType              = 0;
        mNumaInfo[NumaIndex].DeviceHandle.Pci.PciBdfNumber = 0;
        mNumaInfo[NumaIndex].DeviceHandle.Pci.PciSegment   = 0;
        mNumaInfo[NumaIndex].InitiatorDomain               = FALSE;
        mNumaInfo[NumaIndex].TargetDomain                  = TRUE;
        mNumaInfo[NumaIndex].IsPort                        = FALSE;
        mNumaInfo[NumaIndex].EfiHandle                     = NULL;
        NumaIndex++;
      }
    }

    ASSERT (NumaIndex == (2 * NumberOfSockets));
  }

  // GPUs
  for (GpuIndex = 0; GpuIndex < NumberOfGpus; GpuIndex++) {
    Status = gBS->HandleProtocol (
                    GpuHandleBuffer[GpuIndex],
                    &gEfiPciIoProtocolGuid,
                    (VOID **)&PciIo
                    );
    if (EFI_ERROR (Status)) {
      continue;
    }

    Status = PciIo->GetLocation (PciIo, &SegmentNumber, &BusNumber, &DeviceNumber, &FunctionNumber);
    if (EFI_ERROR (Status)) {
      continue;
    }

    RootBridgeCfgIo = NULL;
    Status          = ProtocolHelperGetParentProtocolFromHandle (
                        GpuHandleBuffer[GpuIndex],
                        &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid,
                        (VOID **)&RootBridgeCfgIo
                        );
    if (EFI_ERROR (Status) || (RootBridgeCfgIo == NULL)) {
      continue;
    }

    for (DomainIndex = 0; DomainIndex < RootBridgeCfgIo->NumProximityDomains; DomainIndex++) {
      mNumaInfo[NumaIndex].ProximityDomain               = RootBridgeCfgIo->ProximityDomainStart + DomainIndex;
      mNumaInfo[NumaIndex].SocketId                      = RootBridgeCfgIo->SocketID;
      mNumaInfo[NumaIndex].DeviceType                    = NUMA_INFO_TYPE_GPU;
      mNumaInfo[NumaIndex].DeviceHandleType              = EFI_ACPI_6_6_PCI_DEVICE_HANDLE;
      mNumaInfo[NumaIndex].DeviceHandle.Pci.PciBdfNumber = PCI_BDF_NUMBER (BusNumber, DeviceNumber, FunctionNumber);
      mNumaInfo[NumaIndex].DeviceHandle.Pci.PciSegment   = SegmentNumber;
      mNumaInfo[NumaIndex].InitiatorDomain               = TRUE;
      mNumaInfo[NumaIndex].TargetDomain                  = TRUE;
      mNumaInfo[NumaIndex].IsPort                        = FALSE;
      mNumaInfo[NumaIndex].EfiHandle                     = GpuHandleBuffer[GpuIndex];
      NumaIndex++;
    }
  }

  // CXL entities
  if (NumberOfCxlGenericInitiators + NumberOfCxlMemories + NumberOfCxlGenericPorts > 0) {
    // Create Generic Port and Generic Initiator entries for CXL entities
    for (CxlEntityIndex = 0; CxlEntityIndex < CxlEntityHandleCount; CxlEntityIndex++) {
      if (CxlEntityHandles[CxlEntityIndex] == NULL) {
        continue;
      }

      Status = gBS->HandleProtocol (
                      CxlEntityHandles[CxlEntityIndex],
                      &gNVIDIACxlEntityProtocolGuid,
                      (VOID **)&CxlEntityProtocol
                      );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol - %r\n", __FUNCTION__, Status));
        continue;
      }

      switch (CxlEntityProtocol->Type) {
        case CXL_HOST_BRIDGE:
          // Generic Port
          mNumaInfo[NumaIndex].InitiatorDomain = TRUE;
          mNumaInfo[NumaIndex].TargetDomain    = TRUE;
          mNumaInfo[NumaIndex].IsPort          = TRUE;
          break;

        case CXL_TYPE2_DEVICE:
          // Generic Initiator
          mNumaInfo[NumaIndex].InitiatorDomain = TRUE;
          mNumaInfo[NumaIndex].TargetDomain    = TRUE;
          mNumaInfo[NumaIndex].IsPort          = FALSE;
          break;

        default:
          continue;
          break;
      }

      NV_ASSERT_RETURN (CxlEntityProtocol->ProximityDomainValid, continue, "CxlEntityProtocol %s has an invalid ProximityDomainValid\n", CxlEntityProtocol->Name);
      NV_ASSERT_RETURN (CxlEntityProtocol->ProximityDomain >= DomainStart->CxlDomainStart, continue, "CxlEntityProtocol %s has an invalid ProximityDomain 0x%x, must be at least 0x%x\n", CxlEntityProtocol->ProximityDomain, DomainStart->CxlDomainStart);
      mNumaInfo[NumaIndex].ProximityDomain = CxlEntityProtocol->ProximityDomain;

      mNumaInfo[NumaIndex].SocketId                      = CxlEntityProtocol->Socket;
      mNumaInfo[NumaIndex].DeviceType                    = NUMA_INFO_TYPE_PCIE;
      mNumaInfo[NumaIndex].DeviceHandleType              = EFI_ACPI_6_6_PCI_DEVICE_HANDLE;
      mNumaInfo[NumaIndex].DeviceHandle.Pci.PciBdfNumber = PCI_BDF_NUMBER (CxlEntityProtocol->Bus, CxlEntityProtocol->Device, CxlEntityProtocol->Function);
      mNumaInfo[NumaIndex].DeviceHandle.Pci.PciSegment   = CxlEntityProtocol->Segment;
      mNumaInfo[NumaIndex].EfiHandle                     = CxlEntityHandles[CxlEntityIndex];
      NumaIndex++;
    }

    // Create Memory domains for the CXL memory regions that have a valid proximity domain
    Status = gBS->LocateHandleBuffer (
                    ByProtocol,
                    &gNVIDIACxlMemoryRegionProtocolGuid,
                    NULL,
                    &CxlMemoryRegionHandleCount,
                    &CxlMemoryRegionHandles
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Memory Region Protocol handles - %r\n", __FUNCTION__, Status));
      CxlMemoryRegionHandleCount = 0;
    }

    for (CxlMemoryRegionIndex = 0; CxlMemoryRegionIndex < CxlMemoryRegionHandleCount; CxlMemoryRegionIndex++) {
      Status = gBS->HandleProtocol (CxlMemoryRegionHandles[CxlMemoryRegionIndex], &gNVIDIACxlMemoryRegionProtocolGuid, (VOID **)&CxlMemoryRegion);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to get CXL Memory Region Protocol - %r. Skipping memory region.\n", __FUNCTION__, Status));
        continue;
      }

      if (!CxlMemoryRegion->ProximityDomainValid) {
        continue;
      }

      // Get the associated Cxl Entity protocol
      CxlEntityProtocol = NULL;
      Status            = gBS->HandleProtocol (CxlMemoryRegion->AssociatedCxlEntityHandle, &gNVIDIACxlEntityProtocolGuid, (VOID **)&CxlEntityProtocol);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to get Associated Cxl Entity Protocol - %r. Skipping memory region.\n", __FUNCTION__, Status));
        // JDS TODO - do we need to go up levels to find an associated Cxl Entity protocol?
        continue;
      }

      DEBUG ((DEBUG_VERBOSE, "%a: Assigning proximity domain %u to memory region associated with %s\n", __FUNCTION__, CxlMemoryRegion->ProximityDomain, CxlEntityProtocol->Name));
      mNumaInfo[NumaIndex].InitiatorDomain               = FALSE;
      mNumaInfo[NumaIndex].TargetDomain                  = TRUE;
      mNumaInfo[NumaIndex].IsPort                        = FALSE;
      mNumaInfo[NumaIndex].ProximityDomain               = CxlMemoryRegion->ProximityDomain;
      mNumaInfo[NumaIndex].SocketId                      = CxlEntityProtocol->Socket;
      mNumaInfo[NumaIndex].DeviceType                    = NUMA_INFO_TYPE_PCIE;
      mNumaInfo[NumaIndex].DeviceHandleType              = EFI_ACPI_6_6_PCI_DEVICE_HANDLE;
      mNumaInfo[NumaIndex].DeviceHandle.Pci.PciBdfNumber = PCI_BDF_NUMBER (CxlEntityProtocol->Bus, CxlEntityProtocol->Device, CxlEntityProtocol->Function);
      mNumaInfo[NumaIndex].DeviceHandle.Pci.PciSegment   = CxlEntityProtocol->Segment;
      mNumaInfo[NumaIndex].EfiHandle                     = CxlMemoryRegionHandles[CxlMemoryRegionIndex];
      NumaIndex++;
    }
  }

  NV_ASSERT_RETURN (NumaIndex == mNumberOfDomains, return EFI_DEVICE_ERROR, "NumaIndex: %u, mNumberOfDomains: %u\n", NumaIndex, mNumberOfDomains);
  for (DomainIndex = 0; DomainIndex < mNumberOfDomains; DomainIndex++) {
    DEBUG ((
      DEBUG_INFO,
      "ProximityDomain: %u, SocketId: %u, DeviceType: %d, DeviceHandleType: %u, PciSegment: %u, PciBdfNumber: %u\n",
      mNumaInfo[DomainIndex].ProximityDomain,
      mNumaInfo[DomainIndex].SocketId,
      mNumaInfo[DomainIndex].DeviceType,
      mNumaInfo[DomainIndex].DeviceHandleType,
      mNumaInfo[DomainIndex].DeviceHandle.Pci.PciSegment,
      mNumaInfo[DomainIndex].DeviceHandle.Pci.PciBdfNumber
      ));
    DEBUG ((
      DEBUG_INFO,
      "InitiatorDomain: %u, TargetDomain: %u, IsPort: %u, EfiHandle: 0x%x\n",
      mNumaInfo[DomainIndex].InitiatorDomain,
      mNumaInfo[DomainIndex].TargetDomain,
      mNumaInfo[DomainIndex].IsPort,
      mNumaInfo[DomainIndex].EfiHandle
      ));
  }

  // Read the memory transfer latency and bandwidth from DTB
  if (FALSE) {
    // JDS TODO: Check DTB for a complete NumaTransferInfoTable and copy it to mNumaTransferInfoTable
  } else {
    // Fall back to Template + PCDs
    NUMA_TRANSFER_INFO (*TransferInfoTemplate)[TARGET_MAX][LOCALITY_MAX] = NULL;
    TEGRA_PLATFORM_TYPE  PlatformType = TegraGetPlatform ();

    // Select the template based on the platform type
    if (PlatformType == TEGRA_PLATFORM_VDK) {
      TransferInfoTemplate = mSimTransferInfoTemplate;
    }

    if (TransferInfoTemplate == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Unable to determine an appropriate NUMA template to use. Using mSimTransferInfoTemplate\n", __FUNCTION__));
      TransferInfoTemplate = mSimTransferInfoTemplate;
    }

    CopyMem (mNumaTransferInfoTable, TransferInfoTemplate, sizeof (mNumaTransferInfoTable));

    #define UPDATE_TEMPLATE(INIT, TAR, LOC, FIELD, PCD, MULTIPLIER) \
  do { \
    UINT64 Value = PcdGet32 (PCD) * MULTIPLIER; \
    if (Value != 0) { \
      mNumaTransferInfoTable[INITIATOR_##INIT][TARGET_##TAR][LOCALITY_##LOC].FIELD = Value; \
    } \
  } while (FALSE)

    // CPU initiator
    UPDATE_TEMPLATE (CPU, CPU, LOCAL, ReadLatency, PcdCpuToLocalCpuReadLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (CPU, CPU, LOCAL, WriteLatency, PcdCpuToLocalCpuWriteLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (CPU, CPU, LOCAL, ReadBandwidth, PcdCpuToLocalCpuAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (CPU, CPU, LOCAL, WriteBandwidth, PcdCpuToLocalCpuAccessBandwidth, BANDWIDTH_PCD_BASE);
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_CPU][LOCALITY_LOCAL].NormalizedDistance = NORMALIZED_DISTANCE;

    // All CPU memory is local rather than same socket to its CPU
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_CPU][LOCALITY_SAME_SOCKET].ReadLatency        = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_CPU][LOCALITY_SAME_SOCKET].WriteLatency       = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_CPU][LOCALITY_SAME_SOCKET].ReadBandwidth      = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_CPU][LOCALITY_SAME_SOCKET].WriteBandwidth     = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_CPU][LOCALITY_SAME_SOCKET].NormalizedDistance = UNREACHABLE_DISTANCE;

    UPDATE_TEMPLATE (CPU, CPU, REMOTE_SOCKET, ReadLatency, PcdCpuToRemoteCpuReadLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (CPU, CPU, REMOTE_SOCKET, WriteLatency, PcdCpuToRemoteCpuWriteLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (CPU, CPU, REMOTE_SOCKET, ReadBandwidth, PcdCpuToRemoteCpuAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (CPU, CPU, REMOTE_SOCKET, WriteBandwidth, PcdCpuToRemoteCpuAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (CPU, CPU, REMOTE_SOCKET, NormalizedDistance, PcdCpuToRemoteCpuDistance, DISTANCE_PCD_BASE);

    // All GPU memory is not local to the CPU
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_GPU][LOCALITY_LOCAL].ReadLatency        = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_GPU][LOCALITY_LOCAL].WriteLatency       = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_GPU][LOCALITY_LOCAL].ReadBandwidth      = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_GPU][LOCALITY_LOCAL].WriteBandwidth     = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_GPU][LOCALITY_LOCAL].NormalizedDistance = UNREACHABLE_DISTANCE;

    UPDATE_TEMPLATE (CPU, GPU, SAME_SOCKET, ReadLatency, PcdCpuToLocalHbmReadLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (CPU, GPU, SAME_SOCKET, WriteLatency, PcdCpuToLocalHbmWriteLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (CPU, GPU, SAME_SOCKET, ReadBandwidth, PcdCpuToLocalHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (CPU, GPU, SAME_SOCKET, WriteBandwidth, PcdCpuToLocalHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (CPU, GPU, SAME_SOCKET, NormalizedDistance, PcdCpuToLocalHbmDistance, DISTANCE_PCD_BASE);

    UPDATE_TEMPLATE (CPU, GPU, REMOTE_SOCKET, ReadLatency, PcdCpuToRemoteHbmReadLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (CPU, GPU, REMOTE_SOCKET, WriteLatency, PcdCpuToRemoteHbmWriteLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (CPU, GPU, REMOTE_SOCKET, ReadBandwidth, PcdCpuToRemoteHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (CPU, GPU, REMOTE_SOCKET, WriteBandwidth, PcdCpuToRemoteHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (CPU, GPU, REMOTE_SOCKET, NormalizedDistance, PcdCpuToRemoteHbmDistance, DISTANCE_PCD_BASE);

    // All PCIE memory is not local to the CPU
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_PCIE][LOCALITY_LOCAL].ReadLatency        = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_PCIE][LOCALITY_LOCAL].WriteLatency       = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_PCIE][LOCALITY_LOCAL].ReadBandwidth      = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_PCIE][LOCALITY_LOCAL].WriteBandwidth     = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_CPU][TARGET_PCIE][LOCALITY_LOCAL].NormalizedDistance = UNREACHABLE_DISTANCE;

    // GPU initiator
    // All CPU memory is not local to the GPU
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_CPU][LOCALITY_LOCAL].ReadLatency        = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_CPU][LOCALITY_LOCAL].WriteLatency       = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_CPU][LOCALITY_LOCAL].ReadBandwidth      = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_CPU][LOCALITY_LOCAL].WriteBandwidth     = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_CPU][LOCALITY_LOCAL].NormalizedDistance = UNREACHABLE_DISTANCE;

    UPDATE_TEMPLATE (GPU, CPU, SAME_SOCKET, ReadLatency, PcdGpuToLocalCpuReadLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, CPU, SAME_SOCKET, WriteLatency, PcdGpuToLocalCpuWriteLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, CPU, SAME_SOCKET, ReadBandwidth, PcdGpuToLocalCpuAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (GPU, CPU, SAME_SOCKET, WriteBandwidth, PcdGpuToLocalCpuAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (GPU, CPU, SAME_SOCKET, NormalizedDistance, PcdHbmToLocalCpuDistance, DISTANCE_PCD_BASE);

    UPDATE_TEMPLATE (GPU, CPU, REMOTE_SOCKET, ReadLatency, PcdGpuToRemoteCpuReadLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, CPU, REMOTE_SOCKET, WriteLatency, PcdGpuToRemoteCpuWriteLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, CPU, REMOTE_SOCKET, ReadBandwidth, PcdGpuToRemoteCpuAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (GPU, CPU, REMOTE_SOCKET, WriteBandwidth, PcdGpuToRemoteCpuAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (GPU, CPU, REMOTE_SOCKET, NormalizedDistance, PcdHbmToRemoteCpuDistance, DISTANCE_PCD_BASE);

    UPDATE_TEMPLATE (GPU, GPU, LOCAL, ReadLatency, PcdGpuToLocalHbmReadLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, LOCAL, WriteLatency, PcdGpuToLocalHbmWriteLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, LOCAL, ReadBandwidth, PcdGpuToLocalHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, LOCAL, WriteBandwidth, PcdGpuToLocalHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_GPU][LOCALITY_LOCAL].NormalizedDistance = NORMALIZED_DISTANCE;

    // TODO: Need to update the latency and bandwidth for GPU to remote GPU_MEMORY memory on socket
    UPDATE_TEMPLATE (GPU, GPU, SAME_SOCKET, ReadLatency, PcdGpuToRemoteHbmReadLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, SAME_SOCKET, WriteLatency, PcdGpuToRemoteHbmWriteLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, SAME_SOCKET, ReadBandwidth, PcdGpuToRemoteHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, SAME_SOCKET, WriteBandwidth, PcdGpuToRemoteHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, SAME_SOCKET, NormalizedDistance, PcdGpuToRemoteHbmDistance, DISTANCE_PCD_BASE);

    UPDATE_TEMPLATE (GPU, GPU, REMOTE_SOCKET, ReadLatency, PcdGpuToRemoteHbmReadLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, REMOTE_SOCKET, WriteLatency, PcdGpuToRemoteHbmWriteLatency, LACENCY_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, REMOTE_SOCKET, ReadBandwidth, PcdGpuToRemoteHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, REMOTE_SOCKET, WriteBandwidth, PcdGpuToRemoteHbmAccessBandwidth, BANDWIDTH_PCD_BASE);
    UPDATE_TEMPLATE (GPU, GPU, REMOTE_SOCKET, NormalizedDistance, PcdGpuToRemoteHbmDistance, DISTANCE_PCD_BASE);

    // All PCIE memory is not local to the GPU
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_PCIE][LOCALITY_LOCAL].ReadLatency        = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_PCIE][LOCALITY_LOCAL].WriteLatency       = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_PCIE][LOCALITY_LOCAL].ReadBandwidth      = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_PCIE][LOCALITY_LOCAL].WriteBandwidth     = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_GPU][TARGET_PCIE][LOCALITY_LOCAL].NormalizedDistance = UNREACHABLE_DISTANCE;

    // PCIE initiator
    // All CPU memory is not local to the PCIE
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_CPU][LOCALITY_LOCAL].ReadLatency        = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_CPU][LOCALITY_LOCAL].WriteLatency       = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_CPU][LOCALITY_LOCAL].ReadBandwidth      = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_CPU][LOCALITY_LOCAL].WriteBandwidth     = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_CPU][LOCALITY_LOCAL].NormalizedDistance = UNREACHABLE_DISTANCE;

    // All GPU memory is not local to the PCIE
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_GPU][LOCALITY_LOCAL].ReadLatency        = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_GPU][LOCALITY_LOCAL].WriteLatency       = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_GPU][LOCALITY_LOCAL].ReadBandwidth      = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_GPU][LOCALITY_LOCAL].WriteBandwidth     = UNREACHABLE_LATENCY_BANDWIDTH_RAW;
    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_GPU][LOCALITY_LOCAL].NormalizedDistance = UNREACHABLE_DISTANCE;

    mNumaTransferInfoTable[INITIATOR_PCIE][TARGET_PCIE][LOCALITY_LOCAL].NormalizedDistance = NORMALIZED_DISTANCE;

    // Check if we're simply using the template table, or if we modified it with real values
    if (CompareMem (mNumaTransferInfoTable, TransferInfoTemplate, sizeof (mNumaTransferInfoTable)) == 0) {
      DEBUG ((
        DEBUG_ERROR,
        "*****************************************************************\n"
        "%a: WARNING: Using unmodified template for Numa Information\n"
        "         This may cause unexpected results\n"
        "*****************************************************************\n",
        __FUNCTION__
        ));
    }
  }

  for (UINT32 InitiatorIndex = 0; InitiatorIndex < INITIATOR_MAX; InitiatorIndex++) {
    for (UINT32 TargetIndex = 0; TargetIndex < TARGET_MAX; TargetIndex++) {
      for (UINT32 LocalityIndex = 0; LocalityIndex < LOCALITY_MAX; LocalityIndex++) {
        if (mNumaTransferInfoTable[InitiatorIndex][TargetIndex][LocalityIndex].NormalizedDistance == UNREACHABLE_DISTANCE) {
          DEBUG ((
            DEBUG_INFO,
            "%a: mNumaTransferInfoTable[Init: %u][Tar: %u][Loc: %u] UNREACHABLE\n",
            __FUNCTION__,
            InitiatorIndex,
            TargetIndex,
            LocalityIndex
            ));
        } else {
          DEBUG ((
            DEBUG_INFO,
            "%a: mNumaTransferInfoTable[Init: %u][Tar: %u][Loc: %u] ReadLatency: %lu, WriteLatency: %lu, ReadBandwidth: %lu, WriteBandwidth: %lu, NormalizedDistance: %u\n",
            __FUNCTION__,
            InitiatorIndex,
            TargetIndex,
            LocalityIndex,
            mNumaTransferInfoTable[InitiatorIndex][TargetIndex][LocalityIndex].ReadLatency,
            mNumaTransferInfoTable[InitiatorIndex][TargetIndex][LocalityIndex].WriteLatency,
            mNumaTransferInfoTable[InitiatorIndex][TargetIndex][LocalityIndex].ReadBandwidth,
            mNumaTransferInfoTable[InitiatorIndex][TargetIndex][LocalityIndex].WriteBandwidth,
            mNumaTransferInfoTable[InitiatorIndex][TargetIndex][LocalityIndex].NormalizedDistance
            ));
        }
      }
    }
  }

  if (GpuHandleBuffer != NULL) {
    FreePool (GpuHandleBuffer);
  }

  return EFI_SUCCESS;
}
