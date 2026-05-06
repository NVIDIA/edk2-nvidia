/** @file

  Host-based unit tests for DtOnlyPlatformDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "DtOnlyPlatformDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC EFI_STATUS  mDtbLoadStatus;
STATIC EFI_STATUS  mInstallConfigurationTableStatus;
STATIC UINTN       mDtbLoadCallCount;
STATIC UINTN       mInstallConfigurationTableCallCount;
STATIC VOID        *mLoadedDtb;
STATIC UINTN       mLoadedDtbSize;

#include "../DtOnlyPlatformDxe.c"

EFI_STATUS
EFIAPI
DtPlatformLoadDtb (
  OUT VOID   **Dtb,
  OUT UINTN  *DtbSize
  )
{
  mDtbLoadCallCount++;
  assert_non_null (Dtb);
  assert_non_null (DtbSize);

  if (EFI_ERROR (mDtbLoadStatus)) {
    return mDtbLoadStatus;
  }

  mLoadedDtbSize = 16;
  mLoadedDtb     = AllocatePool (mLoadedDtbSize);
  assert_non_null (mLoadedDtb);

  *Dtb     = mLoadedDtb;
  *DtbSize = mLoadedDtbSize;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallConfigurationTable (
  IN EFI_GUID  *Guid,
  IN VOID      *Table
  )
{
  mInstallConfigurationTableCallCount++;

  assert_ptr_equal (Guid, &gFdtTableGuid);
  assert_ptr_equal (Table, mLoadedDtb);

  return mInstallConfigurationTableStatus;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
InitTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  gBS->InstallConfigurationTable = UnitTestInstallConfigurationTable;

  mDtbLoadStatus                      = EFI_SUCCESS;
  mInstallConfigurationTableStatus    = EFI_SUCCESS;
  mDtbLoadCallCount                   = 0;
  mInstallConfigurationTableCallCount = 0;
  mLoadedDtb                          = NULL;
  mLoadedDtbSize                      = 0;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
CleanTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (mLoadedDtb != NULL) {
    FreePool (mLoadedDtb);
    mLoadedDtb = NULL;
  }

  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointInstallsLoadedDtb (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = DtPlatformDxeEntryPoint (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mDtbLoadCallCount, 1);
  UT_ASSERT_EQUAL (mInstallConfigurationTableCallCount, 1);
  UT_ASSERT_EQUAL (mLoadedDtbSize, 16);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsDtbLoadFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtbLoadStatus = EFI_NOT_FOUND;

  UT_EXPECT_ASSERT_FAILURE (
    DtPlatformDxeEntryPoint (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mDtbLoadCallCount, 1);
  UT_ASSERT_EQUAL (mInstallConfigurationTableCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallConfigurationTableStatus = EFI_DEVICE_ERROR;

  UT_EXPECT_ASSERT_FAILURE (
    DtPlatformDxeEntryPoint (NULL, NULL),
    NULL
    );
  mLoadedDtb = NULL;

  UT_ASSERT_EQUAL (mDtbLoadCallCount, 1);
  UT_ASSERT_EQUAL (mInstallConfigurationTableCallCount, 1);

  return UNIT_TEST_PASSED;
}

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
  Suite     = NULL;

  Status = InitUnitTestFramework (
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
             "DtOnlyPlatformDxe",
             "DtOnlyPlatformDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (
    Suite,
    "Entry point installs loaded DTB",
    "EntryInstallsLoadedDtb",
    TestEntryPointInstallsLoadedDtb,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point returns DTB load failure",
    "EntryDtbLoadFailure",
    TestEntryPointReturnsDtbLoadFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point returns config table install failure",
    "EntryInstallFailure",
    TestEntryPointReturnsInstallFailure,
    InitTest,
    CleanTest,
    NULL
    );

  Status = RunAllTestSuites (Framework);

Exit:
  FreeUnitTestFramework (Framework);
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
