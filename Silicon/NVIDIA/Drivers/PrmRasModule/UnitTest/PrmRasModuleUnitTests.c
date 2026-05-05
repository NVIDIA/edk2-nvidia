/** @file

  Host-based unit tests for PrmRasModule.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PrmContextBuffer.h>
#include <PrmDataBuffer.h>
#include <Uefi.h>
#include <Guid/EventGroup.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/FwPartitionProtocol.h>

#include "../PrmRasModule.h"

#define UNIT_TEST_NAME     "PrmRasModule Unit Tests"
#define UNIT_TEST_VERSION  "1.0"
#define UNIT_TEST_HANDLES  3

typedef struct {
  PRM_DATA_BUFFER_HEADER                       Header;
  PRM_RAS_MODULE_STATIC_DATA_CONTEXT_BUFFER    RasData;
} TEST_PRM_DATA_BUFFER;

STATIC TEST_PRM_DATA_BUFFER          mDataBuffer;
STATIC PRM_CONTEXT_BUFFER            mContextBuffer;
STATIC FW_PARTITION_ATTRIBUTES       mAttributes;
STATIC EFI_STATUS                    mGetAttributesStatus;
STATIC EFI_STATUS                    mPrmReadStatus;
STATIC UINTN                         mGetAttributesCallCount;
STATIC UINTN                         mPrmReadCallCount;
STATIC UINT64                        mLastReadOffset;
STATIC UINTN                         mLastReadBytes;
STATIC VOID                          *mLastReadBuffer;
STATIC NVIDIA_FW_PARTITION_PROTOCOL  *mLastReadProtocol;
STATIC NVIDIA_FW_PARTITION_PROTOCOL  mRasPartition;
STATIC NVIDIA_FW_PARTITION_PROTOCOL  mCmetPartition;
STATIC NVIDIA_FW_PARTITION_PROTOCOL  mEbvPartition;
STATIC EFI_STATUS                    mLocateHandleBufferStatus;
STATIC UINTN                         mHandleCount;
STATIC NVIDIA_FW_PARTITION_PROTOCOL  *mHandleProtocols[UNIT_TEST_HANDLES];
STATIC UINTN                         mLocateHandleBufferCallCount;
STATIC UINTN                         mHandleProtocolCallCount;
STATIC EFI_STATUS                    mCreateEventExStatus;
STATIC UINTN                         mCreateEventExCallCount;
STATIC EFI_EVENT                     mCreatedEvent;
STATIC EFI_EVENT                     mVirtualAddressEvent;
STATIC EFI_STATUS                    mConvertPointerStatus;
STATIC UINTN                         mConvertPointerCallCount;

#include "../PrmRasModule.c"

STATIC
EFI_STATUS
EFIAPI
UnitTestGetAttributes (
  IN  NVIDIA_FW_PARTITION_PROTOCOL  *This,
  OUT FW_PARTITION_ATTRIBUTES       *Attributes
  )
{
  mGetAttributesCallCount++;
  assert_non_null (This);
  assert_non_null (Attributes);

  if (EFI_ERROR (mGetAttributesStatus)) {
    return mGetAttributesStatus;
  }

  CopyMem (Attributes, &mAttributes, sizeof (*Attributes));
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestPrmRead (
  IN  NVIDIA_FW_PARTITION_PROTOCOL  *This,
  IN  UINT64                        Offset,
  IN  UINTN                         Bytes,
  OUT VOID                          *Buffer
  )
{
  mPrmReadCallCount++;
  mLastReadProtocol = This;
  mLastReadOffset   = Offset;
  mLastReadBytes    = Bytes;
  mLastReadBuffer   = Buffer;

  if (EFI_ERROR (mPrmReadStatus)) {
    return mPrmReadStatus;
  }

  SetMem (Buffer, Bytes, 0x5A);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
EfiConvertPointer (
  IN UINTN  DebugDisposition,
  IN VOID   **Address
  )
{
  mConvertPointerCallCount++;
  assert_int_equal (DebugDisposition, 0);
  assert_non_null (Address);

  return mConvertPointerStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateHandleBuffer (
  IN  EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN  EFI_GUID                *Protocol OPTIONAL,
  IN  VOID                    *SearchKey OPTIONAL,
  OUT UINTN                   *NoHandles,
  OUT EFI_HANDLE              **Buffer
  )
{
  EFI_HANDLE  *Handles;
  UINTN       Index;

  mLocateHandleBufferCallCount++;
  assert_int_equal (SearchType, ByProtocol);
  assert_true (CompareGuid (Protocol, &gNVIDIAFwPartitionProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (NoHandles);
  assert_non_null (Buffer);

  if (EFI_ERROR (mLocateHandleBufferStatus)) {
    return mLocateHandleBufferStatus;
  }

  *NoHandles = mHandleCount;
  if (mHandleCount == 0) {
    *Buffer = NULL;
    return EFI_SUCCESS;
  }

  Handles = AllocatePool (sizeof (*Handles) * mHandleCount);
  assert_non_null (Handles);
  for (Index = 0; Index < mHandleCount; Index++) {
    Handles[Index] = (EFI_HANDLE)(UINTN)(Index + 1);
  }

  *Buffer = Handles;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  UINTN  Index;

  mHandleProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gNVIDIAFwPartitionProtocolGuid));
  assert_non_null (Interface);

  Index = (UINTN)Handle - 1;
  assert_true (Index < mHandleCount);
  *Interface = mHandleProtocols[Index];
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCreateEventEx (
  IN       UINT32            Type,
  IN       EFI_TPL           NotifyTpl,
  IN       EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN CONST VOID              *NotifyContext OPTIONAL,
  IN CONST EFI_GUID          *EventGroup OPTIONAL,
  OUT      EFI_EVENT         *Event
  )
{
  mCreateEventExCallCount++;
  assert_int_equal (Type, EVT_NOTIFY_SIGNAL);
  assert_int_equal (NotifyTpl, TPL_NOTIFY);
  assert_ptr_equal (NotifyFunction, AddressChangeNotify);
  assert_null (NotifyContext);
  assert_true (CompareGuid (EventGroup, &gEfiEventVirtualAddressChangeGuid));
  assert_non_null (Event);

  if (EFI_ERROR (mCreateEventExStatus)) {
    return mCreateEventExStatus;
  }

  *Event        = mVirtualAddressEvent;
  mCreatedEvent = *Event;
  return EFI_SUCCESS;
}

STATIC
VOID
InitContextBuffer (
  IN UINT8   PartitionSelect,
  IN UINT64  Offset
  )
{
  ZeroMem (&mDataBuffer, sizeof (mDataBuffer));
  ZeroMem (&mContextBuffer, sizeof (mContextBuffer));

  mDataBuffer.Header.Signature    = PRM_DATA_BUFFER_HEADER_SIGNATURE;
  mDataBuffer.Header.Length       = sizeof (mDataBuffer);
  mContextBuffer.Signature        = PRM_CONTEXT_BUFFER_SIGNATURE;
  mContextBuffer.Version          = PRM_CONTEXT_BUFFER_INTERFACE_VERSION;
  mContextBuffer.StaticDataBuffer = (PRM_DATA_BUFFER *)&mDataBuffer;

  mDataBuffer.RasData.PartitionCommand.Select = PartitionSelect;
  mDataBuffer.RasData.PartitionCommand.Offset = Offset;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  UINTN  Index;

  ZeroMem (&mDataBuffer, sizeof (mDataBuffer));
  ZeroMem (&mContextBuffer, sizeof (mContextBuffer));
  ZeroMem (&mAttributes, sizeof (mAttributes));

  mAttributes.Bytes            = PRM_SPI_ACCESS_DATA_SIZE * 4;
  mAttributes.BlockSize        = 1;
  mAttributes.EraseBlockSize   = 1;
  mGetAttributesStatus         = EFI_SUCCESS;
  mPrmReadStatus               = EFI_SUCCESS;
  mGetAttributesCallCount      = 0;
  mPrmReadCallCount            = 0;
  mLastReadOffset              = 0;
  mLastReadBytes               = 0;
  mLastReadBuffer              = NULL;
  mLastReadProtocol            = NULL;
  mLocateHandleBufferStatus    = EFI_SUCCESS;
  mHandleCount                 = 0;
  mLocateHandleBufferCallCount = 0;
  mHandleProtocolCallCount     = 0;
  mCreateEventExStatus         = EFI_SUCCESS;
  mCreateEventExCallCount      = 0;
  mCreatedEvent                = NULL;
  mVirtualAddressEvent         = (EFI_EVENT)(UINTN)0xAABBCCDD;
  mConvertPointerStatus        = EFI_SUCCESS;
  mConvertPointerCallCount     = 0;
  MmRasFwPartition             = NULL;
  MmCmetFwPartition            = NULL;
  MmEbvFwPartition             = NULL;
  mAddressChangeEvent          = NULL;

  mRasPartition.PartitionName  = L"MM-RAS";
  mRasPartition.GetAttributes  = UnitTestGetAttributes;
  mRasPartition.PrmRead        = UnitTestPrmRead;
  mCmetPartition.PartitionName = L"MM-CMET";
  mCmetPartition.GetAttributes = UnitTestGetAttributes;
  mCmetPartition.PrmRead       = UnitTestPrmRead;
  mEbvPartition.PartitionName  = L"MM-EBV";
  mEbvPartition.GetAttributes  = UnitTestGetAttributes;
  mEbvPartition.PrmRead        = UnitTestPrmRead;

  for (Index = 0; Index < UNIT_TEST_HANDLES; Index++) {
    mHandleProtocols[Index] = NULL;
  }
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->LocateHandleBuffer = UnitTestLocateHandleBuffer;
  gBS->HandleProtocol     = UnitTestHandleProtocol;
  gBS->CreateEventEx      = UnitTestCreateEventEx;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsInvalidContext (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitContextBuffer (PRM_MM_RAS_PARTITION_OFFSET, 0);

  UT_ASSERT_STATUS_EQUAL (RasPrmHandler (NULL, NULL), EFI_INVALID_PARAMETER);

  mContextBuffer.StaticDataBuffer = NULL;
  UT_ASSERT_STATUS_EQUAL (
    RasPrmHandler (NULL, &mContextBuffer),
    EFI_INVALID_PARAMETER
    );

  mContextBuffer.StaticDataBuffer = (PRM_DATA_BUFFER *)&mDataBuffer;
  mContextBuffer.Signature        = 0;
  UT_ASSERT_STATUS_EQUAL (
    RasPrmHandler (NULL, &mContextBuffer),
    EFI_NOT_FOUND
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsMissingPartition (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitContextBuffer (PRM_MM_RAS_PARTITION_OFFSET, 0);

  UT_ASSERT_STATUS_EQUAL (
    RasPrmHandler (NULL, &mContextBuffer),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mGetAttributesCallCount, 0);
  UT_ASSERT_EQUAL (mPrmReadCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsEmptyPartition (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitContextBuffer (PRM_MM_RAS_PARTITION_OFFSET, 0);
  MmRasFwPartition  = &mRasPartition;
  mAttributes.Bytes = 0;

  UT_ASSERT_STATUS_EQUAL (
    RasPrmHandler (NULL, &mContextBuffer),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mGetAttributesCallCount, 1);
  UT_ASSERT_EQUAL (mPrmReadCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerAlignsAndReadsRasPartition (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitContextBuffer (PRM_MM_RAS_PARTITION_OFFSET, 0x12345);
  MmRasFwPartition = &mRasPartition;

  UT_ASSERT_NOT_EFI_ERROR (RasPrmHandler (NULL, &mContextBuffer));
  UT_ASSERT_EQUAL (mGetAttributesCallCount, 1);
  UT_ASSERT_EQUAL (mPrmReadCallCount, 1);
  UT_ASSERT_EQUAL (mLastReadProtocol, &mRasPartition);
  UT_ASSERT_EQUAL (mLastReadOffset, 0x10000);
  UT_ASSERT_EQUAL (mLastReadBytes, PRM_SPI_ACCESS_DATA_SIZE);
  UT_ASSERT_EQUAL (mLastReadBuffer, mDataBuffer.RasData.CperData);
  UT_ASSERT_EQUAL (mDataBuffer.RasData.DataSize, PRM_SPI_ACCESS_DATA_SIZE);
  UT_ASSERT_EQUAL (mDataBuffer.RasData.PartitionSize, mAttributes.Bytes);
  UT_ASSERT_EQUAL (mDataBuffer.RasData.CperData[0], 0x5A);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerSelectsCmetPartition (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitContextBuffer (PRM_MM_CMET_PARTITION_OFFSET, 0);
  MmCmetFwPartition = &mCmetPartition;

  UT_ASSERT_NOT_EFI_ERROR (RasPrmHandler (NULL, &mContextBuffer));
  UT_ASSERT_EQUAL (mLastReadProtocol, &mCmetPartition);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsOutOfRangeOffset (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitContextBuffer (PRM_MM_RAS_PARTITION_OFFSET, PRM_SPI_ACCESS_DATA_SIZE);
  MmRasFwPartition  = &mRasPartition;
  mAttributes.Bytes = PRM_SPI_ACCESS_DATA_SIZE;

  UT_ASSERT_STATUS_EQUAL (
    RasPrmHandler (NULL, &mContextBuffer),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mPrmReadCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerReturnsAbortedOnReadFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitContextBuffer (PRM_MM_RAS_PARTITION_OFFSET, 0);
  MmRasFwPartition = &mRasPartition;
  mPrmReadStatus   = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    RasPrmHandler (NULL, &mContextBuffer),
    EFI_ABORTED
    );
  UT_ASSERT_EQUAL (mPrmReadCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeFindsPartitionsAndRegistersEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHandleCount        = 3;
  mHandleProtocols[0] = &mRasPartition;
  mHandleProtocols[1] = &mCmetPartition;
  mHandleProtocols[2] = &mEbvPartition;

  UT_ASSERT_NOT_EFI_ERROR (PrmRasModuleInit (NULL, NULL));
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 3);
  UT_ASSERT_EQUAL (mCreateEventExCallCount, 1);
  UT_ASSERT_EQUAL (MmRasFwPartition, &mRasPartition);
  UT_ASSERT_EQUAL (MmCmetFwPartition, &mCmetPartition);
  UT_ASSERT_EQUAL (MmEbvFwPartition, &mEbvPartition);
  UT_ASSERT_EQUAL (mAddressChangeEvent, mVirtualAddressEvent);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRequiresRasPartition (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHandleCount        = 1;
  mHandleProtocols[0] = &mCmetPartition;

  UT_ASSERT_STATUS_EQUAL (PrmRasModuleInit (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventExCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAddressChangeConvertsPartitions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MmRasFwPartition  = &mRasPartition;
  MmCmetFwPartition = &mCmetPartition;
  MmEbvFwPartition  = &mEbvPartition;

  AddressChangeNotify (NULL, NULL);
  UT_ASSERT_EQUAL (mConvertPointerCallCount, 3);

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
             "PRM RAS module",
             "PrmRasModule",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Reject invalid context buffers",
    "InvalidContext",
    TestHandlerRejectsInvalidContext,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject a missing selected partition",
    "MissingPartition",
    TestHandlerRejectsMissingPartition,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject an empty partition",
    "EmptyPartition",
    TestHandlerRejectsEmptyPartition,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Align and read the MM-RAS partition",
    "ReadRasPartition",
    TestHandlerAlignsAndReadsRasPartition,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Select the MM-CMET partition",
    "ReadCmetPartition",
    TestHandlerSelectsCmetPartition,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject an out-of-range partition offset",
    "OutOfRangeOffset",
    TestHandlerRejectsOutOfRangeOffset,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return aborted when PRM read fails",
    "ReadFailure",
    TestHandlerReturnsAbortedOnReadFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Find partitions and register VA-change event",
    "InitializePartitions",
    TestInitializeFindsPartitionsAndRegistersEvent,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Require the MM-RAS partition at init",
    "InitializeRequiresRas",
    TestInitializeRequiresRasPartition,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Convert partition pointers on VA change",
    "AddressChange",
    TestAddressChangeConvertsPartitions,
    TestSetup,
    TestTeardown,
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
