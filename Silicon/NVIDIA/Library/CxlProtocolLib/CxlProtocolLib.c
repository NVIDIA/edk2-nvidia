/** @file

  Common routines for working with CXL Entity Protocol

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <IndustryStandard/Pci.h>
#include <IndustryStandard/Cxl.h>

#include <Base.h>
#include <PiDxe.h>
#include <Library/BaseMemoryLib.h>
#include <Library/CdatLib.h>
#include <Library/CxlLib.h>
#include <Library/CxlMemoryRegionLib.h>
#include <Library/CxlProtocolLib.h>
#include <Library/NVIDIADebugLib.h>
#include <Library/DoeLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcieLib.h>
#include <Library/PrintLib.h>
#include <Library/ProtocolHelperLib.h>
#include <Library/SortLib.h>
#include <Library/TimerLib.h>
#include <Library/UefiBootServicesTableLib.h>

#include <Protocol/CxlEntityProtocol.h>
#include <Protocol/CxlMemoryRegion.h>
#include <Protocol/PciRootBridgeConfigurationIo.h>
#include <Protocol/PciHostBridgeConfiguration.h>

// Support fake CDAT for Type 2 SCSIM
#include "HardcodedCdat.h"
#include <Library/TegraPlatformInfoLib.h>

/**
  Read the CDAT structure for the given device.

  @param[in] PciIo           Pointer to the PCI I/O protocol instance.
  @param[out] Cdat           Pointer to where to put the allocated CDAT structure.

  @retval EFI_SUCCESS            Successfully read the CDAT structure.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL.
  @retval EFI_INVALID_PARAMETER  Cdat is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibReadCdat (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT CDAT_HEADER         **Cdat
  )
{
  EFI_STATUS  Status;
  UINT32      Offset;
  UINT8       Version;
  UINT32      NextCap;

  if (PciIo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Cdat == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Cdat is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  NextCap = 0;
  Status  = EFI_SUCCESS;
  while (Status == EFI_SUCCESS) {
    Offset = NextCap;
    Status = PcieLibLocatePciExpressCapability (PciIo, PCI_EXPRESS_EXTENDED_CAPABILITY_DATA_OBJECT_EXCHANGE_ID, &Offset, &Version, &NextCap);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: PcieLibLocatePciCapability failed: %r\n", __FUNCTION__, Status));
      return Status;
    }

    if (Version < PCI_EXPRESS_EXTENDED_CAPABILITY_DATA_OBJECT_EXCHANGE_VERSION) {
      DEBUG ((DEBUG_ERROR, "%a: Skipping DOE capability with invalid version: %d. Need version %d or higher\n", __FUNCTION__, Version, PCI_EXPRESS_EXTENDED_CAPABILITY_DATA_OBJECT_EXCHANGE_VERSION));
      continue;
    }

    // Check if the DOE supports the Cdat protocol
    Status = DoeLibQueryProtocol (PciIo, Offset, PCIE_CXL_VENDOR_ID, DOE_DATA_OBJECT_TYPE_TABLE_ACCESS, DOE_DISCOVERY_VERSION_V2, NULL, NULL);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_INFO, "%a: DoeLibQueryProtocol failed: %r. Trying next DOE capability.\n", __FUNCTION__, Status));
      Status = EFI_SUCCESS; // Continue to the next DOE capability
      continue;
    }

    Status = DoeLibReadCdat (PciIo, Offset, Cdat);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: DoeLibReadCdat failed: %r. Trying next DOE capability.\n", __FUNCTION__, Status));
      Status = EFI_SUCCESS; // Continue to the next DOE capability
      continue;
    }

    break;
  }

  return Status;
}

/**
  Remove the connection between a child and parent CXL entity.

  @param[in] CxlChildEntity    The child CXL entity.

  @retval EFI_SUCCESS            Successfully removed the connection.
  @retval EFI_NOT_FOUND          The child entity is not connected to a parent.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibRemoveChildFromParent (
  IN  CXL_ENTITY_PROTOCOL  *CxlChildEntity
  )
{
  if ((CxlChildEntity->Parent != NULL) && (CxlChildEntity->Parent->Children != NULL)) {
    if (CxlChildEntity->Parent->Children[CxlChildEntity->ParentPortNumber] == CxlChildEntity) {
      CxlChildEntity->Parent->Children[CxlChildEntity->ParentPortNumber] = NULL;
      CxlChildEntity->Parent                                             = NULL;
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

/**
  Complete the connection between a child and parent CXL entity.
  Also populates the child's socket field based on the parent's.

  @param[in] CxlChildEntity    The child CXL entity.
  @param[in] CxlParentHandle   The handle of the child entity's parent.

  @retval EFI_SUCCESS            Successfully connected the child and parent entities.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibConnectChildToParent (
  IN  CXL_ENTITY_PROTOCOL  *CxlChildEntity,
  IN  EFI_HANDLE           CxlParentHandle
  )
{
  EFI_STATUS           Status;
  CXL_ENTITY_PROTOCOL  *CxlParentEntity;

  Status = gBS->HandleProtocol (
                  CxlParentHandle,
                  &gNVIDIACxlEntityProtocolGuid,
                  (VOID **)&CxlParentEntity
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol's parent - %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  // Make sure this is a valid topology
  switch (CxlChildEntity->Type) {
    case CXL_HOST_BRIDGE:
      DEBUG ((DEBUG_ERROR, "%a: CXL Host Bridge cannot have a parent\n", __FUNCTION__));
      Status = EFI_INVALID_PARAMETER;
      goto CleanupAndReturn;
      break;
    case CXL_ROOT_PORT:
      if (CxlParentEntity->Type != CXL_HOST_BRIDGE) {
        DEBUG ((DEBUG_ERROR, "%a: CXL Root Port must have a Host Bridge as a parent\n", __FUNCTION__));
        Status = EFI_INVALID_PARAMETER;
        goto CleanupAndReturn;
      }

      break;
    case CXL_UPSTREAM_PORT:
      if ((CxlParentEntity->Type != CXL_ROOT_PORT) && (CxlParentEntity->Type != CXL_DOWNSTREAM_PORT)) {
        DEBUG ((DEBUG_ERROR, "%a: CXL Upstream Port must have a Root Port or Downstream Port as a parent\n", __FUNCTION__));
        Status = EFI_INVALID_PARAMETER;
        goto CleanupAndReturn;
      }

      break;
    case CXL_DOWNSTREAM_PORT:
      if (CxlParentEntity->Type != CXL_UPSTREAM_PORT) {
        DEBUG ((DEBUG_ERROR, "%a: CXL Downstream Port must have an Upstream Port as a parent\n", __FUNCTION__));
        Status = EFI_INVALID_PARAMETER;
        goto CleanupAndReturn;
      }

      break;
    case CXL_TYPE1_DEVICE:
    case CXL_TYPE2_DEVICE:
    case CXL_TYPE3_DEVICE:
      if ((CxlParentEntity->Type != CXL_ROOT_PORT) && (CxlParentEntity->Type != CXL_DOWNSTREAM_PORT)) {
        DEBUG ((DEBUG_ERROR, "%a: CXL Device must have a Root Port or Downstream Port as a parent\n", __FUNCTION__));
        Status = EFI_INVALID_PARAMETER;
        goto CleanupAndReturn;
      }

      break;
    default:
      NV_ASSERT_RETURN (
        CxlChildEntity->Type < CXL_ENTITY_TYPE_MAX,
        { Status = EFI_INVALID_PARAMETER;
          goto CleanupAndReturn;
        },
        "%a: Invalid child entity type %d\n",
        __FUNCTION__,
        CxlChildEntity->Type
        );
      break;
  }

  ASSERT (CxlParentEntity->ChildCount <= CxlChildEntity->ParentPortNumber);
  // Add this child to the parent at the correct port number
  if (CxlParentEntity->ChildCount <= CxlChildEntity->ParentPortNumber) {
    Status = IncrementBufferSize ((VOID **)&CxlParentEntity->Children, &CxlParentEntity->ChildCount, sizeof (CXL_ENTITY_PROTOCOL *), CxlChildEntity->ParentPortNumber - CxlParentEntity->ChildCount + 1);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to increment Cxl Entity Protocol parent's child count - %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  } else if (CxlParentEntity->Children[CxlChildEntity->ParentPortNumber] != NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Cxl Entity Protocol parent already has a child at port %d\n", __FUNCTION__, CxlChildEntity->ParentPortNumber));
    Status = EFI_DEVICE_ERROR;
    goto CleanupAndReturn;
  }

  CxlParentEntity->Children[CxlChildEntity->ParentPortNumber] = CxlChildEntity;
  CxlChildEntity->Parent                                      = CxlParentEntity;
  CxlChildEntity->Socket                                      = CxlParentEntity->Socket;

CleanupAndReturn:
  return Status;
}

/**
  Compare two DSMAS structures by volatile & DPA.

  @param[in] Buffer1                  The pointer to first DSMAS structure.
  @param[in] Buffer2                  The pointer to second DSMAS structure.

  @retval 0                           Buffer1 equal to Buffer2.
  @return <0                          Buffer1 is less than Buffer2.
  @return >0                          Buffer1 is greater than Buffer2.
**/
STATIC
INTN
EFIAPI
CompareDsmasStructures (
  IN CONST VOID  *Buffer1,
  IN CONST VOID  *Buffer2
  )
{
  DSMAS_STRUCTURE  *DsmasStructure1 = ((CXL_MEMORY_DSMAS_INFO *)Buffer1)->Dsmas;
  DSMAS_STRUCTURE  *DsmasStructure2 = ((CXL_MEMORY_DSMAS_INFO *)Buffer2)->Dsmas;

  // Sort by volatile first
  if (DsmasStructure1->Flags.Bits.NonVolatile < DsmasStructure2->Flags.Bits.NonVolatile) {
    return -1;
  } else if (DsmasStructure1->Flags.Bits.NonVolatile > DsmasStructure2->Flags.Bits.NonVolatile) {
    return 1;
  }

  // Then sort by DPA
  if (DsmasStructure1->DpaBase < DsmasStructure2->DpaBase) {
    return -1;
  } else if (DsmasStructure1->DpaBase > DsmasStructure2->DpaBase) {
    return 1;
  }

  return 0;
}

