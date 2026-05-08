/** @file

  Host-based unit tests for Tpm2Dxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdlib.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/PcdLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/DevicePath.h>
#include <Protocol/DeviceTreeNode.h>
#include <Protocol/DriverBinding.h>
#include <Protocol/DriverHealth.h>
#include <Protocol/QspiController.h>
#include <Protocol/Tpm2.h>

#define UNIT_TEST_NAME     "Tpm2Dxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_IMAGE_HANDLE           ((EFI_HANDLE)(UINTN)0x11110000)
#define TEST_DRIVER_BINDING_HANDLE  ((EFI_HANDLE)(UINTN)0x22220000)
#define TEST_CONTROLLER             ((EFI_HANDLE)(UINTN)0x33330000)
#define TEST_CHILD_HANDLE           ((EFI_HANDLE)(UINTN)0x44440000)
#define TEST_OTHER_CHILD_HANDLE     ((EFI_HANDLE)(UINTN)0x55550000)
#define TEST_FDT_BASE               ((VOID *)(UINTN)0x66660000)
#define TEST_PARENT_NODE            0x20
#define TEST_OTHER_NODE             0x30
#define TEST_TPM_NODE               0x40
#define TEST_CHIP_SELECT            1
#define TEST_NUM_CHIP_SELECTS       4
#define TEST_TRANSFER_ADDR          0x24AB
#define TEST_MAX_ALLOCATIONS        32
#define TEST_MAX_SUBNODES           4

typedef enum {
  Tpm2TestInstallNone,
  Tpm2TestInstallTpm,
  Tpm2TestInstallCallerId
} TPM2_TEST_INSTALL_KIND;

STATIC NVIDIA_DEVICE_TREE_NODE_PROTOCOL  mDeviceTreeNode;
STATIC NVIDIA_QSPI_CONTROLLER_PROTOCOL   mQspiController;
STATIC EFI_DEVICE_PATH_PROTOCOL          mParentDevicePath;
STATIC EFI_SYSTEM_TABLE                  mSystemTable;

STATIC EFI_STATUS  mOpenQspiStatus;
STATIC EFI_STATUS  mOpenCallerIdStatus;
STATIC EFI_STATUS  mOpenTpm2Status;
STATIC EFI_STATUS  mCloseQspiStatus;
STATIC EFI_STATUS  mCloseCallerIdStatus;
STATIC EFI_STATUS  mHandleDeviceTreeStatus;
STATIC EFI_STATUS  mHandleDevicePathStatus;
STATIC EFI_STATUS  mInstallTpmStatus;
STATIC EFI_STATUS  mInstallCallerIdStatus;
STATIC EFI_STATUS  mUninstallTpmStatus;
STATIC EFI_STATUS  mUninstallCallerIdStatus;
STATIC EFI_STATUS  mInstallDriverBindingStatus;
STATIC EFI_STATUS  mApplyEnableStatus;
STATIC EFI_STATUS  mApplyDisableStatus;
STATIC EFI_STATUS  mTransactionStatus;

STATIC UINTN  mOpenQspiCallCount;
STATIC UINTN  mOpenCallerIdCallCount;
STATIC UINTN  mOpenTpm2CallCount;
STATIC UINTN  mCloseQspiCallCount;
STATIC UINTN  mCloseCallerIdCallCount;
STATIC UINTN  mHandleDeviceTreeCallCount;
STATIC UINTN  mHandleDevicePathCallCount;
STATIC UINTN  mInstallTpmCallCount;
STATIC UINTN  mInstallCallerIdCallCount;
STATIC UINTN  mUninstallTpmCallCount;
STATIC UINTN  mUninstallCallerIdCallCount;
STATIC UINTN  mInstallDriverBindingCallCount;
STATIC UINTN  mAppendDevicePathCallCount;
STATIC UINTN  mGetNumChipSelectsCallCount;
STATIC UINTN  mApplySettingsCallCount;
STATIC UINTN  mTransactionCallCount;
STATIC UINTN  mFdtFirstSubnodeCallCount;
STATIC UINTN  mFdtNextSubnodeCallCount;
STATIC UINTN  mFdtGetPropCallCount;
STATIC UINTN  mCompatibilityCheckCallCount;
STATIC UINTN  mIsTpmToBeEnabledCallCount;
STATIC UINTN  mAllocatePoolCallCount;
STATIC UINTN  mFreePoolCallCount;
STATIC UINTN  mSetDriverHealthStatusCallCount;

STATIC EFI_HANDLE                   mInstalledTpmHandle;
STATIC EFI_HANDLE                   mLastUninstalledTpmHandle;
STATIC EFI_HANDLE                   mStopRecognizedChild;
STATIC NVIDIA_TPM2_PROTOCOL         *mInstalledTpmProtocol;
STATIC NVIDIA_TPM2_PROTOCOL         *mStopTpm2Protocol;
STATIC EFI_DEVICE_PATH_PROTOCOL     *mInstalledTpmDevicePath;
STATIC VOID                         *mLastFreedBuffer;
STATIC VOID                         *mAllocatedBuffers[TEST_MAX_ALLOCATIONS];
STATIC UINTN                        mAllocatedBufferCount;
STATIC UINTN                        mAllocationLimit;
STATIC BOOLEAN                      mAppendReturnsNull;
STATIC TPM2_TEST_INSTALL_KIND       mLastInstallKind;
STATIC TPM2_TEST_INSTALL_KIND       mLastUninstallKind;
STATIC BOOLEAN                      mTpmEnableRequested;
STATIC UINT8                        mNumChipSelects;
STATIC INT32                        mSubnodes[TEST_MAX_SUBNODES];
STATIC UINTN                        mSubnodeCount;
STATIC INT32                        mCompatibleNode;
STATIC CONST CHAR8                  *mCompatibleString;
STATIC BOOLEAN                      mRegPropertyPresent;
STATIC UINT32                       mRegProperty;
STATIC INT32                        mRegPropertyLength;
STATIC QSPI_DEV_FEATURE             mLastAppliedFeature;
STATIC QSPI_TRANSACTION_PACKET      mLastPacket;
STATIC UINT8                        mLastTxData[TPM_MAX_TRANSFER_SIZE];
STATIC UINT8                        mReadData[TPM_MAX_TRANSFER_SIZE];
STATIC EFI_DRIVER_BINDING_PROTOCOL  *mInstalledDriverBinding;
STATIC EFI_HANDLE                   mInstallDriverImageHandle;
STATIC EFI_HANDLE                   mInstallDriverBindingHandle;
STATIC CONST EFI_SYSTEM_TABLE       *mInstallDriverSystemTable;
STATIC EFI_DRIVER_HEALTH_STATUS     mDriverHealthStatus;

VOID *
EFIAPI
UnitTestAllocateRuntimeZeroPool (
  IN UINTN  AllocationSize
  );

VOID
EFIAPI
UnitTestFreePool (
  IN VOID  *Buffer
  );

EFI_DEVICE_PATH_PROTOCOL *
EFIAPI
UnitTestAppendDevicePathNode (
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *Src1,
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *Src2
  );

#define MDEPKG_NDEBUG
#define AllocateRuntimeZeroPool  UnitTestAllocateRuntimeZeroPool
#define AppendDevicePathNode     UnitTestAppendDevicePathNode
#define FreePool                 UnitTestFreePool
#include "../Tpm2Dxe.c"
#undef FreePool
#undef AppendDevicePathNode
#undef AllocateRuntimeZeroPool

VOID *
EFIAPI
UnitTestAllocateRuntimeZeroPool (
  IN UINTN  AllocationSize
  )
{
  VOID  *Buffer;

  mAllocatePoolCallCount++;
  if (mAllocationLimit == 0) {
    return NULL;
  }

  mAllocationLimit--;
  Buffer = calloc (1, AllocationSize);
  assert_non_null (Buffer);
  assert_true (mAllocatedBufferCount < ARRAY_SIZE (mAllocatedBuffers));
  mAllocatedBuffers[mAllocatedBufferCount++] = Buffer;

  return Buffer;
}

VOID
EFIAPI
UnitTestFreePool (
  IN VOID  *Buffer
  )
{
  UINTN  Index;

  mFreePoolCallCount++;
  mLastFreedBuffer = Buffer;

  for (Index = 0; Index < mAllocatedBufferCount; Index++) {
    if (mAllocatedBuffers[Index] == Buffer) {
      free (Buffer);
      mAllocatedBuffers[Index] = NULL;
      return;
    }
  }
}

EFI_DEVICE_PATH_PROTOCOL *
EFIAPI
UnitTestAppendDevicePathNode (
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *Src1,
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *Src2
  )
{
  mAppendDevicePathCallCount++;
  assert_ptr_equal (Src1, &mParentDevicePath);
  assert_ptr_equal (Src2, (EFI_DEVICE_PATH_PROTOCOL *)&VendorDevicePath);

  if (mAppendReturnsNull) {
    return NULL;
  }

  return UnitTestAllocateRuntimeZeroPool (sizeof (VENDOR_DEVICE_PATH));
}

EFI_STATUS
EFIAPI
EfiLibInstallDriverBinding (
  IN CONST EFI_HANDLE             ImageHandle,
  IN CONST EFI_SYSTEM_TABLE       *SystemTable,
  IN EFI_DRIVER_BINDING_PROTOCOL  *DriverBinding,
  IN EFI_HANDLE                   DriverBindingHandle
  )
{
  mInstallDriverBindingCallCount++;
  mInstallDriverImageHandle   = ImageHandle;
  mInstallDriverSystemTable   = SystemTable;
  mInstalledDriverBinding     = DriverBinding;
  mInstallDriverBindingHandle = DriverBindingHandle;

  if (!EFI_ERROR (mInstallDriverBindingStatus)) {
    DriverBinding->ImageHandle         = ImageHandle;
    DriverBinding->DriverBindingHandle = DriverBindingHandle;
  }

  return mInstallDriverBindingStatus;
}

EFI_STATUS
EFIAPI
NvidiaInstallDriverModelProtocols (
  IN EFI_HANDLE                   ImageHandle,
  IN EFI_SYSTEM_TABLE             *SystemTable,
  IN EFI_DRIVER_BINDING_PROTOCOL  *DriverBinding,
  IN EFI_HANDLE                   DriverBindingHandle,
  IN CONST CHAR16                 *DriverName,
  IN CONST CHAR16                 *ControllerName OPTIONAL,
  IN EFI_GUID                     *ControllerProtocolGuid OPTIONAL
  )
{
  return EfiLibInstallDriverBinding (
           ImageHandle,
           SystemTable,
           DriverBinding,
           DriverBindingHandle
           );
}

EFI_STATUS
EFIAPI
NvidiaSetDriverHealthStatus (
  IN EFI_DRIVER_HEALTH_STATUS  HealthStatus
  )
{
  mSetDriverHealthStatusCallCount++;
  mDriverHealthStatus = HealthStatus;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvidiaSetDriverHealthStatusFromEfiStatus (
  IN EFI_STATUS  Status
  )
{
  mSetDriverHealthStatusCallCount++;
  mDriverHealthStatus = EFI_ERROR (Status) ?
                        EfiDriverHealthStatusFailed :
                        EfiDriverHealthStatusHealthy;

  return EFI_SUCCESS;
}

BOOLEAN
EFIAPI
IsTpmToBeEnabled (
  VOID
  )
{
  mIsTpmToBeEnabledCallCount++;
  return mTpmEnableRequested;
}

INT32
EFIAPI
FdtFirstSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       Offset
  )
{
  mFdtFirstSubnodeCallCount++;
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (Offset, TEST_PARENT_NODE);

  if (mSubnodeCount == 0) {
    return -1;
  }

  return mSubnodes[0];
}

INT32
EFIAPI
FdtNextSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       Offset
  )
{
  UINTN  Index;

  mFdtNextSubnodeCallCount++;
  assert_ptr_equal (Fdt, TEST_FDT_BASE);

  for (Index = 0; Index < mSubnodeCount; Index++) {
    if (mSubnodes[Index] == Offset) {
      if ((Index + 1) < mSubnodeCount) {
        return mSubnodes[Index + 1];
      }

      return -1;
    }
  }

  fail_msg ("unexpected FDT node offset %d", Offset);
  return -1;
}

CONST VOID *
EFIAPI
FdtGetProp (
  IN CONST VOID   *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN INT32        *Length
  )
{
  mFdtGetPropCallCount++;
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, mCompatibleNode);
  assert_string_equal (Name, "reg");

  if (Length != NULL) {
    *Length = mRegPropertyLength;
  }

  if (!mRegPropertyPresent) {
    return NULL;
  }

  return &mRegProperty;
}

EFI_STATUS
EFIAPI
DeviceTreeCheckNodeSingleCompatibility (
  IN CONST CHAR8  *Compatible,
  IN INT32        NodeOffset
  )
{
  mCompatibilityCheckCallCount++;
  assert_non_null (Compatible);

  if ((NodeOffset == mCompatibleNode) &&
      (mCompatibleString != NULL) &&
      (AsciiStrCmp (Compatible, mCompatibleString) == 0))
  {
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
TestQspiGetNumChipSelects (
  IN  NVIDIA_QSPI_CONTROLLER_PROTOCOL  *This,
  OUT UINT8                            *NumChipSelects
  )
{
  mGetNumChipSelectsCallCount++;
  assert_ptr_equal (This, &mQspiController);
  assert_non_null (NumChipSelects);

  *NumChipSelects = mNumChipSelects;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestQspiApplyDeviceSpecificSettings (
  IN NVIDIA_QSPI_CONTROLLER_PROTOCOL  *This,
  IN QSPI_DEV_FEATURE                 DeviceFeature
  )
{
  mApplySettingsCallCount++;
  mLastAppliedFeature = DeviceFeature;
  assert_ptr_equal (This, &mQspiController);

  if (DeviceFeature == QspiDevFeatWaitStateEn) {
    return mApplyEnableStatus;
  }

  if (DeviceFeature == QspiDevFeatWaitStateDis) {
    return mApplyDisableStatus;
  }

  return EFI_UNSUPPORTED;
}

STATIC
EFI_STATUS
EFIAPI
TestQspiPerformTransaction (
  IN NVIDIA_QSPI_CONTROLLER_PROTOCOL  *This,
  IN QSPI_TRANSACTION_PACKET          *Packet
  )
{
  mTransactionCallCount++;
  assert_ptr_equal (This, &mQspiController);
  assert_non_null (Packet);

  CopyMem (&mLastPacket, Packet, sizeof (mLastPacket));
  ZeroMem (mLastTxData, sizeof (mLastTxData));
  if ((Packet->TxBuf != NULL) && (Packet->TxLen > 0)) {
    assert_true (Packet->TxLen <= sizeof (mLastTxData));
    CopyMem (mLastTxData, Packet->TxBuf, Packet->TxLen);
  }

  if ((Packet->RxBuf != NULL) && (Packet->RxLen > 0)) {
    assert_true (Packet->RxLen <= sizeof (mReadData));
    CopyMem (Packet->RxBuf, mReadData, Packet->RxLen);
  }

  return mTransactionStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestOpenProtocol (
  IN  EFI_HANDLE  UserHandle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface OPTIONAL,
  IN  EFI_HANDLE  AgentHandle,
  IN  EFI_HANDLE  ControllerHandle,
  IN  UINT32      Attributes
  )
{
  assert_true (
    CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid) ||
    CompareGuid (Protocol, &gEfiCallerIdGuid) ||
    CompareGuid (Protocol, &gNVIDIATpm2ProtocolGuid)
    );
  assert_ptr_equal (AgentHandle, TEST_DRIVER_BINDING_HANDLE);

  if (CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid)) {
    mOpenQspiCallCount++;
    assert_ptr_equal (UserHandle, TEST_CONTROLLER);
    assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);
    assert_int_equal (Attributes, EFI_OPEN_PROTOCOL_BY_DRIVER);

    if (!EFI_ERROR (mOpenQspiStatus) && (Interface != NULL)) {
      *Interface = &mQspiController;
    }

    return mOpenQspiStatus;
  }

  if (CompareGuid (Protocol, &gEfiCallerIdGuid)) {
    mOpenCallerIdCallCount++;
    assert_ptr_equal (UserHandle, TEST_CONTROLLER);
    assert_ptr_equal (ControllerHandle, TEST_CHILD_HANDLE);
    assert_int_equal (Attributes, EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER);

    if (!EFI_ERROR (mOpenCallerIdStatus) && (Interface != NULL)) {
      *Interface = NULL;
    }

    return mOpenCallerIdStatus;
  }

  mOpenTpm2CallCount++;
  assert_int_equal (Attributes, EFI_OPEN_PROTOCOL_GET_PROTOCOL);
  assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);
  if (UserHandle != mStopRecognizedChild) {
    return EFI_UNSUPPORTED;
  }

  if (!EFI_ERROR (mOpenTpm2Status) && (Interface != NULL)) {
    *Interface = mStopTpm2Protocol;
  }

  return mOpenTpm2Status;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseProtocol (
  IN EFI_HANDLE  UserHandle,
  IN EFI_GUID    *Protocol,
  IN EFI_HANDLE  AgentHandle,
  IN EFI_HANDLE  ControllerHandle
  )
{
  assert_ptr_equal (AgentHandle, TEST_DRIVER_BINDING_HANDLE);

  if (CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid)) {
    mCloseQspiCallCount++;
    assert_ptr_equal (UserHandle, TEST_CONTROLLER);
    assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);
    return mCloseQspiStatus;
  }

  assert_true (CompareGuid (Protocol, &gEfiCallerIdGuid));
  mCloseCallerIdCallCount++;
  assert_ptr_equal (UserHandle, TEST_CONTROLLER);
  return mCloseCallerIdStatus;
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
  assert_ptr_equal (UserHandle, TEST_CONTROLLER);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gNVIDIADeviceTreeNodeProtocolGuid)) {
    mHandleDeviceTreeCallCount++;
    if (!EFI_ERROR (mHandleDeviceTreeStatus)) {
      *Interface = &mDeviceTreeNode;
    }

    return mHandleDeviceTreeStatus;
  }

  assert_true (CompareGuid (Protocol, &gEfiDevicePathProtocolGuid));
  mHandleDevicePathCallCount++;
  if (!EFI_ERROR (mHandleDevicePathStatus)) {
    *Interface = &mParentDevicePath;
  }

  return mHandleDevicePathStatus;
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
  EFI_GUID  *SecondProtocol;
  VOID      *SecondInterface;
  VOID      *Terminator;

  assert_non_null (Handle);

  VA_START (Args, Handle);
  Protocol  = VA_ARG (Args, EFI_GUID *);
  Interface = VA_ARG (Args, VOID *);

  if (CompareGuid (Protocol, &gNVIDIATpm2ProtocolGuid)) {
    mInstallTpmCallCount++;
    mLastInstallKind = Tpm2TestInstallTpm;
    assert_null (*Handle);
    assert_non_null (Interface);

    SecondProtocol  = VA_ARG (Args, EFI_GUID *);
    SecondInterface = VA_ARG (Args, VOID *);
    Terminator      = VA_ARG (Args, VOID *);
    assert_true (CompareGuid (SecondProtocol, &gEfiDevicePathProtocolGuid));
    assert_non_null (SecondInterface);
    assert_null (Terminator);

    if (!EFI_ERROR (mInstallTpmStatus)) {
      *Handle                 = TEST_CHILD_HANDLE;
      mInstalledTpmHandle     = *Handle;
      mInstalledTpmProtocol   = (NVIDIA_TPM2_PROTOCOL *)Interface;
      mInstalledTpmDevicePath = (EFI_DEVICE_PATH_PROTOCOL *)SecondInterface;
    }

    VA_END (Args);
    return mInstallTpmStatus;
  }

  assert_true (CompareGuid (Protocol, &gEfiCallerIdGuid));
  mInstallCallerIdCallCount++;
  mLastInstallKind = Tpm2TestInstallCallerId;
  assert_ptr_equal (*Handle, TEST_CONTROLLER);
  assert_null (Interface);
  Terminator = VA_ARG (Args, VOID *);
  assert_null (Terminator);
  VA_END (Args);

  return mInstallCallerIdStatus;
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
  EFI_GUID  *SecondProtocol;
  VOID      *SecondInterface;
  VOID      *Terminator;

  VA_START (Args, Handle);
  Protocol  = VA_ARG (Args, EFI_GUID *);
  Interface = VA_ARG (Args, VOID *);

  if (CompareGuid (Protocol, &gNVIDIATpm2ProtocolGuid)) {
    mUninstallTpmCallCount++;
    mLastUninstallKind        = Tpm2TestInstallTpm;
    mLastUninstalledTpmHandle = Handle;
    assert_non_null (Interface);

    SecondProtocol  = VA_ARG (Args, EFI_GUID *);
    SecondInterface = VA_ARG (Args, VOID *);
    Terminator      = VA_ARG (Args, VOID *);
    assert_true (CompareGuid (SecondProtocol, &gEfiDevicePathProtocolGuid));
    assert_non_null (SecondInterface);
    assert_null (Terminator);

    VA_END (Args);
    return mUninstallTpmStatus;
  }

  assert_true (CompareGuid (Protocol, &gEfiCallerIdGuid));
  mUninstallCallerIdCallCount++;
  mLastUninstallKind = Tpm2TestInstallCallerId;
  assert_ptr_equal (Handle, TEST_CONTROLLER);
  assert_null (Interface);
  Terminator = VA_ARG (Args, VOID *);
  assert_null (Terminator);
  VA_END (Args);

  return mUninstallCallerIdStatus;
}

STATIC
VOID
FreeTrackedAllocations (
  VOID
  )
{
  UINTN  Index;

  for (Index = 0; Index < mAllocatedBufferCount; Index++) {
    if (mAllocatedBuffers[Index] != NULL) {
      free (mAllocatedBuffers[Index]);
      mAllocatedBuffers[Index] = NULL;
    }
  }
}

STATIC
VOID
SetDefaultDeviceTree (
  VOID
  )
{
  mSubnodeCount     = 2;
  mSubnodes[0]      = TEST_OTHER_NODE;
  mSubnodes[1]      = TEST_TPM_NODE;
  mCompatibleNode   = TEST_TPM_NODE;
  mCompatibleString = TpmCompatibilityMap[0];
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  FreeTrackedAllocations ();

  ZeroMem (&mDeviceTreeNode, sizeof (mDeviceTreeNode));
  ZeroMem (&mQspiController, sizeof (mQspiController));
  ZeroMem (&mParentDevicePath, sizeof (mParentDevicePath));
  ZeroMem (&mSystemTable, sizeof (mSystemTable));
  ZeroMem (mAllocatedBuffers, sizeof (mAllocatedBuffers));
  ZeroMem (mSubnodes, sizeof (mSubnodes));
  ZeroMem (&mLastPacket, sizeof (mLastPacket));
  ZeroMem (mLastTxData, sizeof (mLastTxData));
  ZeroMem (mReadData, sizeof (mReadData));

  mDeviceTreeNode.DeviceTreeBase = TEST_FDT_BASE;
  mDeviceTreeNode.NodeOffset     = TEST_PARENT_NODE;
  mParentDevicePath.Type         = END_DEVICE_PATH_TYPE;
  mParentDevicePath.SubType      = END_ENTIRE_DEVICE_PATH_SUBTYPE;
  mParentDevicePath.Length[0]    = sizeof (EFI_DEVICE_PATH_PROTOCOL);
  mParentDevicePath.Length[1]    = 0;

  mQspiController.GetNumChipSelects           = TestQspiGetNumChipSelects;
  mQspiController.ApplyDeviceSpecificSettings = TestQspiApplyDeviceSpecificSettings;
  mQspiController.PerformTransaction          = TestQspiPerformTransaction;

  mOpenQspiStatus             = EFI_SUCCESS;
  mOpenCallerIdStatus         = EFI_SUCCESS;
  mOpenTpm2Status             = EFI_SUCCESS;
  mCloseQspiStatus            = EFI_SUCCESS;
  mCloseCallerIdStatus        = EFI_SUCCESS;
  mHandleDeviceTreeStatus     = EFI_SUCCESS;
  mHandleDevicePathStatus     = EFI_SUCCESS;
  mInstallTpmStatus           = EFI_SUCCESS;
  mInstallCallerIdStatus      = EFI_SUCCESS;
  mUninstallTpmStatus         = EFI_SUCCESS;
  mUninstallCallerIdStatus    = EFI_SUCCESS;
  mInstallDriverBindingStatus = EFI_SUCCESS;
  mApplyEnableStatus          = EFI_SUCCESS;
  mApplyDisableStatus         = EFI_SUCCESS;
  mTransactionStatus          = EFI_SUCCESS;

  mOpenQspiCallCount              = 0;
  mOpenCallerIdCallCount          = 0;
  mOpenTpm2CallCount              = 0;
  mCloseQspiCallCount             = 0;
  mCloseCallerIdCallCount         = 0;
  mHandleDeviceTreeCallCount      = 0;
  mHandleDevicePathCallCount      = 0;
  mInstallTpmCallCount            = 0;
  mInstallCallerIdCallCount       = 0;
  mUninstallTpmCallCount          = 0;
  mUninstallCallerIdCallCount     = 0;
  mInstallDriverBindingCallCount  = 0;
  mAppendDevicePathCallCount      = 0;
  mGetNumChipSelectsCallCount     = 0;
  mApplySettingsCallCount         = 0;
  mTransactionCallCount           = 0;
  mFdtFirstSubnodeCallCount       = 0;
  mFdtNextSubnodeCallCount        = 0;
  mFdtGetPropCallCount            = 0;
  mCompatibilityCheckCallCount    = 0;
  mIsTpmToBeEnabledCallCount      = 0;
  mAllocatePoolCallCount          = 0;
  mFreePoolCallCount              = 0;
  mSetDriverHealthStatusCallCount = 0;
  mDriverHealthStatus             = EfiDriverHealthStatusHealthy;

  mInstalledTpmHandle         = NULL;
  mLastUninstalledTpmHandle   = NULL;
  mStopRecognizedChild        = TEST_CHILD_HANDLE;
  mInstalledTpmProtocol       = NULL;
  mStopTpm2Protocol           = NULL;
  mInstalledTpmDevicePath     = NULL;
  mLastFreedBuffer            = NULL;
  mAllocatedBufferCount       = 0;
  mAllocationLimit            = MAX_UINTN;
  mAppendReturnsNull          = FALSE;
  mLastInstallKind            = Tpm2TestInstallNone;
  mLastUninstallKind          = Tpm2TestInstallNone;
  mTpmEnableRequested         = TRUE;
  mNumChipSelects             = TEST_NUM_CHIP_SELECTS;
  mRegPropertyPresent         = TRUE;
  mRegProperty                = SwapBytes32 (TEST_CHIP_SELECT);
  mRegPropertyLength          = sizeof (mRegProperty);
  mLastAppliedFeature         = QspiDevFeatUnknown;
  mInstalledDriverBinding     = NULL;
  mInstallDriverImageHandle   = NULL;
  mInstallDriverBindingHandle = NULL;
  mInstallDriverSystemTable   = NULL;

  SetDefaultDeviceTree ();
  gTpm2DxeDriverBinding.DriverBindingHandle = TEST_DRIVER_BINDING_HANDLE;
  gTpm2DxeDriverBinding.ImageHandle         = TEST_IMAGE_HANDLE;

  PcdSetBoolS (PcdTpmPresent, FALSE);
  PcdSetBoolS (PcdTpmEnable, FALSE);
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

  gBS->OpenProtocol                        = UnitTestOpenProtocol;
  gBS->CloseProtocol                       = UnitTestCloseProtocol;
  gBS->HandleProtocol                      = UnitTestHandleProtocol;
  gBS->InstallMultipleProtocolInterfaces   = UnitTestInstallMultipleProtocolInterfaces;
  gBS->UninstallMultipleProtocolInterfaces = UnitTestUninstallMultipleProtocolInterfaces;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
Tpm2UnitTestSetup (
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
Tpm2UnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetTestState ();
}

STATIC
TPM2_PRIVATE_DATA *
AllocateStopPrivate (
  IN BOOLEAN  ProtocolsInstalled
  )
{
  TPM2_PRIVATE_DATA  *Private;

  Private = UnitTestAllocateRuntimeZeroPool (sizeof (*Private));
  assert_non_null (Private);
  Private->Signature          = TPM2_SIGNATURE;
  Private->ProtocolsInstalled = ProtocolsInstalled;
  Private->Tpm2Handle         = TEST_CHILD_HANDLE;
  Private->TpmDevicePath      = UnitTestAllocateRuntimeZeroPool (sizeof (VENDOR_DEVICE_PATH));
  assert_non_null (Private->TpmDevicePath);
  Private->Tpm2Protocol.Transfer = Tpm2Transfer;
  mStopTpm2Protocol              = &Private->Tpm2Protocol;

  return Private;
}

STATIC
EFI_STATUS
StartDriver (
  VOID
  )
{
  return Tpm2DxeDriverBindingStart (
           &gTpm2DxeDriverBinding,
           TEST_CONTROLLER,
           NULL
           );
}

STATIC
EFI_STATUS
SupportedDriver (
  VOID
  )
{
  return Tpm2DxeDriverBindingSupported (
           &gTpm2DxeDriverBinding,
           TEST_CONTROLLER,
           NULL
           );
}

STATIC
EFI_STATUS
StopDriver (
  IN UINTN       NumberOfChildren,
  IN EFI_HANDLE  *ChildHandleBuffer
  )
{
  return Tpm2DxeDriverBindingStop (
           &gTpm2DxeDriverBinding,
           TEST_CONTROLLER,
           NumberOfChildren,
           ChildHandleBuffer
           );
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedOpenFailureDoesNotTouchDeviceTree (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PcdSetBoolS (PcdTpmPresent, TRUE);
  PcdSetBoolS (PcdTpmEnable, TRUE);
  mOpenQspiStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (SupportedDriver (), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mOpenQspiCallCount, 1);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 0);
  UT_ASSERT_EQUAL (mHandleDeviceTreeCallCount, 0);
  UT_ASSERT_TRUE (PcdGetBool (PcdTpmPresent));
  UT_ASSERT_TRUE (PcdGetBool (PcdTpmEnable));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedMissingDeviceTreeAndUnsupportedClearPcds (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PcdSetBoolS (PcdTpmPresent, TRUE);
  PcdSetBoolS (PcdTpmEnable, TRUE);
  mHandleDeviceTreeStatus = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (SupportedDriver (), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mOpenQspiCallCount, 1);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mHandleDeviceTreeCallCount, 1);
  UT_ASSERT_FALSE (PcdGetBool (PcdTpmPresent));
  UT_ASSERT_FALSE (PcdGetBool (PcdTpmEnable));

  ResetTestState ();
  InitTestBootServices ();
  PcdSetBoolS (PcdTpmPresent, TRUE);
  PcdSetBoolS (PcdTpmEnable, TRUE);
  mCompatibleNode = -1;

  UT_ASSERT_STATUS_EQUAL (SupportedDriver (), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mCompatibilityCheckCallCount, ARRAY_SIZE (TpmCompatibilityMap) * mSubnodeCount);
  UT_ASSERT_FALSE (PcdGetBool (PcdTpmPresent));
  UT_ASSERT_FALSE (PcdGetBool (PcdTpmEnable));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedSuccessSetsPcdsFromPlatformPolicy (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mCompatibleString   = TpmCompatibilityMap[1];
  mTpmEnableRequested = TRUE;

  UT_ASSERT_NOT_EFI_ERROR (SupportedDriver ());
  UT_ASSERT_EQUAL (mOpenQspiCallCount, 1);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mHandleDeviceTreeCallCount, 1);
  UT_ASSERT_EQUAL (mIsTpmToBeEnabledCallCount, 1);

  ResetTestState ();
  InitTestBootServices ();
  mTpmEnableRequested = FALSE;

  UT_ASSERT_NOT_EFI_ERROR (SupportedDriver ());
  UT_ASSERT_EQUAL (mIsTpmToBeEnabledCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartInstallsProtocolsAndExposesTransfer (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TPM2_PRIVATE_DATA  *Private;

  UT_ASSERT_NOT_EFI_ERROR (StartDriver ());
  UT_ASSERT_EQUAL (mOpenQspiCallCount, 1);
  UT_ASSERT_EQUAL (mHandleDeviceTreeCallCount, 1);
  UT_ASSERT_EQUAL (mGetNumChipSelectsCallCount, 1);
  UT_ASSERT_EQUAL (mHandleDevicePathCallCount, 1);
  UT_ASSERT_EQUAL (mAppendDevicePathCallCount, 1);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mOpenCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledTpmHandle, TEST_CHILD_HANDLE);
  UT_ASSERT_NOT_NULL (mInstalledTpmProtocol);
  UT_ASSERT_NOT_NULL (mInstalledTpmDevicePath);
  UT_ASSERT_EQUAL (mInstalledTpmProtocol->Transfer, Tpm2Transfer);
  Private = TPM2_PRIVATE_DATA (mInstalledTpmProtocol);
  UT_ASSERT_EQUAL (Private->ChipSelect, TEST_CHIP_SELECT);
  UT_ASSERT_EQUAL (Private->QspiController, &mQspiController);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartOpenAllocationAndPropertyFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mOpenQspiStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mOpenQspiCallCount, 1);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 0);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  mAllocationLimit = 0;
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 0);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  mHandleDeviceTreeStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 0);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  mCompatibleNode = -1;
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 0);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  mRegProperty = SwapBytes32 (TEST_NUM_CHIP_SELECTS);
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mGetNumChipSelectsCallCount, 1);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 0);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartCleansUpDevicePathAndInstallFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHandleDevicePathStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 0);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  mAppendReturnsNull = TRUE;
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 0);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  mInstallTpmStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallTpmCallCount, 0);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 2);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartCleansUpCallerIdInstallAndChildOpenFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallCallerIdStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallTpmCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 2);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  mOpenCallerIdStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (StartDriver (), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mInstallTpmCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mOpenCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mCloseCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallTpmCallCount, 1);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 2);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestTransferReadWriteAndStatusPropagation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TPM2_PRIVATE_DATA  Private;
  UINT8              Buffer[4];
  UINT8              WriteBuffer[4];

  ZeroMem (&Private, sizeof (Private));
  Private.Signature             = TPM2_SIGNATURE;
  Private.QspiController        = &mQspiController;
  Private.ChipSelect            = TEST_CHIP_SELECT;
  Private.Tpm2Protocol.Transfer = Tpm2Transfer;
  mReadData[0]                  = 0xA1;
  mReadData[1]                  = 0xB2;
  mReadData[2]                  = 0xC3;
  mReadData[3]                  = 0xD4;

  UT_ASSERT_STATUS_EQUAL (
    Private.Tpm2Protocol.Transfer (&Private.Tpm2Protocol, TRUE, TEST_TRANSFER_ADDR, Buffer, TPM_MAX_TRANSFER_SIZE + 1),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mApplySettingsCallCount, 0);
  UT_ASSERT_EQUAL (mTransactionCallCount, 0);

  UT_ASSERT_NOT_EFI_ERROR (
    Private.Tpm2Protocol.Transfer (&Private.Tpm2Protocol, TRUE, TEST_TRANSFER_ADDR, Buffer, sizeof (Buffer))
    );
  UT_ASSERT_EQUAL (mApplySettingsCallCount, 2);
  UT_ASSERT_EQUAL (mTransactionCallCount, 1);
  UT_ASSERT_EQUAL (mLastPacket.Command, 0x80 | (sizeof (Buffer) - 1));
  UT_ASSERT_EQUAL (mLastPacket.Address, ((TEST_TRANSFER_ADDR & 0xFF) << 16) | (TEST_TRANSFER_ADDR & 0xFF00) | TPM_SPI_ADDR_PREFIX);
  UT_ASSERT_EQUAL (mLastPacket.TxLen, 0);
  UT_ASSERT_EQUAL (mLastPacket.RxLen, sizeof (Buffer));
  UT_ASSERT_EQUAL (mLastPacket.ChipSelect, TEST_CHIP_SELECT);
  UT_ASSERT_EQUAL (mLastPacket.Control, QSPI_CONTROLLER_CONTROL_CMB_SEQ_MODE_3B_ADDR);
  UT_ASSERT_EQUAL (Buffer[0], mReadData[0]);
  UT_ASSERT_EQUAL (Buffer[3], mReadData[3]);

  WriteBuffer[0] = 0x10;
  WriteBuffer[1] = 0x20;
  WriteBuffer[2] = 0x30;
  WriteBuffer[3] = 0x40;
  UT_ASSERT_NOT_EFI_ERROR (
    Private.Tpm2Protocol.Transfer (&Private.Tpm2Protocol, FALSE, TEST_TRANSFER_ADDR, WriteBuffer, sizeof (WriteBuffer))
    );
  UT_ASSERT_EQUAL (mTransactionCallCount, 2);
  UT_ASSERT_EQUAL (mLastPacket.Command, sizeof (WriteBuffer) - 1);
  UT_ASSERT_EQUAL (mLastPacket.TxLen, sizeof (WriteBuffer));
  UT_ASSERT_EQUAL (mLastPacket.RxLen, 0);
  UT_ASSERT_MEM_EQUAL (mLastTxData, WriteBuffer, sizeof (WriteBuffer));

  ResetTestState ();
  InitTestBootServices ();
  ZeroMem (&Private, sizeof (Private));
  Private.Signature             = TPM2_SIGNATURE;
  Private.QspiController        = &mQspiController;
  Private.Tpm2Protocol.Transfer = Tpm2Transfer;
  mApplyEnableStatus            = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    Private.Tpm2Protocol.Transfer (&Private.Tpm2Protocol, TRUE, TEST_TRANSFER_ADDR, Buffer, sizeof (Buffer)),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mTransactionCallCount, 0);

  ResetTestState ();
  InitTestBootServices ();
  ZeroMem (&Private, sizeof (Private));
  Private.Signature             = TPM2_SIGNATURE;
  Private.QspiController        = &mQspiController;
  Private.Tpm2Protocol.Transfer = Tpm2Transfer;
  mTransactionStatus            = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    Private.Tpm2Protocol.Transfer (&Private.Tpm2Protocol, TRUE, TEST_TRANSFER_ADDR, Buffer, sizeof (Buffer)),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mApplySettingsCallCount, 1);

  ResetTestState ();
  InitTestBootServices ();
  ZeroMem (&Private, sizeof (Private));
  Private.Signature             = TPM2_SIGNATURE;
  Private.QspiController        = &mQspiController;
  Private.Tpm2Protocol.Transfer = Tpm2Transfer;
  mApplyDisableStatus           = EFI_TIMEOUT;
  UT_ASSERT_STATUS_EQUAL (
    Private.Tpm2Protocol.Transfer (&Private.Tpm2Protocol, TRUE, TEST_TRANSFER_ADDR, Buffer, sizeof (Buffer)),
    EFI_TIMEOUT
    );
  UT_ASSERT_EQUAL (mTransactionCallCount, 1);
  UT_ASSERT_EQUAL (mApplySettingsCallCount, 2);
  UT_ASSERT_EQUAL (mLastAppliedFeature, QspiDevFeatWaitStateDis);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopNoChildrenAndUnsupportedChildren (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  Child;

  UT_ASSERT_NOT_EFI_ERROR (StopDriver (0, NULL));
  UT_ASSERT_EQUAL (mOpenTpm2CallCount, 0);
  UT_ASSERT_EQUAL (mUninstallCallerIdCallCount, 0);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 0);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  ResetTestState ();
  InitTestBootServices ();
  Child = TEST_OTHER_CHILD_HANDLE;
  UT_ASSERT_NOT_EFI_ERROR (StopDriver (1, &Child));
  UT_ASSERT_EQUAL (mOpenTpm2CallCount, 1);
  UT_ASSERT_EQUAL (mCloseCallerIdCallCount, 0);
  UT_ASSERT_EQUAL (mUninstallTpmCallCount, 0);
  UT_ASSERT_EQUAL (mUninstallCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopUninstallsProtocolsAndFreesPrivateData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TPM2_PRIVATE_DATA  *Private;
  EFI_HANDLE         Child;

  Private = AllocateStopPrivate (TRUE);
  Child   = TEST_CHILD_HANDLE;

  UT_ASSERT_NOT_EFI_ERROR (StopDriver (1, &Child));
  UT_ASSERT_EQUAL (mOpenTpm2CallCount, 1);
  UT_ASSERT_EQUAL (mCloseCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallTpmCallCount, 1);
  UT_ASSERT_EQUAL (mLastUninstalledTpmHandle, TEST_CHILD_HANDLE);
  UT_ASSERT_EQUAL (mUninstallCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 2);
  UT_ASSERT_EQUAL (mLastFreedBuffer, Private);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopFailurePathsReturnDeviceError (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  Child;

  AllocateStopPrivate (TRUE);
  Child                = TEST_CHILD_HANDLE;
  mCloseCallerIdStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (StopDriver (1, &Child), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mCloseCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallTpmCallCount, 0);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  AllocateStopPrivate (TRUE);
  Child               = TEST_CHILD_HANDLE;
  mUninstallTpmStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (StopDriver (1, &Child), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mCloseCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallTpmCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  AllocateStopPrivate (TRUE);
  Child                    = TEST_CHILD_HANDLE;
  mUninstallCallerIdStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (StopDriver (1, &Child), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mUninstallCallerIdCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  ResetTestState ();
  InitTestBootServices ();
  AllocateStopPrivate (TRUE);
  Child            = TEST_CHILD_HANDLE;
  mCloseQspiStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (StopDriver (1, &Child), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mCloseQspiCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeTpm2DxeInstallDriverBindingStatus (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (InitializeTpm2Dxe (TEST_IMAGE_HANDLE, &mSystemTable));
  UT_ASSERT_EQUAL (mInstallDriverBindingCallCount, 1);
  UT_ASSERT_EQUAL (mInstallDriverImageHandle, TEST_IMAGE_HANDLE);
  UT_ASSERT_EQUAL (mInstallDriverSystemTable, &mSystemTable);
  UT_ASSERT_EQUAL (mInstalledDriverBinding, &gTpm2DxeDriverBinding);
  UT_ASSERT_EQUAL (mInstallDriverBindingHandle, TEST_IMAGE_HANDLE);
  UT_ASSERT_EQUAL (gTpm2DxeDriverBinding.DriverBindingHandle, TEST_IMAGE_HANDLE);
  UT_ASSERT_EQUAL (gTpm2DxeDriverBinding.ImageHandle, TEST_IMAGE_HANDLE);

  ResetTestState ();
  InitTestBootServices ();
  mInstallDriverBindingStatus = EFI_OUT_OF_RESOURCES;
  UT_ASSERT_STATUS_EQUAL (
    InitializeTpm2Dxe (TEST_IMAGE_HANDLE, &mSystemTable),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mInstallDriverBindingCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledDriverBinding, &gTpm2DxeDriverBinding);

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
             "Tpm2Dxe Driver Binding and Transfer",
             "Tpm2Dxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Supported returns QSPI OpenProtocol failure without touching DT", "SupportedOpenFailure", TestSupportedOpenFailureDoesNotTouchDeviceTree, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Supported clears TPM PCDs for missing DT and unsupported devices", "SupportedUnsupported", TestSupportedMissingDeviceTreeAndUnsupportedClearPcds, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Supported consults platform enable policy after TPM detection", "SupportedSuccess", TestSupportedSuccessSetsPcdsFromPlatformPolicy, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Start installs TPM child protocols and exposes Transfer", "StartSuccess", TestStartInstallsProtocolsAndExposesTransfer, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Start returns open allocation and TPM property failures", "StartEarlyFailures", TestStartOpenAllocationAndPropertyFailures, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Start cleans up device path and TPM install failures", "StartInstallFailures", TestStartCleansUpDevicePathAndInstallFailures, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Start cleans up caller ID install and child open failures", "StartCallerIdFailures", TestStartCleansUpCallerIdInstallAndChildOpenFailures, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Transfer formats TPM QSPI packets and propagates statuses", "TransferStatus", TestTransferReadWriteAndStatusPropagation, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Stop handles no children and unsupported children", "StopNoChildren", TestStopNoChildrenAndUnsupportedChildren, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Stop uninstalls child protocols and frees private data", "StopSuccess", TestStopUninstallsProtocolsAndFreesPrivateData, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "Stop returns device error from cleanup failures", "StopFailures", TestStopFailurePathsReturnDeviceError, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);
  AddTestCase (Suite, "InitializeTpm2Dxe returns driver binding install status", "Initialize", TestInitializeTpm2DxeInstallDriverBindingStatus, Tpm2UnitTestSetup, Tpm2UnitTestTeardown, NULL);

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
