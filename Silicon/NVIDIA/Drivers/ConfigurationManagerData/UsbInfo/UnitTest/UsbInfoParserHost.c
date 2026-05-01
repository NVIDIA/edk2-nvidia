/** @file
  Host-build wrapper for UsbInfoParser.c.

  UsbInfoParser.c reaches DynamicTablesPkg and DeviceTreeHelperLib
  headers before UEFI base types are defined in a HOST_APPLICATION
  build.  This wrapper includes <Uefi.h> first so all UEFI types are
  visible when the parser source is compiled.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/PcdLib.h>

UINT64  mTestPcdAcpiDefaultOemRevision;

UINT64
UnitTestFixedPcdGet64_PcdAcpiDefaultOemRevision (
  VOID
  )
{
  return mTestPcdAcpiDefaultOemRevision;
}

#undef FixedPcdGet64
#define FixedPcdGet64(TokenName)  UnitTestFixedPcdGet64_##TokenName ()

#include "../UsbInfoParser.c"