EFI_STATUS
EFIAPI
IncrementBufferSize (
  IN OUT VOID    **Buffer,
  IN OUT UINT32  *EntryCount,
  IN UINTN       EntrySize,
  IN INTN        Increment
  )
{
  VOID  *NewBuffer;
  INTN  NewCount;

  // Check parameters
  if ((Buffer == NULL) || (EntryCount == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if ((*Buffer == NULL) && (*EntryCount != 0)) {
    return EFI_INVALID_PARAMETER;
  }

  if ((*Buffer != NULL) && (*EntryCount == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  // Create a new buffer if needed
  if (*Buffer == NULL) {
    DEBUG ((DEBUG_VERBOSE, "%a: Creating a new buffer with size %d\n", __FUNCTION__, EntrySize * Increment));
    if (Increment < 1) {
      return EFI_INVALID_PARAMETER;
    }

    *Buffer = AllocateZeroPool (EntrySize * Increment);
    DEBUG ((DEBUG_VERBOSE, "%a: Buffer is 0x%p\n", __FUNCTION__, *Buffer));
    if (*Buffer == NULL) {
      return EFI_OUT_OF_RESOURCES;
    }

    *EntryCount = Increment;
    DEBUG ((DEBUG_VERBOSE, "%a: EntryCount is %u\n", __FUNCTION__, *EntryCount));
    return EFI_SUCCESS;
  }

  NewCount = (INTN)(*EntryCount) + Increment;
  if (NewCount < 0) {
    return EFI_INVALID_PARAMETER;
  }

  if (NewCount == 0) {
    FreePool (*Buffer);
    *Buffer     = NULL;
    *EntryCount = 0;
    return EFI_SUCCESS;
  }

  // Reallocate the buffer
  NewBuffer = ReallocatePool (EntrySize * (*EntryCount), EntrySize * (UINTN)NewCount, *Buffer);
  if (NewBuffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  *Buffer     = NewBuffer;
  *EntryCount = (UINT32)NewCount;
  return EFI_SUCCESS;
}

/**
  Parse the RegisterLocator Blocks into an offset structure.

  @param[in] PciIo             Pci Io Protocol.
  @param[in] BlockCount        The number of blocks to parse.
  @param[in] Blocks            Pointer to Block array.
  @param[out] RegisterOffsets  The offset structure to populate.

  @retval EFI_SUCCESS            Successfully parsed the Register locator blocks.
  @retval EFI_INVALID_PARAMETER  PciIo or Blocks or RegisterOffsets is NULL or BlockCount is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibParseRegisterLocator (
  IN EFI_PCI_IO_PROTOCOL                        *PciIo,
  IN UINT32                                     BlockCount,
  IN CXL_DVSEC_REGISTER_LOCATOR_REGISTER_BLOCK  *Blocks,
  OUT CXL_REGISTER_OFFSETS                      *RegisterOffsets
  )
{
  EFI_STATUS                                 Status;
  UINT64                                     Bars[MAX (PCIE_MAX_TYPE0_BARS, PCIE_MAX_TYPE1_BARS)];
  UINT32                                     NumBars;
  UINT32                                     BlockIndex;
  CXL_DVSEC_REGISTER_LOCATOR_REGISTER_BLOCK  *Block;
  UINT64                                     *RegisterOffset;
  UINT32                                     *RegisterCount;

  if ((PciIo == NULL) || (BlockCount == 0) || (Blocks == NULL) || (RegisterOffsets == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  // Read the PCI header BARs
  NumBars = ARRAY_SIZE (Bars);
  Status  = PcieLibReadBars (PciIo, &NumBars, Bars, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to read PCI header BARs - %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Go through the blocks and parse the offsets
  for (BlockIndex = 0; BlockIndex < BlockCount; BlockIndex++) {
    Block = &Blocks[BlockIndex];

    if ((Block->OffsetLow.Bits.RegisterBir >= NumBars) || (Bars[Block->OffsetLow.Bits.RegisterBir] == PCIE_UNUSED_BAR)) {
      DEBUG ((DEBUG_ERROR, "%a: Block index %u (ID %u) points to invalid bar index %u. Skipping\n", __FUNCTION__, BlockIndex, Block->OffsetLow.Bits.RegisterBlockIdentifier, Block->OffsetLow.Bits.RegisterBir));
      continue;
    }

    DEBUG ((DEBUG_VERBOSE, "%a: Block index %u (ID %u) has BIR 0x%x\n", __FUNCTION__, BlockIndex, Block->OffsetLow.Bits.RegisterBlockIdentifier, Block->OffsetLow.Bits.RegisterBir));

    // Determine which offset this block is for
    switch (Block->OffsetLow.Bits.RegisterBlockIdentifier) {
      case CXL_REGISTER_BLOCK_ID_EMPTY:
        continue;

      case CXL_REGISTER_BLOCK_ID_COMPONENT:
        RegisterOffset = &RegisterOffsets->ComponentRegisters;
        break;

      case CXL_REGISTER_BLOCK_ID_BAR_VIRTUALIZATION_ACL:
        RegisterOffset = &RegisterOffsets->VirtualizationAclRegisters;
        break;

      case CXL_REGISTER_BLOCK_ID_DEVICE:
        RegisterOffset = &RegisterOffsets->DeviceRegisters;
        break;

      case CXL_REGISTER_BLOCK_ID_CPMU:
        RegisterCount = &RegisterOffsets->CpmuRegistersCount;
        Status        = IncrementBufferSize ((VOID **)&RegisterOffsets->CpmuRegisters, RegisterCount, sizeof (RegisterOffsets->CpmuRegisters[0]), 1);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to reallocate CPMU registers: %r. Skipping\n", __FUNCTION__, Status));
          continue;
        }

        RegisterOffset = &RegisterOffsets->CpmuRegisters[*RegisterCount - 1];
        break;

      case CXL_REGISTER_BLOCK_ID_CHMU:
        RegisterCount = &RegisterOffsets->ChmuRegistersCount;
        Status        = IncrementBufferSize ((VOID **)&RegisterOffsets->ChmuRegisters, RegisterCount, sizeof (RegisterOffsets->ChmuRegisters[0]), 1);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to reallocate CHMU registers: %r. Skipping\n", __FUNCTION__, Status));
          continue;
        }

        RegisterOffset = &RegisterOffsets->ChmuRegisters[*RegisterCount - 1];
        break;

      case CXL_REGISTER_BLOCK_ID_DESIGNATED_VENDOR_SPECIFIC:
        RegisterCount = &RegisterOffsets->DesignatedVendorSpecificRegistersCount;
        Status        = IncrementBufferSize ((VOID **)&RegisterOffsets->DesignatedVendorSpecificRegisters, RegisterCount, sizeof (RegisterOffsets->DesignatedVendorSpecificRegisters[0]), 1);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to reallocate Designated Vendor Specific registers: %r. Skipping\n", __FUNCTION__, Status));
          continue;
        }

        RegisterOffset = &RegisterOffsets->DesignatedVendorSpecificRegisters[*RegisterCount - 1];
        break;

      default:
        DEBUG ((DEBUG_ERROR, "%a: Unknown register block identifier %d will be skipped\n", __FUNCTION__, Block->OffsetLow.Bits.RegisterBlockIdentifier));
        continue;
    }

    // Set the offset to the registers
    *RegisterOffset = ((UINT64)Block->OffsetHigh.Uint32 << 32) +
                      ((UINT64)Block->OffsetLow.Bits.RegisterBlockOffsetLow << 16) +
                      Bars[Block->OffsetLow.Bits.RegisterBir];
    DEBUG ((
      DEBUG_VERBOSE,
      "%a: Block index %u (ID %u) has offset 0x%lx, resulting in address 0x%lx\n",
      __FUNCTION__,
      BlockIndex,
      Block->OffsetLow.Bits.RegisterBlockIdentifier,
      ((UINT64)Block->OffsetHigh.Uint32 << 32) +
      ((UINT64)Block->OffsetLow.Bits.RegisterBlockOffsetLow << 16),
      *RegisterOffset
      ));
  }

  return EFI_SUCCESS;
}

/**
  Gather the RegisterLocator offsets for the protocol.

  @param[in] CxlEntityProtocol  The protocol whose offsets to gather.
  @param[in] PciIo              The PCI I/O protocol.

  @retval EFI_SUCCESS            Successfully gathered the offsets.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol is NULL.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGatherRegisterOffsets (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN EFI_PCI_IO_PROTOCOL  *PciIo
  )
{
  EFI_STATUS                                 Status;
  UINT32                                     BlockCount;
  CXL_DVSEC_REGISTER_LOCATOR_REGISTER_BLOCK  *Blocks;

  // Get Register Locator block count
  Blocks = NULL;
  Status = CxlLibReadRegisterLocator (PciIo, CxlEntityProtocol->DvsecOffsets.RegisterLocator, &BlockCount, Blocks);
  if (EFI_ERROR (Status) && (Status != EFI_BUFFER_TOO_SMALL)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get Register Locator block count: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  // Get Register Locator blocks
  Blocks = AllocateZeroPool (BlockCount * sizeof (CXL_DVSEC_REGISTER_LOCATOR_REGISTER_BLOCK));
  if (Blocks == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate Register Locator blocks\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  Status = CxlLibReadRegisterLocator (PciIo, CxlEntityProtocol->DvsecOffsets.RegisterLocator, &BlockCount, Blocks);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to read Register Locator: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  // Populate the gathered offsets
  Status = CxlProtocolLibParseRegisterLocator (PciIo, BlockCount, Blocks, &CxlEntityProtocol->RegisterOffsets);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to parse Register Locator: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

CleanupAndReturn:
  if (Blocks != NULL) {
    FreePool (Blocks);
  }

  return Status;
}

EFI_STATUS
EFIAPI
CxlProtocolLibGatherCdat (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN EFI_PCI_IO_PROTOCOL  *PciIo
  )
{
  EFI_STATUS  Status;

  TEGRA_PLATFORM_TYPE  PlatformType;

  if (CxlEntityProtocol == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: CxlEntityProtocol is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (CxlEntityProtocol->Type == CXL_TYPE3_DEVICE) {
    Status = CxlProtocolLibReadCdat (PciIo, &CxlEntityProtocol->Cdat);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to read Type 3 CDAT: %r\n", __FUNCTION__, Status));
      return Status;
    }
  } else if (CxlEntityProtocol->Type == CXL_TYPE2_DEVICE) {
    PlatformType = TegraGetPlatform ();
    if (PlatformType == TEGRA_PLATFORM_VDK) {
      // SCSIM doesn't support trying to read Type2 CDAT so fake it out
      // Allocate a copy so we can safely free it later
      CxlEntityProtocol->Cdat = AllocateCopyPool (CdatType2.Header.Length, &CdatType2.Header);
      if (CxlEntityProtocol->Cdat == NULL) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to allocate CDAT copy\n", __FUNCTION__));
        return EFI_OUT_OF_RESOURCES;
      }

      // Only calculate the checksum if it's not already set, otherwise the calulation will be incorrect
      if (CxlEntityProtocol->Cdat->Checksum == 0) {
        CxlEntityProtocol->Cdat->Checksum = CalculateCheckSum8 ((UINT8 *)CxlEntityProtocol->Cdat, CxlEntityProtocol->Cdat->Length);
      }

      Status = EFI_SUCCESS;
    } else {
      Status = CxlProtocolLibReadCdat (PciIo, &CxlEntityProtocol->Cdat);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to read Type 2CDAT: %r\n", __FUNCTION__, Status));
        return Status;
      }
    }
  } else {
    return EFI_NOT_FOUND;
  }

  // Verify CDAT checksum
  if (CalculateSum8 ((UINT8 *)CxlEntityProtocol->Cdat, CxlEntityProtocol->Cdat->Length) != 0) {
    DEBUG ((DEBUG_ERROR, "%a: CDAT checksum is invalid\n", __FUNCTION__));
    Status = EFI_DEVICE_ERROR;
  }

  CdatLibDumpCdat (CxlEntityProtocol->Cdat, DEBUG_VERBOSE);

  return Status;
}

#define PCIE_CONFIG_POLL_INTERVAL_US  (1000 * 100)// 0.1 seconds, based on Cxl Memory Device SW guide "Figure 2-43 High-level Sequence: Media Ready"
#define US_TO_100NS(us)  ((us) * 10)
#define S_TO_100NS(s)    ((s) * 1000 * 1000 * 10)

/**
  Reads from the PCIE config space. Returns when either the
  polling exit criteria is satisfied or after a defined duration.

  This function provides a standard way to poll a PCI config location. A PCI config
  read operation is performed at the PCI config address specified by Address for
  the width specified by Width.
  The result of this PCI config read operation is stored in Result. This PCI config
  read operation is repeated until either a timeout of Delay 100 ns units has
  expired, or (Result & Mask) is equal to Value.

  @param[in] PciIo     A pointer to the EFI_PCI_IO_PROTOCOL.
  @param[in] Width     Signifies the width of the config read operations.
  @param[in] Address   The base address of the config read operations. The caller is
                       responsible for aligning Address if required.
  @param[in] Mask      Mask used for the polling criteria. Bytes above Width in
                       Mask are ignored. The bits in the bytes below Width
                       which are zero in Mask are ignored when polling the config
                       address.
  @param[in] Value     The comparison value used for the polling exit criteria.
  @param[in] Delay     The number of 100 ns units to poll. Note that timer
                       available may be of poorer granularity.
  @param[out] Result   Pointer to the last value read from the config location.

  @retval EFI_SUCCESS            The last data returned from the access matched
                                 the poll exit criteria.
  @retval EFI_INVALID_PARAMETER  Width is invalid.
  @retval EFI_INVALID_PARAMETER  Result is NULL.
  @retval EFI_TIMEOUT            Delay expired before a match occurred.
  @retval EFI_OUT_OF_RESOURCES   The request could not be completed due to a
                                 lack of resources.
**/
STATIC
EFI_STATUS
EFIAPI
PciIoPollConfig (
  IN  EFI_PCI_IO_PROTOCOL        *PciIo,
  IN  EFI_PCI_IO_PROTOCOL_WIDTH  Width,
  IN  UINT64                     Address,
  IN  UINT32                     Mask,
  IN  UINT32                     Value,
  IN  UINT64                     Delay,
  OUT UINT32                     *Result
  )
{
  EFI_STATUS  Status;
  UINT64      TotalDelay100ns = 0;

  //
  // No matter what, always do a single poll.
  //

  if (Result == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if ((UINT32)Width > EfiPciIoWidthUint32) {
    return EFI_INVALID_PARAMETER;
  }

  Status = PciIo->Pci.Read (PciIo, Width, Address, 1, Result);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if ((*Result & Mask) == Value) {
    return EFI_SUCCESS;
  }

  if (Delay == 0) {
    return EFI_SUCCESS;
  } else {
    while ((*Result & Mask) != Value) {
      MicroSecondDelay (PCIE_CONFIG_POLL_INTERVAL_US);
      TotalDelay100ns += US_TO_100NS (PCIE_CONFIG_POLL_INTERVAL_US);

      Status = PciIo->Pci.Read (PciIo, Width, Address, 1, Result);
      if (EFI_ERROR (Status)) {
        return Status;
      }

      if ((*Result & Mask) == Value) {
        return EFI_SUCCESS;
      }

      if (TotalDelay100ns >= Delay) {
        return EFI_TIMEOUT;
      }
    }
  }

  return EFI_TIMEOUT;
}

/**
  Gather the Memory Info for the protocol.

  @param[in] CxlEntityProtocol  The protocol whose memory info to gather.
  @param[in] PciIo              The PCI I/O protocol.

  @retval EFI_SUCCESS            Successfully gathered the memory info.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol is NULL.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGatherMemoryInfo (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN EFI_PCI_IO_PROTOCOL  *PciIo
  )
{
  EFI_STATUS                                        Status;
  CXL_MEMORY_RANGE_INFO                             *RangeInfo = NULL;
  UINT32                                            RangeInfoIndex;
  UINT32                                            Offset;
  UINT32                                            RangeHigh;
  UINT64                                            HdmCapabilityBase;
  CDAT_STRUCTURE_HEADER                             *CdatStructure;
  CDAT_STRUCTURE_HEADER                             *NextCdatStructure;
  UINT32                                            DsmasStructuresIndex;
  UINT64                                            RangeSize;
  CXL_DVSEC_CXL_DEVICE_CAPABILITY                   DeviceCapability;
  CXL_MEMORY_DSMAS_INFO                             *DsmasInfo;
  CXL_DSEMTS_INFO                                   *DsemtsInfo;
  DSEMTS_STRUCTURE                                  *Dsemts;
  CXL_MEMORY_DEVICE_STATUS_REGISTER                 MemoryDeviceStatus;
  BOOLEAN                                           FoundValidRange = FALSE;
  UINT32                                            MemoryActiveTimeoutSeconds;
  CXL_DVSEC_CXL_DEVICE_RANGE_SIZE_LOW               MemoryActiveMask = { 0 };
  NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  *RootBridgeConfig;
  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL     *HostBridgeConfiguration;
  DSMAS_STRUCTURE                                   *DsmasStructure;
  UINT64                                            RemainingWindowSize;

  if (CxlEntityProtocol == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  // Get the CDAT on types that have it
  if ((CxlEntityProtocol->Type == CXL_TYPE3_DEVICE) ||
      (CxlEntityProtocol->Type == CXL_TYPE2_DEVICE) ||
      (CxlEntityProtocol->Type == CXL_UPSTREAM_PORT))
  {
    CxlEntityProtocol->Cdat = NULL;
    Status                  = CxlProtocolLibGatherCdat (CxlEntityProtocol, PciIo);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to gather CDAT: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  }

  // Get the HDM decoder count on types that have HDM decoders
  if ((CxlEntityProtocol->Type == CXL_TYPE3_DEVICE) ||
      (CxlEntityProtocol->Type == CXL_TYPE2_DEVICE) ||
      (CxlEntityProtocol->Type == CXL_HOST_BRIDGE) ||
      (CxlEntityProtocol->Type == CXL_UPSTREAM_PORT))
  {
    Status = CxlLibLocateCxlCachememCapability (CxlEntityProtocol->RegisterOffsets.ComponentRegisters, CXL_CACHE_MEM_CAPABILITY_ID_HDM_DECODER, &HdmCapabilityBase, NULL);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to locate CXL Cachemem capability: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    Status = CxlLibReadHdmDecoderCount (HdmCapabilityBase, &CxlEntityProtocol->HdmDecoderCount);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get HDM count: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  }

  // The rest of this function is only valid for devices
  if ((CxlEntityProtocol->Type != CXL_TYPE2_DEVICE) && (CxlEntityProtocol->Type != CXL_TYPE3_DEVICE)) {
    Status = EFI_SUCCESS;
    goto CleanupAndReturn;
  }

  if (PciIo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL\n", __FUNCTION__));
    Status = EFI_INVALID_PARAMETER;
    goto CleanupAndReturn;
  }

  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint16,
                        CxlEntityProtocol->DvsecOffsets.Devices + OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceCapability),
                        1,
                        &DeviceCapability
                        );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to read CXL Device Capability: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  CxlEntityProtocol->RangeCount = DeviceCapability.Bits.HdmCount;
  if (CxlEntityProtocol->RangeCount > 2) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid range count %u\n", __FUNCTION__, CxlEntityProtocol->RangeCount));
    Status = EFI_UNSUPPORTED;
    goto CleanupAndReturn;
  }

  if (CxlEntityProtocol->RangeCount == 0) {
    DEBUG ((DEBUG_ERROR, "%a: Device reports no ranges\n", __FUNCTION__));
    Status = EFI_UNSUPPORTED;
    goto CleanupAndReturn;
  }

  CxlEntityProtocol->RangeInfo = AllocateZeroPool (CxlEntityProtocol->RangeCount * sizeof (CXL_MEMORY_RANGE_INFO));
  if (CxlEntityProtocol->RangeInfo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate range info\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  // Gather the Range register info
  if (CxlEntityProtocol->Type == CXL_TYPE3_DEVICE) {
    Status = ProtocolHelperGetParentProtocolFromHandle (CxlEntityProtocol->Handle, &gNVIDIAPciHostBridgeConfigurationProtocolGuid, (VOID **)&HostBridgeConfiguration);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Host Bridge Configuration for Type 3 device: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  }

  for (RangeInfoIndex = 0; RangeInfoIndex < CxlEntityProtocol->RangeCount; RangeInfoIndex++) {
    RangeInfo = &CxlEntityProtocol->RangeInfo[RangeInfoIndex];

    // Attributes
    switch (RangeInfoIndex) {
      case 0:
        Offset = OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceRange1SizeLow);
        break;
      case 1:
        Offset = OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceRange2SizeLow);
        break;
      default:
        DEBUG ((DEBUG_ERROR, "%a: Invalid range index %u\n", __FUNCTION__, RangeInfoIndex));
        Status = EFI_DEVICE_ERROR;
        goto CleanupAndReturn;
    }

    Status = PciIo->Pci.Read (
                          PciIo,
                          EfiPciIoWidthUint32,
                          CxlEntityProtocol->DvsecOffsets.Devices + Offset,
                          1,
                          &RangeInfo->Attributes
                          );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_WARN, "%a: Failed to read range info low for index %u: %r\n", __FUNCTION__, RangeInfoIndex, Status));
      continue;
    }

    DEBUG ((DEBUG_VERBOSE, "%a: Range index %u Attributes: 0x%x\n", __FUNCTION__, RangeInfoIndex, RangeInfo->Attributes.Uint32));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryInfoValid = %x\n", __FUNCTION__, RangeInfo->Attributes.Bits.MemoryInfoValid));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryActive = %x\n", __FUNCTION__, RangeInfo->Attributes.Bits.MemoryActive));
    DEBUG ((DEBUG_VERBOSE, "%a: MediaType = %x\n", __FUNCTION__, RangeInfo->Attributes.Bits.MediaType));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryClass = %x\n", __FUNCTION__, RangeInfo->Attributes.Bits.MemoryClass));
    DEBUG ((DEBUG_VERBOSE, "%a: DesiredInterleave = %x\n", __FUNCTION__, RangeInfo->Attributes.Bits.DesiredInterleave));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryActiveTimeout = %x\n", __FUNCTION__, RangeInfo->Attributes.Bits.MemoryActiveTimeout));

    if (RangeInfo->Attributes.Bits.MemoryInfoValid == 0) {
      DEBUG ((DEBUG_ERROR, "%a: Range info for index %u is invalid\n", __FUNCTION__, RangeInfoIndex));
      continue;
    }

    // Follow the flow in "Figure 2-43 High-level Sequence: Media Ready" of SW Guide for Memory Active and Memory Device Status
    if (RangeInfo->Attributes.Bits.MemoryActive == 0) {
      switch (RangeInfo->Attributes.Bits.MemoryActiveTimeout) {
        case CXL_MEMORY_ACTIVE_TIMEOUT_1:
          MemoryActiveTimeoutSeconds = 1; // 4^0
          break;
        case CXL_MEMORY_ACTIVE_TIMEOUT_4:
          MemoryActiveTimeoutSeconds = 4; // 4^1
          break;
        case CXL_MEMORY_ACTIVE_TIMEOUT_16:
          MemoryActiveTimeoutSeconds = 16; // 4^2
          break;
        case CXL_MEMORY_ACTIVE_TIMEOUT_64:
          MemoryActiveTimeoutSeconds = 64; // 4^3
          break;
        case CXL_MEMORY_ACTIVE_TIMEOUT_256:
          MemoryActiveTimeoutSeconds = 256; // 4^4
          break;
        default:
          DEBUG ((DEBUG_ERROR, "%a: Invalid MemoryActiveTimeout value %u\n", __FUNCTION__, RangeInfo->Attributes.Bits.MemoryActiveTimeout));
          Status = EFI_UNSUPPORTED;
          goto CleanupAndReturn;
      }

      MemoryActiveMask.Bits.MemoryActive = 1;
      Status                             = PciIoPollConfig (
                                             PciIo,
                                             EfiPciIoWidthUint32,
                                             CxlEntityProtocol->DvsecOffsets.Devices + Offset,
                                             MemoryActiveMask.Uint32,
                                             MemoryActiveMask.Uint32,
                                             S_TO_100NS (MemoryActiveTimeoutSeconds),
                                             &RangeInfo->Attributes.Uint32
                                             );

      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Range info for index %u is not active after polling for %u seconds: %r - skipping\n", __FUNCTION__, RangeInfoIndex, MemoryActiveTimeoutSeconds, Status));
        continue;
      }
    }

    // Size
    switch (RangeInfoIndex) {
      case 0:
        Offset = OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceRange1SizeHigh);
        break;
      case 1:
        Offset = OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceRange2SizeHigh);
        break;
      default:
        DEBUG ((DEBUG_ERROR, "%a: Unknown range info high index %u\n", __FUNCTION__, RangeInfoIndex));
        Status = EFI_UNSUPPORTED;
        goto CleanupAndReturn;
    }

    Status = PciIo->Pci.Read (
                          PciIo,
                          EfiPciIoWidthUint32,
                          CxlEntityProtocol->DvsecOffsets.Devices + Offset,
                          1,
                          &RangeHigh
                          );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to read range info high for index %u: %r\n", __FUNCTION__, RangeInfoIndex, Status));
      continue;
    }

    if ((RangeHigh == 0) && (RangeInfo->Attributes.Bits.MemorySizeLow == 0) && (CxlEntityProtocol->Type == CXL_TYPE2_DEVICE)) {
      if (TegraGetPlatform () == TEGRA_PLATFORM_VDK) {
        DEBUG ((DEBUG_ERROR, "%a: JDSBUG Setting range size for index 0 due to simulator Bug 5004873. Using 3GB\n", __FUNCTION__));
        RangeInfo->Attributes.Bits.MemorySizeLow = ((UINT64)(3ull*SIZE_1GB) & MAX_UINT32) >> CXL_MEMORY_SIZE_SHIFT_LOW;
        RangeHigh                                = (UINT64)(3ull*SIZE_1GB) >> CXL_MEMORY_SIZE_SHIFT_HIGH;
      }
    }

    RangeSize = ((UINT64)RangeHigh << CXL_MEMORY_SIZE_SHIFT_HIGH) | ((UINT64)RangeInfo->Attributes.Bits.MemorySizeLow << CXL_MEMORY_SIZE_SHIFT_LOW);

    // Account for the T3 plugged device size in the Host Bridge Configuration
    if (CxlEntityProtocol->Type == CXL_TYPE3_DEVICE) {
      if (HostBridgeConfiguration->CxlWindowPluggedSize < HostBridgeConfiguration->CxlWindowSize) {
        RemainingWindowSize = HostBridgeConfiguration->CxlWindowSize - HostBridgeConfiguration->CxlWindowPluggedSize;
      } else {
        RemainingWindowSize = 0;
      }

      // Always count the full range size that is plugged, even if we can't use it with the current window size
      // NOTE: This adds to CxlWindowPluggedSize unconditionally. To prevent double-counting when
      // the device is re-scanned after a failure, CxlProtocolLibFree() automatically rolls back
      // this value when freeing a device protocol that was not successfully installed.
      HostBridgeConfiguration->CxlWindowPluggedSize += RangeSize;

      // If the remaining window size is too small, truncate the range size to fit
      if (RemainingWindowSize < RangeSize) {
        DEBUG ((DEBUG_ERROR, "%a: Remaining window size 0x%lx is too small for the range size 0x%lx. Truncating the range size to 0x%lx\n", __FUNCTION__, RemainingWindowSize, RangeSize, RemainingWindowSize));
        RangeSize = RemainingWindowSize;
      }

      DEBUG ((DEBUG_VERBOSE, "%a: CXL T3 window plugged size = 0x%lx, range size = 0x%lx\n", __FUNCTION__, HostBridgeConfiguration->CxlWindowPluggedSize, RangeSize));
    }

    RangeInfo->DesiredSize = RangeSize;

    // Interleave Granularity
    switch (RangeInfo->Attributes.Bits.DesiredInterleave) {
      case CXL_INTERLEAVE_256:
        RangeInfo->DesiredInterleaveGranularity = 256;
        break;
      case CXL_INTERLEAVE_512:
        RangeInfo->DesiredInterleaveGranularity = 512;
        break;
      case CXL_INTERLEAVE_1024:
        RangeInfo->DesiredInterleaveGranularity = 1024;
        break;
      case CXL_INTERLEAVE_2048:
        RangeInfo->DesiredInterleaveGranularity = 2048;
        break;
      case CXL_INTERLEAVE_4096:
        RangeInfo->DesiredInterleaveGranularity = 4096;
        break;
      case CXL_INTERLEAVE_8192:
        RangeInfo->DesiredInterleaveGranularity = 8192;
        break;
      case CXL_INTERLEAVE_16384:
        RangeInfo->DesiredInterleaveGranularity = 16384;
        break;
      case CXL_INTERLEAVE_NONE:
      default:
        RangeInfo->DesiredInterleaveGranularity = 16384;
        break;
    }

    FoundValidRange = TRUE;
  }

  if (!FoundValidRange) {
    DEBUG ((DEBUG_ERROR, "%a: No valid ranges found\n", __FUNCTION__));
    Status = EFI_UNSUPPORTED;
    goto CleanupAndReturn;
  }

  // vCXL base and max size come from the Root Bridge Config
  if (CxlEntityProtocol->Type == CXL_TYPE2_DEVICE) {
    Status = ProtocolHelperGetParentProtocolFromHandle (CxlEntityProtocol->Handle, &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid, (VOID **)&RootBridgeConfig);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Root Bridge Config: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    if (RootBridgeConfig->HbmRangeSize < CxlEntityProtocol->RangeInfo[0].DesiredSize) {
      DEBUG ((DEBUG_ERROR, "%a: Range size 0x%lx is too big for vCXL. Reducing to 0x%lx\n", __FUNCTION__, CxlEntityProtocol->RangeInfo[0].DesiredSize, RootBridgeConfig->HbmRangeSize));
      CxlEntityProtocol->RangeInfo[0].DesiredSize = RootBridgeConfig->HbmRangeSize;
    }

    CxlEntityProtocol->RangeInfo[0].HostPhysicalAddress = RootBridgeConfig->HbmRangeStart;

    DEBUG ((DEBUG_VERBOSE, "%a: vCXL base = 0x%lx, range size = 0x%lx\n", __FUNCTION__, CxlEntityProtocol->RangeInfo[0].HostPhysicalAddress, CxlEntityProtocol->RangeInfo[0].DesiredSize));
  }

  // Check the Memory Device Status
  Status = CxlProtocolLibGetMemoryDeviceStatus (CxlEntityProtocol, PciIo, &MemoryDeviceStatus);

  // If the device does not support device registers, set the Memory Device Status to ready
  if (Status == EFI_UNSUPPORTED) {
    DEBUG ((DEBUG_WARN, "%a: Assuming Device memory is good since it doesn't support device registers\n", __FUNCTION__));
    MemoryDeviceStatus.Uint64                      = 0;
    MemoryDeviceStatus.Bits.MediaStatus            = CXL_MEM_DEVICE_MEDIA_STATUS_READY;
    MemoryDeviceStatus.Bits.MailboxInterfacesReady = 1;
    Status                                         = EFI_SUCCESS;
  }

  if (EFI_ERROR (Status) && (TegraGetPlatform () == TEGRA_PLATFORM_VDK) && (CxlEntityProtocol->Type == CXL_TYPE2_DEVICE)) {
    DEBUG ((DEBUG_ERROR, "%a: MemoryDeviceStatus is not supported in SCSIM for vCXL device. Working around it.\n", __FUNCTION__));
    MemoryDeviceStatus.Uint64                      = 0;
    MemoryDeviceStatus.Bits.MediaStatus            = CXL_MEM_DEVICE_MEDIA_STATUS_READY;
    MemoryDeviceStatus.Bits.MailboxInterfacesReady = 1;
    Status                                         = EFI_SUCCESS;
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get Memory Device Status: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  if ((MemoryDeviceStatus.Bits.DeviceFatal) ||
      (MemoryDeviceStatus.Bits.FwHalt) ||
      (MemoryDeviceStatus.Bits.MediaStatus != CXL_MEM_DEVICE_MEDIA_STATUS_READY) ||
      (!MemoryDeviceStatus.Bits.MailboxInterfacesReady) ||
      (MemoryDeviceStatus.Bits.ResetNeeded != CXL_MEM_DEVICE_RESET_NEEDED_NONE))
  {
    DEBUG ((DEBUG_ERROR, "%a: Memory Device Status (0x%lx) indicates an error\n", __FUNCTION__, MemoryDeviceStatus.Uint64));
    DEBUG ((
      DEBUG_ERROR,
      "%a: DeviceFatal = %u, FwHalt = %u, MediaStatus = %u, MailboxInterfacesReady = %u, ResetNeeded = %u\n",
      __FUNCTION__,
      MemoryDeviceStatus.Bits.DeviceFatal,
      MemoryDeviceStatus.Bits.FwHalt,
      MemoryDeviceStatus.Bits.MediaStatus,
      MemoryDeviceStatus.Bits.MailboxInterfacesReady,
      MemoryDeviceStatus.Bits.ResetNeeded
      ));
    Status = EFI_DEVICE_ERROR;
    goto CleanupAndReturn;
  }

  // Go through the DSMAS structures and assign them to ranges

  ASSERT (CxlEntityProtocol->RangeCount <= 2);

  // Locate the Volatile DSMAS first, or all the DSMAS if only one range
  for (RangeInfoIndex = 0; RangeInfoIndex < CxlEntityProtocol->RangeCount; RangeInfoIndex++) {
    RangeInfo         = &CxlEntityProtocol->RangeInfo[RangeInfoIndex];
    CdatStructure     = NULL;
    NextCdatStructure = NULL;
    Status            = EFI_SUCCESS;
    while (!EFI_ERROR (Status)) {
      if (CxlEntityProtocol->RangeCount > 1) {
        // Get only the Volatile memory for the first range and NonVolatile for the second
        Status = CdatLibLocateCdatNonVolatile (CxlEntityProtocol->Cdat, (RangeInfoIndex == 0) ? FALSE : TRUE, &CdatStructure, &NextCdatStructure);
      } else {
        // Get all the memory for the only range
        Status = CdatLibLocateCdatType (CxlEntityProtocol->Cdat, CDAT_STRUCTURE_TYPE_DSMAS, &CdatStructure, &NextCdatStructure);
      }

      DsmasStructure = (DSMAS_STRUCTURE *)CdatStructure;

      if (Status == EFI_NOT_FOUND) {
        Status = EFI_SUCCESS;
        break;
      }

      if (EFI_ERROR (Status)) {
        break;
      }

      // Ignore zero-length DSMASes
      if (DsmasStructure->DpaLength == 0) {
        DEBUG ((DEBUG_WARN, "%a: Zero-length DSMAS. Skipping this DSMAS\n", __FUNCTION__));
        DEBUG ((DEBUG_WARN, "%a: DpaBase = 0x%lx, DpaLength = 0x%lx\n", __FUNCTION__, DsmasStructure->DpaBase, DsmasStructure->DpaLength));
        CdatStructure = NextCdatStructure;
        continue;
      }

      // Add the DSMAS to the range
      Status = IncrementBufferSize ((VOID **)&RangeInfo->DsmasInfo, &RangeInfo->DsmasCount, sizeof (CXL_MEMORY_DSMAS_INFO), 1);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to increment DSMAS count: %r\n", __FUNCTION__, Status));
        break;
      }

      RangeInfo->DsmasInfo[RangeInfo->DsmasCount - 1].Dsmas = DsmasStructure;

      // Work around possibly having a window that is too small to fit the DSMAS
      if (DsmasStructure->DpaBase + DsmasStructure->DpaLength > RangeInfo->DesiredSize) {
        DEBUG ((DEBUG_ERROR, "%a: DSMAS DPA range is too large for the range register. Reducing the DSMAS size to fit the window\n", __FUNCTION__));
        DEBUG ((DEBUG_ERROR, "%a: DpaBase = 0x%lx, DpaLength = 0x%lx\n", __FUNCTION__, DsmasStructure->DpaBase, DsmasStructure->DpaLength));
        DEBUG ((DEBUG_ERROR, "%a: RangeInfo->DesiredSize = 0x%lx, DpaBase + DpaLength = 0x%lx\n", __FUNCTION__, RangeInfo->DesiredSize, DsmasStructure->DpaBase + DsmasStructure->DpaLength));
        DsmasStructure->DpaLength -= (DsmasStructure->DpaBase + DsmasStructure->DpaLength) - RangeInfo->DesiredSize;
        DEBUG ((DEBUG_ERROR, "%a: New DpaLength = 0x%lx\n", __FUNCTION__, DsmasStructure->DpaLength));
      }

      // Clamp can yield zero length when the DSMAS base abuts the end of the window (DesiredSize == DpaBase).
      if (DsmasStructure->DpaLength == 0) {
        DEBUG ((DEBUG_WARN, "%a: DSMAS has zero length after window clamp; dropping entry\n", __FUNCTION__));
        Status = IncrementBufferSize ((VOID **)&RangeInfo->DsmasInfo, &RangeInfo->DsmasCount, sizeof (CXL_MEMORY_DSMAS_INFO), -1);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to shrink DSMAS buffer: %r - This CXL is in an unrecoverable state\n", __FUNCTION__, Status));
          goto CleanupAndReturn;
        }

        CdatStructure = NextCdatStructure;
        continue;
      }

      CdatStructure = NextCdatStructure;
    }

    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to add DSMAS structures: %r\n", __FUNCTION__, Status));
      break;
    }

    // Make sure the DSMAS entries are sorted by DPA
    PerformQuickSort (RangeInfo->DsmasInfo, RangeInfo->DsmasCount, sizeof (CXL_MEMORY_DSMAS_INFO), CompareDsmasStructures);

    // Sanity check the Range and DSMAS structures
    while (RangeInfo->DsmasCount > 0) {
      DsmasStructure = RangeInfo->DsmasInfo[0].Dsmas;
      // Check Range size
      UINTN  DpaLow  = DsmasStructure->DpaBase;
      UINTN  DpaHigh = DsmasStructure->DpaBase + DsmasStructure->DpaLength;
      if ((DpaHigh - DpaLow) > RangeInfo->DesiredSize) {
        DEBUG ((DEBUG_ERROR, "%a: DSMAS DPA range is too large for the range register. Skipping the last DSMAS entry and trying again\n", __FUNCTION__));
        DEBUG ((DEBUG_ERROR, "%a: DpaLow = 0x%lx, DpaHigh = 0x%lx\n", __FUNCTION__, DpaLow, DpaHigh));
        DEBUG ((DEBUG_ERROR, "%a: RangeInfo->DesiredSize = 0x%lx, DpaHigh - DpaLow = 0x%lx\n", __FUNCTION__, RangeInfo->DesiredSize, DpaHigh - DpaLow));
        RangeInfo->DsmasCount--;
        continue;
      }

      // Check for DPA overlaps
      UINTN  DpaPrev = DpaLow + DsmasStructure->DpaLength;
      for (DsmasStructuresIndex = 1; DsmasStructuresIndex < RangeInfo->DsmasCount; DsmasStructuresIndex++) {
        if (DpaPrev > RangeInfo->DsmasInfo[DsmasStructuresIndex].Dsmas->DpaBase) {
          DEBUG ((DEBUG_ERROR, "%a: DPA overlaps with previous DSMAS\n", __FUNCTION__));
          DEBUG ((DEBUG_ERROR, "%a: Previous Dsmas ends at 0x%lx, new Dsmas starts at 0x%lx\n", __FUNCTION__, DpaPrev, RangeInfo->DsmasInfo[DsmasStructuresIndex].Dsmas->DpaBase));
          Status = EFI_DEVICE_ERROR;
          goto CleanupAndReturn;
        }

        DpaPrev = RangeInfo->DsmasInfo[DsmasStructuresIndex].Dsmas->DpaBase + RangeInfo->DsmasInfo[DsmasStructuresIndex].Dsmas->DpaLength;
      }

      break;
    }

    // Add the DSEMTS structures for each DSMAS in this range
    for (DsmasStructuresIndex = 0; DsmasStructuresIndex < RangeInfo->DsmasCount; DsmasStructuresIndex++) {
      CdatStructure = NULL;
      DsmasInfo     = &RangeInfo->DsmasInfo[DsmasStructuresIndex];
      while (!EFI_ERROR (Status)) {
        Status = CdatLibLocateDsemtsHandle (CxlEntityProtocol->Cdat, DsmasInfo->Dsmas->DsmadHandle, &CdatStructure, &NextCdatStructure);
        if (!EFI_ERROR (Status)) {
          Dsemts = (DSEMTS_STRUCTURE *)CdatStructure;

          // Ignore zero-length DSEMTSes
          if (Dsemts->DpaLength == 0) {
            DEBUG ((DEBUG_WARN, "%a: Zero-length DSEMTS. Skipping this DSEMTS\n", __FUNCTION__));
            DEBUG ((DEBUG_WARN, "%a: DpaOffset = 0x%lx, DpaLength = 0x%lx\n", __FUNCTION__, Dsemts->DpaOffset, Dsemts->DpaLength));
            CdatStructure = NextCdatStructure;
            continue;
          }

          Status = IncrementBufferSize ((VOID **)&DsmasInfo->Dsemts, &DsmasInfo->DsemtsCount, sizeof (CXL_DSEMTS_INFO), 1);
          if (EFI_ERROR (Status)) {
            DEBUG ((DEBUG_ERROR, "%a: Failed to increment DSEMTS count: %r - Skipping this DSEMTS\n", __FUNCTION__, Status));
            Status = EFI_SUCCESS;
            break;
          }

          DsemtsInfo = &DsmasInfo->Dsemts[DsmasInfo->DsemtsCount - 1];

          switch (Dsemts->EfiMemoryType) {
            case DSEMTS_EFI_CONVENTIONAL_MEMORY:
            case DSEMTS_EFI_CONVENTIONAL_MEMORY_WITH_SP_ATTRIBUTE:
              if (DsmasInfo->Dsmas->Flags.Bits.NonVolatile) {
                DsemtsInfo->EfiMemoryType = EfiGcdMemoryTypePersistent;
              } else {
                // Use Reserved rather than SystemMemory so Grub won't try to use it
                DsemtsInfo->EfiMemoryType = EfiGcdMemoryTypeReserved;
              }

              break;
            case DSEMTS_EFI_RESERVED_MEMORY:
              DsemtsInfo->EfiMemoryType = EfiGcdMemoryTypeReserved;
              break;
            case DSEMTS_EFI_UNUSABLE_MEMORY:
              DsemtsInfo->EfiMemoryType = EfiGcdMemoryTypeNonExistent;
              break;
            default:
              DEBUG ((DEBUG_ERROR, "%a: Unsupported DSEMTS EfiMemoryType: 0x%x - Skipping this DSEMTS\n", __FUNCTION__, Dsemts->EfiMemoryType));
              Status = IncrementBufferSize ((VOID **)&DsmasInfo->Dsemts, &DsmasInfo->DsemtsCount, sizeof (CXL_DSEMTS_INFO), -1);
              if (EFI_ERROR (Status)) {
                DEBUG ((DEBUG_ERROR, "%a: Failed to decrement DSEMTS count: %r - This CXL is in an unrecoverable state\n", __FUNCTION__, Status));
                goto CleanupAndReturn;
              }

              CdatStructure = NextCdatStructure;
              continue;
          }

          DsemtsInfo->EfiMemoryAttributes =
            (DsmasInfo->Dsmas->Flags.Bits.NonVolatile ? EFI_MEMORY_NV : 0) |
            (DsmasInfo->Dsmas->Flags.Bits.ReadOnly ? EFI_MEMORY_RO : 0) |
            EFI_MEMORY_SP;   // Always mark as SP to keep Linux from putting critical data in it
          DsemtsInfo->MemorySize         = Dsemts->DpaLength;
          DsemtsInfo->DpaOffsetFromDsmas = Dsemts->DpaOffset;

          // Work around possibly having a DPA offset that is too large for the DSMAS
          if (DsemtsInfo->DpaOffsetFromDsmas > DsmasInfo->Dsmas->DpaLength) {
            DEBUG ((DEBUG_WARN, "%a: DSEMTS DPA offset is too large for the DSMAS. Skipping this DSEMTS\n", __FUNCTION__));
            DEBUG ((DEBUG_WARN, "%a: DpaOffsetFromDsmas = 0x%lx, DpaLength = 0x%lx\n", __FUNCTION__, DsemtsInfo->DpaOffsetFromDsmas, DsmasInfo->Dsmas->DpaLength));
            Status = IncrementBufferSize ((VOID **)&DsmasInfo->Dsemts, &DsmasInfo->DsemtsCount, sizeof (CXL_DSEMTS_INFO), -1);
            if (EFI_ERROR (Status)) {
              DEBUG ((DEBUG_ERROR, "%a: Failed to decrement DSEMTS count: %r - This CXL is in an unrecoverable state\n", __FUNCTION__, Status));
              goto CleanupAndReturn;
            }
          } else if (DsemtsInfo->DpaOffsetFromDsmas + DsemtsInfo->MemorySize > DsmasInfo->Dsmas->DpaLength) {
            // Work around possibly having a DPA range that is too large for the DSMAS
            DEBUG ((DEBUG_WARN, "%a: DSEMTS DPA range is too large for the DSMAS. Truncating this DSEMTS\n", __FUNCTION__));
            DEBUG ((DEBUG_WARN, "%a: DpaOffsetFromDsmas = 0x%lx, DpaLength = 0x%lx\n", __FUNCTION__, DsemtsInfo->DpaOffsetFromDsmas, DsmasInfo->Dsmas->DpaLength));
            DsemtsInfo->MemorySize -= (DsemtsInfo->DpaOffsetFromDsmas + DsemtsInfo->MemorySize) - DsmasInfo->Dsmas->DpaLength;
            DEBUG ((DEBUG_WARN, "%a: New MemorySize = 0x%lx\n", __FUNCTION__, DsemtsInfo->MemorySize));

            if (DsemtsInfo->MemorySize == 0) {
              DEBUG ((DEBUG_WARN, "%a: DSEMTS has zero length after window clamp; dropping entry\n", __FUNCTION__));
              Status = IncrementBufferSize ((VOID **)&DsmasInfo->Dsemts, &DsmasInfo->DsemtsCount, sizeof (CXL_DSEMTS_INFO), -1);
              if (EFI_ERROR (Status)) {
                DEBUG ((DEBUG_ERROR, "%a: Failed to decrement DSEMTS count: %r - This CXL is in an unrecoverable state\n", __FUNCTION__, Status));
                goto CleanupAndReturn;
              }
            }
          }
        } else if (Status == EFI_NOT_FOUND) {
          Status = EFI_SUCCESS;
          break;
        }

        CdatStructure = NextCdatStructure;
      }
    }
  }

  // Also change the attributes to indicate the memory type
  if (CxlEntityProtocol->Type == CXL_TYPE3_DEVICE) {
    if (CxlEntityProtocol->RangeCount > 1) {
      CxlEntityProtocol->RangeInfo[0].Attributes.Bits.MediaType = CXL_MEMORY_MEDIA_TYPE_VOLATILE_MEMORY;
      CxlEntityProtocol->RangeInfo[1].Attributes.Bits.MediaType = CXL_MEMORY_MEDIA_TYPE_NON_VOLATILE_MEMORY;
    } else if (CxlEntityProtocol->RangeCount == 1) {
      if (CxlEntityProtocol->RangeInfo[0].DsmasCount > 0) {
        if (CxlEntityProtocol->RangeInfo[0].DsmasInfo[0].Dsmas->Flags.Bits.NonVolatile) {
          // First entry being NonVolatile means there are no Volatile entries
          CxlEntityProtocol->RangeInfo[0].Attributes.Bits.MediaType = CXL_MEMORY_MEDIA_TYPE_NON_VOLATILE_MEMORY;
        } else {
          CxlEntityProtocol->RangeInfo[0].Attributes.Bits.MediaType = CXL_MEMORY_MEDIA_TYPE_VOLATILE_MEMORY;
        }
      }
    }
  }

CleanupAndReturn:
  if (EFI_ERROR (Status)) {
    if (CxlEntityProtocol->RangeInfo != NULL) {
      for (RangeInfoIndex = 0; RangeInfoIndex < CxlEntityProtocol->RangeCount; RangeInfoIndex++) {
        if (CxlEntityProtocol->RangeInfo[RangeInfoIndex].DsmasInfo != NULL) {
          for (UINT32 Di = 0; Di < CxlEntityProtocol->RangeInfo[RangeInfoIndex].DsmasCount; Di++) {
            FREE_NON_NULL (CxlEntityProtocol->RangeInfo[RangeInfoIndex].DsmasInfo[Di].Dsemts);
          }

          FREE_NON_NULL (CxlEntityProtocol->RangeInfo[RangeInfoIndex].DsmasInfo);
        }
      }

      FreePool (CxlEntityProtocol->RangeInfo);
      CxlEntityProtocol->RangeInfo = NULL;
    }

    CxlEntityProtocol->RangeCount = 0;
  }

  return Status;
}

VOID
CxlProtocolLibFree (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol
  )
{
  EFI_STATUS                                     Status;
  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  *HostBridgeConfiguration;
  UINT64                                         CountedMemorySize;

  if (CxlEntityProtocol != NULL) {
    // Rollback memory counting for Type 3 devices if we're being freed before protocol installation
    // This prevents double-counting when the device is re-enumerated after a failure
    if ((CxlEntityProtocol->Type == CXL_TYPE3_DEVICE) && (CxlEntityProtocol->RangeInfo != NULL)) {
      // Calculate the total memory size that was counted for this device
      CountedMemorySize = 0;
      for (UINT32 RangeInfoIndex = 0; RangeInfoIndex < CxlEntityProtocol->RangeCount; RangeInfoIndex++) {
        CountedMemorySize += CxlEntityProtocol->RangeInfo[RangeInfoIndex].DesiredSize;
      }

      // Only do the HostBridge lookup if there's actually memory to roll back
      if (CountedMemorySize > 0) {
        Status = ProtocolHelperGetParentProtocolFromHandle (
                   CxlEntityProtocol->Handle,
                   &gNVIDIAPciHostBridgeConfigurationProtocolGuid,
                   (VOID **)&HostBridgeConfiguration
                   );
        if (!EFI_ERROR (Status)) {
          // Roll back the counting with underflow protection
          if (HostBridgeConfiguration->CxlWindowPluggedSize >= CountedMemorySize) {
            HostBridgeConfiguration->CxlWindowPluggedSize -= CountedMemorySize;
            DEBUG ((
              DEBUG_VERBOSE,
              "%a: Rolled back memory counting (0x%lx) for device %s. New total: 0x%lx\n",
              __FUNCTION__,
              CountedMemorySize,
              CxlEntityProtocol->Name,
              HostBridgeConfiguration->CxlWindowPluggedSize
              ));
          } else {
            DEBUG ((
              DEBUG_ERROR,
              "%a: Cannot rollback memory counting for %s - would cause underflow (counted: 0x%lx, current: 0x%lx)\n",
              __FUNCTION__,
              CxlEntityProtocol->Name,
              CountedMemorySize,
              HostBridgeConfiguration->CxlWindowPluggedSize
              ));
          }
        }
      }
    }

    FREE_NON_NULL (CxlEntityProtocol->Children);
    FREE_NON_NULL (CxlEntityProtocol->RegisterOffsets.CpmuRegisters);
    FREE_NON_NULL (CxlEntityProtocol->RegisterOffsets.ChmuRegisters);
    FREE_NON_NULL (CxlEntityProtocol->RegisterOffsets.DesignatedVendorSpecificRegisters);

    if (CxlEntityProtocol->RangeInfo != NULL) {
      for (UINT32 RangeInfoIndex = 0; RangeInfoIndex < CxlEntityProtocol->RangeCount; RangeInfoIndex++) {
        if (CxlEntityProtocol->RangeInfo[RangeInfoIndex].DsmasInfo != NULL) {
          for (UINT32 DsmasInfoIndex = 0; DsmasInfoIndex < CxlEntityProtocol->RangeInfo[RangeInfoIndex].DsmasCount; DsmasInfoIndex++) {
            FREE_NON_NULL (CxlEntityProtocol->RangeInfo[RangeInfoIndex].DsmasInfo[DsmasInfoIndex].Dsemts);
          }

          FREE_NON_NULL (CxlEntityProtocol->RangeInfo[RangeInfoIndex].DsmasInfo);
        }
      }

      FREE_NON_NULL (CxlEntityProtocol->RangeInfo);
    }

    if (CxlEntityProtocol->Parent != NULL) {
      CxlProtocolLibRemoveChildFromParent (CxlEntityProtocol);
    }

    if (CxlEntityProtocol->MemoryRegionHandles != NULL) {
      for (UINT32 MemoryRegionIndex = 0; MemoryRegionIndex < CxlEntityProtocol->MemoryRegionCount; MemoryRegionIndex++) {
        if (CxlEntityProtocol->MemoryRegionHandles[MemoryRegionIndex] != NULL) {
          gBS->UninstallProtocolInterface (CxlEntityProtocol->MemoryRegionHandles[MemoryRegionIndex], &gNVIDIACxlMemoryRegionProtocolGuid, NULL);
        }
      }

      FREE_NON_NULL (CxlEntityProtocol->MemoryRegionHandles);
    }

    FREE_NON_NULL (CxlEntityProtocol->Cdat);

    FREE_NON_NULL (CxlEntityProtocol);
  }
}

/**
  Get the amount of memory requested by the Protocol and its children.

  @param[in] CxlEntityProtocol  The protocol whose memory requested to get.
  @param[out] RequestedT2MemorySize  The amount of T2 memory requested.
  @param[out] RequestedT3VolatileMemorySize  The amount of T3 volatile memory requested.
  @param[out] RequestedT3NonVolatileMemorySize  The amount of T3 non-volatile memory requested.

  @retval EFI_SUCCESS            Successfully gathered the memory requested.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGetRequestedMemorySize (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  OUT UINTN               *RequestedT2MemorySize OPTIONAL,
  OUT UINTN               *RequestedT3VolatileMemorySize OPTIONAL,
  OUT UINTN               *RequestedT3NonVolatileMemorySize OPTIONAL
  )
{
  EFI_STATUS  Status;
  UINTN       T2MemorySize                 = 0;
  UINTN       T3VolatileMemorySize         = 0;
  UINTN       T3NonVolatileMemorySize      = 0;
  UINTN       ChildT2MemorySize            = 0;
  UINTN       ChildT3VolatileMemorySize    = 0;
  UINTN       ChildT3NonVolatileMemorySize = 0;
  UINTN       ChildIndex;
  UINTN       RangeIndex;

  if (CxlEntityProtocol == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  switch (CxlEntityProtocol->Type) {
    case CXL_TYPE2_DEVICE:
      if (CxlEntityProtocol->RangeCount > 0) {
        T2MemorySize = ALIGN_VALUE (CxlEntityProtocol->RangeInfo[0].DesiredSize, SIZE_256MB);
      }

      if (CxlEntityProtocol->RangeCount > 1) {
        T2MemorySize += ALIGN_VALUE (CxlEntityProtocol->RangeInfo[1].DesiredSize, SIZE_256MB);
      }

      break;
    case CXL_TYPE3_DEVICE:
      for (RangeIndex = 0; RangeIndex < CxlEntityProtocol->RangeCount; RangeIndex++) {
        if (CxlEntityProtocol->RangeInfo[RangeIndex].Attributes.Bits.MediaType == CXL_MEMORY_MEDIA_TYPE_VOLATILE_MEMORY) {
          T3VolatileMemorySize += ALIGN_VALUE (CxlEntityProtocol->RangeInfo[RangeIndex].DesiredSize, SIZE_256MB);
        } else if (CxlEntityProtocol->RangeInfo[RangeIndex].Attributes.Bits.MediaType == CXL_MEMORY_MEDIA_TYPE_NON_VOLATILE_MEMORY) {
          T3NonVolatileMemorySize += ALIGN_VALUE (CxlEntityProtocol->RangeInfo[RangeIndex].DesiredSize, SIZE_256MB);
        } else {
          DEBUG ((DEBUG_ERROR, "%a: Unknown memory type for range %lu - %u. Skipping...\n", __FUNCTION__, RangeIndex, CxlEntityProtocol->RangeInfo[RangeIndex].Attributes.Bits.MediaType));
        }
      }

      break;
    default:
      for (ChildIndex = 0; ChildIndex < CxlEntityProtocol->ChildCount; ChildIndex++) {
        if (CxlEntityProtocol->Children[ChildIndex] == NULL) {
          continue;
        }

        Status = CxlProtocolLibGetRequestedMemorySize (CxlEntityProtocol->Children[ChildIndex], &ChildT2MemorySize, &ChildT3VolatileMemorySize, &ChildT3NonVolatileMemorySize);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to get requested memory size for child %lu - %r\n", __FUNCTION__, ChildIndex, Status));
          return Status;
        }

        T2MemorySize            += ChildT2MemorySize;
        T3VolatileMemorySize    += ChildT3VolatileMemorySize;
        T3NonVolatileMemorySize += ChildT3NonVolatileMemorySize;
      }

      break;
  }

  if (RequestedT2MemorySize != NULL) {
    *RequestedT2MemorySize = T2MemorySize;
  }

  if (RequestedT3VolatileMemorySize != NULL) {
    *RequestedT3VolatileMemorySize = T3VolatileMemorySize;
  }

  if (RequestedT3NonVolatileMemorySize != NULL) {
    *RequestedT3NonVolatileMemorySize = T3NonVolatileMemorySize;
  }

  return EFI_SUCCESS;
}

VOID
CxlProtocolLibAddName (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol
  )
{
  UnicodeSPrint (
    CxlEntityProtocol->Name,
    sizeof (CxlEntityProtocol->Name),
    L"%01x:%02x:%02x:%02x:%02x %s",
    CxlEntityProtocol->Socket,
    CxlEntityProtocol->Segment,
    CxlEntityProtocol->Bus,
    CxlEntityProtocol->Device,
    CxlEntityProtocol->Function,
    CxlEntityProtocol->Type == CXL_HOST_BRIDGE ? L"HB" :
    CxlEntityProtocol->Type == CXL_ROOT_PORT ? L"RP" :
    CxlEntityProtocol->Type == CXL_DOWNSTREAM_PORT ? L"DP" :
    CxlEntityProtocol->Type == CXL_UPSTREAM_PORT ? L"UP" :
    CxlEntityProtocol->Type == CXL_TYPE1_DEVICE ? L"T1" :
    CxlEntityProtocol->Type == CXL_TYPE2_DEVICE ? L"T2" :
    CxlEntityProtocol->Type == CXL_TYPE3_DEVICE ? L"T3" : L"??"
    );
  DEBUG ((DEBUG_VERBOSE, "%a: Entity name is %s\n", __FUNCTION__, CxlEntityProtocol->Name));
}

/**
  Get the Memory Device Status register.

  @param[in] CxlEntityProtocol    The protocol whose Memory Device Status register to get.
  @param[in] PciIo                The PCI I/O protocol.
  @param[out] MemoryDeviceStatus  The Memory Device Status register.

  @retval EFI_SUCCESS            Successfully gathered the Memory Device Status register.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol and PciIo are NULL or MemoryDeviceStatus is NULL.
  @retval EFI_DEVICE_ERROR       Failed to read the Memory Device Status register.
  @retval EFI_UNSUPPORTED        This device might not support device registers.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGetMemoryDeviceStatus (
  IN CXL_ENTITY_PROTOCOL                 *CxlEntityProtocol OPTIONAL,
  IN EFI_PCI_IO_PROTOCOL                 *PciIo OPTIONAL,
  OUT CXL_MEMORY_DEVICE_STATUS_REGISTER  *MemoryDeviceStatus
  )
{
  EFI_STATUS                 Status;
  UINT64                     MemoryDeviceStatusBase;
  UINT64                     MemoryDeviceStatusHeaderAddress;
  INT8                       MemoryDeviceStatusVersion;
  PCIE_MCAP_HEADER_REGISTER  MemoryDeviceStatusHeader;
  UINT64                     MemoryDeviceStatusRegisterAddress;

  if ((CxlEntityProtocol == NULL) && (PciIo == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: CxlEntityProtocol and PciIo are NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (MemoryDeviceStatus == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: MemoryDeviceStatus is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (PciIo == NULL) {
    Status = gBS->HandleProtocol (
                    CxlEntityProtocol->Handle,
                    &gEfiPciIoProtocolGuid,
                    (VOID **)&PciIo
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get PciIo - %r\n", __FUNCTION__, Status));
      return Status;
    }
  }

  // Note: CXL spec says to prefer the PciIo method, but if we already have the address from the CXL entity protocol that's faster
  MemoryDeviceStatusBase = 0;
  if ((CxlEntityProtocol != NULL) && (CxlEntityProtocol->RegisterOffsets.DeviceRegisters != 0)) {
    MemoryDeviceStatusBase = CxlEntityProtocol->RegisterOffsets.DeviceRegisters;
    DEBUG ((DEBUG_VERBOSE, "%a: Using CXL Entity Protocol to get Memory Device Status base. MemoryDeviceStatusBase = 0x%lx\n", __FUNCTION__, MemoryDeviceStatusBase));
  } else {
    Status = PcieLibLocateMmioRegisterBlock (PciIo, PCIE_MBRL_REGISTER_BLOCK_MCAP_ID, &MemoryDeviceStatusBase);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to locate Memory Device register Block: %r\n", __FUNCTION__, Status));
      if (Status == EFI_NOT_FOUND) {
        // Can't find MBRL and didn't find the register locator entry for Device registers, so might be CXL 2.0 device
        DEBUG ((DEBUG_ERROR, "%a: This device might not support device registers (eg. CXL 2.0 device).\n", __FUNCTION__));
        return EFI_UNSUPPORTED;
      }

      return Status;
    }
  }

  DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusBase = 0x%lx\n", __FUNCTION__, MemoryDeviceStatusBase));

  Status = CxlLibLocateCxlDeviceCapabilityHeader (PciIo, MemoryDeviceStatusBase, CXL_DEVICE_CAPABILITY_ID_MEMORY_DEVICE_STATUS, PCIE_MCAP_ARRAY_REGISTER_TYPE_MEMORY_DEVICE_CAPABILITY, &MemoryDeviceStatusHeaderAddress, &MemoryDeviceStatusVersion);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate Memory Device Status header: %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (MemoryDeviceStatusVersion < PCIE_MCAP_MEMORY_DEVICE_STATUS_REGISTERS_VERSION_1) {
    DEBUG ((DEBUG_ERROR, "%a: Memory Device Status version %d is not supported. Need version %d or higher\n", __FUNCTION__, MemoryDeviceStatusVersion, PCIE_MCAP_MEMORY_DEVICE_STATUS_REGISTERS_VERSION_1));
    return EFI_UNSUPPORTED;
  }

  MmioReadBuffer32 (MemoryDeviceStatusHeaderAddress, sizeof (MemoryDeviceStatusHeader), &MemoryDeviceStatusHeader.Uint32[0]);

  DEBUG_CODE_BEGIN ();
  {
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Bits.McapId = 0x%x\n", __FUNCTION__, MemoryDeviceStatusHeader.Bits.McapId));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Bits.McapVersion = 0x%x\n", __FUNCTION__, MemoryDeviceStatusHeader.Bits.McapVersion));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Bits.McapOffset = 0x%lx\n", __FUNCTION__, MemoryDeviceStatusHeader.Bits.McapOffset));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Bits.McapLength = 0x%lx\n", __FUNCTION__, MemoryDeviceStatusHeader.Bits.McapLength));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Bits.McapVendorId = 0x%x\n", __FUNCTION__, MemoryDeviceStatusHeader.Bits.McapVendorId));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Bits.Reserved2 = 0x%x\n", __FUNCTION__, MemoryDeviceStatusHeader.Bits.Reserved2));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Uint32[0] = 0x%lx\n", __FUNCTION__, MemoryDeviceStatusHeader.Uint32[0]));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Uint32[1] = 0x%lx\n", __FUNCTION__, MemoryDeviceStatusHeader.Uint32[1]));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Uint32[2] = 0x%lx\n", __FUNCTION__, MemoryDeviceStatusHeader.Uint32[2]));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatusHeader.Uint32[3] = 0x%lx\n", __FUNCTION__, MemoryDeviceStatusHeader.Uint32[3]));
  }
  DEBUG_CODE_END ();

  MemoryDeviceStatusRegisterAddress = MemoryDeviceStatusHeader.Bits.McapOffset + MemoryDeviceStatusBase;

  MemoryDeviceStatus->Uint64 = MmioRead64 (MemoryDeviceStatusRegisterAddress);

  DEBUG_CODE_BEGIN ();
  {
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatus->Uint64 = 0x%lx\n", __FUNCTION__, MemoryDeviceStatus->Uint64));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatus->Bits.DeviceFatal = 0x%x\n", __FUNCTION__, MemoryDeviceStatus->Bits.DeviceFatal));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatus->Bits.FwHalt = 0x%x\n", __FUNCTION__, MemoryDeviceStatus->Bits.FwHalt));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatus->Bits.MediaStatus = 0x%x\n", __FUNCTION__, MemoryDeviceStatus->Bits.MediaStatus));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatus->Bits.MailboxInterfacesReady = 0x%x\n", __FUNCTION__, MemoryDeviceStatus->Bits.MailboxInterfacesReady));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatus->Bits.ResetNeeded = 0x%x\n", __FUNCTION__, MemoryDeviceStatus->Bits.ResetNeeded));
    DEBUG ((DEBUG_VERBOSE, "%a: MemoryDeviceStatus->Bits.Reserved = 0x%x\n", __FUNCTION__, MemoryDeviceStatus->Bits.Reserved));
  }
  DEBUG_CODE_END ();

  return EFI_SUCCESS;
}

/**
  Check the port status of a CXL port and its parents

  @param[in] PciIo  The PCI I/O protocol
  @param[in] FlexBusPortOffset  The offset of the port to check
  @param[in] ExpectedPortStatus  The expected port status
  @param[in] PortStatusMask  The mask of the port status
  @param[in] CxlParentHandle  The handle of the CXL parent

  @retval EFI_SUCCESS  The port status is as expected
  @retval EFI_DEVICE_ERROR  The port status is not as expected
  @retval EFI_UNSUPPORTED  A parent port status is not as expected
  @retval Others  Other error
*/
EFI_STATUS
EFIAPI
CxlProtocolLibCheckPortStatus (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               FlexBusPortOffset,
  IN UINT16               ExpectedPortStatus,
  IN UINT16               PortStatusMask,
  IN EFI_HANDLE           CxlParentHandle OPTIONAL
  )
{
  EFI_STATUS                          Status             = EFI_UNSUPPORTED;
  CXL_3_2_DVSEC_FLEX_BUS_PORT_STATUS  PortStatus         = { 0 };
  CXL_ENTITY_PROTOCOL                 *CxlEntityProtocol = NULL;

  if (PciIo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (FlexBusPortOffset == 0) {
    DEBUG ((DEBUG_ERROR, "%a: FlexBusPortOffset is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (PortStatusMask == 0) {
    DEBUG ((DEBUG_ERROR, "%a: PortStatusMask is 0 - this will always succeed\n", __FUNCTION__));
    return EFI_SUCCESS;
  }

  Status = CxlLibGetPortStatus (PciIo, FlexBusPortOffset, &PortStatus);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get port status: %r\n", __FUNCTION__, Status));
    return Status;
  }

  if ((PortStatus.Uint16 & PortStatusMask) != (ExpectedPortStatus & PortStatusMask)) {
    DEBUG ((DEBUG_ERROR, "%a: Port status is not as expected. Expected: 0x%x, Actual: 0x%x\n", __FUNCTION__, ExpectedPortStatus, PortStatus.Uint16));
    CxlProtocolDumpLibDumpPortStatus (DEBUG_INFO, "Expected PortStatus", ExpectedPortStatus, PortStatusMask);
    CxlProtocolDumpLibDumpPortStatus (DEBUG_INFO, "Actual PortStatus", PortStatus.Uint16, PortStatusMask);
    return EFI_DEVICE_ERROR;
  }

  if (CxlParentHandle != NULL) {
    Status = gBS->HandleProtocol (CxlParentHandle, &gNVIDIACxlEntityProtocolGuid, (VOID **)&CxlEntityProtocol);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get CXL entity protocol for parent: %r\n", __FUNCTION__, Status));
      return Status;
    }

    if (CxlEntityProtocol->Type == CXL_HOST_BRIDGE) {
      // Host Bridge always has the required connection to its Root Ports and doesn't have DVSEC
      return EFI_SUCCESS;
    }

    Status = gBS->HandleProtocol (CxlParentHandle, &gEfiPciIoProtocolGuid, (VOID **)&PciIo);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get PCI I/O protocol for parent: %r\n", __FUNCTION__, Status));
      return Status;
    }

    if (CxlEntityProtocol->Type == CXL_UPSTREAM_PORT) {
      // An Upstream Port may have additional bits set due to its other children so we can't expect bits to be 0
      PortStatusMask &= ExpectedPortStatus;
    }

    Status = CxlProtocolLibCheckPortStatus (PciIo, CxlEntityProtocol->DvsecOffsets.FlexBus, ExpectedPortStatus, PortStatusMask, CxlEntityProtocol->Parent ? CxlEntityProtocol->Parent->Handle : NULL);
    if (Status == EFI_DEVICE_ERROR) {
      DEBUG ((DEBUG_ERROR, "%a: Parent (%a) port status is not as expected: %r\n", __FUNCTION__, CxlEntityProtocol->Name, Status));
      return EFI_UNSUPPORTED;
    } else if (EFI_ERROR (Status) && (Status != EFI_UNSUPPORTED)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to check parent port status: %r\n", __FUNCTION__, Status));
      return EFI_UNSUPPORTED;
    }
  }

  return Status;
}

/**
  Program the Extended Security Capability for Host Bridges that have Type 2 Devices attached.

  @param[in] SecurityLevel  The security level to program.

  @retval EFI_SUCCESS            Successfully programmed the Extended Security Capability.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibProgramType2DeviceExtendedSecurityCapability (
  IN CXL_SECURITY_DEVICE_TRUST_LEVEL  SecurityLevel
  )
{
  EFI_STATUS                        Status;
  UINTN                             CxlEntityHandleCount;
  EFI_HANDLE                        *CxlEntityHandles = NULL;
  UINT64                            ExtendedSecurityCapabilityBase;
  INT8                              ExtendedSecurityCapabilityVersion;
  CXL_ENTITY_PROTOCOL               *CxlEntityProtocol;
  CXL_EXTENDED_SECURITY_CAPABILITY  *ExtendedSecurityCapabilityBuffer = NULL;
  CXL_ENTITY_PROTOCOL               *HostBridgeProtocol               = NULL;

  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gNVIDIACxlEntityProtocolGuid,
                  NULL,
                  &CxlEntityHandleCount,
                  &CxlEntityHandles
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol handles - %r\n", __FUNCTION__, Status));
    return Status;
  }

  for (UINTN CxlEntityIndex = 0; CxlEntityIndex < CxlEntityHandleCount; CxlEntityIndex++) {
    Status = gBS->HandleProtocol (CxlEntityHandles[CxlEntityIndex], &gNVIDIACxlEntityProtocolGuid, (VOID **)&CxlEntityProtocol);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol - %r\n", __FUNCTION__, Status));
      continue;
    }

    if (CxlEntityProtocol->Type != CXL_TYPE2_DEVICE) {
      continue;
    }

    // Find the Root Port that has this Type 2 Device attached
    while ((CxlEntityProtocol->Type != CXL_ROOT_PORT) && (CxlEntityProtocol->Parent != NULL)) {
      CxlEntityProtocol = CxlEntityProtocol->Parent;
    }

    NV_ASSERT_RETURN (
      CxlEntityProtocol != NULL,
      { Status = EFI_DEVICE_ERROR;
        goto CleanupAndReturn;
      },
      "%a: Failed to find Root Port for CXL Type 2 Device\n",
      __FUNCTION__
      );
    NV_ASSERT_RETURN (
      CxlEntityProtocol->Parent != NULL,
      { Status = EFI_DEVICE_ERROR;
        goto CleanupAndReturn;
      },
      "%a: Failed to find Host Bridge for CXL Type 2 Device\n",
      __FUNCTION__
      );

    // Get the Extended Security Capability if this root port is on a different Host Bridge
    if (CxlEntityProtocol->Parent != HostBridgeProtocol) {
      HostBridgeProtocol = CxlEntityProtocol->Parent;
      FREE_NON_NULL (ExtendedSecurityCapabilityBuffer);

      // Locate the Extended Security Capability
      Status = CxlLibLocateCxlCachememCapability (HostBridgeProtocol->RegisterOffsets.ComponentRegisters, CXL_CACHE_MEM_CAPABILITY_ID_EXTENDED_SECURITY, &ExtendedSecurityCapabilityBase, &ExtendedSecurityCapabilityVersion);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to locate CXL Extended Security Capability for %s: %r\n", __FUNCTION__, HostBridgeProtocol->Name, Status));
        goto CleanupAndReturn;
      }

      if (ExtendedSecurityCapabilityVersion < CXL_EXTENDED_SECURITY_CAPABILITY_HEADER_VERSION_1) {
        DEBUG ((DEBUG_ERROR, "%a: CXL Extended Security Capability version %d is not supported. Need version %d or higher\n", __FUNCTION__, ExtendedSecurityCapabilityVersion, CXL_EXTENDED_SECURITY_CAPABILITY_HEADER_VERSION_1));
        Status = EFI_UNSUPPORTED;
        goto CleanupAndReturn;
      }
    }

    // Program the Extended Security Capability - possibly a different root port on the same Host Bridge
    Status = CxlLibWriteExtendedSecurityCapabilityTrustLevel (ExtendedSecurityCapabilityBase, CxlEntityProtocol->ParentPortNumber, SecurityLevel, &ExtendedSecurityCapabilityBuffer);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to write Extended Security Capability Trust Level for %s: %r\n", __FUNCTION__, CxlEntityProtocol->Name, Status));
      goto CleanupAndReturn;
    }
  }

CleanupAndReturn:
  FREE_NON_NULL (ExtendedSecurityCapabilityBuffer);
  FREE_NON_NULL (CxlEntityHandles);

  return Status;
}

/**
  Program the DVSEC for devices to set the range bases

  This function looks through the memory regions for the device and sets the
  Device DVSEC range register bases to the lowest HPA of the volatile memory
  region and the lowest HPA of the non-volatile memory region, if they exist.

  If LockEverything is TRUE, or if a region has
  Attributes.Bits.FixedDeviceConfiguration set, the DVSEC will also be locked.

  @param[in] CxlEntityProtocol  The CXL entity protocol.
  @param[in] LockEverything     Set to TRUE to always lock the DVSEC RWL bits.

  @retval EFI_SUCCESS            Successfully wrote the DVSEC range bases.
  @retval EFI_INVALID_PARAMETER  The CxlEntityProtocol is NULL.
  @retval EFI_DEVICE_ERROR       Failed to get the PciIo protocol.
 */
EFI_STATUS
EFIAPI
CxlProtocolLibProgramDvsecRangeBases (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN BOOLEAN              LockEverything
  )
{
  EFI_STATUS                            Status;
  EFI_PCI_IO_PROTOCOL                   *PciIo;
  CXL_DVSEC_CXL_DEVICE_RANGE_BASE_HIGH  DeviceRangeBaseHigh;
  CXL_DVSEC_CXL_DEVICE_RANGE_BASE_LOW   DeviceRangeBaseLow;
  CXL_DVSEC_CXL_DEVICE_LOCK             DeviceLock;
  CXL_MEMORY_REGION                     *CxlMemoryRegion;
  UINT64                                VolatileBase     = 0;
  UINT64                                NonVolatileBase  = 0;
  BOOLEAN                               FoundVolatile    = FALSE;
  BOOLEAN                               FoundNonVolatile = FALSE;
  UINTN                                 MemoryRegionIndex;
  BOOLEAN                               Lock = LockEverything;

  if (CxlEntityProtocol == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  // Make sure the entity is a Type 2 or Type 3 device
  if ((CxlEntityProtocol->Type != CXL_TYPE2_DEVICE) && (CxlEntityProtocol->Type != CXL_TYPE3_DEVICE)) {
    return EFI_SUCCESS;
  }

  // Make sure the entity has memory regions
  if ((CxlEntityProtocol->MemoryRegionCount == 0) && (LockEverything == FALSE)) {
    DEBUG ((DEBUG_INFO, "%a: Entity has no memory regions\n", __FUNCTION__));
    return EFI_SUCCESS;
  }

  // Get the PCI I/O protocol
  Status = gBS->HandleProtocol (
                  CxlEntityProtocol->Handle,
                  &gEfiPciIoProtocolGuid,
                  (VOID **)&PciIo
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get PciIo - %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Look through the memory regions for the volatile one with the lowest HPA
  for (MemoryRegionIndex = 0; MemoryRegionIndex < CxlEntityProtocol->MemoryRegionCount; MemoryRegionIndex++) {
    if (CxlEntityProtocol->MemoryRegionHandles[MemoryRegionIndex] == NULL) {
      continue;
    }

    // Get the CxlMemoryRegion protocol from the handle
    Status = gBS->HandleProtocol (
                    CxlEntityProtocol->MemoryRegionHandles[MemoryRegionIndex],
                    &gNVIDIACxlMemoryRegionProtocolGuid,
                    (VOID **)&CxlMemoryRegion
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Memory Region Protocol - %r\n", __FUNCTION__, Status));
      continue;
    }

    // Check if this is volatile memory (not persistent)
    if (!CxlMemoryRegion->Attributes.Bits.Persistent) {
      if (!FoundVolatile || (CxlMemoryRegion->HostPhysicalAddress < VolatileBase)) {
        VolatileBase  = CxlMemoryRegion->HostPhysicalAddress;
        FoundVolatile = TRUE;
      }
    } else {
      // Non-volatile memory (persistent)
      if (!FoundNonVolatile || (CxlMemoryRegion->HostPhysicalAddress < NonVolatileBase)) {
        NonVolatileBase  = CxlMemoryRegion->HostPhysicalAddress;
        FoundNonVolatile = TRUE;
      }
    }

    // Check if the region has FixedDeviceConfiguration set
    if (CxlMemoryRegion->Attributes.Bits.FixedDeviceConfiguration) {
      Lock = TRUE;
    }
  }

  // Program Range 1 Base (volatile memory takes priority)
  if (FoundVolatile) {
    DeviceRangeBaseHigh.Bits.MemoryBaseHigh = VolatileBase >> CXL_MEMORY_BASE_SHIFT_HIGH;
    DeviceRangeBaseLow.Bits.MemoryBaseLow   = VolatileBase >> CXL_MEMORY_BASE_SHIFT_LOW;
  } else if (FoundNonVolatile) {
    DeviceRangeBaseHigh.Bits.MemoryBaseHigh = NonVolatileBase >> CXL_MEMORY_BASE_SHIFT_HIGH;
    DeviceRangeBaseLow.Bits.MemoryBaseLow   = NonVolatileBase >> CXL_MEMORY_BASE_SHIFT_LOW;
  }

  // Write Range 1 Base registers
  if (FoundVolatile || FoundNonVolatile) {
    Status = PciIo->Pci.Write (
                          PciIo,
                          EfiPciIoWidthUint32,
                          CxlEntityProtocol->DvsecOffsets.Devices + OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceRange1BaseHigh),
                          1,
                          &DeviceRangeBaseHigh.Uint32
                          );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to write CXL Device Range 1 Base High: %r\n", __FUNCTION__, Status));
      return Status;
    }

    Status = PciIo->Pci.Write (
                          PciIo,
                          EfiPciIoWidthUint32,
                          CxlEntityProtocol->DvsecOffsets.Devices + OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceRange1BaseLow),
                          1,
                          &DeviceRangeBaseLow.Uint32
                          );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to write CXL Device Range 1 Base Low: %r\n", __FUNCTION__, Status));
      return Status;
    }

    // Program Range 2 Base if we have both volatile and non-volatile memory
    if (FoundVolatile && FoundNonVolatile) {
      DeviceRangeBaseHigh.Bits.MemoryBaseHigh = NonVolatileBase >> CXL_MEMORY_BASE_SHIFT_HIGH;
      DeviceRangeBaseLow.Bits.MemoryBaseLow   = NonVolatileBase >> CXL_MEMORY_BASE_SHIFT_LOW;

      Status = PciIo->Pci.Write (
                            PciIo,
                            EfiPciIoWidthUint32,
                            CxlEntityProtocol->DvsecOffsets.Devices + OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceRange2BaseHigh),
                            1,
                            &DeviceRangeBaseHigh.Uint32
                            );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to write CXL Device Range 2 Base High: %r\n", __FUNCTION__, Status));
        return Status;
      }

      Status = PciIo->Pci.Write (
                            PciIo,
                            EfiPciIoWidthUint32,
                            CxlEntityProtocol->DvsecOffsets.Devices + OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceRange2BaseLow),
                            1,
                            &DeviceRangeBaseLow.Uint32
                            );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to write CXL Device Range 2 Base Low: %r\n", __FUNCTION__, Status));
        return Status;
      }
    }
  }

  // Lock if we need to
  if (Lock) {
    // The reserved bits in the register are defined as RsvdP, which means we need to do a read modify write to preserve them
    Status = PciIo->Pci.Read (
                          PciIo,
                          EfiPciIoWidthUint16,
                          CxlEntityProtocol->DvsecOffsets.Devices + OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceLock),
                          1,
                          &DeviceLock.Uint16
                          );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to read CXL Device Lock: %r\n", __FUNCTION__, Status));
      return Status;
    }

    DeviceLock.Bits.ConfigLock = 1;

    Status = PciIo->Pci.Write (
                          PciIo,
                          EfiPciIoWidthUint16,
                          CxlEntityProtocol->DvsecOffsets.Devices + OFFSET_OF (CXL_DVSEC_CXL_DEVICE, DeviceLock),
                          1,
                          &DeviceLock.Uint16
                          );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to write CXL Device Lock: %r\n", __FUNCTION__, Status));
      return Status;
    }
  }

  return EFI_SUCCESS;
}

