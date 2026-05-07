/** @file

  Host-based unit tests for RedfishCipherDxe.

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
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#include <Library/BaseMemoryLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#include "../RedfishCipherDxe.h"

#define UNIT_TEST_NAME     "RedfishCipherDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC EFI_STATUS        mCreateEventStatus;
STATIC EFI_EVENT_NOTIFY  mReadyNotify;
STATIC VOID              *mReadyContext;
STATIC EFI_EVENT         mReadyEvent;
STATIC UINTN             mCreateEventCallCount;
STATIC UINTN             mCloseEventCallCount;
STATIC EFI_EVENT         mLastClosedEvent;
STATIC EFI_STATUS        mGetVariableStatus;
STATIC UINTN             mGetVariableCallCount;
STATIC EFI_STATUS        mSetVariableStatus;
STATIC UINTN             mSetVariableCallCount;
STATIC UINTN             mLastCipherListSize;

STATIC
EFI_STATUS
EFIAPI
UnitTestGetVariable (
  IN CHAR16     *Name,
  IN EFI_GUID   *Guid,
  OUT UINT32    *Attributes OPTIONAL,
  IN OUT UINTN  *Size,
  OUT VOID      *Data OPTIONAL
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestSetVariable (
  IN CHAR16    *Name,
  IN EFI_GUID  *Guid,
  IN UINT32    Attributes,
  IN UINTN     Size,
  IN VOID      *Data
  );

#include "../RedfishCipherDxe.c"

STATIC EFI_TLS_CIPHER  mLastCipherList[ARRAY_SIZE (mTlsHttpsCipher)];

EFI_STATUS
EFIAPI
CreateReadyToProvisioningEvent (
  IN  EFI_EVENT_NOTIFY NotifyFunction, OPTIONAL
  IN  VOID             *NotifyContext, OPTIONAL
  OUT EFI_EVENT        *ReadyToProvisioningEvent
  )
{
  mCreateEventCallCount++;
  assert_ptr_equal (NotifyFunction, RedfishReadyToProvisioning);
  assert_null (NotifyContext);
  assert_non_null (ReadyToProvisioningEvent);

  if (EFI_ERROR (mCreateEventStatus)) {
    return mCreateEventStatus;
  }

  mReadyNotify              = NotifyFunction;
  mReadyContext             = NotifyContext;
  *ReadyToProvisioningEvent = mReadyEvent;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  mCloseEventCallCount++;
  mLastClosedEvent = Event;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestGetVariable (
  IN CHAR16     *Name,
  IN EFI_GUID   *Guid,
  OUT UINT32    *Attributes OPTIONAL,
  IN OUT UINTN  *Size,
  OUT VOID      *Data OPTIONAL
  )
{
  mGetVariableCallCount++;
  assert_memory_equal (Name, EDKII_HTTP_TLS_CIPHER_LIST_VARIABLE, StrSize (Name));
  assert_true (CompareGuid (Guid, &gEdkiiHttpTlsCipherListGuid));
  assert_null (Attributes);
  assert_non_null (Size);
  assert_null (Data);

  if (mGetVariableStatus == EFI_BUFFER_TOO_SMALL) {
    *Size = sizeof (mTlsHttpsCipher);
  }

  return mGetVariableStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSetVariable (
  IN CHAR16    *Name,
  IN EFI_GUID  *Guid,
  IN UINT32    Attributes,
  IN UINTN     Size,
  IN VOID      *Data
  )
{
  mSetVariableCallCount++;
  assert_memory_equal (Name, EDKII_HTTP_TLS_CIPHER_LIST_VARIABLE, StrSize (Name));
  assert_true (CompareGuid (Guid, &gEdkiiHttpTlsCipherListGuid));
  assert_int_equal (Attributes, EFI_VARIABLE_BOOTSERVICE_ACCESS);
  assert_int_equal (Size, sizeof (mTlsHttpsCipher));

  mLastCipherListSize = Size;
  CopyMem (mLastCipherList, Data, Size);

  return mSetVariableStatus;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mCreateEventStatus    = EFI_SUCCESS;
  mReadyNotify          = NULL;
  mReadyContext         = NULL;
  mReadyEvent           = (EFI_EVENT)(UINTN)0x1234;
  mCreateEventCallCount = 0;
  mCloseEventCallCount  = 0;
  mLastClosedEvent      = NULL;
  mGetVariableStatus    = EFI_NOT_FOUND;
  mGetVariableCallCount = 0;
  mSetVariableStatus    = EFI_SUCCESS;
  mSetVariableCallCount = 0;
  mLastCipherListSize   = 0;
  ZeroMem (mLastCipherList, sizeof (mLastCipherList));

  mEvent = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
RedfishCipherUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);

  gBS->CloseEvent  = UnitTestCloseEvent;
  gRT->GetVariable = UnitTestGetVariable;
  gRT->SetVariable = UnitTestSetVariable;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
RedfishCipherUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiRuntimeServicesTableDeinit (FALSE);
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryRegistersReadyEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (RedfishCipherEntryPoint (NULL, NULL));
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mReadyNotify, RedfishReadyToProvisioning);
  UT_ASSERT_EQUAL (mEvent, mReadyEvent);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryIgnoresReadyEventError (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mCreateEventStatus = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_NOT_EFI_ERROR (RedfishCipherEntryPoint (NULL, NULL));
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyEventInstallsDefaultCipherList (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  RedfishReadyToProvisioning (mReadyEvent, NULL);

  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mLastCipherListSize, sizeof (mTlsHttpsCipher));
  UT_ASSERT_MEM_EQUAL (
    mLastCipherList,
    mTlsHttpsCipher,
    sizeof (mTlsHttpsCipher)
    );
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, mReadyEvent);
  UT_ASSERT_EQUAL (mEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyEventLeavesExistingCipherList (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetVariableStatus = EFI_BUFFER_TOO_SMALL;

  RedfishReadyToProvisioning (mReadyEvent, NULL);

  UT_ASSERT_EQUAL (mGetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 0);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, mReadyEvent);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyEventReturnsWhenSetVariableFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSetVariableStatus = EFI_DEVICE_ERROR;
  mEvent             = mReadyEvent;

  RedfishReadyToProvisioning (mReadyEvent, NULL);

  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 0);
  UT_ASSERT_EQUAL (mEvent, mReadyEvent);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnloadClosesRegisteredEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mEvent = mReadyEvent;

  UT_ASSERT_NOT_EFI_ERROR (RedfishCipherUnload (NULL));
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, mReadyEvent);
  UT_ASSERT_EQUAL (mEvent, NULL);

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
             "Redfish Cipher DXE",
             "RedfishCipherDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Register the ready-to-provisioning event",
    "EntryRegistersEvent",
    TestEntryRegistersReadyEvent,
    RedfishCipherUnitTestSetup,
    RedfishCipherUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Ignore ready-to-provisioning event registration errors",
    "EntryEventError",
    TestEntryIgnoresReadyEventError,
    RedfishCipherUnitTestSetup,
    RedfishCipherUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install the default cipher list when the variable is absent",
    "InstallDefaultCipherList",
    TestReadyEventInstallsDefaultCipherList,
    RedfishCipherUnitTestSetup,
    RedfishCipherUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Leave an existing cipher list unchanged",
    "ExistingCipherList",
    TestReadyEventLeavesExistingCipherList,
    RedfishCipherUnitTestSetup,
    RedfishCipherUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Keep the event open when setting the variable fails",
    "SetVariableFailure",
    TestReadyEventReturnsWhenSetVariableFails,
    RedfishCipherUnitTestSetup,
    RedfishCipherUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Close the registered event on unload",
    "UnloadClosesEvent",
    TestUnloadClosesRegisteredEvent,
    RedfishCipherUnitTestSetup,
    RedfishCipherUnitTestTeardown,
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
