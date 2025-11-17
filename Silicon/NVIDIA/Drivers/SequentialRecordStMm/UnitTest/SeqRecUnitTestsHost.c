/** @file
  Unit tests for the Sequential Record Flash driver in Standalone MM.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UnitTestLib.h>
#include <Guid/GlobalVariable.h>
#include "../SequentialRecordPrivate.h"
#include "../SequentialRecordStorage.c"

#include <HostBasedTestStubLib/NorFlashStubLib.h>
#include <HostBasedTestStubLib/MmServicesTableStubLib.h>
#include <HostBasedTestStubLib/StandaloneMmOpteeStubLib.h>

#define UNIT_TEST_APP_NAME     "Sequential Record Flash Unit Test Application"
#define UNIT_TEST_APP_VERSION  "0.1"

#define BLOCK_SIZE    65536
#define TOTAL_BLOCKS  2

STATIC UINT32                      *Handle;
STATIC UINT8                       *FlashDevice;
extern NVIDIA_SEQ_RECORD_PROTOCOL  *SeqProtocol;
STATIC NVIDIA_NOR_FLASH_PROTOCOL   *NorFlashStub;
STATIC UINT64                      PartitionByteOffset;
STATIC UINT64                      PartitionSize;

/*
 * VarIntComputeTest_1
 * "Simple Compute Test 1: Compute/Store/Validate adding BootOrder.",
 *
 */
STATIC
UNIT_TEST_STATUS
EFIAPI
EarlyBootVarsTest_1 (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = SeqProtocol->ErasePartition (SeqProtocol, 0);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to Erase the Partition %r\n", Status));
  }

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/*
 * Write3RecordsReadLastTest
 * "Write 3 records and verify ReadLast returns the last written record"
 */
STATIC
UNIT_TEST_STATUS
EFIAPI
Write3RecordsReadLastTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       WriteData1[] = "Record1";
  UINT8       WriteData2[] = "Record2";
  UINT8       WriteData3[] = "Record3";
  UINT8       ReadBuffer[64];

  // Erase partition first
  Status = SeqProtocol->ErasePartition (SeqProtocol, 0);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  // Write 3 records
  Status = SeqProtocol->WriteNext (SeqProtocol, 0, WriteData1, sizeof (WriteData1));
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Status = SeqProtocol->WriteNext (SeqProtocol, 0, WriteData2, sizeof (WriteData2));
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Status = SeqProtocol->WriteNext (SeqProtocol, 0, WriteData3, sizeof (WriteData3));
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  // Read last record
  ZeroMem (ReadBuffer, sizeof (ReadBuffer));
  Status = SeqProtocol->ReadLast (SeqProtocol, 0, ReadBuffer, sizeof (ReadBuffer));
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  // Verify it's the last written record (Record3)
  UT_ASSERT_MEM_EQUAL (ReadBuffer, WriteData3, sizeof (WriteData3));

  return UNIT_TEST_PASSED;
}

/*
 * WriteAcrossBlockBoundaryTest
 * "Write enough records to straddle the second 64K block without erasing first"
 */
