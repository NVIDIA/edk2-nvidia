/** @file
  C2C Infrastructure Library implementation

  This library provides infrastructure for c2c initialization.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Library/C2cInfraLib.h>
#include <Library/IoLib.h>

#include <T410/T410Definitions.h>

#include "C2cInfraLibPrivate.h"

STATIC UINT64  T410SocketScratchBaseAddr[T410_MAX_SOCKETS] = {
  T410_SCRATCH_BASE_SOCKET_0,
  T410_SCRATCH_BASE_SOCKET_1,
};

STATIC UINT64  T410SocketGpuMemoryBaseAddr[T410_MAX_SOCKETS] = {
  T410_GPU_MEMORY_REGION_BASE_SOCKET_0,
  T410_GPU_MEMORY_REGION_BASE_SOCKET_1,
};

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
  )
{
  UINTN  ConnectivityMode;

  // C2C Connectivity is supposed to be same on both sockets.
  ConnectivityMode = MmioBitFieldRead32 (
                       T410SocketScratchBaseAddr[T410_PRIMARY_SOCKET] + SCRATCH_GRS_CONNECTIVITY_REG_OFFSET,
                       SCRATCH_GRS_CONNECTIVITY_MODE_BIT_START,
                       SCRATCH_GRS_CONNECTIVITY_MODE_BIT_END
                       );
  if ((ConnectivityMode == SCRATCH_GRS_CONNECTIVITY_MODE_1GPU) ||
      (ConnectivityMode == SCRATCH_GRS_CONNECTIVITY_MODE_2GPU))
  {
    return TRUE;
  }

  return FALSE;
}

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
  @param[in]  SegmentCtlrId          SEGMENT_CTLR index (0..T410_MAX_SEGMENT_CTLR_PER_SOCKET-1).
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
  )
{
  BOOLEAN  IsGpu0Present;
  BOOLEAN  IsGpu1Present;
  BOOLEAN  IsGpu2Present;
  BOOLEAN  IsGpu3Present;
  UINT32   SegmentCtlrConnectivity;
  UINTN    BitStart;
  UINTN    BitEnd;

  if (Socket >= T410_MAX_SOCKETS) {
    return EFI_INVALID_PARAMETER;
  }

  if ((GpuMemoryRegion == NULL) || (SegmentCtlrId >= T410_MAX_SEGMENT_CTLR_PER_SOCKET) || (RpId >= T410_MAX_RP_PER_SEGMENT_CTLR)) {
    return EFI_INVALID_PARAMETER;
  }

  IsGpu0Present = FALSE;
  IsGpu1Present = FALSE;
  IsGpu2Present = FALSE;
  IsGpu3Present = FALSE;

  if (C2cInitRequired ()) {
    IsGpu0Present = (MmioBitFieldRead32 (
                       T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET,
                       SCRATCH_GRS_COH_GPU0_SEGMENT_CTLR_BIT_START,
                       SCRATCH_GRS_COH_GPU0_SEGMENT_CTLR_BIT_END
                       ) == SegmentCtlrId) &&
                    (MmioBitFieldRead32 (
                       T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET,
                       SCRATCH_GRS_COH_GPU0_RP_BIT_START,
                       SCRATCH_GRS_COH_GPU0_RP_BIT_END
                       ) == RpId);
    IsGpu1Present = (MmioBitFieldRead32 (
                       T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET,
                       SCRATCH_GRS_COH_GPU1_SEGMENT_CTLR_BIT_START,
                       SCRATCH_GRS_COH_GPU1_SEGMENT_CTLR_BIT_END
                       ) == SegmentCtlrId) &&
                    (MmioBitFieldRead32 (
                       T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET,
                       SCRATCH_GRS_COH_GPU1_RP_BIT_START,
                       SCRATCH_GRS_COH_GPU1_RP_BIT_END
                       ) == RpId);
  } else {
    switch (SegmentCtlrId) {
      case 0:
        BitStart = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR0_BIT_START;
        BitEnd   = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR0_BIT_END;
        break;
      case 1:
        BitStart = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR1_BIT_START;
        BitEnd   = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR1_BIT_END;
        break;
      case 2:
        BitStart = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR2_BIT_START;
        BitEnd   = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR2_BIT_END;
        break;
      case 3:
        BitStart = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR3_BIT_START;
        BitEnd   = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR3_BIT_END;
        break;
      case 4:
        BitStart = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR4_BIT_START;
        BitEnd   = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR4_BIT_END;
        break;
      case 5:
        BitStart = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR5_BIT_START;
        BitEnd   = SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR5_BIT_END;
        break;
      default:
        return EFI_INVALID_PARAMETER;
    }

    SegmentCtlrConnectivity = MmioBitFieldRead32 (
                                T410SocketScratchBaseAddr[Socket] + SCRATCH_PEX_CONNECTIVITY_REG_OFFSET,
                                BitStart,
                                BitEnd
                                );

    IsGpu0Present = (SegmentCtlrConnectivity == SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR_GPU0);
    IsGpu1Present = (SegmentCtlrConnectivity == SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR_GPU1);
    IsGpu2Present = (SegmentCtlrConnectivity == SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR_GPU2);
    IsGpu3Present = (SegmentCtlrConnectivity == SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR_GPU3);
  }

  if (IsGpu0Present) {
    GpuMemoryRegion->GpuMemoryBaseAddress = T410SocketGpuMemoryBaseAddr[Socket];
    GpuMemoryRegion->GpuMemoryLength      = T410_GPU_MEMORY_REGION_SIZE;
  } else if (IsGpu1Present) {
    GpuMemoryRegion->GpuMemoryBaseAddress = T410SocketGpuMemoryBaseAddr[Socket] + T410_GPU_MEMORY_REGION_SIZE;
    GpuMemoryRegion->GpuMemoryLength      = T410_GPU_MEMORY_REGION_SIZE;
  } else if (IsGpu2Present) {
    GpuMemoryRegion->GpuMemoryBaseAddress = T410SocketGpuMemoryBaseAddr[Socket] + (T410_GPU_MEMORY_REGION_SIZE * 2);
    GpuMemoryRegion->GpuMemoryLength      = T410_GPU_MEMORY_REGION_SIZE;
  } else if (IsGpu3Present) {
    GpuMemoryRegion->GpuMemoryBaseAddress = T410SocketGpuMemoryBaseAddr[Socket] + (T410_GPU_MEMORY_REGION_SIZE * 3);
    GpuMemoryRegion->GpuMemoryLength      = T410_GPU_MEMORY_REGION_SIZE;
  } else {
    GpuMemoryRegion->GpuMemoryBaseAddress = 0;
    GpuMemoryRegion->GpuMemoryLength      = 0;
    return EFI_NOT_FOUND;
  }

  return EFI_SUCCESS;
}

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
  )
{
  BOOLEAN  IsGpu0Present;
  BOOLEAN  IsGpu1Present;
  UINT32   PortVal;
  UINTN    BitStart;
  UINTN    BitEnd;
  UINTN    Port;

  if (Socket >= T410_MAX_SOCKETS) {
    return EFI_INVALID_PARAMETER;
  }

  if ((Partition == NULL) || (SegmentCtlrId >= T410_MAX_SEGMENT_CTLR_PER_SOCKET) || (RpId >= T410_MAX_RP_PER_SEGMENT_CTLR)) {
    return EFI_INVALID_PARAMETER;
  }

  IsGpu0Present = FALSE;
  IsGpu1Present = FALSE;

  IsGpu0Present = (MmioBitFieldRead32 (
                     T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET,
                     SCRATCH_GRS_COH_GPU0_SEGMENT_CTLR_BIT_START,
                     SCRATCH_GRS_COH_GPU0_SEGMENT_CTLR_BIT_END
                     ) == SegmentCtlrId) &&
                  (MmioBitFieldRead32 (
                     T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET,
                     SCRATCH_GRS_COH_GPU0_RP_BIT_START,
                     SCRATCH_GRS_COH_GPU0_RP_BIT_END
                     ) == RpId);
  IsGpu1Present = (MmioBitFieldRead32 (
                     T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET,
                     SCRATCH_GRS_COH_GPU1_SEGMENT_CTLR_BIT_START,
                     SCRATCH_GRS_COH_GPU1_SEGMENT_CTLR_BIT_END
                     ) == SegmentCtlrId) &&
                  (MmioBitFieldRead32 (
                     T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET,
                     SCRATCH_GRS_COH_GPU1_RP_BIT_START,
                     SCRATCH_GRS_COH_GPU1_RP_BIT_END
                     ) == RpId);

  for (Port = C2C_PORT_PARTITION_0_START; Port <= C2C_PORT_PARTITION_0_END; Port++) {
    switch (Port) {
      case C2C_PORT_PARTITION_0_START:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT0_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT0_BIT_END;
        break;
      case C2C_PORT_PARTITION_0_START + 1:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT1_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT1_BIT_END;
        break;
      case C2C_PORT_PARTITION_0_START + 2:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT2_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT2_BIT_END;
        break;
      case C2C_PORT_PARTITION_0_START + 3:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT3_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT3_BIT_END;
        break;
      case C2C_PORT_PARTITION_0_START + 4:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT4_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT4_BIT_END;
        break;
      case C2C_PORT_PARTITION_0_START + 5:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT5_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT5_BIT_END;
        break;
      case C2C_PORT_PARTITION_0_START + 6:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT6_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT6_BIT_END;
        break;
      default:
        continue;
    }

    PortVal = MmioBitFieldRead32 (
                T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_CONNECTIVITY_REG_OFFSET,
                BitStart,
                BitEnd
                );
    if (((PortVal == SCRATCH_GRS_CONNECTIVITY_PORT_GPU0) && IsGpu0Present) ||
        ((PortVal == SCRATCH_GRS_CONNECTIVITY_PORT_GPU1) && IsGpu1Present))
    {
      *Partition = CmdC2cPartition0;
      return EFI_SUCCESS;
    }
  }

  for (Port = C2C_PORT_PARTITION_1_START; Port <= C2C_PORT_PARTITION_1_END; Port++) {
    switch (Port) {
      case C2C_PORT_PARTITION_1_START:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT7_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT7_BIT_END;
        break;
      case C2C_PORT_PARTITION_1_START + 1:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT8_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT8_BIT_END;
        break;
      case C2C_PORT_PARTITION_1_START + 2:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT9_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT9_BIT_END;
        break;
      case C2C_PORT_PARTITION_1_START + 3:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT10_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT10_BIT_END;
        break;
      case C2C_PORT_PARTITION_1_START + 4:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT11_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT11_BIT_END;
        break;
      case C2C_PORT_PARTITION_1_START + 5:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT12_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT12_BIT_END;
        break;
      case C2C_PORT_PARTITION_1_START + 6:
        BitStart = SCRATCH_GRS_CONNECTIVITY_PORT13_BIT_START;
        BitEnd   = SCRATCH_GRS_CONNECTIVITY_PORT13_BIT_END;
        break;
      default:
        continue;
    }

    PortVal = MmioBitFieldRead32 (
                T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_CONNECTIVITY_REG_OFFSET,
                BitStart,
                BitEnd
                );
    if (((PortVal == SCRATCH_GRS_CONNECTIVITY_PORT_GPU0) && IsGpu0Present) ||
        ((PortVal == SCRATCH_GRS_CONNECTIVITY_PORT_GPU1) && IsGpu1Present))
    {
      *Partition = CmdC2cPartition1;
      return EFI_SUCCESS;
    }
  }

  *Partition = CmdC2cPartitionNone;
  return EFI_NOT_FOUND;
}
