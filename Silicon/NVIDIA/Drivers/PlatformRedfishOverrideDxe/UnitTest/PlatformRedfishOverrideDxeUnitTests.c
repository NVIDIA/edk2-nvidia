/** @file

  Host-based unit tests for PlatformRedfishOverrideDxe.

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
#include <NVIDIAStatusCodes.h>
#include <OemStatusCodes.h>
#include <Library/BaseMemoryLib.h>
#include <Library/ReportStatusCodeLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#undef REPORT_STATUS_CODE_WITH_EXTENDED_DATA
#define REPORT_STATUS_CODE_WITH_EXTENDED_DATA(Type, Value, ExtendedData, ExtendedDataSize) \
  UnitTestReportStatusCodeWithExtendedData (                                              \
    Type,                                                                                 \
    Value,                                                                                \
    ExtendedData,                                                                         \
    ExtendedDataSize                                                                      \
    )

#define UNIT_TEST_NAME     "PlatformRedfishOverrideDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC UINTN                  mReportStatusCodeCallCount;
STATIC EFI_STATUS_CODE_TYPE   mLastStatusCodeType;
STATIC EFI_STATUS_CODE_VALUE  mLastStatusCodeValue;
STATIC UINTN                  mLastExtendedDataSize;
STATIC CHAR8                  mLastExtendedData[sizeof (OEM_EC_DESC_REDFISH_CONFIG_CHANGED_AND_REBOOT)];
STATIC UINTN                  mValidateActiveBootChainCallCount;
STATIC UINTN                  mStatusRegResetCallCount;

STATIC
EFI_STATUS
EFIAPI
UnitTestReportStatusCodeWithExtendedData (
  IN EFI_STATUS_CODE_TYPE   Type,
  IN EFI_STATUS_CODE_VALUE  Value,
  IN CONST VOID             *ExtendedData,
  IN UINTN                  ExtendedDataSize
  );

#include "../PlatformRedfishOverrideDxe.c"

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
  mLastStatusCodeType   = Type;
  mLastStatusCodeValue  = Value;
  mLastExtendedDataSize = ExtendedDataSize;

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

VOID
EFIAPI
ValidateActiveBootChain (
  VOID
  )
{
  mValidateActiveBootChainCallCount++;
}

VOID
EFIAPI
StatusRegReset (
  VOID
  )
{
  mStatusRegResetCallCount++;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mReportStatusCodeCallCount        = 0;
  mLastStatusCodeType               = 0;
  mLastStatusCodeValue              = 0;
  mLastExtendedDataSize             = 0;
  mValidateActiveBootChainCallCount = 0;
  mStatusRegResetCallCount          = 0;
  ZeroMem (mLastExtendedData, sizeof (mLastExtendedData));
}

STATIC
UNIT_TEST_STATUS
EFIAPI
PlatformRedfishOverrideUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
PlatformRedfishOverrideUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnsupportedPhaseReturnsSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishNotifyPhase (
      &mRedfishOverrideProtocol,
      EdkiiRedfishPhaseMax
      )
    );
  UT_ASSERT_EQUAL (mReportStatusCodeCallCount, 0);
  UT_ASSERT_EQUAL (mValidateActiveBootChainCallCount, 0);
  UT_ASSERT_EQUAL (mStatusRegResetCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBeforeRebootReportsAndResets (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishNotifyPhase (
      &mRedfishOverrideProtocol,
      EdkiiRedfishPhaseBeforeReboot
      )
    );

  UT_ASSERT_EQUAL (mReportStatusCodeCallCount, 1);
  UT_ASSERT_EQUAL (
    mLastStatusCodeType,
    EFI_PROGRESS_CODE | EFI_OEM_PROGRESS_MAJOR
    );
  UT_ASSERT_EQUAL (
    mLastStatusCodeValue,
    EFI_CLASS_NV_FIRMWARE | EFI_NV_FW_UEFI_EC_REDFISH_CONFIG_CHANGED_AND_REBOOT
    );
  UT_ASSERT_EQUAL (
    mLastExtendedDataSize,
    sizeof (OEM_EC_DESC_REDFISH_CONFIG_CHANGED_AND_REBOOT)
    );
  UT_ASSERT_MEM_EQUAL (
    mLastExtendedData,
    OEM_EC_DESC_REDFISH_CONFIG_CHANGED_AND_REBOOT,
    sizeof (OEM_EC_DESC_REDFISH_CONFIG_CHANGED_AND_REBOOT)
    );
  UT_ASSERT_EQUAL (mValidateActiveBootChainCallCount, 1);
  UT_ASSERT_EQUAL (mStatusRegResetCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryInstallsOverrideProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE                       ImageHandle;
  EDKII_REDFISH_OVERRIDE_PROTOCOL  *InstalledProtocol;

  ImageHandle       = (EFI_HANDLE)(UINTN)0x12345678;
  InstalledProtocol = NULL;

  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gEdkiiRedfishOverrideProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishOverrideDxeDriverEntryPoint (ImageHandle, NULL)
    );
  UT_ASSERT_NOT_EQUAL (InstalledProtocol, NULL);
  UT_ASSERT_EQUAL (
    InstalledProtocol->Version,
    EDKII_REDFISH_OVERRIDE_PROTOCOL_REVISION
    );
  UT_ASSERT_EQUAL (
    InstalledProtocol->NotifyPhase,
    PlatformRedfishNotifyPhase
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryStillSucceedsOnInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE                       ImageHandle;
  EDKII_REDFISH_OVERRIDE_PROTOCOL  *InstalledProtocol;

  ImageHandle       = (EFI_HANDLE)(UINTN)0x12345678;
  InstalledProtocol = NULL;

  MockInstallMultipleProtocolInterfaces (
    EFI_DEVICE_ERROR,
    &gEdkiiRedfishOverrideProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishOverrideDxeDriverEntryPoint (ImageHandle, NULL)
    );
  UT_ASSERT_EQUAL (InstalledProtocol, NULL);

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
             "Platform Redfish Override DXE",
             "PlatformRedfishOverrideDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Ignore unsupported Redfish phases",
    "UnsupportedPhase",
    TestUnsupportedPhaseReturnsSuccess,
    PlatformRedfishOverrideUnitTestSetup,
    PlatformRedfishOverrideUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Report BMC event and reset boot state before reboot",
    "BeforeReboot",
    TestBeforeRebootReportsAndResets,
    PlatformRedfishOverrideUnitTestSetup,
    PlatformRedfishOverrideUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install the Redfish override protocol",
    "EntryInstallsProtocol",
    TestEntryInstallsOverrideProtocol,
    PlatformRedfishOverrideUnitTestSetup,
    PlatformRedfishOverrideUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Keep entry point success when protocol install fails",
    "EntryInstallFailure",
    TestEntryStillSucceedsOnInstallFailure,
    PlatformRedfishOverrideUnitTestSetup,
    PlatformRedfishOverrideUnitTestTeardown,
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