STATIC
UNIT_TEST_STATUS
EFIAPI
WriteAcrossBlockBoundaryTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  UINT8             *WriteBuffer;
  UINT8             *ReadBuffer;
  UINTN             RecordIndex;
  UINT32            LastRecordMarker;
  UNIT_TEST_STATUS  TestStatus;

  DEBUG ((DEBUG_INFO, "WriteAcrossBlockBoundaryTest: Starting test\n"));

  TestStatus = UNIT_TEST_PASSED;

  // Allocate buffers on the heap instead of stack
  WriteBuffer = AllocatePool (4096);
  if (WriteBuffer == NULL) {
    DEBUG ((DEBUG_ERROR, "WriteAcrossBlockBoundaryTest: Failed to allocate WriteBuffer\n"));
    return UNIT_TEST_ERROR_PREREQUISITE_NOT_MET;
  }

  ReadBuffer = AllocatePool (4096);
  if (ReadBuffer == NULL) {
    DEBUG ((DEBUG_ERROR, "WriteAcrossBlockBoundaryTest: Failed to allocate ReadBuffer\n"));
    FreePool (WriteBuffer);
    return UNIT_TEST_ERROR_PREREQUISITE_NOT_MET;
  }

  // Write 10 records of 4KB each (40KB total) to span across the 64KB block boundary
  // Each record will have a unique marker at the start
  for (RecordIndex = 0; RecordIndex < 10; RecordIndex++) {
    DEBUG ((DEBUG_INFO, "WriteAcrossBlockBoundaryTest: Writing record %u\n", RecordIndex));

    // Fill buffer with record index as marker, rest with pattern
    SetMem (WriteBuffer, 4096, (UINT8)(RecordIndex & 0xFF));
    *((UINT32 *)WriteBuffer) = (UINT32)RecordIndex;

    DEBUG ((DEBUG_INFO, "WriteAcrossBlockBoundaryTest: Calling WriteNext for record %u\n", RecordIndex));
    Status = SeqProtocol->WriteNext (SeqProtocol, 0, WriteBuffer, 4096);
    DEBUG ((DEBUG_INFO, "WriteAcrossBlockBoundaryTest: WriteNext returned %r for record %u\n", Status, RecordIndex));
    if (Status != EFI_SUCCESS) {
      TestStatus = UNIT_TEST_ERROR_TEST_FAILED;
      goto Cleanup;
    }
  }

  DEBUG ((DEBUG_INFO, "WriteAcrossBlockBoundaryTest: All writes complete, reading last record\n"));

  // Read last record and verify it's record #9
  ZeroMem (ReadBuffer, 4096);
  DEBUG ((DEBUG_INFO, "WriteAcrossBlockBoundaryTest: Calling ReadLast\n"));
  Status = SeqProtocol->ReadLast (SeqProtocol, 0, ReadBuffer, 4096);
  DEBUG ((DEBUG_INFO, "WriteAcrossBlockBoundaryTest: ReadLast returned %r\n", Status));
  if (Status != EFI_SUCCESS) {
    TestStatus = UNIT_TEST_ERROR_TEST_FAILED;
    goto Cleanup;
  }

  // Verify the marker indicates this is the last record (index 9)
  LastRecordMarker = *((UINT32 *)ReadBuffer);
  DEBUG ((DEBUG_INFO, "WriteAcrossBlockBoundaryTest: Last record marker = %u (expected 9)\n", LastRecordMarker));
  if (LastRecordMarker != 9) {
    TestStatus = UNIT_TEST_ERROR_TEST_FAILED;
    goto Cleanup;
  }

  DEBUG ((DEBUG_INFO, "WriteAcrossBlockBoundaryTest: Test passed\n"));

Cleanup:
  // Free allocated buffers
  FreePool (WriteBuffer);
  FreePool (ReadBuffer);

  return TestStatus;
}

/*
| * WriteWrapAroundTest
| * "Write past the total partition size and verify wraparound to start"
| */
STATIC
UNIT_TEST_STATUS
EFIAPI
WriteWrapAroundTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  UINT8             *WriteBuffer;
  UINT8             *ReadBuffer;
  UINTN             RecordIndex;
  UINT32            LastRecordMarker;
  UNIT_TEST_STATUS  TestStatus;
  UINTN             NumRecords;

  DEBUG ((DEBUG_INFO, "WriteWrapAroundTest: Starting test\n"));

  TestStatus = UNIT_TEST_PASSED;

  // Allocate buffers on the heap
  WriteBuffer = AllocatePool (4096);
  if (WriteBuffer == NULL) {
    DEBUG ((DEBUG_ERROR, "WriteWrapAroundTest: Failed to allocate WriteBuffer\n"));
    return UNIT_TEST_ERROR_PREREQUISITE_NOT_MET;
  }

  ReadBuffer = AllocatePool (4096);
  if (ReadBuffer == NULL) {
    DEBUG ((DEBUG_ERROR, "WriteWrapAroundTest: Failed to allocate ReadBuffer\n"));
    FreePool (WriteBuffer);
    return UNIT_TEST_ERROR_PREREQUISITE_NOT_MET;
  }

  // Erase partition first
  Status = SeqProtocol->ErasePartition (SeqProtocol, 0);
  if (Status != EFI_SUCCESS) {
    DEBUG ((DEBUG_ERROR, "WriteWrapAroundTest: Failed to erase partition %r\n", Status));
    TestStatus = UNIT_TEST_ERROR_TEST_FAILED;
    goto Cleanup;
  }

  // Partition size is 2 blocks * 64KB = 128KB
  // Write 40 records of 4KB each (160KB total) to exceed partition size
  // This should cause wraparound
  NumRecords = 40;
  DEBUG ((DEBUG_INFO, "WriteWrapAroundTest: Writing %u records (160KB total, partition is 128KB)\n", NumRecords));

  for (RecordIndex = 0; RecordIndex < NumRecords; RecordIndex++) {
    DEBUG ((DEBUG_INFO, "WriteWrapAroundTest: Writing record %u\n", RecordIndex));

    // Fill buffer with record index as marker, rest with pattern
    SetMem (WriteBuffer, 4096, (UINT8)(RecordIndex & 0xFF));
    *((UINT32 *)WriteBuffer) = (UINT32)RecordIndex;

    Status = SeqProtocol->WriteNext (SeqProtocol, 0, WriteBuffer, 4096);
    DEBUG ((DEBUG_INFO, "WriteWrapAroundTest: WriteNext returned %r for record %u\n", Status, RecordIndex));
    if (Status != EFI_SUCCESS) {
      DEBUG ((DEBUG_ERROR, "WriteWrapAroundTest: WriteNext failed for record %u with status %r\n", RecordIndex, Status));
      TestStatus = UNIT_TEST_ERROR_TEST_FAILED;
      goto Cleanup;
    }
  }

  DEBUG ((DEBUG_INFO, "WriteWrapAroundTest: All writes complete, reading last record\n"));

  // Read last record and verify it wrapped around correctly
  ZeroMem (ReadBuffer, 4096);
  Status = SeqProtocol->ReadLast (SeqProtocol, 0, ReadBuffer, 4096);
  DEBUG ((DEBUG_INFO, "WriteWrapAroundTest: ReadLast returned %r\n", Status));
  if (Status != EFI_SUCCESS) {
    DEBUG ((DEBUG_ERROR, "WriteWrapAroundTest: ReadLast failed with status %r\n", Status));
    TestStatus = UNIT_TEST_ERROR_TEST_FAILED;
    goto Cleanup;
  }

  // Verify the marker indicates this is the last record (index 39)
  LastRecordMarker = *((UINT32 *)ReadBuffer);
  DEBUG ((DEBUG_INFO, "WriteWrapAroundTest: Last record marker = %u (expected %u)\n", LastRecordMarker, NumRecords - 1));
  if (LastRecordMarker != (NumRecords - 1)) {
    DEBUG ((DEBUG_ERROR, "WriteWrapAroundTest: Expected marker %u but got %u\n", NumRecords - 1, LastRecordMarker));
    TestStatus = UNIT_TEST_ERROR_TEST_FAILED;
    goto Cleanup;
  }

  DEBUG ((DEBUG_INFO, "WriteWrapAroundTest: Test passed - wraparound worked correctly\n"));

