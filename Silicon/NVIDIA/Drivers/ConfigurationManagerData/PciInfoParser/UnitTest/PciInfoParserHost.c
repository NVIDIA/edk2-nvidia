/** @file
  Host-build wrapper for PciInfoParser.c.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>

extern EFI_GUID  gNVIDIAPciConfigurationDataProtocolGuid;

#include "../PciInfoParser.c"
