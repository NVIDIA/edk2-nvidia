/** @file
  Host-based unit tests for VarCheckLockAllDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiDxe.h>
#include <Uefi.h>

#include <Guid/EventGroup.h>
#include <Guid/VarCheckLockAllMmi.h>
#include <HostBasedTestStubLib/PcdStubLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/MmCommunication2.h>

#include "../VarCheckLockAllDxe.c"

#define UNIT_TEST_NAME     "VarCheckLockAllDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC EFI_MM_COMMUNICATION2_PROTOCOL  mMmCommunication2Protocol;
STATIC EFI_EVENT                       mSavedReadyToBootEvent;
STATIC UINTN                           mExpectedFunctions[4];
STATIC UINTN                           mExpectedFunctionCount;
STATIC UINTN                           mCommunicateCallCount;
STATIC EFI_STATUS                      mMmReturnStatus;
STATIC EFI_STATUS                      mCommunicateStatus;

STATIC
VOID
SetExpectedFunctions (
  IN CONST UINTN  *Functions,
  IN UINTN        FunctionCount
  )
{
  CopyMem (
    mExpectedFunctions,
    Functions,
    sizeof (mExpectedFunctions[0]) * FunctionCount
    );
  mExpectedFunctionCount = FunctionCount;
}

STATIC
VOID
ValidateExceptionPayload (
  IN MM_VAR_CHECK_LOCK_ALL_COMM_EXCEPTION  *Exception
  )
{
  assert_true (CompareGuid (&Exception->VendorGuid, &gNVIDIATokenSpaceGuid));
  assert_int_equal (StrCmp (Exception->VariableName, L"RTC_OFFSET"), 0);
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCommunicate (
  IN CONST EFI_MM_COMMUNICATION2_PROTOCOL  *This,
  IN OUT VOID                              *CommBufferPhysical,
  IN OUT VOID                              *CommBufferVirtual,
  IN OUT UINTN                             *CommSize OPTIONAL
  )
{
  EFI_MM_COMMUNICATE_HEADER          *Header;
  MM_VAR_CHECK_LOCK_ALL_COMM_HEADER  *FuncHeader;

  assert_ptr_equal (This, &mMmCommunication2Protocol);
  assert_non_null (CommBufferPhysical);
  assert_non_null (CommBufferVirtual);
  assert_ptr_equal (CommBufferPhysical, mVariableBufferPhysical);
  assert_ptr_equal (CommBufferVirtual, mVariableBuffer);
  assert_non_null (CommSize);
  assert_true (*CommSize >= OFFSET_OF (EFI_MM_COMMUNICATE_HEADER, Data));
  assert_true (mCommunicateCallCount < mExpectedFunctionCount);

  Header = (EFI_MM_COMMUNICATE_HEADER *)CommBufferVirtual;
  assert_true (CompareGuid (&Header->HeaderGuid, &gVarCheckLockAllGuid));

  FuncHeader = (MM_VAR_CHECK_LOCK_ALL_COMM_HEADER *)Header->Data;
  assert_int_equal (
    FuncHeader->Function,
    mExpectedFunctions[mCommunicateCallCount]
    );

  if (FuncHeader->Function == MM_VAR_CHECK_LOCK_ALL_ADD_EXCEPTION) {
    ValidateExceptionPayload (
      (MM_VAR_CHECK_LOCK_ALL_COMM_EXCEPTION *)(FuncHeader + 1)
      );
  }

  FuncHeader->ReturnStatus = mMmReturnStatus;
  mCommunicateCallCount++;
  return mCommunicateStatus;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiPcdInit ();
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);

  mMmCommunication2Protocol.Communicate = UnitTestCommunicate;
  mSavedReadyToBootEvent                = NULL;
  mExpectedFunctionCount                = 0;
  mCommunicateCallCount                 = 0;
  mMmReturnStatus                       = EFI_SUCCESS;
  mCommunicateStatus                    = EFI_SUCCESS;
  mMmCommunication2                     = NULL;
  mReadyToBootEvent                     = NULL;
  mVariableBuffer                       = NULL;
  mVariableBufferPhysical               = NULL;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (mVariableBuffer != NULL) {
    FreePool (mVariableBuffer);
    mVariableBuffer         = NULL;
    mVariableBufferPhysical = NULL;
  }

  UefiRuntimeServicesTableDeinit (FALSE);
  UefiBootServicesTableDeinit ();
  UefiPcdClear ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDisabledReturnsSuccessWithoutWork (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockLibPcdGet8 (_PCD_TOKEN_PcdLockAllVariables, 0);

  UT_ASSERT_NOT_EFI_ERROR (VarCheckLockAllDxeEntryPoint (NULL, NULL));
  UT_ASSERT_EQUAL (mCommunicateCallCount, 0);
  UT_ASSERT_EQUAL (mVariableBuffer, NULL);
  UT_ASSERT_EQUAL (mReadyToBootEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnabledReturnsLocateProtocolFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockLibPcdGet8 (_PCD_TOKEN_PcdLockAllVariables, 1);
  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );

  UT_EXPECT_ASSERT_FAILURE (
    VarCheckLockAllDxeEntryPoint (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnabledAddsExceptionAndRegistersEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CONST UINTN  Functions[] = {
    MM_VAR_CHECK_LOCK_ALL_ADD_EXCEPTION
  };

  MockLibPcdGet8 (_PCD_TOKEN_PcdLockAllVariables, 1);
  SetExpectedFunctions (Functions, ARRAY_SIZE (Functions));
  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    &mMmCommunication2Protocol,
    EFI_SUCCESS
    );
  MockUefiCreateEventEx (
    &gEfiEventReadyToBootGuid,
    &mSavedReadyToBootEvent,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (VarCheckLockAllDxeEntryPoint (NULL, NULL));
  UT_ASSERT_EQUAL (mCommunicateCallCount, ARRAY_SIZE (Functions));
  UT_ASSERT_NOT_EQUAL (mSavedReadyToBootEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyToBootActivatesVariableLock (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CONST UINTN  Functions[] = {
    MM_VAR_CHECK_LOCK_ALL_ADD_EXCEPTION,
    MM_VAR_CHECK_LOCK_ALL_ACTIVATE
  };

  MockLibPcdGet8 (_PCD_TOKEN_PcdLockAllVariables, 1);
  SetExpectedFunctions (Functions, ARRAY_SIZE (Functions));
  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    &mMmCommunication2Protocol,
    EFI_SUCCESS
    );
  MockUefiCreateEventEx (
    &gEfiEventReadyToBootGuid,
    &mSavedReadyToBootEvent,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (VarCheckLockAllDxeEntryPoint (NULL, NULL));
  UT_ASSERT_NOT_EFI_ERROR (gBS->SignalEvent (mSavedReadyToBootEvent));
  UT_ASSERT_EQUAL (mCommunicateCallCount, ARRAY_SIZE (Functions));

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
             "Driver",
             "VarCheckLockAllDxe.Driver",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Return success without work when lock-all is disabled",
    "Disabled",
    TestDisabledReturnsSuccessWithoutWork,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return LocateProtocol failure",
    "LocateFailure",
    TestEnabledReturnsLocateProtocolFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Add exception and register ReadyToBoot callback",
    "RegisterEvent",
    TestEnabledAddsExceptionAndRegistersEvent,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Activate variable lock at ReadyToBoot",
    "ActivateReadyToBoot",
    TestReadyToBootActivatesVariableLock,
    TestSetup,
    TestTeardown,
    NULL
    );

Done:
  Status = RunAllTestSuites (Framework);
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