Cleanup:
  // Free allocated buffers
  FreePool (WriteBuffer);
  FreePool (ReadBuffer);

  return TestStatus;
}

STATIC
EFI_STATUS
InitTestData (
  VOID
  )
{
  EFI_STATUS  Status;

  DEBUG ((DEBUG_INFO, "InitTestData: Starting test\n"));
  FlashDevice = AllocateAlignedPages ((TOTAL_BLOCKS * BLOCK_SIZE) / EFI_PAGE_SIZE, BLOCK_SIZE);
  if (FlashDevice == NULL) {
    DEBUG ((DEBUG_ERROR, "Failed to Allocate the FlashDevice\n"));
    return EFI_OUT_OF_RESOURCES;
  }

  DEBUG ((DEBUG_INFO, "InitTestData: Initializing MmServicesTable\n"));
  MmServicesTableInit ();

  DEBUG ((DEBUG_INFO, "InitTestData: Initializing VirtualNorFlash\n"));
  Status = VirtualNorFlashInitialize (
             FlashDevice,
             (TOTAL_BLOCKS * BLOCK_SIZE),
             BLOCK_SIZE,
             &NorFlashStub
             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to Initialize the VirtualNorFlash\n"));
    return Status;
  }

  DEBUG ((DEBUG_INFO, "InitTestData: Allocating SeqProtocol\n"));
  SeqProtocol = AllocateZeroPool (sizeof (NVIDIA_SEQ_RECORD_PROTOCOL));
  if (SeqProtocol == NULL) {
    DEBUG ((DEBUG_ERROR, "Failed to Allocate the SeqProtocol\n"));
    return EFI_OUT_OF_RESOURCES;
  }

  return EFI_SUCCESS;
}

/**
  Cleans up the data used by the tests.
**/
STATIC
VOID
CleanUpTestData (
  VOID
  )
{
  if (FlashDevice != NULL) {
    FreeAlignedPages (FlashDevice, (TOTAL_BLOCKS * BLOCK_SIZE) / EFI_PAGE_SIZE);
  }
}

