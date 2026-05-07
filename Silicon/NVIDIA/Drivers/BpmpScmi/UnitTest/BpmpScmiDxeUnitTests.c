/** @file

  Host-based unit tests for BpmpScmiDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/MemoryAllocationStubLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/ArmScmiClockProtocol.h>
#include <Protocol/ArmScmiClock2Protocol.h>
#include <Protocol/BpmpIpc.h>
#include <Protocol/ClockParents.h>
#include <Protocol/DriverHealth.h>

#include "../BpmpScmiClockProtocolPrivate.h"

#define UNIT_TEST_NAME     "BpmpScmiDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_IMAGE_HANDLE       ((EFI_HANDLE)(UINTN)0x5C100)
#define TEST_MAX_COMMUNICATES   16
#define TEST_MAX_INSTALLS       4
#define TEST_EXPECT_ANY_UINT32  MAX_UINT32
#define TEST_EXPECT_ANY_UINTN   MAX_UINTN

typedef struct {
  EFI_STATUS    Status;
  INT32         MessageError;
  UINT32        ExpectedPhandle;
  UINT32        ExpectedMessageRequest;
  UINT32        ExpectedSubcommand;
  UINT32        ExpectedClockId;
  UINTN         ExpectedTxSize;
  UINTN         ExpectedRxSize;
  UINTN         ResponseSize;
  UINT8         Response[sizeof (BPMP_CLOCK_GET_ALL_INFO_RESPONSE)];
} TEST_COMMUNICATE_REQUEST;

STATIC UINT32                    mPcdTegraMaxSockets;
STATIC NVIDIA_BPMP_IPC_PROTOCOL  mTestBpmpIpcProtocol;
STATIC TEST_COMMUNICATE_REQUEST  mCommunicates[TEST_MAX_COMMUNICATES];
STATIC UINTN                     mCommunicateCount;
STATIC UINTN                     mCommunicateIndex;
STATIC EFI_STATUS                mGetPhandlesFirstStatus;
STATIC EFI_STATUS                mGetPhandlesSecondStatus;
STATIC UINTN                     mGetPhandlesCallCount;
STATIC UINT32                    mPhandles[4];
STATIC UINT32                    mPhandleCount;
STATIC EFI_STATUS                mLocateProtocolStatus;
STATIC EFI_STATUS                mInstallProtocolStatus;
STATIC UINTN                     mLocateProtocolCallCount;
STATIC UINTN                     mInstallProtocolCallCount;
STATIC EFI_GUID                  *mInstalledProtocolGuid[TEST_MAX_INSTALLS];
STATIC VOID                      *mInstalledProtocolInterface[TEST_MAX_INSTALLS];
STATIC EFI_HANDLE                mInstalledHandleValue;
STATIC EFI_STATUS                mParentGetParentsStatus;
STATIC UINT32                    mParentList[4];
STATIC UINT32                    mParentListCount;
STATIC EFI_STATUS                mParentGetParentStatus;
STATIC UINT32                    mParentGetParentValue;
STATIC EFI_STATUS                mParentIsParentStatus;
STATIC EFI_STATUS                mParentSetParentStatus;
STATIC UINTN                     mParentGetParentsCallCount;
STATIC UINTN                     mParentGetParentCallCount;
STATIC UINTN                     mParentIsParentCallCount;
STATIC UINTN                     mParentSetParentCallCount;
STATIC UINT32                    mLastParentQueryClockId;
STATIC UINT32                    mLastSetParentClockId;
STATIC UINT32                    mLastSetParentParentId;
STATIC EFI_STATUS                mClock2EnableStatus;
STATIC UINTN                     mClock2EnableCallCount;
STATIC UINT32                    mLastEnabledClockId;
STATIC BOOLEAN                   mLastEnableValue;
STATIC EFI_STATUS                mRateGetStatus;
STATIC UINTN                     mRateGetCallCount;
STATIC EFI_STATUS                mInstallDriverHealthStatus;
STATIC UINTN                     mInstallDriverHealthCallCount;
STATIC UINTN                     mSetDriverHealthStatusCallCount;
STATIC EFI_DRIVER_HEALTH_STATUS  mDriverHealthStatus;

STATIC
UINT32
UnitTestPcdGet32_PcdTegraMaxSockets (
  VOID
  )
{
  return mPcdTegraMaxSockets;
}

#undef PcdGet32
#define PcdGet32(TokenName)  UnitTestPcdGet32_##TokenName ()

#include "../ScmiClockProtocol.c"
#include "../ScmiDxe.c"

#undef PcdGet32

EFI_STATUS
EFIAPI
NvidiaInstallComponentName2AndDriverHealth (
  IN EFI_HANDLE    DriverHandle,
  IN CONST CHAR16  *DriverName,
  IN CONST CHAR16  *ControllerName OPTIONAL,
  IN EFI_GUID      *ControllerProtocolGuid OPTIONAL
  )
{
  mInstallDriverHealthCallCount++;
  assert_ptr_equal (DriverHandle, TEST_IMAGE_HANDLE);
  assert_int_equal (StrCmp (DriverName, L"NVIDIA BPMP SCMI Driver"), 0);
  assert_null (ControllerName);
  assert_null (ControllerProtocolGuid);

  return mInstallDriverHealthStatus;
}

EFI_STATUS
EFIAPI
NvidiaSetDriverHealthStatus (
  IN EFI_DRIVER_HEALTH_STATUS  HealthStatus
  )
{
  mSetDriverHealthStatusCallCount++;
  mDriverHealthStatus = HealthStatus;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvidiaSetDriverHealthStatusFromEfiStatus (
  IN EFI_STATUS  Status
  )
{
  mSetDriverHealthStatusCallCount++;
  mDriverHealthStatus = EFI_ERROR (Status) ?
                        EfiDriverHealthStatusFailed :
                        EfiDriverHealthStatusHealthy;

  return EFI_SUCCESS;
}

STATIC
VOID
QueueCommunicate (
  IN EFI_STATUS  Status,
  IN INT32       MessageError,
  IN UINT32      ExpectedPhandle,
  IN UINT32      ExpectedSubcommand,
  IN UINT32      ExpectedClockId,
  IN UINTN       ExpectedTxSize,
  IN UINTN       ExpectedRxSize,
  IN CONST VOID  *Response OPTIONAL,
  IN UINTN       ResponseSize
  )
{
  TEST_COMMUNICATE_REQUEST  *Request;

  assert_true (mCommunicateCount < ARRAY_SIZE (mCommunicates));
  assert_true (ResponseSize <= sizeof (Request->Response));

  Request                         = &mCommunicates[mCommunicateCount++];
  Request->Status                 = Status;
  Request->MessageError           = MessageError;
  Request->ExpectedPhandle        = ExpectedPhandle;
  Request->ExpectedMessageRequest = MRQ_CLK;
  Request->ExpectedSubcommand     = ExpectedSubcommand;
  Request->ExpectedClockId        = ExpectedClockId;
  Request->ExpectedTxSize         = ExpectedTxSize;
  Request->ExpectedRxSize         = ExpectedRxSize;
  Request->ResponseSize           = ResponseSize;

  if ((Response != NULL) && (ResponseSize != 0)) {
    CopyMem (Request->Response, Response, ResponseSize);
  }
}

STATIC
VOID
QueueCommunicateUint32 (
  IN EFI_STATUS  Status,
  IN INT32       MessageError,
  IN UINT32      ExpectedPhandle,
  IN UINT32      ExpectedSubcommand,
  IN UINT32      ExpectedClockId,
  IN UINT32      Response
  )
{
  QueueCommunicate (
    Status,
    MessageError,
    ExpectedPhandle,
    ExpectedSubcommand,
    ExpectedClockId,
    sizeof (UINT32),
    sizeof (UINT32),
    &Response,
    sizeof (Response)
    );
}

STATIC
VOID
QueueCommunicateUint64 (
  IN EFI_STATUS  Status,
  IN INT32       MessageError,
  IN UINT32      ExpectedPhandle,
  IN UINT32      ExpectedSubcommand,
  IN UINT32      ExpectedClockId,
  IN UINT64      Response
  )
{
  QueueCommunicate (
    Status,
    MessageError,
    ExpectedPhandle,
    ExpectedSubcommand,
    ExpectedClockId,
    sizeof (UINT32),
    sizeof (UINT64),
    &Response,
    sizeof (Response)
    );
}

STATIC
VOID
QueueCommunicateRequestResponse (
  IN EFI_STATUS  Status,
  IN INT32       MessageError,
  IN UINT32      ExpectedPhandle,
  IN UINT32      ExpectedSubcommand,
  IN UINT32      ExpectedClockId,
  IN UINTN       ExpectedRxSize,
  IN CONST VOID  *Response OPTIONAL,
  IN UINTN       ResponseSize
  )
{
  QueueCommunicate (
    Status,
    MessageError,
    ExpectedPhandle,
    ExpectedSubcommand,
    ExpectedClockId,
    sizeof (BPMP_CLOCK_REQUEST),
    ExpectedRxSize,
    Response,
    ResponseSize
    );
}

STATIC
VOID
QueueCommunicateNoResponse (
  IN EFI_STATUS  Status,
  IN INT32       MessageError,
  IN UINT32      ExpectedPhandle,
  IN UINT32      ExpectedSubcommand,
  IN UINT32      ExpectedClockId,
  IN UINTN       ExpectedTxSize
  )
{
  QueueCommunicate (
    Status,
    MessageError,
    ExpectedPhandle,
    ExpectedSubcommand,
    ExpectedClockId,
    ExpectedTxSize,
    0,
    NULL,
    0
    );
}

STATIC
EFI_STATUS
EFIAPI
MockBpmpIpcCommunicate (
  IN  NVIDIA_BPMP_IPC_PROTOCOL *This,
  IN  OUT NVIDIA_BPMP_IPC_TOKEN *Token, OPTIONAL
  IN  UINT32                     BpmpPhandle,
  IN  UINT32                     MessageRequest,
  IN  VOID                       *TxData,
  IN  UINTN                      TxDataSize,
  OUT VOID                       *RxData,
  IN  UINTN                      RxDataSize,
  IN  INT32                      *MessageError OPTIONAL
  )
{
  TEST_COMMUNICATE_REQUEST  *Expected;
  BPMP_CLOCK_REQUEST        *ClockRequest;

  assert_ptr_equal (This, &mTestBpmpIpcProtocol);
  assert_null (Token);
  assert_true (mCommunicateIndex < mCommunicateCount);

  Expected = &mCommunicates[mCommunicateIndex++];

  if (Expected->ExpectedPhandle != TEST_EXPECT_ANY_UINT32) {
    assert_int_equal (BpmpPhandle, Expected->ExpectedPhandle);
  }

  assert_int_equal (MessageRequest, Expected->ExpectedMessageRequest);
  assert_non_null (TxData);
  if (Expected->ExpectedTxSize != TEST_EXPECT_ANY_UINTN) {
    assert_int_equal (TxDataSize, Expected->ExpectedTxSize);
  }

  ClockRequest = (BPMP_CLOCK_REQUEST *)TxData;
  if (Expected->ExpectedSubcommand != TEST_EXPECT_ANY_UINT32) {
    assert_int_equal (ClockRequest->Subcommand, Expected->ExpectedSubcommand);
  }

  if (Expected->ExpectedClockId != TEST_EXPECT_ANY_UINT32) {
    assert_int_equal (ClockRequest->ClockId, Expected->ExpectedClockId);
  }

  assert_int_equal (RxDataSize, Expected->ExpectedRxSize);

  if (MessageError != NULL) {
    *MessageError = Expected->MessageError;
  }

  if (!EFI_ERROR (Expected->Status) && (Expected->ResponseSize != 0)) {
    assert_non_null (RxData);
    assert_true (Expected->ResponseSize <= RxDataSize);
    CopyMem (RxData, Expected->Response, Expected->ResponseSize);
  }

  return Expected->Status;
}

STATIC
EFI_STATUS
EFIAPI
MockBpmpIpcGetPhandles (
  IN     NVIDIA_BPMP_IPC_PROTOCOL  *This,
  OUT    UINT32                    *Phandles OPTIONAL,
  IN OUT UINT32                    *Count
  )
{
  EFI_STATUS  Status;
  UINT32      Index;

  assert_ptr_equal (This, &mTestBpmpIpcProtocol);
  assert_non_null (Count);

  mGetPhandlesCallCount++;
  Status = (mGetPhandlesCallCount == 1) ?
           mGetPhandlesFirstStatus :
           mGetPhandlesSecondStatus;
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (Phandles == NULL) {
    *Count = mPhandleCount;
    return EFI_SUCCESS;
  }

  if (*Count < mPhandleCount) {
    *Count = mPhandleCount;
    return EFI_BUFFER_TOO_SMALL;
  }

  for (Index = 0; Index < mPhandleCount; Index++) {
    Phandles[Index] = mPhandles[Index];
  }

  *Count = mPhandleCount;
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
  mLocateProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gNVIDIABpmpIpcProtocolGuid));
  assert_null (Registration);
  assert_non_null (Interface);

  if (EFI_ERROR (mLocateProtocolStatus)) {
    return mLocateProtocolStatus;
  }

  *Interface = &mTestBpmpIpcProtocol;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  VA_LIST   Args;
  EFI_GUID  *ProtocolGuid;
  VOID      *Interface;

  assert_non_null (Handle);
  mInstalledHandleValue = *Handle;

  VA_START (Args, Handle);
  while (TRUE) {
    ProtocolGuid = VA_ARG (Args, EFI_GUID *);
    if (ProtocolGuid == NULL) {
      break;
    }

    Interface = VA_ARG (Args, VOID *);
    assert_true (mInstallProtocolCallCount < ARRAY_SIZE (mInstalledProtocolGuid));
    mInstalledProtocolGuid[mInstallProtocolCallCount]      = ProtocolGuid;
    mInstalledProtocolInterface[mInstallProtocolCallCount] = Interface;
    mInstallProtocolCallCount++;
  }

  VA_END (Args);
  return mInstallProtocolStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestParentsGetParents (
  IN  NVIDIA_CLOCK_PARENTS_PROTOCOL  *This,
  IN  UINT32                         ClockId,
  OUT UINT32                         *NumberOfParents,
  OUT UINT32                         **ParentIds
  )
{
  mParentGetParentsCallCount++;
  mLastParentQueryClockId = ClockId;

  assert_non_null (This);
  assert_non_null (NumberOfParents);
  assert_non_null (ParentIds);

  if (EFI_ERROR (mParentGetParentsStatus)) {
    return mParentGetParentsStatus;
  }

  *NumberOfParents = mParentListCount;
  *ParentIds       = AllocateCopyPool (
                       sizeof (UINT32) * mParentListCount,
                       mParentList
                       );
  assert_non_null (*ParentIds);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestParentsGetParentsStatic (
  IN  NVIDIA_CLOCK_PARENTS_PROTOCOL  *This,
  IN  UINT32                         ClockId,
  OUT UINT32                         *NumberOfParents,
  OUT UINT32                         **ParentIds
  )
{
  mParentGetParentsCallCount++;
  mLastParentQueryClockId = ClockId;

  assert_non_null (This);
  assert_non_null (NumberOfParents);
  assert_non_null (ParentIds);

  if (EFI_ERROR (mParentGetParentsStatus)) {
    return mParentGetParentsStatus;
  }

  *NumberOfParents = mParentListCount;
  *ParentIds       = mParentList;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestParentsGetParent (
  IN  NVIDIA_CLOCK_PARENTS_PROTOCOL  *This,
  IN  UINT32                         ClockId,
  OUT UINT32                         *ParentId
  )
{
  mParentGetParentCallCount++;
  mLastParentQueryClockId = ClockId;

  assert_non_null (This);
  assert_non_null (ParentId);

  if (EFI_ERROR (mParentGetParentStatus)) {
    return mParentGetParentStatus;
  }

  *ParentId = mParentGetParentValue;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestParentsIsParent (
  IN  NVIDIA_CLOCK_PARENTS_PROTOCOL  *This,
  IN  UINT32                         ClockId,
  IN  UINT32                         ParentId
  )
{
  mParentIsParentCallCount++;
  mLastParentQueryClockId = ClockId;
  mLastSetParentParentId  = ParentId;

  assert_non_null (This);
  return mParentIsParentStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestParentsSetParent (
  IN  NVIDIA_CLOCK_PARENTS_PROTOCOL  *This,
  IN  UINT32                         ClockId,
  IN  UINT32                         ParentId
  )
{
  mParentSetParentCallCount++;
  mLastSetParentClockId  = ClockId;
  mLastSetParentParentId = ParentId;

  assert_non_null (This);
  return mParentSetParentStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestClock2Enable (
  IN SCMI_CLOCK2_PROTOCOL  *This,
  IN UINT32                ClockId,
  IN BOOLEAN               Enable
  )
{
  mClock2EnableCallCount++;
  mLastEnabledClockId = ClockId;
  mLastEnableValue    = Enable;

  assert_non_null (This);
  return mClock2EnableStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestRateGet (
  IN  SCMI_CLOCK_PROTOCOL  *This,
  IN  UINT32               ClockId,
  OUT UINT64               *Rate
  )
{
  mRateGetCallCount++;
  assert_non_null (This);
  assert_non_null (Rate);

  if (EFI_ERROR (mRateGetStatus)) {
    return mRateGetStatus;
  }

  switch (ClockId) {
    case 10:
      *Rate = 1000;
      break;
    case 11:
      *Rate = 800;
      break;
    default:
      *Rate = 100;
      break;
  }

  return EFI_SUCCESS;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mCommunicates, sizeof (mCommunicates));
  ZeroMem (mInstalledProtocolGuid, sizeof (mInstalledProtocolGuid));
  ZeroMem (mInstalledProtocolInterface, sizeof (mInstalledProtocolInterface));
  ZeroMem (&ScmiClockProtocol, sizeof (ScmiClockProtocol));
  ZeroMem (&ScmiClock2Protocol, sizeof (ScmiClock2Protocol));
  ZeroMem (&mClockParentsProtocol, sizeof (mClockParentsProtocol));

  MemoryAllocationStubLibInit ();

  mPcdTegraMaxSockets              = 1;
  mTestBpmpIpcProtocol.Communicate = MockBpmpIpcCommunicate;
  mTestBpmpIpcProtocol.GetPhandles = MockBpmpIpcGetPhandles;
  mBpmpIpcProtocol                 = &mTestBpmpIpcProtocol;
  BpmpPhandle                      = 0;
  mCommunicateCount                = 0;
  mCommunicateIndex                = 0;
  mGetPhandlesFirstStatus          = EFI_SUCCESS;
  mGetPhandlesSecondStatus         = EFI_SUCCESS;
  mGetPhandlesCallCount            = 0;
  mPhandleCount                    = 1;
  mPhandles[0]                     = 0xAB;
  mLocateProtocolStatus            = EFI_SUCCESS;
  mInstallProtocolStatus           = EFI_SUCCESS;
  mLocateProtocolCallCount         = 0;
  mInstallProtocolCallCount        = 0;
  mInstalledHandleValue            = NULL;
  mParentGetParentsStatus          = EFI_SUCCESS;
  mParentList[0]                   = 10;
  mParentList[1]                   = 11;
  mParentListCount                 = 2;
  mParentGetParentStatus           = EFI_SUCCESS;
  mParentGetParentValue            = 10;
  mParentIsParentStatus            = EFI_SUCCESS;
  mParentSetParentStatus           = EFI_SUCCESS;
  mParentGetParentsCallCount       = 0;
  mParentGetParentCallCount        = 0;
  mParentIsParentCallCount         = 0;
  mParentSetParentCallCount        = 0;
  mLastParentQueryClockId          = MAX_UINT32;
  mLastSetParentClockId            = MAX_UINT32;
  mLastSetParentParentId           = MAX_UINT32;
  mClock2EnableStatus              = EFI_SUCCESS;
  mClock2EnableCallCount           = 0;
  mLastEnabledClockId              = MAX_UINT32;
  mLastEnableValue                 = FALSE;
  mRateGetStatus                   = EFI_SUCCESS;
  mRateGetCallCount                = 0;
  mInstallDriverHealthStatus       = EFI_SUCCESS;
  mInstallDriverHealthCallCount    = 0;
  mSetDriverHealthStatusCallCount  = 0;
  mDriverHealthStatus              = EfiDriverHealthStatusHealthy;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
BpmpScmiUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->LocateProtocol                    = UnitTestLocateProtocol;
  gBS->InstallMultipleProtocolInterfaces = UnitTestInstallMultipleProtocolInterfaces;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
BpmpScmiUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
  MemoryAllocationStubLibInit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockGetVersion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32  Version;

  UT_ASSERT_STATUS_EQUAL (ClockGetVersion (&ScmiClockProtocol, NULL), EFI_INVALID_PARAMETER);

  Version = 0;
  UT_ASSERT_NOT_EFI_ERROR (ClockGetVersion (&ScmiClockProtocol, &Version));
  UT_ASSERT_EQUAL (Version, 0x10000);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockGetTotalClocksSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32  TotalClocks;
  UINT32  MaxClockId;

  mPcdTegraMaxSockets = 3;
  mPhandleCount       = 2;
  mPhandles[0]        = 0x44;
  mPhandles[1]        = 0x55;
  MaxClockId          = 4;
  QueueCommunicateUint32 (
    EFI_SUCCESS,
    0,
    0x44,
    ClockSubcommandGetMaxClockId,
    0,
    MaxClockId
    );

  TotalClocks = 0;
  UT_ASSERT_NOT_EFI_ERROR (ClockGetTotalClocks (&ScmiClockProtocol, &TotalClocks));
  UT_ASSERT_EQUAL (TotalClocks, 13);
  UT_ASSERT_EQUAL (mGetPhandlesCallCount, 2);
  UT_ASSERT_EQUAL (mCommunicateIndex, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockGetTotalClocksCapsResult (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32  TotalClocks;
  UINT32  MaxClockId;

  mPcdTegraMaxSockets = 2;
  MaxClockId          = SCMI_CLOCK_PROTOCOL_NUM_CLOCKS_MASK;
  QueueCommunicateUint32 (
    EFI_SUCCESS,
    0,
    mPhandles[0],
    ClockSubcommandGetMaxClockId,
    0,
    MaxClockId
    );

  UT_ASSERT_NOT_EFI_ERROR (ClockGetTotalClocks (&ScmiClockProtocol, &TotalClocks));
  UT_ASSERT_EQUAL (TotalClocks, SCMI_CLOCK_PROTOCOL_NUM_CLOCKS_MASK);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockGetTotalClocksFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32  TotalClocks;

  UT_ASSERT_STATUS_EQUAL (ClockGetTotalClocks (NULL, &TotalClocks), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (ClockGetTotalClocks (&ScmiClockProtocol, NULL), EFI_INVALID_PARAMETER);

  mGetPhandlesFirstStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (ClockGetTotalClocks (&ScmiClockProtocol, &TotalClocks), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  mPhandleCount = 0;
  UT_ASSERT_STATUS_EQUAL (ClockGetTotalClocks (&ScmiClockProtocol, &TotalClocks), EFI_NOT_FOUND);

  ResetTestState ();
  MockAllocatePool (0);
  UT_ASSERT_STATUS_EQUAL (ClockGetTotalClocks (&ScmiClockProtocol, &TotalClocks), EFI_OUT_OF_RESOURCES);

  ResetTestState ();
  mGetPhandlesSecondStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (ClockGetTotalClocks (&ScmiClockProtocol, &TotalClocks), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
VOID
InitClockInfoResponse (
  OUT BPMP_CLOCK_GET_ALL_INFO_RESPONSE  *Response,
  IN  CONST CHAR8                       *Name
  )
{
  ZeroMem (Response, sizeof (*Response));
  AsciiStrnCpyS (
    Response->Name,
    sizeof (Response->Name),
    Name,
    sizeof (Response->Name) - 1
    );
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockGetClockAttributesSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  BPMP_CLOCK_GET_ALL_INFO_RESPONSE  Response;
  BOOLEAN                           Enabled;
  CHAR8                             Name[SCMI_MAX_STR_LEN];
  UINT32                            EnabledResponse;
  UINT32                            ClockId;

  UT_ASSERT_STATUS_EQUAL (
    ClockGetClockAttributes (NULL, 1, &Enabled, Name),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    ClockGetClockAttributes (&ScmiClockProtocol, SCMI_CLOCK_PROTOCOL_NUM_CLOCKS_MASK, &Enabled, Name),
    EFI_INVALID_PARAMETER
    );

  ClockId         = (0x77 << 16) | 4;
  EnabledResponse = 1;
  InitClockInfoResponse (&Response, "clk_test");
  QueueCommunicateUint32 (
    EFI_SUCCESS,
    0,
    0x77,
    ClockSubcommandIsEnabled,
    4,
    EnabledResponse
    );
  QueueCommunicate (
    EFI_SUCCESS,
    0,
    0x77,
    ClockSubcommandGetAllInfo,
    4,
    sizeof (UINT32),
    sizeof (Response),
    &Response,
    sizeof (Response)
    );

  Enabled = FALSE;
  ZeroMem (Name, sizeof (Name));
  UT_ASSERT_NOT_EFI_ERROR (
    ClockGetClockAttributes (&ScmiClockProtocol, ClockId, &Enabled, Name)
    );
  UT_ASSERT_TRUE (Enabled);
  UT_ASSERT_EQUAL (AsciiStrCmp (Name, "clk_test"), 0);
  UT_ASSERT_EQUAL (BpmpPhandle, 0x77);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockGetClockAttributesErrorMappingAndTruncation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  BPMP_CLOCK_GET_ALL_INFO_RESPONSE  Response;
  BOOLEAN                           Enabled;
  CHAR8                             Name[SCMI_MAX_STR_LEN];
  UINT32                            EnabledResponse;

  QueueCommunicateUint32 (
    EFI_PROTOCOL_ERROR,
    BPMP_EINVAL,
    0,
    ClockSubcommandIsEnabled,
    3,
    0
    );
  UT_ASSERT_STATUS_EQUAL (
    ClockGetClockAttributes (&ScmiClockProtocol, 3, &Enabled, Name),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 0);

  ResetTestState ();
  EnabledResponse = 1;
  ZeroMem (&Response, sizeof (Response));
  SetMem (Response.Name, sizeof (Response.Name), 'A');
  Response.Name[sizeof (Response.Name) - 1] = '\0';
  QueueCommunicateUint32 (
    EFI_SUCCESS,
    0,
    0,
    ClockSubcommandIsEnabled,
    3,
    EnabledResponse
    );
  QueueCommunicate (
    EFI_SUCCESS,
    0,
    0,
    ClockSubcommandGetAllInfo,
    3,
    sizeof (UINT32),
    sizeof (Response),
    &Response,
    sizeof (Response)
    );

  UT_ASSERT_STATUS_EQUAL (
    ClockGetClockAttributes (&ScmiClockProtocol, 3, &Enabled, Name),
    EFI_WARN_BUFFER_TOO_SMALL
    );
  UT_ASSERT_EQUAL (Name[SCMI_MAX_STR_LEN - 1], '\0');

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockRateGet (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT64  Rate;
  UINT64  ResponseRate;

  UT_ASSERT_STATUS_EQUAL (ClockRateGet (NULL, 1, &Rate), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (ClockRateGet (&ScmiClockProtocol, 1, NULL), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    ClockRateGet (&ScmiClockProtocol, SCMI_CLOCK_PROTOCOL_NUM_CLOCKS_MASK, &Rate),
    EFI_INVALID_PARAMETER
    );

  ResponseRate = 123456789;
  QueueCommunicateUint64 (
    EFI_SUCCESS,
    0,
    0,
    ClockSubcommandGetRate,
    2,
    ResponseRate
    );
  UT_ASSERT_NOT_EFI_ERROR (ClockRateGet (&ScmiClockProtocol, 2, &Rate));
  UT_ASSERT_EQUAL (Rate, ResponseRate);

  ResetTestState ();
  QueueCommunicateUint64 (
    EFI_PROTOCOL_ERROR,
    BPMP_EINVAL,
    0,
    ClockSubcommandGetRate,
    2,
    0
    );
  UT_ASSERT_STATUS_EQUAL (ClockRateGet (&ScmiClockProtocol, 2, &Rate), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockRateGetRecordsTransportFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT64  Rate;

  QueueCommunicateUint64 (
    EFI_DEVICE_ERROR,
    0,
    0,
    ClockSubcommandGetRate,
    2,
    0
    );
  UT_ASSERT_STATUS_EQUAL (ClockRateGet (&ScmiClockProtocol, 2, &Rate), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockSetParentByDesiredRateChoosesClosestParent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SCMI_CLOCK_PROTOCOL  TestClockProtocol;

  ZeroMem (&TestClockProtocol, sizeof (TestClockProtocol));
  TestClockProtocol.RateGet        = UnitTestRateGet;
  mClockParentsProtocol.GetParents = UnitTestParentsGetParentsStatic;
  mClockParentsProtocol.SetParent  = UnitTestParentsSetParent;
  ScmiClock2Protocol.Enable        = UnitTestClock2Enable;

  UT_ASSERT_NOT_EFI_ERROR (ClockSetParentByDesiredRate (&TestClockProtocol, 3, 500));
  UT_ASSERT_EQUAL (mParentGetParentsCallCount, 1);
  UT_ASSERT_EQUAL (mRateGetCallCount, 2);
  UT_ASSERT_EQUAL (mClock2EnableCallCount, 1);
  UT_ASSERT_EQUAL (mLastEnabledClockId, 10);
  UT_ASSERT_TRUE (mLastEnableValue);
  UT_ASSERT_EQUAL (mParentSetParentCallCount, 1);
  UT_ASSERT_EQUAL (mLastSetParentClockId, 3);
  UT_ASSERT_EQUAL (mLastSetParentParentId, 10);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockRateSetMapsBpmpResults (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT64  NewRate;

  UT_ASSERT_STATUS_EQUAL (ClockRateSet (NULL, 1, 100), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    ClockRateSet (&ScmiClockProtocol, SCMI_CLOCK_PROTOCOL_NUM_CLOCKS_MASK, 100),
    EFI_INVALID_PARAMETER
    );

  mClockParentsProtocol.GetParents = UnitTestParentsGetParents;
  mParentGetParentsStatus          = EFI_NOT_FOUND;
  NewRate                          = 100;
  QueueCommunicateRequestResponse (
    EFI_UNSUPPORTED,
    0,
    0,
    ClockSubcommandSetRate,
    2,
    sizeof (UINT64),
    &NewRate,
    sizeof (NewRate)
    );
  UT_ASSERT_NOT_EFI_ERROR (ClockRateSet (&ScmiClockProtocol, 2, 100));

  ResetTestState ();
  mClockParentsProtocol.GetParents = UnitTestParentsGetParents;
  mParentGetParentsStatus          = EFI_NOT_FOUND;
  QueueCommunicateRequestResponse (
    EFI_PROTOCOL_ERROR,
    BPMP_EINVAL,
    0,
    ClockSubcommandSetRate,
    2,
    sizeof (UINT64),
    &NewRate,
    sizeof (NewRate)
    );
  UT_ASSERT_STATUS_EQUAL (ClockRateSet (&ScmiClockProtocol, 2, 100), EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockEnableMapsBpmpResults (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mClockParentsProtocol.GetParent = UnitTestParentsGetParent;
  mParentGetParentStatus          = EFI_NOT_FOUND;
  QueueCommunicateNoResponse (
    EFI_UNSUPPORTED,
    0,
    0,
    ClockSubcommandEnable,
    2,
    sizeof (UINT32)
    );
  UT_ASSERT_NOT_EFI_ERROR (ClockEnable (&ScmiClock2Protocol, 2, TRUE));

  ResetTestState ();
  QueueCommunicateNoResponse (
    EFI_PROTOCOL_ERROR,
    BPMP_EINVAL,
    0,
    ClockSubcommandDisable,
    2,
    sizeof (UINT32)
    );
  UT_ASSERT_STATUS_EQUAL (ClockEnable (&ScmiClock2Protocol, 2, FALSE), EFI_NOT_FOUND);
  UT_ASSERT_STATUS_EQUAL (
    ClockEnable (&ScmiClock2Protocol, SCMI_CLOCK_PROTOCOL_NUM_CLOCKS_MASK, FALSE),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (ClockEnable (NULL, 2, TRUE), EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockParentsGetParents (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  BPMP_CLOCK_GET_ALL_INFO_RESPONSE  Response;
  UINT32                            NumberOfParents;
  UINT32                            *ParentIds;

  UT_ASSERT_STATUS_EQUAL (
    ClockParentsGetParents (NULL, 1, &NumberOfParents, &ParentIds),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsGetParents (&mClockParentsProtocol, 1, NULL, &ParentIds),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsGetParents (&mClockParentsProtocol, 1, &NumberOfParents, NULL),
    EFI_INVALID_PARAMETER
    );

  ZeroMem (&Response, sizeof (Response));
  Response.NumberOfParents = 2;
  Response.Parents[0]      = 7;
  Response.Parents[1]      = 8;
  QueueCommunicate (
    EFI_SUCCESS,
    0,
    0,
    ClockSubcommandGetAllInfo,
    3,
    sizeof (UINT32),
    sizeof (Response),
    &Response,
    sizeof (Response)
    );

  ParentIds = NULL;
  UT_ASSERT_NOT_EFI_ERROR (
    ClockParentsGetParents (&mClockParentsProtocol, 3, &NumberOfParents, &ParentIds)
    );
  UT_ASSERT_EQUAL (NumberOfParents, 2);
  UT_ASSERT_NOT_NULL (ParentIds);
  UT_ASSERT_EQUAL (ParentIds[0], 7);
  UT_ASSERT_EQUAL (ParentIds[1], 8);
  FreePool (ParentIds);

  ResetTestState ();
  QueueCommunicate (
    EFI_PROTOCOL_ERROR,
    BPMP_EINVAL,
    0,
    ClockSubcommandGetAllInfo,
    3,
    sizeof (UINT32),
    sizeof (Response),
    NULL,
    0
    );
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsGetParents (&mClockParentsProtocol, 3, &NumberOfParents, &ParentIds),
    EFI_NOT_FOUND
    );

  ResetTestState ();
  MockAllocatePool (0);
  QueueCommunicate (
    EFI_SUCCESS,
    0,
    0,
    ClockSubcommandGetAllInfo,
    3,
    sizeof (UINT32),
    sizeof (Response),
    &Response,
    sizeof (Response)
    );
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsGetParents (&mClockParentsProtocol, 3, &NumberOfParents, &ParentIds),
    EFI_OUT_OF_RESOURCES
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockParentsIsParent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mClockParentsProtocol.GetParents = UnitTestParentsGetParents;

  UT_ASSERT_NOT_EFI_ERROR (ClockParentsIsParent (&mClockParentsProtocol, 1, 10));
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsIsParent (&mClockParentsProtocol, 1, 99),
    EFI_NOT_FOUND
    );

  mParentGetParentsStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsIsParent (&mClockParentsProtocol, 1, 10),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockParentsSetParent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (ClockParentsSetParent (NULL, 1, 2), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsSetParent (&mClockParentsProtocol, SCMI_CLOCK_PROTOCOL_NUM_CLOCKS_MASK, 2),
    EFI_INVALID_PARAMETER
    );

  mClockParentsProtocol.GetParent = UnitTestParentsGetParent;
  mParentGetParentStatus          = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsSetParent (&mClockParentsProtocol, 1, 2),
    EFI_DEVICE_ERROR
    );

  mParentGetParentStatus = EFI_SUCCESS;
  mParentGetParentValue  = 2;
  UT_ASSERT_NOT_EFI_ERROR (ClockParentsSetParent (&mClockParentsProtocol, 1, 2));
  UT_ASSERT_EQUAL (mCommunicateIndex, 0);

  mParentGetParentValue = 9;
  QueueCommunicateNoResponse (
    EFI_UNSUPPORTED,
    0,
    0,
    ClockSubcommandSetParent,
    1,
    sizeof (BPMP_CLOCK_REQUEST)
    );
  UT_ASSERT_NOT_EFI_ERROR (ClockParentsSetParent (&mClockParentsProtocol, 1, 2));

  ResetTestState ();
  mClockParentsProtocol.GetParent = UnitTestParentsGetParent;
  mParentGetParentValue           = 9;
  QueueCommunicateNoResponse (
    EFI_PROTOCOL_ERROR,
    BPMP_EINVAL,
    0,
    ClockSubcommandSetParent,
    1,
    sizeof (BPMP_CLOCK_REQUEST)
    );
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsSetParent (&mClockParentsProtocol, 1, 2),
    EFI_NOT_FOUND
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockParentsGetParent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32  ParentId;
  UINT32  ParentResponse;

  UT_ASSERT_STATUS_EQUAL (ClockParentsGetParent (NULL, 1, &ParentId), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsGetParent (&mClockParentsProtocol, SCMI_CLOCK_PROTOCOL_NUM_CLOCKS_MASK, &ParentId),
    EFI_INVALID_PARAMETER
    );

  mClockParentsProtocol.IsParent = UnitTestParentsIsParent;
  ParentResponse                 = 10;
  QueueCommunicateRequestResponse (
    EFI_SUCCESS,
    0,
    0,
    ClockSubcommandGetParent,
    3,
    sizeof (UINT32),
    &ParentResponse,
    sizeof (ParentResponse)
    );
  UT_ASSERT_NOT_EFI_ERROR (ClockParentsGetParent (&mClockParentsProtocol, 3, &ParentId));
  UT_ASSERT_EQUAL (ParentId, 10);
  UT_ASSERT_EQUAL (mParentIsParentCallCount, 1);

  ResetTestState ();
  mClockParentsProtocol.IsParent = UnitTestParentsIsParent;
  mParentIsParentStatus          = EFI_NOT_FOUND;
  ParentResponse                 = 11;
  QueueCommunicateRequestResponse (
    EFI_SUCCESS,
    0,
    0,
    ClockSubcommandGetParent,
    3,
    sizeof (UINT32),
    &ParentResponse,
    sizeof (ParentResponse)
    );
  UT_ASSERT_STATUS_EQUAL (
    ClockParentsGetParent (&mClockParentsProtocol, 3, &ParentId),
    EFI_NOT_FOUND
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestScmiClockProtocolInitInstallsProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  Handle;

  Handle = TEST_IMAGE_HANDLE;
  UT_ASSERT_NOT_EFI_ERROR (ScmiClockProtocolInit (&Handle));
  UT_ASSERT_EQUAL (mLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 3);
  UT_ASSERT_TRUE (CompareGuid (mInstalledProtocolGuid[0], &gArmScmiClockProtocolGuid));
  UT_ASSERT_EQUAL ((UINTN)mInstalledProtocolInterface[0], (UINTN)&ScmiClockProtocol);
  UT_ASSERT_TRUE (CompareGuid (mInstalledProtocolGuid[1], &gArmScmiClock2ProtocolGuid));
  UT_ASSERT_EQUAL ((UINTN)mInstalledProtocolInterface[1], (UINTN)&ScmiClock2Protocol);
  UT_ASSERT_TRUE (CompareGuid (mInstalledProtocolGuid[2], &gNVIDIAClockParentsProtocolGuid));
  UT_ASSERT_EQUAL ((UINTN)mInstalledProtocolInterface[2], (UINTN)&mClockParentsProtocol);
  UT_ASSERT_EQUAL ((UINTN)mBpmpIpcProtocol, (UINTN)&mTestBpmpIpcProtocol);
  UT_ASSERT_NOT_NULL (ScmiClockProtocol.GetTotalClocks);
  UT_ASSERT_NOT_NULL (ScmiClock2Protocol.Enable);
  UT_ASSERT_EQUAL (ScmiClock2Protocol.Version, SCMI_CLOCK2_PROTOCOL_VERSION);
  UT_ASSERT_NOT_NULL (mClockParentsProtocol.GetParents);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestScmiClockProtocolInitPropagatesFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  Handle;

  Handle                = TEST_IMAGE_HANDLE;
  mLocateProtocolStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (ScmiClockProtocolInit (&Handle), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);

  ResetTestState ();
  UefiBootServicesTableDeinit ();
  UefiBootServicesTableInit ();
  gBS->LocateProtocol                    = UnitTestLocateProtocol;
  gBS->InstallMultipleProtocolInterfaces = UnitTestInstallMultipleProtocolInterfaces;
  mInstallProtocolStatus                 = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (ScmiClockProtocolInit (&Handle), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 3);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBpmpScmiDxeEntryPointSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (BpmpScmiDxeEntryPoint (TEST_IMAGE_HANDLE, NULL));
  UT_ASSERT_EQUAL (mLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 3);
  UT_ASSERT_EQUAL (mInstallDriverHealthCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);
  UT_ASSERT_NOT_NULL (mInstalledHandleValue);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBpmpScmiDxeEntryPointAssertsOnInitFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallProtocolStatus = EFI_ACCESS_DENIED;

  UT_EXPECT_ASSERT_FAILURE (
    BpmpScmiDxeEntryPoint (TEST_IMAGE_HANDLE, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 3);
  UT_ASSERT_EQUAL (mInstallDriverHealthCallCount, 0);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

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
             "BPMP SCMI DXE",
             "BpmpScmiDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Clock version",
    "ClockVersion",
    TestClockGetVersion,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock total count success",
    "ClockTotalSuccess",
    TestClockGetTotalClocksSuccess,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock total count cap",
    "ClockTotalCap",
    TestClockGetTotalClocksCapsResult,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock total count failures",
    "ClockTotalFailures",
    TestClockGetTotalClocksFailures,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock attributes success",
    "ClockAttributesSuccess",
    TestClockGetClockAttributesSuccess,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock attributes errors",
    "ClockAttributesErrors",
    TestClockGetClockAttributesErrorMappingAndTruncation,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock rate get",
    "ClockRateGet",
    TestClockRateGet,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock rate get records transport health failure",
    "ClockRateGetTransportFailure",
    TestClockRateGetRecordsTransportFailure,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock parent choice",
    "ClockParentChoice",
    TestClockSetParentByDesiredRateChoosesClosestParent,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock rate set BPMP result mapping",
    "ClockRateSet",
    TestClockRateSetMapsBpmpResults,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock enable BPMP result mapping",
    "ClockEnable",
    TestClockEnableMapsBpmpResults,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock parents get parents",
    "ClockParentsGetParents",
    TestClockParentsGetParents,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock parents is parent",
    "ClockParentsIsParent",
    TestClockParentsIsParent,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock parents set parent",
    "ClockParentsSetParent",
    TestClockParentsSetParent,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clock parents get parent",
    "ClockParentsGetParent",
    TestClockParentsGetParent,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "SCMI clock protocol init installs protocols",
    "ScmiClockInitSuccess",
    TestScmiClockProtocolInitInstallsProtocols,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "SCMI clock protocol init propagates failures",
    "ScmiClockInitFailures",
    TestScmiClockProtocolInitPropagatesFailures,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "SCMI DXE entry point success",
    "ScmiDxeEntrySuccess",
    TestBpmpScmiDxeEntryPointSuccess,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "SCMI DXE entry point asserts on init failure",
    "ScmiDxeEntryFailure",
    TestBpmpScmiDxeEntryPointAssertsOnInitFailure,
    BpmpScmiUnitTestSetup,
    BpmpScmiUnitTestTeardown,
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
