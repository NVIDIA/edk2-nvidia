/** @file
  Common C2C Library header

  This library provides common C2C initialization helpers that are independent of SoC.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __COMMON_C2C_LIB_H__
#define __COMMON_C2C_LIB_H__

#include <Uefi.h>
#include <Protocol/BpmpIpc.h>
#include <Protocol/C2CNodeProtocol.h>

/**
  This function initializes C2C partitions.

  @param[in]     This                The instance of the NVIDIA_C2C_NODE_PROTOCOL.
  @param[in]     Partitions          Partitions to be initialized.
  @param[out]    C2cStatus           Status of initialization.

  @return EFI_SUCCESS                C2C initialized successfully
  @return EFI_NOT_READY              BPMP-IPC protocol is not installed
  @return EFI_DEVICE_ERROR           Failed to initialize C2C
**/
EFI_STATUS
EFIAPI
C2cInitializePartitions (
  IN   NVIDIA_C2C_NODE_PROTOCOL  *This,
  IN   UINT8                     Partitions,
  OUT  UINT8                     *C2cStatus
  );

#endif // __COMMON_C2C_LIB_H__
