/** @file

  Host-based unit tests for PscFwLib.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/HobStubLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/PscFwLib.h>
#include <Library/TegraPlatformInfoLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/PscFwProtocol.h>
#include <Protocol/PscMailbox.h>

#define UNIT_TEST_NAME                           "PscFwLib Unit Tests"
#define UNIT_TEST_VERSION                        "1.0"
#define TEST_PSC_FW_MEASUREMENTS_PER_SOCKET_MAX  2

typedef struct {
  EFI_HOB_GUID_TYPE               Hob;
  TEGRA_PLATFORM_RESOURCE_INFO    Info;
} TEST_PLATFORM_RESOURCE_HOB;

typedef struct {
  PSC_FW_VERSION_INFO    Info;
  CHAR8                  String[PSC_FW_VERSION_INFO_STRING_MAX_LENGTH + 1];
} TEST_PSC_FW_VERSION_INFO;

typedef union {
  UINT32    Align;
  UINT8     Bytes[
                  OFFSET_OF (PSC_FW_TPM_COMMIT_LOG, Measurements) +
                  (TEST_PSC_FW_MEASUREMENTS_PER_SOCKET_MAX *
                   sizeof (PSC_FW_MEASUREMENT_SHA384))
  ];
} TEST_PSC_FW_MEASUREMENT_LOG;

STATIC TEGRA_PLATFORM_TYPE          mPlatform;
STATIC NVIDIA_PSC_FW_PROTOCOL       mMockPscFwProtocol;
STATIC TEST_PSC_FW_VERSION_INFO     mNvVersionInfo;
STATIC TEST_PSC_FW_VERSION_INFO     mOemVersionInfo;
STATIC UINTN                        mBootCompleteCount;
STATIC UINTN                        mGetActiveFwVersionCount;
STATIC UINTN                        mFirmwareVersionPcdSetCount;
STATIC UINTN                        mFirmwareVersionPcdSize;
STATIC UINT32                       mLastFwComponentId;
STATIC RETURN_STATUS                mFirmwareVersionPcdSetStatus;
STATIC CHAR16                       mFirmwareVersionPcd[256];
STATIC UINTN                        mGetMeasurementDataCount;
STATIC UINT32                       mLastMeasurementSocket;
STATIC EFI_STATUS                   mMeasurementReturnStatus;
STATIC EFI_STATUS                   mMeasurementSocketStatus[PSC_FW_MAX_MEASUREMENT_SOCKETS];
STATIC BOOLEAN                      mUseMeasurementLogResponse;
STATIC TEST_PLATFORM_RESOURCE_HOB   mPlatformResourceHob;
STATIC TEST_PSC_FW_MEASUREMENT_LOG  mMeasurementLog[PSC_FW_MAX_MEASUREMENT_SOCKETS];
STATIC UINTN                        mMeasurementLogSize[PSC_FW_MAX_MEASUREMENT_SOCKETS];
STATIC UINTN                        mMeasurementReplyLength;

RETURN_STATUS
_PCD_SET_MODE_PTR_S_PcdFirmwareVersionString (
  IN OUT UINTN  *SizeOfBuffer,
  IN     VOID   *Buffer
  )
{
  mFirmwareVersionPcdSetCount++;

  if ((SizeOfBuffer == NULL) || (Buffer == NULL)) {
    return RETURN_INVALID_PARAMETER;
  }

  if (*SizeOfBuffer > sizeof (mFirmwareVersionPcd)) {
    return RETURN_INVALID_PARAMETER;
  }

  mFirmwareVersionPcdSize = *SizeOfBuffer;
  CopyMem (mFirmwareVersionPcd, Buffer, *SizeOfBuffer);

  return mFirmwareVersionPcdSetStatus;
}

#undef STATIC
#define STATIC
#include "../PscFwLib.c"
#undef STATIC
#define STATIC  static

TEGRA_PLATFORM_TYPE
TegraGetPlatform (
  VOID
  )
{
  return mPlatform;
}

STATIC
VOID
SetVersionInfo (
  OUT TEST_PSC_FW_VERSION_INFO  *VersionInfo,
  IN  UINT32                    Stamp,
  IN  CONST CHAR8               *VersionString
  )
{
  UINTN  VersionStringLength;

  ZeroMem (VersionInfo, sizeof (*VersionInfo));

  VersionStringLength                         = AsciiStrLen (VersionString);
  VersionInfo->Info.ActiveComparisonStamp     = Stamp;
  VersionInfo->Info.ActiveVersionStringLength = (UINT32)VersionStringLength;
  CopyMem (
    VersionInfo->Info.ActiveVersionString,
    VersionString,
    VersionStringLength
    );
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mPlatform                    = TEGRA_PLATFORM_SILICON;
  mPscFwLibInitialized         = FALSE;
  mPscFwProtocol               = NULL;
  mBootCompleteCount           = 0;
  mGetActiveFwVersionCount     = 0;
  mFirmwareVersionPcdSetCount  = 0;
  mFirmwareVersionPcdSize      = 0;
  mLastFwComponentId           = MAX_UINT32;
  mFirmwareVersionPcdSetStatus = RETURN_SUCCESS;
  mGetMeasurementDataCount     = 0;
  mLastMeasurementSocket       = MAX_UINT32;
  mMeasurementReturnStatus     = EFI_SUCCESS;
  mUseMeasurementLogResponse   = FALSE;
  mMeasurementReplyLength      = 4;

  ZeroMem (&mMockPscFwProtocol, sizeof (mMockPscFwProtocol));
  ZeroMem (&mPlatformResourceHob, sizeof (mPlatformResourceHob));
  ZeroMem (mMeasurementLog, sizeof (mMeasurementLog));
  ZeroMem (mMeasurementLogSize, sizeof (mMeasurementLogSize));
  SetMem (mMeasurementSocketStatus, sizeof (mMeasurementSocketStatus), 0);
  ZeroMem (mFirmwareVersionPcd, sizeof (mFirmwareVersionPcd));
  SetVersionInfo (&mNvVersionInfo, 0x11223344, "1.2.3");
  SetVersionInfo (&mOemVersionInfo, 0x55667788, "4.5.6");
}

STATIC
VOID
SetPlatformResourceHob (
  IN UINT32  SocketMask
  )
{
  ZeroMem (&mPlatformResourceHob, sizeof (mPlatformResourceHob));
  mPlatformResourceHob.Hob.Header.HobType   = EFI_HOB_TYPE_GUID_EXTENSION;
  mPlatformResourceHob.Hob.Header.HobLength = sizeof (mPlatformResourceHob);
  mPlatformResourceHob.Hob.Name             = gNVIDIAPlatformResourceDataGuid;
  mPlatformResourceHob.Info.SocketMask      = SocketMask;
}

STATIC
VOID
SetMeasurementLog (
  IN UINT32  Socket,
  IN UINT32  NumMeasurements,
  IN UINT8   Pattern
  )
{
  PSC_FW_TPM_COMMIT_LOG  *CommitLog;
  UINT32                 Index;

  assert_true (Socket < PSC_FW_MAX_MEASUREMENT_SOCKETS);
  assert_true (NumMeasurements <= TEST_PSC_FW_MEASUREMENTS_PER_SOCKET_MAX);

  CommitLog                  = (PSC_FW_TPM_COMMIT_LOG *)mMeasurementLog[Socket].Bytes;
  CommitLog->NumMeasurements = NumMeasurements;
  for (Index = 0; Index < NumMeasurements; Index++) {
    SetMem (
      &CommitLog->Measurements[Index],
      sizeof (CommitLog->Measurements[Index]),
      Pattern + Index
      );
  }

  mMeasurementLogSize[Socket] =
    OFFSET_OF (PSC_FW_TPM_COMMIT_LOG, Measurements) +
    ((UINTN)NumMeasurements * sizeof (CommitLog->Measurements[0]));
}

STATIC
EFI_STATUS
EFIAPI
MockBootComplete (
  IN NVIDIA_PSC_FW_PROTOCOL  *This
  )
{
  mBootCompleteCount++;
  assert_ptr_equal (This, &mMockPscFwProtocol);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockGetActiveFwVersion (
  IN  NVIDIA_PSC_FW_PROTOCOL  *This,
  IN  UINT32                  FwComponentId,
  OUT PSC_FW_VERSION_INFO     *VersionInfo
  )
{
  TEST_PSC_FW_VERSION_INFO  *SourceInfo;

  mGetActiveFwVersionCount++;
  mLastFwComponentId = FwComponentId;

  assert_ptr_equal (This, &mMockPscFwProtocol);
  assert_non_null (VersionInfo);

  if (FwComponentId == PSC_NV_FW_COMPONENT_ID) {
    SourceInfo = &mNvVersionInfo;
  } else {
    assert_int_equal (FwComponentId, PSC_OEM_FW_COMPONENT_ID);
    SourceInfo = &mOemVersionInfo;
  }

  CopyMem (VersionInfo, &SourceInfo->Info, sizeof (PSC_FW_VERSION_INFO));

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockGetMeasurementData (
  IN      NVIDIA_PSC_FW_PROTOCOL  *This,
  IN      UINT32                  Socket,
  OUT     UINT8                   *MeasurementData,
  IN OUT  UINTN                   *Length
  )
{
  mGetMeasurementDataCount++;
  mLastMeasurementSocket = Socket;

  assert_ptr_equal (This, &mMockPscFwProtocol);
  assert_non_null (MeasurementData);
  assert_non_null (Length);
  assert_int_equal (*Length, PSC_FW_MEASUREMENT_DATA_MAX);

  if (mUseMeasurementLogResponse) {
    assert_true (Socket < PSC_FW_MAX_MEASUREMENT_SOCKETS);
    if (EFI_ERROR (mMeasurementSocketStatus[Socket])) {
      return mMeasurementSocketStatus[Socket];
    }

    assert_true (mMeasurementLogSize[Socket] <= *Length);
    CopyMem (MeasurementData, mMeasurementLog[Socket].Bytes, mMeasurementLogSize[Socket]);
    *Length = mMeasurementLogSize[Socket];

    return EFI_SUCCESS;
  }

  if (EFI_ERROR (mMeasurementReturnStatus)) {
    return mMeasurementReturnStatus;
  }

  assert_true (mMeasurementReplyLength <= *Length);
  SetMem (MeasurementData, mMeasurementReplyLength, 0xA5);
  *Length = mMeasurementReplyLength;

  return EFI_SUCCESS;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
PscFwLibUnitTestPrerequisite (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  mMockPscFwProtocol.BootComplete       = MockBootComplete;
  mMockPscFwProtocol.GetActiveFwVersion = MockGetActiveFwVersion;
  mMockPscFwProtocol.GetMeasurementData = MockGetMeasurementData;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
PscFwLibUnitTestCleanup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendBootCompleteSkipsVdk (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPlatform = TEGRA_PLATFORM_VDK;

  UT_ASSERT_EQUAL (PscFwSendBootComplete (), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mBootCompleteCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendBootCompleteUsesLocatedProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (PscFwSendBootComplete ());
  UT_ASSERT_EQUAL (mBootCompleteCount, 1);

  UT_ASSERT_NOT_EFI_ERROR (PscFwSendBootComplete ());
  UT_ASSERT_EQUAL (mBootCompleteCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetVersionReturnsOemStampAndString (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT32      Version;
  CHAR16      *VersionString;

  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );

  Version       = 0;
  VersionString = NULL;
  Status        = PscFwGetVersion (&Version, &VersionString);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (Version, mOemVersionInfo.Info.ActiveComparisonStamp);
  UT_ASSERT_NOT_NULL (VersionString);
  UT_ASSERT_EQUAL (
    StrCmp (VersionString, L"NV_SBIOS: 1.2.3, OEM_SBIOS: 4.5.6"),
    0
    );
  UT_ASSERT_EQUAL (mGetActiveFwVersionCount, 2);
  UT_ASSERT_EQUAL (mLastFwComponentId, PSC_OEM_FW_COMPONENT_ID);

  FreePool (VersionString);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetVersionRejectsBothZeroVersions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32  Version;
  CHAR16  *VersionString;

  SetVersionInfo (&mNvVersionInfo, 0x11223344, "00.1");
  SetVersionInfo (&mOemVersionInfo, 0x55667788, "00.2");
  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );

  Version       = 0;
  VersionString = NULL;

  UT_ASSERT_EQUAL (
    PscFwGetVersion (&Version, &VersionString),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (Version, 0);
  UT_ASSERT_EQUAL (VersionString, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetVersionRejectsLongVersion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN   Index;
  UINT32  Version;
  CHAR16  *VersionString;

  ZeroMem (&mNvVersionInfo, sizeof (mNvVersionInfo));
  mNvVersionInfo.Info.ActiveComparisonStamp     = 0x11223344;
  mNvVersionInfo.Info.ActiveVersionStringLength =
    PSC_FW_VERSION_INFO_STRING_MAX_LENGTH + 1;
  for (Index = 0; Index < mNvVersionInfo.Info.ActiveVersionStringLength; Index++) {
    mNvVersionInfo.Info.ActiveVersionString[Index] = 'A';
  }

  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );

  Version       = 0;
  VersionString = NULL;

  UT_ASSERT_EQUAL (
    PscFwGetVersion (&Version, &VersionString),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (Version, 0);
  UT_ASSERT_EQUAL (VersionString, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetAndSetVersionInfoSetsFirmwareVersionPcd (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );

  Status = PscFwMmGetAndSetVersionInfo ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mGetActiveFwVersionCount, 2);
  UT_ASSERT_EQUAL (mFirmwareVersionPcdSetCount, 1);
  UT_ASSERT_EQUAL (
    StrCmp (mFirmwareVersionPcd, L"NV_SBIOS: 1.2.3, OEM_SBIOS: 4.5.6"),
    0
    );
  UT_ASSERT_EQUAL (
    mFirmwareVersionPcdSize,
    StrSize (L"NV_SBIOS: 1.2.3, OEM_SBIOS: 4.5.6")
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementDataRejectsNullPointers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  *MeasurementData;
  UINTN  MeasurementSize;

  MeasurementData = (UINT8 *)(UINTN)0xDEADBEEF;
  MeasurementSize = 99;
  UT_ASSERT_EQUAL (
    PscFwGetMeasurementData (0, NULL, &MeasurementSize),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (MeasurementSize, (UINTN)99);

  MeasurementData = NULL;
  MeasurementSize = 99;
  UT_ASSERT_EQUAL (
    PscFwGetMeasurementData (0, &MeasurementData, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (MeasurementData, (UINT8 *)NULL);
  UT_ASSERT_EQUAL (MeasurementSize, (UINTN)99);
  UT_ASSERT_EQUAL (mGetMeasurementDataCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementDataSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       *MeasurementData;
  UINTN       MeasurementSize;
  UINT32      Socket;

  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );

  Socket                  = 2;
  MeasurementData         = NULL;
  MeasurementSize         = 0;
  mMeasurementReplyLength = 7;
  Status                  = PscFwGetMeasurementData (Socket, &MeasurementData, &MeasurementSize);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_NOT_NULL (MeasurementData);
  UT_ASSERT_EQUAL (MeasurementSize, mMeasurementReplyLength);
  UT_ASSERT_EQUAL (mGetMeasurementDataCount, 1);
  UT_ASSERT_EQUAL (mLastMeasurementSocket, Socket);
  UT_ASSERT_MEM_EQUAL (MeasurementData, "\xA5\xA5\xA5\xA5\xA5\xA5\xA5", 7);

  FreePool (MeasurementData);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementDataClearsOutputsOnProtocolError (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       *MeasurementData;
  UINTN       MeasurementSize;

  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );

  mMeasurementReturnStatus = EFI_DEVICE_ERROR;
  MeasurementData          = NULL;
  MeasurementSize          = 0;
  Status                   = PscFwGetMeasurementData (0, &MeasurementData, &MeasurementSize);

  UT_ASSERT_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (MeasurementData, (UINT8 *)NULL);
  UT_ASSERT_EQUAL (MeasurementSize, (UINTN)0);
  UT_ASSERT_EQUAL (mGetMeasurementDataCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementDataLocateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       *MeasurementData;
  UINTN       MeasurementSize;

  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_NOT_FOUND
    );

  MeasurementData = NULL;
  MeasurementSize = 0;
  Status          = PscFwGetMeasurementData (0, &MeasurementData, &MeasurementSize);

  UT_ASSERT_EQUAL (Status, EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (MeasurementData, (UINT8 *)NULL);
  UT_ASSERT_EQUAL (MeasurementSize, (UINTN)0);
  UT_ASSERT_EQUAL (mGetMeasurementDataCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementListAggregatesPresentSockets (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                 Status;
  UINT32                     NumMeasurements;
  PSC_FW_MEASUREMENT_SHA384  *Measurements;
  PSC_FW_TPM_COMMIT_LOG      *Socket0Log;
  PSC_FW_TPM_COMMIT_LOG      *Socket1Log;

  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );
  SetPlatformResourceHob (BIT0 | BIT1);
  MockGetFirstGuidHob (
    &gNVIDIAPlatformResourceDataGuid,
    &mPlatformResourceHob.Hob
    );

  mUseMeasurementLogResponse = TRUE;
  SetMeasurementLog (0, 1, 0x10);
  SetMeasurementLog (1, 2, 0x20);

  NumMeasurements = 0;
  Measurements    = NULL;
  Status          = PscFwGetMeasurementList (&NumMeasurements, &Measurements);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (NumMeasurements, 3);
  UT_ASSERT_NOT_NULL (Measurements);
  UT_ASSERT_EQUAL (mGetMeasurementDataCount, 2);
  UT_ASSERT_EQUAL (mLastMeasurementSocket, 1);

  Socket0Log = (PSC_FW_TPM_COMMIT_LOG *)mMeasurementLog[0].Bytes;
  Socket1Log = (PSC_FW_TPM_COMMIT_LOG *)mMeasurementLog[1].Bytes;
  UT_ASSERT_MEM_EQUAL (&Measurements[0], &Socket0Log->Measurements[0], sizeof (Measurements[0]));
  UT_ASSERT_MEM_EQUAL (&Measurements[1], &Socket1Log->Measurements[0], sizeof (Measurements[1]));
  UT_ASSERT_MEM_EQUAL (&Measurements[2], &Socket1Log->Measurements[1], sizeof (Measurements[2]));

  FreePool (Measurements);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementListReturnsNotFoundForEmptyPrimarySocket (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                 Status;
  UINT32                     NumMeasurements;
  PSC_FW_MEASUREMENT_SHA384  *Measurements;

  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );
  SetPlatformResourceHob (BIT0);
  MockGetFirstGuidHob (
    &gNVIDIAPlatformResourceDataGuid,
    &mPlatformResourceHob.Hob
    );

  mUseMeasurementLogResponse = TRUE;
  SetMeasurementLog (0, 0, 0);

  NumMeasurements = MAX_UINT32;
  Measurements    = (PSC_FW_MEASUREMENT_SHA384 *)(UINTN)1;
  Status          = PscFwGetMeasurementList (&NumMeasurements, &Measurements);

  UT_ASSERT_EQUAL (Status, EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (NumMeasurements, 0);
  UT_ASSERT_EQUAL (Measurements, NULL);
  UT_ASSERT_EQUAL (mGetMeasurementDataCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementListFailsClosedOnSecondSocketError (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                 Status;
  UINT32                     NumMeasurements;
  PSC_FW_MEASUREMENT_SHA384  *Measurements;

  MockUefiLocateProtocol (
    &gNVIDIAPscFwProtocolGuid,
    &mMockPscFwProtocol,
    EFI_SUCCESS
    );
  SetPlatformResourceHob (BIT0 | BIT1);
  MockGetFirstGuidHob (
    &gNVIDIAPlatformResourceDataGuid,
    &mPlatformResourceHob.Hob
    );

  mUseMeasurementLogResponse  = TRUE;
  mMeasurementSocketStatus[1] = EFI_DEVICE_ERROR;
  SetMeasurementLog (0, 1, 0x10);

  NumMeasurements = 0;
  Measurements    = NULL;
  Status          = PscFwGetMeasurementList (&NumMeasurements, &Measurements);

  UT_ASSERT_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (NumMeasurements, 0);
  UT_ASSERT_EQUAL (Measurements, NULL);
  UT_ASSERT_EQUAL (mGetMeasurementDataCount, 2);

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
             "PSC FW library",
             "PscFwLib",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Skip boot complete on VDK",
    "SkipVdk",
    TestSendBootCompleteSkipsVdk,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Send boot complete through located protocol",
    "BootCompleteProtocol",
    TestSendBootCompleteUsesLocatedProtocol,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Return OEM stamp and formatted version string",
    "GetVersionSuccess",
    TestGetVersionReturnsOemStampAndString,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject NV and OEM versions starting with 00.",
    "GetVersionZeroVersions",
    TestGetVersionRejectsBothZeroVersions,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject overlong version strings",
    "GetVersionLongString",
    TestGetVersionRejectsLongVersion,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Set firmware version PCD",
    "GetAndSetVersion",
    TestGetAndSetVersionInfoSetsFirmwareVersionPcd,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject NULL measurement out-parameters",
    "GetMeasurementNullArgs",
    TestGetMeasurementDataRejectsNullPointers,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Return measurement bytes via protocol",
    "GetMeasurementSuccess",
    TestGetMeasurementDataSuccess,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Clear outputs when GetMeasurementData fails",
    "GetMeasurementProtocolError",
    TestGetMeasurementDataClearsOutputsOnProtocolError,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Propagate protocol locate failure",
    "GetMeasurementLocateFailure",
    TestGetMeasurementDataLocateFailure,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Aggregate measurement entries from present sockets",
    "GetMeasurementListPresentSockets",
    TestGetMeasurementListAggregatesPresentSockets,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Return not found for an empty primary-socket measurement log",
    "GetMeasurementListEmptyPrimarySocket",
    TestGetMeasurementListReturnsNotFoundForEmptyPrimarySocket,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Fail closed on secondary socket measurement error",
    "GetMeasurementListSecondSocketError",
    TestGetMeasurementListFailsClosedOnSecondSocketError,
    PscFwLibUnitTestPrerequisite,
    PscFwLibUnitTestCleanup,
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
