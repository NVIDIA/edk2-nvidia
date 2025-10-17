/** @file
  C2C Infrastructure Library implementation

  This library provides infrastructure for c2c initialization.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Uefi.h>
#include <Pi/PiPeiCis.h>
#include <Library/IoLib.h>
#include <Library/HobLib.h>
#include <Library/DebugLib.h>
#include <Library/C2cInfraLib.h>
#include <Library/PlatformResourceLib.h>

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

STATIC TEGRA_BOOT_TYPE  BootType = TegrablBootInvalid;

STATIC
EFI_STATUS
EFIAPI
C2cGetProximityDomain (
  IN  UINT32                Socket,
  IN  NVIDIA_GPU_MEMORY_ID  GpuMemoryId,
  OUT UINT32                *ProximityDomainStart,
  OUT UINT32                *NumProximityDomains
  )
{
  if ((Socket >= T410_MAX_SOCKETS)   ||
      (GpuMemoryId == NvidiaGpuMemoryIdNone) ||
      (GpuMemoryId >= NvidiaGpuMemoryIdMaximum) ||
      (ProximityDomainStart == NULL) ||
      (NumProximityDomains == NULL))
  {
    return EFI_INVALID_PARAMETER;
  }

  if (Socket == 0) {
    if (GpuMemoryId == NvidiaGpuMemoryIdGpu0) {
      *ProximityDomainStart = PXM_DOMAIN_SOCKET_0_GPU0_START;
    } else if (GpuMemoryId == NvidiaGpuMemoryIdGpu1) {
      *ProximityDomainStart = PXM_DOMAIN_SOCKET_0_GPU1_START;
    } else if (GpuMemoryId == NvidiaGpuMemoryIdGpu2) {
      *ProximityDomainStart = PXM_DOMAIN_SOCKET_0_GPU2_START;
    } else if (GpuMemoryId == NvidiaGpuMemoryIdGpu3) {
      *ProximityDomainStart = PXM_DOMAIN_SOCKET_0_GPU3_START;
    }
  } else if (Socket == 1) {
    if (GpuMemoryId == NvidiaGpuMemoryIdGpu0) {
      *ProximityDomainStart = PXM_DOMAIN_SOCKET_1_GPU0_START;
    } else if (GpuMemoryId == NvidiaGpuMemoryIdGpu1) {
      *ProximityDomainStart = PXM_DOMAIN_SOCKET_1_GPU1_START;
    } else if (GpuMemoryId == NvidiaGpuMemoryIdGpu2) {
      *ProximityDomainStart = PXM_DOMAIN_SOCKET_1_GPU2_START;
    } else if (GpuMemoryId == NvidiaGpuMemoryIdGpu3) {
      *ProximityDomainStart = PXM_DOMAIN_SOCKET_1_GPU3_START;
    }
  }

  *NumProximityDomains = PXM_DOMAINS_PER_GPU_MEMORY_REGION;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InitC2cInfraLib (
  VOID
  )
{
  VOID                          *Hob;
  TEGRA_PLATFORM_RESOURCE_INFO  *PlatformResourceInfo = NULL;

  Hob = GetFirstGuidHob (&gNVIDIAPlatformResourceDataGuid);
  if ((Hob != NULL) &&
      (GET_GUID_HOB_DATA_SIZE (Hob) == sizeof (TEGRA_PLATFORM_RESOURCE_INFO)))
  {
    PlatformResourceInfo = (TEGRA_PLATFORM_RESOURCE_INFO *)GET_GUID_HOB_DATA (Hob);
  }

  if (PlatformResourceInfo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get PlatformResourceInfo\n", __FUNCTION__));
    return EFI_NOT_FOUND;
  }

  BootType = PlatformResourceInfo->BootType;
  return EFI_SUCCESS;
}

/**
  Determine whether C2C initialization must be performed for the current boot.

  Behavior:
  - Inspects `SCRATCH_GRS_CONNECTIVITY_REG_OFFSET` on the primary
    socket and returns TRUE if either partition (PART0 or PART1) is configured
    for a GPU mode (`SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU0/1`). If neither
    partition advertises a GPU mode, returns FALSE.

  @retval TRUE   C2C initialization is required for this configuration.
  @retval FALSE  C2C initialization is not required.
**/
BOOLEAN
EFIAPI
C2cInitRequired (
  VOID
  )
{
  UINTN  ConnectivityMode;

  if (BootType == TegrablBootInvalid) {
    DEBUG ((DEBUG_ERROR, "%a: BootType is invalid\n", __FUNCTION__));
    return FALSE;
  }

  // C2C Connectivity is supposed to be same on both sockets.
  // Check if C2C is enabled on any of the partitions.
  ConnectivityMode = MmioBitFieldRead32 (
                       T410SocketScratchBaseAddr[T410_PRIMARY_SOCKET] + SCRATCH_GRS_CONNECTIVITY_REG_OFFSET,
                       SCRATCH_GRS_CONNECTIVITY_PART0_MODE_BIT_START,
                       SCRATCH_GRS_CONNECTIVITY_PART0_MODE_BIT_END
                       );
  if ((ConnectivityMode == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU0) ||
      (ConnectivityMode == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU1))
  {
    return TRUE;
  }

  ConnectivityMode = MmioBitFieldRead32 (
                       T410SocketScratchBaseAddr[T410_PRIMARY_SOCKET] + SCRATCH_GRS_CONNECTIVITY_REG_OFFSET,
                       SCRATCH_GRS_CONNECTIVITY_PART1_MODE_BIT_START,
                       SCRATCH_GRS_CONNECTIVITY_PART1_MODE_BIT_END
                       );
  if ((ConnectivityMode == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU0) ||
      (ConnectivityMode == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU1))
  {
    return TRUE;
  }

  return FALSE;
}