STATIC
INTN
CompareCxlMemoryRegionByHostPhysicalAddress (
  IN CONST VOID  *MemoryRegion1,
  IN CONST VOID  *MemoryRegion2
  )
{
  CXL_MEMORY_REGION  **Region1 = (CXL_MEMORY_REGION **)MemoryRegion1;
  CXL_MEMORY_REGION  **Region2 = (CXL_MEMORY_REGION **)MemoryRegion2;

  return (*Region1)->HostPhysicalAddress - (*Region2)->HostPhysicalAddress;
}

/**
  Generate HDM Decoder programming info for the CXL entity

  This function uses the CxlMemoryRange information for the entity to
  generate the HDM Decoder programming info. The output buffer is allocated
  by this function and must be freed by the caller. It contains HdmDecoderInfoCount
  entries, and is sorted by the memory region's host physical address.

  @param[in] CxlEntityProtocol  The CXL entity protocol.
  @param[in] LockEverything     Set to TRUE to lock ALL HDM decoders on commit.
  @param[out] HdmDecoderInfo    The HDM Decoder programming info.
  @param[out] HdmDecoderInfoCount The number of HDM Decoder programming info entries.
  @param[out] SoftwareVersion   The software version of the HDM Decoder programming info.

  @retval EFI_SUCCESS            Successfully generated the HDM Decoder programming info.
  @retval EFI_INVALID_PARAMETER  The CxlEntityProtocol is NULL.
  @retval EFI_DEVICE_ERROR       Failed to get the PciIo protocol.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate the output buffer.
 */
