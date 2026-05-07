/** @file

  Host-based unit tests for FwPartitionBlockIoDxe.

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
#include <Protocol/BlockIo.h>

#define UNIT_TEST_NAME      "FwPartitionBlockIoDxe Unit Tests"
#define UNIT_TEST_VERSION   "1.0"
#define TEST_DEVICE_BYTES   0x4000
#define TEST_BLOCK_SIZE     0x200
#define TEST_IO_ALIGN       8
#define MAX_TEST_HANDLES    5
#define MAX_INSTALL_CALLS   8
#define MAX_BLOCK_IO_CALLS  8
#define TEST_EVENT          ((EFI_EVENT)(UINTN)0xE0000000)
#define TEST_HANDLE(Index)  ((EFI_HANDLE)(UINTN)(0x1000 + (Index)))

typedef struct {
  EFI_LBA       Lba;
  UINTN         Bytes;
  CONST VOID    *Buffer;
  EFI_STATUS    Status;
} BLOCK_IO_WRITE_CALL;

typedef struct {
  EFI_HOB_GUID_TYPE               Hob;
  TEGRA_PLATFORM_RESOURCE_INFO    Resource;
} TEST_PLATFORM_RESOURCE_HOB;

typedef struct {
  EFI_DEVICE_PATH_PROTOCOL    Node[4];
} TEST_DEVICE_PATH;

STATIC EFI_BLOCK_IO_PROTOCOL       mBlockIo;
STATIC EFI_BLOCK_IO_MEDIA          mMedia;
STATIC EFI_BLOCK_IO_PROTOCOL       mTestBlockIo[MAX_TEST_HANDLES];
STATIC EFI_BLOCK_IO_MEDIA          mTestMedia[MAX_TEST_HANDLES];
STATIC TEST_DEVICE_PATH            mTestDevicePath[MAX_TEST_HANDLES];
STATIC EFI_HANDLE                  mLocatedHandles[MAX_TEST_HANDLES];
STATIC UINTN                       mLocatedHandleCount;
STATIC EFI_STATUS                  mLocateHandleBufferStatus;
STATIC UINTN                       mLocateHandleBufferCallCount;
STATIC EFI_STATUS                  mBlockIoHandleStatus[MAX_TEST_HANDLES];
STATIC EFI_STATUS                  mDevicePathHandleStatus[MAX_TEST_HANDLES];
STATIC EFI_BLOCK_IO_PROTOCOL       *mBlockIoHandleInterface[MAX_TEST_HANDLES];
STATIC EFI_DEVICE_PATH_PROTOCOL    *mDevicePathHandleInterface[MAX_TEST_HANDLES];
STATIC UINTN                       mHandleProtocolCallCount;
STATIC UINTN                       mConvertDevicePathToTextCallCount;
STATIC CHAR16                      *mDevicePathText[MAX_TEST_HANDLES];
STATIC CHAR16                      mDeviceName0[] = L"BlockIo0";
STATIC CHAR16                      mDeviceName1[] = L"BlockIo1";
STATIC CHAR16                      mDeviceName2[] = L"BlockIo2";
STATIC CHAR16                      mDeviceName3[] = L"BlockIo3";
STATIC CHAR16                      mDeviceName4[] = L"BlockIo4";
STATIC UINTN                       mReadCallCount;
STATIC UINTN                       mWriteCallCount;
STATIC UINTN                       mConvertPointerCallCount;
STATIC EFI_LBA                     mLastReadLba;
STATIC UINTN                       mLastReadBytes;
STATIC VOID                        *mLastReadBuffer;
STATIC BLOCK_IO_WRITE_CALL         mWriteCalls[MAX_BLOCK_IO_CALLS];
STATIC EFI_STATUS                  mReadStatus;
STATIC EFI_STATUS                  mWriteStatus;
STATIC BOOLEAN                     mAtRuntime;
STATIC BOOLEAN                     mPcdOverwriteActiveFwPartition;
STATIC EFI_STATUS                  mFwPartitionDeviceLibInitStatus;
STATIC UINTN                       mFwPartitionDeviceLibInitCallCount;
STATIC UINT32                      mFwPartitionDeviceLibActiveBootChain;
STATIC BOOLEAN                     mFwPartitionDeviceLibOverwriteActive;
STATIC UINTN                       mFwPartitionDeviceLibChipId;
STATIC UINT32                      mFwPartitionDeviceLibGptBootChain;
STATIC UINTN                       mFwPartitionDeviceLibDeinitCallCount;
STATIC EFI_STATUS                  mFwPartitionAddFromGptStatus[2];
STATIC UINTN                       mFwPartitionAddFromGptCallCount;
STATIC FW_PARTITION_DEVICE_INFO    *mFwPartitionAddFromGptDeviceInfo[2];
STATIC UINT64                      mFwPartitionAddFromGptDeviceSize[2];
STATIC FW_PARTITION_PRIVATE_DATA   mFwPartitionPrivate[MAX_FW_PARTITIONS];
STATIC UINTN                       mFwPartitionCount;
STATIC EFI_STATUS                  mBrBctUpdateDeviceLibInitStatus;
STATIC UINTN                       mBrBctUpdateDeviceLibInitCallCount;
STATIC UINT32                      mBrBctUpdateActiveBootChain;
STATIC UINT32                      mBrBctUpdateEraseBlockSize;
STATIC UINTN                       mBrBctUpdateDeviceLibDeinitCallCount;
STATIC BR_BCT_UPDATE_PRIVATE_DATA  mBrBctUpdatePrivate;
STATIC TEST_PLATFORM_RESOURCE_HOB  mPlatformResourceHob;
STATIC BOOLEAN                     mReturnPlatformResourceHob;
STATIC EFI_STATUS                  mInstallStatus[MAX_INSTALL_CALLS];
STATIC UINTN                       mInstallCallCount;
STATIC UINTN                       mFwPartitionInstallCallCount;
STATIC UINTN                       mBrBctInstallCallCount;
STATIC EFI_STATUS                  mUninstallStatus;
STATIC UINTN                       mUninstallCallCount;
STATIC UINTN                       mFwPartitionUninstallCallCount;
STATIC UINTN                       mBrBctUninstallCallCount;
STATIC EFI_STATUS                  mCreateEventExStatus;
STATIC UINTN                       mCreateEventExCallCount;
STATIC EFI_EVENT_NOTIFY            mCreatedEventNotify;
STATIC CONST EFI_GUID              *mCreatedEventGroup;
STATIC UINTN                       mCloseEventCallCount;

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
#include "../FwPartitionBlockIoDxe.c"
#undef STATIC
#define STATIC  static

STATIC
EFI_STATUS
EFIAPI
UnitTestReadBlocks (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN UINT32                 MediaId,
  IN EFI_LBA                Lba,
  IN UINTN                  BufferSize,
  OUT VOID                  *Buffer
  )
{
  mReadCallCount++;
  mLastReadLba    = Lba;
  mLastReadBytes  = BufferSize;
  mLastReadBuffer = Buffer;

  return mReadStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestWriteBlocks (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN UINT32                 MediaId,
  IN EFI_LBA                Lba,
  IN UINTN                  BufferSize,
  IN VOID                   *Buffer
  )
{
  assert_true (mWriteCallCount < MAX_BLOCK_IO_CALLS);

  mWriteCalls[mWriteCallCount].Lba    = Lba;
  mWriteCalls[mWriteCallCount].Bytes  = BufferSize;
  mWriteCalls[mWriteCallCount].Buffer = Buffer;
  mWriteCalls[mWriteCallCount].Status = mWriteStatus;
  mWriteCallCount++;

  return mWriteStatus;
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
  mFwPartitionDeviceLibActiveBootChain = ActiveBootChain;
  mFwPartitionDeviceLibOverwriteActive = OverwriteActiveFwPartition;
  mFwPartitionDeviceLibChipId          = ChipId;
  mFwPartitionDeviceLibGptBootChain    = GptBootChain;

  assert_int_equal (MaxFwPartitions, MAX_FW_PARTITIONS);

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
  UINTN  Index;

  Index = mFwPartitionAddFromGptCallCount;
  assert_true (Index < ARRAY_SIZE (mFwPartitionAddFromGptStatus));

  mFwPartitionAddFromGptDeviceInfo[Index] = DeviceInfo;
  mFwPartitionAddFromGptDeviceSize[Index] = DeviceSizeInBytes;
  mFwPartitionAddFromGptCallCount++;

  return mFwPartitionAddFromGptStatus[Index];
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
}

EFI_STATUS
EFIAPI
BrBctUpdateDeviceLibInit (
  IN UINT32  ActiveBootChain,
  IN UINT32  EraseBlockSize
  )
{
  mBrBctUpdateDeviceLibInitCallCount++;
  mBrBctUpdateActiveBootChain = ActiveBootChain;
  mBrBctUpdateEraseBlockSize  = EraseBlockSize;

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
  return &mBrBctUpdatePrivate;
}

VOID
EFIAPI
BrBctUpdateAddressChangeHandler (
  IN FW_PARTITION_ADDRESS_CONVERT  ConvertFunction
  )
{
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

VOID *
EFIAPI
GetFirstGuidHob (
  IN CONST EFI_GUID  *NameGuid
  )
{
  if (mReturnPlatformResourceHob &&
      CompareGuid (NameGuid, &gNVIDIAPlatformResourceDataGuid))
  {
    return &mPlatformResourceHob.Hob;
  }

  return NULL;
}

CHAR16 *
EFIAPI
ConvertDevicePathToText (
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *DevicePath,
  IN BOOLEAN                         DisplayOnly,
  IN BOOLEAN                         AllowShortcuts
  )
{
  UINTN  Index;

  mConvertDevicePathToTextCallCount++;
  assert_true (DisplayOnly);
  assert_true (AllowShortcuts);

  for (Index = 0; Index < MAX_TEST_HANDLES; Index++) {
    if (DevicePath == mDevicePathHandleInterface[Index]) {
      return mDevicePathText[Index];
    }
  }

  return NULL;
}

EFI_DEVICE_PATH_PROTOCOL *
EFIAPI
NextDevicePathNode (
  IN CONST VOID  *Node
  )
{
  CONST EFI_DEVICE_PATH_PROTOCOL  *DevicePath;
  UINTN                           Length;

  DevicePath = Node;
  Length     = (UINTN)(DevicePath->Length[0] | (DevicePath->Length[1] << 8));

  return (EFI_DEVICE_PATH_PROTOCOL *)((UINT8 *)Node + Length);
}

BOOLEAN
EFIAPI
IsDevicePathEnd (
  IN CONST VOID  *Node
  )
{
  return IsDevicePathEndType (Node);
}

BOOLEAN
EFIAPI
IsDevicePathEndType (
  IN CONST VOID  *Node
  )
{
  CONST EFI_DEVICE_PATH_PROTOCOL  *DevicePath;

  DevicePath = Node;

  return (BOOLEAN)(DevicePath->Type == END_DEVICE_PATH_TYPE);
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
VOID
SetDevicePathNode (
  OUT EFI_DEVICE_PATH_PROTOCOL  *Node,
  IN  UINT8                     Type,
  IN  UINT8                     SubType
  )
{
  Node->Type      = Type;
  Node->SubType   = SubType;
  Node->Length[0] = sizeof (*Node);
  Node->Length[1] = 0;
}

STATIC
VOID
InitSdDevicePath (
  OUT TEST_DEVICE_PATH  *DevicePath
  )
{
  ZeroMem (DevicePath, sizeof (*DevicePath));
  SetDevicePathNode (&DevicePath->Node[0], MESSAGING_DEVICE_PATH, MSG_SD_DP);
  SetDevicePathNode (&DevicePath->Node[1], END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE);
}

STATIC
VOID
InitEmmcDevicePath (
  OUT TEST_DEVICE_PATH  *DevicePath
  )
{
  ZeroMem (DevicePath, sizeof (*DevicePath));
  SetDevicePathNode (&DevicePath->Node[0], MESSAGING_DEVICE_PATH, MSG_EMMC_DP);
  SetDevicePathNode (&DevicePath->Node[1], HARDWARE_DEVICE_PATH, HW_CONTROLLER_DP);
  SetDevicePathNode (&DevicePath->Node[2], END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE);
}

STATIC
VOID
InitUnsupportedDevicePath (
  OUT TEST_DEVICE_PATH  *DevicePath
  )
{
  ZeroMem (DevicePath, sizeof (*DevicePath));
  SetDevicePathNode (&DevicePath->Node[0], MESSAGING_DEVICE_PATH, MSG_USB_DP);
  SetDevicePathNode (&DevicePath->Node[1], END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE);
}

STATIC
VOID
InitEmmcWithoutControllerDevicePath (
  OUT TEST_DEVICE_PATH  *DevicePath
  )
{
  ZeroMem (DevicePath, sizeof (*DevicePath));
  SetDevicePathNode (&DevicePath->Node[0], MESSAGING_DEVICE_PATH, MSG_EMMC_DP);
  SetDevicePathNode (&DevicePath->Node[1], HARDWARE_DEVICE_PATH, 0x7F);
  SetDevicePathNode (&DevicePath->Node[2], END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE);
}

STATIC
VOID
InitSdHardDriveDevicePath (
  OUT TEST_DEVICE_PATH  *DevicePath
  )
{
  ZeroMem (DevicePath, sizeof (*DevicePath));
  SetDevicePathNode (&DevicePath->Node[0], MESSAGING_DEVICE_PATH, MSG_SD_DP);
  SetDevicePathNode (&DevicePath->Node[1], MEDIA_DEVICE_PATH, MEDIA_HARDDRIVE_DP);
  SetDevicePathNode (&DevicePath->Node[2], END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE);
}

STATIC
UINTN
FindLocatedHandleIndex (
  IN EFI_HANDLE  Handle
  )
{
  UINTN  Index;

  for (Index = 0; Index < MAX_TEST_HANDLES; Index++) {
    if (mLocatedHandles[Index] == Handle) {
      return Index;
    }
  }

  assert_true (FALSE);
  return 0;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateHandleBuffer (
  IN     EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN     EFI_GUID                *Protocol OPTIONAL,
  IN     VOID                    *SearchKey OPTIONAL,
  OUT    UINTN                   *NoHandles,
  OUT    EFI_HANDLE              **Buffer
  )
{
  UINTN       HandleBufferCount;
  EFI_HANDLE  *HandleBuffer;

  mLocateHandleBufferCallCount++;
  assert_int_equal (SearchType, ByProtocol);
  assert_true (CompareGuid (Protocol, &gEfiBlockIoProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (NoHandles);
  assert_non_null (Buffer);

  if (EFI_ERROR (mLocateHandleBufferStatus)) {
    return mLocateHandleBufferStatus;
  }

  assert_true (mLocatedHandleCount <= MAX_TEST_HANDLES);
  HandleBufferCount = (mLocatedHandleCount == 0) ? 1 : mLocatedHandleCount;
  HandleBuffer      = AllocateZeroPool (HandleBufferCount * sizeof (*HandleBuffer));
  assert_non_null (HandleBuffer);

  CopyMem (HandleBuffer, mLocatedHandles, mLocatedHandleCount * sizeof (*HandleBuffer));
  *NoHandles = mLocatedHandleCount;
  *Buffer    = HandleBuffer;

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
  UINTN  Index;

  mHandleProtocolCallCount++;
  assert_non_null (Interface);

  Index = FindLocatedHandleIndex (UserHandle);
  if (CompareGuid (Protocol, &gEfiBlockIoProtocolGuid)) {
    if (!EFI_ERROR (mBlockIoHandleStatus[Index])) {
      *Interface = mBlockIoHandleInterface[Index];
    }

    return mBlockIoHandleStatus[Index];
  }

  assert_true (CompareGuid (Protocol, &gEfiDevicePathProtocolGuid));
  if (!EFI_ERROR (mDevicePathHandleStatus[Index])) {
    *Interface = mDevicePathHandleInterface[Index];
  }

  return mDevicePathHandleStatus[Index];
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  VA_LIST     Args;
  EFI_GUID    *Protocol;
  VOID        *ProtocolInterface;
  EFI_STATUS  Status;
  UINTN       CallIndex;

  assert_non_null (Handle);

  CallIndex = mInstallCallCount;
  assert_true (CallIndex < ARRAY_SIZE (mInstallStatus));
  Status = mInstallStatus[CallIndex];
  mInstallCallCount++;

  VA_START (Args, Handle);
  Protocol          = VA_ARG (Args, EFI_GUID *);
  ProtocolInterface = VA_ARG (Args, VOID *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  assert_non_null (ProtocolInterface);
  if (CompareGuid (Protocol, &gNVIDIAFwPartitionProtocolGuid)) {
    mFwPartitionInstallCallCount++;
  } else {
    assert_true (CompareGuid (Protocol, &gNVIDIABrBctUpdateProtocolGuid));
    mBrBctInstallCallCount++;
  }

  if (!EFI_ERROR (Status) && (*Handle == NULL)) {
    *Handle = (EFI_HANDLE)(UINTN)(0x2000 + CallIndex);
  }

  return Status;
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
  VOID      *ProtocolInterface;

  mUninstallCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  Protocol          = VA_ARG (Args, EFI_GUID *);
  ProtocolInterface = VA_ARG (Args, VOID *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  assert_non_null (ProtocolInterface);
  if (CompareGuid (Protocol, &gNVIDIAFwPartitionProtocolGuid)) {
    mFwPartitionUninstallCallCount++;
  } else {
    assert_true (CompareGuid (Protocol, &gNVIDIABrBctUpdateProtocolGuid));
    mBrBctUninstallCallCount++;
  }

  return mUninstallStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCreateEventEx (
  IN UINT32            Type,
  IN EFI_TPL           NotifyTpl,
  IN EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN CONST VOID        *NotifyContext OPTIONAL,
  IN CONST EFI_GUID    *EventGroup OPTIONAL,
  OUT EFI_EVENT        *Event
  )
{
  mCreateEventExCallCount++;
  assert_int_equal (Type, EVT_NOTIFY_SIGNAL);
  assert_int_equal (NotifyTpl, TPL_NOTIFY);
  assert_null (NotifyContext);
  assert_non_null (Event);

  mCreatedEventNotify = NotifyFunction;
  mCreatedEventGroup  = EventGroup;

  if (EFI_ERROR (mCreateEventExStatus)) {
    return mCreateEventExStatus;
  }

  *Event = TEST_EVENT;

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
  assert_ptr_equal (Event, TEST_EVENT);

  return EFI_SUCCESS;
}

STATIC
VOID
InitTestBootServices (
  VOID
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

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
InitTestBlockIoHandle (
  IN UINTN    Index,
  IN BOOLEAN  LogicalPartition
  )
{
  assert_true (Index < MAX_TEST_HANDLES);

  ZeroMem (&mTestBlockIo[Index], sizeof (mTestBlockIo[Index]));
  ZeroMem (&mTestMedia[Index], sizeof (mTestMedia[Index]));

  mTestMedia[Index].MediaId          = (UINT32)(Index + 1);
  mTestMedia[Index].BlockSize        = TEST_BLOCK_SIZE;
  mTestMedia[Index].IoAlign          = TEST_IO_ALIGN;
  mTestMedia[Index].LastBlock        = (TEST_DEVICE_BYTES / TEST_BLOCK_SIZE) - 1;
  mTestMedia[Index].LogicalPartition = LogicalPartition;

  mTestBlockIo[Index].Media       = &mTestMedia[Index];
  mTestBlockIo[Index].ReadBlocks  = UnitTestReadBlocks;
  mTestBlockIo[Index].WriteBlocks = UnitTestWriteBlocks;

  mLocatedHandles[Index]            = TEST_HANDLE (Index);
  mBlockIoHandleInterface[Index]    = &mTestBlockIo[Index];
  mDevicePathHandleInterface[Index] = &mTestDevicePath[Index].Node[0];
}

STATIC
VOID
InitBlockIoInfo (
  OUT FW_PARTITION_BLOCK_IO_INFO  *Info
  )
{
  ZeroMem (Info, sizeof (*Info));
  ZeroMem (&mBlockIo, sizeof (mBlockIo));
  ZeroMem (&mMedia, sizeof (mMedia));

  mMedia.MediaId   = 1;
  mMedia.BlockSize = TEST_BLOCK_SIZE;
  mMedia.IoAlign   = TEST_IO_ALIGN;
  mMedia.LastBlock = (TEST_DEVICE_BYTES / TEST_BLOCK_SIZE) - 1;

  mBlockIo.Media       = &mMedia;
  mBlockIo.ReadBlocks  = UnitTestReadBlocks;
  mBlockIo.WriteBlocks = UnitTestWriteBlocks;

  Info->Signature              = FW_PARTITION_BLOCK_IO_INFO_SIGNATURE;
  Info->Bytes                  = TEST_DEVICE_BYTES;
  Info->BlockIo                = &mBlockIo;
  Info->DeviceInfo.DeviceRead  = FPBlockIoRead;
  Info->DeviceInfo.DeviceWrite = FPBlockIoWrite;
  Info->DeviceInfo.BlockSize   = TEST_BLOCK_SIZE;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mTestBlockIo, sizeof (mTestBlockIo));
  ZeroMem (mTestMedia, sizeof (mTestMedia));
  ZeroMem (mTestDevicePath, sizeof (mTestDevicePath));
  ZeroMem (mLocatedHandles, sizeof (mLocatedHandles));
  ZeroMem (mBlockIoHandleStatus, sizeof (mBlockIoHandleStatus));
  ZeroMem (mDevicePathHandleStatus, sizeof (mDevicePathHandleStatus));
  ZeroMem (mBlockIoHandleInterface, sizeof (mBlockIoHandleInterface));
  ZeroMem (mDevicePathHandleInterface, sizeof (mDevicePathHandleInterface));
  ZeroMem (mDevicePathText, sizeof (mDevicePathText));
  ZeroMem (mFwPartitionAddFromGptStatus, sizeof (mFwPartitionAddFromGptStatus));
  ZeroMem (mFwPartitionAddFromGptDeviceInfo, sizeof (mFwPartitionAddFromGptDeviceInfo));
  ZeroMem (mFwPartitionAddFromGptDeviceSize, sizeof (mFwPartitionAddFromGptDeviceSize));
  ZeroMem (mFwPartitionPrivate, sizeof (mFwPartitionPrivate));
  ZeroMem (&mBrBctUpdatePrivate, sizeof (mBrBctUpdatePrivate));
  ZeroMem (&mPlatformResourceHob, sizeof (mPlatformResourceHob));
  ZeroMem (mInstallStatus, sizeof (mInstallStatus));

  mDevicePathText[0] = mDeviceName0;
  mDevicePathText[1] = mDeviceName1;
  mDevicePathText[2] = mDeviceName2;
  mDevicePathText[3] = mDeviceName3;
  mDevicePathText[4] = mDeviceName4;

  mPlatformResourceHob.Hob.Header.HobType       = EFI_HOB_TYPE_GUID_EXTENSION;
  mPlatformResourceHob.Hob.Header.HobLength     = sizeof (mPlatformResourceHob);
  mPlatformResourceHob.Hob.Name                 = gNVIDIAPlatformResourceDataGuid;
  mPlatformResourceHob.Resource.ActiveBootChain = BOOT_CHAIN_B;

  mLocatedHandleCount                  = 0;
  mLocateHandleBufferStatus            = EFI_SUCCESS;
  mLocateHandleBufferCallCount         = 0;
  mHandleProtocolCallCount             = 0;
  mConvertDevicePathToTextCallCount    = 0;
  mReadCallCount                       = 0;
  mWriteCallCount                      = 0;
  mConvertPointerCallCount             = 0;
  mLastReadLba                         = 0;
  mLastReadBytes                       = 0;
  mLastReadBuffer                      = NULL;
  mReadStatus                          = EFI_SUCCESS;
  mWriteStatus                         = EFI_SUCCESS;
  mAtRuntime                           = FALSE;
  mPcdOverwriteActiveFwPartition       = FALSE;
  mFwPartitionDeviceLibInitStatus      = EFI_UNSUPPORTED;
  mFwPartitionDeviceLibInitCallCount   = 0;
  mFwPartitionDeviceLibActiveBootChain = 0;
  mFwPartitionDeviceLibOverwriteActive = FALSE;
  mFwPartitionDeviceLibChipId          = 0;
  mFwPartitionDeviceLibGptBootChain    = 0;
  mFwPartitionDeviceLibDeinitCallCount = 0;
  mFwPartitionAddFromGptCallCount      = 0;
  mFwPartitionCount                    = 0;
  mBrBctUpdateDeviceLibInitStatus      = EFI_NOT_FOUND;
  mBrBctUpdateDeviceLibInitCallCount   = 0;
  mBrBctUpdateActiveBootChain          = 0;
  mBrBctUpdateEraseBlockSize           = 0;
  mBrBctUpdateDeviceLibDeinitCallCount = 0;
  mBrBctUpdatePrivate.Signature        = BR_BCT_UPDATE_PRIVATE_DATA_SIGNATURE;
  mReturnPlatformResourceHob           = FALSE;
  mInstallCallCount                    = 0;
  mFwPartitionInstallCallCount         = 0;
  mBrBctInstallCallCount               = 0;
  mUninstallStatus                     = EFI_SUCCESS;
  mUninstallCallCount                  = 0;
  mFwPartitionUninstallCallCount       = 0;
  mBrBctUninstallCallCount             = 0;
  mCreateEventExStatus                 = EFI_SUCCESS;
  mCreateEventExCallCount              = 0;
  mCreatedEventNotify                  = NULL;
  mCreatedEventGroup                   = NULL;
  mCloseEventCallCount                 = 0;
  mBlockIoInfo                         = NULL;
  mNumDevices                          = 0;
  mAddressChangeEvent                  = NULL;
  ZeroMem (mWriteCalls, sizeof (mWriteCalls));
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
TestSetupWithBootServices (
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
TestTeardownWithBootServices (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (mBlockIoInfo != NULL) {
    FreePool (mBlockIoInfo);
    mBlockIoInfo = NULL;
  }

  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetTestState ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadValidatesAlignmentBoundsAndRuntime (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_BLOCK_IO_INFO  Info;
  UINT8                       AlignedBuffer[TEST_BLOCK_SIZE * 2]
  __attribute__ ((aligned (TEST_IO_ALIGN)));
  UINT8  UnalignedBuffer[TEST_BLOCK_SIZE + TEST_IO_ALIGN];

  InitBlockIoInfo (&Info);

  UT_ASSERT_NOT_EFI_ERROR (
    FPBlockIoRead (
      L"uefi_a",
      &Info.DeviceInfo,
      TEST_BLOCK_SIZE,
      sizeof (AlignedBuffer),
      AlignedBuffer
      )
    );
  UT_ASSERT_EQUAL (mReadCallCount, 1);
  UT_ASSERT_EQUAL (mLastReadLba, 1);
  UT_ASSERT_EQUAL (mLastReadBytes, sizeof (AlignedBuffer));
  UT_ASSERT_EQUAL ((UINTN)mLastReadBuffer, (UINTN)AlignedBuffer);

  UT_ASSERT_EQUAL (
    FPBlockIoRead (
      L"uefi_a",
      &Info.DeviceInfo,
      1,
      TEST_BLOCK_SIZE,
      AlignedBuffer
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    FPBlockIoRead (
      L"uefi_a",
      &Info.DeviceInfo,
      0,
      TEST_BLOCK_SIZE,
      &UnalignedBuffer[1]
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    FPBlockIoRead (
      L"uefi_a",
      &Info.DeviceInfo,
      0,
      TEST_BLOCK_SIZE - 1,
      AlignedBuffer
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    FPBlockIoRead (
      L"uefi_a",
      &Info.DeviceInfo,
      TEST_DEVICE_BYTES - TEST_BLOCK_SIZE,
      TEST_BLOCK_SIZE * 2,
      AlignedBuffer
      ),
    EFI_INVALID_PARAMETER
    );

  mAtRuntime = TRUE;
  UT_ASSERT_EQUAL (
    FPBlockIoRead (
      L"uefi_a",
      &Info.DeviceInfo,
      0,
      TEST_BLOCK_SIZE,
      AlignedBuffer
      ),
    EFI_UNSUPPORTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWriteUsesDirectBufferForAlignedFullBlocks (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_BLOCK_IO_INFO  Info;
  UINT8                       Buffer[TEST_BLOCK_SIZE * 2]
  __attribute__ ((aligned (TEST_IO_ALIGN)));

  InitBlockIoInfo (&Info);

  UT_ASSERT_NOT_EFI_ERROR (
    FPBlockIoWrite (
      L"uefi_a",
      &Info.DeviceInfo,
      TEST_BLOCK_SIZE,
      sizeof (Buffer),
      Buffer
      )
    );
  UT_ASSERT_EQUAL (mWriteCallCount, 1);
  UT_ASSERT_EQUAL (mWriteCalls[0].Lba, 1);
  UT_ASSERT_EQUAL (mWriteCalls[0].Bytes, sizeof (Buffer));
  UT_ASSERT_EQUAL ((UINTN)mWriteCalls[0].Buffer, (UINTN)Buffer);

  mWriteStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_EQUAL (
    FPBlockIoWrite (
      L"uefi_a",
      &Info.DeviceInfo,
      0,
      sizeof (Buffer),
      Buffer
      ),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWriteUsesLocalBufferForUnalignedPartialWrites (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_BLOCK_IO_INFO  Info;
  UINT8                       Buffer[TEST_BLOCK_SIZE + 4];
  UINTN                       Bytes;

  InitBlockIoInfo (&Info);
  SetMem (Buffer, sizeof (Buffer), 0x5A);
  Bytes = TEST_BLOCK_SIZE + 1;

  UT_ASSERT_NOT_EFI_ERROR (
    FPBlockIoWrite (
      L"uefi_a",
      &Info.DeviceInfo,
      0,
      Bytes,
      &Buffer[1]
      )
    );
  UT_ASSERT_EQUAL (mWriteCallCount, 1);
  UT_ASSERT_EQUAL (mWriteCalls[0].Lba, 0);
  UT_ASSERT_EQUAL (mWriteCalls[0].Bytes, TEST_BLOCK_SIZE * 2);
  UT_ASSERT_TRUE (mWriteCalls[0].Buffer != &Buffer[1]);
  UT_ASSERT_MEM_EQUAL (mWriteCalls[0].Buffer, &Buffer[1], Bytes);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWriteValidatesOffsetBoundsAndRuntime (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_PARTITION_BLOCK_IO_INFO  Info;
  UINT8                       Buffer[TEST_BLOCK_SIZE]
  __attribute__ ((aligned (TEST_IO_ALIGN)));

  InitBlockIoInfo (&Info);

  UT_ASSERT_EQUAL (
    FPBlockIoWrite (L"uefi_a", &Info.DeviceInfo, 1, sizeof (Buffer), Buffer),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    FPBlockIoWrite (
      L"uefi_a",
      &Info.DeviceInfo,
      TEST_DEVICE_BYTES,
      sizeof (Buffer),
      Buffer
      ),
    EFI_INVALID_PARAMETER
    );

  mAtRuntime = TRUE;
  UT_ASSERT_EQUAL (
    FPBlockIoWrite (L"uefi_a", &Info.DeviceInfo, 0, sizeof (Buffer), Buffer),
    EFI_UNSUPPORTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBootPartitionAccessSelectsSecondBootPartition (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Buffer[TEST_BLOCK_SIZE] __attribute__ ((aligned (TEST_IO_ALIGN)));

  mBlockIoInfo = AllocateZeroPool (
                   FW_PARTITION_BLOCK_IO_MAX_DEVICES * sizeof (*mBlockIoInfo)
                   );
  UT_ASSERT_NOT_NULL (mBlockIoInfo);

  InitBlockIoInfo (&mBlockIoInfo[FW_PARTITION_BOOT_PARTITION_ZERO]);
  InitBlockIoInfo (&mBlockIoInfo[FW_PARTITION_BOOT_PARTITION_ONE]);
  mBlockIoInfo[FW_PARTITION_BOOT_PARTITION_ZERO].Bytes = TEST_BLOCK_SIZE;

  UT_ASSERT_NOT_EFI_ERROR (
    FPBlockIoWriteBootPartition (
      L"boot",
      &mBlockIoInfo[FW_PARTITION_BOOT_PARTITION_ZERO].DeviceInfo,
      TEST_BLOCK_SIZE,
      sizeof (Buffer),
      Buffer
      )
    );
  UT_ASSERT_EQUAL (mWriteCallCount, 1);
  UT_ASSERT_EQUAL (mWriteCalls[0].Lba, 0);

  UT_ASSERT_NOT_EFI_ERROR (
    FPBlockIoReadBootPartition (
      L"boot",
      &mBlockIoInfo[FW_PARTITION_BOOT_PARTITION_ZERO].DeviceInfo,
      TEST_BLOCK_SIZE,
      sizeof (Buffer),
      Buffer
      )
    );
  UT_ASSERT_EQUAL (mReadCallCount, 1);
  UT_ASSERT_EQUAL (mLastReadLba, 0);

  FreePool (mBlockIoInfo);
  mBlockIoInfo = NULL;

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAddressChangeConvertsDevicePointers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mBlockIoInfo = AllocateZeroPool (sizeof (*mBlockIoInfo));
  UT_ASSERT_NOT_NULL (mBlockIoInfo);
  InitBlockIoInfo (mBlockIoInfo);
  mNumDevices = 1;

  FPBlockIoAddressChangeNotify (NULL, NULL);

  UT_ASSERT_EQUAL (mConvertPointerCallCount, 5);

  FreePool (mBlockIoInfo);
  mBlockIoInfo = NULL;
  mNumDevices  = 0;

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedDevicePathChecksFlashAndRejectsPartitions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TEST_DEVICE_PATH  DevicePath;

  InitEmmcDevicePath (&DevicePath);
  UT_ASSERT_TRUE (FPBlockIoIsSupportedDevicePath (&DevicePath.Node[0]));

  InitSdDevicePath (&DevicePath);
  UT_ASSERT_TRUE (FPBlockIoIsSupportedDevicePath (&DevicePath.Node[0]));

  InitUnsupportedDevicePath (&DevicePath);
  UT_ASSERT_FALSE (FPBlockIoIsSupportedDevicePath (&DevicePath.Node[0]));

  InitEmmcWithoutControllerDevicePath (&DevicePath);
  UT_ASSERT_FALSE (FPBlockIoIsSupportedDevicePath (&DevicePath.Node[0]));

  InitSdHardDriveDevicePath (&DevicePath);
  UT_ASSERT_FALSE (FPBlockIoIsSupportedDevicePath (&DevicePath.Node[0]));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitDevicesSkipsInvalidHandlesAndCreatesUserDevice (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mBlockIoInfo = AllocateZeroPool (
                   FW_PARTITION_BLOCK_IO_MAX_DEVICES * sizeof (*mBlockIoInfo)
                   );
  UT_ASSERT_NOT_NULL (mBlockIoInfo);

  mLocatedHandleCount     = MAX_TEST_HANDLES;
  mLocatedHandles[0]      = TEST_HANDLE (0);
  mBlockIoHandleStatus[0] = EFI_DEVICE_ERROR;

  InitTestBlockIoHandle (1, FALSE);
  InitSdDevicePath (&mTestDevicePath[1]);
  mDevicePathHandleStatus[1] = EFI_NOT_FOUND;

  InitTestBlockIoHandle (2, TRUE);
  InitSdDevicePath (&mTestDevicePath[2]);

  InitTestBlockIoHandle (3, FALSE);
  InitUnsupportedDevicePath (&mTestDevicePath[3]);

  InitTestBlockIoHandle (4, FALSE);
  InitSdDevicePath (&mTestDevicePath[4]);

  UT_ASSERT_NOT_EFI_ERROR (FPBlockIoInitDevices ());
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 9);
  UT_ASSERT_EQUAL (mConvertDevicePathToTextCallCount, 1);
  UT_ASSERT_EQUAL (mNumDevices, 1);
  UT_ASSERT_EQUAL (mBlockIoInfo[0].Bytes, TEST_DEVICE_BYTES);
  UT_ASSERT_EQUAL ((UINTN)mBlockIoInfo[0].BlockIo, (UINTN)&mTestBlockIo[4]);
  UT_ASSERT_EQUAL (
    (UINTN)mBlockIoInfo[0].DeviceInfo.DeviceName,
    (UINTN)mDeviceName4
    );
  UT_ASSERT_EQUAL (mBlockIoInfo[0].DeviceInfo.BlockSize, TEST_BLOCK_SIZE);
  UT_ASSERT_EQUAL (
    (UINTN)mBlockIoInfo[0].DeviceInfo.DeviceRead,
    (UINTN)FPBlockIoRead
    );
  UT_ASSERT_EQUAL (
    (UINTN)mBlockIoInfo[0].DeviceInfo.DeviceWrite,
    (UINTN)FPBlockIoWrite
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitDevicesCreatesBootDevicesAndStopsAtMax (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Index;

  mBlockIoInfo = AllocateZeroPool (
                   FW_PARTITION_BLOCK_IO_MAX_DEVICES * sizeof (*mBlockIoInfo)
                   );
  UT_ASSERT_NOT_NULL (mBlockIoInfo);

  mLocatedHandleCount = FW_PARTITION_BLOCK_IO_MAX_DEVICES + 1;
  for (Index = 0; Index < mLocatedHandleCount; Index++) {
    InitTestBlockIoHandle (Index, FALSE);
    InitSdDevicePath (&mTestDevicePath[Index]);
  }

  UT_ASSERT_NOT_EFI_ERROR (FPBlockIoInitDevices ());
  UT_ASSERT_EQUAL (mNumDevices, FW_PARTITION_BLOCK_IO_MAX_DEVICES);
  UT_ASSERT_EQUAL (
    mConvertDevicePathToTextCallCount,
    FW_PARTITION_BLOCK_IO_MAX_DEVICES + 1
    );
  UT_ASSERT_EQUAL (
    (UINTN)mBlockIoInfo[FW_PARTITION_USER_PARTITION].DeviceInfo.DeviceRead,
    (UINTN)FPBlockIoRead
    );
  UT_ASSERT_EQUAL (
    (UINTN)mBlockIoInfo[FW_PARTITION_USER_PARTITION].DeviceInfo.DeviceWrite,
    (UINTN)FPBlockIoWrite
    );
  UT_ASSERT_EQUAL (
    (UINTN)mBlockIoInfo[FW_PARTITION_BOOT_PARTITION_ZERO].DeviceInfo.DeviceRead,
    (UINTN)FPBlockIoReadBootPartition
    );
  UT_ASSERT_EQUAL (
    (UINTN)mBlockIoInfo[FW_PARTITION_BOOT_PARTITION_ONE].DeviceInfo.DeviceWrite,
    (UINTN)FPBlockIoWriteBootPartition
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsUnsupportedWithoutResourceHob (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_EQUAL (
    FwPartitionBlockIoDxeInitialize (NULL, NULL),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibInitCallCount, 0);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 0);
  UT_ASSERT_EQUAL ((UINTN)mBlockIoInfo, (UINTN)NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeDiscoversDeviceAddsGptAndCreatesEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mReturnPlatformResourceHob      = TRUE;
  mFwPartitionDeviceLibInitStatus = EFI_SUCCESS;
  mPcdOverwriteActiveFwPartition  = TRUE;
  mLocatedHandleCount             = 1;

  InitTestBlockIoHandle (0, FALSE);
  InitEmmcDevicePath (&mTestDevicePath[0]);

  UT_ASSERT_NOT_EFI_ERROR (FwPartitionBlockIoDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibActiveBootChain, BOOT_CHAIN_B);
  UT_ASSERT_TRUE (mFwPartitionDeviceLibOverwriteActive);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibChipId, T410_CHIP_ID);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibGptBootChain, BOOT_CHAIN_A);
  UT_ASSERT_EQUAL (mNumDevices, 1);
  UT_ASSERT_EQUAL (mFwPartitionAddFromGptCallCount, 1);
  UT_ASSERT_EQUAL (
    (UINTN)mFwPartitionAddFromGptDeviceInfo[0],
    (UINTN)&mBlockIoInfo[FW_PARTITION_USER_PARTITION].DeviceInfo
    );
  UT_ASSERT_EQUAL (mFwPartitionAddFromGptDeviceSize[0], TEST_DEVICE_BYTES);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUpdateActiveBootChain, BOOT_CHAIN_B);
  UT_ASSERT_EQUAL (mBrBctUpdateEraseBlockSize, 1);
  UT_ASSERT_EQUAL (mCreateEventExCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mCreatedEventNotify, (UINTN)FPBlockIoAddressChangeNotify);
  UT_ASSERT_TRUE (
    CompareGuid (mCreatedEventGroup, &gEfiEventVirtualAddressChangeGuid)
    );
  UT_ASSERT_EQUAL ((UINTN)mAddressChangeEvent, (UINTN)TEST_EVENT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeCleansUpDiscoveryFailureAndClosesEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mReturnPlatformResourceHob      = TRUE;
  mFwPartitionDeviceLibInitStatus = EFI_SUCCESS;
  mLocateHandleBufferStatus       = EFI_DEVICE_ERROR;
  mAddressChangeEvent             = TEST_EVENT;

  UT_ASSERT_EQUAL (
    FwPartitionBlockIoDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mBlockIoInfo, (UINTN)NULL);
  UT_ASSERT_EQUAL (mNumDevices, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeUninstallsFwProtocolsOnInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mReturnPlatformResourceHob      = TRUE;
  mFwPartitionDeviceLibInitStatus = EFI_SUCCESS;
  mFwPartitionCount               = 2;
  mInstallStatus[1]               = EFI_ACCESS_DENIED;

  UT_ASSERT_EQUAL (
    FwPartitionBlockIoDxeInitialize (NULL, NULL),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 2);
  UT_ASSERT_EQUAL (mFwPartitionInstallCallCount, 2);
  UT_ASSERT_EQUAL (mFwPartitionUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mFwPartitionPrivate[0].Handle, (UINTN)NULL);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsBrBctErrorAndSkipsEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mReturnPlatformResourceHob      = TRUE;
  mFwPartitionDeviceLibInitStatus = EFI_SUCCESS;
  mBrBctUpdateDeviceLibInitStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_EQUAL (
    FwPartitionBlockIoDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventExCallCount, 0);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeUninstallsBrBctProtocolOnEventFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mReturnPlatformResourceHob      = TRUE;
  mFwPartitionDeviceLibInitStatus = EFI_SUCCESS;
  mBrBctUpdateDeviceLibInitStatus = EFI_SUCCESS;
  mCreateEventExStatus            = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_EQUAL (
    FwPartitionBlockIoDxeInitialize (NULL, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctInstallCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventExCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUninstallCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mBrBctUpdatePrivate.Handle, (UINTN)NULL);
  UT_ASSERT_EQUAL (mFwPartitionDeviceLibDeinitCallCount, 1);
  UT_ASSERT_EQUAL (mBrBctUpdateDeviceLibDeinitCallCount, 1);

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
             "FW Partition BlockIo",
             "FwPartitionBlockIo",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Read validates alignment, bounds, and runtime",
    "ReadValidation",
    TestReadValidatesAlignmentBoundsAndRuntime,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Write aligned full blocks directly",
    "WriteDirect",
    TestWriteUsesDirectBufferForAlignedFullBlocks,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Write unaligned partial blocks through local buffer",
    "WriteLocalBuffer",
    TestWriteUsesLocalBufferForUnalignedPartialWrites,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Write validates offset, bounds, and runtime",
    "WriteValidation",
    TestWriteValidatesOffsetBoundsAndRuntime,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Boot partition offset selects second boot partition",
    "BootPartition",
    TestBootPartitionAccessSelectsSecondBootPartition,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Convert runtime device pointers",
    "AddressChange",
    TestAddressChangeConvertsDevicePointers,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Supported device path accepts flash and rejects partitions",
    "DevicePath",
    TestSupportedDevicePathChecksFlashAndRejectsPartitions,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Init devices skips invalid handles and creates user device",
    "InitDevicesSkips",
    TestInitDevicesSkipsInvalidHandlesAndCreatesUserDevice,
    TestSetupWithBootServices,
    TestTeardownWithBootServices,
    NULL
    );
  AddTestCase (
    Suite,
    "Init devices creates boot devices and stops at max",
    "InitDevicesBootMax",
    TestInitDevicesCreatesBootDevicesAndStopsAtMax,
    TestSetupWithBootServices,
    TestTeardownWithBootServices,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize returns unsupported without platform resource HOB",
    "InitializeNoHob",
    TestInitializeReturnsUnsupportedWithoutResourceHob,
    TestSetupWithBootServices,
    TestTeardownWithBootServices,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize discovers device, adds GPT, and creates event",
    "InitializeSuccess",
    TestInitializeDiscoversDeviceAddsGptAndCreatesEvent,
    TestSetupWithBootServices,
    TestTeardownWithBootServices,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize cleans discovery failure and closes event",
    "InitializeDiscoveryFailure",
    TestInitializeCleansUpDiscoveryFailureAndClosesEvent,
    TestSetupWithBootServices,
    TestTeardownWithBootServices,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize uninstalls FW protocols on install failure",
    "InitializeFwInstallFailure",
    TestInitializeUninstallsFwProtocolsOnInstallFailure,
    TestSetupWithBootServices,
    TestTeardownWithBootServices,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize returns BR-BCT error before event",
    "InitializeBrBctError",
    TestInitializeReturnsBrBctErrorAndSkipsEvent,
    TestSetupWithBootServices,
    TestTeardownWithBootServices,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize uninstalls BR-BCT protocol on event failure",
    "InitializeEventFailure",
    TestInitializeUninstallsBrBctProtocolOnEventFailure,
    TestSetupWithBootServices,
    TestTeardownWithBootServices,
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
