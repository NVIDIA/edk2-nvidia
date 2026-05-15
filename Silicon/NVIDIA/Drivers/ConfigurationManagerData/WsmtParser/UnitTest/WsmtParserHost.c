/** @file
  Host-build wrapper for WsmtParser.c.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/PcdLib.h>

VOID    *mTestPcdAcpiDefaultOemId;
UINT32  mTestPcdAcpiDefaultCreatorId;
UINT32  mTestPcdAcpiDefaultCreatorRevision;
UINT64  mTestPcdAcpiDefaultOemTableId;
UINT64  mTestPcdAcpiDefaultOemRevision;

VOID *
UnitTestPcdGetPtr_PcdAcpiDefaultOemId (
  VOID
  )
{
  return mTestPcdAcpiDefaultOemId;
}

UINT32
UnitTestFixedPcdGet32_PcdAcpiDefaultCreatorId (
  VOID
  )
{
  return mTestPcdAcpiDefaultCreatorId;
}

UINT32
UnitTestFixedPcdGet32_PcdAcpiDefaultCreatorRevision (
  VOID
  )
{
  return mTestPcdAcpiDefaultCreatorRevision;
}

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

#undef PcdGetPtr
#define PcdGetPtr(TokenName)  UnitTestPcdGetPtr_##TokenName ()

#undef PcdGet64
#define PcdGet64(TokenName)  UnitTestPcdGet64_##TokenName ()

#undef FixedPcdGet32
#define FixedPcdGet32(TokenName)  UnitTestFixedPcdGet32_##TokenName ()

#undef FixedPcdGet64
#define FixedPcdGet64(TokenName)  UnitTestFixedPcdGet64_##TokenName ()

#include "../WsmtParser.c"