EFI_STATUS
EFIAPI
CxlProtocolLibGenerateHdmDecoderProgrammingInfo (
  IN CXL_ENTITY_PROTOCOL    *CxlEntityProtocol,
  IN BOOLEAN                LockEverything,
  OUT CXL_HDM_DECODER_INFO  **HdmDecoderInfo,
  OUT UINT8                 *HdmDecoderInfoCount,
  OUT UINT8                 *SoftwareVersion OPTIONAL
  )
{
  EFI_STATUS            Status;
  UINTN                 MemoryRegionIndex;
  CXL_MEMORY_REGION     **CxlMemoryRegionArray = NULL;
  CXL_MEMORY_REGION     *CxlMemoryRegion;
  CXL_HDM_DECODER_INFO  *HdmDecoderInfoArray = NULL;
  UINT8                 HdmDecoderIndex;
  UINTN                 RequiredSize;
  UINT64                MaxHpa;

  if (CxlEntityProtocol == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: CxlEntityProtocol is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (HdmDecoderInfo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: HdmDecoderInfo is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (SoftwareVersion != NULL) {
    *SoftwareVersion = CXL_HDM_DECODER_PROGRAMMING_INFO_SOFTWARE_VERSION_2;
  }

  // Check if we have more memory regions than supported HDM decoders
  if (CxlEntityProtocol->MemoryRegionCount > CxlEntityProtocol->HdmDecoderCount) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Memory region count (%u) exceeds max HDM decoders (%u)\n",
      __FUNCTION__,
      CxlEntityProtocol->MemoryRegionCount,
      CxlEntityProtocol->HdmDecoderCount
      ));
    return EFI_INVALID_PARAMETER;
  }

  // Calculate required buffer size based on actual memory regions
  if (LockEverything) {
    RequiredSize = CxlEntityProtocol->HdmDecoderCount * sizeof (CXL_HDM_DECODER_INFO);
  } else {
    RequiredSize = CxlEntityProtocol->MemoryRegionCount * sizeof (CXL_HDM_DECODER_INFO);
  }

  // Allocate memory for the HDM decoder info structure
  HdmDecoderInfoArray = AllocateZeroPool (RequiredSize);
  if (HdmDecoderInfoArray == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for HDM decoder info\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  // Allocate memory for the CXL_MEMORY_REGION pointers
  CxlMemoryRegionArray = AllocateZeroPool (CxlEntityProtocol->MemoryRegionCount * sizeof (CXL_MEMORY_REGION *));
  if (CxlMemoryRegionArray == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for CXL_MEMORY_REGION pointers\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  // Iterate through all memory regions and get their pointers
  for (MemoryRegionIndex = 0; MemoryRegionIndex < CxlEntityProtocol->MemoryRegionCount; MemoryRegionIndex++) {
    // Get the CXL_MEMORY_REGION protocol from the handle
    Status = gBS->HandleProtocol (
                    CxlEntityProtocol->MemoryRegionHandles[MemoryRegionIndex],
                    &gNVIDIACxlMemoryRegionProtocolGuid,
                    (VOID **)&CxlMemoryRegionArray[MemoryRegionIndex]
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get CXL_MEMORY_REGION protocol for index %u\n", __FUNCTION__, MemoryRegionIndex));
      Status = EFI_DEVICE_ERROR;
      goto CleanupAndReturn;
    }

    NV_ASSERT_RETURN (
      CxlMemoryRegionArray[MemoryRegionIndex] != NULL,
      { Status = EFI_DEVICE_ERROR;
        goto CleanupAndReturn;
      },
      "CxlMemoryRegionArray[%u] is NULL\n",
      MemoryRegionIndex
      );
  }

  // Sort the CXL_MEMORY_REGION pointers by host physical address
  PerformQuickSort (CxlMemoryRegionArray, CxlEntityProtocol->MemoryRegionCount, sizeof (CXL_MEMORY_REGION *), CompareCxlMemoryRegionByHostPhysicalAddress);

  HdmDecoderIndex = 0;

  // Iterate through all memory regions and generate HDM decoder entries
  for (MemoryRegionIndex = 0; MemoryRegionIndex < CxlEntityProtocol->MemoryRegionCount; MemoryRegionIndex++) {
    CxlMemoryRegion = CxlMemoryRegionArray[MemoryRegionIndex];

    // Only process valid memory regions
    if ((CxlMemoryRegion->HostPhysicalAddress == 0) || (CxlMemoryRegion->Size == 0)) {
      continue;
    }

    // Fill in the HDM decoder programming information
    // Version 1 Fields
    HdmDecoderInfoArray[HdmDecoderIndex].Base                  = CxlMemoryRegion->HostPhysicalAddress;
    HdmDecoderInfoArray[HdmDecoderIndex].Size                  = CxlMemoryRegion->Size;
    HdmDecoderInfoArray[HdmDecoderIndex].InterleaveGranularity = CxlMemoryRegion->InterleaveGranule;
    HdmDecoderInfoArray[HdmDecoderIndex].InterleaveWays        = CxlMemoryRegion->InterleaveWays;
    HdmDecoderInfoArray[HdmDecoderIndex].LockOnCommit          = LockEverything || CxlMemoryRegion->Attributes.Bits.FixedDeviceConfiguration;
    if ((CxlEntityProtocol->Type == CXL_TYPE3_DEVICE) || (CxlEntityProtocol->Type == CXL_TYPE2_DEVICE)) {
      HdmDecoderInfoArray[HdmDecoderIndex].DpaSkip = CxlMemoryRegion->DpaOffset;
    } else {
      // Determine the targets for the HDM decoder
      UINT8   TargetIndex;
      UINT32  ChildRegionIndex = 0;
      for (TargetIndex = 0; TargetIndex < CxlMemoryRegion->InterleaveWays; TargetIndex++) {
        while ((ChildRegionIndex < CxlMemoryRegion->ChildRegionCount) && (CxlMemoryRegion->ChildRegions[ChildRegionIndex] == NULL)) {
          ChildRegionIndex++;
        }

        if (ChildRegionIndex < CxlMemoryRegion->ChildRegionCount) {
          HdmDecoderInfoArray[HdmDecoderIndex].TargetList[TargetIndex] = CxlMemoryRegion->ChildRegions[ChildRegionIndex]->ParentTargetPortNumber;
          ChildRegionIndex++;
        } else {
          DEBUG ((DEBUG_ERROR, "%a: No child region found for target %u\n", __FUNCTION__, TargetIndex));
          Status = EFI_DEVICE_ERROR;
          goto CleanupAndReturn;
        }
      }
    }

    // Field renamed in version 2
    HdmDecoderInfoArray[HdmDecoderIndex].HostOnlyCoherent = TRUE; // Default to HDM-H

    HdmDecoderIndex++;
  }

  DEBUG ((DEBUG_INFO, "%a: Generated %u HDM decoder entries\n", __FUNCTION__, HdmDecoderIndex));

  if (CxlEntityProtocol->MemoryRegionCount > 0) {
    MaxHpa = CxlMemoryRegionArray[CxlEntityProtocol->MemoryRegionCount - 1]->HostPhysicalAddress + CxlMemoryRegionArray[CxlEntityProtocol->MemoryRegionCount - 1]->Size;
  } else {
    MaxHpa = 0;
  }

  if (LockEverything) {
    // Fill in the remaining HDM decoder entries with the maximum HPA
    for ( ; HdmDecoderIndex < CxlEntityProtocol->HdmDecoderCount; HdmDecoderIndex++) {
      HdmDecoderInfoArray[HdmDecoderIndex].Base                  = MaxHpa;
      HdmDecoderInfoArray[HdmDecoderIndex].InterleaveGranularity = 256;
      HdmDecoderInfoArray[HdmDecoderIndex].InterleaveWays        = 1;
      HdmDecoderInfoArray[HdmDecoderIndex].LockOnCommit          = TRUE;
      // Set the first target to a valid target value for the port because we're setting interleave ways to 1
      if (CxlEntityProtocol->ChildCount > 0) {
        // Find the first non-NULL child in the Children array
        // The Children array is indexed by port number, so we need to iterate to find a valid child
        UINT32  ChildIndex = 0;
        while ((ChildIndex < CxlEntityProtocol->ChildCount) && (CxlEntityProtocol->Children[ChildIndex] == NULL)) {
          ChildIndex++;
        }

        if (ChildIndex < CxlEntityProtocol->ChildCount) {
          HdmDecoderInfoArray[HdmDecoderIndex].TargetList[0] = CxlEntityProtocol->Children[ChildIndex]->ParentPortNumber;
        }
      }
    }

    DEBUG ((DEBUG_VERBOSE, "%a: Padded HDM decoder entries to %u with the maximum HPA: 0x%lx\n", __FUNCTION__, CxlEntityProtocol->HdmDecoderCount, MaxHpa));
  }

  Status = EFI_SUCCESS;

CleanupAndReturn:
  FREE_NON_NULL (CxlMemoryRegionArray);

  if (EFI_ERROR (Status)) {
    FREE_NON_NULL (HdmDecoderInfoArray);
  } else {
    *HdmDecoderInfo      = HdmDecoderInfoArray;
    *HdmDecoderInfoCount = HdmDecoderIndex;
  }

  return Status;
}

/**
  Program a memory region into the memory map

  @param[in] CxlMemoryRegion  The CXL memory region to program.
  @return EFI_SUCCESS if the memory region was programmed successfully.
 */
EFI_STATUS
EFIAPI
CxlProtocolLibProgramMemoryRegion (
  IN CXL_MEMORY_REGION  *CxlMemoryRegion
  )
{
  EFI_STATUS  Status;
  UINT64      MemoryAttributes;
  UINTN       ChildRegionIndex;

  // If this is a non-interleaved region with multiple child regions, they may need separate entries in the memory map
  if ((CxlMemoryRegion->InterleaveWays == 1) && (CxlMemoryRegion->ChildRegionCount > 1)) {
    // Iterate through all child regions
    for (ChildRegionIndex = 0; ChildRegionIndex < CxlMemoryRegion->ChildRegionCount; ChildRegionIndex++) {
      Status = CxlProtocolLibProgramMemoryRegion (CxlMemoryRegion->ChildRegions[ChildRegionIndex]);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to program child memory region: %r\n", __FUNCTION__, Status));
        return Status;
      }
    }

    return EFI_SUCCESS;
  }

  // Build memory attributes - always include SP attribute
  MemoryAttributes = EFI_MEMORY_SP;

  MemoryAttributes |= CxlMemoryRegion->EfiMemoryAttributes;
  if (CxlMemoryRegion->Attributes.Bits.ReadOnly) {
    MemoryAttributes |= EFI_MEMORY_RO;
  }

  if (CxlMemoryRegion->Attributes.Bits.Persistent) {
    MemoryAttributes |= EFI_MEMORY_NV;
  }

  // Add memory to the memory map
  Status = gDS->AddMemorySpace (
                  CxlMemoryRegion->EfiMemoryType,
                  CxlMemoryRegion->HostPhysicalAddress,
                  CxlMemoryRegion->Size,
                  MemoryAttributes
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to add memory space: %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Set memory space attributes
  Status = gDS->SetMemorySpaceAttributes (
                  CxlMemoryRegion->HostPhysicalAddress,
                  CxlMemoryRegion->Size,
                  MemoryAttributes
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to set memory space attributes: %r\n", __FUNCTION__, Status));
    return Status;
  }

  DEBUG ((
    DEBUG_INFO,
    "%a: Added memory region: Address=0x%lx, Size=0x%lx, MemoryType=%d, Attributes=0x%lx\n",
    __FUNCTION__,
    CxlMemoryRegion->HostPhysicalAddress,
    CxlMemoryRegion->Size,
    CxlMemoryRegion->EfiMemoryType,
    MemoryAttributes
    ));

  return EFI_SUCCESS;
}

/**
  Program the top level regions into the memory map

  @return EFI_SUCCESS if the top level regions were programmed successfully.
 */
EFI_STATUS
EFIAPI
CxlProtocolLibProgramTopLevelRegions (
  VOID
  )
{
  EFI_STATUS         Status;
  UINTN              CxlMemoryRegionHandleCount;
  EFI_HANDLE         *CxlMemoryRegionHandles = NULL;
  CXL_MEMORY_REGION  *CxlMemoryRegion;
  UINTN              MemoryRegionIndex;
  EFI_STATUS         FirstError = EFI_SUCCESS;

  // Get all CXL Memory Region protocols
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gNVIDIACxlMemoryRegionProtocolGuid,
                  NULL,
                  &CxlMemoryRegionHandleCount,
                  &CxlMemoryRegionHandles
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get CXL Memory Region Protocol handles - %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Iterate through all memory regions
  for (MemoryRegionIndex = 0; MemoryRegionIndex < CxlMemoryRegionHandleCount; MemoryRegionIndex++) {
    Status = gBS->HandleProtocol (
                    CxlMemoryRegionHandles[MemoryRegionIndex],
                    &gNVIDIACxlMemoryRegionProtocolGuid,
                    (VOID **)&CxlMemoryRegion
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get CXL Memory Region Protocol - %r. Skipping memory region.\n", __FUNCTION__, Status));
      if (!EFI_ERROR (FirstError)) {
        FirstError = Status;
      }

      continue;
    }

    // Skip invalid memory regions
    if ((CxlMemoryRegion->HostPhysicalAddress == 0) || (CxlMemoryRegion->Size == 0)) {
      continue;
    }

    // Skip regions that have a parent - they are not top-level regions
    if (CxlMemoryRegion->ParentRegion != NULL) {
      continue;
    }

    if (CxlMemoryRegion->Attributes.Bits.HasType2Memory && CxlMemoryRegion->Attributes.Bits.FixedDeviceConfiguration) {
      DEBUG ((DEBUG_ERROR, "%a: Skipping adding fixed type2 memory region at address 0x%lx, size 0x%lx to memory map: %r\n", __FUNCTION__, CxlMemoryRegion->HostPhysicalAddress, CxlMemoryRegion->Size, Status));
      continue;
    } else {
      Status = CxlProtocolLibProgramMemoryRegion (CxlMemoryRegion);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to program memory region: %r\n", __FUNCTION__, Status));
        if (!EFI_ERROR (FirstError)) {
          FirstError = Status;
        }
      }
    }
  }

  FREE_NON_NULL (CxlMemoryRegionHandles);

  return FirstError;
}