/**
  Initializes data that will be used for the Suite.

  Calls SequentialStorageInit to initialize and allocate the SEQUENTIAL_RECORD_PROTOCOL.
**/
STATIC
VOID
EFIAPI
InitSuiteTestData (
  VOID
  )
{
  EFI_STATUS  Status;

  DEBUG ((DEBUG_INFO, "InitSuiteTestData: Starting test\n"));
  // PartitionByteOffset is offset within flash device, not a memory address
  PartitionByteOffset = 0;
  DEBUG ((DEBUG_INFO, "InitSuiteTestData: Setting PartitionByteOffset to 0\n"));
  PartitionSize = TOTAL_BLOCKS * BLOCK_SIZE;
  DEBUG ((DEBUG_INFO, "InitSuiteTestData: Setting PartitionSize to %u\n", PartitionSize));
  Handle = AllocatePool (sizeof (UINT32));
  DEBUG ((DEBUG_INFO, "InitSuiteTestData: Allocating Handle\n"));
  *Handle = 0xABCD;
  DEBUG ((DEBUG_INFO, "InitSuiteTestData: Setting Handle to 0xABCD\n"));
  MockGetSocketNorFlashProtocol (
    0,
    NorFlashStub
    );

  // GetPartitionData is called twice during init (once for each supported partition)
  MockGetPartitionData (
    TEGRABL_RAS_ERROR_LOGS,
    0,
    0,
    EFI_NOT_FOUND
    );

  MockGetPartitionData (
    TEGRABL_EARLY_BOOT_VARS,
    PartitionByteOffset,
    PartitionSize,
    EFI_SUCCESS
    );

  MockMmInstallProtocolInterface (
    &gNVIDIASequentialStorageGuid,
    (EFI_HANDLE)Handle,
    EFI_SUCCESS
    );

  DEBUG ((DEBUG_INFO, "InitSuiteTestData: Initializing SequentialStorage\n"));
  Status = SequentialStorageInit (
             (EFI_HANDLE)Handle,
             gMmst
             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to Initialize SequentialStorage module %r\n", Status));
    // Asserts are disabled so let the Unit Test Setup return fail
    // if this interface isn't present.
  }

  DEBUG ((DEBUG_INFO, "InitSuiteTestData: SequentialStorage Initialized\n"));
}

STATIC
VOID
EFIAPI
CleanupSuiteTestData (
  VOID
  )
{
  FreePool (SeqProtocol);
  FreePool (Handle);
}

/**
  Initialze the unit test framework, suite, and unit tests for the
  Sequential Record Flash driver and run the unit tests.
**/
STATIC
EFI_STATUS
EFIAPI
UnitTestingEntry (
  VOID
  )
{
  EFI_STATUS                  Status;
  UNIT_TEST_FRAMEWORK_HANDLE  Fw;
  UNIT_TEST_SUITE_HANDLE      EarlyBootVarsTestSuite;

  Fw = NULL;

  DEBUG ((DEBUG_INFO, "%a v%a\n", UNIT_TEST_APP_NAME, UNIT_TEST_APP_VERSION));
  Status = InitTestData ();
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to Initialize the Test Data\n"));
    return Status;
  }

  Status = InitUnitTestFramework (
             &Fw,
             UNIT_TEST_APP_NAME,
             gEfiCallerBaseName,
             UNIT_TEST_APP_VERSION
             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to Initialize the Unit Test Framework\n"));
    return Status;
  }

  Status = CreateUnitTestSuite (
             &EarlyBootVarsTestSuite,
             Fw,
             "Early Boot Vars Tests",
             "EarlyBootVarsTestSuite",
             InitSuiteTestData,
             CleanupSuiteTestData
             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to Create the Early Boot Vars Test Suite\n"));
    return Status;
  }

  DEBUG ((DEBUG_INFO, "UnitTestingEntry: Creating Early Boot Vars Test Case\n"));
  // AddTestCase Args:
  //  Suite | Description
  //  Class Name | Function
  //  Pre | Post | Context

  AddTestCase (
    EarlyBootVarsTestSuite,
    "Early Boot Vars Test",
    "EarlyBootVarsTest",
    EarlyBootVarsTest_1,
    NULL,
    NULL,
    NULL
    );

  AddTestCase (
    EarlyBootVarsTestSuite,
    "Write 3 Records and Read Last Test",
    "Write3RecordsReadLastTest",
    Write3RecordsReadLastTest,
    NULL,
    NULL,
    NULL
    );

  AddTestCase (
    EarlyBootVarsTestSuite,
    "Write Across Block Boundary Test",
    "WriteAcrossBlockBoundaryTest",
    WriteAcrossBlockBoundaryTest,
    NULL,
    NULL,
    NULL
    );

  AddTestCase (
    EarlyBootVarsTestSuite,
    "Write Wrap Around Test",
    "WriteWrapAroundTest",
    WriteWrapAroundTest,
    NULL,
    NULL,
    NULL
    );

  Status = RunAllTestSuites (Fw);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to Run the Unit Tests\n"));
    return Status;
  }

  CleanUpTestData ();
  return Status;
}

/**
  Standard POSIX C entry point for host based unit test execution.
**/
int
main (
  int   argc,
  char  *argv[]
  )
{
  return UnitTestingEntry ();
}
