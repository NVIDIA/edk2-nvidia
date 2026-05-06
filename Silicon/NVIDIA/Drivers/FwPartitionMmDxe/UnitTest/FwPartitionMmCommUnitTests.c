/** @file

  Host-based unit tests for FwPartitionMmComm.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/MmCommunication2.h>

#include "../FwPartitionMmDxe.h"

#define UNIT_TEST_NAME     "FwPartitionMmComm Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC UINT8   mCommBuffer[FW_PARTITION_COMM_BUFFER_SIZE];
STATIC UINT8   mReadResponse[16];
STATIC UINT8   mExpectedWriteData[16];
STATIC CHAR16  mExpectedName[FW_PARTITION_NAME_LENGTH];

STATIC EFI_MM_COMMUNICATION2_PROTOCOL  mMmCommunication;
STATIC EFI_MM_COMMUNICATION2_PROTOCOL  mMmPrmCommunication;
STATIC EFI_STATUS                      mCommunicateStatus;
STATIC EFI_STATUS                      mMmReturnStatus;
STATIC UINTN                           mCommunicateCallCount;
STATIC UINTN                           mLastFunction;
STATIC UINTN                           mLastCommSize;
STATIC UINTN                           mLastActiveBootChain;
STATIC BOOLEAN                         mLastOverwriteActive;
STATIC UINTN                           mLastChipId;
STATIC UINTN                           mPartitionCount;
STATIC UINTN                           mBrBctEraseBlockSize;
STATIC UINT64                          mLastOffset;
STATIC UINTN                           mLastBytes;
STATIC BOOLEAN                         mSawExpectedName;
STATIC BOOLEAN                         mSawExpectedWriteData;
STATIC BOOLEAN                         mAtRuntime;

EFI_MM_COMMUNICATION2_PROTOCOL  *mMmCommProtocol;
EFI_MM_COMMUNICATION2_PROTOCOL  *mMmPrmCommProtocol;
VOID                            *mMmCommBuffer;
VOID                            *mMmCommBufferPhysical;

#include "../FwPartitionMmComm.c"

BOOLEAN
EFIAPI
EfiAtRuntime (
  VOID
  )
{
  return mAtRuntime;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCommunicate (
  IN CONST EFI_MM_COMMUNICATION2_PROTOCOL  *This,
  IN OUT VOID                              *CommBufferPhysical,
  IN OUT VOID                              *CommBufferVirtual,
  IN OUT UINTN                             *CommSize OPTIONAL
  )
{
  EFI_MM_COMMUNICATE_HEADER         *MmHeader;
  FW_PARTITION_COMM_HEADER          *CommHeader;
  FW_PARTITION_COMM_INITIALIZE      *InitializePayload;
  FW_PARTITION_COMM_GET_PARTITIONS  *GetPartitionsPayload;
  FW_PARTITION_COMM_READ_DATA       *ReadDataPayload;
  FW_PARTITION_COMM_WRITE_DATA      *WriteDataPayload;

  mCommunicateCallCount++;
  assert_ptr_equal (This, mMmCommProtocol);
  assert_ptr_equal (CommBufferPhysical, mMmCommBufferPhysical);
  assert_ptr_equal (CommBufferVirtual, mMmCommBuffer);
  assert_non_null (CommSize);

  mLastCommSize = *CommSize;
  MmHeader      = (EFI_MM_COMMUNICATE_HEADER *)CommBufferVirtual;
  CommHeader    = (FW_PARTITION_COMM_HEADER *)MmHeader->Data;
  mLastFunction = CommHeader->Function;

  if (EFI_ERROR (mCommunicateStatus)) {
    return mCommunicateStatus;
  }

  CommHeader->ReturnStatus = mMmReturnStatus;
  if (EFI_ERROR (mMmReturnStatus)) {
    return EFI_SUCCESS;
  }

  switch (CommHeader->Function) {
    case FW_PARTITION_COMM_FUNCTION_INITIALIZE:
      InitializePayload    = (FW_PARTITION_COMM_INITIALIZE *)CommHeader->Data;
      mLastActiveBootChain = InitializePayload->ActiveBootChain;
      mLastOverwriteActive = InitializePayload->OverwriteActiveFwPartition;
      mLastChipId          = InitializePayload->ChipId;
      break;

    case FW_PARTITION_COMM_FUNCTION_GET_PARTITIONS:
      GetPartitionsPayload                      = (FW_PARTITION_COMM_GET_PARTITIONS *)CommHeader->Data;
      GetPartitionsPayload->Count               = mPartitionCount;
      GetPartitionsPayload->BrBctEraseBlockSize = mBrBctEraseBlockSize;
      if (mPartitionCount > 0) {
        StrCpyS (
          GetPartitionsPayload->Partitions[0].Name,
          FW_PARTITION_NAME_LENGTH,
          L"MM-RAS"
          );
        GetPartitionsPayload->Partitions[0].Bytes = 0x20000;
      }

      break;

    case FW_PARTITION_COMM_FUNCTION_READ_DATA:
      ReadDataPayload  = (FW_PARTITION_COMM_READ_DATA *)CommHeader->Data;
      mLastOffset      = ReadDataPayload->Offset;
      mLastBytes       = ReadDataPayload->Bytes;
      mSawExpectedName = (StrCmp (ReadDataPayload->Name, mExpectedName) == 0);
      CopyMem (ReadDataPayload->Data, mReadResponse, ReadDataPayload->Bytes);
      break;

    case FW_PARTITION_COMM_FUNCTION_WRITE_DATA:
      WriteDataPayload      = (FW_PARTITION_COMM_WRITE_DATA *)CommHeader->Data;
      mLastOffset           = WriteDataPayload->Offset;
      mLastBytes            = WriteDataPayload->Bytes;
      mSawExpectedName      = (StrCmp (WriteDataPayload->Name, mExpectedName) == 0);
      mSawExpectedWriteData = (CompareMem (
                                 WriteDataPayload->Data,
                                 mExpectedWriteData,
                                 WriteDataPayload->Bytes
                                 ) == 0);
      break;

    default:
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
  ZeroMem (mCommBuffer, sizeof (mCommBuffer));
  ZeroMem (mReadResponse, sizeof (mReadResponse));
  ZeroMem (mExpectedWriteData, sizeof (mExpectedWriteData));
  ZeroMem (mExpectedName, sizeof (mExpectedName));

  mMmCommunication.Communicate    = UnitTestCommunicate;
  mMmPrmCommunication.Communicate = UnitTestCommunicate;
  mMmCommProtocol                 = &mMmCommunication;
  mMmPrmCommProtocol              = NULL;
  mMmCommBuffer                   = mCommBuffer;
  mMmCommBufferPhysical           = (VOID *)(UINTN)0xAABBCCDD;
  mCommunicateStatus              = EFI_SUCCESS;
  mMmReturnStatus                 = EFI_SUCCESS;
  mCommunicateCallCount           = 0;
  mLastFunction                   = FW_PARTITION_COMM_FUNCTION_NOOP;
  mLastCommSize                   = 0;
  mLastActiveBootChain            = 0;
  mLastOverwriteActive            = FALSE;
  mLastChipId                     = 0;
  mPartitionCount                 = 0;
  mBrBctEraseBlockSize            = 0;
  mLastOffset                     = 0;
  mLastBytes                      = 0;
  mSawExpectedName                = FALSE;
  mSawExpectedWriteData           = FALSE;
  mAtRuntime                      = FALSE;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitCommBufferBuildsHeader (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *MmHeader;
  FW_PARTITION_COMM_HEADER   *CommHeader;
  VOID                       *DataPtr;

  DataPtr = NULL;
  UT_ASSERT_NOT_EFI_ERROR (
    MmInitCommBuffer (
      &DataPtr,
      sizeof (UINT32),
      FW_PARTITION_COMM_FUNCTION_READ_DATA
      )
    );

  MmHeader   = (EFI_MM_COMMUNICATE_HEADER *)mCommBuffer;
  CommHeader = (FW_PARTITION_COMM_HEADER *)MmHeader->Data;
  UT_ASSERT_TRUE (
    CompareGuid (&MmHeader->HeaderGuid, &gNVIDIAFwPartitionMmHandlerGuid)
    );
  UT_ASSERT_EQUAL (
    MmHeader->MessageLength,
    sizeof (UINT32) + FW_PARTITION_COMM_HEADER_SIZE
    );
  UT_ASSERT_EQUAL (CommHeader->Function, FW_PARTITION_COMM_FUNCTION_READ_DATA);
  UT_ASSERT_EQUAL (CommHeader->ReturnStatus, EFI_PROTOCOL_ERROR);
  UT_ASSERT_EQUAL (DataPtr, CommHeader->Data);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitCommBufferRejectsOversize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    MmInitCommBuffer (
      NULL,
      FW_PARTITION_COMM_BUFFER_SIZE,
      FW_PARTITION_COMM_FUNCTION_READ_DATA
      ),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendInitializePassesPayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (MmSendInitialize (1, TRUE, 0x234));
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, FW_PARTITION_COMM_FUNCTION_INITIALIZE);
  UT_ASSERT_EQUAL (mLastActiveBootChain, 1);
  UT_ASSERT_TRUE (mLastOverwriteActive);
  UT_ASSERT_EQUAL (mLastChipId, 0x234);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendGetPartitionsCopiesReply (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_MM_PARTITION_INFO  Partitions[2];
  UINTN                           Count;
  UINTN                           EraseBlockSize;

  mPartitionCount      = 1;
  mBrBctEraseBlockSize = 0x1000;
  ZeroMem (Partitions, sizeof (Partitions));
  Count          = 0;
  EraseBlockSize = 0;

  UT_ASSERT_NOT_EFI_ERROR (
    MmSendGetPartitions (
      2,
      Partitions,
      &Count,
      &EraseBlockSize
      )
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, FW_PARTITION_COMM_FUNCTION_GET_PARTITIONS);
  UT_ASSERT_EQUAL (Count, 1);
  UT_ASSERT_EQUAL (EraseBlockSize, mBrBctEraseBlockSize);
  UT_ASSERT_EQUAL (StrCmp (Partitions[0].Name, L"MM-RAS"), 0);
  UT_ASSERT_EQUAL (Partitions[0].Bytes, 0x20000);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendGetPartitionsRejectsTooManyPartitions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_MM_PARTITION_INFO  Partitions[1];
  UINTN                           Count;
  UINTN                           EraseBlockSize;

  mPartitionCount      = ARRAY_SIZE (Partitions) + 1;
  mBrBctEraseBlockSize = 0x1000;
  mAtRuntime           = TRUE;
  ZeroMem (Partitions, sizeof (Partitions));
  Count          = ARRAY_SIZE (Partitions);
  EraseBlockSize = 0;

  UT_ASSERT_STATUS_EQUAL (
    MmSendGetPartitions (
      ARRAY_SIZE (Partitions),
      Partitions,
      &Count,
      &EraseBlockSize
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, FW_PARTITION_COMM_FUNCTION_GET_PARTITIONS);
  UT_ASSERT_EQUAL (Count, ARRAY_SIZE (Partitions));
  UT_ASSERT_EQUAL (EraseBlockSize, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendReadDataCopiesResponse (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Buffer[sizeof (mReadResponse)];
  UINTN  Index;

  StrCpyS (mExpectedName, FW_PARTITION_NAME_LENGTH, L"MM-RAS");
  for (Index = 0; Index < sizeof (mReadResponse); Index++) {
    mReadResponse[Index] = (UINT8)(0x80 + Index);
  }

  ZeroMem (Buffer, sizeof (Buffer));
  UT_ASSERT_NOT_EFI_ERROR (
    MmSendReadData (
      mExpectedName,
      0x4000,
      sizeof (mReadResponse),
      Buffer,
      FALSE
      )
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, FW_PARTITION_COMM_FUNCTION_READ_DATA);
  UT_ASSERT_TRUE (mSawExpectedName);
  UT_ASSERT_EQUAL (mLastOffset, 0x4000);
  UT_ASSERT_EQUAL (mLastBytes, sizeof (mReadResponse));
  UT_ASSERT_MEM_EQUAL (Buffer, mReadResponse, sizeof (mReadResponse));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendWriteDataPassesPayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Index;

  StrCpyS (mExpectedName, FW_PARTITION_NAME_LENGTH, L"MM-CMET");
  for (Index = 0; Index < sizeof (mExpectedWriteData); Index++) {
    mExpectedWriteData[Index] = (UINT8)(0x20 + Index);
  }

  UT_ASSERT_NOT_EFI_ERROR (
    MmSendWriteData (
      mExpectedName,
      0x8000,
      sizeof (mExpectedWriteData),
      mExpectedWriteData
      )
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, FW_PARTITION_COMM_FUNCTION_WRITE_DATA);
  UT_ASSERT_TRUE (mSawExpectedName);
  UT_ASSERT_TRUE (mSawExpectedWriteData);
  UT_ASSERT_EQUAL (mLastOffset, 0x8000);
  UT_ASSERT_EQUAL (mLastBytes, sizeof (mExpectedWriteData));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendReadDataReturnsMmStatus (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Buffer[4];

  StrCpyS (mExpectedName, FW_PARTITION_NAME_LENGTH, L"MM-RAS");
  mMmReturnStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    MmSendReadData (mExpectedName, 0, sizeof (Buffer), Buffer, FALSE),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPrmReadRequiresProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Buffer[4];

  StrCpyS (mExpectedName, FW_PARTITION_NAME_LENGTH, L"MM-RAS");

  UT_ASSERT_STATUS_EQUAL (
    MmSendReadData (mExpectedName, 0, sizeof (Buffer), Buffer, TRUE),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 0);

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
             "FW partition MM communication",
             "FwPartitionMmComm",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Build MM communication headers",
    "InitCommBuffer",
    TestInitCommBufferBuildsHeader,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject oversized MM communication payloads",
    "InitCommBufferOversize",
    TestInitCommBufferRejectsOversize,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Pass initialize payload to MM",
    "SendInitialize",
    TestSendInitializePassesPayload,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Copy get-partitions reply from MM",
    "GetPartitions",
    TestSendGetPartitionsCopiesReply,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject runtime get-partitions replies that exceed caller capacity",
    "GetPartitionsTooMany",
    TestSendGetPartitionsRejectsTooManyPartitions,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Copy read-data reply from MM",
    "ReadData",
    TestSendReadDataCopiesResponse,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Pass write-data payload to MM",
    "WriteData",
    TestSendWriteDataPassesPayload,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Return MM status from read-data",
    "ReadDataMmStatus",
    TestSendReadDataReturnsMmStatus,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Require PRM communication protocol for PRM reads",
    "PrmReadUnsupported",
    TestPrmReadRequiresProtocol,
    TestSetup,
    NULL,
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
