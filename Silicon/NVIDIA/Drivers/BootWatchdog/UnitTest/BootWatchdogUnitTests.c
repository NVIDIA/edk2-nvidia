/** @file

  Host-based unit tests for BootWatchdog.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/PcdStubLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "BootWatchdog Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC EFI_STATUS        mDtbLoadStatus;
STATIC EFI_STATUS        mReadyToBootStatus;
STATIC EFI_STATUS        mSetWatchdogStatus;
STATIC EFI_EVENT_NOTIFY  mWatchdogReadyNotify;
STATIC EFI_EVENT_NOTIFY  mReadyToBootNotify;
STATIC EFI_EVENT         mWatchdogReadyEvent;
STATIC EFI_EVENT         mReadyToBootEvent;
STATIC VOID              *mProtocolRegistration;
STATIC UINTN             mCreateProtocolNotifyCallCount;
STATIC UINTN             mReadyToBootCreateCallCount;
STATIC UINTN             mSetWatchdogCallCount;
STATIC UINTN             mCloseEventCallCount;
STATIC UINTN             mStatusRegResetCallCount;
STATIC UINTN             mDtbLoadCallCount;
STATIC UINTN             mFdtPathOffsetCallCount;
STATIC UINTN             mFdtGetPropCallCount;
STATIC UINTN             mGetDebugLevelCallCount;
STATIC UINTN             mLastWatchdogTimeout;
STATIC UINT64            mLastWatchdogCode;
STATIC EFI_EVENT         mLastClosedEvent;
STATIC UINT32            mDebugPrintErrorLevel;
STATIC INTN              mFdtPathOffset;
STATIC BOOLEAN           mHasWatchdogSecondsOverride;
STATIC BOOLEAN           mHasWatchdogPrintMaskOverride;
STATIC UINT32            mWatchdogSecondsOverride;
STATIC UINT32            mWatchdogPrintMaskOverride;
STATIC UINT32            mWatchdogSecondsProperty;
STATIC UINT32            mWatchdogPrintMaskProperty;
STATIC UINT16            mPcdBootWatchdogTime;
STATIC UINT32            mPcdDebugPrintErrorLevel;
STATIC UINT8             mDtb[8];

STATIC
UINT16
UnitTestPcdGet16_PcdBootWatchdogTime (
  VOID
  )
{
  return mPcdBootWatchdogTime;
}

STATIC
UINT32
UnitTestPcdGet32_PcdDebugPrintErrorLevel (
  VOID
  )
{
  return mPcdDebugPrintErrorLevel;
}

#undef PcdGet16
#define PcdGet16(TokenName)  UnitTestPcdGet16_##TokenName ()

#undef PcdGet32
#define PcdGet32(TokenName)  UnitTestPcdGet32_##TokenName ()

#include "../BootWatchdog.c"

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

  *Dtb     = mDtb;
  *DtbSize = sizeof (mDtb);
  return EFI_SUCCESS;
}

INT32
EFIAPI
FdtPathOffset (
  IN CONST VOID   *Fdt,
  IN CONST CHAR8  *Path
  )
{
  mFdtPathOffsetCallCount++;
  assert_ptr_equal (Fdt, mDtb);
  assert_string_equal (Path, "/firmware/uefi");

  return (INT32)mFdtPathOffset;
}

CONST VOID *
EFIAPI
FdtGetProp (
  IN CONST VOID   *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN INT32        *Length
  )
{
  mFdtGetPropCallCount++;
  assert_ptr_equal (Fdt, mDtb);
  assert_int_equal (NodeOffset, mFdtPathOffset);
  assert_non_null (Length);

  if (AsciiStrCmp (Name, "override-boot-watchdog-seconds") == 0) {
    if (!mHasWatchdogSecondsOverride) {
      return NULL;
    }

    mWatchdogSecondsProperty = SwapBytes32 (mWatchdogSecondsOverride);
    *Length                  = sizeof (mWatchdogSecondsProperty);
    return &mWatchdogSecondsProperty;
  }

  assert_string_equal (Name, "override-boot-watchdog-print-level-mask");
  if (!mHasWatchdogPrintMaskOverride) {
    return NULL;
  }

  mWatchdogPrintMaskProperty = SwapBytes32 (mWatchdogPrintMaskOverride);
  *Length                    = sizeof (mWatchdogPrintMaskProperty);
  return &mWatchdogPrintMaskProperty;
}

UINT32
EFIAPI
GetDebugPrintErrorLevel (
  VOID
  )
{
  mGetDebugLevelCallCount++;
  return mDebugPrintErrorLevel;
}

BOOLEAN
EFIAPI
SetDebugPrintErrorLevel (
  UINT32  ErrorLevel
  )
{
  mDebugPrintErrorLevel = ErrorLevel;
  return TRUE;
}

VOID
EFIAPI
StatusRegReset (
  VOID
  )
{
  mStatusRegResetCallCount++;
}

EFI_EVENT
EFIAPI
EfiCreateProtocolNotifyEvent (
  IN  EFI_GUID          *ProtocolGuid,
  IN  EFI_TPL           NotifyTpl,
  IN  EFI_EVENT_NOTIFY  NotifyFunction,
  IN  VOID              *NotifyContext OPTIONAL,
  OUT VOID              **Registration
  )
{
  mCreateProtocolNotifyCallCount++;
  assert_true (CompareGuid (ProtocolGuid, &gEfiWatchdogTimerArchProtocolGuid));
  assert_int_equal (NotifyTpl, TPL_CALLBACK);
  assert_ptr_equal (NotifyFunction, WatchDogTimerReady);
  assert_null (NotifyContext);
  assert_non_null (Registration);

  mWatchdogReadyNotify  = NotifyFunction;
  mProtocolRegistration = (VOID *)0x4646;
  *Registration         = mProtocolRegistration;

  return mWatchdogReadyEvent;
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
  mReadyToBootCreateCallCount++;
  assert_int_equal (NotifyTpl, TPL_CALLBACK);
  assert_ptr_equal (NotifyFunction, ReadyToBootSignaled);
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
UnitTestSetWatchdogTimer (
  IN UINTN   Timeout,
  IN UINT64  WatchdogCode,
  IN UINTN   DataSize,
  IN CHAR16  *WatchdogData OPTIONAL
  )
{
  mSetWatchdogCallCount++;
  mLastWatchdogTimeout = Timeout;
  mLastWatchdogCode    = WatchdogCode;
  assert_int_equal (DataSize, 0);
  assert_null (WatchdogData);

  return mSetWatchdogStatus;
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
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mDtb, sizeof (mDtb));

  mDtbLoadStatus                 = EFI_NOT_FOUND;
  mReadyToBootStatus             = EFI_SUCCESS;
  mSetWatchdogStatus             = EFI_SUCCESS;
  mWatchdogReadyNotify           = NULL;
  mReadyToBootNotify             = NULL;
  mWatchdogReadyEvent            = (EFI_EVENT)0x1000;
  mReadyToBootEvent              = (EFI_EVENT)0x2000;
  mProtocolRegistration          = NULL;
  mCreateProtocolNotifyCallCount = 0;
  mReadyToBootCreateCallCount    = 0;
  mSetWatchdogCallCount          = 0;
  mCloseEventCallCount           = 0;
  mStatusRegResetCallCount       = 0;
  mDtbLoadCallCount              = 0;
  mFdtPathOffsetCallCount        = 0;
  mFdtGetPropCallCount           = 0;
  mGetDebugLevelCallCount        = 0;
  mLastWatchdogTimeout           = MAX_UINTN;
  mLastWatchdogCode              = 0;
  mLastClosedEvent               = NULL;
  mDebugPrintErrorLevel          = DEBUG_ERROR;
  mFdtPathOffset                 = 1;
  mHasWatchdogSecondsOverride    = FALSE;
  mHasWatchdogPrintMaskOverride  = FALSE;
  mWatchdogSecondsOverride       = 0;
  mWatchdogPrintMaskOverride     = 0;
  mWatchdogSecondsProperty       = 0;
  mWatchdogPrintMaskProperty     = 0;
  mPcdBootWatchdogTime           = 10;
  mPcdDebugPrintErrorLevel       = DEBUG_ERROR;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
BootWatchdogUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  UefiPcdClear ();

  gBS->SetWatchdogTimer = UnitTestSetWatchdogTimer;
  gBS->CloseEvent       = UnitTestCloseEvent;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
BootWatchdogUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiPcdClear ();
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRegistersEvents (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (InitializeWatchdog (NULL, NULL));
  UT_ASSERT_EQUAL (mCreateProtocolNotifyCallCount, 1);
  UT_ASSERT_EQUAL (mReadyToBootCreateCallCount, 1);
  UT_ASSERT_EQUAL (mWatchdogReadyNotify, WatchDogTimerReady);
  UT_ASSERT_EQUAL (mReadyToBootNotify, ReadyToBootSignaled);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogUsesPcdTimeoutWhenDtbMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtbLoadStatus = EFI_NOT_FOUND;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mDtbLoadCallCount, 1);
  UT_ASSERT_EQUAL (mFdtPathOffsetCallCount, 0);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 10 * 60);
  UT_ASSERT_EQUAL (mLastWatchdogCode, 0x0001);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, mWatchdogReadyEvent);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogClosesEventWhenSetTimerFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSetWatchdogStatus = EFI_DEVICE_ERROR;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 10 * 60);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, mWatchdogReadyEvent);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogKeepsEventWhenSetTimerIsNotReady (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSetWatchdogStatus = EFI_NOT_AVAILABLE_YET;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 10 * 60);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogUsesDtbOverrides (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtbLoadStatus                = EFI_SUCCESS;
  mHasWatchdogSecondsOverride   = TRUE;
  mHasWatchdogPrintMaskOverride = TRUE;
  mWatchdogSecondsOverride      = 42;
  mWatchdogPrintMaskOverride    = DEBUG_ERROR | DEBUG_WARN;
  mDebugPrintErrorLevel         = DEBUG_ERROR;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mFdtPathOffsetCallCount, 1);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 2);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 42);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogUsesDtbOverridesAtNodeOffsetZero (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtbLoadStatus              = EFI_SUCCESS;
  mFdtPathOffset              = 0;
  mHasWatchdogSecondsOverride = TRUE;
  mWatchdogSecondsOverride    = 30;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mFdtPathOffsetCallCount, 1);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 2);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 30);
  UT_ASSERT_EQUAL (mLastWatchdogCode, 0x0001);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogIsDisabledForExtraDebug (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPcdDebugPrintErrorLevel = DEBUG_ERROR;
  mDebugPrintErrorLevel    = DEBUG_ERROR | DEBUG_WARN;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 0);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogIsDisabledForInfoDebug (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPcdDebugPrintErrorLevel = DEBUG_ERROR;
  mDebugPrintErrorLevel    = DEBUG_ERROR | DEBUG_INFO;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 0);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogIsDisabledForVerboseDebug (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPcdDebugPrintErrorLevel = DEBUG_ERROR;
  mDebugPrintErrorLevel    = DEBUG_ERROR | DEBUG_VERBOSE;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 0);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogStaysArmedForAllowedInfoDebug (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPcdDebugPrintErrorLevel = DEBUG_ERROR | DEBUG_INFO;
  mDebugPrintErrorLevel    = DEBUG_ERROR | DEBUG_INFO;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 10 * 60);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWatchdogStaysArmedForDtbAllowedInfoDebug (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtbLoadStatus                = EFI_SUCCESS;
  mPcdDebugPrintErrorLevel      = DEBUG_ERROR;
  mDebugPrintErrorLevel         = DEBUG_ERROR | DEBUG_INFO;
  mHasWatchdogPrintMaskOverride = TRUE;
  mWatchdogPrintMaskOverride    = DEBUG_ERROR | DEBUG_INFO;

  WatchDogTimerReady (mWatchdogReadyEvent, NULL);
  UT_ASSERT_EQUAL (mFdtPathOffsetCallCount, 1);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 2);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 10 * 60);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyToBootClearsWatchdogAndStatusReg (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ReadyToBootSignaled (mReadyToBootEvent, NULL);
  UT_ASSERT_EQUAL (mSetWatchdogCallCount, 1);
  UT_ASSERT_EQUAL (mLastWatchdogTimeout, 0);
  UT_ASSERT_EQUAL (mLastWatchdogCode, 0);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, mReadyToBootEvent);
  UT_ASSERT_EQUAL (mStatusRegResetCallCount, 1);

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
             "Boot Watchdog",
             "BootWatchdog",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Register watchdog and ReadyToBoot events",
    "RegisterEvents",
    TestInitializeRegistersEvents,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Use PCD timeout when DTB is missing",
    "PcdTimeout",
    TestWatchdogUsesPcdTimeoutWhenDtbMissing,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Close notify event when watchdog programming fails",
    "SetWatchdogFailure",
    TestWatchdogClosesEventWhenSetTimerFails,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Keep notify event when watchdog timer is not ready",
    "SetWatchdogNotReady",
    TestWatchdogKeepsEventWhenSetTimerIsNotReady,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Use watchdog DTB overrides",
    "DtbOverrides",
    TestWatchdogUsesDtbOverrides,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Use watchdog DTB overrides at node offset zero",
    "DtbOverridesOffsetZero",
    TestWatchdogUsesDtbOverridesAtNodeOffsetZero,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Disable watchdog for extra debug levels",
    "ExtraDebug",
    TestWatchdogIsDisabledForExtraDebug,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Disable watchdog for INFO debug outside the mask",
    "InfoDebug",
    TestWatchdogIsDisabledForInfoDebug,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Disable watchdog for VERBOSE debug outside the mask",
    "VerboseDebug",
    TestWatchdogIsDisabledForVerboseDebug,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Keep watchdog armed for INFO debug inside the mask",
    "AllowedInfoDebug",
    TestWatchdogStaysArmedForAllowedInfoDebug,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Keep watchdog armed for INFO debug allowed by DTB mask",
    "DtbAllowedInfoDebug",
    TestWatchdogStaysArmedForDtbAllowedInfoDebug,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clear watchdog and status register at ReadyToBoot",
    "ReadyToBoot",
    TestReadyToBootClearsWatchdogAndStatusReg,
    BootWatchdogUnitTestSetup,
    BootWatchdogUnitTestTeardown,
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
