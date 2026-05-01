/** @file
  Host-build wrapper for VirtioMmioParser.c.

  VirtioMmioParser.c reaches DynamicTablesPkg and DeviceTreeHelperLib
  headers before UEFI base types are defined in a HOST_APPLICATION
  build.  This wrapper includes <Uefi.h> first so all UEFI types are
  visible when the parser source is compiled.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/PcdLib.h>

UINT64  mTestPcdAcpiTegraUartOemTableId;
UINT64  mTestPcdAcpiDefaultOemRevision;

UINT64
UnitTestPcdGet64_PcdAcpiTegraUartOemTableId (
  VOID
  )
{
  return mTestPcdAcpiTegraUartOemTableId;
}

UINT64
UnitTestFixedPcdGet64_PcdAcpiDefaultOemRevision (
  VOID
  )
{
  return mTestPcdAcpiDefaultOemRevision;
}

#undef PcdGet64
#define PcdGet64(TokenName)  UnitTestPcdGet64_##TokenName ()

#undef FixedPcdGet64
#define FixedPcdGet64(TokenName)  UnitTestFixedPcdGet64_##TokenName ()

#include "../VirtioMmioParser.c"
