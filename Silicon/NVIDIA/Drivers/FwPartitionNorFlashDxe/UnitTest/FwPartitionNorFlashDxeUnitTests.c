/** @file

  Host-based unit tests for FwPartitionNorFlashDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiDxe.h>
#include <Uefi.h>
#include <Guid/EventGroup.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/BootChainInfoLib.h>
#include <Library/BrBctUpdateDeviceLib.h>
#include <Library/FwPartitionDeviceLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/TegraPlatformInfoLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/NorFlash.h>

#define UNIT_TEST_NAME     "FwPartitionNorFlashDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"
#define TEST_FLASH_BYTES   0x10000
#define TEST_BLOCK_SIZE    0x1000
#define TEST_HANDLE_COUNT  4
#define TEST_PARTITIONS    2

typedef struct {
  EFI_HOB_GUID_TYPE               Hob;
  TEGRA_PLATFORM_RESOURCE_INFO    Data;
} TEST_PLATFORM_RESOURCE_HOB;

STATIC NVIDIA_NOR_FLASH_PROTOCOL   mNorFlash;
STATIC NOR_FLASH_ATTRIBUTES        mNorFlashAttributes;
STATIC EFI_DEVICE_PATH_PROTOCOL    mDevicePaths[TEST_HANDLE_COUNT];
STATIC TEST_PLATFORM_RESOURCE_HOB  mPlatformResourceHob;
STATIC FW_PARTITION_PRIVATE_DATA   mFwPartitionPrivate[TEST_PARTITIONS];
STATIC BR_BCT_UPDATE_PRIVATE_DATA  mBrBctPrivate;
STATIC UINTN                       mReadCallCount;
STATIC UINTN                       mWriteCallCount;
STATIC UINTN                       mEraseCallCount;
STATIC UINTN                       mGetAttributesCallCount;
STATIC UINTN                       mConvertPointerCallCount;
STATIC UINTN                       mLocateHandleBufferCallCount;
STATIC UINTN                       mHandleProtocolCallCount;
STATIC UINTN                       mDevicePathHandleProtocolCallCount;
STATIC UINTN                       mNorFlashHandleProtocolCallCount;
STATIC UINTN                       mConvertDevicePathToTextCallCount;
STATIC UINTN                       mGptGetGptDataOffsetCallCount;
STATIC UINTN                       mFwPartitionDeviceLibInitCallCount;
STATIC UINTN                       mFwPartitionDeviceLibDeinitCallCount;
STATIC UINTN                       mFwPartitionAddFromDeviceGptCallCount;
STATIC UINTN                       mBrBctUpdateDeviceLibInitCallCount;
STATIC UINTN                       mBrBctUpdateDeviceLibDeinitCallCount;
STATIC UINTN                       mFwPartitionAddressChangeCallCount;
STATIC UINTN                       mBrBctAddressChangeCallCount;
STATIC UINTN                       mInstallMultipleProtocolCallCount;
STATIC UINTN                       mFwPartitionInstallCallCount;
STATIC UINTN                       mBrBctInstallCallCount;
STATIC UINTN                       mUninstallMultipleProtocolCallCount;
STATIC UINTN                       mFwPartitionUninstallCallCount;
STATIC UINTN                       mBrBctUninstallCallCount;
STATIC UINTN                       mCreateEventExCallCount;
STATIC UINTN                       mCloseEventCallCount;
STATIC UINTN                       mHandleCount;
STATIC UINTN                       mFwPartitionCount;
STATIC UINTN                       mInstallFailureCall;
STATIC UINT32                      mLastReadOffset;
STATIC UINT32                      mLastReadSize;
STATIC UINT32                      mLastWriteOffset;
STATIC UINT32                      mLastWriteSize;
STATIC UINT32                      mLastEraseLba;
STATIC UINT32                      mLastEraseCount;
STATIC UINT32                      mLastGptDataOffsetBootChain;
STATIC UINT32                      mLastGptDataOffsetBlockSize;
STATIC UINT32                      mLastFwPartitionActiveBootChain;
STATIC UINT32                      mLastFwPartitionGptBootChain;
STATIC UINT32                      mLastBrBctActiveBootChain;
STATIC UINT32                      mLastBrBctEraseBlockSize;
STATIC UINTN                       mLastGptDataOffsetDeviceSize;
STATIC UINTN                       mLastFwPartitionMaxPartitions;
STATIC UINTN                       mLastFwPartitionChipId;
STATIC UINT64                      mLastFwPartitionGptDeviceSize;
STATIC VOID                        *mLastReadBuffer;
STATIC VOID                        *mLastWriteBuffer;
STATIC FW_PARTITION_DEVICE_INFO    *mLastFwPartitionGptDeviceInfo;
STATIC EFI_EVENT                   mCreatedEvent;
STATIC EFI_EVENT                   mLastClosedEvent;
STATIC EFI_STATUS                  mReadStatus;
STATIC EFI_STATUS                  mWriteStatus;
STATIC EFI_STATUS                  mEraseStatus;
STATIC EFI_STATUS                  mGetAttributesStatus[TEST_HANDLE_COUNT];
STATIC EFI_STATUS                  mLocateHandleBufferStatus;
STATIC EFI_STATUS                  mDevicePathStatus[TEST_HANDLE_COUNT];
STATIC EFI_STATUS                  mNorFlashProtocolStatus[TEST_HANDLE_COUNT];
STATIC EFI_STATUS                  mFwPartitionDeviceLibInitStatus;
STATIC EFI_STATUS                  mFwPartitionAddFromDeviceGptStatus;
STATIC EFI_STATUS                  mBrBctUpdateDeviceLibInitStatus;
STATIC EFI_STATUS                  mInstallMultipleProtocolStatus;
STATIC EFI_STATUS                  mUninstallMultipleProtocolStatus;
STATIC EFI_STATUS                  mCreateEventExStatus;
STATIC NVIDIA_NOR_FLASH_PROTOCOL   *mHandleNorFlash[TEST_HANDLE_COUNT];
STATIC BOOLEAN                     mPcdOverwriteActiveFwPartition;
STATIC BOOLEAN                     mLastFwPartitionOverwriteActive;
STATIC BOOLEAN                     mReturnPlatformResourceHob;

STATIC
BOOLEAN
UnitTestPcdGetBool_PcdOverwriteActiveFwPartition (
  VOID
  )
{
  return mPcdOverwriteActiveFwPartition;
}

#undef PcdGetBool
#define PcdGetBool(TokenName)  UnitTestPcdGetBool_##TokenName ()

#undef STATIC
#define STATIC
#include "../FwPartitionNorFlashDxe.c"
#undef STATIC
#define STATIC  static

STATIC
EFI_STATUS
EFIAPI
UnitTestNorFlashRead (
  IN NVIDIA_NOR_FLASH_PROTOCOL  *This,
  IN UINT32                     Offset,
  IN UINT32                     Size,
  IN VOID                       *Buffer
  )
{
  mReadCallCount++;
  mLastReadOffset = Offset;
  mLastReadSize   = Size;
  mLastReadBuffer = Buffer;

  return mReadStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestNorFlashWrite (
  IN NVIDIA_NOR_FLASH_PROTOCOL  *This,
  IN UINT32                     Offset,
  IN UINT32                     Size,
  IN VOID                       *Buffer
  )
{
  mWriteCallCount++;
  mLastWriteOffset = Offset;
  mLastWriteSize   = Size;
  mLastWriteBuffer = Buffer;

  return mWriteStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestNorFlashErase (
  IN NVIDIA_NOR_FLASH_PROTOCOL  *This,
  IN UINT32                     Lba,
  IN UINT32                     NumLba
  )
{
  mEraseCallCount++;
  mLastEraseLba   = Lba;
  mLastEraseCount = NumLba;

  return mEraseStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestNorFlashGetAttributes (
  IN  NVIDIA_NOR_FLASH_PROTOCOL  *This,
  OUT NOR_FLASH_ATTRIBUTES       *Attributes
  )
{
  UINTN       CallIndex;
  EFI_STATUS  Status;

  assert_non_null (This);
  assert_non_null (Attributes);

  CallIndex = mGetAttributesCallCount++;
  Status    = EFI_SUCCESS;
  if (CallIndex < TEST_HANDLE_COUNT) {
    Status = mGetAttributesStatus[CallIndex];
  }

  if (EFI_ERROR (Status)) {
    return Status;
  }

  CopyMem (Attributes, &mNorFlashAttributes, sizeof (*Attributes));
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
FwPartitionCheckOffsetAndBytes (
  IN UINT64  MaxOffset,
  IN UINT64  Offset,
  IN UINTN   Bytes
  )
{
  if ((Offset > MaxOffset) ||
      (Bytes > MaxOffset) ||
      (Offset + Bytes > MaxOffset))
  {
    return EFI_INVALID_PARAMETER;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
FwPartitionDeviceLibInit (
  IN UINT32   ActiveBootChain,
  IN UINTN    MaxFwPartitions,
  IN BOOLEAN  OverwriteActiveFwPartition,
  IN UINTN    ChipId,
  IN UINT32   GptBootChain
  )
{
  mFwPartitionDeviceLibInitCallCount++;
  mLastFwPartitionActiveBootChain = ActiveBootChain;
  mLastFwPartitionMaxPartitions   = MaxFwPartitions;
  mLastFwPartitionOverwriteActive = OverwriteActiveFwPartition;
  mLastFwPartitionChipId          = ChipId;
  mLastFwPartitionGptBootChain    = GptBootChain;

  return mFwPartitionDeviceLibInitStatus;
}

VOID
EFIAPI
FwPartitionDeviceLibDeinit (
  VOID
  )
{
  mFwPartitionDeviceLibDeinitCallCount++;
}

EFI_STATUS
EFIAPI
FwPartitionAddFromDeviceGpt (
  IN FW_PARTITION_DEVICE_INFO  *DeviceInfo,
  IN UINT64                    DeviceSizeInBytes
  )
{
  mFwPartitionAddFromDeviceGptCallCount++;
  mLastFwPartitionGptDeviceInfo = DeviceInfo;
  mLastFwPartitionGptDeviceSize = DeviceSizeInBytes;

  return mFwPartitionAddFromDeviceGptStatus;
}

UINTN
EFIAPI
FwPartitionGetCount (
  VOID
  )
{
  return mFwPartitionCount;
}

FW_PARTITION_PRIVATE_DATA *
EFIAPI
FwPartitionGetPrivateArray (
  VOID
  )
{
  return mFwPartitionPrivate;
}

VOID
EFIAPI
FwPartitionAddressChangeHandler (
  IN FW_PARTITION_ADDRESS_CONVERT  ConvertFunction
  )
{
  mFwPartitionAddressChangeCallCount++;
  assert_ptr_equal (ConvertFunction, FPNorFlashAddressConvert);
}

EFI_STATUS
EFIAPI
BrBctUpdateDeviceLibInit (
  IN UINT32  ActiveBootChain,
  IN UINT32  EraseBlockSize
  )
{
  mBrBctUpdateDeviceLibInitCallCount++;
  mLastBrBctActiveBootChain = ActiveBootChain;
  mLastBrBctEraseBlockSize  = EraseBlockSize;

  return mBrBctUpdateDeviceLibInitStatus;
}

VOID
EFIAPI
BrBctUpdateDeviceLibDeinit (
  VOID
  )
{
  mBrBctUpdateDeviceLibDeinitCallCount++;
}

BR_BCT_UPDATE_PRIVATE_DATA *
EFIAPI
BrBctUpdateGetPrivate (
  VOID
  )
{
  return &mBrBctPrivate;
}

VOID
EFIAPI
BrBctUpdateAddressChangeHandler (
  IN FW_PARTITION_ADDRESS_CONVERT  ConvertFunction
  )
{
  mBrBctAddressChangeCallCount++;
  assert_ptr_equal (ConvertFunction, FPNorFlashAddressConvert);
}

UINT32
TegraGetChipID (
  VOID
  )
{
  return T410_CHIP_ID;
}

UINT32
EFIAPI
GetBootChainForGpt (
  VOID
  )
{
  return BOOT_CHAIN_A;
}

UINTN
EFIAPI
GptGetGptDataOffset (
  UINT32  BootChain,
  UINTN   DeviceSize,
  UINT32  DeviceBlockSize
  )
{
  mGptGetGptDataOffsetCallCount++;
  mLastGptDataOffsetBootChain  = BootChain;
  mLastGptDataOffsetDeviceSize = DeviceSize;
  mLastGptDataOffsetBlockSize  = DeviceBlockSize;

  return TEST_BLOCK_SIZE + 0x100;
}

VOID *
EFIAPI
GetFirstGuidHob (
  IN CONST EFI_GUID  *NameGuid
  )
{
  assert_true (CompareGuid (NameGuid, &gNVIDIAPlatformResourceDataGuid));

  if (!mReturnPlatformResourceHob) {
    return NULL;
  }

  return &mPlatformResourceHob.Hob;
}

CHAR16 *
EFIAPI
ConvertDevicePathToText (
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *DevicePath,
  IN BOOLEAN                         DisplayOnly,
  IN BOOLEAN                         AllowShortcuts
  )
{
  STATIC CONST CHAR16  DeviceName[] = L"NOR0";

  mConvertDevicePathToTextCallCount++;
  assert_non_null (DevicePath);
  assert_true (DisplayOnly);
  assert_true (AllowShortcuts);

  return AllocateCopyPool (sizeof (DeviceName), DeviceName);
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

  return EFI_SUCCESS;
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
  assert_true (CompareGuid (Protocol, &gNVIDIANorFlashProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (NoHandles);
  assert_non_null (Buffer);

  if (EFI_ERROR (mLocateHandleBufferStatus)) {
    return mLocateHandleBufferStatus;
  }

  assert_true (mHandleCount <= TEST_HANDLE_COUNT);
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
  assert_non_null (Protocol);
  assert_non_null (Interface);

  Index = (UINTN)Handle - 1;
  assert_true (Index < mHandleCount);

  if (CompareGuid (Protocol, &gEfiDevicePathProtocolGuid)) {
    mDevicePathHandleProtocolCallCount++;
    if (EFI_ERROR (mDevicePathStatus[Index])) {
      return mDevicePathStatus[Index];
    }

    *Interface = &mDevicePaths[Index];
    return EFI_SUCCESS;
  }

  if (CompareGuid (Protocol, &gNVIDIANorFlashProtocolGuid)) {
    mNorFlashHandleProtocolCallCount++;
    if (EFI_ERROR (mNorFlashProtocolStatus[Index])) {
      return mNorFlashProtocolStatus[Index];
    }

    *Interface = mHandleNorFlash[Index];
    return EFI_SUCCESS;
  }

  assert_true (FALSE);
  return EFI_UNSUPPORTED;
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
  EFI_GUID  *Protocol;
  VOID      *Interface;

  mInstallMultipleProtocolCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  Protocol  = VA_ARG (Args, EFI_GUID *);
  Interface = VA_ARG (Args, VOID *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  assert_non_null (Protocol);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gNVIDIAFwPartitionProtocolGuid)) {
    mFwPartitionInstallCallCount++;
  } else if (CompareGuid (Protocol, &gNVIDIABrBctUpdateProtocolGuid)) {
    mBrBctInstallCallCount++;
    assert_ptr_equal (Interface, &mBrBctPrivate.Protocol);
  } else {
    assert_true (FALSE);
  }

  if ((mInstallFailureCall != 0) &&
      (mInstallFailureCall == mInstallMultipleProtocolCallCount))
  {
    return mInstallMultipleProtocolStatus;
  }

  if (*Handle == NULL) {
    *Handle = (EFI_HANDLE)(UINTN)(0x1000 + mInstallMultipleProtocolCallCount);
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestUninstallMultipleProtocolInterfaces (
  IN EFI_HANDLE  Handle,
  ...
  )
{
  VA_LIST   Args;
  EFI_GUID  *Protocol;
  VOID      *Interface;

  mUninstallMultipleProtocolCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  Protocol  = VA_ARG (Args, EFI_GUID *);
  Interface = VA_ARG (Args, VOID *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  assert_non_null (Protocol);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gNVIDIAFwPartitionProtocolGuid)) {
    mFwPartitionUninstallCallCount++;
  } else if (CompareGuid (Protocol, &gNVIDIABrBctUpdateProtocolGuid)) {
    mBrBctUninstallCallCount++;
    assert_ptr_equal (Interface, &mBrBctPrivate.Protocol);
  } else {
    assert_true (FALSE);
  }

  return mUninstallMultipleProtocolStatus;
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
  assert_ptr_equal (NotifyFunction, FPNorFlashAddressChangeNotify);
  assert_null (NotifyContext);
  assert_true (CompareGuid (EventGroup, &gEfiEventVirtualAddressChangeGuid));
  assert_non_null (Event);

  if (EFI_ERROR (mCreateEventExStatus)) {
    return mCreateEventExStatus;
  }

  mCreatedEvent = (EFI_EVENT)(UINTN)0xAABBCCDD;
  *Event        = mCreatedEvent;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  mCloseEventCallCount++;
  mLastClosedEvent = Event;

  return EFI_SUCCESS;
}

STATIC
VOID
InitGuidHob (
  OUT EFI_HOB_GUID_TYPE  *Hob,
  IN  CONST EFI_GUID     *Guid,
  IN  UINT16             HobLength
  )
{
  ZeroMem (Hob, HobLength);
  Hob->Header.HobType   = EFI_HOB_TYPE_GUID_EXTENSION;
  Hob->Header.HobLength = HobLength;
  CopyGuid (&Hob->Name, Guid);
}

STATIC
VOID
InitPlatformResourceHob (
  IN UINT32  ActiveBootChain,
  IN UINTN   DataSize
  )
{
  UINT16  HobLength;

  assert_true (DataSize <= sizeof (mPlatformResourceHob.Data));

  HobLength = (UINT16)(sizeof (EFI_HOB_GUID_TYPE) + DataSize);
  ZeroMem (&mPlatformResourceHob, sizeof (mPlatformResourceHob));
  InitGuidHob (
    &mPlatformResourceHob.Hob,
    &gNVIDIAPlatformResourceDataGuid,
    HobLength
    );
  mPlatformResourceHob.Data.ActiveBootChain = ActiveBootChain;
  mReturnPlatformResourceHob                = TRUE;
}

STATIC
VOID
InitTestBootServices (
  VOID
  )
{
  UefiBootServicesTableInit ();

  gBS->LocateHandleBuffer                  = UnitTestLocateHandleBuffer;
  gBS->HandleProtocol                      = UnitTestHandleProtocol;
  gBS->InstallMultipleProtocolInterfaces   = UnitTestInstallMultipleProtocolInterfaces;
  gBS->UninstallMultipleProtocolInterfaces =
    UnitTestUninstallMultipleProtocolInterfaces;
  gBS->CreateEventEx = UnitTestCreateEventEx;
  gBS->CloseEvent    = UnitTestCloseEvent;
}

STATIC
VOID
InitNorFlashInfo (
  OUT FW_PARTITION_NOR_FLASH_INFO  *Info
  )
{
  ZeroMem (Info, sizeof (*Info));

  ZeroMem (&mNorFlash, sizeof (mNorFlash));
  mNorFlash.GetAttributes = UnitTestNorFlashGetAttributes;
  mNorFlash.Read          = UnitTestNorFlashRead;
  mNorFlash.Write         = UnitTestNorFlashWrite;
  mNorFlash.Erase         = UnitTestNorFlashErase;

  Info->Signature                 = FW_PARTITION_NOR_FLASH_INFO_SIGNATURE;
  Info->Bytes                     = TEST_FLASH_BYTES;
  Info->Attributes.BlockSize      = TEST_BLOCK_SIZE;
  Info->NorFlash                  = &mNorFlash;
  Info->UnalignedGptStart         = TEST_BLOCK_SIZE + 0x100;
  Info->DeviceInfo.DeviceRead     = FPNorFlashRead;
  Info->DeviceInfo.DeviceWrite    = FPNorFlashWrite;
  Info->DeviceInfo.BlockSize      = TEST_BLOCK_SIZE;
  Info->DeviceInfo.EraseBlockSize = TEST_BLOCK_SIZE;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  UINTN  Index;

  if (mNorFlashInfo != NULL) {
    FreePool (mNorFlashInfo);
  }

  mReadCallCount                        = 0;
  mWriteCallCount                       = 0;
  mEraseCallCount                       = 0;
  mGetAttributesCallCount               = 0;
  mConvertPointerCallCount              = 0;
  mLocateHandleBufferCallCount          = 0;
  mHandleProtocolCallCount              = 0;
  mDevicePathHandleProtocolCallCount    = 0;
  mNorFlashHandleProtocolCallCount      = 0;
  mConvertDevicePathToTextCallCount     = 0;
  mGptGetGptDataOffsetCallCount         = 0;
  mFwPartitionDeviceLibInitCallCount    = 0;
  mFwPartitionDeviceLibDeinitCallCount  = 0;
  mFwPartitionAddFromDeviceGptCallCount = 0;
  mBrBctUpdateDeviceLibInitCallCount    = 0;
  mBrBctUpdateDeviceLibDeinitCallCount  = 0;
  mFwPartitionAddressChangeCallCount    = 0;
  mBrBctAddressChangeCallCount          = 0;
  mInstallMultipleProtocolCallCount     = 0;
  mFwPartitionInstallCallCount          = 0;
  mBrBctInstallCallCount                = 0;
  mUninstallMultipleProtocolCallCount   = 0;
  mFwPartitionUninstallCallCount        = 0;
  mBrBctUninstallCallCount              = 0;
  mCreateEventExCallCount               = 0;
  mCloseEventCallCount                  = 0;
  mHandleCount                          = 1;
  mFwPartitionCount                     = 0;
  mInstallFailureCall                   = 0;
  mLastReadOffset                       = 0;
  mLastReadSize                         = 0;
  mLastWriteOffset                      = 0;
  mLastWriteSize                        = 0;
  mLastEraseLba                         = 0;
  mLastEraseCount                       = 0;
  mLastGptDataOffsetBootChain           = 0;
  mLastGptDataOffsetBlockSize           = 0;
  mLastFwPartitionActiveBootChain       = 0;
  mLastFwPartitionGptBootChain          = 0;
  mLastBrBctActiveBootChain             = 0;
  mLastBrBctEraseBlockSize              = 0;
  mLastGptDataOffsetDeviceSize          = 0;
  mLastFwPartitionMaxPartitions         = 0;
  mLastFwPartitionChipId                = 0;
  mLastFwPartitionGptDeviceSize         = 0;
  mLastReadBuffer                       = NULL;
  mLastWriteBuffer                      = NULL;
  mLastFwPartitionGptDeviceInfo         = NULL;
  mCreatedEvent                         = NULL;
  mLastClosedEvent                      = NULL;
  mReadStatus                           = EFI_SUCCESS;
  mWriteStatus                          = EFI_SUCCESS;
  mEraseStatus                          = EFI_SUCCESS;
  mLocateHandleBufferStatus             = EFI_SUCCESS;
  mFwPartitionDeviceLibInitStatus       = EFI_SUCCESS;
  mFwPartitionAddFromDeviceGptStatus    = EFI_SUCCESS;
  mBrBctUpdateDeviceLibInitStatus       = EFI_SUCCESS;
  mInstallMultipleProtocolStatus        = EFI_SUCCESS;
  mUninstallMultipleProtocolStatus      = EFI_SUCCESS;
  mCreateEventExStatus                  = EFI_SUCCESS;
  mPcdOverwriteActiveFwPartition        = FALSE;
  mLastFwPartitionOverwriteActive       = FALSE;
  mReturnPlatformResourceHob            = FALSE;
  mNorFlashInfo                         = NULL;
  mNumDevices                           = 0;
  mAddressChangeEvent                   = NULL;
  mActiveBootChain                      = 0;

  ZeroMem (&mNorFlash, sizeof (mNorFlash));
  mNorFlash.GetAttributes = UnitTestNorFlashGetAttributes;
  mNorFlash.Read          = UnitTestNorFlashRead;
  mNorFlash.Write         = UnitTestNorFlashWrite;
  mNorFlash.Erase         = UnitTestNorFlashErase;

  ZeroMem (&mNorFlashAttributes, sizeof (mNorFlashAttributes));
  mNorFlashAttributes.MemoryDensity = TEST_FLASH_BYTES;
  mNorFlashAttributes.BlockSize     = TEST_BLOCK_SIZE;

  ZeroMem (mDevicePaths, sizeof (mDevicePaths));
  ZeroMem (&mPlatformResourceHob, sizeof (mPlatformResourceHob));
  ZeroMem (mFwPartitionPrivate, sizeof (mFwPartitionPrivate));
  ZeroMem (&mBrBctPrivate, sizeof (mBrBctPrivate));

  mBrBctPrivate.Signature = BR_BCT_UPDATE_PRIVATE_DATA_SIGNATURE;

  for (Index = 0; Index < TEST_HANDLE_COUNT; Index++) {
    mDevicePaths[Index].Type      = END_DEVICE_PATH_TYPE;
    mDevicePaths[Index].SubType   = END_ENTIRE_DEVICE_PATH_SUBTYPE;
    mDevicePaths[Index].Length[0] = sizeof (EFI_DEVICE_PATH_PROTOCOL);
    mDevicePaths[Index].Length[1] = 0;

    mGetAttributesStatus[Index]    = EFI_SUCCESS;
    mDevicePathStatus[Index]       = EFI_SUCCESS;
    mNorFlashProtocolStatus[Index] = EFI_SUCCESS;
    mHandleNorFlash[Index]         = &mNorFlash;
  }

  for (Index = 0; Index < TEST_PARTITIONS; Index++) {
    mFwPartitionPrivate[Index].Signature              = FW_PARTITION_PRIVATE_DATA_SIGNATURE;
    mFwPartitionPrivate[Index].PartitionInfo.Name[0]  = (CHAR16)(L'0' + Index);
    mFwPartitionPrivate[Index].Protocol.PartitionName =
      mFwPartitionPrivate[Index].PartitionInfo.Name;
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
  InitTestBootServices ();
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (mNorFlashInfo != NULL) {
    FreePool (mNorFlashInfo);
    mNorFlashInfo = NULL;
  }

  mAddressChangeEvent = NULL;
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadValidatesBoundsAndDispatchesToNorFlash (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_NOR_FLASH_INFO  Info;
  UINT8                        Buffer[16];

  InitNorFlashInfo (&Info);

  UT_ASSERT_NOT_EFI_ERROR (
    FPNorFlashRead (
      L"uefi_a",
      &Info.DeviceInfo,
      0x20,
      sizeof (Buffer),
      Buffer
      )
    );
  UT_ASSERT_EQUAL (mReadCallCount, 1);
  UT_ASSERT_EQUAL (mLastReadOffset, 0x20);
  UT_ASSERT_EQUAL (mLastReadSize, sizeof (Buffer));
  UT_ASSERT_EQUAL ((UINTN)mLastReadBuffer, (UINTN)Buffer);

  UT_ASSERT_EQUAL (
    FPNorFlashRead (
      L"uefi_a",
      &Info.DeviceInfo,
      TEST_FLASH_BYTES - 4,
      sizeof (Buffer),
      Buffer
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mReadCallCount, 1);

  mReadStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_EQUAL (
    FPNorFlashRead (L"uefi_a", &Info.DeviceInfo, 0, sizeof (Buffer), Buffer),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEraseValidatesAlignmentAndRoundsBlockCount (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_NOR_FLASH_INFO  Info;

  InitNorFlashInfo (&Info);

  UT_ASSERT_NOT_EFI_ERROR (
    FPNorFlashErase (&Info.DeviceInfo, TEST_BLOCK_SIZE, TEST_BLOCK_SIZE + 1)
    );
  UT_ASSERT_EQUAL (mEraseCallCount, 1);
  UT_ASSERT_EQUAL (mLastEraseLba, 1);
  UT_ASSERT_EQUAL (mLastEraseCount, 2);

  UT_ASSERT_EQUAL (
    FPNorFlashErase (&Info.DeviceInfo, 1, TEST_BLOCK_SIZE),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mEraseCallCount, 1);

  mEraseStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_EQUAL (
    FPNorFlashErase (&Info.DeviceInfo, 0, TEST_BLOCK_SIZE),
    EFI_ACCESS_DENIED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWriteErasesAlignedRangesBeforeWriting (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_NOR_FLASH_INFO  Info;
  UINT8                        Buffer[16];

  InitNorFlashInfo (&Info);

  UT_ASSERT_NOT_EFI_ERROR (
    FPNorFlashWrite (
      L"uefi_a",
      &Info.DeviceInfo,
      TEST_BLOCK_SIZE,
      sizeof (Buffer),
      Buffer
      )
    );
  UT_ASSERT_EQUAL (mEraseCallCount, 1);
  UT_ASSERT_EQUAL (mLastEraseLba, 1);
  UT_ASSERT_EQUAL (mWriteCallCount, 1);
  UT_ASSERT_EQUAL (mLastWriteOffset, TEST_BLOCK_SIZE);
  UT_ASSERT_EQUAL (mLastWriteSize, sizeof (Buffer));
  UT_ASSERT_EQUAL ((UINTN)mLastWriteBuffer, (UINTN)Buffer);

  mEraseStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_EQUAL (
    FPNorFlashWrite (
      L"uefi_a",
      &Info.DeviceInfo,
      0,
      sizeof (Buffer),
      Buffer
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mWriteCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWriteHandlesUnalignedGptStart (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_NOR_FLASH_INFO  Info;
  UINT8                        Buffer[16];

  InitNorFlashInfo (&Info);

  UT_ASSERT_NOT_EFI_ERROR (
    FPNorFlashWrite (
      L"GPT",
      &Info.DeviceInfo,
      Info.UnalignedGptStart,
      sizeof (Buffer),
      Buffer
      )
    );
  UT_ASSERT_EQUAL (mEraseCallCount, 1);
  UT_ASSERT_EQUAL (mLastEraseLba, 1);
  UT_ASSERT_EQUAL (mLastEraseCount, 1);
  UT_ASSERT_EQUAL (mWriteCallCount, 1);
  UT_ASSERT_EQUAL (mLastWriteOffset, Info.UnalignedGptStart);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWriteSkipsEraseForUnalignedNonGptOffset (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_NOR_FLASH_INFO  Info;
  UINT8                        Buffer[16];

  InitNorFlashInfo (&Info);

  UT_ASSERT_NOT_EFI_ERROR (
    FPNorFlashWrite (
      L"uefi_a",
      &Info.DeviceInfo,
      1,
      sizeof (Buffer),
      Buffer
      )
    );
  UT_ASSERT_EQUAL (mEraseCallCount, 0);
  UT_ASSERT_EQUAL (mWriteCallCount, 1);
  UT_ASSERT_EQUAL (mLastWriteOffset, 1);
  UT_ASSERT_EQUAL (mLastWriteSize, sizeof (Buffer));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitDevicesSkipsFailuresAndCreatesDeviceInfo (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNorFlashInfo = AllocateRuntimeZeroPool (
                    MAX_NOR_FLASH_DEVICES * sizeof (*mNorFlashInfo)
                    );
  UT_ASSERT_NOT_NULL (mNorFlashInfo);

  mActiveBootChain           = BOOT_CHAIN_B;
  mHandleCount               = TEST_HANDLE_COUNT;
  mDevicePathStatus[0]       = EFI_NOT_FOUND;
  mNorFlashProtocolStatus[1] = EFI_DEVICE_ERROR;
  mGetAttributesStatus[0]    = EFI_ACCESS_DENIED;

  UT_ASSERT_NOT_EFI_ERROR (FPNorFlashInitDevices ());
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 7);
  UT_ASSERT_EQUAL (mDevicePathHandleProtocolCallCount, 4);
  UT_ASSERT_EQUAL (mNorFlashHandleProtocolCallCount, 3);
  UT_ASSERT_EQUAL (mGetAttributesCallCount, 2);
  UT_ASSERT_EQUAL (mConvertDevicePathToTextCallCount, 1);
  UT_ASSERT_EQUAL (mGptGetGptDataOffsetCallCount, 1);
  UT_ASSERT_EQUAL (mLastGptDataOffsetBootChain, BOOT_CHAIN_A);
  UT_ASSERT_EQUAL (mLastGptDataOffsetDeviceSize, TEST_FLASH_BYTES);
  UT_ASSERT_EQUAL (mLastGptDataOffsetBlockSize, TEST_BLOCK_SIZE);

  UT_ASSERT_EQUAL (mNumDevices, 1);
  UT_ASSERT_EQUAL (mNorFlashInfo[0].Signature, FW_PARTITION_NOR_FLASH_INFO_SIGNATURE);
  UT_ASSERT_EQUAL (mNorFlashInfo[0].Bytes, TEST_FLASH_BYTES);
  UT_ASSERT_EQUAL (mNorFlashInfo[0].Attributes.BlockSize, TEST_BLOCK_SIZE);
  UT_ASSERT_EQUAL ((UINTN)mNorFlashInfo[0].NorFlash, (UINTN)&mNorFlash);
  UT_ASSERT_EQUAL (
    (UINTN)mNorFlashInfo[0].DeviceInfo.DeviceRead,
    (UINTN)FPNorFlashRead
    );
  UT_ASSERT_EQUAL (
    (UINTN)mNorFlashInfo[0].DeviceInfo.DeviceWrite,
    (UINTN)FPNorFlashWrite
    );
  UT_ASSERT_EQUAL (mNorFlashInfo[0].DeviceInfo.BlockSize, TEST_BLOCK_SIZE);
  UT_ASSERT_EQUAL (mNorFlashInfo[0].DeviceInfo.EraseBlockSize, TEST_BLOCK_SIZE);
  UT_ASSERT_EQUAL (mNorFlashInfo[0].UnalignedGptStart, TEST_BLOCK_SIZE + 0x100);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitDevicesReturnsLocateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNorFlashInfo = AllocateRuntimeZeroPool (
                    MAX_NOR_FLASH_DEVICES * sizeof (*mNorFlashInfo)
                    );
  UT_ASSERT_NOT_NULL (mNorFlashInfo);

  mLocateHandleBufferStatus = EFI_NOT_FOUND;

  UT_ASSERT_EQUAL (FPNorFlashInitDevices (), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mNumDevices, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitDevicesStopsAtMaxDevices (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNorFlashInfo = AllocateRuntimeZeroPool (
                    MAX_NOR_FLASH_DEVICES * sizeof (*mNorFlashInfo)
                    );
  UT_ASSERT_NOT_NULL (mNorFlashInfo);

  mHandleCount = 2;

  UT_ASSERT_NOT_EFI_ERROR (FPNorFlashInitDevices ());
  UT_ASSERT_EQUAL (mNumDevices, MAX_NOR_FLASH_DEVICES);
  UT_ASSERT_EQUAL (mGetAttributesCallCount, 2);
  UT_ASSERT_EQUAL (mConvertDevicePathToTextCallCount, 2);
  UT_ASSERT_EQUAL (mGptGetGptDataOffsetCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRequiresPlatformResourceHob (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_EQUAL (
    FwPartitionNorFlashDxeInitialize (NULL, NULL),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibInitCallCount, 0);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializePropagatesFwPartitionLibFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitPlatformResourceHob (
    BOOT_CHAIN_B,
    sizeof (mPlatformResourceHob.Data)
    );
  mPcdOverwriteActiveFwPartition  = TRUE;
  mFwPartitionDeviceLibInitStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_EQUAL (
    FwPartitionNorFlashDxeInitialize (NULL, NULL),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mLastFwPartitionActiveBootChain, BOOT_CHAIN_B);
  UT_ASSERT_EQUAL (mLastFwPartitionMaxPartitions, MAX_FW_PARTITIONS);
  UT_ASSERT_TRUE (mLastFwPartitionOverwriteActive);
  UT_ASSERT_EQUAL (mLastFwPartitionChipId, T410_CHIP_ID);
  UT_ASSERT_EQUAL (mLastFwPartitionGptBootChain, BOOT_CHAIN_A);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeCleansUpDiscoveryFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  ExistingEvent;

  InitPlatformResourceHob (
    BOOT_CHAIN_A,
    sizeof (mPlatformResourceHob.Data)
    );
  ExistingEvent             = (EFI_EVENT)(UINTN)0x55667788;
  mAddressChangeEvent       = ExistingEvent;
  mLocateHandleBufferStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_EQUAL (
    FwPartitionNorFlashDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, ExistingEvent);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mNorFlashInfo, NULL);
  UT_ASSERT_EQUAL (mNumDevices, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallsPartitionsBrBctAndEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitPlatformResourceHob (
    BOOT_CHAIN_B,
    sizeof (mPlatformResourceHob.Data)
    );
  mPcdOverwriteActiveFwPartition = TRUE;
  mFwPartitionCount              = TEST_PARTITIONS;

  UT_ASSERT_NOT_EFI_ERROR (FwPartitionNorFlashDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mLastFwPartitionActiveBootChain, BOOT_CHAIN_B);
  UT_ASSERT_TRUE (mLastFwPartitionOverwriteActive);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mNumDevices, 1);
  UT_ASSERT_EQUAL (mFwPartitionAddFromDeviceGptCallCount, 1);
  UT_ASSERT_EQUAL (
    (UINTN)mLastFwPartitionGptDeviceInfo,
    (UINTN)&mNorFlashInfo[0].DeviceInfo
    );
  UT_ASSERT_EQUAL (mLastFwPartitionGptDeviceSize, TEST_FLASH_BYTES);
  UT_ASSERT_EQUAL (mFwPartitionInstallCallCount, TEST_PARTITIONS);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mLastBrBctActiveBootChain, BOOT_CHAIN_B);
  UT_ASSERT_EQUAL (mLastBrBctEraseBlockSize, TEST_BLOCK_SIZE);
  UT_ASSERT_EQUAL (mBrBctInstallCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventExCallCount, 1);
  UT_ASSERT_EQUAL (mAddressChangeEvent, mCreatedEvent);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibDeinitCallCount, 0);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibDeinitCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeCleansUpBrBctInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitPlatformResourceHob (
    BOOT_CHAIN_A,
    sizeof (mPlatformResourceHob.Data)
    );
  mFwPartitionCount              = 1;
  mInstallFailureCall            = 2;
  mInstallMultipleProtocolStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_EQUAL (
    FwPartitionNorFlashDxeInitialize (NULL, NULL),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mFwPartitionInstallCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctInstallCallCount, 1);
  UT_ASSERT_EQUAL (mFwPartitionUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUninstallCallCount, 0);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mNorFlashInfo, NULL);
  UT_ASSERT_EQUAL (mNumDevices, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeCleansUpCreateEventFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitPlatformResourceHob (
    BOOT_CHAIN_A,
    sizeof (mPlatformResourceHob.Data)
    );
  mFwPartitionCount    = 1;
  mCreateEventExStatus = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_EQUAL (
    FwPartitionNorFlashDxeInitialize (NULL, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mFwPartitionInstallCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctInstallCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventExCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mFwPartitionUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mNorFlashInfo, NULL);
  UT_ASSERT_EQUAL (mNumDevices, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAddressChangeConvertsDevicePointers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNorFlashInfo = AllocateZeroPool (sizeof (*mNorFlashInfo));
  UT_ASSERT_NOT_NULL (mNorFlashInfo);
  InitNorFlashInfo (mNorFlashInfo);
  mNumDevices = 1;

  FPNorFlashAddressChangeNotify (NULL, NULL);

  UT_ASSERT_EQUAL (mConvertPointerCallCount, 5);
  UT_ASSERT_EQUAL (mBrBctAddressChangeCallCount, 1);
  UT_ASSERT_EQUAL (mFwPartitionAddressChangeCallCount, 1);

  FreePool (mNorFlashInfo);
  mNorFlashInfo = NULL;
  mNumDevices   = 0;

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

  DEBUG ((DEBUG_INFO, "%a v%a\n", UNIT_TEST_NAME, UNIT_TEST_VERSION));

  Status = InitUnitTestFramework (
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
             "FW Partition NOR Flash",
             "FwPartitionNorFlash",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Read validates bounds and dispatches to NOR",
    "Read",
    TestReadValidatesBoundsAndDispatchesToNorFlash,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Erase validates alignment and rounds block count",
    "Erase",
    TestEraseValidatesAlignmentAndRoundsBlockCount,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Write erases aligned ranges before writing",
    "WriteAligned",
    TestWriteErasesAlignedRangesBeforeWriting,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Write handles unaligned GPT start",
    "WriteGpt",
    TestWriteHandlesUnalignedGptStart,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Write skips erase for unaligned non-GPT offset",
    "WriteUnalignedNoErase",
    TestWriteSkipsEraseForUnalignedNonGptOffset,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Init devices skips bad handles and creates device info",
    "InitDevicesSkipsFailures",
    TestInitDevicesSkipsFailuresAndCreatesDeviceInfo,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Init devices returns LocateHandleBuffer failure",
    "InitDevicesLocateFailure",
    TestInitDevicesReturnsLocateFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Init devices stops at max device count",
    "InitDevicesMax",
    TestInitDevicesStopsAtMaxDevices,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize requires platform resource HOB",
    "InitializeNoHob",
    TestInitializeRequiresPlatformResourceHob,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize propagates FwPartition lib failure",
    "InitializeFwLibFailure",
    TestInitializePropagatesFwPartitionLibFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize cleans up discovery failure",
    "InitializeDiscoveryFailure",
    TestInitializeCleansUpDiscoveryFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize installs partitions BR-BCT and event",
    "InitializeSuccess",
    TestInitializeInstallsPartitionsBrBctAndEvent,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize cleans up BR-BCT install failure",
    "InitializeBrBctInstallFailure",
    TestInitializeCleansUpBrBctInstallFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize cleans up CreateEventEx failure",
    "InitializeCreateEventFailure",
    TestInitializeCleansUpCreateEventFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Convert runtime device pointers",
    "AddressChange",
    TestAddressChangeConvertsDevicePointers,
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
