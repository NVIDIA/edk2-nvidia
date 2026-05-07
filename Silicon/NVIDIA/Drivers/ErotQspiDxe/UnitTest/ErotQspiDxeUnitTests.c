/** @file

  Host-based unit tests for ErotQspiDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/ErotQspiLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/DeviceTreeNode.h>
#include <Protocol/QspiController.h>

#define UNIT_TEST_NAME      "ErotQspiDxe Unit Tests"
#define UNIT_TEST_VERSION   "1.0"
#define TEST_QSPI_HANDLE    ((EFI_HANDLE)(UINTN)0x11110000)
#define TEST_EROT_HANDLE    ((EFI_HANDLE)(UINTN)0x22220000)
#define TEST_FDT_BASE       ((VOID *)(UINTN)0x33330000)
#define TEST_QSPI_OFFSET    0x10
#define TEST_EROT_OFFSET    0x20
#define TEST_SOCKET_OFFSET  0x30
#define TEST_CHIP_SELECT    1
#define TEST_NUM_CS         2
#define TEST_SOCKET         3

STATIC NVIDIA_DEVICE_TREE_NODE_PROTOCOL  mDeviceTreeNode;
STATIC NVIDIA_QSPI_CONTROLLER_PROTOCOL   mQspi;
STATIC EFI_HANDLE                        mHandles[1];
STATIC EROT_QSPI_PRIVATE_DATA            mPrivateStorage[2];
STATIC CHAR8                             mQspiName[]             = "qspi@0";
STATIC CHAR8                             mErotName[]             = "erot@1";
STATIC CHAR8                             mOtherName[]            = "flash@0";
STATIC CHAR8                             mSocketName[]           = "socket@3";
STATIC CHAR8                             mBadSocketName[]        = "pcie@0";
STATIC CHAR8                             mNonNumericSocketName[] = "socket@x";
STATIC CHAR8                             mDisabledStatus[]       = "disabled";
STATIC UINT32                            mRegProperty;
STATIC EFI_STATUS                        mLocateHandleBufferStatus;
STATIC EFI_STATUS                        mQspiHandleProtocolStatus;
STATIC EFI_STATUS                        mDtHandleProtocolStatus;
STATIC EFI_STATUS                        mErotQspiLibInitStatus;
STATIC EFI_STATUS                        mErotQspiAddErotStatus;
STATIC EFI_STATUS                        mInstallStatus;
STATIC EFI_STATUS                        mUninstallStatus;
STATIC EFI_STATUS                        mGetNumChipSelectsStatus;
STATIC UINTN                             mLocateHandleBufferCallCount;
STATIC UINTN                             mHandleProtocolCallCount;
STATIC UINTN                             mQspiHandleProtocolCallCount;
STATIC UINTN                             mDtHandleProtocolCallCount;
STATIC UINTN                             mGetNumChipSelectsCallCount;
STATIC UINTN                             mErotQspiLibInitCallCount;
STATIC UINTN                             mErotQspiAddErotCallCount;
STATIC UINTN                             mErotQspiLibDeinitCallCount;
STATIC UINTN                             mInstallCallCount;
STATIC UINTN                             mUninstallCallCount;
STATIC UINTN                             mLocatedHandleCount;
STATIC UINTN                             mLastLibInitNumDevices;
STATIC NVIDIA_QSPI_CONTROLLER_PROTOCOL   *mLastAddErotQspi;
STATIC UINT8                             mLastAddErotChipSelect;
STATIC UINT8                             mLastAddErotSocket;
STATIC EFI_HANDLE                        mLastInstallHandle;
STATIC EFI_HANDLE                        mLastUninstallHandle;
STATIC INT32                             mFirstSubnode;
STATIC INT32                             mSocketParentOffset;
STATIC UINT32                            mNodeChipSelect;
STATIC UINT8                             mNumChipSelects;
STATIC BOOLEAN                           mHasStatus;
STATIC BOOLEAN                           mHasReg;
STATIC BOOLEAN                           mBadRegLength;
STATIC BOOLEAN                           mUseErotSubnodeName;
STATIC BOOLEAN                           mUseGoodSocketName;
STATIC BOOLEAN                           mUseNonNumericSocketName;

#undef STATIC
#define STATIC
#include "../ErotQspiDxe.c"
#undef STATIC
#define STATIC  static

EROT_QSPI_PRIVATE_DATA  *mPrivate;
UINTN                   mNumErotQspis;

STATIC
EFI_STATUS
EFIAPI
UnitTestGetNumChipSelects (
  IN  NVIDIA_QSPI_CONTROLLER_PROTOCOL  *This,
  OUT UINT8                            *NumChipSelects
  )
{
  mGetNumChipSelectsCallCount++;
  assert_ptr_equal (This, &mQspi);
  assert_non_null (NumChipSelects);

  if (!EFI_ERROR (mGetNumChipSelectsStatus)) {
    *NumChipSelects = mNumChipSelects;
  }

  return mGetNumChipSelectsStatus;
}

EFI_STATUS
EFIAPI
ErotQspiLibInit (
  IN UINTN  NumDevices
  )
{
  mErotQspiLibInitCallCount++;
  mLastLibInitNumDevices = NumDevices;

  if (EFI_ERROR (mErotQspiLibInitStatus)) {
    return mErotQspiLibInitStatus;
  }

  mPrivate = mPrivateStorage;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
ErotQspiAddErot (
  IN NVIDIA_QSPI_CONTROLLER_PROTOCOL  *Qspi,
  IN UINT8                            ChipSelect,
  IN UINT8                            Socket,
  IN CONST EROT_QSPI_GPIO             *Gpio
  )
{
  mErotQspiAddErotCallCount++;
  mLastAddErotQspi       = Qspi;
  mLastAddErotChipSelect = ChipSelect;
  mLastAddErotSocket     = Socket;

  if (EFI_ERROR (mErotQspiAddErotStatus)) {
    return mErotQspiAddErotStatus;
  }

  mPrivate[mNumErotQspis].Handle = TEST_EROT_HANDLE;
  mNumErotQspis++;
  return EFI_SUCCESS;
}

VOID
EFIAPI
ErotQspiLibDeinit (
  VOID
  )
{
  mErotQspiLibDeinitCallCount++;
  mPrivate      = NULL;
  mNumErotQspis = 0;
}

UINT32
EFIAPI
Fdt32ToCpu (
  IN UINT32  Value
  )
{
  return SwapBytes32 (Value);
}

INT32
EFIAPI
FdtFirstSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       ParentOffset
  )
{
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (ParentOffset, TEST_QSPI_OFFSET);

  return mFirstSubnode;
}

INT32
EFIAPI
FdtNextSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, mFirstSubnode);

  return -FDT_ERR_NOTFOUND;
}

INT32
EFIAPI
FdtParentOffset (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, TEST_QSPI_OFFSET);

  return mSocketParentOffset;
}

CONST CHAR8 *
EFIAPI
FdtGetName (
  IN  VOID   *Fdt,
  IN  INT32  NodeOffset,
  OUT INT32  *Length OPTIONAL
  )
{
  CONST CHAR8  *Name;

  assert_ptr_equal (Fdt, TEST_FDT_BASE);

  switch (NodeOffset) {
    case TEST_QSPI_OFFSET:
      Name = mQspiName;
      break;
    case TEST_EROT_OFFSET:
      Name = mUseErotSubnodeName ? mErotName : mOtherName;
      break;
    case TEST_SOCKET_OFFSET:
      if (mUseGoodSocketName) {
        Name = mSocketName;
      } else if (mUseNonNumericSocketName) {
        Name = mNonNumericSocketName;
      } else {
        Name = mBadSocketName;
      }

      break;
    default:
      fail_msg ("unexpected FDT node offset %d", NodeOffset);
      return NULL;
  }

  if (Length != NULL) {
    *Length = (INT32)AsciiStrLen (Name);
  }

  return Name;
}

CONST VOID *
EFIAPI
FdtGetProp (
  IN  CONST VOID   *Fdt,
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Name,
  OUT INT32        *Length OPTIONAL
  )
{
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, TEST_EROT_OFFSET);

  if (AsciiStrCmp (Name, "status") == 0) {
    if (!mHasStatus) {
      return NULL;
    }

    if (Length != NULL) {
      *Length = sizeof (mDisabledStatus);
    }

    return mDisabledStatus;
  }

  assert_string_equal (Name, "reg");
  if (!mHasReg) {
    return NULL;
  }

  if (Length != NULL) {
    *Length = mBadRegLength ? (INT32)sizeof (UINT16) : (INT32)sizeof (mRegProperty);
  }

  mRegProperty = SwapBytes32 (mNodeChipSelect);
  return &mRegProperty;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateHandleBuffer (
  IN     EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN     EFI_GUID                *Protocol OPTIONAL,
  IN     VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN                   *NoHandles,
  OUT    EFI_HANDLE              **Buffer
  )
{
  mLocateHandleBufferCallCount++;
  assert_int_equal (SearchType, ByProtocol);
  assert_true (CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (NoHandles);
  assert_non_null (Buffer);

  if (EFI_ERROR (mLocateHandleBufferStatus)) {
    return mLocateHandleBufferStatus;
  }

  *NoHandles = mLocatedHandleCount;
  *Buffer    = AllocateCopyPool (sizeof (EFI_HANDLE) * mLocatedHandleCount, mHandles);
  assert_non_null (*Buffer);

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
  mHandleProtocolCallCount++;
  assert_ptr_equal (Handle, TEST_QSPI_HANDLE);
  assert_non_null (Protocol);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid)) {
    mQspiHandleProtocolCallCount++;
    if (EFI_ERROR (mQspiHandleProtocolStatus)) {
      return mQspiHandleProtocolStatus;
    }

    *Interface = &mQspi;
    return EFI_SUCCESS;
  }

  assert_true (CompareGuid (Protocol, &gNVIDIADeviceTreeNodeProtocolGuid));
  mDtHandleProtocolCallCount++;
  if (EFI_ERROR (mDtHandleProtocolStatus)) {
    return mDtHandleProtocolStatus;
  }

  *Interface = &mDeviceTreeNode;
  return EFI_SUCCESS;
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

  mInstallCallCount++;
  assert_non_null (Handle);
  mLastInstallHandle = *Handle;

  VA_START (Args, Handle);
  Protocol = VA_ARG (Args, EFI_GUID *);
  assert_true (CompareGuid (Protocol, &gNVIDIAMctpProtocolGuid));
  Interface = VA_ARG (Args, VOID *);
  assert_ptr_equal (Interface, &mPrivateStorage[0].Protocol);
  Protocol = VA_ARG (Args, EFI_GUID *);
  assert_null (Protocol);
  VA_END (Args);

  return mInstallStatus;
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

  mUninstallCallCount++;
  mLastUninstallHandle = Handle;

  VA_START (Args, Handle);
  Protocol = VA_ARG (Args, EFI_GUID *);
  assert_true (CompareGuid (Protocol, &gNVIDIAMctpProtocolGuid));
  Interface = VA_ARG (Args, VOID *);
  assert_ptr_equal (Interface, &mPrivateStorage[0].Protocol);
  Protocol = VA_ARG (Args, EFI_GUID *);
  assert_null (Protocol);
  VA_END (Args);

  return mUninstallStatus;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mDeviceTreeNode, sizeof (mDeviceTreeNode));
  ZeroMem (&mQspi, sizeof (mQspi));
  ZeroMem (&mPrivateStorage, sizeof (mPrivateStorage));

  mDeviceTreeNode.DeviceTreeBase = TEST_FDT_BASE;
  mDeviceTreeNode.NodeOffset     = TEST_QSPI_OFFSET;
  mQspi.GetNumChipSelects        = UnitTestGetNumChipSelects;
  mHandles[0]                    = TEST_QSPI_HANDLE;
  mPrivate                       = NULL;
  mNumErotQspis                  = 0;

  mLocateHandleBufferStatus = EFI_SUCCESS;
  mQspiHandleProtocolStatus = EFI_SUCCESS;
  mDtHandleProtocolStatus   = EFI_SUCCESS;
  mErotQspiLibInitStatus    = EFI_SUCCESS;
  mErotQspiAddErotStatus    = EFI_SUCCESS;
  mInstallStatus            = EFI_SUCCESS;
  mUninstallStatus          = EFI_SUCCESS;
  mGetNumChipSelectsStatus  = EFI_SUCCESS;
  mLocatedHandleCount       = ARRAY_SIZE (mHandles);
  mFirstSubnode             = TEST_EROT_OFFSET;
  mSocketParentOffset       = TEST_SOCKET_OFFSET;
  mNodeChipSelect           = TEST_CHIP_SELECT;
  mNumChipSelects           = TEST_NUM_CS;
  mHasStatus                = FALSE;
  mHasReg                   = TRUE;
  mBadRegLength             = FALSE;
  mUseErotSubnodeName       = TRUE;
  mUseGoodSocketName        = TRUE;
  mUseNonNumericSocketName  = FALSE;

  mLocateHandleBufferCallCount = 0;
  mHandleProtocolCallCount     = 0;
  mQspiHandleProtocolCallCount = 0;
  mDtHandleProtocolCallCount   = 0;
  mGetNumChipSelectsCallCount  = 0;
  mErotQspiLibInitCallCount    = 0;
  mErotQspiAddErotCallCount    = 0;
  mErotQspiLibDeinitCallCount  = 0;
  mInstallCallCount            = 0;
  mUninstallCallCount          = 0;
  mLastLibInitNumDevices       = 0;
  mLastAddErotQspi             = NULL;
  mLastAddErotChipSelect       = 0;
  mLastAddErotSocket           = 0;
  mLastInstallHandle           = NULL;
  mLastUninstallHandle         = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
ErotQspiDxeUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  gBS->LocateHandleBuffer                  = UnitTestLocateHandleBuffer;
  gBS->HandleProtocol                      = UnitTestHandleProtocol;
  gBS->InstallMultipleProtocolInterfaces   = UnitTestInstallMultipleProtocolInterfaces;
  gBS->UninstallMultipleProtocolInterfaces =
    UnitTestUninstallMultipleProtocolInterfaces;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
ErotQspiDxeUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNodeHasErotPresent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;

  ChipSelect = 0xff;
  UT_ASSERT_TRUE (ErotQspiNodeHasErot (TEST_FDT_BASE, TEST_QSPI_OFFSET, TEST_NUM_CS, &ChipSelect));
  UT_ASSERT_EQUAL (ChipSelect, TEST_CHIP_SELECT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNodeHasErotNoErot (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;

  mUseErotSubnodeName = FALSE;
  ChipSelect          = 0xff;

  UT_ASSERT_FALSE (ErotQspiNodeHasErot (TEST_FDT_BASE, TEST_QSPI_OFFSET, TEST_NUM_CS, &ChipSelect));
  UT_ASSERT_EQUAL (ChipSelect, 0xff);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNodeHasErotDisabled (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;

  mHasStatus = TRUE;
  ChipSelect = 0xff;

  UT_ASSERT_FALSE (ErotQspiNodeHasErot (TEST_FDT_BASE, TEST_QSPI_OFFSET, TEST_NUM_CS, &ChipSelect));
  UT_ASSERT_EQUAL (ChipSelect, 0xff);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNodeHasErotBadOrMissingReg (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;

  ChipSelect    = 0xff;
  mBadRegLength = TRUE;
  UT_ASSERT_FALSE (ErotQspiNodeHasErot (TEST_FDT_BASE, TEST_QSPI_OFFSET, TEST_NUM_CS, &ChipSelect));
  UT_ASSERT_EQUAL (ChipSelect, 0xff);

  mBadRegLength = FALSE;
  mHasReg       = FALSE;
  UT_ASSERT_FALSE (ErotQspiNodeHasErot (TEST_FDT_BASE, TEST_QSPI_OFFSET, TEST_NUM_CS, &ChipSelect));
  UT_ASSERT_EQUAL (ChipSelect, 0xff);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNodeHasErotChipSelectOutOfRange (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;

  mNodeChipSelect = TEST_NUM_CS;
  ChipSelect      = 0xff;

  UT_ASSERT_FALSE (ErotQspiNodeHasErot (TEST_FDT_BASE, TEST_QSPI_OFFSET, TEST_NUM_CS, &ChipSelect));
  UT_ASSERT_EQUAL (ChipSelect, 0xff);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNodeHasErotRejectsUntruncatedChipSelect (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;

  mNodeChipSelect = 256;
  ChipSelect      = 0xff;

  UT_ASSERT_FALSE (ErotQspiNodeHasErot (TEST_FDT_BASE, TEST_QSPI_OFFSET, TEST_NUM_CS, &ChipSelect));
  UT_ASSERT_EQUAL (ChipSelect, 0xff);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHasErotHandleProtocolFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;
  UINT8  Socket;

  mDtHandleProtocolStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_FALSE (ErotQspiHasErot (TEST_QSPI_HANDLE, TEST_NUM_CS, &ChipSelect, &Socket));
  UT_ASSERT_EQUAL (mDtHandleProtocolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHasErotBadSocketCases (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;
  UINT8  Socket;

  mSocketParentOffset = -FDT_ERR_NOTFOUND;
  UT_ASSERT_FALSE (ErotQspiHasErot (TEST_QSPI_HANDLE, TEST_NUM_CS, &ChipSelect, &Socket));

  mSocketParentOffset = TEST_SOCKET_OFFSET;
  mUseGoodSocketName  = FALSE;
  UT_ASSERT_FALSE (ErotQspiHasErot (TEST_QSPI_HANDLE, TEST_NUM_CS, &ChipSelect, &Socket));

  mUseNonNumericSocketName = TRUE;
  UT_ASSERT_FALSE (ErotQspiHasErot (TEST_QSPI_HANDLE, TEST_NUM_CS, &ChipSelect, &Socket));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHasErotGoodSocket (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;
  UINT8  Socket;

  ChipSelect = 0xff;
  Socket     = 0xff;

  UT_ASSERT_TRUE (ErotQspiHasErot (TEST_QSPI_HANDLE, TEST_NUM_CS, &ChipSelect, &Socket));
  UT_ASSERT_EQUAL (ChipSelect, TEST_CHIP_SELECT);
  UT_ASSERT_EQUAL (Socket, TEST_SOCKET);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeLocateHandleBufferFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocateHandleBufferStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (ErotQspiDxeInitialize (NULL, NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mErotQspiLibInitCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeLibInitFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mErotQspiLibInitStatus = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_STATUS_EQUAL (ErotQspiDxeInitialize (NULL, NULL), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mErotQspiLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mLastLibInitNumDevices, mLocatedHandleCount);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeQspiHandleProtocolFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mQspiHandleProtocolStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (ErotQspiDxeInitialize (NULL, NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mQspiHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeAddErotFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mErotQspiAddErotStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (ErotQspiDxeInitialize (NULL, NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mLastAddErotQspi, (UINTN)&mQspi);
  UT_ASSERT_EQUAL (mLastAddErotChipSelect, TEST_CHIP_SELECT);
  UT_ASSERT_EQUAL (mLastAddErotSocket, TEST_SOCKET);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeGetNumChipSelectsFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetNumChipSelectsStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (ErotQspiDxeInitialize (NULL, NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mGetNumChipSelectsCallCount, 1);
  UT_ASSERT_EQUAL (mDtHandleProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeNoDevicesFound (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mUseErotSubnodeName = FALSE;

  UT_ASSERT_STATUS_EQUAL (ErotQspiDxeInitialize (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallFailureCleanup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (ErotQspiDxeInitialize (NULL, NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mLastInstallHandle, TEST_EROT_HANDLE);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mLastUninstallHandle, TEST_EROT_HANDLE);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (ErotQspiDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mQspiHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mDtHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mGetNumChipSelectsCallCount, 1);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 0);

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
  UNIT_TEST_SUITE_HANDLE      NodeSuite;
  UNIT_TEST_SUITE_HANDLE      HasErotSuite;
  UNIT_TEST_SUITE_HANDLE      InitSuite;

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

  Status = CreateUnitTestSuite (&NodeSuite, Framework, "ERoT DT node", "ErotQspiNode", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (NodeSuite, "ERoT subnode present", "Present", TestNodeHasErotPresent, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (NodeSuite, "No ERoT subnode", "NoErot", TestNodeHasErotNoErot, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (NodeSuite, "Disabled ERoT subnode", "Disabled", TestNodeHasErotDisabled, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (NodeSuite, "Bad or missing reg", "BadReg", TestNodeHasErotBadOrMissingReg, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (NodeSuite, "Chip select out of range", "CsOutOfRange", TestNodeHasErotChipSelectOutOfRange, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (NodeSuite, "Reject untruncated reg value", "Reg256", TestNodeHasErotRejectsUntruncatedChipSelect, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);

  Status = CreateUnitTestSuite (&HasErotSuite, Framework, "QSPI ERoT lookup", "ErotQspiHasErot", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (HasErotSuite, "DT protocol failure", "DtProtocolFailure", TestHasErotHandleProtocolFailure, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (HasErotSuite, "Bad socket cases", "BadSocket", TestHasErotBadSocketCases, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (HasErotSuite, "Good socket returns CS and socket", "GoodSocket", TestHasErotGoodSocket, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);

  Status = CreateUnitTestSuite (&InitSuite, Framework, "Driver initialize", "ErotQspiDxeInitialize", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (InitSuite, "LocateHandleBuffer failure", "LocateFailure", TestInitializeLocateHandleBufferFailure, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "ErotQspiLibInit failure", "LibInitFailure", TestInitializeLibInitFailure, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "QSPI HandleProtocol failure", "QspiProtocolFailure", TestInitializeQspiHandleProtocolFailure, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "GetNumChipSelects failure", "GetNumChipSelectsFailure", TestInitializeGetNumChipSelectsFailure, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "AddErot failure", "AddErotFailure", TestInitializeAddErotFailure, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "No devices found", "NoDevices", TestInitializeNoDevicesFound, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "Install failure cleanup", "InstallFailureCleanup", TestInitializeInstallFailureCleanup, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "Success path", "Success", TestInitializeSuccess, ErotQspiDxeUnitTestSetup, ErotQspiDxeUnitTestTeardown, NULL);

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
