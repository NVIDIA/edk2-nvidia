/** @file

  Host-based unit tests for PscFwMmDxe.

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
#include <Library/BaseMemoryLib.h>
#include <Library/BaseLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/PscMailbox.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/MmCommunication2.h>
#include <Protocol/PscFwProtocol.h>

#include "../PscFwMmComm.h"

#define UNIT_TEST_NAME     "PscFwMmDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

typedef struct {
  PSC_FW_VERSION_INFO    Info;
  CHAR8                  String[PSC_FW_VERSION_INFO_STRING_MAX_LENGTH];
} TEST_PSC_FW_VERSION_INFO;

#define TEST_PSC_FW_PRIVATE_SIGNATURE  SIGNATURE_32 ('P','S','C','F')

typedef struct {
  UINT32                    Signature;
  NVIDIA_PSC_FW_PROTOCOL    Protocol;
} TEST_PSC_FW_PRIVATE;

STATIC EFI_MM_COMMUNICATION2_PROTOCOL  mMmCommProtocol;
STATIC TEGRA_PLATFORM_TYPE             mPlatform;
STATIC TEST_PSC_FW_VERSION_INFO        mResponseVersionInfo;
STATIC EFI_STATUS                      mCommunicateStatus;
STATIC EFI_STATUS                      mMmReturnStatus;
STATIC UINTN                           mCommunicateCount;
STATIC UINTN                           mLastCommSize;
STATIC UINTN                           mLastFunction;
STATIC UINT32                          mLastFwComponentId;
STATIC UINTN                           mLastCopyOffset;
STATIC UINTN                           mLastCopyLength;
STATIC UINT8                           mLastCopyData[32];
STATIC UINTN                           mSetVersionInfoCount;
STATIC EFI_STATUS                      mSetVersionInfoStatus;
STATIC BOOLEAN                         mMockInitializeVersionMismatch;
STATIC BOOLEAN                         mMockInitializeFullMismatchLog;
STATIC UINT32                          mLastMeasurementSocket;
STATIC UINTN                           mLastMeasurementMaxLength;
STATIC UINTN                           mResponseMeasurementLength;
STATIC UINT8                           mResponseMeasurementData[64];
STATIC BOOLEAN                         mMockMeasurementLengthExceedsMax;
STATIC BOOLEAN                         mAtRuntime;

EFI_STATUS
EFIAPI
PscFwMmDxeInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  );

TEGRA_PLATFORM_TYPE
TegraGetPlatform (
  VOID
  )
{
  return mPlatform;
}

BOOLEAN
EFIAPI
EfiAtRuntime (
  VOID
  )
{
  return mAtRuntime;
}

EFI_STATUS
EFIAPI
PscFwMmGetAndSetVersionInfo (
  VOID
  )
{
  mSetVersionInfoCount++;

  return mSetVersionInfoStatus;
}

STATIC
VOID
SetVersionInfo (
  IN UINT32       Stamp,
  IN CONST CHAR8  *VersionString
  )
{
  UINTN  VersionStringLength;

  ZeroMem (&mResponseVersionInfo, sizeof (mResponseVersionInfo));

  VersionStringLength                                 = AsciiStrLen (VersionString);
  mResponseVersionInfo.Info.ActiveComparisonStamp     = Stamp;
  mResponseVersionInfo.Info.ActiveVersionStringLength =
    (UINT32)VersionStringLength;
  CopyMem (
    mResponseVersionInfo.Info.ActiveVersionString,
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
  if (mPscFwMmCommBuffer != NULL) {
    FreePool (mPscFwMmCommBuffer);
  }

  MemoryAllocationStubLibInit ();

  ZeroMem (&mMmCommProtocol, sizeof (mMmCommProtocol));
  ZeroMem (mLastCopyData, sizeof (mLastCopyData));

  mMmCommProtocol.Communicate      = NULL;
  mPlatform                        = TEGRA_PLATFORM_SILICON;
  mCommunicateStatus               = EFI_SUCCESS;
  mMmReturnStatus                  = EFI_SUCCESS;
  mCommunicateCount                = 0;
  mLastCommSize                    = 0;
  mLastFunction                    = MAX_UINTN;
  mLastFwComponentId               = MAX_UINT32;
  mLastCopyOffset                  = MAX_UINTN;
  mLastCopyLength                  = 0;
  mSetVersionInfoCount             = 0;
  mSetVersionInfoStatus            = EFI_SUCCESS;
  mMockInitializeVersionMismatch   = FALSE;
  mMockInitializeFullMismatchLog   = FALSE;
  mLastMeasurementSocket           = MAX_UINT32;
  mLastMeasurementMaxLength        = 0;
  mResponseMeasurementLength       = 0;
  mMockMeasurementLengthExceedsMax = FALSE;
  mAtRuntime                       = FALSE;
  ZeroMem (mResponseMeasurementData, sizeof (mResponseMeasurementData));
  mPscFwMmCommProtocol       = &mMmCommProtocol;
  mPscFwMmCommBuffer         = NULL;
  mPscFwMmCommBufferPhysical = NULL;

  SetVersionInfo (0x12345678, "8.9.10");
}

STATIC
EFI_STATUS
EFIAPI
MockMmCommunicate (
  IN CONST EFI_MM_COMMUNICATION2_PROTOCOL  *This,
  IN OUT VOID                              *CommBufferPhysical,
  IN OUT VOID                              *CommBufferVirtual,
  IN OUT UINTN                             *CommSize OPTIONAL
  )
{
  EFI_MM_COMMUNICATE_HEADER          *MmCommHeader;
  PSC_FW_COMM_HEADER                 *PscCommHeader;
  PSC_FW_COMM_GET_ACTIVE_FW_VERSION  *GetVersionPayload;
  PSC_FW_COMM_COPY_TO_CARVEOUT       *CopyPayload;
  PSC_FW_COMM_GET_MEASUREMENT_DATA   *MeasPayload;

  mCommunicateCount++;
  mLastCommSize = *CommSize;

  assert_ptr_equal (This, &mMmCommProtocol);
  assert_ptr_equal (CommBufferPhysical, mPscFwMmCommBufferPhysical);
  assert_ptr_equal (CommBufferVirtual, mPscFwMmCommBuffer);

  if (EFI_ERROR (mCommunicateStatus)) {
    return mCommunicateStatus;
  }

  MmCommHeader  = (EFI_MM_COMMUNICATE_HEADER *)CommBufferVirtual;
  PscCommHeader = (PSC_FW_COMM_HEADER *)MmCommHeader->Data;
  mLastFunction = PscCommHeader->Function;

  assert_true (CompareGuid (&MmCommHeader->HeaderGuid, &gNVIDIAPscFwProtocolGuid));

  switch (PscCommHeader->Function) {
    case PSC_FW_COMM_FUNCTION_INITIALIZE:
    {
      PSC_FW_COMM_INITIALIZE  *InitPayload;
      UINTN                   MinSize;

      MinSize = OFFSET_OF (EFI_MM_COMMUNICATE_HEADER, Data) + PSC_FW_COMM_HEADER_SIZE + sizeof (PSC_FW_COMM_INITIALIZE);
      assert_true (*CommSize >= MinSize);
      InitPayload                  = (PSC_FW_COMM_INITIALIZE *)PscCommHeader->Data;
      InitPayload->VersionMismatch = mMockInitializeVersionMismatch;
      if (mMockInitializeVersionMismatch) {
        if (mMockInitializeFullMismatchLog) {
          SetMem (InitPayload->VersionMismatchLog, sizeof (InitPayload->VersionMismatchLog), 0xA7);
        } else {
          AsciiStrCpyS (InitPayload->VersionMismatchLog, sizeof (InitPayload->VersionMismatchLog), "mocklog");
        }
      } else {
        ZeroMem (InitPayload->VersionMismatchLog, sizeof (InitPayload->VersionMismatchLog));
      }

      break;
    }

    case PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION:
      GetVersionPayload  = (PSC_FW_COMM_GET_ACTIVE_FW_VERSION *)PscCommHeader->Data;
      mLastFwComponentId = GetVersionPayload->FwComponentId;
      CopyMem (
        &GetVersionPayload->VersionInfo,
        &mResponseVersionInfo.Info,
        sizeof (PSC_FW_VERSION_INFO)
        );
      break;

    case PSC_FW_COMM_FUNCTION_COPY_TO_CARVEOUT:
      CopyPayload     = (PSC_FW_COMM_COPY_TO_CARVEOUT *)PscCommHeader->Data;
      mLastCopyOffset = CopyPayload->Offset;
      mLastCopyLength = CopyPayload->Length;
      assert_true (CopyPayload->Length <= sizeof (mLastCopyData));
      CopyMem (mLastCopyData, CopyPayload->Data, CopyPayload->Length);
      break;

    case PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA:
      MeasPayload = (PSC_FW_COMM_GET_MEASUREMENT_DATA *)PscCommHeader->Data;
      assert_true (
        *CommSize >= OFFSET_OF (EFI_MM_COMMUNICATE_HEADER, Data) + PSC_FW_COMM_HEADER_SIZE +
        OFFSET_OF (PSC_FW_COMM_GET_MEASUREMENT_DATA, MeasurementData) + MeasPayload->MaxLength
        );
      mLastMeasurementSocket    = MeasPayload->Socket;
      mLastMeasurementMaxLength = MeasPayload->MaxLength;
      if (mMockMeasurementLengthExceedsMax) {
        MeasPayload->Length = MeasPayload->MaxLength + 1;
      } else {
        MeasPayload->Length = mResponseMeasurementLength;
        assert_true (MeasPayload->Length <= sizeof (mResponseMeasurementData));
        assert_true (MeasPayload->Length <= MeasPayload->MaxLength);
        CopyMem (
          MeasPayload->MeasurementData,
          mResponseMeasurementData,
          MeasPayload->Length
          );
      }

      break;

    default:
      break;
  }

  PscCommHeader->ReturnStatus = mMmReturnStatus;

  return EFI_SUCCESS;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
PscFwMmDxeUnitTestPrerequisite (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  mMmCommProtocol.Communicate = MockMmCommunicate;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
PscFwMmDxeUnitTestCleanup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (mPscFwMmCommBuffer != NULL) {
    FreePool (mPscFwMmCommBuffer);
    mPscFwMmCommBuffer         = NULL;
    mPscFwMmCommBufferPhysical = NULL;
  }

  UefiBootServicesTableDeinit ();
  MemoryAllocationStubLibInit ();
}

STATIC
VOID
AllocateCommBuffer (
  VOID
  )
{
  mPscFwMmCommBuffer = AllocateZeroPool (PSC_FW_COMM_BUFFER_SIZE);
  assert_non_null (mPscFwMmCommBuffer);
  mPscFwMmCommBufferPhysical = mPscFwMmCommBuffer;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendInitializeUsesInitializeFunction (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  BOOLEAN      VersionMismatch;
  CHAR8        Log[PSC_FW_VERSION_MISMATCH_LOG_SIZE];
  CONST UINTN  ExpectedCommSize = OFFSET_OF (EFI_MM_COMMUNICATE_HEADER, Data) + PSC_FW_COMM_HEADER_SIZE + sizeof (PSC_FW_COMM_INITIALIZE);

  AllocateCommBuffer ();

  UT_ASSERT_EQUAL (PscFwMmSendInitialize (NULL, Log, sizeof (Log) - 1), EFI_INVALID_PARAMETER);

  VersionMismatch = TRUE;
  ZeroMem (Log, sizeof (Log));
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmSendInitialize (&VersionMismatch, Log, sizeof (Log)));
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_INITIALIZE);
  UT_ASSERT_EQUAL (mLastCommSize, ExpectedCommSize);
  UT_ASSERT_EQUAL (VersionMismatch, FALSE);
  UT_ASSERT_EQUAL (Log[0], '\0');

  mMockInitializeVersionMismatch = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmSendInitialize (&VersionMismatch, Log, sizeof (Log)));
  UT_ASSERT_EQUAL (mCommunicateCount, 2);
  UT_ASSERT_EQUAL (VersionMismatch, TRUE);
  UT_ASSERT_EQUAL (0, AsciiStrCmp (Log, "mocklog"));

  return UNIT_TEST_PASSED;
}

/**
  INITIALIZE reply layout: VersionMismatchLog must be PSC_FW_VERSION_MISMATCH_LOG_SIZE
  bytes; struct size must cover the log array with no truncation.
**/
STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializePayloadLayoutAndLogSize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_EQUAL ((UINTN)PSC_FW_VERSION_MISMATCH_LOG_SIZE, (UINTN)sizeof (((PSC_FW_COMM_INITIALIZE *)0)->VersionMismatchLog));
  UT_ASSERT_TRUE (
    (UINTN)sizeof (PSC_FW_COMM_INITIALIZE) >=
    OFFSET_OF (PSC_FW_COMM_INITIALIZE, VersionMismatchLog) + PSC_FW_VERSION_MISMATCH_LOG_SIZE
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendInitializeOptionalOutputsNull (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  AllocateCommBuffer ();

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmSendInitialize (NULL, NULL, 0));
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_INITIALIZE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendInitializeRejectsLogBufferOneByteShort (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CHAR8  Log[PSC_FW_VERSION_MISMATCH_LOG_SIZE];

  AllocateCommBuffer ();

  UT_ASSERT_EQUAL (
    PscFwMmSendInitialize (NULL, Log, PSC_FW_VERSION_MISMATCH_LOG_SIZE - 1),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendInitializeCopiesFullMismatchLog (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CHAR8  Log[PSC_FW_VERSION_MISMATCH_LOG_SIZE + 8];
  UINTN  Idx;

  AllocateCommBuffer ();

  mMockInitializeVersionMismatch = TRUE;
  mMockInitializeFullMismatchLog = TRUE;
  ZeroMem (Log, sizeof (Log));
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmSendInitialize (NULL, Log, PSC_FW_VERSION_MISMATCH_LOG_SIZE));
  for (Idx = 0; Idx < PSC_FW_VERSION_MISMATCH_LOG_SIZE; Idx++) {
    UT_ASSERT_EQUAL ((UINT8)Log[Idx], 0xA7);
  }

  UT_ASSERT_EQUAL (Log[PSC_FW_VERSION_MISMATCH_LOG_SIZE], (CHAR8)0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeInitializeCrossSocketMismatchStillInstallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_PSC_FW_PROTOCOL  *InstalledProtocol;

  InstalledProtocol              = NULL;
  mMockInitializeVersionMismatch = TRUE;
  mMockInitializeFullMismatchLog = FALSE;

  //
  // Host PscFwMmDxeUnitTestsHost uses PcdHaltOnCrossSocketFwVersionMismatch=FALSE
  // (FixedAtBuild): DXE must continue past mismatch logging and install the protocol.
  //
  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    &mMmCommProtocol,
    EFI_SUCCESS
    );
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAPscFwProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmDxeInitialize (NULL, NULL));
  UT_ASSERT_NOT_NULL (InstalledProtocol);
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_INITIALIZE);
  UT_ASSERT_EQUAL (mSetVersionInfoCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendGetMeasurementDataSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  OutBuf[48];
  UINTN  Len;

  AllocateCommBuffer ();

  mResponseMeasurementLength = 11;
  SetMem (mResponseMeasurementData, mResponseMeasurementLength, 0x3C);
  ZeroMem (OutBuf, sizeof (OutBuf));
  Len = sizeof (OutBuf);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmSendGetMeasurementData (2, OutBuf, &Len));
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA);
  UT_ASSERT_EQUAL (mLastMeasurementSocket, 2);
  UT_ASSERT_EQUAL (mLastMeasurementMaxLength, sizeof (OutBuf));
  UT_ASSERT_EQUAL (Len, mResponseMeasurementLength);
  UT_ASSERT_MEM_EQUAL (OutBuf, mResponseMeasurementData, mResponseMeasurementLength);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendGetMeasurementDataBadReplyLength (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  OutBuf[32];
  UINTN  Len;

  AllocateCommBuffer ();

  mMockMeasurementLengthExceedsMax = TRUE;
  mResponseMeasurementLength       = 4;
  SetMem (mResponseMeasurementData, sizeof (mResponseMeasurementData), 0);
  ZeroMem (OutBuf, sizeof (OutBuf));
  Len = sizeof (OutBuf);
  UT_ASSERT_EQUAL (PscFwMmSendGetMeasurementData (0, OutBuf, &Len), EFI_BAD_BUFFER_SIZE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendGetMeasurementDataInvalidArgs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  OutBuf[8];
  UINTN  Len;

  AllocateCommBuffer ();

  Len = sizeof (OutBuf);
  UT_ASSERT_EQUAL (PscFwMmSendGetMeasurementData (0, NULL, &Len), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (PscFwMmSendGetMeasurementData (0, OutBuf, NULL), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (mCommunicateCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendGetMeasurementDataRejectsCallerLengthAboveMax (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  OutBuf[8];
  UINTN  Len;

  AllocateCommBuffer ();

  Len = PSC_FW_MEASUREMENT_DATA_MAX + 1;
  UT_ASSERT_EQUAL (PscFwMmSendGetMeasurementData (0, OutBuf, &Len), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (mCommunicateCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestProtocolGetMeasurementDataRejectsInvalidInstance (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_PSC_FW_PROTOCOL  *InstalledProtocol;
  TEST_PSC_FW_PRIVATE     FakePrivate;
  UINT8                   OutBuf[8];
  UINTN                   Len;

  InstalledProtocol = NULL;
  ZeroMem (&FakePrivate, sizeof (FakePrivate));
  FakePrivate.Signature = TEST_PSC_FW_PRIVATE_SIGNATURE;
  Len                   = sizeof (OutBuf);

  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    &mMmCommProtocol,
    EFI_SUCCESS
    );
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAPscFwProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmDxeInitialize (NULL, NULL));
  UT_ASSERT_NOT_NULL (InstalledProtocol);

  UT_ASSERT_EQUAL (
    InstalledProtocol->GetMeasurementData (NULL, 0, OutBuf, &Len),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    InstalledProtocol->GetMeasurementData (&FakePrivate.Protocol, 0, OutBuf, &Len),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetVersionCopiesReturnedVersion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS           Status;
  PSC_FW_VERSION_INFO  VersionInfo;

  AllocateCommBuffer ();

  ZeroMem (&VersionInfo, sizeof (VersionInfo));
  Status = PscFwMmSendGetActiveFwVersion (PSC_OEM_FW_COMPONENT_ID, &VersionInfo);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION);
  UT_ASSERT_EQUAL (mLastFwComponentId, PSC_OEM_FW_COMPONENT_ID);
  UT_ASSERT_EQUAL (
    VersionInfo.ActiveComparisonStamp,
    mResponseVersionInfo.Info.ActiveComparisonStamp
    );
  UT_ASSERT_EQUAL (
    VersionInfo.ActiveVersionStringLength,
    AsciiStrLen ("8.9.10")
    );
  UT_ASSERT_MEM_EQUAL (
    VersionInfo.ActiveVersionString,
    "8.9.10",
    AsciiStrLen ("8.9.10")
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetVersionRejectsBadArguments (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  AllocateCommBuffer ();

  UT_ASSERT_EQUAL (
    PscFwMmSendGetActiveFwVersion (PSC_OEM_FW_COMPONENT_ID, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetVersionPropagatesCommunicateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS           Status;
  PSC_FW_VERSION_INFO  VersionInfo;

  AllocateCommBuffer ();

  ZeroMem (&VersionInfo, sizeof (VersionInfo));
  mCommunicateStatus = EFI_TIMEOUT;
  Status             = PscFwMmSendGetActiveFwVersion (
                         PSC_OEM_FW_COMPONENT_ID,
                         &VersionInfo
                         );

  UT_ASSERT_EQUAL (Status, EFI_TIMEOUT);
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (VersionInfo.ActiveComparisonStamp, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCopyToCarveoutCopiesPayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Data[] = { 0xAA, 0x55, 0xCC, 0x33 };

  AllocateCommBuffer ();

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmSendCopyToCarveout (0x120, Data, sizeof (Data)));
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_COPY_TO_CARVEOUT);
  UT_ASSERT_EQUAL (mLastCopyOffset, 0x120);
  UT_ASSERT_EQUAL (mLastCopyLength, sizeof (Data));
  UT_ASSERT_MEM_EQUAL (mLastCopyData, Data, sizeof (Data));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCopyToCarveoutRejectsMissingData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  AllocateCommBuffer ();

  UT_ASSERT_EQUAL (PscFwMmSendCopyToCarveout (0, NULL, 1), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (mCommunicateCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUpdateFirmwareUsesUpdateFunction (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  AllocateCommBuffer ();

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmSendUpdateFirmware ());
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_UPDATE_FIRMWARE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBootCompleteReturnsMmFailureAtRuntime (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  AllocateCommBuffer ();

  mAtRuntime      = TRUE;
  mMmReturnStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_EQUAL (PscFwMmSendBootComplete (), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_BOOT_COMPLETE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeInitializeSkipsVdk (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPlatform = TEGRA_PLATFORM_VDK;

  UT_ASSERT_EQUAL (PscFwMmDxeInitialize (NULL, NULL), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mCommunicateCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeInitializeInstallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_PSC_FW_PROTOCOL  *InstalledProtocol;

  InstalledProtocol = NULL;
  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    &mMmCommProtocol,
    EFI_SUCCESS
    );
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAPscFwProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmDxeInitialize (NULL, NULL));
  UT_ASSERT_NOT_NULL (InstalledProtocol);
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_INITIALIZE);
  UT_ASSERT_EQUAL (mSetVersionInfoCount, 1);

  UT_ASSERT_NOT_EFI_ERROR (InstalledProtocol->BootComplete (InstalledProtocol));
  UT_ASSERT_EQUAL (mCommunicateCount, 2);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_BOOT_COMPLETE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeProtocolRejectsInvalidInstances (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_PSC_FW_PROTOCOL  *InstalledProtocol;
  TEST_PSC_FW_PRIVATE     FakePrivate;
  PSC_FW_VERSION_INFO     VersionInfo;
  UINT8                   Data;

  InstalledProtocol = NULL;
  ZeroMem (&FakePrivate, sizeof (FakePrivate));
  ZeroMem (&VersionInfo, sizeof (VersionInfo));
  FakePrivate.Signature = TEST_PSC_FW_PRIVATE_SIGNATURE;
  Data                  = 0x5A;

  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    &mMmCommProtocol,
    EFI_SUCCESS
    );
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAPscFwProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmDxeInitialize (NULL, NULL));
  UT_ASSERT_NOT_NULL (InstalledProtocol);
  UT_ASSERT_EQUAL (mCommunicateCount, 1);

  UT_ASSERT_EQUAL (InstalledProtocol->BootComplete (NULL), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (
    InstalledProtocol->BootComplete (&FakePrivate.Protocol),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_EQUAL (
    InstalledProtocol->GetActiveFwVersion (
                         NULL,
                         PSC_OEM_FW_COMPONENT_ID,
                         &VersionInfo
                         ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    InstalledProtocol->GetActiveFwVersion (
                         &FakePrivate.Protocol,
                         PSC_OEM_FW_COMPONENT_ID,
                         &VersionInfo
                         ),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_EQUAL (
    InstalledProtocol->CopyToCarveout (NULL, 0, &Data, sizeof (Data)),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    InstalledProtocol->CopyToCarveout (
                         &FakePrivate.Protocol,
                         0,
                         &Data,
                         sizeof (Data)
                         ),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_EQUAL (InstalledProtocol->UpdateFirmware (NULL), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (
    InstalledProtocol->UpdateFirmware (&FakePrivate.Protocol),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeInitializePropagatesLocateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );

  UT_ASSERT_EQUAL (PscFwMmDxeInitialize (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL ((UINTN)mPscFwMmCommBuffer, (UINTN)NULL);
  UT_ASSERT_EQUAL ((UINTN)mPscFwMmCommBufferPhysical, (UINTN)NULL);
  UT_ASSERT_EQUAL (mCommunicateCount, 0);
  UT_ASSERT_EQUAL (mSetVersionInfoCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeInitializeHandlesAllocationFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    &mMmCommProtocol,
    EFI_SUCCESS
    );
  MockAllocatePool (0);

  UT_ASSERT_EQUAL (PscFwMmDxeInitialize (NULL, NULL), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL ((UINTN)mPscFwMmCommBuffer, (UINTN)NULL);
  UT_ASSERT_EQUAL ((UINTN)mPscFwMmCommBufferPhysical, (UINTN)NULL);
  UT_ASSERT_EQUAL (mCommunicateCount, 0);
  UT_ASSERT_EQUAL (mSetVersionInfoCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeInitializeCleansUpInitializeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    &mMmCommProtocol,
    EFI_SUCCESS
    );
  mCommunicateStatus = EFI_TIMEOUT;

  UT_ASSERT_EQUAL (PscFwMmDxeInitialize (NULL, NULL), EFI_TIMEOUT);
  UT_ASSERT_EQUAL ((UINTN)mPscFwMmCommBuffer, (UINTN)NULL);
  UT_ASSERT_EQUAL ((UINTN)mPscFwMmCommBufferPhysical, (UINTN)NULL);
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mSetVersionInfoCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeInitializeCleansUpInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_PSC_FW_PROTOCOL  *InstalledProtocol;

  InstalledProtocol = NULL;
  MockUefiLocateProtocol (
    &gEfiMmCommunication2ProtocolGuid,
    &mMmCommProtocol,
    EFI_SUCCESS
    );
  MockInstallMultipleProtocolInterfaces (
    EFI_ACCESS_DENIED,
    &gNVIDIAPscFwProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_EQUAL (PscFwMmDxeInitialize (NULL, NULL), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL ((UINTN)InstalledProtocol, (UINTN)NULL);
  UT_ASSERT_EQUAL ((UINTN)mPscFwMmCommBuffer, (UINTN)NULL);
  UT_ASSERT_EQUAL ((UINTN)mPscFwMmCommBufferPhysical, (UINTN)NULL);
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mSetVersionInfoCount, 0);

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
             "PSC FW MM DXE transport",
             "PscFwMmDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Send initialize request",
    "SendInitialize",
    TestSendInitializeUsesInitializeFunction,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "INITIALIZE reply struct contains full mismatch log size",
    "InitializePayloadLayout",
    TestInitializePayloadLayoutAndLogSize,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Send initialize with all optional outputs NULL",
    "SendInitializeOptionalNull",
    TestSendInitializeOptionalOutputsNull,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject initialize mismatch log buffer smaller than PSC_FW_VERSION_MISMATCH_LOG_SIZE",
    "SendInitializeLogTooSmall",
    TestSendInitializeRejectsLogBufferOneByteShort,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Copy full PSC_FW_VERSION_MISMATCH_LOG_SIZE bytes from INITIALIZE mismatch log",
    "SendInitializeFullLog",
    TestSendInitializeCopiesFullMismatchLog,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "DXE init installs protocol when MM reports cross-socket version mismatch",
    "DxeInitCrossSocketMismatch",
    TestDxeInitializeCrossSocketMismatchStillInstallsProtocol,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Send get-measurement-data and copy reply",
    "GetMeasurementData",
    TestSendGetMeasurementDataSuccess,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "EFI_BAD_BUFFER_SIZE when MM reply Length exceeds caller MaxLength",
    "GetMeasurementDataBadLength",
    TestSendGetMeasurementDataBadReplyLength,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid get-measurement-data arguments",
    "GetMeasurementDataInvalidArgs",
    TestSendGetMeasurementDataInvalidArgs,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject get-measurement-data when caller Length exceeds PSC_FW_MEASUREMENT_DATA_MAX",
    "GetMeasurementDataLengthCap",
    TestSendGetMeasurementDataRejectsCallerLengthAboveMax,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "GetMeasurementData protocol rejects invalid This pointer",
    "ProtocolGetMeasurementInvalidThis",
    TestProtocolGetMeasurementDataRejectsInvalidInstance,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Copy returned firmware version",
    "GetVersion",
    TestGetVersionCopiesReturnedVersion,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid get-version arguments",
    "GetVersionInvalidArgs",
    TestGetVersionRejectsBadArguments,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Propagate get-version communicate failure",
    "GetVersionCommunicateFailure",
    TestGetVersionPropagatesCommunicateFailure,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Copy carveout payload",
    "CopyToCarveout",
    TestCopyToCarveoutCopiesPayload,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject missing carveout payload",
    "CopyToCarveoutInvalidArgs",
    TestCopyToCarveoutRejectsMissingData,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Send update request",
    "UpdateFirmware",
    TestUpdateFirmwareUsesUpdateFunction,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Return MM boot-complete failure at runtime",
    "BootCompleteRuntimeMmFailure",
    TestBootCompleteReturnsMmFailureAtRuntime,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip DXE init on VDK",
    "DxeInitVdk",
    TestDxeInitializeSkipsVdk,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Install protocol during DXE init",
    "DxeInitProtocol",
    TestDxeInitializeInstallsProtocol,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid protocol instances",
    "DxeProtocolInvalidInstances",
    TestDxeProtocolRejectsInvalidInstances,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Propagate DXE locate failure",
    "DxeInitLocateFailure",
    TestDxeInitializePropagatesLocateFailure,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Handle DXE allocation failure",
    "DxeInitAllocationFailure",
    TestDxeInitializeHandlesAllocationFailure,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Clean up after initialize failure",
    "DxeInitInitializeFailure",
    TestDxeInitializeCleansUpInitializeFailure,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Clean up after install failure",
    "DxeInitInstallFailure",
    TestDxeInitializeCleansUpInstallFailure,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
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
