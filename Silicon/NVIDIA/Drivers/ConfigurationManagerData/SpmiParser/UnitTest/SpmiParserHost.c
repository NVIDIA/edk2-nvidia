/** @file
  Host-build wrapper for SpmiParser.c.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/PcdLib.h>

UINT64  mTestPcdAcpiDefaultOemTableId;
UINT64  mTestPcdAcpiDefaultOemRevision;

UINT64
UnitTestPcdGet64_PcdAcpiDefaultOemTableId (
  VOID
  )
{
  return mTestPcdAcpiDefaultOemTableId;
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

#include "../SpmiParser.c"