/**
  Assign addresses to the fixed Type2 memory region and its children

  Also sanity checks the addresses and sizes of the memory regions to ensure they are valid.

  @param[in] CxlMemoryRegion  The CXL memory region to assign addresses to.

  @return EFI_SUCCESS if the addresses were assigned successfully.
  @return EFI_INVALID_PARAMETER if the parameters are invalid.
  */
EFI_STATUS
EFIAPI
CxlProtocolLibAssignFixedType2Addresses (
  IN CXL_MEMORY_REGION  *CxlMemoryRegion
  )
{
  EFI_STATUS                                        Status = EFI_SUCCESS;
  UINTN                                             ChildRegionIndex;
  CXL_MEMORY_REGION                                 *ChildMemoryRegion;
  UINT64                                            ParentStartAddress;
  UINT64                                            ParentEndAddress;
  NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  *PcieRootBridgeConfigurationIo;

  if (CxlMemoryRegion == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: CxlMemoryRegion is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (!CxlMemoryRegion->Attributes.Bits.HasType2Memory) {
    DEBUG ((DEBUG_ERROR, "%a: CxlMemoryRegion is not a Type2 memory region\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (!CxlMemoryRegion->Attributes.Bits.FixedDeviceConfiguration) {
    DEBUG ((DEBUG_ERROR, "%a: CxlMemoryRegion is not a fixed device configuration\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  // If this is a leaf region, get the address and then check its size
  if (CxlMemoryRegion->ChildRegionCount == 0) {
    if (CxlMemoryRegion->AssociatedCxlEntityHandle == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: CxlMemoryRegion->AssociatedCxlEntityHandle is NULL\n", __FUNCTION__));
      return EFI_INVALID_PARAMETER;
    }

    Status = ProtocolHelperGetParentProtocolFromHandle (CxlMemoryRegion->AssociatedCxlEntityHandle, &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid, (VOID **)&PcieRootBridgeConfigurationIo);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get PCI Root Bridge Configuration IO Protocol - %r\n", __FUNCTION__, Status));
      return Status;
    }

    if (PcieRootBridgeConfigurationIo->HbmRangeSize != CxlMemoryRegion->Size) {
      DEBUG ((DEBUG_WARN, "%a: PCI Root Bridge Configuration IO Protocol HbmRangeSize (0x%lx) is not equal to the memory region size (0x%lx)\n", __FUNCTION__, PcieRootBridgeConfigurationIo->HbmRangeSize, CxlMemoryRegion->Size));
    }

    CxlMemoryRegion->HostPhysicalAddress = PcieRootBridgeConfigurationIo->HbmRangeStart;
    DEBUG ((DEBUG_ERROR, "%a: Assigned type2 addresses: Address=0x%lx, Size=0x%lx\n", __FUNCTION__, CxlMemoryRegion->HostPhysicalAddress, CxlMemoryRegion->Size));
  } else {
    // Go through the children getting their addresses and confirming that they fit this region
    ParentStartAddress = MAX_UINT64;
    ParentEndAddress   = 0;
    for (ChildRegionIndex = 0; ChildRegionIndex < CxlMemoryRegion->ChildRegionCount; ChildRegionIndex++) {
      ChildMemoryRegion = CxlMemoryRegion->ChildRegions[ChildRegionIndex];
      Status            = CxlProtocolLibAssignFixedType2Addresses (ChildMemoryRegion);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to assign type2 addresses to child memory region: %r\n", __FUNCTION__, Status));
        return Status;
      }

      DEBUG ((DEBUG_ERROR, "%a: Child[%lu] memory region: Address=0x%lx, Size=0x%lx\n", __FUNCTION__, ChildRegionIndex, ChildMemoryRegion->HostPhysicalAddress, ChildMemoryRegion->Size));

      if (ChildMemoryRegion->Size > CxlMemoryRegion->Size) {
        DEBUG ((DEBUG_WARN, "%a: Child memory region size (0x%lx) is greater than the parent memory region size (0x%lx)\n", __FUNCTION__, ChildMemoryRegion->Size, CxlMemoryRegion->Size));
      }

      ParentStartAddress = MIN (ParentStartAddress, ChildMemoryRegion->HostPhysicalAddress);
      ParentEndAddress   = MAX (ParentEndAddress, ChildMemoryRegion->HostPhysicalAddress + ChildMemoryRegion->Size);

      if (ParentEndAddress - ParentStartAddress > CxlMemoryRegion->Size) {
        DEBUG ((DEBUG_WARN, "%a: Parent end address (0x%lx) - parent start address (0x%lx) is greater than the parent memory region size (0x%lx)\n", __FUNCTION__, ParentEndAddress, ParentStartAddress, CxlMemoryRegion->Size));
      }
    }

    DEBUG ((DEBUG_ERROR, "%a: Collected child region addresses: StartAddress=0x%lx, EndAddress=0x%lx, Size=0x%lx\n", __FUNCTION__, ParentStartAddress, ParentEndAddress, ParentEndAddress - ParentStartAddress));
    CxlMemoryRegion->HostPhysicalAddress = ParentStartAddress;
    if (ParentEndAddress - ParentStartAddress != CxlMemoryRegion->Size) {
      DEBUG ((DEBUG_WARN, "%a: Parent end address (0x%lx) - parent start address (0x%lx) is not equal to the parent memory region size (0x%lx)\n", __FUNCTION__, ParentEndAddress, ParentStartAddress, CxlMemoryRegion->Size));
    }
  }

  CxlMemoryRegion->UpstreamInterleaveWays     = 1;
  CxlMemoryRegion->UpstreamInterleavePosition = 0;
  return EFI_SUCCESS;
}

/**
  Assign addresses to the child regions of a memory region
  @param[in] CxlMemoryRegion  The CXL memory region to assign addresses to.
  @return EFI_SUCCESS if the addresses were assigned successfully.
  */
EFI_STATUS
EFIAPI
CxlProtocolLibAssignChildAddresses (
  IN CXL_MEMORY_REGION  *CxlMemoryRegion
  )
{
  EFI_STATUS         Status = EFI_SUCCESS;
  UINTN              ChildRegionIndex;
  UINT64             RemainingRegionSize;
  UINT64             ChildRegionAddress;
  CXL_MEMORY_REGION  *ChildMemoryRegion;

  if (CxlMemoryRegion == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: CxlMemoryRegion is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (CxlMemoryRegion->InterleaveWays == 0) {
    DEBUG ((DEBUG_ERROR, "%a: CxlMemoryRegion->InterleaveWays is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  // Currently vCXL addresses are assigned at the device level and so we need to propagate them up to the parents rather than assign down from the parents
  if (CxlMemoryRegion->Attributes.Bits.HasType2Memory && CxlMemoryRegion->Attributes.Bits.FixedDeviceConfiguration) {
    Status = CxlProtocolLibAssignFixedType2Addresses (CxlMemoryRegion);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to assign type2 addresses: %r\n", __FUNCTION__, Status));
      return Status;
    }

    DEBUG ((DEBUG_ERROR, "%a: Assigned type2 addresses: Address=0x%lx, Size=0x%lx\n", __FUNCTION__, CxlMemoryRegion->HostPhysicalAddress, CxlMemoryRegion->Size));
    return EFI_SUCCESS;
  }

  // If this is a non-interleaved region with multiple child regions, they need separate addresses
  if ((CxlMemoryRegion->InterleaveWays == 1) && (CxlMemoryRegion->ChildRegionCount > 0)) {
    RemainingRegionSize = CxlMemoryRegion->Size;
    ChildRegionAddress  = CxlMemoryRegion->HostPhysicalAddress;

    // Iterate through all child regions, assiging them their portion of the parent region's space
    for (ChildRegionIndex = 0; ChildRegionIndex < CxlMemoryRegion->ChildRegionCount; ChildRegionIndex++) {
      ChildMemoryRegion = CxlMemoryRegion->ChildRegions[ChildRegionIndex];
      NV_ASSERT_RETURN (
        ChildMemoryRegion->Size <= RemainingRegionSize,
        { Status = EFI_DEVICE_ERROR;
          goto CleanupAndReturn;
        },
        "%a: Child region size is greater than the remaining region size\n",
        __FUNCTION__
        );
      ChildMemoryRegion->HostPhysicalAddress        = ChildRegionAddress;
      ChildRegionAddress                           += ChildMemoryRegion->Size;
      RemainingRegionSize                          -= ChildMemoryRegion->Size;
      ChildMemoryRegion->UpstreamInterleaveWays     = 1;
      ChildMemoryRegion->UpstreamInterleavePosition = 0;

      // Recursively assign addresses to the child regions
      Status = CxlProtocolLibAssignChildAddresses (ChildMemoryRegion);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to assign address to child memory region: %r\n", __FUNCTION__, Status));
        goto CleanupAndReturn;
      }
    }
  } else if (CxlMemoryRegion->ChildRegionCount != 0) {
    // This is not a leaf region and has potentially interleaved child regions, so we need to set the same address to the child regions
    for (ChildRegionIndex = 0; ChildRegionIndex < CxlMemoryRegion->ChildRegionCount; ChildRegionIndex++) {
      ChildMemoryRegion                             = CxlMemoryRegion->ChildRegions[ChildRegionIndex];
      ChildMemoryRegion->UpstreamInterleaveWays     = CxlMemoryRegion->InterleaveWays * CxlMemoryRegion->UpstreamInterleaveWays;
      ChildMemoryRegion->UpstreamInterleavePosition = ChildRegionIndex + (CxlMemoryRegion->InterleaveWays * CxlMemoryRegion->UpstreamInterleavePosition);
      ChildMemoryRegion->HostPhysicalAddress        = CxlMemoryRegion->HostPhysicalAddress;
      if (ChildMemoryRegion->ChildRegionCount != 0) {
        // Non-leaf nodes increase in interleave granularity but keep the same interleave ways
        ChildMemoryRegion->InterleaveGranule = CxlMemoryRegion->InterleaveGranule * CxlMemoryRegion->InterleaveWays;

        // Recursively assign addresses to the child regions
        Status = CxlProtocolLibAssignChildAddresses (ChildMemoryRegion);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to assign address to child memory region: %r\n", __FUNCTION__, Status));
          goto CleanupAndReturn;
        }
      } else {
        // Leaf nodes get the aggregate interleave ways, and calculate the aggregate interleave granularity
        ChildMemoryRegion->InterleaveWays    = CxlMemoryRegion->InterleaveWays * CxlMemoryRegion->UpstreamInterleaveWays;
        ChildMemoryRegion->InterleaveGranule = (CxlMemoryRegion->InterleaveGranule * CxlMemoryRegion->InterleaveWays) / ChildMemoryRegion->InterleaveWays;
        // Note: The leaf node will have a "size" of Size * InterleaveWays when we program the HDM, but will only consume Size of DPA space.
      }
    }
  }

CleanupAndReturn:
  return Status;
}

/**
  Assign addresses to the CXL memory regions

  @return EFI_SUCCESS if the addresses were assigned successfully.

 */
EFI_STATUS
EFIAPI
CxlProtocolLibAssignAddressesToMemoryRegions (
  VOID
  )
{
  EFI_STATUS                                     Status;
  UINTN                                          CxlMemoryRegionHandleCount;
  EFI_HANDLE                                     *CxlMemoryRegionHandles = NULL;
  CXL_MEMORY_REGION                              *CxlMemoryRegion;
  UINTN                                          MemoryRegionIndex;
  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  *HostBridgeConfigurationProtocol;
  CXL_MEMORY_REGION                              *ChildMemoryRegion;

  // Get all CXL Memory Region protocols
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gNVIDIACxlMemoryRegionProtocolGuid,
                  NULL,
                  &CxlMemoryRegionHandleCount,
                  &CxlMemoryRegionHandles
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get CXL Memory Region Protocol handles - %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Iterate through all memory regions looking for the top level regions
  for (MemoryRegionIndex = 0; MemoryRegionIndex < CxlMemoryRegionHandleCount; MemoryRegionIndex++) {
    Status = gBS->HandleProtocol (
                    CxlMemoryRegionHandles[MemoryRegionIndex],
                    &gNVIDIACxlMemoryRegionProtocolGuid,
                    (VOID **)&CxlMemoryRegion
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get CXL Memory Region Protocol - %r. Skipping memory region.\n", __FUNCTION__, Status));
      continue;
    }

    // Skip invalid memory regions
    if (CxlMemoryRegion->Size == 0) {
      continue;
    }

    // Skip regions that have a parent - they are not top-level regions
    if (CxlMemoryRegion->ParentRegion != NULL) {
      continue;
    }

    // Get the host bridge configuration protocol
    HostBridgeConfigurationProtocol = NULL;
    ChildMemoryRegion               = CxlMemoryRegion;
    while (HostBridgeConfigurationProtocol == NULL) {
      Status = gBS->HandleProtocol (
                      ChildMemoryRegion->AssociatedCxlEntityHandle,
                      &gNVIDIAPciHostBridgeConfigurationProtocolGuid,
                      (VOID **)&HostBridgeConfigurationProtocol
                      );
      if (EFI_ERROR (Status)) {
        if (ChildMemoryRegion->ChildRegionCount == 0) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to get Host Bridge Configuration Protocol - %r\n", __FUNCTION__, Status));
          goto CleanupAndReturn;
        }

        ChildMemoryRegion = ChildMemoryRegion->ChildRegions[0];
        continue;
      }
    }

    if (CxlMemoryRegion->Attributes.Bits.HasType2Memory) {
      NV_ASSERT_RETURN (
        HostBridgeConfigurationProtocol->vCxlWindowBase != 0,
        { Status = EFI_DEVICE_ERROR;
          goto CleanupAndReturn;
        },
        "%a: vCXL window base is 0\n",
        __FUNCTION__
        );
      NV_ASSERT_RETURN (
        HostBridgeConfigurationProtocol->vCxlWindowSize >= CxlMemoryRegion->Size,
        { Status = EFI_DEVICE_ERROR;
          goto CleanupAndReturn;
        },
        "%a: vCXL window size is less than the memory region size\n",
        __FUNCTION__
        );
      CxlMemoryRegion->HostPhysicalAddress = HostBridgeConfigurationProtocol->vCxlWindowBase;
    } else {
      NV_ASSERT_RETURN (
        HostBridgeConfigurationProtocol->CxlWindowBase != 0,
        { Status = EFI_DEVICE_ERROR;
          goto CleanupAndReturn;
        },
        "%a: CXL window base is 0\n",
        __FUNCTION__
        );
      NV_ASSERT_RETURN (
        HostBridgeConfigurationProtocol->CxlWindowSize >= CxlMemoryRegion->Size,
        { Status = EFI_DEVICE_ERROR;
          goto CleanupAndReturn;
        },
        "%a: CXL window size is less than the memory region size\n",
        __FUNCTION__
        );
      CxlMemoryRegion->HostPhysicalAddress = HostBridgeConfigurationProtocol->CxlWindowBase;
    }

    CxlMemoryRegion->UpstreamInterleaveWays     = 1;
    CxlMemoryRegion->UpstreamInterleavePosition = 0;

    Status = CxlProtocolLibAssignChildAddresses (CxlMemoryRegion);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to assign address to memory region: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  }

CleanupAndReturn:
  FREE_NON_NULL (CxlMemoryRegionHandles);

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
PopulateGroupFromChildren (
  IN REGION_GROUP         *Group,
  IN CXL_ENTITY_PROTOCOL  *CxlEntity
  )
{
  EFI_STATUS         Status;
  UINT8              ChildIndex;
  UINT8              RegionIndex;
  CXL_MEMORY_REGION  *Region;

  if ((Group == NULL) || (CxlEntity == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Group or CxlEntity is NULL. Group: %p, CxlEntity: %p\n", __FUNCTION__, Group, CxlEntity));
    return EFI_INVALID_PARAMETER;
  }

  Status = ZeroGroup (Group);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to zero group. Group: %p, Status: %r\n", __FUNCTION__, Group, Status));
    return Status;
  }

  Group->ChildCount = CxlEntity->ChildCount;

  for (ChildIndex = 0; ChildIndex < Group->ChildCount; ChildIndex++) {
    if (CxlEntity->Children[ChildIndex] == NULL) {
      continue;
    }

    for (RegionIndex = 0; RegionIndex < CxlEntity->Children[ChildIndex]->MemoryRegionCount; RegionIndex++) {
      Status = gBS->HandleProtocol (CxlEntity->Children[ChildIndex]->MemoryRegionHandles[RegionIndex], &gNVIDIACxlMemoryRegionProtocolGuid, (VOID **)&Region);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to get region protocol. CxlEntity: %p, ChildIndex: %d, RegionIndex: %d, Status: %r\n", __FUNCTION__, CxlEntity, ChildIndex, RegionIndex, Status));
        return Status;
      }

      Status = AddRegionToChild (Group, Region, ChildIndex);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to add region to child. Group: %p, CxlEntity: %p, ChildIndex: %d, RegionIndex: %d, Status: %r\n", __FUNCTION__, Group, CxlEntity, ChildIndex, RegionIndex, Status));
        return Status;
      }
    }
  }

  return EFI_SUCCESS;
}

/**
  Create top-level regions for a Host Bridge entity.

  @param[in] CxlEntityProtocol  The Host Bridge entity protocol
  @param[in] MemoryRegions      Array of memory regions created for the Host Bridge
  @param[in] MemoryRegionCount  Number of memory regions

  @return EFI_STATUS
**/
EFI_STATUS
EFIAPI
CreateTopLevelRegionsForHostBridge (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN CXL_MEMORY_REGION    **MemoryRegions,
  IN UINT32               MemoryRegionCount
  )
{
  EFI_STATUS         Status;
  UINT32             Type2RegionCount     = 0;
  UINT32             OtherRegionCount     = 0;
  CXL_MEMORY_REGION  **Type2Regions       = NULL;
  CXL_MEMORY_REGION  **OtherRegions       = NULL;
  UINT32             Type2Index           = 0;
  UINT32             OtherIndex           = 0;
  UINT32             RegionIndex          = 0;
  CXL_MEMORY_REGION  *Type2CombinedRegion = NULL;
  CXL_MEMORY_REGION  *OtherCombinedRegion = NULL;

  // Count Type2 and non-Type2 regions
  for (UINT32 i = 0; i < MemoryRegionCount; i++) {
    if (MemoryRegions[i]->Attributes.Bits.HasType2Memory) {
      Type2RegionCount++;
    } else {
      OtherRegionCount++;
    }
  }

  // Create Type2 top-level region if there are Type2 regions
  if (Type2RegionCount > 0) {
    Type2Regions = AllocateZeroPool (Type2RegionCount * sizeof (CXL_MEMORY_REGION *));
    if (Type2Regions == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for Type2 regions array\n", __FUNCTION__));
      Status = EFI_OUT_OF_RESOURCES;
      goto CleanupAndReturn;
    }
  }

  // Create other top-level region if there are non-Type2 regions
  if (OtherRegionCount > 0) {
    OtherRegions = AllocateZeroPool (OtherRegionCount * sizeof (CXL_MEMORY_REGION *));
    if (OtherRegions == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for other regions array\n", __FUNCTION__));
      Status = EFI_OUT_OF_RESOURCES;
      goto CleanupAndReturn;
    }
  }

  // Collect regions
  Type2Index = 0;
  OtherIndex = 0;
  for (RegionIndex = 0; RegionIndex < MemoryRegionCount; RegionIndex++) {
    if (MemoryRegions[RegionIndex]->Attributes.Bits.HasType2Memory) {
      Type2Regions[Type2Index++] = MemoryRegions[RegionIndex];
    } else {
      OtherRegions[OtherIndex++] = MemoryRegions[RegionIndex];
    }
  }

  // Generate Type2 top-level region
  if (Type2RegionCount > 0) {
    Status = CombineRegions (NULL, 0, Type2Regions, Type2RegionCount, 1, &Type2CombinedRegion);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create Type2 top-level region: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    Status = gBS->InstallMultipleProtocolInterfaces (
                    &Type2CombinedRegion->SelfHandle,
                    &gNVIDIACxlMemoryRegionProtocolGuid,
                    Type2CombinedRegion,
                    NULL
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to install Type2 top-level memory region protocol: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  }

  // Generate other top-level region
  if (OtherRegionCount > 0) {
    Status = CombineRegions (NULL, 0, OtherRegions, OtherRegionCount, 1, &OtherCombinedRegion);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create other top-level region: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    Status = gBS->InstallMultipleProtocolInterfaces (
                    &OtherCombinedRegion->SelfHandle,
                    &gNVIDIACxlMemoryRegionProtocolGuid,
                    OtherCombinedRegion,
                    NULL
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to install other top-level memory region protocol: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  }

  Status = EFI_SUCCESS;

CleanupAndReturn:
  FREE_NON_NULL (Type2Regions);
  FREE_NON_NULL (OtherRegions);
  if (EFI_ERROR (Status)) {
    FREE_NON_NULL (Type2CombinedRegion);
    FREE_NON_NULL (OtherCombinedRegion);
  }

  return Status;
}

EFI_STATUS
EFIAPI
CxlProtocolLibGenerateMemoryRegions (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol
  )
{
  EFI_STATUS                              Status;
  CXL_MEMORY_REGION                       *CxlMemoryRegion;
  UINTN                                   MemoryRegionIndex;
  UINTN                                   ChildIndex;
  CXL_HDM_DECODER_CAPABILITY_REGISTER_V3  HdmDecoderCapability;
  UINT32                                  SupportedInterleaveWaysMask;
  UINT32                                  RangeInfoIndex;
  UINT32                                  DsmasIndex;
  UINT32                                  DsemtsIndex;
  CXL_MEMORY_REGION                       **MemoryRegions;
  UINT32                                  MemoryRegionCount;
  UINT32                                  MaxMemoryRegions;
  UINT64                                  HdmCapabilityBase;
  UINT8                                   ParentTargetPortNumber;

  if (CxlEntityProtocol == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  // Initialize variables
  MemoryRegions     = NULL;
  MemoryRegionCount = 0;
  CxlMemoryRegion   = NULL;

  // First, recursively generate memory regions for all children
  for (ChildIndex = 0; ChildIndex < CxlEntityProtocol->ChildCount; ChildIndex++) {
    if (CxlEntityProtocol->Children[ChildIndex] == NULL) {
      continue;
    }

    Status = CxlProtocolLibGenerateMemoryRegions (CxlEntityProtocol->Children[ChildIndex]);
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_ERROR,
        "%a: Failed to generate memory regions for child %d: %r\n",
        __FUNCTION__,
        ChildIndex,
        Status
        ));
      goto CleanupAndReturn;
    }
  }

  // Use the entity's HDM decoder count directly
  MaxMemoryRegions = CxlEntityProtocol->HdmDecoderCount;

  // Allocate memory for regions array
  MemoryRegions = AllocateZeroPool (MaxMemoryRegions * sizeof (CXL_MEMORY_REGION *));
  if (MemoryRegions == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for regions array\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  // Check if this is a leaf node (Type2 or Type3 device)
  if ((CxlEntityProtocol->Type == CXL_TYPE2_DEVICE) || (CxlEntityProtocol->Type == CXL_TYPE3_DEVICE)) {
    // Create leaf regions from the entity's already parsed RangeInfo
    for (RangeInfoIndex = 0; RangeInfoIndex < CxlEntityProtocol->RangeCount && MemoryRegionCount < MaxMemoryRegions; RangeInfoIndex++) {
      CXL_MEMORY_RANGE_INFO  *RangeInfo = &CxlEntityProtocol->RangeInfo[RangeInfoIndex];

      for (DsmasIndex = 0; DsmasIndex < RangeInfo->DsmasCount && MemoryRegionCount < MaxMemoryRegions; DsmasIndex++) {
        CXL_MEMORY_DSMAS_INFO  *DsmasInfo = &RangeInfo->DsmasInfo[DsmasIndex];

        // Check for unsupported DSMAS features
        if (DsmasInfo->Dsmas->Flags.Bits.InterconnectSpecificDynamicCapacityManagement) {
          DEBUG ((DEBUG_ERROR, "%a: Skipping DSMAS with InterconnectSpecificDynamicCapacityManagement bit set - unsupported configuration\n", __FUNCTION__));
          continue;
        }

        if (DsmasInfo->Dsmas->Flags.Bits.Sharable) {
          if (!DsmasInfo->Dsmas->Flags.Bits.HardwareManagedCoherency) {
            DEBUG ((DEBUG_ERROR, "%a: Skipping sharable DSMAS without HardwareManagedCoherency - unsupported configuration\n", __FUNCTION__));
            continue;
          }
        }

        for (DsemtsIndex = 0; DsemtsIndex < DsmasInfo->DsemtsCount && MemoryRegionCount < MaxMemoryRegions; DsemtsIndex++) {
          CXL_DSEMTS_INFO  *DsemtsInfo = &DsmasInfo->Dsemts[DsemtsIndex];

          // Create memory region
          CxlMemoryRegion = AllocateZeroPool (sizeof (CXL_MEMORY_REGION));
          if (CxlMemoryRegion == NULL) {
            DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for leaf region\n", __FUNCTION__));
            Status = EFI_OUT_OF_RESOURCES;
            goto CleanupAndReturn;
          }

          // Fill in basic information
          CxlMemoryRegion->AssociatedCxlEntityHandle = CxlEntityProtocol->Handle;
          CxlMemoryRegion->Size                      = DsemtsInfo->MemorySize; // Use DSEMTS size, not DSMAS size
          // DPA offset = DSMAS base + DSEMTS offset within DSMAS
          CxlMemoryRegion->DpaOffset        = DsmasInfo->Dsmas->DpaBase + DsemtsInfo->DpaOffsetFromDsmas;
          CxlMemoryRegion->InterleaveWays   = 1;
          CxlMemoryRegion->ChildRegionCount = 0;
          CxlMemoryRegion->ChildRegions     = NULL;
          CxlMemoryRegion->EfiMemoryType    = DsemtsInfo->EfiMemoryType;

          // Set supported interleave ways mask - bits 1, 2, 4, 8
          SupportedInterleaveWaysMask = BIT1 | BIT2 | BIT4 | BIT8; // 1, 2, 4, 8 way interleaving

          // Check for additional interleave support from HDM decoder capability
          if (CxlEntityProtocol->RegisterOffsets.ComponentRegisters != 0) {
            Status = CxlLibLocateCxlCachememCapability (CxlEntityProtocol->RegisterOffsets.ComponentRegisters, CXL_CACHE_MEM_CAPABILITY_ID_HDM_DECODER, &HdmCapabilityBase, NULL);
            if (EFI_ERROR (Status)) {
              DEBUG ((DEBUG_ERROR, "%a: Failed to locate CXL HDM decoder capability: %r\n", __FUNCTION__, Status));
              goto CleanupAndReturn;
            }

            Status = CxlLibReadHdmDecoderCapability (
                       HdmCapabilityBase,
                       (CXL_HDM_DECODER_CAPABILITY_REGISTER *)&HdmDecoderCapability
                       );
            if (EFI_ERROR (Status)) {
              DEBUG ((DEBUG_ERROR, "%a: Failed to read HDM decoder capability register: %r\n", __FUNCTION__, Status));
              goto CleanupAndReturn;
            }
          } else {
            DEBUG ((DEBUG_ERROR, "%a: No component registers found - unsupported configuration\n", __FUNCTION__));
            Status = EFI_DEVICE_ERROR;
            goto CleanupAndReturn;
          }

          if (HdmDecoderCapability.Bits.InterleaveWays3_6_12_Capable) {
            SupportedInterleaveWaysMask |= BIT3 | BIT6 | BIT12; // 3, 6, 12 way interleaving
          }

          if (HdmDecoderCapability.Bits.InterleaveWays16_Capable) {
            SupportedInterleaveWaysMask |= BIT16; // 16 way interleaving
          }

          CxlMemoryRegion->SupportedInterleaveWaysMask = SupportedInterleaveWaysMask;

          // Set A11To8 and A14To12 capabilities
          CxlMemoryRegion->A11To8Capable  = HdmDecoderCapability.Bits.InterleaveCapableA11to8;
          CxlMemoryRegion->A14To12Capable = HdmDecoderCapability.Bits.InterleaveCapableA14to12;

          // Set attributes using bitfields
          CxlMemoryRegion->Attributes.Uint16 = 0;

          if (DsmasInfo->Dsmas->Flags.Bits.NonVolatile) {
            CxlMemoryRegion->Attributes.Bits.Persistent = 1;
          } else {
            CxlMemoryRegion->Attributes.Bits.Volatile = 1;
          }

          // Always set HostOnlyCoherent, never set DeviceCoherent
          CxlMemoryRegion->Attributes.Bits.HostOnlyCoherent = 1;

          if (DsmasInfo->Dsmas->Flags.Bits.ReadOnly) {
            CxlMemoryRegion->Attributes.Bits.ReadOnly    = 1;
            CxlMemoryRegion->SupportedInterleaveWaysMask = 1; // Can't interleave read-only regions
          }

          if (CxlEntityProtocol->Type == CXL_TYPE2_DEVICE) {
            CxlMemoryRegion->Attributes.Bits.HasType2Memory           = 1;
            CxlMemoryRegion->Attributes.Bits.FixedDeviceConfiguration = 1;
            CxlMemoryRegion->SupportedInterleaveWaysMask              = 1; // Can't interleave Type2 regions
          }

          // Set EFI memory attributes from the parsed info
          CxlMemoryRegion->EfiMemoryAttributes = DsemtsInfo->EfiMemoryAttributes;

          // Add EFI_MEMORY_UCE bit if HardwareManagedCoherency is set
          if (DsmasInfo->Dsmas->Flags.Bits.HardwareManagedCoherency) {
            CxlMemoryRegion->EfiMemoryAttributes |= EFI_MEMORY_UCE;
          }

          // Set interleave granularity from range info
          CxlMemoryRegion->InterleaveGranule = RangeInfo->DesiredInterleaveGranularity;

          // Parse DSLBIS from CDAT to populate NumaDistanceBases and NumaDistances
          if (CxlEntityProtocol->Cdat != NULL) {
            // Find all DSLBIS entries for this DSMAS
            CDAT_STRUCTURE_HEADER  *DslbisStructure = NULL;
            CDAT_STRUCTURE_HEADER  *NextStructure   = NULL;

            while (!EFI_ERROR (
                      CdatLibLocateDslbisHandle (
                        CxlEntityProtocol->Cdat,
                        DsmasInfo->Dsmas->DsmadHandle,
                        &DslbisStructure,
                        &NextStructure
                        )
                      ))
            {
              DSLBIS_STRUCTURE  *Dslbis = (DSLBIS_STRUCTURE *)DslbisStructure;

              // Populate NUMA information based on DSLBIS data type
              switch (Dslbis->DataType) {
                case LBIS_DATA_TYPE_ACCESS_LATENCY:
                  CxlMemoryRegion->NumaDistanceBases.ReadLatencyBase  = Dslbis->EntryBaseUnit;
                  CxlMemoryRegion->NumaDistanceBases.WriteLatencyBase = Dslbis->EntryBaseUnit;
                  CxlMemoryRegion->NumaDistances.ReadLatency          = Dslbis->Entry.Type1.IngressToInitiator;
                  CxlMemoryRegion->NumaDistances.WriteLatency         = Dslbis->Entry.Type1.IngressToInitiator;
                  break;
                case LBIS_DATA_TYPE_READ_LATENCY:
                  CxlMemoryRegion->NumaDistanceBases.ReadLatencyBase = Dslbis->EntryBaseUnit;
                  CxlMemoryRegion->NumaDistances.ReadLatency         = Dslbis->Entry.Type1.IngressToInitiator;
                  break;
                case LBIS_DATA_TYPE_WRITE_LATENCY:
                  CxlMemoryRegion->NumaDistanceBases.WriteLatencyBase = Dslbis->EntryBaseUnit;
                  CxlMemoryRegion->NumaDistances.WriteLatency         = Dslbis->Entry.Type1.IngressToInitiator;
                  break;
                case LBIS_DATA_TYPE_ACCESS_BANDWIDTH:
                  CxlMemoryRegion->NumaDistanceBases.ReadBandwidthBase  = Dslbis->EntryBaseUnit;
                  CxlMemoryRegion->NumaDistanceBases.WriteBandwidthBase = Dslbis->EntryBaseUnit;
                  CxlMemoryRegion->NumaDistances.ReadBandwidth          = Dslbis->Entry.Type1.IngressToInitiator;
                  CxlMemoryRegion->NumaDistances.WriteBandwidth         = Dslbis->Entry.Type1.IngressToInitiator;
                  break;
                case LBIS_DATA_TYPE_READ_BANDWIDTH:
                  CxlMemoryRegion->NumaDistanceBases.ReadBandwidthBase = Dslbis->EntryBaseUnit;
                  CxlMemoryRegion->NumaDistances.ReadBandwidth         = Dslbis->Entry.Type1.IngressToInitiator;
                  break;
                case LBIS_DATA_TYPE_WRITE_BANDWIDTH:
                  CxlMemoryRegion->NumaDistanceBases.WriteBandwidthBase = Dslbis->EntryBaseUnit;
                  CxlMemoryRegion->NumaDistances.WriteBandwidth         = Dslbis->Entry.Type1.IngressToInitiator;
                  break;
                default:
                  // For other data types, use default values
                  break;
              }

              // Continue searching for more DSLBIS entries for this DSMAS
              DslbisStructure = NextStructure;
            }
          }

          // The device is attached to a RP/DSP which acts as a passthrough, so the Region's ParentTargetPortNumber is the RP/DSP's ParentPortNumber
          CxlMemoryRegion->ParentTargetPortNumber = CxlEntityProtocol->Parent->ParentPortNumber;

          MemoryRegions[MemoryRegionCount++] = CxlMemoryRegion;
          CxlMemoryRegion                    = NULL; // MemoryRegions owns the allocated memory now
        }
      }
    }
  } else if ((CxlEntityProtocol->Type == CXL_ROOT_PORT) || (CxlEntityProtocol->Type == CXL_DOWNSTREAM_PORT)) {
    // Root Ports and Downstream Ports are pass-through entities
    // Since they have at most one child, we can simply point to that child's region array
    if (CxlEntityProtocol->ChildCount == 1) {
      CXL_ENTITY_PROTOCOL  *ChildEntity = CxlEntityProtocol->Children[0];
      CxlEntityProtocol->MemoryRegionCount   = ChildEntity->MemoryRegionCount;
      CxlEntityProtocol->MemoryRegionHandles = ChildEntity->MemoryRegionHandles;
    } else {
      ASSERT (CxlEntityProtocol->ChildCount == 0);
      CxlEntityProtocol->MemoryRegionCount   = 0;
      CxlEntityProtocol->MemoryRegionHandles = NULL;
    }

    Status = EFI_SUCCESS;
    goto CleanupAndReturn;
  } else {
    // Create a group of all child regions
    REGION_GROUP  UnassignedChildRegionsGroup = { 0 };
    UINT32        RemainingRegionSlots;

    Status = PopulateGroupFromChildren (&UnassignedChildRegionsGroup, CxlEntityProtocol);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create group from children: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    MemoryRegionCount    = 0;
    RemainingRegionSlots = MaxMemoryRegions;

    if (CxlEntityProtocol->Parent != NULL) {
      ParentTargetPortNumber = CxlEntityProtocol->Parent->ParentPortNumber;
    } else {
      ParentTargetPortNumber = 0;
    }

    Status = CreateInterleaveRegions (CxlEntityProtocol->Handle, ParentTargetPortNumber, &UnassignedChildRegionsGroup, &MemoryRegions[MemoryRegionCount], &RemainingRegionSlots);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create interleave regions: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    MemoryRegionCount = (MaxMemoryRegions - RemainingRegionSlots);

    // DEBUG
    for (int i = 0; i < MemoryRegionCount; i++) {
      if (MemoryRegions[i] != NULL) {
        DEBUG ((DEBUG_VERBOSE, "%a: After CreateInterleaveRegions: Memory Region %u has size 0x%lx, SelfHandle: %p\n", __FUNCTION__, i, MemoryRegions[i]->Size, MemoryRegions[i]->SelfHandle));
      }
    }

    // Now implement combining logic for remaining regions
    Status = CreateCombinedRegions (CxlEntityProtocol->Handle, ParentTargetPortNumber, &UnassignedChildRegionsGroup, &MemoryRegions[MemoryRegionCount], &RemainingRegionSlots);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create combined regions: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    // Update the entity's memory regions
    MemoryRegionCount = MaxMemoryRegions - RemainingRegionSlots;

    // DEBUG
    for (int i = 0; i < MemoryRegionCount; i++) {
      if (MemoryRegions[i] != NULL) {
        DEBUG ((DEBUG_VERBOSE, "%a: After CreateCombinedRegions: Memory Region %u has size 0x%lx, SelfHandle: %p\n", __FUNCTION__, i, MemoryRegions[i]->Size, MemoryRegions[i]->SelfHandle));
      }
    }
  }

  CxlEntityProtocol->MemoryRegionCount   = MemoryRegionCount;
  CxlEntityProtocol->MemoryRegionHandles = AllocateZeroPool (MemoryRegionCount * sizeof (EFI_HANDLE));
  if (CxlEntityProtocol->MemoryRegionHandles == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for entity memory regions array\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  // Install and document the new memory regions for this entity
  DEBUG ((DEBUG_VERBOSE, "%a: Installing %u memory regions for %s\n", __FUNCTION__, MemoryRegionCount, CxlEntityProtocol->Name));
  for (MemoryRegionIndex = 0; MemoryRegionIndex < MemoryRegionCount; MemoryRegionIndex++) {
    if (MemoryRegions[MemoryRegionIndex] == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Memory Region %u is NULL, skipping\n", __FUNCTION__, MemoryRegionIndex));
      continue;
    }

    DEBUG ((DEBUG_VERBOSE, "%a: Memory Region %u has size 0x%lx, SelfHandle: %p\n", __FUNCTION__, MemoryRegionIndex, MemoryRegions[MemoryRegionIndex]->Size, MemoryRegions[MemoryRegionIndex]->SelfHandle));
    Status = gBS->InstallMultipleProtocolInterfaces (
                    &MemoryRegions[MemoryRegionIndex]->SelfHandle,
                    &gNVIDIACxlMemoryRegionProtocolGuid,
                    MemoryRegions[MemoryRegionIndex],
                    NULL
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to install memory region protocol: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    CxlEntityProtocol->MemoryRegionHandles[MemoryRegionIndex] = MemoryRegions[MemoryRegionIndex]->SelfHandle;
  }

  // Create top-level regions for Host Bridge entities
  if ((CxlEntityProtocol->Type == CXL_HOST_BRIDGE) && (MemoryRegionCount > 0)) {
    Status = CreateTopLevelRegionsForHostBridge (CxlEntityProtocol, MemoryRegions, MemoryRegionCount);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create top-level regions for Host Bridge: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  }

CleanupAndReturn:
  if (EFI_ERROR (Status)) {
    // Clean up any created regions
    for (MemoryRegionIndex = 0; MemoryRegionIndex < MemoryRegionCount; MemoryRegionIndex++) {
      if ((MemoryRegions != NULL) && (MemoryRegions[MemoryRegionIndex] != NULL)) {
        if (MemoryRegions[MemoryRegionIndex]->SelfHandle != NULL) {
          gBS->UninstallMultipleProtocolInterfaces (
                 MemoryRegions[MemoryRegionIndex]->SelfHandle,
                 &gNVIDIACxlMemoryRegionProtocolGuid,
                 MemoryRegions[MemoryRegionIndex],
                 NULL
                 );
        }

        FREE_NON_NULL (MemoryRegions[MemoryRegionIndex]->ChildRegions);
        FREE_NON_NULL (MemoryRegions[MemoryRegionIndex]);
      }
    }
  }

  FREE_NON_NULL (CxlMemoryRegion);
  FREE_NON_NULL (MemoryRegions);

  return Status;
}

/**
  Set the Event Interrupt Policy.

  @param[in] CxlEntityProtocol    The protocol whose Event Interrupt Policy to set.
  @param[in] PciIo                The PCI I/O protocol.
  @param[in] EventInterruptPolicy The Event Interrupt Policy to set.

  @retval EFI_SUCCESS            Successfully set the Event Interrupt Policy.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol and PciIo are NULL or EventInterruptPolicy is invalid.
  @retval EFI_DEVICE_ERROR       Failed to set the Event Interrupt Policy.
  @retval EFI_UNSUPPORTED        This device might not support device registers.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibSetEventInterruptPolicy (
  IN CXL_ENTITY_PROTOCOL                       *CxlEntityProtocol OPTIONAL,
  IN EFI_PCI_IO_PROTOCOL                       *PciIo OPTIONAL,
  IN CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD  *EventInterruptPolicy
  )
{
  EFI_STATUS                                Status;
  UINT64                                    DeviceRegistersBase;
  UINT64                                    PrimaryMailboxHeaderAddress;
  INT8                                      PrimaryMailboxVersion;
  PCIE_MCAP_HEADER_REGISTER                 PrimaryMailboxHeader;
  UINT64                                    PrimaryMailboxRegistersBase;
  INT8                                      DeviceStatusRegistersVersion;
  CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD  EventInterruptPolicyOut;

  if ((CxlEntityProtocol == NULL) && (PciIo == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: CxlEntityProtocol and PciIo are NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (EventInterruptPolicy == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: EventInterruptPolicy is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (PciIo == NULL) {
    Status = gBS->HandleProtocol (
                    CxlEntityProtocol->Handle,
                    &gEfiPciIoProtocolGuid,
                    (VOID **)&PciIo
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get PciIo - %r\n", __FUNCTION__, Status));
      return Status;
    }
  }

  // Note: CXL spec says to prefer the PciIo method, but if we already have the address from the CXL entity protocol that's faster
  DeviceRegistersBase = 0;
  if ((CxlEntityProtocol != NULL) && (CxlEntityProtocol->RegisterOffsets.DeviceRegisters != 0)) {
    DeviceRegistersBase = CxlEntityProtocol->RegisterOffsets.DeviceRegisters;
    DEBUG ((DEBUG_VERBOSE, "%a: Using CXL Entity Protocol to get Primary Mailbox base. DeviceRegistersBase = 0x%lx\n", __FUNCTION__, DeviceRegistersBase));
  } else {
    Status = PcieLibLocateMmioRegisterBlock (PciIo, PCIE_MBRL_REGISTER_BLOCK_MCAP_ID, &DeviceRegistersBase);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to locate Device Registers register Block: %r\n", __FUNCTION__, Status));
      if (Status == EFI_NOT_FOUND) {
        // Can't find MBRL and didn't find the register locator entry for Device registers, so might be CXL 2.0 device
        DEBUG ((DEBUG_ERROR, "%a: This device might not support device registers (eg. CXL 2.0 device).\n", __FUNCTION__));
        return EFI_UNSUPPORTED;
      }

      return Status;
    }
  }

  DEBUG ((DEBUG_VERBOSE, "%a: DeviceRegistersBase = 0x%lx\n", __FUNCTION__, DeviceRegistersBase));

  Status = CxlLibLocateCxlDeviceCapabilityHeader (PciIo, DeviceRegistersBase, CXL_DEVICE_CAPABILITY_ID_PRIMARY_MAILBOX, PCIE_MCAP_ARRAY_REGISTER_TYPE_INFERRED, &PrimaryMailboxHeaderAddress, &PrimaryMailboxVersion);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate Primary Mailbox header: %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (PrimaryMailboxVersion < PCIE_MCAP_PRIMARY_MAILBOX_REGISTERS_VERSION) {
    DEBUG ((DEBUG_ERROR, "%a: Primary Mailbox version %d is not supported. Need version %d or higher\n", __FUNCTION__, PrimaryMailboxVersion, PCIE_MCAP_PRIMARY_MAILBOX_REGISTERS_VERSION));
    return EFI_UNSUPPORTED;
  }

  MmioReadBuffer32 (PrimaryMailboxHeaderAddress, sizeof (PrimaryMailboxHeader), &PrimaryMailboxHeader.Uint32[0]);

  DEBUG_CODE_BEGIN ();
  {
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Bits.McapId = 0x%x\n", __FUNCTION__, PrimaryMailboxHeader.Bits.McapId));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Bits.McapVersion = 0x%x\n", __FUNCTION__, PrimaryMailboxHeader.Bits.McapVersion));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Bits.McapOffset = 0x%lx\n", __FUNCTION__, PrimaryMailboxHeader.Bits.McapOffset));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Bits.McapLength = 0x%lx\n", __FUNCTION__, PrimaryMailboxHeader.Bits.McapLength));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Bits.McapVendorId = 0x%x\n", __FUNCTION__, PrimaryMailboxHeader.Bits.McapVendorId));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Bits.Reserved2 = 0x%x\n", __FUNCTION__, PrimaryMailboxHeader.Bits.Reserved2));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Uint32[0] = 0x%lx\n", __FUNCTION__, PrimaryMailboxHeader.Uint32[0]));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Uint32[1] = 0x%lx\n", __FUNCTION__, PrimaryMailboxHeader.Uint32[1]));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Uint32[2] = 0x%lx\n", __FUNCTION__, PrimaryMailboxHeader.Uint32[2]));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxHeader.Uint32[3] = 0x%lx\n", __FUNCTION__, PrimaryMailboxHeader.Uint32[3]));
  }
  DEBUG_CODE_END ();

  PrimaryMailboxRegistersBase = PrimaryMailboxHeader.Bits.McapOffset + DeviceRegistersBase;

  DEBUG_CODE_BEGIN ();
  {
    MMB_MAILBOX_REGISTERS  PrimaryMailboxRegisters;
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxRegistersBase = 0x%lx (0x%lx + 0x%lx)\n", __FUNCTION__, PrimaryMailboxRegistersBase, PrimaryMailboxHeader.Bits.McapOffset, DeviceRegistersBase));
    PrimaryMailboxRegisters.Capabilities.Uint32            = MmioRead32 (PrimaryMailboxRegistersBase + OFFSET_OF (MMB_MAILBOX_REGISTERS, Capabilities));
    PrimaryMailboxRegisters.Control.Uint32                 = MmioRead32 (PrimaryMailboxRegistersBase + OFFSET_OF (MMB_MAILBOX_REGISTERS, Control));
    PrimaryMailboxRegisters.Command.Uint64                 = MmioRead64 (PrimaryMailboxRegistersBase + OFFSET_OF (MMB_MAILBOX_REGISTERS, Command));
    PrimaryMailboxRegisters.Status.Uint64                  = MmioRead64 (PrimaryMailboxRegistersBase + OFFSET_OF (MMB_MAILBOX_REGISTERS, Status));
    PrimaryMailboxRegisters.BackgroundCommandStatus.Uint64 = MmioRead64 (PrimaryMailboxRegistersBase + OFFSET_OF (MMB_MAILBOX_REGISTERS, BackgroundCommandStatus));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxRegisters.Capabilities.Uint32 = 0x%lx\n", __FUNCTION__, PrimaryMailboxRegisters.Capabilities.Uint32));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxRegisters.Control.Uint32 = 0x%lx\n", __FUNCTION__, PrimaryMailboxRegisters.Control.Uint32));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxRegisters.Command.Uint64 = 0x%lx\n", __FUNCTION__, PrimaryMailboxRegisters.Command.Uint64));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxRegisters.Status.Uint64 = 0x%lx\n", __FUNCTION__, PrimaryMailboxRegisters.Status.Uint64));
    DEBUG ((DEBUG_VERBOSE, "%a: PrimaryMailboxRegisters.BackgroundCommandStatus.Uint64 = 0x%lx\n", __FUNCTION__, PrimaryMailboxRegisters.BackgroundCommandStatus.Uint64));
  }
  DEBUG_CODE_END ();

  Status = CxlLibLocateCxlDeviceCapabilityHeader (PciIo, DeviceRegistersBase, CXL_DEVICE_CAPABILITY_ID_DEVICE_STATUS, PCIE_MCAP_ARRAY_REGISTER_TYPE_INFERRED, NULL, &DeviceStatusRegistersVersion);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate Device Status Registers header to get version: %r\n", __FUNCTION__, Status));
    return Status;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: DeviceStatusRegistersVersion = %u\n", __FUNCTION__, DeviceStatusRegistersVersion));

  Status = CxlLibSetEventLogInterruptPolicy (PrimaryMailboxRegistersBase, DeviceStatusRegistersVersion, EventInterruptPolicy);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to write Event Log Interrupt Policy: %r\n", __FUNCTION__, Status));
  }

  DEBUG_CODE_BEGIN ();
  EFI_STATUS  CheckStatus;

  CheckStatus = CxlLibGetEventLogInterruptPolicy (PrimaryMailboxRegistersBase, DeviceStatusRegistersVersion, &EventInterruptPolicyOut);
  if (EFI_ERROR (CheckStatus)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get Event Log Interrupt Policy: %r\n", __FUNCTION__, CheckStatus));
  } else {
    //
    // Compare low 2 bits (CXL_EVENT_LOG_INTERRUPT_MODE) only; the device may assign
    // FwInterruptMessageNumber independently of what firmware wrote.
    // For Device Status v1, GET payload omits Dynamic Capacity (see
    // CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD_SIZE_VERSION_1); do not compare that field.
    // Dynamic Capacity exists starting Device Status Registers version 2 (CXL spec).
    //
    if (((EventInterruptPolicy->InformationalEventLogInterruptSettings.Uint8 & 0x3U) !=
         (EventInterruptPolicyOut.InformationalEventLogInterruptSettings.Uint8 & 0x3U)) ||
        ((EventInterruptPolicy->WarningEventLogInterruptSettings.Uint8 & 0x3U) !=
         (EventInterruptPolicyOut.WarningEventLogInterruptSettings.Uint8 & 0x3U)) ||
        ((EventInterruptPolicy->FailureEventLogInterruptSettings.Uint8 & 0x3U) !=
         (EventInterruptPolicyOut.FailureEventLogInterruptSettings.Uint8 & 0x3U)) ||
        ((EventInterruptPolicy->FatalEventLogInterruptSettings.Uint8 & 0x3U) !=
         (EventInterruptPolicyOut.FatalEventLogInterruptSettings.Uint8 & 0x3U)) ||
        ((DeviceStatusRegistersVersion >= 2) &&
         ((EventInterruptPolicy->DynamicCapacityEventLogInterruptSettings.Uint8 & 0x3U) !=
          (EventInterruptPolicyOut.DynamicCapacityEventLogInterruptSettings.Uint8 & 0x3U))))
    {
      DEBUG ((DEBUG_ERROR, "%a: Event Log Interrupt Policy mismatch (InterruptMode)\n", __FUNCTION__));
      DEBUG ((DEBUG_ERROR, "%a: IN  Event Interrupt Policy.InformationalEventLogInterruptSettings.InterruptMode:   %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicy->InformationalEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_ERROR, "%a: IN  Event Interrupt Policy.WarningEventLogInterruptSettings.InterruptMode:         %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicy->WarningEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_ERROR, "%a: IN  Event Interrupt Policy.FailureEventLogInterruptSettings.InterruptMode:         %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicy->FailureEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_ERROR, "%a: IN  Event Interrupt Policy.FatalEventLogInterruptSettings.InterruptMode:           %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicy->FatalEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_ERROR, "%a: OUT Event Interrupt Policy.InformationalEventLogInterruptSettings.InterruptMode:   %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.InformationalEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_ERROR, "%a: OUT Event Interrupt Policy.WarningEventLogInterruptSettings.InterruptMode:         %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.WarningEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_ERROR, "%a: OUT Event Interrupt Policy.FailureEventLogInterruptSettings.InterruptMode:         %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.FailureEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_ERROR, "%a: OUT Event Interrupt Policy.FatalEventLogInterruptSettings.InterruptMode:           %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.FatalEventLogInterruptSettings.Uint8 & 0x3U)));
      if (DeviceStatusRegistersVersion >= 2) {
        DEBUG ((DEBUG_ERROR, "%a: IN  Event Interrupt Policy.DynamicCapacityEventLogInterruptSettings.InterruptMode: %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicy->DynamicCapacityEventLogInterruptSettings.Uint8 & 0x3U)));
        DEBUG ((DEBUG_ERROR, "%a: OUT Event Interrupt Policy.DynamicCapacityEventLogInterruptSettings.InterruptMode: %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.DynamicCapacityEventLogInterruptSettings.Uint8 & 0x3U)));
      }
    } else {
      DEBUG ((DEBUG_VERBOSE, "%a: Event Log Interrupt Policy match (InterruptMode)\n", __FUNCTION__));
      DEBUG ((DEBUG_VERBOSE, "%a: OUT Event Interrupt Policy.InformationalEventLogInterruptSettings.InterruptMode:   %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.InformationalEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_VERBOSE, "%a: OUT Event Interrupt Policy.WarningEventLogInterruptSettings.InterruptMode:         %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.WarningEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_VERBOSE, "%a: OUT Event Interrupt Policy.FailureEventLogInterruptSettings.InterruptMode:         %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.FailureEventLogInterruptSettings.Uint8 & 0x3U)));
      DEBUG ((DEBUG_VERBOSE, "%a: OUT Event Interrupt Policy.FatalEventLogInterruptSettings.InterruptMode:           %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.FatalEventLogInterruptSettings.Uint8 & 0x3U)));
      if (DeviceStatusRegistersVersion >= 2) {
        DEBUG ((DEBUG_VERBOSE, "%a: OUT Event Interrupt Policy.DynamicCapacityEventLogInterruptSettings.InterruptMode: %u\n", __FUNCTION__, (UINT32)(EventInterruptPolicyOut.DynamicCapacityEventLogInterruptSettings.Uint8 & 0x3U)));
      }
    }
  }

  DEBUG_CODE_END ();

  return Status;
}

/**
  Update the fabric routing to allow for all the plugged devices to be routed

  @retval EFI_SUCCESS            Successfully updated the fabric routing.
  @retval Others                 Other error.
**/
EFI_STATUS
EFIAPI
CxlProtocolLibUpdateFabricRouting (
  VOID
  )
{
  EFI_STATUS                                     Status;
  UINTN                                          HostBridgeCount;
  EFI_HANDLE                                     *HostBridgeConfigurationHandles;
  UINTN                                          HostBridgeIndex;
  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  **HostBridgeConfigurationPointers;
  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  *HostBridgeConfiguration;
  UINT64                                         CxlWindowPluggedSize = 0;
  UINT64                                         CxlWindowSize        = 0;
  BOOLEAN                                        NeedToResizeWindows  = FALSE;

  // Get Host Bridge handles
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gNVIDIAPciHostBridgeConfigurationProtocolGuid,
                  NULL,
                  &HostBridgeCount,
                  &HostBridgeConfigurationHandles
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate Host Bridge Configuration: %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Get Host Bridge protocols & count up sizes
  HostBridgeConfigurationPointers = AllocateZeroPool (HostBridgeCount * sizeof (NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL *));
  if (HostBridgeConfigurationPointers == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for Host Bridge Configuration Pointers: %r\n", __FUNCTION__, Status));
    return EFI_OUT_OF_RESOURCES;
  }

  for (HostBridgeIndex = 0; HostBridgeIndex < HostBridgeCount; HostBridgeIndex++) {
    Status = gBS->HandleProtocol (
                    HostBridgeConfigurationHandles[HostBridgeIndex],
                    &gNVIDIAPciHostBridgeConfigurationProtocolGuid,
                    (VOID **)&HostBridgeConfiguration
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Host Bridge Configuration for Host Bridge %d: %r\n", __FUNCTION__, HostBridgeIndex, Status));
      goto CleanupAndReturn;
    }

    HostBridgeConfigurationPointers[HostBridgeIndex] = HostBridgeConfiguration;

    if (HostBridgeConfiguration->CxlWindowPluggedSize > HostBridgeConfiguration->CxlWindowSize) {
      NeedToResizeWindows = TRUE;
    }

    CxlWindowPluggedSize += HostBridgeConfiguration->CxlWindowPluggedSize;
    CxlWindowSize        += HostBridgeConfiguration->CxlWindowSize;
  }

  // Resize the windows if needed
  if (NeedToResizeWindows) {
    // JDS TODO - need to actually resize the windows via BCT here
    DEBUG ((DEBUG_ERROR, "%a: JDS TODO - Need to resize the windows to accommodate the plugged devices\n", __FUNCTION__));
  }

  DEBUG ((DEBUG_INFO, "%a: Current total CXL window plugged size = 0x%lx, window size = 0x%lx\n", __FUNCTION__, CxlWindowPluggedSize, CxlWindowSize));

CleanupAndReturn:
  FREE_NON_NULL (HostBridgeConfigurationPointers);
  FREE_NON_NULL (HostBridgeConfigurationHandles);
  return Status;
}
