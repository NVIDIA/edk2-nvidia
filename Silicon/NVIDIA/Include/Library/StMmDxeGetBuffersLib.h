/** @file

SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef STMM_DXE_GET_BUFFERS_LIB_H
#define STMM_DXE_GET_BUFFERS_LIB_H

#include <Uefi.h>

#include <Library/StandaloneMmOpteeDeviceMem.h>

/**
  Get the Standalone MM Partition ID.

  Ideally the call to the ARM_FID_FFA_PARTITION_INFO_GET_REGS should be in the ArmFfaLib,
  but we're using only a small portion of this message type.
  This will need more work to be added to the ArmFfaLib.

  @param[out] StmmPartId      Standalone MM Partition ID

  @retval EFI_SUCCESS   Successfully got the Standalone MM Partition ID
  @retval Other           Error.
**/
EFI_STATUS
EFIAPI
GetStmmPartId (
  UINT16  *StmmPartId
  );

/**
  Get the address and size of a shared buffer from StandaloneMm.

  @param[in] Fid            FID of the buffer to get
  @param[out] BufferBase    Base address of the buffer
  @param[out] BufferSize    Size of the buffer

  @retval EFI_SUCCESS   The constructor completed successfully
  @retval Other           Error.
**/
EFI_STATUS
EFIAPI
StMmDxeGetBuffer (
  IN UINT32   Fid,
  OUT UINT64  *BufferBase,
  OUT UINT32  *BufferSize
  );

#endif //STMM_DXE_GET_BUFFERS_LIB_H
