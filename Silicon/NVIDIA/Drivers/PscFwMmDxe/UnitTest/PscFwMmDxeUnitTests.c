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
#include <Library/MemoryAllocationLib.h>
#include <Library/TegraPlatformInfoLib.h>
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
STATIC UINT32                          mLastMeasurementSocket;
STATIC UINTN                           mLastMeasurementMaxLength;
STATIC UINTN                           mMeasurementReplyLength;
STATIC BOOLEAN                         mMeasurementReturnOversizedLength;
STATIC BOOLEAN                         mAtRuntime;
STATIC UINT8                           mMeasurementReplyPattern[32];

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

  mMmCommProtocol.Communicate       = NULL;
  mPlatform                         = TEGRA_PLATFORM_SILICON;
  mCommunicateStatus                = EFI_SUCCESS;
  mMmReturnStatus                   = EFI_SUCCESS;
  mAtRuntime                        = FALSE;
  mCommunicateCount                 = 0;
  mLastCommSize                     = 0;
  mLastFunction                     = MAX_UINTN;
  mLastFwComponentId                = MAX_UINT32;
  mLastCopyOffset                   = MAX_UINTN;
  mLastCopyLength                   = 0;
  mSetVersionInfoCount              = 0;
  mSetVersionInfoStatus             = EFI_SUCCESS;
  mPscFwMmCommProtocol              = &mMmCommProtocol;
  mPscFwMmCommBuffer                = NULL;
  mPscFwMmCommBufferPhysical        = NULL;
  mLastMeasurementSocket            = MAX_UINT32;
  mLastMeasurementMaxLength         = 0;
  mMeasurementReplyLength           = 4;
  mMeasurementReturnOversizedLength = FALSE;
  SetMem (mMeasurementReplyPattern, sizeof (mMeasurementReplyPattern), 0x3C);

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
      MeasPayload               = (PSC_FW_COMM_GET_MEASUREMENT_DATA *)PscCommHeader->Data;
      mLastMeasurementSocket    = MeasPayload->Socket;
      mLastMeasurementMaxLength = MeasPayload->MaxLength;
      if (mMeasurementReturnOversizedLength) {
        MeasPayload->Length = MeasPayload->MaxLength + 1;
      } else {
        assert_true (mMeasurementReplyLength <= MeasPayload->MaxLength);
        MeasPayload->Length = mMeasurementReplyLength;
        CopyMem (
          MeasPayload->MeasurementData,
          mMeasurementReplyPattern,
          mMeasurementReplyLength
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
  AllocateCommBuffer ();

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmSendInitialize ());
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_INITIALIZE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetVersionCopiesReturnedVersion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                Status;
  TEST_PSC_FW_VERSION_INFO  VersionInfo;

  AllocateCommBuffer ();

  ZeroMem (&VersionInfo, sizeof (VersionInfo));
  Status = PscFwMmSendGetActiveFwVersion (
             PSC_OEM_FW_COMPONENT_ID,
             &VersionInfo.Info
             );

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION);
  UT_ASSERT_EQUAL (mLastFwComponentId, PSC_OEM_FW_COMPONENT_ID);
  UT_ASSERT_EQUAL (
    VersionInfo.Info.ActiveComparisonStamp,
    mResponseVersionInfo.Info.ActiveComparisonStamp
    );
  UT_ASSERT_EQUAL (
    VersionInfo.Info.ActiveVersionStringLength,
    AsciiStrLen ("8.9.10")
    );
  UT_ASSERT_MEM_EQUAL (
    VersionInfo.Info.ActiveVersionString,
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
TestGetMeasurementDataRejectsBadArguments (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  OutBuf[8];
  UINTN  Length;

  AllocateCommBuffer ();

  Length = sizeof (OutBuf);
  UT_ASSERT_EQUAL (
    PscFwMmSendGetMeasurementData (0, NULL, &Length),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCount, 0);

  UT_ASSERT_EQUAL (
    PscFwMmSendGetMeasurementData (0, OutBuf, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCount, 0);

  Length = PSC_FW_MEASUREMENT_DATA_MAX + 1;
  UT_ASSERT_EQUAL (
    PscFwMmSendGetMeasurementData (0, OutBuf, &Length),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementDataCopiesReply (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8   OutBuf[16];
  UINTN   Length;
  UINT32  Socket;

  AllocateCommBuffer ();

  Socket                      = 3;
  mMeasurementReplyLength     = 5;
  mMeasurementReplyPattern[0] = 0x10;
  mMeasurementReplyPattern[1] = 0x20;
  mMeasurementReplyPattern[2] = 0x30;
  mMeasurementReplyPattern[3] = 0x40;
  mMeasurementReplyPattern[4] = 0x50;

  SetMem (OutBuf, sizeof (OutBuf), 0xFF);
  Length = sizeof (OutBuf);
  UT_ASSERT_NOT_EFI_ERROR (
    PscFwMmSendGetMeasurementData (Socket, OutBuf, &Length)
    );
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA);
  UT_ASSERT_EQUAL (mLastMeasurementSocket, Socket);
  UT_ASSERT_EQUAL (mLastMeasurementMaxLength, sizeof (OutBuf));
  UT_ASSERT_EQUAL (Length, mMeasurementReplyLength);
  UT_ASSERT_MEM_EQUAL (OutBuf, mMeasurementReplyPattern, mMeasurementReplyLength);
  UT_ASSERT_EQUAL (OutBuf[5], (UINT8)0xFF);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementDataPropagatesCommunicateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       OutBuf[8];
  UINTN       Length;

  AllocateCommBuffer ();

  Length             = sizeof (OutBuf);
  mCommunicateStatus = EFI_TIMEOUT;
  Status             = PscFwMmSendGetMeasurementData (0, OutBuf, &Length);

  UT_ASSERT_EQUAL (Status, EFI_TIMEOUT);
  UT_ASSERT_EQUAL (mCommunicateCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, MAX_UINTN);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetMeasurementDataBadBufferSizeFromMm (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       OutBuf[32];
  UINTN       Length;

  AllocateCommBuffer ();

  mMeasurementReturnOversizedLength = TRUE;
  Length                            = sizeof (OutBuf);
  Status                            = PscFwMmSendGetMeasurementData (0, OutBuf, &Length);

  UT_ASSERT_EQUAL (Status, EFI_BAD_BUFFER_SIZE);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA);
  UT_ASSERT_EQUAL (mCommunicateCount, 1);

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
  UINT8                   MeasBuf[8];
  UINTN                   MeasLen;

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

  mMeasurementReplyLength = 3;
  CopyMem (mMeasurementReplyPattern, "XYZ", 3);
  SetMem (MeasBuf, sizeof (MeasBuf), 0);
  MeasLen = sizeof (MeasBuf);
  UT_ASSERT_NOT_EFI_ERROR (
    InstalledProtocol->GetMeasurementData (
                         InstalledProtocol,
                         4,
                         MeasBuf,
                         &MeasLen
                         )
    );
  UT_ASSERT_EQUAL (mCommunicateCount, 3);
  UT_ASSERT_EQUAL (mLastFunction, PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA);
  UT_ASSERT_EQUAL (mLastMeasurementSocket, (UINT32)4);
  UT_ASSERT_EQUAL (MeasLen, (UINTN)3);
  UT_ASSERT_MEM_EQUAL (MeasBuf, "XYZ", 3);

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
  UINT8                   MeasBuf[8];
  UINTN                   MeasLen;

  InstalledProtocol = NULL;
  ZeroMem (&FakePrivate, sizeof (FakePrivate));
  ZeroMem (&VersionInfo, sizeof (VersionInfo));
  FakePrivate.Signature = TEST_PSC_FW_PRIVATE_SIGNATURE;
  Data                  = 0x5A;
  MeasLen               = sizeof (MeasBuf);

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
                         InstalledProtocol,
                         PSC_OEM_FW_COMPONENT_ID,
                         NULL
                         ),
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

  UT_ASSERT_EQUAL (
    InstalledProtocol->GetMeasurementData (
                         NULL,
                         0,
                         MeasBuf,
                         &MeasLen
                         ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    InstalledProtocol->GetMeasurementData (
                         InstalledProtocol,
                         0,
                         NULL,
                         &MeasLen
                         ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    InstalledProtocol->GetMeasurementData (
                         InstalledProtocol,
                         0,
                         MeasBuf,
                         NULL
                         ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    InstalledProtocol->GetMeasurementData (
                         &FakePrivate.Protocol,
                         0,
                         MeasBuf,
                         &MeasLen
                         ),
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
    "Reject invalid get-measurement arguments",
    "GetMeasurementInvalidArgs",
    TestGetMeasurementDataRejectsBadArguments,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Copy get-measurement reply",
    "GetMeasurementCopy",
    TestGetMeasurementDataCopiesReply,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Propagate get-measurement communicate failure",
    "GetMeasurementCommunicateFailure",
    TestGetMeasurementDataPropagatesCommunicateFailure,
    PscFwMmDxeUnitTestPrerequisite,
    PscFwMmDxeUnitTestCleanup,
    NULL
    );
  AddTestCase (
    Suite,
    "Detect oversized get-measurement reply",
    "GetMeasurementBadBufferSize",
    TestGetMeasurementDataBadBufferSizeFromMm,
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
