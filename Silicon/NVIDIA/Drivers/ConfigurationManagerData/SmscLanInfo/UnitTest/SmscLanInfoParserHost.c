/** @file
  Host-build wrapper for SmscLanInfoParser.c.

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

#include "../SmscLanInfoParser.c"
