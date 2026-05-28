/** @file

  Host-based unit tests for CacheInfoParser().

  This file owns three regression cases that verify input-validation
  semantics at the public entry of CacheInfoParser:

    1. NULL ParserHandle triggers ASSERT (via NV_ASSERT_RETURN).
    2. NULL HierarchyInfo output pointer -> returns EFI_INVALID_PARAMETER.
    3. MpCoreInfoGetPlatformInfo fails inside AllocateCacheHierarchyInfo
       -> parser returns that error.

  All other suites live in companion files:
    - CacheInfoParserContractTests.c   (PPTT topology contract)
    - CacheInfoParserIdentityTests.c   (DTB CPU-node identity contract)
    - CacheInfoParserBugTests.c        (bug-fix verification, some expected
                                        to FAIL until each fix lands)

  The programmable stub layer (MpCoreInfoLib, DeviceTreeHelperLib,
  NvCmObjectDescUtility, TegraPlatformInfoLib) lives in
  CacheInfoTestStubs.c. Its default behaviour (e.g.
  MpCoreInfoGetPlatformInfo defaults to EFI_DEVICE_ERROR) is what makes
  TestCacheInfo_MpCoreInfoFails work here without per-test queueing.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/DebugLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/BaseMemoryLib.h>

#include "../CacheInfoParser.h"
#include "CacheInfoTestStubs.h"

#define UNIT_TEST_NAME     "CacheInfoParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

//
// MockAllocatePool() is exported by MemoryAllocationStubLib but its
// prototype is not in any public header. Declare it locally.
//
extern VOID
MockAllocatePool (
  UINT32  AvailableAllocations
  );

extern VOID
MockAllocateZeroPool (
  UINT32  AvailableAllocations
  );

//
// Suite registrars exported by the companion files.
//
EFI_STATUS
EFIAPI
RegisterContractSuite (
  IN UNIT_TEST_FRAMEWORK_HANDLE  Framework
  );

EFI_STATUS
EFIAPI
RegisterIdentitySuite (
  IN UNIT_TEST_FRAMEWORK_HANDLE  Framework
  );

EFI_STATUS
EFIAPI
RegisterBugSuite (
  IN UNIT_TEST_FRAMEWORK_HANDLE  Framework
  );

//
// Dummy parser handle for the regression cases (HW_INFO_PARSER_HANDLE is
// VOID *).
//
STATIC UINTN  mHandleSentinel = 0xE7F0A5B4;

//
// Per-test prerequisite: clear all programmable stub state so each test
// starts from a clean baseline. The default MpCoreInfoGetPlatformInfo
// status after reset is EFI_DEVICE_ERROR, which is exactly what the
// MpCoreInfoFails regression expects.
//
STATIC
UNIT_TEST_STATUS
EFIAPI
RegressionTestPrerequisite (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CacheInfoTestStubs_Reset ();
  MockAllocatePool (MAX_UINT32);
  MockAllocateZeroPool (MAX_UINT32);
  return UNIT_TEST_PASSED;
}

//
// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------
//

UNIT_TEST_STATUS
EFIAPI
TestCacheInfo_NullHandle (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CACHE_HIERARCHY_INFO_SOCKET  *Info = NULL;

  UT_EXPECT_ASSERT_FAILURE (CacheInfoParser (NULL, 0, &Info), NULL);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestCacheInfo_NullHierarchyInfo (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    CacheInfoParser (&mHandleSentinel, 0, NULL),
    EFI_INVALID_PARAMETER
    );
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestCacheInfo_MpCoreInfoFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CACHE_HIERARCHY_INFO_SOCKET  *Info = NULL;

  //
  // The programmable stub layer's default MpCoreInfoGetPlatformInfo
  // status (set by CacheInfoTestStubs_Reset() in the prerequisite) is
  // EFI_DEVICE_ERROR. The first MpCoreInfo call happens inside
  // AllocateCacheHierarchyInfo, so the parser propagates the error.
  //
  UT_ASSERT_STATUS_EQUAL (
    CacheInfoParser (&mHandleSentinel, 0, &Info),
    EFI_DEVICE_ERROR
    );
  return UNIT_TEST_PASSED;
}

//
// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------
//

EFI_STATUS
EFIAPI
UefiTestMain (
  VOID
  )
{
  EFI_STATUS                  Status;
  UNIT_TEST_FRAMEWORK_HANDLE  Framework;
  UNIT_TEST_SUITE_HANDLE      Suite;

  Framework = NULL;
  Status    = InitUnitTestFramework (
                &Framework,
                UNIT_TEST_NAME,
                gEfiCallerBaseName,
                UNIT_TEST_VERSION
                );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "CacheInfoParser",
             "Cache.InfoParser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "NULL handle triggers ASSERT", "NullHandle", TestCacheInfo_NullHandle, RegressionTestPrerequisite, NULL, NULL);
  AddTestCase (Suite, "NULL HierarchyInfo returns EFI_INVALID_PARAMETER", "NullHierarchyInfo", TestCacheInfo_NullHierarchyInfo, RegressionTestPrerequisite, NULL, NULL);
  AddTestCase (Suite, "MpCoreInfoGetPlatformInfo failure propagated", "MpCoreInfoFails", TestCacheInfo_MpCoreInfoFails, RegressionTestPrerequisite, NULL, NULL);

  //
  // Register the companion suites (topology contract, identity
  // contract, bug-fix verification).
  //
  Status = RegisterContractSuite (Framework);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  Status = RegisterIdentitySuite (Framework);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  Status = RegisterBugSuite (Framework);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  Status = RunAllTestSuites (Framework);

Done:
  if (Framework != NULL) {
    FreeUnitTestFramework (Framework);
  }

  return Status;
}

int
main (
  int   argc,
  char  *argv[]
  )
{
  return UefiTestMain ();
}
