/** @file

  Host-based unit tests for SystemInfoDxe.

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
#include <Library/ClockInfoLib.h>
#include <Library/PcdLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "SystemInfoDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif

STATIC TEGRA_PLATFORM_TYPE  mPlatformType;
STATIC BOOLEAN              mSystemInfoAtEndOfDxe;
STATIC BOOLEAN              mSystemInfoPrintClocks;
STATIC UINTN                mClockInfoPrintAllCallCount;

STATIC
TEGRA_PLATFORM_TYPE
UnitTestTegraGetPlatform (
  VOID
  )
{
  return mPlatformType;
}

STATIC
BOOLEAN
UnitTestPcdGetBool_PcdSystemInfoAtEndOfDxe (
  VOID
  )
{
  return mSystemInfoAtEndOfDxe;
}

STATIC
BOOLEAN
UnitTestPcdGetBool_PcdSystemInfoPrintClocks (
  VOID
  )
{
  return mSystemInfoPrintClocks;
}

EFI_STATUS
EFIAPI
ClockInfoPrintAll (
  VOID
  )
{
  mClockInfoPrintAllCallCount++;
  return EFI_SUCCESS;
}

#undef PcdGetBool
#define PcdGetBool(TokenName)  UnitTestPcdGetBool_##TokenName ()
#define TegraGetPlatform  UnitTestTegraGetPlatform
#undef STATIC
#define STATIC
#include "../SystemInfoDxe.c"
#undef STATIC
#define STATIC  static
#undef TegraGetPlatform
#undef PcdGetBool

STATIC
VOID
ResetSystemInfoState (
  VOID
  )
{
  mEndOfDxeEvent              = NULL;
  mPlatformType               = TEGRA_PLATFORM_SILICON;
  mSystemInfoAtEndOfDxe       = TRUE;
  mSystemInfoPrintClocks      = TRUE;
  mClockInfoPrintAllCallCount = 0;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
SystemInfoUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  ResetSystemInfoState ();
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
SystemInfoUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSkipsNonSiliconPlatform (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPlatformType = TEGRA_PLATFORM_VDK;

  UT_ASSERT_NOT_EFI_ERROR (SystemInfoDxeInitialize (NULL, NULL));
  UT_ASSERT_TRUE (mEndOfDxeEvent == NULL);
  UT_ASSERT_EQUAL (mClockInfoPrintAllCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSkipsWhenMasterSwitchDisabled (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSystemInfoAtEndOfDxe = FALSE;

  UT_ASSERT_NOT_EFI_ERROR (SystemInfoDxeInitialize (NULL, NULL));
  UT_ASSERT_TRUE (mEndOfDxeEvent == NULL);
  UT_ASSERT_EQUAL (mClockInfoPrintAllCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSkipsWhenNoDumpTypeEnabled (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSystemInfoPrintClocks = FALSE;

  UT_ASSERT_NOT_EFI_ERROR (SystemInfoDxeInitialize (NULL, NULL));
  UT_ASSERT_TRUE (mEndOfDxeEvent == NULL);
  UT_ASSERT_EQUAL (mClockInfoPrintAllCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsCreateEventFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  Event;

  Event = NULL;
  MockUefiCreateEventEx (
    &gEfiEndOfDxeEventGroupGuid,
    &Event,
    EFI_OUT_OF_RESOURCES
    );

  UT_ASSERT_STATUS_EQUAL (
    SystemInfoDxeInitialize ((EFI_HANDLE)(UINTN)1, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_TRUE (mEndOfDxeEvent == NULL);
  UT_ASSERT_TRUE (Event == NULL);
  UT_ASSERT_EQUAL (mClockInfoPrintAllCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRegistersEndOfDxeCallback (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  Event;

  Event = NULL;
  MockUefiCreateEventEx (
    &gEfiEndOfDxeEventGroupGuid,
    &Event,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (SystemInfoDxeInitialize ((EFI_HANDLE)(UINTN)1, NULL));
  UT_ASSERT_NOT_NULL (mEndOfDxeEvent);
  UT_ASSERT_EQUAL ((UINTN)mEndOfDxeEvent, (UINTN)Event);
  UT_ASSERT_EQUAL (mClockInfoPrintAllCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEndOfDxeCallbackPrintsClocksAndClosesEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  Event;

  Event = NULL;
  MockUefiCreateEventEx (
    &gEfiEndOfDxeEventGroupGuid,
    &Event,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (SystemInfoDxeInitialize ((EFI_HANDLE)(UINTN)1, NULL));
  UT_ASSERT_NOT_EFI_ERROR (gBS->SignalEvent (Event));
  UT_ASSERT_TRUE (mEndOfDxeEvent == NULL);
  UT_ASSERT_EQUAL (mClockInfoPrintAllCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEndOfDxeCallbackSkipsClocksWhenDisabledBeforeSignal (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  Event;

  Event = NULL;
  MockUefiCreateEventEx (
    &gEfiEndOfDxeEventGroupGuid,
    &Event,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (SystemInfoDxeInitialize ((EFI_HANDLE)(UINTN)1, NULL));
  mSystemInfoPrintClocks = FALSE;

  UT_ASSERT_NOT_EFI_ERROR (gBS->SignalEvent (Event));
  UT_ASSERT_TRUE (mEndOfDxeEvent == NULL);
  UT_ASSERT_EQUAL (mClockInfoPrintAllCallCount, 0);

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
             "SystemInfoDxe",
             "Drivers.SystemInfoDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Skip non-silicon platforms",
    "NonSilicon",
    TestInitializeSkipsNonSiliconPlatform,
    SystemInfoUnitTestSetup,
    SystemInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip when master switch is disabled",
    "MasterDisabled",
    TestInitializeSkipsWhenMasterSwitchDisabled,
    SystemInfoUnitTestSetup,
    SystemInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip when no dump type is enabled",
    "NoDumpType",
    TestInitializeSkipsWhenNoDumpTypeEnabled,
    SystemInfoUnitTestSetup,
    SystemInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return CreateEventEx failure",
    "CreateEventFailure",
    TestInitializeReturnsCreateEventFailure,
    SystemInfoUnitTestSetup,
    SystemInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Register EndOfDxe callback",
    "RegisterEndOfDxe",
    TestInitializeRegistersEndOfDxeCallback,
    SystemInfoUnitTestSetup,
    SystemInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Print clocks and close EndOfDxe event",
    "CallbackPrintClocks",
    TestEndOfDxeCallbackPrintsClocksAndClosesEvent,
    SystemInfoUnitTestSetup,
    SystemInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip clocks in EndOfDxe callback when disabled",
    "CallbackSkipClocks",
    TestEndOfDxeCallbackSkipsClocksWhenDisabledBeforeSignal,
    SystemInfoUnitTestSetup,
    SystemInfoUnitTestTeardown,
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
