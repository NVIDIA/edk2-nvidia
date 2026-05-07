/** @file

  Host-based unit tests for ThreadingDxe.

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
#include <PiDxe.h>
#include <Protocol/MpService.h>
#include <Protocol/Timer.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME         "ThreadingDxe Unit Tests"
#define UNIT_TEST_VERSION      "1.0"
#define TEST_MAX_EVENTS        32
#define TEST_MAX_START_STATUS  16

typedef struct {
  EFI_EVENT_NOTIFY    NotifyFunction;
  VOID                *NotifyContext;
  BOOLEAN             Allocated;
  UINTN               CloseCount;
  UINTN               SignalCount;
} THREADING_TEST_EVENT;

STATIC EFI_MP_SERVICES_PROTOCOL  mMpServices;
STATIC UINTN                     mCurrentCpuId;
STATIC UINTN                     mCpuCount;
STATIC UINTN                     mEnabledCpuCount;
STATIC EFI_STATUS                mGetNumberStatus;
STATIC EFI_STATUS                mWhoAmIStatus;
STATIC UINTN                     mWhoAmICallCount;
STATIC UINTN                     mGetNumberCallCount;
STATIC UINTN                     mStartupThisApCallCount;
STATIC UINTN                     mLastStartupCpuId;
STATIC UINTN                     mLastStartupTimeout;
STATIC EFI_AP_PROCEDURE          mLastStartupProcedure;
STATIC VOID                      *mLastStartupArgument;
STATIC EFI_EVENT                 mLastStartupEvent;
STATIC EFI_STATUS                mStartupStatuses[TEST_MAX_START_STATUS];
STATIC UINTN                     mStartupStatusCount;
STATIC EFI_STATUS                mCreateEventStatus;
STATIC UINTN                     mCreateEventCallCount;
STATIC UINTN                     mCloseEventCallCount;
STATIC UINTN                     mSignalEventCallCount;
STATIC UINTN                     mMicroSecondDelayCallCount;
STATIC UINTN                     mRaiseTplCallCount;
STATIC UINTN                     mRestoreTplCallCount;
STATIC EFI_STATUS                mUninstallStatus;
STATIC UINTN                     mUninstallCallCount;
STATIC VOID                      *mInstalledThreadingProtocol;
STATIC VOID                      *mThreadToFinishOnRaiseTpl;
STATIC THREADING_TEST_EVENT      mEvents[TEST_MAX_EVENTS];
STATIC UINTN                     mThreadProcedureCallCount;
STATIC UINTN                     mExitProcedureCallCount;
STATIC VOID                      *mLastThreadArgument;
STATIC VOID                      *mLastExitArgument;

#include "../ThreadingDxe.c"

UINTN
EFIAPI
__wrap_MicroSecondDelay (
  IN UINTN  MicroSeconds
  )
{
  mMicroSecondDelayCallCount++;
  return MicroSeconds;
}

STATIC
EFI_STATUS
EFIAPI
TestMpGetNumberOfProcessors (
  IN  EFI_MP_SERVICES_PROTOCOL  *This,
  OUT UINTN                     *NumberOfProcessors,
  OUT UINTN                     *NumberOfEnabledProcessors
  )
{
  mGetNumberCallCount++;
  assert_ptr_equal (This, &mMpServices);
  assert_non_null (NumberOfProcessors);
  assert_non_null (NumberOfEnabledProcessors);

  if (EFI_ERROR (mGetNumberStatus)) {
    return mGetNumberStatus;
  }

  *NumberOfProcessors        = mCpuCount;
  *NumberOfEnabledProcessors = mEnabledCpuCount;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestMpWhoAmI (
  IN EFI_MP_SERVICES_PROTOCOL  *This,
  OUT UINTN                    *ProcessorNumber
  )
{
  mWhoAmICallCount++;
  assert_ptr_equal (This, &mMpServices);

  if (EFI_ERROR (mWhoAmIStatus)) {
    return mWhoAmIStatus;
  }

  assert_non_null (ProcessorNumber);
  *ProcessorNumber = mCurrentCpuId;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestMpStartupThisAP (
  IN  EFI_MP_SERVICES_PROTOCOL  *This,
  IN  EFI_AP_PROCEDURE          Procedure,
  IN  UINTN                     ProcessorNumber,
  IN  EFI_EVENT                 WaitEvent OPTIONAL,
  IN  UINTN                     TimeoutInMicroseconds,
  IN  VOID                      *ProcedureArgument OPTIONAL,
  OUT BOOLEAN                   *Finished OPTIONAL
  )
{
  EFI_STATUS  Status;

  assert_ptr_equal (This, &mMpServices);
  assert_non_null (Procedure);

  if (mStartupThisApCallCount < mStartupStatusCount) {
    Status = mStartupStatuses[mStartupThisApCallCount];
  } else {
    Status = EFI_SUCCESS;
  }

  mStartupThisApCallCount++;

  if (!EFI_ERROR (Status)) {
    mLastStartupCpuId     = ProcessorNumber;
    mLastStartupTimeout   = TimeoutInMicroseconds;
    mLastStartupProcedure = Procedure;
    mLastStartupArgument  = ProcedureArgument;
    mLastStartupEvent     = WaitEvent;
    if (Finished != NULL) {
      *Finished = TRUE;
    }
  }

  return Status;
}

STATIC
THREADING_TEST_EVENT *
AllocateTestEvent (
  VOID
  )
{
  UINTN  Index;

  for (Index = 0; Index < TEST_MAX_EVENTS; Index++) {
    if (!mEvents[Index].Allocated) {
      ZeroMem (&mEvents[Index], sizeof (mEvents[Index]));
      mEvents[Index].Allocated = TRUE;
      return &mEvents[Index];
    }
  }

  return NULL;
}

STATIC
EFI_STATUS
EFIAPI
TestCreateEvent (
  IN  UINT32            Type,
  IN  EFI_TPL           NotifyTpl,
  IN  EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN  VOID              *NotifyContext OPTIONAL,
  OUT EFI_EVENT         *Event
  )
{
  THREADING_TEST_EVENT  *TestEvent;

  mCreateEventCallCount++;
  assert_int_equal (Type, EVT_NOTIFY_SIGNAL);
  assert_int_equal (NotifyTpl, TPL_NOTIFY);
  assert_non_null (NotifyFunction);
  assert_non_null (Event);

  if (EFI_ERROR (mCreateEventStatus)) {
    *Event = NULL;
    return mCreateEventStatus;
  }

  TestEvent = AllocateTestEvent ();
  assert_non_null (TestEvent);

  TestEvent->NotifyFunction = NotifyFunction;
  TestEvent->NotifyContext  = (VOID *)NotifyContext;
  *Event                    = (EFI_EVENT)TestEvent;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  THREADING_TEST_EVENT  *TestEvent;

  mCloseEventCallCount++;
  TestEvent = (THREADING_TEST_EVENT *)Event;
  assert_non_null (TestEvent);
  assert_true (TestEvent->Allocated);

  TestEvent->CloseCount++;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestSignalEvent (
  IN EFI_EVENT  Event
  )
{
  THREADING_TEST_EVENT  *TestEvent;

  mSignalEventCallCount++;
  TestEvent = (THREADING_TEST_EVENT *)Event;
  assert_non_null (TestEvent);
  assert_true (TestEvent->Allocated);
  assert_non_null (TestEvent->NotifyFunction);

  TestEvent->SignalCount++;
  TestEvent->NotifyFunction (Event, TestEvent->NotifyContext);
  return EFI_SUCCESS;
}

STATIC
EFI_TPL
EFIAPI
TestRaiseTpl (
  IN EFI_TPL  NewTpl
  )
{
  mRaiseTplCallCount++;
  assert_int_equal (NewTpl, TPL_NOTIFY);

  if (mThreadToFinishOnRaiseTpl != NULL) {
    ((INTERNAL_EFI_THREAD *)mThreadToFinishOnRaiseTpl)->State =
      THREADING_THREAD_FINISHED;
    mThreadToFinishOnRaiseTpl = NULL;
  }

  return TPL_APPLICATION;
}

STATIC
VOID
EFIAPI
TestRestoreTpl (
  IN EFI_TPL  OldTpl
  )
{
  mRestoreTplCallCount++;
  assert_int_equal (OldTpl, TPL_APPLICATION);
}

STATIC
EFI_STATUS
EFIAPI
TestUninstallMultipleProtocolInterfaces (
  IN EFI_HANDLE  Handle,
  ...
  )
{
  VA_LIST   Args;
  EFI_GUID  *ProtocolGuid;
  VOID      *Interface;

  mUninstallCallCount++;

  VA_START (Args, Handle);
  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  Interface    = VA_ARG (Args, VOID *);
  VA_END (Args);

  assert_ptr_equal (Handle, mThreadingHandle);
  assert_memory_equal (ProtocolGuid, &gEfiThreadingProtocolGuid, sizeof (EFI_GUID));
  assert_ptr_equal (Interface, &gThreading);

  return mUninstallStatus;
}

STATIC
VOID
ResetFakeState (
  VOID
  )
{
  ZeroMem (&mMpServices, sizeof (mMpServices));
  ZeroMem (mStartupStatuses, sizeof (mStartupStatuses));
  ZeroMem (mEvents, sizeof (mEvents));

  mMpServices.GetNumberOfProcessors = TestMpGetNumberOfProcessors;
  mMpServices.StartupThisAP         = TestMpStartupThisAP;
  mMpServices.WhoAmI                = TestMpWhoAmI;

  mCurrentCpuId               = 0;
  mCpuCount                   = 3;
  mEnabledCpuCount            = 3;
  mGetNumberStatus            = EFI_SUCCESS;
  mWhoAmIStatus               = EFI_SUCCESS;
  mWhoAmICallCount            = 0;
  mGetNumberCallCount         = 0;
  mStartupThisApCallCount     = 0;
  mLastStartupCpuId           = MAX_UINTN;
  mLastStartupTimeout         = 0;
  mLastStartupProcedure       = NULL;
  mLastStartupArgument        = NULL;
  mLastStartupEvent           = NULL;
  mStartupStatusCount         = 0;
  mCreateEventStatus          = EFI_SUCCESS;
  mCreateEventCallCount       = 0;
  mCloseEventCallCount        = 0;
  mSignalEventCallCount       = 0;
  mMicroSecondDelayCallCount  = 0;
  mRaiseTplCallCount          = 0;
  mRestoreTplCallCount        = 0;
  mUninstallStatus            = EFI_SUCCESS;
  mUninstallCallCount         = 0;
  mInstalledThreadingProtocol = NULL;
  mThreadToFinishOnRaiseTpl   = NULL;
  mThreadProcedureCallCount   = 0;
  mExitProcedureCallCount     = 0;
  mLastThreadArgument         = NULL;
  mLastExitArgument           = NULL;

  mMultiProc = &mMpServices;
  ZeroMem (&mThreadingData, sizeof (mThreadingData));
  mThreadingHandle = NULL;
  mBspCpuId        = 0;
}

STATIC
VOID
InstallLocalBootServiceStubs (
  VOID
  )
{
  gBS->CreateEvent                         = TestCreateEvent;
  gBS->CloseEvent                          = TestCloseEvent;
  gBS->SignalEvent                         = TestSignalEvent;
  gBS->RaiseTPL                            = TestRaiseTpl;
  gBS->RestoreTPL                          = TestRestoreTpl;
  gBS->UninstallMultipleProtocolInterfaces =
    TestUninstallMultipleProtocolInterfaces;
}

STATIC
VOID
FreeCpuInfoIfAllocated (
  VOID
  )
{
  if (mThreadingData.CpuInfo != NULL) {
    FreePool (mThreadingData.CpuInfo);
    mThreadingData.CpuInfo = NULL;
  }
}

STATIC
EFI_STATUS
InitializeThreadingForTests (
  VOID
  )
{
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gEfiThreadingProtocolGuid,
    &mInstalledThreadingProtocol,
    NULL
    );
  return ThreadingInitCores ();
}

STATIC
VOID
SetStartupStatuses (
  IN EFI_STATUS  Status,
  IN UINTN       Count
  )
{
  UINTN  Index;

  assert_true (Count <= TEST_MAX_START_STATUS);
  for (Index = 0; Index < Count; Index++) {
    mStartupStatuses[Index] = Status;
  }

  mStartupStatusCount = Count;
}

STATIC
VOID
RunPendingApAndSignalEvent (
  VOID
  )
{
  UINTN  SavedCpuId;

  assert_non_null (mLastStartupProcedure);
  assert_non_null (mLastStartupEvent);

  SavedCpuId    = mCurrentCpuId;
  mCurrentCpuId = mLastStartupCpuId;
  mLastStartupProcedure (mLastStartupArgument);

  mCurrentCpuId = SavedCpuId;
  assert_int_equal (gBS->SignalEvent (mLastStartupEvent), EFI_SUCCESS);
}

STATIC
INTERNAL_EFI_THREAD *
AllocateTestThread (
  IN THREAD_STATE  State
  )
{
  INTERNAL_EFI_THREAD  *Thread;

  Thread = AllocateZeroPool (sizeof (*Thread));
  assert_non_null (Thread);

  InitializeListHead (&Thread->Entry);
  Thread->State     = State;
  Thread->Procedure = NULL;
  Thread->CpuId     = 1;
  return Thread;
}

STATIC
VOID
EFIAPI
TestThreadProcedure (
  IN VOID  *Argument
  )
{
  mThreadProcedureCallCount++;
  mLastThreadArgument = Argument;
}

STATIC
VOID
EFIAPI
TestExitProcedure (
  IN VOID  *Argument
  )
{
  mExitProcedureCallCount++;
  mLastExitArgument = Argument;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
ThreadingUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  ResetFakeState ();
  InstallLocalBootServiceStubs ();
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
ThreadingUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FreeCpuInfoIfAllocated ();
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetCpuCountValidatesParameters (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  CpuCount;

  UT_ASSERT_STATUS_EQUAL (
    ThreadingGetCpuCount (NULL, &CpuCount),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    ThreadingGetCpuCount (&CpuCount, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mGetNumberCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetCpuCountUsesMpThenCache (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  CpuCount;
  UINTN  EnabledCpuCount;

  mCpuCount        = 4;
  mEnabledCpuCount = 3;

  UT_ASSERT_NOT_EFI_ERROR (
    ThreadingGetCpuCount (&CpuCount, &EnabledCpuCount)
    );
  UT_ASSERT_EQUAL (CpuCount, 4);
  UT_ASSERT_EQUAL (EnabledCpuCount, 3);
  UT_ASSERT_EQUAL (mGetNumberCallCount, 1);

  mThreadingData.CpuCount        = 8;
  mThreadingData.EnabledCpuCount = 6;
  mCpuCount                      = 2;
  mEnabledCpuCount               = 2;

  UT_ASSERT_NOT_EFI_ERROR (
    ThreadingGetCpuCount (&CpuCount, &EnabledCpuCount)
    );
  UT_ASSERT_EQUAL (CpuCount, 8);
  UT_ASSERT_EQUAL (EnabledCpuCount, 6);
  UT_ASSERT_EQUAL (mGetNumberCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestIdentifyCpuReportsBspAndErrors (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN    CpuId;
  BOOLEAN  IsBsp;

  mBspCpuId     = 1;
  mCurrentCpuId = 1;

  UT_ASSERT_NOT_EFI_ERROR (ThreadingIdentifyCpu (&CpuId, &IsBsp));
  UT_ASSERT_EQUAL (CpuId, 1);
  UT_ASSERT_TRUE (IsBsp);

  mCurrentCpuId = 2;
  UT_ASSERT_NOT_EFI_ERROR (ThreadingIdentifyCpu (&CpuId, &IsBsp));
  UT_ASSERT_EQUAL (CpuId, 2);
  UT_ASSERT_FALSE (IsBsp);

  mWhoAmIStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    ThreadingIdentifyCpu (&CpuId, &IsBsp),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitCoresRejectsSingleEnabledCpu (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mCpuCount        = 2;
  mEnabledCpuCount = 1;

  UT_ASSERT_STATUS_EQUAL (ThreadingInitCores (), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mGetNumberCallCount, 1);
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitCoresInstallsProtocolAndMarksBsp (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mCpuCount        = 4;
  mEnabledCpuCount = 4;
  mCurrentCpuId    = 2;

  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());
  UT_ASSERT_EQUAL (mThreadingData.CpuCount, 4);
  UT_ASSERT_EQUAL (mThreadingData.EnabledCpuCount, 4);
  UT_ASSERT_EQUAL (mBspCpuId, 2);
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo[2].State, THREADING_CPU_BSP);
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo[0].State, THREADING_CPU_IDLE);
  UT_ASSERT_TRUE (IsListEmpty (&mThreadingData.ThreadsQueued));
  UT_ASSERT_EQUAL (mInstalledThreadingProtocol, &gThreading);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDriverEntryPointLocatesProtocolsAndUnloadFreesState (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  VOID  *TimerProtocol;

  TimerProtocol    = (VOID *)0x1234;
  mCpuCount        = 3;
  mEnabledCpuCount = 3;
  mCurrentCpuId    = 0;
  mThreadingHandle = (EFI_HANDLE)0x5678;

  MockUefiLocateProtocol (
    &gEfiThreadingProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );
  MockUefiLocateProtocol (
    &gEfiMpServiceProtocolGuid,
    &mMpServices,
    EFI_SUCCESS
    );
  MockUefiLocateProtocol (
    &gEfiTimerArchProtocolGuid,
    TimerProtocol,
    EFI_SUCCESS
    );
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gEfiThreadingProtocolGuid,
    &mInstalledThreadingProtocol,
    NULL
    );

  UT_ASSERT_NOT_EFI_ERROR (ThreadingDriverEntryPoint (NULL, NULL));
  UT_ASSERT_EQUAL (mMultiProc, &mMpServices);
  UT_ASSERT_NOT_EQUAL (mThreadingData.CpuInfo, NULL);

  UT_ASSERT_NOT_EFI_ERROR (ThreadingDriverUnload (NULL));
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  mThreadingData.CpuInfo = NULL;

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFindFreeCpuPrefersIdleThenTimeout (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());

  mThreadingData.CpuInfo[1].State = THREADING_CPU_TIMEOUT;
  mThreadingData.CpuInfo[2].State = THREADING_CPU_IDLE;
  UT_ASSERT_EQUAL (ThreadingFindFreeCpu (), 2);

  mThreadingData.CpuInfo[2].State = THREADING_CPU_BUSY;
  UT_ASSERT_EQUAL (ThreadingFindFreeCpu (), 1);

  mThreadingData.CpuInfo[1].Initialized = FALSE;
  UT_ASSERT_EQUAL (ThreadingFindFreeCpu (), MAX_UINTN);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRunThreadRejectsNullAndCurrentCpu (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  INTERNAL_EFI_THREAD  Thread;

  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());

  UT_ASSERT_STATUS_EQUAL (ThreadingRunThread (NULL, 1), EFI_INVALID_PARAMETER);

  ZeroMem (&Thread, sizeof (Thread));
  UT_ASSERT_STATUS_EQUAL (ThreadingRunThread (&Thread, 0), EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRunThreadCreateEventFailureReleasesCpu (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  INTERNAL_EFI_THREAD  Thread;

  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());
  ZeroMem (&Thread, sizeof (Thread));
  Thread.State     = THREADING_THREAD_SPAWNED;
  Thread.Procedure = TestThreadProcedure;

  mCreateEventStatus = EFI_OUT_OF_RESOURCES;
  UT_ASSERT_STATUS_EQUAL (
    ThreadingRunThread (&Thread, 1),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mStartupThisApCallCount, 0);
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo[1].State, THREADING_CPU_IDLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRunThreadRetriesNotReadyAndMarksTimeout (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  INTERNAL_EFI_THREAD  Thread;

  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());
  ZeroMem (&Thread, sizeof (Thread));
  Thread.State     = THREADING_THREAD_SPAWNED;
  Thread.Procedure = TestThreadProcedure;

  SetStartupStatuses (EFI_NOT_READY, THREADING_CPU_RETRY_COUNT);

  UT_ASSERT_STATUS_EQUAL (
    ThreadingRunThread (&Thread, 1),
    EFI_NOT_READY
    );
  UT_ASSERT_EQUAL (mStartupThisApCallCount, THREADING_CPU_RETRY_COUNT);
  UT_ASSERT_EQUAL (mMicroSecondDelayCallCount, THREADING_CPU_RETRY_COUNT);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (Thread.State, THREADING_THREAD_SPAWNED);
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo[1].State, THREADING_CPU_TIMEOUT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRunThreadStartupErrorCleansThread (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  INTERNAL_EFI_THREAD  *Thread;

  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());
  Thread            = AllocateTestThread (THREADING_THREAD_SPAWNED);
  Thread->Procedure = TestThreadProcedure;
  SetStartupStatuses (EFI_DEVICE_ERROR, 1);

  UT_ASSERT_STATUS_EQUAL (
    ThreadingRunThread (Thread, 1),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mStartupThisApCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo[1].State, THREADING_CPU_IDLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSpawnRejectsNullProcedure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_THREAD  Thread;

  Thread = NULL;
  UT_ASSERT_STATUS_EQUAL (
    ThreadingSpawnThread (NULL, NULL, NULL, NULL, 0, &Thread),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (Thread, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSpawnQueuesWhenNoCpuIsFreeAndCleanupRemovesIt (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_THREAD  Thread;

  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());
  mThreadingData.CpuInfo[1].State = THREADING_CPU_BUSY;
  mThreadingData.CpuInfo[2].State = THREADING_CPU_BUSY;

  UT_ASSERT_NOT_EFI_ERROR (
    ThreadingSpawnThread (
      TestThreadProcedure,
      (VOID *)0x1111,
      NULL,
      NULL,
      25,
      &Thread
      )
    );
  UT_ASSERT_NOT_EQUAL (Thread, NULL);
  UT_ASSERT_EQUAL (mStartupThisApCallCount, 0);
  UT_ASSERT_FALSE (IsListEmpty (&mThreadingData.ThreadsQueued));

  UT_ASSERT_NOT_EFI_ERROR (ThreadingCleanupThread (Thread));
  UT_ASSERT_TRUE (IsListEmpty (&mThreadingData.ThreadsQueued));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSpawnRunWaitCleanupAndExitCallback (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_THREAD            Thread;
  INTERNAL_EFI_THREAD   *InternalThread;
  THREADING_TEST_EVENT  *Event;

  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());

  UT_ASSERT_NOT_EFI_ERROR (
    ThreadingSpawnThread (
      TestThreadProcedure,
      (VOID *)0x2222,
      TestExitProcedure,
      (VOID *)0x3333,
      55,
      &Thread
      )
    );

  InternalThread = (INTERNAL_EFI_THREAD *)Thread;
  Event          = (THREADING_TEST_EVENT *)InternalThread->FinishedEvent;
  UT_ASSERT_EQUAL (mStartupThisApCallCount, 1);
  UT_ASSERT_EQUAL (mLastStartupCpuId, 1);
  UT_ASSERT_EQUAL (mLastStartupTimeout, 55);
  UT_ASSERT_EQUAL (InternalThread->State, THREADING_THREAD_READY);
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo[1].State, THREADING_CPU_BUSY);

  RunPendingApAndSignalEvent ();
  UT_ASSERT_EQUAL (mThreadProcedureCallCount, 1);
  UT_ASSERT_EQUAL (mLastThreadArgument, (VOID *)0x2222);
  UT_ASSERT_EQUAL (mExitProcedureCallCount, 1);
  UT_ASSERT_EQUAL (mLastExitArgument, (VOID *)0x3333);
  UT_ASSERT_EQUAL (InternalThread->State, THREADING_THREAD_FINISHED);
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo[1].State, THREADING_CPU_IDLE);
  UT_ASSERT_EQUAL (Event->SignalCount, 1);
  UT_ASSERT_EQUAL (Event->CloseCount, 2);

  UT_ASSERT_NOT_EFI_ERROR (ThreadingWaitForThread (Thread));
  UT_ASSERT_NOT_EFI_ERROR (ThreadingCleanupThread (Thread));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestQueueStartsNextThreadFromExitCallback (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_THREAD           FirstThread;
  EFI_THREAD           SecondThread;
  INTERNAL_EFI_THREAD  *SecondInternalThread;

  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());
  mThreadingData.CpuInfo[2].State = THREADING_CPU_BUSY;

  UT_ASSERT_NOT_EFI_ERROR (
    ThreadingSpawnThread (
      TestThreadProcedure,
      (VOID *)0x4444,
      NULL,
      NULL,
      1,
      &FirstThread
      )
    );
  UT_ASSERT_NOT_EFI_ERROR (
    ThreadingSpawnThread (
      TestThreadProcedure,
      (VOID *)0x5555,
      NULL,
      NULL,
      2,
      &SecondThread
      )
    );

  UT_ASSERT_EQUAL (mStartupThisApCallCount, 1);
  UT_ASSERT_FALSE (IsListEmpty (&mThreadingData.ThreadsQueued));

  RunPendingApAndSignalEvent ();
  SecondInternalThread = (INTERNAL_EFI_THREAD *)SecondThread;

  UT_ASSERT_EQUAL (mStartupThisApCallCount, 2);
  UT_ASSERT_EQUAL (SecondInternalThread->State, THREADING_THREAD_READY);
  UT_ASSERT_EQUAL (mLastStartupCpuId, 1);
  UT_ASSERT_TRUE (IsListEmpty (&mThreadingData.ThreadsQueued));

  RunPendingApAndSignalEvent ();
  UT_ASSERT_EQUAL (mThreadProcedureCallCount, 2);
  UT_ASSERT_NOT_EFI_ERROR (ThreadingCleanupThread (FirstThread));
  UT_ASSERT_NOT_EFI_ERROR (ThreadingCleanupThread (SecondThread));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestQueueRequeuesThreadAfterCpuNotReady (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_THREAD           Thread;
  INTERNAL_EFI_THREAD  *InternalThread;
  UINTN                Index;

  UT_ASSERT_NOT_EFI_ERROR (InitializeThreadingForTests ());
  for (Index = 0; Index < THREADING_CPU_RETRY_COUNT; Index++) {
    mStartupStatuses[Index] = EFI_NOT_READY;
  }

  mStartupStatuses[THREADING_CPU_RETRY_COUNT] = EFI_SUCCESS;
  mStartupStatusCount                         = THREADING_CPU_RETRY_COUNT + 1;

  UT_ASSERT_NOT_EFI_ERROR (
    ThreadingSpawnThread (
      TestThreadProcedure,
      (VOID *)0x6666,
      NULL,
      NULL,
      7,
      &Thread
      )
    );

  InternalThread = (INTERNAL_EFI_THREAD *)Thread;
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo[1].State, THREADING_CPU_TIMEOUT);
  UT_ASSERT_EQUAL (mThreadingData.CpuInfo[2].State, THREADING_CPU_BUSY);
  UT_ASSERT_EQUAL (mStartupThisApCallCount, THREADING_CPU_RETRY_COUNT + 1);
  UT_ASSERT_EQUAL (mLastStartupCpuId, 2);
  UT_ASSERT_EQUAL (InternalThread->State, THREADING_THREAD_READY);

  RunPendingApAndSignalEvent ();
  UT_ASSERT_NOT_EFI_ERROR (ThreadingCleanupThread (Thread));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWaitForThreadValidatesAndPumpsBspCallbacks (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  INTERNAL_EFI_THREAD  *Thread;

  UT_ASSERT_STATUS_EQUAL (ThreadingWaitForThread (NULL), EFI_INVALID_PARAMETER);

  Thread = AllocateTestThread ((THREAD_STATE)99);
  UT_ASSERT_STATUS_EQUAL (ThreadingWaitForThread ((EFI_THREAD)Thread), EFI_NOT_STARTED);

  Thread->State             = THREADING_THREAD_READY;
  mThreadToFinishOnRaiseTpl = Thread;
  UT_ASSERT_NOT_EFI_ERROR (ThreadingWaitForThread ((EFI_THREAD)Thread));
  UT_ASSERT_EQUAL (mRaiseTplCallCount, 1);
  UT_ASSERT_EQUAL (mRestoreTplCallCount, 1);

  FreePool (Thread);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAbortValidatesAndWaitsForRunningThread (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  INTERNAL_EFI_THREAD  *Thread;

  UT_ASSERT_STATUS_EQUAL (ThreadingAbortThread (NULL), EFI_INVALID_PARAMETER);

  Thread                    = AllocateTestThread (THREADING_THREAD_RUNNING);
  mThreadToFinishOnRaiseTpl = Thread;
  UT_ASSERT_NOT_EFI_ERROR (ThreadingAbortThread ((EFI_THREAD)Thread));
  UT_ASSERT_EQUAL (Thread->State, THREADING_THREAD_FINISHED);
  UT_ASSERT_EQUAL (mRaiseTplCallCount, 1);

  FreePool (Thread);
  return UNIT_TEST_PASSED;
}

STATIC
VOID
AddThreadingTestCase (
  IN UNIT_TEST_SUITE_HANDLE  Suite,
  IN CHAR8                   *Description,
  IN CHAR8                   *Name,
  IN UNIT_TEST_FUNCTION      TestFunction
  )
{
  AddTestCase (
    Suite,
    Description,
    Name,
    TestFunction,
    ThreadingUnitTestSetup,
    ThreadingUnitTestTeardown,
    NULL
    );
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
             "Threading DXE",
             "ThreadingDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddThreadingTestCase (
    Suite,
    "Validate GetCpuCount parameters",
    "GetCpuCountParameters",
    TestGetCpuCountValidatesParameters
    );
  AddThreadingTestCase (
    Suite,
    "Use MP service CPU counts then cached counts",
    "GetCpuCountMpAndCache",
    TestGetCpuCountUsesMpThenCache
    );
  AddThreadingTestCase (
    Suite,
    "Identify current CPU and BSP status",
    "IdentifyCpu",
    TestIdentifyCpuReportsBspAndErrors
    );
  AddThreadingTestCase (
    Suite,
    "Reject single enabled CPU during initialization",
    "InitSingleCpu",
    TestInitCoresRejectsSingleEnabledCpu
    );
  AddThreadingTestCase (
    Suite,
    "Initialize CPU table and install protocol",
    "InitCoresInstall",
    TestInitCoresInstallsProtocolAndMarksBsp
    );
  AddThreadingTestCase (
    Suite,
    "Driver entry locates protocols and unloads",
    "EntryUnload",
    TestDriverEntryPointLocatesProtocolsAndUnloadFreesState
    );
  AddThreadingTestCase (
    Suite,
    "Find idle CPU before timed-out CPU",
    "FindFreeCpu",
    TestFindFreeCpuPrefersIdleThenTimeout
    );
  AddThreadingTestCase (
    Suite,
    "Reject invalid RunThread inputs",
    "RunThreadInvalid",
    TestRunThreadRejectsNullAndCurrentCpu
    );
  AddThreadingTestCase (
    Suite,
    "Release CPU when event creation fails",
    "RunThreadCreateEventFailure",
    TestRunThreadCreateEventFailureReleasesCpu
    );
  AddThreadingTestCase (
    Suite,
    "Retry AP startup and mark timeout",
    "RunThreadNotReady",
    TestRunThreadRetriesNotReadyAndMarksTimeout
    );
  AddThreadingTestCase (
    Suite,
    "Clean thread when AP startup fails",
    "RunThreadStartupError",
    TestRunThreadStartupErrorCleansThread
    );
  AddThreadingTestCase (
    Suite,
    "Reject SpawnThread with no procedure",
    "SpawnInvalidProcedure",
    TestSpawnRejectsNullProcedure
    );
  AddThreadingTestCase (
    Suite,
    "Queue thread when no CPU is free",
    "SpawnQueuedNoCpu",
    TestSpawnQueuesWhenNoCpuIsFreeAndCleanupRemovesIt
    );
  AddThreadingTestCase (
    Suite,
    "Spawn, run, wait, cleanup, and exit callback",
    "SpawnRunWaitCleanup",
    TestSpawnRunWaitCleanupAndExitCallback
    );
  AddThreadingTestCase (
    Suite,
    "Start queued thread from exit callback",
    "QueueNextOnExit",
    TestQueueStartsNextThreadFromExitCallback
    );
  AddThreadingTestCase (
    Suite,
    "Requeue thread after AP not ready",
    "QueueRequeueNotReady",
    TestQueueRequeuesThreadAfterCpuNotReady
    );
  AddThreadingTestCase (
    Suite,
    "Wait validates input and pumps BSP callbacks",
    "WaitForThread",
    TestWaitForThreadValidatesAndPumpsBspCallbacks
    );
  AddThreadingTestCase (
    Suite,
    "Abort validates input and waits for active thread",
    "AbortThread",
    TestAbortValidatesAndWaitsForRunningThread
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
