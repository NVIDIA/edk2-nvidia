/** @file
  C2C Infrastructure Library header

  This library provides infrastructure for c2c initialization.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __C2C_INFRA_LIB_H__
#define __C2C_INFRA_LIB_H__

#include <Uefi.h>
#include <Library/CommonC2cLib.h>
#include <Protocol/C2CNodeProtocol.h>
#include <Protocol/PciRootBridgeConfigurationIo.h>

typedef struct {
  NVIDIA_GPU_MEMORY_ID    GpuMemoryId;
  UINT32                  GpuMemoryProximityDomainStart;
  UINT32                  GpuMemoryNumProximityDomains;
  EFI_PHYSICAL_ADDRESS    GpuMemoryBaseAddress;
  UINT64                  GpuMemoryLength;
} NVDA_GPU_MEMORY_INFO;

/**
  Determine if C2C initialization is required for the current boot.

  The decision is platform/configuration dependent and may consider
  platform type, policy, and connectivity settings.

  @retval TRUE   C2C initialization should be performed.
  @retval FALSE  C2C initialization is not required.
**/
BOOLEAN
EFIAPI
C2cInitRequired (
  VOID
  );

/**
  Get the GPU memory information for a given (Socket, SEGMENT_CTLR, Root Port).

  Returns the base address, size, proximity domain start and number of
  proximity domains of the GPU memory window wired to the specified tuple.
  The mapping source and valid index ranges are platform-specific; callers
  must pass indices valid for the platform.

  @param[in]  Socket           Socket index.
  @param[in]  SegmentCtlrId          SEGMENT_CTLR index.
  @param[in]  RpId             Root Port index.
  @param[out] GpuMemoryRegion  On success, receives GPU memory base and size.

  @retval EFI_SUCCESS           Mapping found and `GpuMemoryRegion` populated.
  @retval EFI_INVALID_PARAMETER Any input is invalid or NULL where required.
  @retval EFI_NOT_FOUND         No GPU mapped to the given Socket/SEGMENT_CTLR/RP.
**/
EFI_STATUS
EFIAPI
C2cGetGpuMemoryInfo (
  IN  UINT32                Socket,
  IN  UINT32                SegmentCtlrId,
  IN  UINT32                RpId,
  OUT NVDA_GPU_MEMORY_INFO  *GpuMemoryInfo
  );

/**
  Determine the C2C partition for a given (Socket, SEGMENT_CTLR, Root Port) and
  return the corresponding link-enable mask.

  Selects the partition corresponding to the GPU wiring for the specified
  tuple. Also returns a link-enable mask for the selected partition. If both
  partitions are selected, the mask encodes both partitions (lower bits for
  partition 0, upper bits for partition 1). Exact bit layout is
  platform-defined.

  @param[in]  Socket         Socket index.
  @param[in]  SegmentCtlrId        SEGMENT_CTLR index.
  @param[in]  RpId           Root Port index.
  @param[out] Partition      On success, receives the selected partition.
  @param[out] LinkEnableMask On success, receives the link-enable mask.

  @retval EFI_SUCCESS           Partition (and mask) identified and returned.
  @retval EFI_INVALID_PARAMETER Any input is invalid or NULL where required.
  @retval EFI_NOT_FOUND         No matching partition for the present wiring.
**/
EFI_STATUS
EFIAPI
C2cGetPartition (
  IN  UINT32              Socket,
  IN  UINT32              SegmentCtlrId,
  IN  UINT32              RpId,
  OUT MRQ_C2C_PARTITIONS  *Partition,
  OUT UINT32              *LinkEnableMask
  );

/**
  Check if the C2C connection for a given (Socket, SEGMENT_CTLR) is configured
  as REMOTE_CPU mode.

  Examines the connectivity mode for the specified SEGMENT_CTLR and returns TRUE if it is configured
  for SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR_CPU or SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR_CPU_PCIE_EP.

  @param[in]  Socket   Socket index (0..T410_MAX_SOCKETS-1).
  @param[in]  SegmentCtlrId  SEGMENT_CTLR index (0..T410_MAX_SEGMENT_CTLR_PER_SOCKET-1).

  @retval TRUE   The SEGMENT_CTLR either fully or partially is configured for REMOTE_CPU mode.
  @retval FALSE  The SEGMENT_CTLR is not configured for REMOTE_CPU mode, or parameters are invalid.
**/
BOOLEAN
EFIAPI
C2cIsRemoteCpuConnection (
  IN  UINT32  Socket,
  IN  UINT32  SegmentCtlrId
  );

#endif // __C2C_INFRA_LIB_H__
