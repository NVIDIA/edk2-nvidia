/** @file

  Host-based unit tests for LfaStateStoreLib.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiMm.h>
#include <Library/BaseMemoryLib.h>
#include <Library/LfaStateStoreLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/LfaSaveRestore.h>
#include <StandaloneMm/LfaStore.h>

#define UNIT_TEST_NAME      "LfaStateStoreLib Unit Tests"
#define UNIT_TEST_VERSION   "1.0"
#define TEST_STORE_SIZE     512
#define TEST_MAX_PRODUCERS  4

typedef struct {
  LFA_SAVE_RESTORE_PROTOCOL    Protocol;
  UINTN                        ReportedSize;
  UINTN                        SaveSize;
  UINT8                        SavePattern;
  EFI_STATUS                   GetSaveSizeStatus;
  EFI_STATUS                   SaveStatus;
  EFI_STATUS                   RestoreStatus;
  EFI_STATUS                   HandleStatus;
  UINTN                        GetSaveSizeCallCount;
  UINTN                        SaveCallCount;
  UINTN                        RestoreCallCount;
  VOID                         *RestoreData;
  UINTN                        RestoreDataSize;
} TEST_PRODUCER;

STATIC UINT64               mStoreStorage[TEST_STORE_SIZE / sizeof (UINT64)];
STATIC EFI_MM_SYSTEM_TABLE  mMmst;
STATIC TEST_PRODUCER        mProducers[TEST_MAX_PRODUCERS];
STATIC EFI_HANDLE           mHandles[TEST_MAX_PRODUCERS];
STATIC UINTN                mHandleCount;
STATIC EFI_STATUS           mLocateHandleStatus;
STATIC UINTN                mLocateHandleCallCount;
STATIC EFI_STATUS           mPlatformSaveStatus;
STATIC UINTN                mPlatformSaveCallCount;
STATIC UINTN                mPlatformDataSize;
STATIC LFA_REGION_MAP       mRegionMap;

STATIC EFI_GUID  mProducerGuid0 = {
  0x7bc576ec, 0x141f, 0x4517, { 0x96, 0xbe, 0x0e, 0xe5, 0x49, 0xb6, 0x0b, 0x21 }
};

STATIC EFI_GUID  mProducerGuid1 = {
  0x52854906, 0x98f6, 0x49cf, { 0x93, 0x33, 0xb2, 0x35, 0x0f, 0xac, 0x47, 0xf2 }
};

STATIC EFI_GUID  mProducerGuid2 = {
  0x53a1029c, 0x4bbf, 0x446c, { 0x84, 0xc0, 0x08, 0x41, 0x86, 0x41, 0x4f, 0x27 }
};

STATIC
EFI_STATUS
EFIAPI
TestGetSaveSize (
  IN  LFA_SAVE_RESTORE_PROTOCOL  *This,
  OUT UINTN                      *MaxSize
  )
{
  TEST_PRODUCER  *Producer;

  Producer = (TEST_PRODUCER *)This;
  Producer->GetSaveSizeCallCount++;

  if (EFI_ERROR (Producer->GetSaveSizeStatus)) {
    return Producer->GetSaveSizeStatus;
  }

  *MaxSize = Producer->ReportedSize;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestSave (
  IN  LFA_SAVE_RESTORE_PROTOCOL  *This,
  OUT VOID                       *DataBuf,
  IN  UINTN                      BufSize,
  OUT UINTN                      *DataSize
  )
{
  TEST_PRODUCER  *Producer;
  UINTN          BytesToWrite;

  Producer = (TEST_PRODUCER *)This;
  Producer->SaveCallCount++;

  if (EFI_ERROR (Producer->SaveStatus)) {
    return Producer->SaveStatus;
  }

  BytesToWrite = (Producer->SaveSize < BufSize) ? Producer->SaveSize : BufSize;
  SetMem (DataBuf, BytesToWrite, Producer->SavePattern);
  *DataSize = Producer->SaveSize;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestRestore (
  IN LFA_SAVE_RESTORE_PROTOCOL  *This,
  IN VOID                       *Data,
  IN UINTN                      DataSize
  )
{
  TEST_PRODUCER  *Producer;

  Producer = (TEST_PRODUCER *)This;
  Producer->RestoreCallCount++;
  Producer->RestoreData     = Data;
  Producer->RestoreDataSize = DataSize;

  return Producer->RestoreStatus;
}

STATIC
VOID
InitProducer (
  IN OUT TEST_PRODUCER  *Producer,
  IN EFI_GUID           *DriverGuid,
  IN UINTN              ReportedSize,
  IN UINT8              SavePattern
  )
{
  ZeroMem (Producer, sizeof (*Producer));
  CopyGuid (&Producer->Protocol.DriverGuid, DriverGuid);
  Producer->Protocol.GetSaveSize = TestGetSaveSize;
  Producer->Protocol.Save        = TestSave;
  Producer->Protocol.Restore     = TestRestore;
  Producer->ReportedSize         = ReportedSize;
  Producer->SaveSize             = ReportedSize;
  Producer->SavePattern          = SavePattern;
  Producer->GetSaveSizeStatus    = EFI_SUCCESS;
  Producer->SaveStatus           = EFI_SUCCESS;
  Producer->RestoreStatus        = EFI_SUCCESS;
  Producer->HandleStatus         = EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmLocateHandle (
  IN EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN EFI_GUID                *Protocol OPTIONAL,
  IN VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN               *BufferSize,
  OUT EFI_HANDLE             *Buffer
  )
{
  UINTN  RequiredSize;

  mLocateHandleCallCount++;
  UT_ASSERT_EQUAL (SearchType, ByProtocol);
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gLfaSaveRestoreProtocolGuid));
  UT_ASSERT_NOT_NULL (BufferSize);

  if (EFI_ERROR (mLocateHandleStatus)) {
    return mLocateHandleStatus;
  }

  if (mHandleCount == 0) {
    return EFI_NOT_FOUND;
  }

  RequiredSize = mHandleCount * sizeof (EFI_HANDLE);
  if (*BufferSize < RequiredSize) {
    *BufferSize = RequiredSize;
    return EFI_BUFFER_TOO_SMALL;
  }

  UT_ASSERT_NOT_NULL (Buffer);
  CopyMem (Buffer, mHandles, RequiredSize);
  *BufferSize = RequiredSize;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmHandleProtocol (
  IN  EFI_HANDLE  UserHandle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  TEST_PRODUCER  *Producer;

  UT_ASSERT_TRUE (CompareGuid (Protocol, &gLfaSaveRestoreProtocolGuid));
  UT_ASSERT_NOT_NULL (Interface);

  Producer = (TEST_PRODUCER *)UserHandle;
  if (EFI_ERROR (Producer->HandleStatus)) {
    return Producer->HandleStatus;
  }

  *Interface = &Producer->Protocol;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
PlatformSave (
  OUT VOID   *DataBuf,
  IN  UINTN  BufSize,
  OUT UINTN  *DataSize
  )
{
  mPlatformSaveCallCount++;
  *DataSize = 0;

  if (EFI_ERROR (mPlatformSaveStatus)) {
    return mPlatformSaveStatus;
  }

  if (BufSize < mPlatformDataSize) {
    return EFI_BUFFER_TOO_SMALL;
  }

  if (mPlatformDataSize == sizeof (mRegionMap)) {
    CopyMem (DataBuf, &mRegionMap, sizeof (mRegionMap));
  } else {
    SetMem (DataBuf, mPlatformDataSize, 0xA5);
  }

  *DataSize = mPlatformDataSize;
  return EFI_SUCCESS;
}

STATIC
UINT8 *
StoreBytes (
  VOID
  )
{
  return (UINT8 *)mStoreStorage;
}

STATIC
UINTN
AppendStoreEntry (
  IN UINTN     Offset,
  IN EFI_GUID  *EntryGuid,
  IN VOID      *Data,
  IN UINTN     DataSize
  )
{
  LFA_STORE_ENTRY  *Entry;
  UINTN            TotalSize;

  Entry = (LFA_STORE_ENTRY *)(StoreBytes () + Offset);
  CopyGuid (&Entry->EntryGuid, EntryGuid);
  Entry->DataSize = (UINT32)DataSize;
  Entry->Pad      = 0;
  CopyMem (StoreBytes () + Offset + sizeof (*Entry), Data, DataSize);

  TotalSize = LFA_STORE_ENTRY_TOTAL_SIZE (DataSize);
  return Offset + TotalSize;
}

STATIC
LFA_STORE_ENTRY *
FirstStoreEntry (
  VOID
  )
{
  return (LFA_STORE_ENTRY *)(StoreBytes () + sizeof (LFA_STORE_HEADER));
}

STATIC
LFA_STORE_ENTRY *
NextStoreEntry (
  IN LFA_STORE_ENTRY  *Entry
  )
{
  return (LFA_STORE_ENTRY *)((UINT8 *)Entry + LFA_STORE_ENTRY_TOTAL_SIZE (Entry->DataSize));
}

STATIC
UNIT_TEST_STATUS
EFIAPI
LfaStateStoreUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ZeroMem (mStoreStorage, sizeof (mStoreStorage));
  ZeroMem (&mMmst, sizeof (mMmst));

  mMmst.MmLocateHandle   = UnitTestMmLocateHandle;
  mMmst.MmHandleProtocol = UnitTestMmHandleProtocol;

  InitProducer (&mProducers[0], &mProducerGuid0, 4, 0x11);
  InitProducer (&mProducers[1], &mProducerGuid1, 8, 0x22);
  InitProducer (&mProducers[2], &mProducerGuid2, 12, 0x33);
  mHandles[0] = &mProducers[0];
  mHandles[1] = &mProducers[1];
  mHandles[2] = &mProducers[2];

  mHandleCount           = 0;
  mLocateHandleStatus    = EFI_SUCCESS;
  mLocateHandleCallCount = 0;
  mPlatformSaveStatus    = EFI_SUCCESS;
  mPlatformSaveCallCount = 0;
  mPlatformDataSize      = sizeof (mRegionMap);

  mRegionMap.NsMailboxBase     = 0x10000000;
  mRegionMap.NsMailboxSize     = 0x1000;
  mRegionMap.TpmCrbBase        = 0x20000000;
  mRegionMap.TpmCrbSize        = 0x2000;
  mRegionMap.SecureMailboxBase = 0x30000000;
  mRegionMap.SecureMailboxSize = 0x3000;

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSaveRejectsMissingStore (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = LfaStateStoreSave (&mMmst, 0, sizeof (mStoreStorage), PlatformSave);
  UT_ASSERT_EQUAL (Status, EFI_NOT_READY);
  UT_ASSERT_EQUAL (mPlatformSaveCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSaveInvalidatesSmallStore (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  LFA_STORE_HEADER  *Header;

  Header        = (LFA_STORE_HEADER *)StoreBytes ();
  Header->Magic = LFA_STORE_MAGIC;

  Status = LfaStateStoreSave (&mMmst, (UINTN)StoreBytes (), sizeof (*Header), PlatformSave);
  UT_ASSERT_EQUAL (Status, EFI_ABORTED);
  UT_ASSERT_EQUAL (Header->Magic, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSaveWritesRegionMapWithoutProducers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  LFA_STORE_HEADER  *Header;
  LFA_STORE_ENTRY   *Entry;
  LFA_REGION_MAP    ReadMap;

  Status = LfaStateStoreSave (&mMmst, (UINTN)StoreBytes (), sizeof (mStoreStorage), PlatformSave);
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mPlatformSaveCallCount, 1);

  Header = (LFA_STORE_HEADER *)StoreBytes ();
  UT_ASSERT_EQUAL (Header->Magic, LFA_STORE_MAGIC);
  UT_ASSERT_EQUAL (Header->Version, LFA_STORE_VERSION);
  UT_ASSERT_EQUAL (Header->EntryCount, 1);

  Entry = FirstStoreEntry ();
  UT_ASSERT_TRUE (CompareGuid (&Entry->EntryGuid, &gLfaRegionMapGuid));
  UT_ASSERT_EQUAL (Entry->DataSize, sizeof (mRegionMap));
  UT_ASSERT_TRUE (LfaStateStoreReadRegionMap ((UINTN)StoreBytes (), Header->TotalSize, &ReadMap));
  UT_ASSERT_MEM_EQUAL (&ReadMap, &mRegionMap, sizeof (mRegionMap));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSaveSkipsFailingProducers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  LFA_STORE_HEADER  *Header;
  LFA_STORE_ENTRY   *Entry;
  UINT8             *Payload;

  mHandleCount                    = 3;
  mProducers[0].GetSaveSizeStatus = EFI_DEVICE_ERROR;
  mProducers[1].SaveStatus        = EFI_ACCESS_DENIED;
  mProducers[2].ReportedSize      = 5;
  mProducers[2].SaveSize          = 5;
  mProducers[2].SavePattern       = 0xC3;

  Status = LfaStateStoreSave (&mMmst, (UINTN)StoreBytes (), sizeof (mStoreStorage), PlatformSave);
  UT_ASSERT_NOT_EFI_ERROR (Status);

  Header = (LFA_STORE_HEADER *)StoreBytes ();
  UT_ASSERT_EQUAL (Header->EntryCount, 2);
  UT_ASSERT_EQUAL (mProducers[0].GetSaveSizeCallCount, 1);
  UT_ASSERT_EQUAL (mProducers[0].SaveCallCount, 0);
  UT_ASSERT_EQUAL (mProducers[1].SaveCallCount, 1);
  UT_ASSERT_EQUAL (mProducers[2].SaveCallCount, 1);

  Entry = NextStoreEntry (FirstStoreEntry ());
  UT_ASSERT_TRUE (CompareGuid (&Entry->EntryGuid, &mProducerGuid2));
  UT_ASSERT_EQUAL (Entry->DataSize, 5);

  Payload = (UINT8 *)Entry + sizeof (*Entry);
  UT_ASSERT_EQUAL (Payload[0], 0xC3);
  UT_ASSERT_EQUAL (Payload[4], 0xC3);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSaveAbortsOnOvercommit (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  LFA_STORE_HEADER  *Header;

  mHandleCount               = 1;
  mProducers[0].ReportedSize = sizeof (mStoreStorage);
  Header                     = (LFA_STORE_HEADER *)StoreBytes ();

  Status = LfaStateStoreSave (&mMmst, (UINTN)StoreBytes (), sizeof (mStoreStorage), PlatformSave);
  UT_ASSERT_EQUAL (Status, EFI_ABORTED);
  UT_ASSERT_EQUAL (Header->Magic, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSaveRejectsOversizeProducerPayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  LFA_STORE_HEADER  *Header;

  mHandleCount               = 1;
  mProducers[0].ReportedSize = 4;
  mProducers[0].SaveSize     = 8;
  Header                     = (LFA_STORE_HEADER *)StoreBytes ();

  Status = LfaStateStoreSave (&mMmst, (UINTN)StoreBytes (), sizeof (mStoreStorage), PlatformSave);
  UT_ASSERT_EQUAL (Status, EFI_ABORTED);
  UT_ASSERT_EQUAL (Header->Magic, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSaveAbortsOnLocateHandleFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  LFA_STORE_HEADER  *Header;

  mLocateHandleStatus = EFI_BUFFER_TOO_SMALL;
  Header              = (LFA_STORE_HEADER *)StoreBytes ();

  Status = LfaStateStoreSave (&mMmst, (UINTN)StoreBytes (), sizeof (mStoreStorage), PlatformSave);
  UT_ASSERT_EQUAL (Status, EFI_ABORTED);
  UT_ASSERT_EQUAL (Header->Magic, 0);

  return UNIT_TEST_PASSED;
}

STATIC
VOID
BuildValidRestoreStore (
  VOID
  )
{
  LFA_STORE_HEADER  *Header;
  UINTN             Offset;
  UINT8             Data0[4];
  UINT8             Data1[8];

  Data0[0] = 0x10;
  Data0[1] = 0x11;
  Data0[2] = 0x12;
  Data0[3] = 0x13;
  SetMem (Data1, sizeof (Data1), 0x55);

  Offset  = sizeof (LFA_STORE_HEADER);
  Offset  = AppendStoreEntry (Offset, &gLfaRegionMapGuid, &mRegionMap, sizeof (mRegionMap));
  Offset  = AppendStoreEntry (Offset, &mProducerGuid0, Data0, sizeof (Data0));
  Offset  = AppendStoreEntry (Offset, &mProducerGuid1, Data1, sizeof (Data1));
  Header  = (LFA_STORE_HEADER *)StoreBytes ();
  *Header = (LFA_STORE_HEADER) {
    LFA_STORE_MAGIC,
    LFA_STORE_VERSION,
    3,
    (UINT32)Offset
  };
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRestoreCallsMatchingProducers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  *Payload0;
  UINT8  *Payload1;

  BuildValidRestoreStore ();
  mHandleCount = 2;

  LfaStateStoreRestore (&mMmst, (UINTN)StoreBytes (), sizeof (mStoreStorage));

  UT_ASSERT_EQUAL (mProducers[0].RestoreCallCount, 1);
  UT_ASSERT_EQUAL (mProducers[0].RestoreDataSize, 4);
  Payload0 = mProducers[0].RestoreData;
  UT_ASSERT_EQUAL (Payload0[0], 0x10);
  UT_ASSERT_EQUAL (Payload0[3], 0x13);

  UT_ASSERT_EQUAL (mProducers[1].RestoreCallCount, 1);
  UT_ASSERT_EQUAL (mProducers[1].RestoreDataSize, 8);
  Payload1 = mProducers[1].RestoreData;
  UT_ASSERT_EQUAL (Payload1[0], 0x55);
  UT_ASSERT_EQUAL (Payload1[7], 0x55);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRestoreSkipsMalformedStores (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  LFA_STORE_HEADER  *Header;
  LFA_STORE_ENTRY   *Entry;

  mHandleCount = 1;
  Header       = (LFA_STORE_HEADER *)StoreBytes ();

  LfaStateStoreRestore (&mMmst, (UINTN)StoreBytes (), sizeof (mStoreStorage));
  UT_ASSERT_EQUAL (mProducers[0].RestoreCallCount, 0);

  Header->Magic      = LFA_STORE_MAGIC;
  Header->Version    = LFA_STORE_VERSION;
  Header->EntryCount = 1;
  Header->TotalSize  = TEST_STORE_SIZE + 1;
  LfaStateStoreRestore (&mMmst, (UINTN)StoreBytes (), sizeof (mStoreStorage));
  UT_ASSERT_EQUAL (mProducers[0].RestoreCallCount, 0);

  Header->TotalSize = sizeof (*Header) + sizeof (*Entry);
  Entry             = FirstStoreEntry ();
  CopyGuid (&Entry->EntryGuid, &mProducerGuid0);
  Entry->DataSize = 4;
  LfaStateStoreRestore (&mMmst, (UINTN)StoreBytes (), sizeof (mStoreStorage));
  UT_ASSERT_EQUAL (mProducers[0].RestoreCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadRegionMapRejectsTruncatedPayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  LFA_STORE_HEADER  *Header;
  LFA_STORE_ENTRY   *Entry;
  LFA_REGION_MAP    ReadMap;

  Header             = (LFA_STORE_HEADER *)StoreBytes ();
  Header->Magic      = LFA_STORE_MAGIC;
  Header->Version    = LFA_STORE_VERSION;
  Header->EntryCount = 1;
  Header->TotalSize  = sizeof (*Header) + sizeof (*Entry);

  Entry = FirstStoreEntry ();
  CopyGuid (&Entry->EntryGuid, &gLfaRegionMapGuid);
  Entry->DataSize = sizeof (LFA_REGION_MAP);

  UT_ASSERT_FALSE (LfaStateStoreReadRegionMap ((UINTN)StoreBytes (), sizeof (mStoreStorage), &ReadMap));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadRegionMapCopiesValidPayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  LFA_STORE_HEADER  *Header;
  LFA_REGION_MAP    ReadMap;
  UINTN             Offset;

  Offset  = sizeof (LFA_STORE_HEADER);
  Offset  = AppendStoreEntry (Offset, &gLfaRegionMapGuid, &mRegionMap, sizeof (mRegionMap));
  Header  = (LFA_STORE_HEADER *)StoreBytes ();
  *Header = (LFA_STORE_HEADER) {
    LFA_STORE_MAGIC,
    LFA_STORE_VERSION,
    1,
    (UINT32)Offset
  };

  UT_ASSERT_TRUE (LfaStateStoreReadRegionMap ((UINTN)StoreBytes (), sizeof (mStoreStorage), &ReadMap));
  UT_ASSERT_MEM_EQUAL (&ReadMap, &mRegionMap, sizeof (mRegionMap));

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
             "LfaStateStoreLib",
             "StandaloneMm.Library.LfaStateStoreLib",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "save rejects missing store", "SaveMissingStore", TestSaveRejectsMissingStore, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "save invalidates small store", "SaveSmallStore", TestSaveInvalidatesSmallStore, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "save writes region map without producers", "SaveRegionOnly", TestSaveWritesRegionMapWithoutProducers, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "save skips failing producers", "SaveSkipsFailing", TestSaveSkipsFailingProducers, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "save aborts on producer overcommit", "SaveOvercommit", TestSaveAbortsOnOvercommit, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "save rejects oversize producer payload", "SaveOversize", TestSaveRejectsOversizeProducerPayload, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "save aborts on locate handle failure", "SaveLocateFail", TestSaveAbortsOnLocateHandleFailure, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "restore calls matching producers", "RestoreMatching", TestRestoreCallsMatchingProducers, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "restore skips malformed stores", "RestoreMalformed", TestRestoreSkipsMalformedStores, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "region map rejects truncated payload", "ReadMapTruncated", TestReadRegionMapRejectsTruncatedPayload, LfaStateStoreUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "region map copies valid payload", "ReadMapValid", TestReadRegionMapCopiesValidPayload, LfaStateStoreUnitTestSetup, NULL, NULL);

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
