/** @file

  Numa Information Library

  SPDX-FileCopyrightText: Copyright (c) 2024-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef NUMA_INFO_LIB__
#define NUMA_INFO_LIB__

#include <Uefi/UefiBaseType.h>
#include <IndustryStandard/Acpi.h>

typedef enum {
  NUMA_INFO_TYPE_CPU,
  NUMA_INFO_TYPE_GPU,
  NUMA_INFO_TYPE_PCIE,
  NUMA_INFO_TYPE_HV,
  NUMA_INFO_TYPE_MAX
} NUMA_INFO_TYPE;

typedef struct {
  UINT32                        ProximityDomain;
  UINT32                        SocketId;
  NUMA_INFO_TYPE                DeviceType;
  UINT8                         DeviceHandleType;
  EFI_ACPI_6_6_DEVICE_HANDLE    DeviceHandle;
  BOOLEAN                       InitiatorDomain;
  BOOLEAN                       TargetDomain;
  BOOLEAN                       IsPort;
  EFI_HANDLE                    EfiHandle;
} NUMA_INFO_DOMAIN_INFO;

typedef struct {
  UINT64    ReadLatencyBase;
  UINT64    WriteLatencyBase;
  UINT64    ReadBandwidthBase;
  UINT64    WriteBandwidthBase;
} NUMA_DISTANCE_BASES;

typedef struct {
  UINT16    ReadLatency;
  UINT16    WriteLatency;
  UINT16    ReadBandwidth;
  UINT16    WriteBandwidth;
} NUMA_DISTANCES;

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
  );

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
  );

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
  );

#endif
