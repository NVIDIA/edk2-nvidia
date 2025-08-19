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

typedef struct {
  EFI_PHYSICAL_ADDRESS    GpuMemoryBaseAddress;
  UINT64                  GpuMemoryLength;
} NVDA_GPU_MEMORY_REGION;

/**
  Determine if C2C initialization is required for the current platform/configuration.

  This function evaluates platform state (e.g., connectivity mode scratch register)
  to decide if C2C link initialization should be performed.

  @retval TRUE   C2C initialization is required.
  @retval FALSE  C2C initialization is not required.
**/
BOOLEAN
EFIAPI
C2cInitRequired (
  VOID
  );

/**
  Get the GPU memory region corresponding to a given Socket/SEGMENT_CTLR/RP.

  This function determines which GPU (0-3) is connected to the specified
  `SegmentCtlrId` and root port `RpId` on a given `Socket`, and returns the
  associated GPU memory base and size.

  - If C2C initialization is required (GRS mode indicates 1GPU/2GPU), the
    mapping is derived from `SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET` fields.
  - Otherwise, it uses `SCRATCH_PEX_CONNECTIVITY_REG_OFFSET` and the
    per-SEGMENT_CTLR bitfields to identify the GPU presence for that SEGMENT_CTLR.

  @param[in]  Socket           Socket index (0..T410_MAX_SOCKETS-1).
  @param[in]  SegmentCtlrId          SEGMENT_CTLR index (0..T410_MAX_SEGMENT_CTLRS-1).
  @param[in]  RpId             Root Port index (0..T410_MAX_RP-1).
  @param[out] GpuMemoryRegion  On success, filled with GPU memory base and size.

  @retval EFI_SUCCESS           Mapping found and `GpuMemoryRegion` populated.
  @retval EFI_INVALID_PARAMETER Input parameters are invalid.
  @retval EFI_NOT_FOUND         No GPU mapped to the given Socket/SEGMENT_CTLR/RP.
**/
EFI_STATUS
EFIAPI
C2cGetGpuMemoryRegion (
  IN  UINT32                  Socket,
  IN  UINT32                  SegmentCtlrId,
  IN  UINT32                  RpId,
  OUT NVDA_GPU_MEMORY_REGION  *GpuMemoryRegion
  );

/**
  Determine the C2C partition for a given Socket/SEGMENT_CTLR/Root Port tuple.

  This function identifies whether the specified `SegmentCtlrId` and `RpId`
  correspond to GPU0 or GPU1 using the GRS GPU map register, and then scans
  the connectivity scratch register ports to locate a port that reflects the
  same GPU presence. The partition is selected based on the port range:

  - Ports [C2C_PORT_PARTITION_0_START..C2C_PORT_PARTITION_0_END] -> CmdC2cPartition0
  - Ports [C2C_PORT_PARTITION_1_START..C2C_PORT_PARTITION_1_END] -> CmdC2cPartition1

  If no matching port is found reflecting the present GPU, the function
  returns EFI_NOT_FOUND with `Partition` set to CmdC2cPartitionNone.

  @param[in]  Socket     Socket index (0..T410_MAX_SOCKETS-1).
  @param[in]  SegmentCtlrId    SEGMENT_CTLR index (0..T410_MAX_SEGMENT_CTLR_PER_SOCKET-1).
  @param[in]  RpId       Root Port index (0..T410_MAX_RP_PER_SEGMENT_CTLR-1).
  @param[out] Partition  On success, receives the selected partition.

  @retval EFI_SUCCESS           Matching port found and partition set.
  @retval EFI_INVALID_PARAMETER Input parameters are invalid.
  @retval EFI_NOT_FOUND         No matching port for the present GPU.
**/
EFI_STATUS
EFIAPI
C2cGetPartition (
  IN  UINT32              Socket,
  IN  UINT32              SegmentCtlrId,
  IN  UINT32              RpId,
  OUT MRQ_C2C_PARTITIONS  *Partition
  );

#endif // __C2C_INFRA_LIB_H__
