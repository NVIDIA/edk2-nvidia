/** @file

  Host-based unit tests for GpioPowerOffDxe.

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
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/EmbeddedGpio.h>

#define UNIT_TEST_NAME     "GpioPowerOffDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

typedef struct {
  UINT32              Type;
  EFI_TPL             NotifyTpl;
  EFI_EVENT_NOTIFY    NotifyFunction;
  VOID                *NotifyContext;
} UNIT_TEST_EVENT;

STATIC EMBEDDED_GPIO       mGpioProtocol;
STATIC UNIT_TEST_EVENT     mEventStorage;
STATIC EFI_STATUS          mMatchStatus;
STATIC EFI_STATUS          mGetNodeStatus;
STATIC EFI_STATUS          mCreateEventStatus;
STATIC EFI_STATUS          mSetTimerStatus;
STATIC EFI_STATUS          mGpioGetModeStatus;
STATIC EFI_STATUS          mGpioGetStatus;
STATIC UINT32              mNodeCount;
STATIC UINT32              mNodeHandle;
STATIC UINT32              mGpiosProperty[3];
STATIC BOOLEAN             mGpiosPropertyPresent;
STATIC UINTN               mGetMatchingCallCount;
STATIC UINTN               mGetNodeCallCount;
STATIC UINTN               mFdtGetPropCallCount;
STATIC UINTN               mCreateEventCallCount;
STATIC UINTN               mSetTimerCallCount;
STATIC UINTN               mGpioGetModeCallCount;
STATIC UINTN               mGpioGetCallCount;
STATIC EFI_EVENT           mCreatedEvent;
STATIC EFI_TIMER_DELAY     mSetTimerType;
STATIC UINT64              mSetTimerTriggerTime;
STATIC EMBEDDED_GPIO_MODE  mGpioMode;
STATIC UINTN               mGpioValue;
STATIC BOOLEAN             mResetSystemCalled;
STATIC EFI_RESET_TYPE      mResetType;
STATIC EFI_STATUS          mResetStatus;
STATIC UINTN               mResetDataSize;
STATIC CONST CHAR16        *mResetData;

#include "../GpioPowerOffDxe.c"

STATIC
VOID
SetGpioProperty (
  IN UINT32  ControllerPhandle,
  IN UINT32  GpioNum
  )
{
  mGpiosProperty[0] = SwapBytes32 (ControllerPhandle);
  mGpiosProperty[1] = SwapBytes32 (GpioNum);
  mGpiosProperty[2] = 0;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mGpioProtocol, sizeof (mGpioProtocol));
  ZeroMem (&mEventStorage, sizeof (mEventStorage));
  ZeroMem (mGpiosProperty, sizeof (mGpiosProperty));

  mMatchStatus          = EFI_NOT_FOUND;
  mGetNodeStatus        = EFI_SUCCESS;
  mCreateEventStatus    = EFI_SUCCESS;
  mSetTimerStatus       = EFI_SUCCESS;
  mGpioGetModeStatus    = EFI_SUCCESS;
  mGpioGetStatus        = EFI_SUCCESS;
  mNodeCount            = 0;
  mNodeHandle           = 0;
  mGpiosPropertyPresent = FALSE;
  mGetMatchingCallCount = 0;
  mGetNodeCallCount     = 0;
  mFdtGetPropCallCount  = 0;
  mCreateEventCallCount = 0;
  mSetTimerCallCount    = 0;
  mGpioGetModeCallCount = 0;
  mGpioGetCallCount     = 0;
  mCreatedEvent         = NULL;
  mSetTimerType         = TimerCancel;
  mSetTimerTriggerTime  = 0;
  mGpioMode             = GPIO_MODE_INPUT;
  mGpioValue            = 1;
  mResetSystemCalled    = FALSE;
  mResetType            = EfiResetPlatformSpecific;
  mResetStatus          = EFI_DEVICE_ERROR;
  mResetDataSize        = 0;
  mResetData            = NULL;

  Gpio       = NULL;
  GpioPin    = 0;
  TimerEvent = NULL;
}

EFI_STATUS
EFIAPI
GetMatchingEnabledDeviceTreeNodes (
  IN CONST CHAR8  *CompatibleString,
  OUT UINT32      *NodeHandleArray OPTIONAL,
  IN OUT UINT32   *NumberOfNodes
  )
{
  mGetMatchingCallCount++;
  assert_string_equal (CompatibleString, "gpio-poweroff");
  assert_non_null (NumberOfNodes);

  if (EFI_ERROR (mMatchStatus)) {
    *NumberOfNodes = mNodeCount;
    return mMatchStatus;
  }

  assert_non_null (NodeHandleArray);
  assert_true (*NumberOfNodes >= mNodeCount);

  if (mNodeCount > 0) {
    NodeHandleArray[0] = mNodeHandle;
  }

  *NumberOfNodes = mNodeCount;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
GetDeviceTreeNode (
  IN UINT32  Handle,
  OUT VOID   **DeviceTreeBase,
  OUT INT32  *NodeOffset
  )
{
  mGetNodeCallCount++;
  assert_int_equal (Handle, mNodeHandle);
  assert_non_null (DeviceTreeBase);
  assert_non_null (NodeOffset);

  if (EFI_ERROR (mGetNodeStatus)) {
    return mGetNodeStatus;
  }

  *DeviceTreeBase = mGpiosProperty;
  *NodeOffset     = (INT32)mNodeHandle;

  return EFI_SUCCESS;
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
  assert_ptr_equal (Fdt, mGpiosProperty);
  assert_int_equal (NodeOffset, mNodeHandle);
  assert_string_equal (Name, "gpios");

  if (Length != NULL) {
    *Length = sizeof (mGpiosProperty);
  }

  if (!mGpiosPropertyPresent) {
    return NULL;
  }

  return mGpiosProperty;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCreateEvent (
  IN UINT32            Type,
  IN EFI_TPL           NotifyTpl,
  IN EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN VOID              *NotifyContext OPTIONAL,
  OUT EFI_EVENT        *Event
  )
{
  mCreateEventCallCount++;
  assert_int_equal (Type, EVT_TIMER | EVT_NOTIFY_SIGNAL);
  assert_int_equal (NotifyTpl, TPL_NOTIFY);
  assert_ptr_equal (NotifyFunction, GpioPowerOffTimerNotify);
  assert_non_null (Event);

  if (EFI_ERROR (mCreateEventStatus)) {
    return mCreateEventStatus;
  }

  mEventStorage.Type           = Type;
  mEventStorage.NotifyTpl      = NotifyTpl;
  mEventStorage.NotifyFunction = NotifyFunction;
  mEventStorage.NotifyContext  = NotifyContext;
  mCreatedEvent                = (EFI_EVENT)&mEventStorage;
  *Event                       = mCreatedEvent;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSetTimer (
  IN EFI_EVENT        Event,
  IN EFI_TIMER_DELAY  Type,
  IN UINT64           TriggerTime
  )
{
  mSetTimerCallCount++;
  assert_ptr_equal (Event, mCreatedEvent);

  mSetTimerType        = Type;
  mSetTimerTriggerTime = TriggerTime;

  return mSetTimerStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestGpioGetMode (
  IN  EMBEDDED_GPIO       *This,
  IN  EMBEDDED_GPIO_PIN   GpioPin,
  OUT EMBEDDED_GPIO_MODE  *Mode
  )
{
  mGpioGetModeCallCount++;
  assert_ptr_equal (This, &mGpioProtocol);
  assert_int_equal (GpioPin, GPIO (0x55, 8));
  assert_non_null (Mode);

  if (EFI_ERROR (mGpioGetModeStatus)) {
    return mGpioGetModeStatus;
  }

  *Mode = mGpioMode;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestGpioGet (
  IN  EMBEDDED_GPIO      *This,
  IN  EMBEDDED_GPIO_PIN  GpioPin,
  OUT UINTN              *Value
  )
{
  mGpioGetCallCount++;
  assert_ptr_equal (This, &mGpioProtocol);
  assert_int_equal (GpioPin, GPIO (0x55, 8));
  assert_non_null (Value);

  if (EFI_ERROR (mGpioGetStatus)) {
    return mGpioGetStatus;
  }

  *Value = mGpioValue;
  return EFI_SUCCESS;
}

STATIC
VOID
EFIAPI
UnitTestResetSystem (
  IN EFI_RESET_TYPE  ResetType,
  IN EFI_STATUS      ResetStatus,
  IN UINTN           DataSize,
  IN VOID            *ResetData OPTIONAL
  )
{
  mResetSystemCalled = TRUE;
  mResetType         = ResetType;
  mResetStatus       = ResetStatus;
  mResetDataSize     = DataSize;
  mResetData         = (CONST CHAR16 *)ResetData;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
GpioPowerOffUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);

  gBS->CreateEvent      = UnitTestCreateEvent;
  gBS->SetTimer         = UnitTestSetTimer;
  gRT->ResetSystem      = UnitTestResetSystem;
  mGpioProtocol.Get     = UnitTestGpioGet;
  mGpioProtocol.GetMode = UnitTestGpioGetMode;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
GpioPowerOffUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiRuntimeServicesTableDeinit (FALSE);
  UefiBootServicesTableDeinit ();
}

STATIC
VOID
SetValidNode (
  VOID
  )
{
  mMatchStatus          = EFI_SUCCESS;
  mNodeCount            = 1;
  mNodeHandle           = 0x42;
  mGpiosPropertyPresent = TRUE;
  SetGpioProperty (0x55, 8);
}

STATIC
VOID
ExpectGpioProtocol (
  IN EFI_STATUS  Status
  )
{
  MockUefiLocateProtocol (
    &gEmbeddedGpioProtocolGuid,
    EFI_ERROR (Status) ? NULL : &mGpioProtocol,
    Status
    );
}

STATIC
VOID
SignalTimerEvent (
  VOID
  )
{
  UNIT_TEST_EVENT  *Event;

  Event = (UNIT_TEST_EVENT *)TimerEvent;
  assert_non_null (Event);
  assert_ptr_equal (Event->NotifyFunction, GpioPowerOffTimerNotify);

  Event->NotifyFunction (TimerEvent, Event->NotifyContext);
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNoNodeReturnsSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMatchStatus = EFI_NOT_FOUND;

  UT_ASSERT_NOT_EFI_ERROR (GpioPowerOffDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 1);
  UT_ASSERT_EQUAL (mGetNodeCallCount, 0);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 0);
  UT_ASSERT_EQUAL (mSetTimerCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMatchingErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMatchStatus = EFI_BUFFER_TOO_SMALL;
  mNodeCount   = 2;

  UT_ASSERT_STATUS_EQUAL (
    GpioPowerOffDxeInitialize (NULL, NULL),
    EFI_BUFFER_TOO_SMALL
    );
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 1);
  UT_ASSERT_EQUAL (mGetNodeCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetNodeErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  mGetNodeStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    GpioPowerOffDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mGetNodeCallCount, 1);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMissingGpioPropertyIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  mGpiosPropertyPresent = FALSE;

  UT_ASSERT_STATUS_EQUAL (
    GpioPowerOffDxeInitialize (NULL, NULL),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMissingGpioProtocolIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  ExpectGpioProtocol (EFI_NOT_FOUND);

  UT_ASSERT_STATUS_EQUAL (
    GpioPowerOffDxeInitialize (NULL, NULL),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mCreateEventCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetModeErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  mGpioGetModeStatus = EFI_DEVICE_ERROR;
  ExpectGpioProtocol (EFI_SUCCESS);

  UT_ASSERT_STATUS_EQUAL (
    GpioPowerOffDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mGpioGetModeCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestOutputModeIsRejected (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  mGpioMode = GPIO_MODE_OUTPUT_1;
  ExpectGpioProtocol (EFI_SUCCESS);

  UT_ASSERT_STATUS_EQUAL (
    GpioPowerOffDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mGpioGetModeCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCreateEventFailureIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  mCreateEventStatus = EFI_OUT_OF_RESOURCES;
  ExpectGpioProtocol (EFI_SUCCESS);

  UT_ASSERT_STATUS_EQUAL (
    GpioPowerOffDxeInitialize (NULL, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mSetTimerCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetTimerFailureIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  mSetTimerStatus = EFI_DEVICE_ERROR;
  ExpectGpioProtocol (EFI_SUCCESS);

  UT_ASSERT_STATUS_EQUAL (
    GpioPowerOffDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mSetTimerCallCount, 1);
  UT_ASSERT_EQUAL (mSetTimerType, TimerPeriodic);
  UT_ASSERT_EQUAL (mSetTimerTriggerTime, GPIO_POWER_OFF_POLL_INTERVAL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidNodeStartsPolling (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  ExpectGpioProtocol (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (GpioPowerOffDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (Gpio, &mGpioProtocol);
  UT_ASSERT_EQUAL (GpioPin, GPIO (0x55, 8));
  UT_ASSERT_EQUAL (TimerEvent, mCreatedEvent);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mSetTimerCallCount, 1);
  UT_ASSERT_EQUAL (mSetTimerType, TimerPeriodic);
  UT_ASSERT_EQUAL (mSetTimerTriggerTime, GPIO_POWER_OFF_POLL_INTERVAL);
  UT_ASSERT_EQUAL (mResetSystemCalled, FALSE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHighGpioDoesNotResetSystem (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  mGpioValue = 1;
  ExpectGpioProtocol (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (GpioPowerOffDxeInitialize (NULL, NULL));
  SignalTimerEvent ();
  UT_ASSERT_EQUAL (mGpioGetCallCount, 1);
  UT_ASSERT_EQUAL (mResetSystemCalled, FALSE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestLowGpioRequestsShutdown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  STATIC CONST CHAR16  ResetString[] = L"System power off requested via GPIO.";

  SetValidNode ();
  mGpioValue = 0;
  ExpectGpioProtocol (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (GpioPowerOffDxeInitialize (NULL, NULL));
  SignalTimerEvent ();
  UT_ASSERT_EQUAL (mGpioGetCallCount, 1);
  UT_ASSERT_TRUE (mResetSystemCalled);
  UT_ASSERT_EQUAL (mResetType, EfiResetShutdown);
  UT_ASSERT_EQUAL (mResetStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mResetDataSize, StrSize (ResetString));
  UT_ASSERT_NOT_EQUAL (mResetData, NULL);
  UT_ASSERT_EQUAL (StrCmp (mResetData, ResetString), 0);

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
             "GPIO Power Off DXE",
             "GpioPowerOffDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Return success when no node exists",
    "NoNode",
    TestNoNodeReturnsSuccess,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return matching node errors",
    "MatchingError",
    TestMatchingErrorIsReturned,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return device tree node errors",
    "GetNodeError",
    TestGetNodeErrorIsReturned,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing GPIO property",
    "MissingGpios",
    TestMissingGpioPropertyIsReturned,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing GPIO protocol",
    "MissingGpioProtocol",
    TestMissingGpioProtocolIsReturned,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return GPIO mode read errors",
    "GetModeError",
    TestGetModeErrorIsReturned,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject non-input GPIO mode",
    "OutputMode",
    TestOutputModeIsRejected,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return timer event creation failure",
    "CreateEventFailure",
    TestCreateEventFailureIsReturned,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return timer programming failure",
    "SetTimerFailure",
    TestSetTimerFailureIsReturned,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Start power-off GPIO polling",
    "StartPolling",
    TestValidNodeStartsPolling,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Ignore high power-off GPIO",
    "HighGpio",
    TestHighGpioDoesNotResetSystem,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Request shutdown for low power-off GPIO",
    "LowGpio",
    TestLowGpioRequestsShutdown,
    GpioPowerOffUnitTestSetup,
    GpioPowerOffUnitTestTeardown,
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
