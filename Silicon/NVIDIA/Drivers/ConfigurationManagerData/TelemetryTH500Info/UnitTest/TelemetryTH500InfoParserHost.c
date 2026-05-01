/** @file
  Host-build wrapper for TelemetryTH500InfoParser.c.

  TelemetryTH500InfoParser.c reaches DynamicTablesPkg, DeviceTreeHelperLib,
  and UefiBootServicesTableLib headers before UEFI base types are defined in
  a HOST_APPLICATION build.  This wrapper includes <Uefi.h> first so all
  UEFI types are visible when the parser source is compiled.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <PiDxe.h>

extern EFI_GUID  gEfiNVIDIAGpuDSDAMLGenerationProtocolGuid;
extern EFI_GUID  gNVIDIAPlatformResourceDataGuid;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#include "../TelemetryTH500InfoParser.c"
#pragma GCC diagnostic pop
