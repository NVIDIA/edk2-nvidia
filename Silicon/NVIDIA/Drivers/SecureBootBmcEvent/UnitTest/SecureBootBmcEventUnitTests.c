/** @file

  Host-based unit tests for SecureBootBmcEvent.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <UefiSecureBoot.h>
#include <ConfigurationManagerObject.h>
#include <Guid/ImageAuthentication.h>
#include <Guid/NVIDIATokenSpaceGuid.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/ReportStatusCodeLib.h>
#include <NVIDIAStatusCodes.h>
#include <OemStatusCodes.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/ConfigurationManagerProtocol.h>
#include <Protocol/PciIo.h>

#define UNIT_TEST_NAME     "SecureBootBmcEvent Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define UNIT_TEST_READY_TO_BOOT_EVENT       ((EFI_EVENT)(UINTN)0xB5001001)
#define UNIT_TEST_PCI_HANDLE                ((EFI_HANDLE)(UINTN)0xB5001002)
#define UNIT_TEST_REPORT_DATA_SIZE          256
#define UNIT_TEST_MAX_REPORTS               8
#define UNIT_TEST_MAX_GET_VARIABLE_BUFFERS  8
#define UNIT_TEST_FILE_PATH_CHARS           32

typedef struct {
  EFI_STATUS_CODE_TYPE     Type;
  EFI_STATUS_CODE_VALUE    Value;
  UINTN                    DataSize;
  CHAR8                    Data[UNIT_TEST_REPORT_DATA_SIZE];
} UNIT_TEST_STATUS_CODE_REPORT;

typedef struct {
  EFI_DEVICE_PATH_PROTOCOL    Header;
  CHAR16                      PathName[UNIT_TEST_FILE_PATH_CHARS];
  EFI_DEVICE_PATH_PROTOCOL    End;
} UNIT_TEST_FILE_DEVICE_PATH;

STATIC BOOLEAN                               mSecureBootEnabled;
STATIC UINTN                                 mSecureBootEnabledCallCount;
STATIC EFI_STATUS                            mGetVariable2Status;
STATIC UINT8                                 mGetVariable2Data[4];
STATIC UINTN                                 mGetVariable2DataSize;
STATIC BOOLEAN                               mGetVariable2ReturnNull;
STATIC UINTN                                 mGetVariable2CallCount;
STATIC VOID                                  *mGetVariable2Buffers[UNIT_TEST_MAX_GET_VARIABLE_BUFFERS];
STATIC UINTN                                 mGetVariable2BufferCount;
STATIC EFI_STATUS                            mSetVariableStatus;
STATIC UINTN                                 mSetVariableCallCount;
STATIC UINT32                                mLastSetVariableAttributes;
STATIC UINTN                                 mLastSetVariableSize;
STATIC UINT8                                 mLastSetVariableData[4];
STATIC EFI_STATUS                            mReportStatus;
STATIC UINTN                                 mReportCallCount;
STATIC UNIT_TEST_STATUS_CODE_REPORT          mReports[UNIT_TEST_MAX_REPORTS];
STATIC EFI_STATUS                            mConfigTableStatus;
STATIC VOID                                  *mImageExecutionTable;
STATIC UINTN                                 mGetConfigTableCallCount;
STATIC EFI_STATUS                            mReadyToBootCreateStatus;
STATIC UINTN                                 mReadyToBootCreateCallCount;
STATIC EFI_EVENT_NOTIFY                      mReadyToBootNotify;
STATIC EFI_EVENT                             mReadyToBootEvent;
STATIC EFI_STATUS                            mLocateCfgMgrStatus;
STATIC UINTN                                 mLocateCfgMgrCallCount;
STATIC EFI_STATUS                            mCfgGetObjectStatus;
STATIC UINTN                                 mCfgGetObjectCallCount;
STATIC BOOLEAN                               mCfgGetObjectInvalidId;
STATIC UINT32                                mCfgGetObjectSizeOverride;
STATIC EDKII_CONFIGURATION_MANAGER_PROTOCOL  mUnitTestCfgMgrProtocol;
STATIC CM_SMBIOS_SYSTEM_SLOTS_INFO           mUnitTestSystemSlots[2];
STATIC EFI_STATUS                            mLocateDevicePathStatus;
STATIC UINTN                                 mLocateDevicePathCallCount;
STATIC EFI_STATUS                            mHandleProtocolStatus;
STATIC UINTN                                 mHandleProtocolCallCount;
STATIC EFI_STATUS                            mPciGetLocationStatus;
STATIC UINTN                                 mPciGetLocationCallCount;
STATIC UINTN                                 mPciSegment;
STATIC UINTN                                 mPciBus;
STATIC UINTN                                 mPciDevice;
STATIC UINTN                                 mPciFunction;
STATIC EFI_PCI_IO_PROTOCOL                   mUnitTestPciIoProtocol;

VOID
EFIAPI
SecureBootReadyToBootCallback (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestReportStatusCodeWithExtendedData (
  IN EFI_STATUS_CODE_TYPE   Type,
  IN EFI_STATUS_CODE_VALUE  Value,
  IN CONST VOID             *ExtendedData,
  IN UINTN                  ExtendedDataSize
  )
{
  UNIT_TEST_STATUS_CODE_REPORT  *Report;
  UINTN                         CopySize;

  assert_true (mReportCallCount < ARRAY_SIZE (mReports));

  Report           = &mReports[mReportCallCount++];
  Report->Type     = Type;
  Report->Value    = Value;
  Report->DataSize = ExtendedDataSize;

  ZeroMem (Report->Data, sizeof (Report->Data));
  CopySize = MIN (ExtendedDataSize, sizeof (Report->Data));
  if ((ExtendedData != NULL) && (CopySize != 0)) {
    CopyMem (Report->Data, ExtendedData, CopySize);
  }

  return mReportStatus;
}

#undef REPORT_STATUS_CODE_WITH_EXTENDED_DATA
#define REPORT_STATUS_CODE_WITH_EXTENDED_DATA(Type, Value, ExtendedData, ExtendedDataSize) \
  UnitTestReportStatusCodeWithExtendedData (                                              \
    Type,                                                                                 \
    Value,                                                                                \
    ExtendedData,                                                                         \
    ExtendedDataSize                                                                      \
    )

#undef ASSERT_EFI_ERROR
#define ASSERT_EFI_ERROR(StatusParameter)  ((VOID)(StatusParameter))

BOOLEAN
EFIAPI
IsSecureBootEnabled (
  VOID
  )
{
  mSecureBootEnabledCallCount++;
  return mSecureBootEnabled;
}

EFI_STATUS
EFIAPI
GetVariable2 (
  IN CONST CHAR16    *Name,
  IN CONST EFI_GUID  *Guid,
  OUT VOID           **Value,
  OUT UINTN          *Size OPTIONAL
  )
{
  VOID  *Buffer;

  mGetVariable2CallCount++;
  assert_non_null (Name);
  assert_non_null (Guid);
  assert_non_null (Value);
  assert_int_equal (StrCmp (Name, L"SecureBootLastMode"), 0);
  assert_true (CompareGuid (Guid, &gNVIDIATokenSpaceGuid));

  *Value = NULL;
  if (Size != NULL) {
    *Size = mGetVariable2DataSize;
  }

  if (EFI_ERROR (mGetVariable2Status)) {
    return mGetVariable2Status;
  }

  if (mGetVariable2ReturnNull) {
    return EFI_SUCCESS;
  }

  Buffer = AllocateCopyPool (mGetVariable2DataSize, mGetVariable2Data);
  assert_non_null (Buffer);
  assert_true (mGetVariable2BufferCount < ARRAY_SIZE (mGetVariable2Buffers));

  mGetVariable2Buffers[mGetVariable2BufferCount++] = Buffer;
  *Value                                           = Buffer;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
EfiGetSystemConfigurationTable (
  IN  EFI_GUID  *TableGuid,
  OUT VOID      **Table
  )
{
  mGetConfigTableCallCount++;
  assert_non_null (TableGuid);
  assert_non_null (Table);
  assert_true (CompareGuid (TableGuid, &gEfiImageSecurityDatabaseGuid));

  *Table = NULL;
  if (EFI_ERROR (mConfigTableStatus)) {
    return mConfigTableStatus;
  }

  *Table = mImageExecutionTable;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
EfiCreateEventReadyToBootEx (
  IN EFI_TPL           NotifyTpl,
  IN EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN VOID              *NotifyContext OPTIONAL,
  OUT EFI_EVENT        *ReadyToBootEvent
  )
{
  mReadyToBootCreateCallCount++;
  assert_int_equal (NotifyTpl, TPL_CALLBACK);
  assert_ptr_equal (NotifyFunction, SecureBootReadyToBootCallback);
  assert_null (NotifyContext);
  assert_non_null (ReadyToBootEvent);

  if (EFI_ERROR (mReadyToBootCreateStatus)) {
    return mReadyToBootCreateStatus;
  }

  mReadyToBootNotify = NotifyFunction;
  *ReadyToBootEvent  = mReadyToBootEvent;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSetVariable (
  IN CHAR16    *Name,
  IN EFI_GUID  *Guid,
  IN UINT32    Attributes,
  IN UINTN     DataSize,
  IN VOID      *Data
  )
{
  mSetVariableCallCount++;
  assert_non_null (Name);
  assert_non_null (Guid);
  assert_non_null (Data);
  assert_int_equal (StrCmp (Name, L"SecureBootLastMode"), 0);
  assert_true (CompareGuid (Guid, &gNVIDIATokenSpaceGuid));

  mLastSetVariableAttributes = Attributes;
  mLastSetVariableSize       = DataSize;
  ZeroMem (mLastSetVariableData, sizeof (mLastSetVariableData));
  CopyMem (
    mLastSetVariableData,
    Data,
    MIN (DataSize, sizeof (mLastSetVariableData))
    );

  return mSetVariableStatus;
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
  assert_null (Registration);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gEdkiiConfigurationManagerProtocolGuid)) {
    mLocateCfgMgrCallCount++;
    if (EFI_ERROR (mLocateCfgMgrStatus)) {
      return mLocateCfgMgrStatus;
    }

    *Interface = &mUnitTestCfgMgrProtocol;
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestGetObject (
  IN  CONST EDKII_CONFIGURATION_MANAGER_PROTOCOL  *CONST  This,
  IN  CONST CM_OBJECT_ID                                  CmObjectId,
  IN  CONST CM_OBJECT_TOKEN                               Token OPTIONAL,
  IN  OUT   CM_OBJ_DESCRIPTOR                     *CONST  CmObject
  )
{
  mCfgGetObjectCallCount++;
  assert_ptr_equal (This, &mUnitTestCfgMgrProtocol);
  assert_int_equal (
    CmObjectId,
    CREATE_CM_OBJECT_ID (EObjNameSpaceSmbios, ESmbiosObjSystemSlotInfo)
    );
  assert_int_equal (Token, CM_NULL_TOKEN);
  assert_non_null (CmObject);

  if (EFI_ERROR (mCfgGetObjectStatus)) {
    return mCfgGetObjectStatus;
  }

  CmObject->ObjectId = mCfgGetObjectInvalidId ?
                       CREATE_CM_OBJECT_ID (EObjNameSpaceSmbios, ESmbiosObjBaseboardInfo) :
                       CREATE_CM_OBJECT_ID (EObjNameSpaceSmbios, ESmbiosObjSystemSlotInfo);
  CmObject->Size = (mCfgGetObjectSizeOverride != 0) ?
                   mCfgGetObjectSizeOverride :
                   (UINT32)(sizeof (mUnitTestSystemSlots[0]) * ARRAY_SIZE (mUnitTestSystemSlots));
  CmObject->Data  = mUnitTestSystemSlots;
  CmObject->Count = (UINT32)ARRAY_SIZE (mUnitTestSystemSlots);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateDevicePath (
  IN     EFI_GUID                  *Protocol,
  IN OUT EFI_DEVICE_PATH_PROTOCOL  **DevicePath,
  OUT    EFI_HANDLE                *Device
  )
{
  mLocateDevicePathCallCount++;
  assert_non_null (Protocol);
  assert_non_null (DevicePath);
  assert_non_null (Device);
  assert_true (CompareGuid (Protocol, &gEfiDevicePathProtocolGuid));

  if (EFI_ERROR (mLocateDevicePathStatus)) {
    return mLocateDevicePathStatus;
  }

  *Device = UNIT_TEST_PCI_HANDLE;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestHandleProtocol (
  IN  EFI_HANDLE  UserHandle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  mHandleProtocolCallCount++;
  assert_ptr_equal (UserHandle, UNIT_TEST_PCI_HANDLE);
  assert_non_null (Protocol);
  assert_non_null (Interface);
  assert_true (CompareGuid (Protocol, &gEfiPciIoProtocolGuid));

  if (EFI_ERROR (mHandleProtocolStatus)) {
    return mHandleProtocolStatus;
  }

  *Interface = &mUnitTestPciIoProtocol;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestPciGetLocation (
  IN EFI_PCI_IO_PROTOCOL  *This,
  OUT UINTN               *SegmentNumber,
  OUT UINTN               *BusNumber,
  OUT UINTN               *DeviceNumber,
  OUT UINTN               *FunctionNumber
  )
{
  mPciGetLocationCallCount++;
  assert_ptr_equal (This, &mUnitTestPciIoProtocol);
  assert_non_null (SegmentNumber);
  assert_non_null (BusNumber);
  assert_non_null (DeviceNumber);
  assert_non_null (FunctionNumber);

  *SegmentNumber  = mPciSegment;
  *BusNumber      = mPciBus;
  *DeviceNumber   = mPciDevice;
  *FunctionNumber = mPciFunction;

  return mPciGetLocationStatus;
}

#include "../SecureBootBmcEvent.c"

STATIC
VOID
FreeGetVariable2Buffers (
  VOID
  )
{
  UINTN  Index;

  for (Index = 0; Index < mGetVariable2BufferCount; Index++) {
    if (mGetVariable2Buffers[Index] != NULL) {
      FreePool (mGetVariable2Buffers[Index]);
      mGetVariable2Buffers[Index] = NULL;
    }
  }

  mGetVariable2BufferCount = 0;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  FreeGetVariable2Buffers ();

  mSecureBootEnabled          = FALSE;
  mSecureBootEnabledCallCount = 0;
  mGetVariable2Status         = EFI_NOT_FOUND;
  mGetVariable2DataSize       = 0;
  mGetVariable2ReturnNull     = FALSE;
  mGetVariable2CallCount      = 0;
  mSetVariableStatus          = EFI_SUCCESS;
  mSetVariableCallCount       = 0;
  mLastSetVariableAttributes  = 0;
  mLastSetVariableSize        = 0;
  mReportStatus               = EFI_SUCCESS;
  mReportCallCount            = 0;
  mConfigTableStatus          = EFI_NOT_FOUND;
  mImageExecutionTable        = NULL;
  mGetConfigTableCallCount    = 0;
  mReadyToBootCreateStatus    = EFI_SUCCESS;
  mReadyToBootCreateCallCount = 0;
  mReadyToBootNotify          = NULL;
  mReadyToBootEvent           = UNIT_TEST_READY_TO_BOOT_EVENT;
  mLocateCfgMgrStatus         = EFI_NOT_FOUND;
  mLocateCfgMgrCallCount      = 0;
  mCfgGetObjectStatus         = EFI_NOT_FOUND;
  mCfgGetObjectCallCount      = 0;
  mCfgGetObjectInvalidId      = FALSE;
  mCfgGetObjectSizeOverride   = 0;
  mLocateDevicePathStatus     = EFI_NOT_FOUND;
  mLocateDevicePathCallCount  = 0;
  mHandleProtocolStatus       = EFI_NOT_FOUND;
  mHandleProtocolCallCount    = 0;
  mPciGetLocationStatus       = EFI_SUCCESS;
  mPciGetLocationCallCount    = 0;
  mPciSegment                 = 0;
  mPciBus                     = 2;
  mPciDevice                  = 3;
  mPciFunction                = 1;

  ZeroMem (mGetVariable2Data, sizeof (mGetVariable2Data));
  ZeroMem (mLastSetVariableData, sizeof (mLastSetVariableData));
  ZeroMem (mReports, sizeof (mReports));
  ZeroMem (&mUnitTestCfgMgrProtocol, sizeof (mUnitTestCfgMgrProtocol));
  ZeroMem (mUnitTestSystemSlots, sizeof (mUnitTestSystemSlots));
  ZeroMem (&mUnitTestPciIoProtocol, sizeof (mUnitTestPciIoProtocol));

  mUnitTestCfgMgrProtocol.GetObject  = UnitTestGetObject;
  mUnitTestPciIoProtocol.GetLocation = UnitTestPciGetLocation;

  mCfgMgrProtocol = NULL;
  mSystemSlotInfo = NULL;
  mNumSystemSlots = 0;
}

STATIC
VOID
SeedLastMode (
  IN UINT8  SecureBootMode
  )
{
  mGetVariable2Status   = EFI_SUCCESS;
  mGetVariable2DataSize = sizeof (SecureBootMode);
  mGetVariable2Data[0]  = SecureBootMode;
}

STATIC
VOID
SeedMatchingSlot (
  IN CONST CHAR8  *SlotDesignation
  )
{
  mLocateCfgMgrStatus                     = EFI_SUCCESS;
  mCfgGetObjectStatus                     = EFI_SUCCESS;
  mUnitTestSystemSlots[0].SlotDesignation = (CHAR8 *)SlotDesignation;
  mUnitTestSystemSlots[0].SegmentGroupNum = (UINT16)mPciSegment;
  mUnitTestSystemSlots[0].BusNum          = (UINT8)mPciBus;
  mUnitTestSystemSlots[0].DevFuncNum      =
    (UINT8)((mPciDevice << 3) | mPciFunction);
}

STATIC
VOID
SeedNonMatchingSlot (
  VOID
  )
{
  mLocateCfgMgrStatus                     = EFI_SUCCESS;
  mCfgGetObjectStatus                     = EFI_SUCCESS;
  mUnitTestSystemSlots[0].SlotDesignation = "Other Slot";
  mUnitTestSystemSlots[0].SegmentGroupNum = (UINT16)(mPciSegment + 1);
  mUnitTestSystemSlots[0].BusNum          = (UINT8)mPciBus;
  mUnitTestSystemSlots[0].DevFuncNum      =
    (UINT8)((mPciDevice << 3) | mPciFunction);
}

STATIC
UINTN
BuildFileDevicePath (
  OUT UNIT_TEST_FILE_DEVICE_PATH  *DevicePath,
  IN  CONST CHAR16                *PathName
  )
{
  UINTN  CopySize;

  ZeroMem (DevicePath, sizeof (*DevicePath));
  DevicePath->Header.Type    = MEDIA_DEVICE_PATH;
  DevicePath->Header.SubType = MEDIA_FILEPATH_DP;
  SetDevicePathNodeLength (
    &DevicePath->Header,
    sizeof (DevicePath->Header) + sizeof (DevicePath->PathName)
    );

  CopySize = MIN (StrSize (PathName), sizeof (DevicePath->PathName));
  CopyMem (DevicePath->PathName, PathName, CopySize);
  DevicePath->PathName[ARRAY_SIZE (DevicePath->PathName) - 1] = L'\0';
  SetDevicePathEndNode (&DevicePath->End);

  return sizeof (*DevicePath);
}

STATIC
EFI_IMAGE_EXECUTION_INFO *
BuildImageExecutionInfo (
  IN  EFI_IMAGE_EXECUTION_ACTION  Action,
  IN  CONST CHAR16                *Name,
  IN  EFI_DEVICE_PATH_PROTOCOL    *DevicePath,
  IN  UINTN                       DevicePathSize
  )
{
  EFI_IMAGE_EXECUTION_INFO  *Info;
  UINTN                     NameSize;
  UINTN                     TotalSize;
  UINT8                     *Cursor;

  NameSize  = (Name == NULL) ? sizeof (CHAR16) : StrSize (Name);
  TotalSize = sizeof (*Info) + NameSize + DevicePathSize;

  Info = AllocateZeroPool (TotalSize);
  assert_non_null (Info);

  Info->Action   = Action;
  Info->InfoSize = (UINT32)TotalSize;
  Cursor         = (UINT8 *)Info + sizeof (*Info);

  if (Name != NULL) {
    CopyMem (Cursor, Name, NameSize);
  }

  Cursor += NameSize;
  if ((DevicePath != NULL) && (DevicePathSize != 0)) {
    CopyMem (Cursor, DevicePath, DevicePathSize);
  }

  return Info;
}

STATIC
EFI_IMAGE_EXECUTION_INFO_TABLE *
BuildImageExecutionTable (
  IN EFI_IMAGE_EXECUTION_INFO  **Items,
  IN UINTN                     ItemCount
  )
{
  EFI_IMAGE_EXECUTION_INFO_TABLE  *Table;
  UINTN                           TotalSize;
  UINTN                           Index;
  UINT8                           *Cursor;

  TotalSize = sizeof (*Table);
  for (Index = 0; Index < ItemCount; Index++) {
    TotalSize += Items[Index]->InfoSize;
  }

  Table = AllocateZeroPool (TotalSize);
  assert_non_null (Table);

  Table->NumberOfImages = ItemCount;
  Cursor                = (UINT8 *)Table + sizeof (*Table);
  for (Index = 0; Index < ItemCount; Index++) {
    CopyMem (Cursor, Items[Index], Items[Index]->InfoSize);
    Cursor += Items[Index]->InfoSize;
  }

  return Table;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
SecureBootBmcEventUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);

  gBS->LocateProtocol   = UnitTestLocateProtocol;
  gBS->LocateDevicePath = UnitTestLocateDevicePath;
  gBS->HandleProtocol   = UnitTestHandleProtocol;
  gRT->SetVariable      = UnitTestSetVariable;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
SecureBootBmcEventUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FreeGetVariable2Buffers ();
  UefiRuntimeServicesTableDeinit (FALSE);
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryRegistersReadyToBoot (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (SecureBootBmcEventEntry (NULL, NULL));
  UT_ASSERT_EQUAL (mReadyToBootCreateCallCount, 1);
  UT_ASSERT_EQUAL (mReadyToBootNotify, SecureBootReadyToBootCallback);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPropagatesReadyToBootFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mReadyToBootCreateStatus = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_STATUS_EQUAL (
    SecureBootBmcEventEntry (NULL, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mReadyToBootCreateCallCount, 1);
  UT_ASSERT_EQUAL (mReadyToBootNotify, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyToBootCallbackRunsStateAndFailureChecks (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSecureBootEnabled  = TRUE;
  mGetVariable2Status = EFI_NOT_FOUND;
  mConfigTableStatus  = EFI_NOT_FOUND;

  SecureBootReadyToBootCallback (UNIT_TEST_READY_TO_BOOT_EVENT, NULL);
  UT_ASSERT_EQUAL (mSecureBootEnabledCallCount, 1);
  UT_ASSERT_EQUAL (mGetVariable2CallCount, 1);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mLastSetVariableData[0], SECURE_BOOT_MODE_ENABLE);
  UT_ASSERT_EQUAL (mGetConfigTableCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetAndGetLastMode (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8       Mode;
  EFI_STATUS  Status;

  UT_ASSERT_NOT_EFI_ERROR (SecureBootSetLastMode (SECURE_BOOT_MODE_ENABLE));
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (
    mLastSetVariableAttributes,
    EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS
    );
  UT_ASSERT_EQUAL (mLastSetVariableSize, sizeof (UINT8));
  UT_ASSERT_EQUAL (mLastSetVariableData[0], SECURE_BOOT_MODE_ENABLE);

  mSetVariableStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    SecureBootSetLastMode (SECURE_BOOT_MODE_DISABLE),
    EFI_DEVICE_ERROR
    );

  Status = SecureBootGetLastMode (NULL);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);

  SeedLastMode (SECURE_BOOT_MODE_DISABLE);
  Mode = MAX_UINT8;
  UT_ASSERT_NOT_EFI_ERROR (SecureBootGetLastMode (&Mode));
  UT_ASSERT_EQUAL (Mode, SECURE_BOOT_MODE_DISABLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetLastModeRejectsInvalidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Mode;

  mGetVariable2Status   = EFI_SUCCESS;
  mGetVariable2DataSize = 2;
  mGetVariable2Data[0]  = SECURE_BOOT_MODE_ENABLE;
  mGetVariable2Data[1]  = 0xAA;
  UT_ASSERT_STATUS_EQUAL (
    SecureBootGetLastMode (&Mode),
    EFI_VOLUME_CORRUPTED
    );

  FreeGetVariable2Buffers ();
  mGetVariable2ReturnNull = TRUE;
  mGetVariable2DataSize   = sizeof (UINT8);
  UT_ASSERT_STATUS_EQUAL (
    SecureBootGetLastMode (&Mode),
    EFI_VOLUME_CORRUPTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnableDisableReportsEnabledTransition (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSecureBootEnabled = TRUE;
  SeedLastMode (SECURE_BOOT_MODE_DISABLE);

  UT_ASSERT_NOT_EFI_ERROR (SecureBootEnableDisableAction ());
  UT_ASSERT_EQUAL (mReportCallCount, 1);
  UT_ASSERT_EQUAL (
    mReports[0].Type,
    EFI_PROGRESS_CODE | EFI_OEM_PROGRESS_MAJOR
    );
  UT_ASSERT_EQUAL (
    mReports[0].Value,
    EFI_CLASS_NV_FIRMWARE | EFI_NV_FW_UEFI_PC_SECURE_BOOT_ENABLED
    );
  UT_ASSERT_EQUAL (
    mReports[0].DataSize,
    sizeof (OEM_EC_DESC_SECURE_BOOT_ENABLED)
    );
  UT_ASSERT_MEM_EQUAL (
    mReports[0].Data,
    OEM_EC_DESC_SECURE_BOOT_ENABLED,
    sizeof (OEM_EC_DESC_SECURE_BOOT_ENABLED)
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mLastSetVariableData[0], SECURE_BOOT_MODE_ENABLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnableDisableIgnoresPublicationFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSecureBootEnabled = FALSE;
  mReportStatus      = EFI_DEVICE_ERROR;
  SeedLastMode (SECURE_BOOT_MODE_ENABLE);

  UT_ASSERT_NOT_EFI_ERROR (SecureBootEnableDisableAction ());
  UT_ASSERT_EQUAL (mReportCallCount, 1);
  UT_ASSERT_EQUAL (
    mReports[0].Value,
    EFI_CLASS_NV_FIRMWARE | EFI_NV_FW_UEFI_PC_SECURE_BOOT_DISABLED
    );
  UT_ASSERT_MEM_EQUAL (
    mReports[0].Data,
    OEM_EC_DESC_SECURE_BOOT_DISABLED,
    sizeof (OEM_EC_DESC_SECURE_BOOT_DISABLED)
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mLastSetVariableData[0], SECURE_BOOT_MODE_DISABLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnableDisableMissingLastModeStoresCurrent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSecureBootEnabled  = TRUE;
  mGetVariable2Status = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (
    SecureBootEnableDisableAction (),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mReportCallCount, 0);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mLastSetVariableData[0], SECURE_BOOT_MODE_ENABLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnableDisableNoChangeSkipsReportAndSet (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSecureBootEnabled = TRUE;
  SeedLastMode (SECURE_BOOT_MODE_ENABLE);

  UT_ASSERT_NOT_EFI_ERROR (SecureBootEnableDisableAction ());
  UT_ASSERT_EQUAL (mReportCallCount, 0);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetSmbiosRecordsHandlesMissingAndInvalidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocateCfgMgrStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (GetSmbiosType9Records (), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mLocateCfgMgrCallCount, 1);

  ResetTestState ();
  gBS->LocateProtocol   = UnitTestLocateProtocol;
  gBS->LocateDevicePath = UnitTestLocateDevicePath;
  gBS->HandleProtocol   = UnitTestHandleProtocol;

  mLocateCfgMgrStatus = EFI_SUCCESS;
  mCfgGetObjectStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (GetSmbiosType9Records (), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mCfgGetObjectCallCount, 1);

  ResetTestState ();
  gBS->LocateProtocol   = UnitTestLocateProtocol;
  gBS->LocateDevicePath = UnitTestLocateDevicePath;
  gBS->HandleProtocol   = UnitTestHandleProtocol;

  mLocateCfgMgrStatus       = EFI_SUCCESS;
  mCfgGetObjectStatus       = EFI_SUCCESS;
  mCfgGetObjectSizeOverride = sizeof (mUnitTestSystemSlots[0]) - 1;
  UT_EXPECT_ASSERT_FAILURE (
    GetSmbiosType9Records (),
    NULL
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSlotInformationHandlesMissingProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UNIT_TEST_FILE_DEVICE_PATH  DevicePath;

  BuildFileDevicePath (&DevicePath, L"\\EFI\\BOOT\\BOOTAA64.EFI");

  UT_ASSERT_EQUAL (SecureBootGetSlotInformation (NULL), NULL);

  mLocateDevicePathStatus = EFI_NOT_FOUND;
  UT_ASSERT_EQUAL (
    SecureBootGetSlotInformation ((EFI_DEVICE_PATH_PROTOCOL *)&DevicePath),
    NULL
    );
  UT_ASSERT_EQUAL (mLocateDevicePathCallCount, 1);

  mLocateDevicePathStatus = EFI_SUCCESS;
  mHandleProtocolStatus   = EFI_UNSUPPORTED;
  UT_ASSERT_EQUAL (
    SecureBootGetSlotInformation ((EFI_DEVICE_PATH_PROTOCOL *)&DevicePath),
    NULL
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSlotInformationUsesSmbiosAndBdfFallback (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UNIT_TEST_FILE_DEVICE_PATH  DevicePath;
  CHAR8                       *SlotInfo;

  BuildFileDevicePath (&DevicePath, L"\\EFI\\BOOT\\BOOTAA64.EFI");
  mLocateDevicePathStatus = EFI_SUCCESS;
  mHandleProtocolStatus   = EFI_SUCCESS;
  SeedMatchingSlot ("PCIe Slot A");

  SlotInfo = SecureBootGetSlotInformation (
               (EFI_DEVICE_PATH_PROTOCOL *)&DevicePath
               );
  UT_ASSERT_NOT_EQUAL (SlotInfo, NULL);
  UT_ASSERT_MEM_EQUAL (SlotInfo, "PCIe Slot A", sizeof ("PCIe Slot A"));
  FreePool (SlotInfo);

  mSystemSlotInfo = NULL;
  mNumSystemSlots = 0;
  ZeroMem (mUnitTestSystemSlots, sizeof (mUnitTestSystemSlots));
  SeedNonMatchingSlot ();

  SlotInfo = SecureBootGetSlotInformation (
               (EFI_DEVICE_PATH_PROTOCOL *)&DevicePath
               );
  UT_ASSERT_NOT_EQUAL (SlotInfo, NULL);
  UT_ASSERT_MEM_EQUAL (
    SlotInfo,
    "PCI Segment 00 Bus 02 Device 03 Func 01",
    sizeof ("PCI Segment 00 Bus 02 Device 03 Func 01")
    );
  FreePool (SlotInfo);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInfoFromDevicePathCombinesSlotAndFile (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UNIT_TEST_FILE_DEVICE_PATH  DevicePath;
  CHAR16                      *Info;

  BuildFileDevicePath (&DevicePath, L"\\EFI\\BOOT\\BOOTAA64.EFI");
  mLocateDevicePathStatus = EFI_SUCCESS;
  mHandleProtocolStatus   = EFI_SUCCESS;
  SeedMatchingSlot ("PCIe Slot A");

  Info = SecureBootGetInfoFromDevicePath (
           (EFI_DEVICE_PATH_PROTOCOL *)&DevicePath
           );
  UT_ASSERT_NOT_EQUAL (Info, NULL);
  UT_ASSERT_MEM_EQUAL (
    Info,
    L"PCIe Slot A \\EFI\\BOOT\\BOOTAA64.EFI",
    sizeof (L"PCIe Slot A \\EFI\\BOOT\\BOOTAA64.EFI")
    );
  FreePool (Info);

  UT_ASSERT_EQUAL (SecureBootGetInfoFromDevicePath (NULL), NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReportExecutionInfoRejectsInvalidAndSuccessData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_IMAGE_EXECUTION_INFO  EmptyInfo;
  EFI_IMAGE_EXECUTION_INFO  SuccessInfo;
  EFI_DEVICE_PATH_PROTOCOL  EndDevicePath;
  EFI_IMAGE_EXECUTION_INFO  *UnknownInfo;

  UT_ASSERT_STATUS_EQUAL (
    SecureBootReportExecutionInfo (NULL),
    EFI_INVALID_PARAMETER
    );

  ZeroMem (&EmptyInfo, sizeof (EmptyInfo));
  EmptyInfo.Action   = EFI_IMAGE_EXECUTION_AUTH_SIG_FAILED;
  EmptyInfo.InfoSize = 0;
  UT_ASSERT_STATUS_EQUAL (
    SecureBootReportExecutionInfo (&EmptyInfo),
    EFI_NOT_FOUND
    );

  SetDevicePathEndNode (&EndDevicePath);
  UnknownInfo = BuildImageExecutionInfo (
                  0xDEADBEEF,
                  L"UnknownAction",
                  &EndDevicePath,
                  sizeof (EndDevicePath)
                  );
  UT_ASSERT_NOT_EFI_ERROR (SecureBootReportExecutionInfo (UnknownInfo));
  UT_ASSERT_EQUAL (mReportCallCount, 0);
  FreePool (UnknownInfo);

  ZeroMem (&SuccessInfo, sizeof (SuccessInfo));
  SuccessInfo.Action   = EFI_IMAGE_EXECUTION_AUTH_SIG_PASSED;
  SuccessInfo.InfoSize = sizeof (SuccessInfo);
  UT_ASSERT_NOT_EFI_ERROR (SecureBootReportExecutionInfo (&SuccessInfo));
  UT_ASSERT_EQUAL (mReportCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReportExecutionInfoPublishesFailureWithSlotDetails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UNIT_TEST_FILE_DEVICE_PATH  DevicePath;
  EFI_IMAGE_EXECUTION_INFO    *Info;

  BuildFileDevicePath (&DevicePath, L"\\EFI\\BOOT\\BOOTAA64.EFI");
  mLocateDevicePathStatus = EFI_SUCCESS;
  mHandleProtocolStatus   = EFI_SUCCESS;
  SeedMatchingSlot ("PCIe Slot A");

  Info = BuildImageExecutionInfo (
           EFI_IMAGE_EXECUTION_AUTH_SIG_FAILED,
           L"FallbackName",
           (EFI_DEVICE_PATH_PROTOCOL *)&DevicePath,
           sizeof (DevicePath)
           );

  UT_ASSERT_NOT_EFI_ERROR (SecureBootReportExecutionInfo (Info));
  UT_ASSERT_EQUAL (mReportCallCount, 1);
  UT_ASSERT_EQUAL (mReports[0].Type, EFI_ERROR_CODE | EFI_ERROR_MAJOR);
  UT_ASSERT_EQUAL (
    mReports[0].Value,
    EFI_CLASS_NV_FIRMWARE | EFI_NV_FW_UEFI_EC_SECURE_BOOT_FAILED
    );
  UT_ASSERT_EQUAL (mReports[0].DataSize, STATUS_CODE_DATA_MAX_LEN);
  UT_ASSERT_NOT_EQUAL (
    AsciiStrStr (mReports[0].Data, OEM_EC_DESC_SECURE_BOOT_FAILURE),
    NULL
    );
  UT_ASSERT_NOT_EQUAL (AsciiStrStr (mReports[0].Data, "PCIe Slot A"), NULL);
  UT_ASSERT_NOT_EQUAL (
    AsciiStrStr (mReports[0].Data, "\\EFI\\BOOT\\BOOTAA64.EFI"),
    NULL
    );

  FreePool (Info);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReportExecutionInfoFallsBackToName (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_DEVICE_PATH_PROTOCOL  EndDevicePath;
  EFI_IMAGE_EXECUTION_INFO  *Info;

  SetDevicePathEndNode (&EndDevicePath);
  Info = BuildImageExecutionInfo (
           EFI_IMAGE_EXECUTION_POLICY_FAILED,
           L"FallbackName",
           &EndDevicePath,
           sizeof (EndDevicePath)
           );

  UT_ASSERT_NOT_EFI_ERROR (SecureBootReportExecutionInfo (Info));
  UT_ASSERT_EQUAL (mReportCallCount, 1);
  UT_ASSERT_NOT_EQUAL (
    AsciiStrStr (mReports[0].Data, OEM_EC_DESC_SECURE_BOOT_FAILURE),
    NULL
    );
  UT_ASSERT_NOT_EQUAL (AsciiStrStr (mReports[0].Data, "FallbackName"), NULL);

  FreePool (Info);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFailureReportingHandlesMissingAndEmptyTables (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_IMAGE_EXECUTION_INFO_TABLE  EmptyTable;

  mConfigTableStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (SecureBootFailureReporting (), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mReportCallCount, 0);

  ZeroMem (&EmptyTable, sizeof (EmptyTable));
  mConfigTableStatus   = EFI_SUCCESS;
  mImageExecutionTable = &EmptyTable;
  UT_ASSERT_NOT_EFI_ERROR (SecureBootFailureReporting ());
  UT_ASSERT_EQUAL (mReportCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFailureReportingPublishesOnlyFailureItems (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_DEVICE_PATH_PROTOCOL        EndDevicePath;
  EFI_IMAGE_EXECUTION_INFO        *FailureItem;
  EFI_IMAGE_EXECUTION_INFO        *SuccessItem;
  EFI_IMAGE_EXECUTION_INFO        *Items[2];
  EFI_IMAGE_EXECUTION_INFO_TABLE  *Table;

  SetDevicePathEndNode (&EndDevicePath);
  FailureItem = BuildImageExecutionInfo (
                  EFI_IMAGE_EXECUTION_AUTH_SIG_NOT_FOUND,
                  L"DeniedImage",
                  &EndDevicePath,
                  sizeof (EndDevicePath)
                  );
  SuccessItem = BuildImageExecutionInfo (
                  EFI_IMAGE_EXECUTION_AUTH_SIG_PASSED,
                  L"AllowedImage",
                  &EndDevicePath,
                  sizeof (EndDevicePath)
                  );
  Items[0] = FailureItem;
  Items[1] = SuccessItem;
  Table    = BuildImageExecutionTable (Items, ARRAY_SIZE (Items));

  mConfigTableStatus   = EFI_SUCCESS;
  mImageExecutionTable = Table;

  UT_ASSERT_NOT_EFI_ERROR (SecureBootFailureReporting ());
  UT_ASSERT_EQUAL (mReportCallCount, 1);
  UT_ASSERT_NOT_EQUAL (AsciiStrStr (mReports[0].Data, "DeniedImage"), NULL);
  UT_ASSERT_EQUAL (AsciiStrStr (mReports[0].Data, "AllowedImage"), NULL);

  FreePool (Table);
  FreePool (SuccessItem);
  FreePool (FailureItem);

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
             "Secure Boot BMC Event DXE",
             "SecureBootBmcEvent",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Register ReadyToBoot callback from entry point",
    "EntryReadyToBoot",
    TestEntryRegistersReadyToBoot,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Propagate ReadyToBoot event creation failure",
    "EntryReadyToBootFailure",
    TestEntryPropagatesReadyToBootFailure,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "ReadyToBoot callback runs state and failure reporting",
    "ReadyToBootCallback",
    TestReadyToBootCallbackRunsStateAndFailureChecks,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Set and get secure boot last-mode variable",
    "LastModeSetGet",
    TestSetAndGetLastMode,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid secure boot last-mode data",
    "LastModeInvalidData",
    TestGetLastModeRejectsInvalidData,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Report secure boot enabled transition",
    "SecureBootEnabled",
    TestEnableDisableReportsEnabledTransition,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Ignore BMC publication failure for disabled transition",
    "PublicationFailure",
    TestEnableDisableIgnoresPublicationFailure,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Store current mode when previous mode is missing",
    "MissingLastMode",
    TestEnableDisableMissingLastModeStoresCurrent,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip report and write when secure boot mode is unchanged",
    "NoModeChange",
    TestEnableDisableNoChangeSkipsReportAndSet,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Handle missing and invalid SMBIOS slot records",
    "SmbiosType9Failure",
    TestGetSmbiosRecordsHandlesMissingAndInvalidData,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return no slot information when device protocols are missing",
    "SlotMissingProtocols",
    TestSlotInformationHandlesMissingProtocols,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Use SMBIOS slot designation and PCI BDF fallback",
    "SlotInfoSmbiosAndBdf",
    TestSlotInformationUsesSmbiosAndBdfFallback,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Combine slot and file path details from device path",
    "DevicePathInfo",
    TestInfoFromDevicePathCombinesSlotAndFile,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid execution info and skip non-failures",
    "ExecutionInfoInvalid",
    TestReportExecutionInfoRejectsInvalidAndSuccessData,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Publish secure boot failure with slot details",
    "ExecutionFailureDetails",
    TestReportExecutionInfoPublishesFailureWithSlotDetails,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Fall back to image name for failure report details",
    "ExecutionFailureNameFallback",
    TestReportExecutionInfoFallsBackToName,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Handle missing and empty image execution tables",
    "FailureReportingEmpty",
    TestFailureReportingHandlesMissingAndEmptyTables,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Publish only failing image execution table items",
    "FailureReportingItems",
    TestFailureReportingPublishesOnlyFailureItems,
    SecureBootBmcEventUnitTestSetup,
    SecureBootBmcEventUnitTestTeardown,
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
