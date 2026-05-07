/** @file

  Host-based unit tests for CapsuleUpdatePolicyDxe.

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
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/CapsuleUpdatePolicy.h>

#define UNIT_TEST_NAME     "CapsuleUpdatePolicyDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"
#define TEST_HANDLE        ((EFI_HANDLE)0xCAFE0001)

STATIC EFI_STATUS  mInstallStatus;
STATIC UINTN       mLocateProtocolCallCount;
STATIC UINTN       mInstallCallCount;
STATIC EFI_GUID    *mInstalledProtocolGuid;
STATIC VOID        *mInstalledProtocol;

#include "../CapsuleUpdatePolicyDxe.c"

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateProtocol (
  IN  EFI_GUID  *Protocol,
  IN  VOID      *Registration OPTIONAL,
  OUT VOID      **Interface
  )
{
  mLocateProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gNVIDIACapsuleUpdatePolicyProtocolGuid));
  assert_null (Registration);
  assert_non_null (Interface);

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  VA_LIST  Args;

  mInstallCallCount++;
  assert_ptr_equal (Handle, &mHandle);

  if (!EFI_ERROR (mInstallStatus)) {
    *Handle = TEST_HANDLE;
  }

  VA_START (Args, Handle);
  mInstalledProtocolGuid = VA_ARG (Args, EFI_GUID *);
  mInstalledProtocol     = VA_ARG (Args, VOID *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  return mInstallStatus;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mHandle                  = NULL;
  mInstallStatus           = EFI_SUCCESS;
  mLocateProtocolCallCount = 0;
  mInstallCallCount        = 0;
  mInstalledProtocolGuid   = NULL;
  mInstalledProtocol       = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  ResetTestState ();

  gBS->LocateProtocol                    = UnitTestLocateProtocol;
  gBS->InstallMultipleProtocolInterfaces =
    UnitTestInstallMultipleProtocolInterfaces;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPolicyCallbacksReturnExpectedDefaults (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  BOOLEAN  Good;

  Good = FALSE;
  UT_ASSERT_NOT_EFI_ERROR (
    mCapsuleUpdatePolicy.CheckSystemPower (&mCapsuleUpdatePolicy, &Good)
    );
  UT_ASSERT_TRUE (Good);

  Good = FALSE;
  UT_ASSERT_NOT_EFI_ERROR (
    mCapsuleUpdatePolicy.CheckSystemThermal (&mCapsuleUpdatePolicy, &Good)
    );
  UT_ASSERT_TRUE (Good);

  Good = FALSE;
  UT_ASSERT_NOT_EFI_ERROR (
    mCapsuleUpdatePolicy.CheckSystemEnvironment (&mCapsuleUpdatePolicy, &Good)
    );
  UT_ASSERT_TRUE (Good);

  UT_ASSERT_TRUE (
    mCapsuleUpdatePolicy.IsLowestSupportedVersionCheckRequired (
                           &mCapsuleUpdatePolicy
                           )
    );
  UT_ASSERT_FALSE (
    mCapsuleUpdatePolicy.IsLockFmpDeviceAtLockEventGuidRequired (
                           &mCapsuleUpdatePolicy
                           )
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (CapsuleUpdatePolicyInitialize (NULL, NULL));

  UT_ASSERT_EQUAL (mLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_TRUE (
    CompareGuid (mInstalledProtocolGuid, &gNVIDIACapsuleUpdatePolicyProtocolGuid)
    );
  UT_ASSERT_EQUAL ((UINTN)mInstalledProtocol, (UINTN)&mCapsuleUpdatePolicy);
  UT_ASSERT_EQUAL ((UINTN)mHandle, (UINTN)TEST_HANDLE);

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

  DEBUG ((DEBUG_INFO, "%a v%a\n", UNIT_TEST_NAME, UNIT_TEST_VERSION));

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
             "Capsule Update Policy",
             "CapsuleUpdatePolicy",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Return default capsule policy decisions",
    "PolicyDefaults",
    TestPolicyCallbacksReturnExpectedDefaults,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install capsule update policy protocol",
    "InstallProtocol",
    TestInitializeInstallsProtocol,
    TestSetup,
    TestTeardown,
    NULL
    );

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
