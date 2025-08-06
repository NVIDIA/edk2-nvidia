/** @file
  Private header file for DeviceTreeFdtBootHelperLib.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef __DEVICE_TREE_FDT_BOOT_HELPER_LIB_PRIVATE_H__
#define __DEVICE_TREE_FDT_BOOT_HELPER_LIB_PRIVATE_H__

#include <Uefi/UefiBaseType.h>

// Internal constants
#define MAX_CARVEOUT_STR  (45)

// Internal function declarations for unit testing
EFI_STATUS
EFIAPI
GetBootParamsNode (
  IN  UINTN  FdtBase,
  OUT INT32  *NodeOffset
  );

EFI_STATUS
EFIAPI
GetReservedMemoryNode (
  IN  UINTN  FdtBase,
  OUT INT32  *NodeOffset
  );

EFI_STATUS
EFIAPI
GetSocketAddrSize (
  IN INT32                  NodeOffset,
  IN UINTN                  SocketIdx,
  OUT EFI_PHYSICAL_ADDRESS  *Base,
  OUT UINT64                *Size
  );

#endif // __DEVICE_TREE_FDT_BOOT_HELPER_LIB_PRIVATE_H__
