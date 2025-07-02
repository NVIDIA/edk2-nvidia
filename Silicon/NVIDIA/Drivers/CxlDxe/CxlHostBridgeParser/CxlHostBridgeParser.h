/** @file
  CXL Host Bridge parser header.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef CXL_HOST_BRIDGE_PARSER_H_
#define CXL_HOST_BRIDGE_PARSER_H_

#include <Protocol/PciHostBridgeConfiguration.h>

/**
  Function to parse a CXL Host Bridge.

  @param  [in]  Controller        The Controller handle of the Host Bridge.
  @param  [in]  DevicePath        The Device Path of the Host Bridge.
  @param  [in]  PciHbConfig       The PciHbConfig protocol of the Host Bridge.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
**/
EFI_STATUS
EFIAPI
CxlHostBridge (
  IN  EFI_HANDLE                                     Controller,
  IN  EFI_DEVICE_PATH_PROTOCOL                       *DevicePath,
  IN  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  *PciHbConfig
  );

#endif // CXL_HOST_BRIDGE_PARSER_H_