/**
  Get the GPU memory region corresponding to a given Socket/SEGMENT_CTLR/Root Port.

  Determines which GPU instance (GPU0..GPU3) is wired to the specified
  `SegmentCtlrId` and `RpId` on `Socket`, and returns its memory window
  (base, length) and proximity domain (start, number). The memory base
  is computed from the per-socket GPU memory region base with an offset
  of `N * T410_GPU_MEMORY_REGION_SIZE`, where N is the GPU index (0..3).

  Source of truth for wiring:
  - If C2C initialization is required (see C2cInitRequired), the mapping is
    read from `SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET` (GPUx_SEGMENT_CTLR and GPUx_RP
    bitfields).
  - Otherwise, the mapping falls back to `SCRATCH_PEX_CONNECTIVITY_REG_OFFSET`
    per-SEGMENT_CTLR bitfields, which identify GPU0..GPU3 presence for that SEGMENT_CTLR.

  @param[in]  Socket           Socket index (0..T410_MAX_SOCKETS-1).
  @param[in]  SegmentCtlrId          SEGMENT_CTLR index (0..T410_MAX_SEGMENT_CTLR_PER_SOCKET-1).
  @param[in]  RpId             Root Port index (0..T410_MAX_RP_PER_SEGMENT_CTLR-1).
  @param[out] GpuMemoryInfo  On success, receives GPU memory base and length.

  @retval EFI_SUCCESS           Mapping found and `GpuMemoryInfo` populated.
  @retval EFI_INVALID_PARAMETER Any input is out of range or NULL where required.
  @retval EFI_NOT_FOUND         No GPU is mapped to the given (Socket,SEGMENT_CTLR,RP).
**/
EFI_STATUS
EFIAPI
C2cGetGpuMemoryInfo (
  IN  UINT32                Socket,
  IN  UINT32                SegmentCtlrId,
  IN  UINT32                RpId,
  OUT NVDA_GPU_MEMORY_INFO  *GpuMemoryInfo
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

  if ((GpuMemoryInfo == NULL) || (SegmentCtlrId >= T410_MAX_SEGMENT_CTLR_PER_SOCKET) || (RpId >= T410_MAX_RP_PER_SEGMENT_CTLR)) {
    return EFI_INVALID_PARAMETER;
  }

  if (BootType == TegrablBootInvalid) {
    DEBUG ((DEBUG_ERROR, "%a: BootType is invalid\n", __FUNCTION__));
    return EFI_NOT_FOUND;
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
    GpuMemoryInfo->GpuMemoryId          = NvidiaGpuMemoryIdGpu0;
    GpuMemoryInfo->GpuMemoryBaseAddress = T410SocketGpuMemoryBaseAddr[Socket];
    GpuMemoryInfo->GpuMemoryLength      = T410_GPU_MEMORY_REGION_SIZE;
  } else if (IsGpu1Present) {
    GpuMemoryInfo->GpuMemoryId          = NvidiaGpuMemoryIdGpu1;
    GpuMemoryInfo->GpuMemoryBaseAddress = T410SocketGpuMemoryBaseAddr[Socket] + T410_GPU_MEMORY_REGION_SIZE;
    GpuMemoryInfo->GpuMemoryLength      = T410_GPU_MEMORY_REGION_SIZE;
  } else if (IsGpu2Present) {
    GpuMemoryInfo->GpuMemoryId          = NvidiaGpuMemoryIdGpu2;
    GpuMemoryInfo->GpuMemoryBaseAddress = T410SocketGpuMemoryBaseAddr[Socket] + (T410_GPU_MEMORY_REGION_SIZE * 2);
    GpuMemoryInfo->GpuMemoryLength      = T410_GPU_MEMORY_REGION_SIZE;
  } else if (IsGpu3Present) {
    GpuMemoryInfo->GpuMemoryId          = NvidiaGpuMemoryIdGpu3;
    GpuMemoryInfo->GpuMemoryBaseAddress = T410SocketGpuMemoryBaseAddr[Socket] + (T410_GPU_MEMORY_REGION_SIZE * 3);
    GpuMemoryInfo->GpuMemoryLength      = T410_GPU_MEMORY_REGION_SIZE;
  } else {
    GpuMemoryInfo->GpuMemoryId          = NvidiaGpuMemoryIdNone;
    GpuMemoryInfo->GpuMemoryBaseAddress = 0;
    GpuMemoryInfo->GpuMemoryLength      = 0;
    return EFI_NOT_FOUND;
  }

  return C2cGetProximityDomain (
           Socket,
           GpuMemoryInfo->GpuMemoryId,
           &GpuMemoryInfo->GpuMemoryProximityDomainStart,
           &GpuMemoryInfo->GpuMemoryNumProximityDomains
           );
}

