/** @file

  Host-based unit tests for RedfishHostInterfaceControlDxe.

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
#include <IndustryStandard/SmBios.h>
#include <Library/BaseMemoryLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/Smbios.h>
#include <Protocol/UsbNicInfoProtocol.h>

#include "../RedfishHostInterfaceControlDxe.h"

#define UNIT_TEST_NAME     "RedfishHostInterfaceControlDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"
#define UNIT_TEST_RECORDS  3

STATIC UINT8                    mPcdRedfishHostInterface;
STATIC EFI_STATUS               mAfterProvisioningStatus;
STATIC UINTN                    mAfterProvisioningCallCount;
STATIC EFI_EVENT_NOTIFY         mAfterProvisioningNotify;
STATIC EFI_EVENT                mAfterProvisioningEvent;
STATIC EFI_STATUS               mReadyToBootStatus;
STATIC UINTN                    mReadyToBootCallCount;
STATIC EFI_EVENT_NOTIFY         mReadyToBootNotify;
STATIC EFI_EVENT                mReadyToBootEvent;
STATIC EFI_STATUS               mLocateSmbiosStatus;
STATIC EFI_STATUS               mLocateUsbNicStatus;
STATIC UINTN                    mLocateSmbiosCallCount;
STATIC UINTN                    mLocateUsbNicCallCount;
STATIC EFI_SMBIOS_PROTOCOL      mSmbiosProtocol;
STATIC EFI_SMBIOS_TABLE_HEADER  mSmbiosRecords[UNIT_TEST_RECORDS];
STATIC UINTN                    mSmbiosRecordCount;
STATIC UINTN                    mSmbiosRecordIndex;
STATIC UINTN                    mSmbiosGetNextCallCount;
STATIC EFI_STATUS               mSmbiosRemoveStatus;
STATIC UINTN                    mSmbiosRemoveCallCount;
STATIC EFI_SMBIOS_HANDLE        mRemovedSmbiosHandle;
STATIC UINTN                    mCloseEventCallCount;
STATIC EFI_EVENT                mLastClosedEvent;
STATIC UINTN                    mReportStatusCodeCallCount;
STATIC EFI_STATUS_CODE_TYPE     mLastStatusCodeType;
STATIC EFI_STATUS_CODE_VALUE    mLastStatusCodeValue;
STATIC CHAR8                    mLastExtendedData[sizeof (REDFISH_HOST_INTERFACE_MISSING)];

STATIC
UINT8
UnitTestPcdGet8_PcdRedfishHostInterface (
  VOID
  )
{
  return mPcdRedfishHostInterface;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestReportStatusCodeWithExtendedData (
  IN EFI_STATUS_CODE_TYPE   Type,
  IN EFI_STATUS_CODE_VALUE  Value,
  IN CONST VOID             *ExtendedData,
  IN UINTN                  ExtendedDataSize
  )
{
  mReportStatusCodeCallCount++;
  mLastStatusCodeType  = Type;
  mLastStatusCodeValue = Value;

  ZeroMem (mLastExtendedData, sizeof (mLastExtendedData));
  if (ExtendedData != NULL) {
    CopyMem (
      mLastExtendedData,
      ExtendedData,
      MIN (ExtendedDataSize, sizeof (mLastExtendedData))
      );
  }

  return EFI_SUCCESS;
}

#undef PcdGet8
#define PcdGet8(TokenName)  UnitTestPcdGet8_##TokenName ()

#undef REPORT_STATUS_CODE_WITH_EXTENDED_DATA
#define REPORT_STATUS_CODE_WITH_EXTENDED_DATA(Type, Value, ExtendedData, ExtendedDataSize) \
  UnitTestReportStatusCodeWithExtendedData (                                               \
    Type,                                                                                  \
    Value,                                                                                 \
    ExtendedData,                                                                          \
    ExtendedDataSize                                                                       \
    )

#include "../RedfishHostInterfaceControlDxe.c"

EFI_STATUS
EFIAPI
CreateAfterProvisioningEvent (
  IN  EFI_EVENT_NOTIFY NotifyFunction, OPTIONAL
  IN  VOID             *NotifyContext, OPTIONAL
  OUT EFI_EVENT        *AfterProvisioningEvent
  )
{
  mAfterProvisioningCallCount++;
  assert_ptr_equal (NotifyFunction, RedfishAfterProvisioning);
  assert_null (NotifyContext);
  assert_non_null (AfterProvisioningEvent);

  if (EFI_ERROR (mAfterProvisioningStatus)) {
    return mAfterProvisioningStatus;
  }

  mAfterProvisioningNotify = NotifyFunction;
  *AfterProvisioningEvent  = mAfterProvisioningEvent;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
EfiCreateEventReadyToBootEx (
  IN EFI_TPL           NotifyTpl,
  IN EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN VOID              *NotifyContext OPTIONAL,
  OUT EFI_EVENT        *ReadyToBootEvent
  )
{
  mReadyToBootCallCount++;
  assert_int_equal (NotifyTpl, TPL_CALLBACK);
  assert_ptr_equal (NotifyFunction, HostInterfaceReadyToBoot);
  assert_null (NotifyContext);
  assert_non_null (ReadyToBootEvent);

  if (EFI_ERROR (mReadyToBootStatus)) {
    return mReadyToBootStatus;
  }

  mReadyToBootNotify = NotifyFunction;
  *ReadyToBootEvent  = mReadyToBootEvent;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateProtocol (
  IN  EFI_GUID *Protocol,
  IN  VOID *Registration, OPTIONAL
  OUT VOID      **Interface
  )
{
  assert_null (Registration);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gEfiSmbiosProtocolGuid)) {
    mLocateSmbiosCallCount++;
    if (EFI_ERROR (mLocateSmbiosStatus)) {
      return mLocateSmbiosStatus;
    }

    *Interface = &mSmbiosProtocol;
    return EFI_SUCCESS;
  }

  if (CompareGuid (Protocol, &gNVIDIAUsbNicInfoProtocolGuid)) {
    mLocateUsbNicCallCount++;
    if (EFI_ERROR (mLocateUsbNicStatus)) {
      return mLocateUsbNicStatus;
    }

    *Interface = (VOID *)(UINTN)0x12345678;
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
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
UnitTestSmbiosGetNext (
  IN     CONST EFI_SMBIOS_PROTOCOL  *This,
  IN OUT EFI_SMBIOS_HANDLE          *SmbiosHandle,
  IN     EFI_SMBIOS_TYPE            *Type      OPTIONAL,
  OUT EFI_SMBIOS_TABLE_HEADER       **Record,
  OUT EFI_HANDLE                    *ProducerHandle OPTIONAL
  )
{
  mSmbiosGetNextCallCount++;
  assert_ptr_equal (This, &mSmbiosProtocol);
  assert_non_null (SmbiosHandle);
  assert_null (Type);
  assert_non_null (Record);
  assert_null (ProducerHandle);

  if (mSmbiosRecordIndex >= mSmbiosRecordCount) {
    *SmbiosHandle = SMBIOS_HANDLE_PI_RESERVED;
    return EFI_NOT_FOUND;
  }

  *SmbiosHandle = (EFI_SMBIOS_HANDLE)(mSmbiosRecordIndex + 1);
  *Record       = &mSmbiosRecords[mSmbiosRecordIndex];
  mSmbiosRecordIndex++;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSmbiosRemove (
  IN CONST EFI_SMBIOS_PROTOCOL  *This,
  IN EFI_SMBIOS_HANDLE          SmbiosHandle
  )
{
  mSmbiosRemoveCallCount++;
  mRemovedSmbiosHandle = SmbiosHandle;
  assert_ptr_equal (This, &mSmbiosProtocol);
  return mSmbiosRemoveStatus;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mSmbiosRecords, sizeof (mSmbiosRecords));
  ZeroMem (mLastExtendedData, sizeof (mLastExtendedData));

  mPcdRedfishHostInterface    = REDFISH_HOST_INTERFACE_DISABLE;
  mAfterProvisioningStatus    = EFI_SUCCESS;
  mAfterProvisioningCallCount = 0;
  mAfterProvisioningNotify    = NULL;
  mAfterProvisioningEvent     = (EFI_EVENT)(UINTN)0xA5A50001;
  mReadyToBootStatus          = EFI_SUCCESS;
  mReadyToBootCallCount       = 0;
  mReadyToBootNotify          = NULL;
  mReadyToBootEvent           = (EFI_EVENT)(UINTN)0xA5A50002;
  mLocateSmbiosStatus         = EFI_SUCCESS;
  mLocateUsbNicStatus         = EFI_SUCCESS;
  mLocateSmbiosCallCount      = 0;
  mLocateUsbNicCallCount      = 0;
  mSmbiosRecordCount          = 0;
  mSmbiosRecordIndex          = 0;
  mSmbiosGetNextCallCount     = 0;
  mSmbiosRemoveStatus         = EFI_SUCCESS;
  mSmbiosRemoveCallCount      = 0;
  mRemovedSmbiosHandle        = SMBIOS_HANDLE_PI_RESERVED;
  mCloseEventCallCount        = 0;
  mLastClosedEvent            = NULL;
  mReportStatusCodeCallCount  = 0;
  mLastStatusCodeType         = 0;
  mLastStatusCodeValue        = 0;
  mEvent                      = NULL;
  mSmbiosProtocol.GetNext     = UnitTestSmbiosGetNext;
  mSmbiosProtocol.Remove      = UnitTestSmbiosRemove;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->LocateProtocol = UnitTestLocateProtocol;
  gBS->CloseEvent     = UnitTestCloseEvent;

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
TestEntryDisabledRegistersProvisioningAndReadyToBoot (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPcdRedfishHostInterface = REDFISH_HOST_INTERFACE_DISABLE;

  UT_ASSERT_NOT_EFI_ERROR (
    RedfishHostInterfaceControlEntryPoint (NULL, NULL)
    );
  UT_ASSERT_EQUAL (mAfterProvisioningCallCount, 1);
  UT_ASSERT_EQUAL (mAfterProvisioningNotify, RedfishAfterProvisioning);
  UT_ASSERT_EQUAL (mEvent, mAfterProvisioningEvent);
  UT_ASSERT_EQUAL (mReadyToBootCallCount, 1);
  UT_ASSERT_EQUAL (mReadyToBootNotify, HostInterfaceReadyToBoot);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryEnabledRegistersReadyToBootOnly (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPcdRedfishHostInterface = 1;

  UT_ASSERT_NOT_EFI_ERROR (
    RedfishHostInterfaceControlEntryPoint (NULL, NULL)
    );
  UT_ASSERT_EQUAL (mAfterProvisioningCallCount, 0);
  UT_ASSERT_EQUAL (mEvent, NULL);
  UT_ASSERT_EQUAL (mReadyToBootCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAfterProvisioningRemovesType42 (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mEvent                   = mAfterProvisioningEvent;
  mSmbiosRecordCount       = 2;
  mSmbiosRecords[0].Type   = SMBIOS_TYPE_BIOS_INFORMATION;
  mSmbiosRecords[1].Type   = SMBIOS_TYPE_MANAGEMENT_CONTROLLER_HOST_INTERFACE;
  mSmbiosRecords[1].Length = sizeof (EFI_SMBIOS_TABLE_HEADER);
  mSmbiosRecords[1].Handle = 2;

  RedfishAfterProvisioning (mAfterProvisioningEvent, NULL);
  UT_ASSERT_EQUAL (mLocateSmbiosCallCount, 1);
  UT_ASSERT_EQUAL (mSmbiosGetNextCallCount, 2);
  UT_ASSERT_EQUAL (mSmbiosRemoveCallCount, 1);
  UT_ASSERT_EQUAL (mRemovedSmbiosHandle, 2);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, mAfterProvisioningEvent);
  UT_ASSERT_EQUAL (mEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAfterProvisioningClosesWhenSmbiosMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mEvent              = mAfterProvisioningEvent;
  mLocateSmbiosStatus = EFI_NOT_FOUND;

  RedfishAfterProvisioning (mAfterProvisioningEvent, NULL);
  UT_ASSERT_EQUAL (mLocateSmbiosCallCount, 1);
  UT_ASSERT_EQUAL (mSmbiosGetNextCallCount, 0);
  UT_ASSERT_EQUAL (mSmbiosRemoveCallCount, 0);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAfterProvisioningClosesWhenType42Missing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mEvent                 = mAfterProvisioningEvent;
  mSmbiosRecordCount     = 1;
  mSmbiosRecords[0].Type = SMBIOS_TYPE_BIOS_INFORMATION;

  RedfishAfterProvisioning (mAfterProvisioningEvent, NULL);
  UT_ASSERT_EQUAL (mLocateSmbiosCallCount, 1);
  UT_ASSERT_EQUAL (mSmbiosGetNextCallCount, 2);
  UT_ASSERT_EQUAL (mSmbiosRemoveCallCount, 0);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAfterProvisioningClosesWhenRemoveFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mEvent                   = mAfterProvisioningEvent;
  mSmbiosRecordCount       = 1;
  mSmbiosRecords[0].Type   = SMBIOS_TYPE_MANAGEMENT_CONTROLLER_HOST_INTERFACE;
  mSmbiosRecords[0].Length = sizeof (EFI_SMBIOS_TABLE_HEADER);
  mSmbiosRecords[0].Handle = 1;
  mSmbiosRemoveStatus      = EFI_DEVICE_ERROR;

  RedfishAfterProvisioning (mAfterProvisioningEvent, NULL);
  UT_ASSERT_EQUAL (mSmbiosRemoveCallCount, 1);
  UT_ASSERT_EQUAL (mRemovedSmbiosHandle, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyToBootReportsMissingUsbNic (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocateUsbNicStatus = EFI_NOT_FOUND;

  HostInterfaceReadyToBoot (mReadyToBootEvent, NULL);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, mReadyToBootEvent);
  UT_ASSERT_EQUAL (mLocateUsbNicCallCount, 1);
  UT_ASSERT_EQUAL (mReportStatusCodeCallCount, 1);
  UT_ASSERT_EQUAL (mLastStatusCodeType, EFI_ERROR_CODE | EFI_ERROR_MAJOR);
  UT_ASSERT_EQUAL (
    mLastStatusCodeValue,
    EFI_COMPUTING_UNIT_MANAGEABILITY |
    EFI_MANAGEABILITY_EC_REDFISH_HOST_INTERFACE_ERROR
    );
  UT_ASSERT_MEM_EQUAL (
    mLastExtendedData,
    REDFISH_HOST_INTERFACE_MISSING,
    sizeof (REDFISH_HOST_INTERFACE_MISSING)
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryLogsRegistrationFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mAfterProvisioningStatus = EFI_OUT_OF_RESOURCES;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishHostInterfaceControlEntryPoint (NULL, NULL)
    );
  UT_ASSERT_EQUAL (mAfterProvisioningCallCount, 1);
  UT_ASSERT_EQUAL (mEvent, NULL);
  UT_ASSERT_EQUAL (mReadyToBootCallCount, 1);

  ResetTestState ();
  mReadyToBootStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishHostInterfaceControlEntryPoint (NULL, NULL)
    );
  UT_ASSERT_EQUAL (mAfterProvisioningCallCount, 1);
  UT_ASSERT_EQUAL (mEvent, mAfterProvisioningEvent);
  UT_ASSERT_EQUAL (mReadyToBootCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyToBootSkipsReportWhenUsbNicExists (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  HostInterfaceReadyToBoot (mReadyToBootEvent, NULL);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLocateUsbNicCallCount, 1);
  UT_ASSERT_EQUAL (mReportStatusCodeCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnloadClosesProvisioningEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mEvent = mAfterProvisioningEvent;

  UT_ASSERT_NOT_EFI_ERROR (RedfishHostInterfaceControlUnload (NULL));
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, mAfterProvisioningEvent);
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
             "Redfish host interface control",
             "RedfishHostInterfaceControlDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Register after-provisioning and ReadyToBoot when disabled",
    "EntryDisabled",
    TestEntryDisabledRegistersProvisioningAndReadyToBoot,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Register only ReadyToBoot when enabled",
    "EntryEnabled",
    TestEntryEnabledRegistersReadyToBootOnly,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Remove SMBIOS Type42 after provisioning",
    "RemoveType42",
    TestAfterProvisioningRemovesType42,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Close after-provisioning event when SMBIOS is missing",
    "MissingSmbios",
    TestAfterProvisioningClosesWhenSmbiosMissing,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Close after-provisioning event when SMBIOS Type42 is missing",
    "MissingType42",
    TestAfterProvisioningClosesWhenType42Missing,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Close after-provisioning event when SMBIOS remove fails",
    "RemoveType42Failure",
    TestAfterProvisioningClosesWhenRemoveFails,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Report a missing USB NIC at ReadyToBoot",
    "MissingUsbNic",
    TestReadyToBootReportsMissingUsbNic,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip missing-interface report when USB NIC exists",
    "UsbNicExists",
    TestReadyToBootSkipsReportWhenUsbNicExists,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Tolerate Redfish host interface event registration failures",
    "EntryRegistrationFailures",
    TestEntryLogsRegistrationFailures,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Close provisioning event on unload",
    "UnloadClosesEvent",
    TestUnloadClosesProvisioningEvent,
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