/**
  Determine the C2C partition for a given (Socket, SEGMENT_CTLR, Root Port) and
  return the corresponding link-enable mask.

  Flow:
  - Identify which GPU (GPU0/GPU1) is present for the (SEGMENT_CTLR, RP) using
    `SCRATCH_GRS_COH_GPU_MAP_REG_OFFSET`.
  - Select the partition by checking PART0/PART1 GPU mode in
    `SCRATCH_GRS_CONNECTIVITY_REG_OFFSET` and correlating to the GPU identity:
      - If PART0 advertises the matching GPUx, choose CmdC2cPartition0.
      - If PART1 advertises the matching GPUx, choose CmdC2cPartition1.
      - If both advertise the matching GPUx, choose CmdC2cPartitionBoth.
  - Read per-partition link disable masks from
    `SCRATCH_GRS_CONNECTIVITY_REG_OFFSET`, convert to link-enable masks by
    inverting the lower LINK_ENABLE_MASK_BITS_PER_PARTITION bits, and return
    the enable mask for the selected partition. If both partitions are
    selected, pack the masks as: lower bits for partition 0, upper bits for
    partition 1 (shifted by LINK_ENABLE_MASK_BITS_PER_PARTITION).

  @param[in]  Socket         Socket index (0..T410_MAX_SOCKETS-1).
  @param[in]  SegmentCtlrId        SEGMENT_CTLR index (0..T410_MAX_SEGMENT_CTLR_PER_SOCKET-1).
  @param[in]  RpId           Root Port index (0..T410_MAX_RP_PER_SEGMENT_CTLR-1).
  @param[out] Partition      On success, receives the selected partition.
  @param[out] LinkEnableMask On success, receives the link-enable mask.

  @retval EFI_SUCCESS           Partition (and mask) identified and returned.
  @retval EFI_INVALID_PARAMETER Any input is out of range or NULL where required.
  @retval EFI_NOT_FOUND         No partition matches the present GPU mapping.
**/
EFI_STATUS
EFIAPI
C2cGetPartition (
  IN  UINT32              Socket,
  IN  UINT32              SegmentCtlrId,
  IN  UINT32              RpId,
  OUT MRQ_C2C_PARTITIONS  *Partition,
  OUT UINT32              *LinkEnableMask
  )
{
  BOOLEAN  IsGpu0Present;
  BOOLEAN  IsGpu1Present;
  UINTN    ConnectivityMode0;
  UINTN    ConnectivityMode1;
  UINT32   LinkEnableMask0;
  UINT32   LinkEnableMask1;

  if (Socket >= T410_MAX_SOCKETS) {
    return EFI_INVALID_PARAMETER;
  }

  if ((Partition == NULL) || (SegmentCtlrId >= T410_MAX_SEGMENT_CTLR_PER_SOCKET) || (RpId >= T410_MAX_RP_PER_SEGMENT_CTLR)) {
    return EFI_INVALID_PARAMETER;
  }

  if (BootType == TegrablBootInvalid) {
    DEBUG ((DEBUG_ERROR, "%a: BootType is invalid\n", __FUNCTION__));
    return EFI_NOT_FOUND;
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

  if ((IsGpu0Present && IsGpu1Present) || (!IsGpu0Present && !IsGpu1Present)) {
    *Partition = CmdC2cPartitionNone;
    return EFI_NOT_FOUND;
  }

  ConnectivityMode0 = MmioBitFieldRead32 (
                        T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_CONNECTIVITY_REG_OFFSET,
                        SCRATCH_GRS_CONNECTIVITY_PART0_MODE_BIT_START,
                        SCRATCH_GRS_CONNECTIVITY_PART0_MODE_BIT_END
                        );

  ConnectivityMode1 = MmioBitFieldRead32 (
                        T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_CONNECTIVITY_REG_OFFSET,
                        SCRATCH_GRS_CONNECTIVITY_PART1_MODE_BIT_START,
                        SCRATCH_GRS_CONNECTIVITY_PART1_MODE_BIT_END
                        );

  LinkEnableMask0 = MmioBitFieldRead32 (
                      T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_CONNECTIVITY_REG_OFFSET,
                      SCRATCH_GRS_CONNECTIVITY_PART0_LINK_DISABLE_MASK_BIT_START,
                      SCRATCH_GRS_CONNECTIVITY_PART0_LINK_DISABLE_MASK_BIT_END
                      );

  LinkEnableMask1 = MmioBitFieldRead32 (
                      T410SocketScratchBaseAddr[Socket] + SCRATCH_GRS_CONNECTIVITY_REG_OFFSET,
                      SCRATCH_GRS_CONNECTIVITY_PART1_LINK_DISABLE_MASK_BIT_START,
                      SCRATCH_GRS_CONNECTIVITY_PART1_LINK_DISABLE_MASK_BIT_END
                      );

  // Convert disabled-mask encoding to enabled-mask encoding by inverting
  // the lower LINK_ENABLE_MASK_BITS_PER_PARTITION bits of each partition.
  LinkEnableMask0 = (~LinkEnableMask0) & ((1U << LINK_ENABLE_MASK_BITS_PER_PARTITION) - 1U);
  LinkEnableMask1 = (~LinkEnableMask1) & ((1U << LINK_ENABLE_MASK_BITS_PER_PARTITION) - 1U);

  if (IsGpu0Present) {
    if (ConnectivityMode0 == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU0) {
      *Partition      = CmdC2cPartition0;
      *LinkEnableMask = LinkEnableMask0;
      if (ConnectivityMode1 == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU0) {
        *Partition      = CmdC2cPartitionBoth;
        *LinkEnableMask = (LinkEnableMask1 << LINK_ENABLE_MASK_BITS_PER_PARTITION)| LinkEnableMask0;
      }

      return EFI_SUCCESS;
    } else if (ConnectivityMode1 == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU0) {
      *Partition      = CmdC2cPartition1;
      *LinkEnableMask = LinkEnableMask1;
      return EFI_SUCCESS;
    }
  } else if (IsGpu1Present) {
    if (ConnectivityMode0 == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU1) {
      *Partition      = CmdC2cPartition0;
      *LinkEnableMask = LinkEnableMask0;
      if (ConnectivityMode1 == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU1) {
        *Partition      = CmdC2cPartitionBoth;
        *LinkEnableMask = (LinkEnableMask1 << LINK_ENABLE_MASK_BITS_PER_PARTITION)| LinkEnableMask0;
      }

      return EFI_SUCCESS;
    } else if (ConnectivityMode1 == SCRATCH_GRS_CONNECTIVITY_PART_MODE_GPU1) {
      *Partition      = CmdC2cPartition1;
      *LinkEnableMask = LinkEnableMask1;
      return EFI_SUCCESS;
    }
  }

  *Partition = CmdC2cPartitionNone;
  return EFI_NOT_FOUND;
}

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
  )
{
  UINTN  BitStart;
  UINTN  BitEnd;
  UINTN  SegmentCtlrConnectivity;

  if (Socket >= T410_MAX_SOCKETS) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid Socket %u\n", __FUNCTION__, Socket));
    return FALSE;
  }

  if (SegmentCtlrId >= T410_MAX_SEGMENT_CTLR_PER_SOCKET) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid SegmentCtlrId %u\n", __FUNCTION__, SegmentCtlrId));
    return FALSE;
  }

  if (BootType == TegrablBootInvalid) {
    DEBUG ((DEBUG_ERROR, "%a: BootType is invalid\n", __FUNCTION__));
    return FALSE;
  }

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
      return FALSE;
  }

  SegmentCtlrConnectivity = MmioBitFieldRead32 (
                              T410SocketScratchBaseAddr[Socket] + SCRATCH_PEX_CONNECTIVITY_REG_OFFSET,
                              BitStart,
                              BitEnd
                              );
  if ((SegmentCtlrConnectivity == SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR_CPU) ||
      (SegmentCtlrConnectivity == SCRATCH_PEX_CONNECTIVITY_SEGMENT_CTLR_CPU_PCIE_EP))
  {
    return TRUE;
  }

  return FALSE;
}
