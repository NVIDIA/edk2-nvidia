/** @file

  Host-based unit tests for TegraPinControlDxe.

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
#include <Library/DeviceDiscoveryDriverLib.h>
#include <Library/FdtLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/DeviceTreeNode.h>
#include <Protocol/PinControl.h>

#define UNIT_TEST_NAME      "TegraPinControlDxe Unit Tests"
#define UNIT_TEST_VERSION   "1.0"
#define TEST_DRIVER_HANDLE  ((EFI_HANDLE)(UINTN)0x11110000)
#define TEST_CONTROLLER     ((EFI_HANDLE)(UINTN)0x22220000)
#define TEST_HANDLE_0       ((EFI_HANDLE)(UINTN)0x33330000)
#define TEST_HANDLE_1       ((EFI_HANDLE)(UINTN)0x44440000)
#define TEST_FDT_BASE       ((VOID *)(UINTN)0x55550000)
#define TEST_NODE_OFFSET    0x40
#define TEST_SUBNODE        0x48
#define TEST_DPAUX_BASE     0x20000000ULL
#define TEST_MMIO_SIZE      0x1000
#define TEST_PIN_ID         0x77
#define TEST_OTHER_PIN_ID   0x88

typedef struct {
  UINTN     Address;
  UINT32    Data;
} UNIT_TEST_MMIO_OP;

STATIC NVIDIA_DEVICE_TREE_NODE_PROTOCOL  mDeviceTreeNode;
STATIC EFI_STATUS                        mMmioStatus;
STATIC UINTN                             mMmioCallCount;
STATIC EFI_PHYSICAL_ADDRESS              mMmioBase;
STATIC UINTN                             mMmioSize;
STATIC INT32                             mSubnodeOffset;
STATIC UINTN                             mFdtSubnodeCallCount;
STATIC UINTN                             mFdtPhandleCallCount;
STATIC UINT32                            mFdtPhandle;
STATIC EFI_STATUS                        mInstallStatus;
STATIC UINTN                             mInstallCallCount;
STATIC EFI_HANDLE                        mInstallHandle;
STATIC EFI_GUID                          *mInstalledProtocolGuid;
STATIC NVIDIA_PIN_CONTROL_PROTOCOL       *mInstalledProtocol;
STATIC EFI_STATUS                        mLocateHandleBufferStatus;
STATIC UINTN                             mLocateHandleBufferCallCount;
STATIC UINTN                             mLocatedHandleCount;
STATIC EFI_HANDLE                        *mLocatedHandleBuffer;
STATIC EFI_STATUS                        mHandleProtocolStatus[2];
STATIC UINTN                             mHandleProtocolCallCount;
STATIC NVIDIA_PIN_CONTROL_PROTOCOL       *mHandleProtocolReturn[2];
STATIC NVIDIA_PIN_CONTROL_PROTOCOL       mSubProtocol[2];
STATIC EFI_STATUS                        mSubEnableStatus[2];
STATIC UINTN                             mSubEnableCallCount[2];
STATIC UINT32                            mSubEnablePinId[2];
STATIC UNIT_TEST_MMIO_OP                 mMmioOrOps[4];
STATIC UNIT_TEST_MMIO_OP                 mMmioAndOps[4];
STATIC UINTN                             mMmioOrCallCount;
STATIC UINTN                             mMmioAndCallCount;
STATIC UINTN                             mAllocatePoolCallCount;
STATIC UINTN                             mAllocateZeroPoolCallCount;
STATIC UINTN                             mAllocationLimit;
STATIC UINTN                             mFreePoolCallCount;
STATIC VOID                              *mLastFreedBuffer;
STATIC VOID                              *mAllocatedBuffers[8];
STATIC UINTN                             mAllocatedBufferCount;

VOID *
EFIAPI
UnitTestAllocateZeroPool (
  IN UINTN  AllocationSize
  );

VOID
EFIAPI
UnitTestFreePool (
  IN VOID  *Buffer
  );

#define AllocateZeroPool  UnitTestAllocateZeroPool
#define FreePool          UnitTestFreePool
#undef STATIC
#define STATIC
#include "../TegraPinControlDxe.c"
#undef STATIC
#define STATIC  static
#undef FreePool
#undef AllocateZeroPool

VOID *
EFIAPI
UnitTestAllocateZeroPool (
  IN UINTN  AllocationSize
  )
{
  VOID  *Buffer;

  mAllocateZeroPoolCallCount++;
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

UINT32
EFIAPI
MmioOr32 (
  IN UINTN   Address,
  IN UINT32  OrData
  )
{
  assert_true (mMmioOrCallCount < ARRAY_SIZE (mMmioOrOps));
  mMmioOrOps[mMmioOrCallCount].Address = Address;
  mMmioOrOps[mMmioOrCallCount].Data    = OrData;
  mMmioOrCallCount++;

  return OrData;
}

UINT32
EFIAPI
MmioAnd32 (
  IN UINTN   Address,
  IN UINT32  AndData
  )
{
  assert_true (mMmioAndCallCount < ARRAY_SIZE (mMmioAndOps));
  mMmioAndOps[mMmioAndCallCount].Address = Address;
  mMmioAndOps[mMmioAndCallCount].Data    = AndData;
  mMmioAndCallCount++;

  return AndData;
}

EFI_STATUS
DeviceDiscoveryGetMmioRegion (
  IN  EFI_HANDLE            ControllerHandle,
  IN  UINTN                 Region,
  OUT EFI_PHYSICAL_ADDRESS  *RegionBase,
  OUT UINTN                 *RegionSize
  )
{
  mMmioCallCount++;
  assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);
  assert_int_equal (Region, 0);
  assert_non_null (RegionBase);
  assert_non_null (RegionSize);

  if (EFI_ERROR (mMmioStatus)) {
    return mMmioStatus;
  }

  *RegionBase = mMmioBase;
  *RegionSize = mMmioSize;
  return EFI_SUCCESS;
}

INT32
EFIAPI
FdtSubnodeOffset (
  IN CONST VOID   *Fdt,
  IN INT32        ParentOffset,
  IN CONST CHAR8  *Name
  )
{
  mFdtSubnodeCallCount++;
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (ParentOffset, TEST_NODE_OFFSET);
  assert_string_equal (Name, "pinmux@0");

  return mSubnodeOffset;
}

UINT32
EFIAPI
FdtGetPhandle (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  mFdtPhandleCallCount++;
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, TEST_SUBNODE);

  return mFdtPhandle;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  VA_LIST                      Args;
  EFI_GUID                     *Protocol;
  NVIDIA_PIN_CONTROL_PROTOCOL  *ProtocolInterface;

  mInstallCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  Protocol          = VA_ARG (Args, EFI_GUID *);
  ProtocolInterface = VA_ARG (Args, NVIDIA_PIN_CONTROL_PROTOCOL *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  if (!EFI_ERROR (mInstallStatus)) {
    mInstallHandle         = *Handle;
    mInstalledProtocolGuid = Protocol;
    mInstalledProtocol     = ProtocolInterface;
  }

  return mInstallStatus;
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
  mLocateHandleBufferCallCount++;
  assert_int_equal (SearchType, ByProtocol);
  assert_true (CompareGuid (Protocol, &gNVIDIASubPinControlProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (NoHandles);
  assert_non_null (Buffer);

  if (EFI_ERROR (mLocateHandleBufferStatus)) {
    return mLocateHandleBufferStatus;
  }

  *NoHandles = mLocatedHandleCount;
  *Buffer    = mLocatedHandleBuffer;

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
  assert_true (CompareGuid (Protocol, &gNVIDIASubPinControlProtocolGuid));
  assert_non_null (Interface);

  if (UserHandle == TEST_HANDLE_0) {
    Index = 0;
  } else {
    assert_ptr_equal (UserHandle, TEST_HANDLE_1);
    Index = 1;
  }

  if (!EFI_ERROR (mHandleProtocolStatus[Index])) {
    *Interface = mHandleProtocolReturn[Index];
  }

  return mHandleProtocolStatus[Index];
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSubEnable0 (
  IN NVIDIA_PIN_CONTROL_PROTOCOL  *This,
  IN UINT32                       PinControlId
  )
{
  assert_ptr_equal (This, &mSubProtocol[0]);
  mSubEnableCallCount[0]++;
  mSubEnablePinId[0] = PinControlId;

  return mSubEnableStatus[0];
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSubEnable1 (
  IN NVIDIA_PIN_CONTROL_PROTOCOL  *This,
  IN UINT32                       PinControlId
  )
{
  assert_ptr_equal (This, &mSubProtocol[1]);
  mSubEnableCallCount[1]++;
  mSubEnablePinId[1] = PinControlId;

  return mSubEnableStatus[1];
}

STATIC
VOID
ResetTestState (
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

  ZeroMem (&mDeviceTreeNode, sizeof (mDeviceTreeNode));
  ZeroMem (mMmioOrOps, sizeof (mMmioOrOps));
  ZeroMem (mMmioAndOps, sizeof (mMmioAndOps));
  ZeroMem (mSubEnableCallCount, sizeof (mSubEnableCallCount));
  ZeroMem (mSubEnablePinId, sizeof (mSubEnablePinId));
  ZeroMem (mAllocatedBuffers, sizeof (mAllocatedBuffers));
  mDeviceTreeNode.DeviceTreeBase = TEST_FDT_BASE;
  mDeviceTreeNode.NodeOffset     = TEST_NODE_OFFSET;
  mMmioStatus                    = EFI_SUCCESS;
  mMmioCallCount                 = 0;
  mMmioBase                      = TEST_DPAUX_BASE;
  mMmioSize                      = TEST_MMIO_SIZE;
  mSubnodeOffset                 = TEST_SUBNODE;
  mFdtSubnodeCallCount           = 0;
  mFdtPhandleCallCount           = 0;
  mFdtPhandle                    = TEST_PIN_ID;
  mInstallStatus                 = EFI_SUCCESS;
  mInstallCallCount              = 0;
  mInstallHandle                 = NULL;
  mInstalledProtocolGuid         = NULL;
  mInstalledProtocol             = NULL;
  mLocateHandleBufferStatus      = EFI_SUCCESS;
  mLocateHandleBufferCallCount   = 0;
  mLocatedHandleCount            = 0;
  mLocatedHandleBuffer           = NULL;
  mHandleProtocolStatus[0]       = EFI_SUCCESS;
  mHandleProtocolStatus[1]       = EFI_SUCCESS;
  mHandleProtocolCallCount       = 0;
  mSubProtocol[0].Enable         = UnitTestSubEnable0;
  mSubProtocol[1].Enable         = UnitTestSubEnable1;
  mSubEnableStatus[0]            = EFI_NOT_FOUND;
  mSubEnableStatus[1]            = EFI_SUCCESS;
  mHandleProtocolReturn[0]       = &mSubProtocol[0];
  mHandleProtocolReturn[1]       = &mSubProtocol[1];
  mMmioOrCallCount               = 0;
  mMmioAndCallCount              = 0;
  mAllocatePoolCallCount         = 0;
  mAllocateZeroPoolCallCount     = 0;
  mAllocationLimit               = MAX_UINTN;
  mFreePoolCallCount             = 0;
  mLastFreedBuffer               = NULL;
  mAllocatedBufferCount          = 0;
}

STATIC
VOID
ResetTestStateWithBootServices (
  VOID
  );

STATIC
UNIT_TEST_STATUS
EFIAPI
PinControlUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestStateWithBootServices ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
ResetTestStateWithBootServices (
  VOID
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetTestState ();
  UefiBootServicesTableInit ();

  gBS->InstallMultipleProtocolInterfaces = UnitTestInstallMultipleProtocolInterfaces;
  gBS->LocateHandleBuffer                = UnitTestLocateHandleBuffer;
  gBS->HandleProtocol                    = UnitTestHandleProtocol;
}

STATIC
VOID
CleanupTestState (
  VOID
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetTestState ();
}

STATIC
VOID
EFIAPI
PinControlUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CleanupTestState ();
}

STATIC
EFI_STATUS
InvokeNotify (
  IN NVIDIA_DEVICE_DISCOVERY_PHASES  Phase
  )
{
  return DeviceDiscoveryNotify (
           Phase,
           TEST_DRIVER_HANDLE,
           TEST_CONTROLLER,
           &mDeviceTreeNode
           );
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDpAuxEnableProgramsMmioAndRejectsWrongPin (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  DP_AUX_CONTROL_PRIVATE  Private;

  ZeroMem (&Private, sizeof (Private));
  Private.Signature                 = DP_AUX_CONTROL_SIGNATURE;
  Private.PinControlProtocol.Enable = DpAuxPinControlEnable;
  Private.PinControlId              = TEST_PIN_ID;
  Private.BaseAddress               = TEST_DPAUX_BASE;

  UT_ASSERT_NOT_EFI_ERROR (Private.PinControlProtocol.Enable (&Private.PinControlProtocol, TEST_PIN_ID));
  UT_ASSERT_EQUAL (mMmioOrCallCount, 1);
  UT_ASSERT_EQUAL (mMmioOrOps[0].Address, TEST_DPAUX_BASE + DPAUX_HYBRID_PADCTL_0);
  UT_ASSERT_EQUAL (mMmioOrOps[0].Data, I2C_SDA_INPUT_RCV | I2C_SCL_INPUT_RCV | MODE_I2C);
  UT_ASSERT_EQUAL (mMmioAndCallCount, 1);
  UT_ASSERT_EQUAL (mMmioAndOps[0].Address, TEST_DPAUX_BASE + DPAUX_HYBRID_SPARE_0);
  UT_ASSERT_EQUAL (mMmioAndOps[0].Data, (UINT32) ~PAD_POWER);

  mMmioOrCallCount  = 0;
  mMmioAndCallCount = 0;
  UT_ASSERT_STATUS_EQUAL (
    Private.PinControlProtocol.Enable (&Private.PinControlProtocol, TEST_OTHER_PIN_ID),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mMmioOrCallCount, 0);
  UT_ASSERT_EQUAL (mMmioAndCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPinControlEnableScansSubProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PIN_CONTROL_PRIVATE  Private;
  EFI_HANDLE           Handles[2];

  Handles[0] = TEST_HANDLE_0;
  Handles[1] = TEST_HANDLE_1;
  ZeroMem (&Private, sizeof (Private));
  Private.Signature                 = PIN_CONTROL_SIGNATURE;
  Private.PinControlProtocol.Enable = PinControlEnable;
  Private.NumberOfHandles           = ARRAY_SIZE (Handles);
  Private.HandleArray               = Handles;

  UT_ASSERT_NOT_EFI_ERROR (Private.PinControlProtocol.Enable (&Private.PinControlProtocol, TEST_PIN_ID));
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 2);
  UT_ASSERT_EQUAL (mSubEnableCallCount[0], 1);
  UT_ASSERT_EQUAL (mSubEnableCallCount[1], 1);
  UT_ASSERT_EQUAL (mSubEnablePinId[0], TEST_PIN_ID);
  UT_ASSERT_EQUAL (mSubEnablePinId[1], TEST_PIN_ID);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPinControlEnableReturnsErrorsAndNotFound (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PIN_CONTROL_PRIVATE  Private;
  EFI_HANDLE           Handles[2];

  Handles[0] = TEST_HANDLE_0;
  Handles[1] = TEST_HANDLE_1;
  ZeroMem (&Private, sizeof (Private));
  Private.Signature                 = PIN_CONTROL_SIGNATURE;
  Private.PinControlProtocol.Enable = PinControlEnable;
  Private.NumberOfHandles           = ARRAY_SIZE (Handles);
  Private.HandleArray               = Handles;

  mHandleProtocolStatus[0] = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    Private.PinControlProtocol.Enable (&Private.PinControlProtocol, TEST_PIN_ID),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);

  ResetTestStateWithBootServices ();
  Private.HandleArray = Handles;
  mSubEnableStatus[0] = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    Private.PinControlProtocol.Enable (&Private.PinControlProtocol, TEST_PIN_ID),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mSubEnableCallCount[0], 1);
  UT_ASSERT_EQUAL (mSubEnableCallCount[1], 0);

  ResetTestStateWithBootServices ();
  Private.HandleArray = Handles;
  mSubEnableStatus[0] = EFI_NOT_FOUND;
  mSubEnableStatus[1] = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    Private.PinControlProtocol.Enable (&Private.PinControlProtocol, TEST_PIN_ID),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mSubEnableCallCount[0], 1);
  UT_ASSERT_EQUAL (mSubEnableCallCount[1], 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartInstallsSubPinControlProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (InvokeNotify (DeviceDiscoveryDriverBindingStart));
  UT_ASSERT_EQUAL (mAllocateZeroPoolCallCount, 1);
  UT_ASSERT_EQUAL (mMmioCallCount, 1);
  UT_ASSERT_EQUAL (mFdtSubnodeCallCount, 1);
  UT_ASSERT_EQUAL (mFdtPhandleCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mInstallHandle, TEST_CONTROLLER);
  UT_ASSERT_TRUE (CompareGuid (mInstalledProtocolGuid, &gNVIDIASubPinControlProtocolGuid));
  UT_ASSERT_NOT_NULL (mInstalledProtocol);

  UT_ASSERT_NOT_EFI_ERROR (mInstalledProtocol->Enable (mInstalledProtocol, TEST_PIN_ID));
  UT_ASSERT_EQUAL (mMmioOrCallCount, 1);
  UT_ASSERT_EQUAL (mMmioAndCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartReturnsAllocationMmioSubnodeAndInstallFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mAllocationLimit = 0;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryDriverBindingStart), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mMmioCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  ResetTestStateWithBootServices ();
  mMmioStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryDriverBindingStart), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  ResetTestStateWithBootServices ();
  mSubnodeOffset = -1;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryDriverBindingStart), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mFdtPhandleCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  ResetTestStateWithBootServices ();
  mInstallStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryDriverBindingStart), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnumerationCompletedInstallsParentProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  Handles[2];

  Handles[0]           = TEST_HANDLE_0;
  Handles[1]           = TEST_HANDLE_1;
  mLocatedHandleCount  = ARRAY_SIZE (Handles);
  mLocatedHandleBuffer = Handles;

  UT_ASSERT_NOT_EFI_ERROR (InvokeNotify (DeviceDiscoveryEnumerationCompleted));
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mInstallHandle, TEST_DRIVER_HANDLE);
  UT_ASSERT_TRUE (CompareGuid (mInstalledProtocolGuid, &gNVIDIAPinControlProtocolGuid));
  UT_ASSERT_NOT_NULL (mInstalledProtocol);
  UT_ASSERT_NOT_EFI_ERROR (mInstalledProtocol->Enable (mInstalledProtocol, TEST_PIN_ID));
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 2);
  UT_ASSERT_EQUAL (mSubEnableCallCount[1], 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnumerationCompletedHandlesNoSubProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocateHandleBufferStatus = EFI_NOT_FOUND;

  UT_ASSERT_NOT_EFI_ERROR (InvokeNotify (DeviceDiscoveryEnumerationCompleted));
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_TRUE (CompareGuid (mInstalledProtocolGuid, &gNVIDIAPinControlProtocolGuid));
  UT_ASSERT_STATUS_EQUAL (mInstalledProtocol->Enable (mInstalledProtocol, TEST_PIN_ID), EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnumerationCompletedReturnsAllocationLocateAndInstallFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mAllocationLimit = 0;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryEnumerationCompleted), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  ResetTestStateWithBootServices ();
  mLocateHandleBufferStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryEnumerationCompleted), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 1);

  ResetTestStateWithBootServices ();
  mInstallStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryEnumerationCompleted), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopUnhandledPhasesAndConfiguration (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (InvokeNotify (DeviceDiscoveryDriverBindingStop));
  UT_ASSERT_NOT_EFI_ERROR (InvokeNotify (DeviceDiscoveryDriverStart));
  UT_ASSERT_EQUAL (mInstallCallCount, 0);
  UT_ASSERT_EQUAL (gDeviceDiscoverDriverConfig.AutoEnableClocks, TRUE);
  UT_ASSERT_EQUAL (gDeviceDiscoverDriverConfig.AutoDeassertReset, TRUE);
  UT_ASSERT_EQUAL (gDeviceDiscoverDriverConfig.AutoDeassertPg, TRUE);
  UT_ASSERT_EQUAL (gDeviceDiscoverDriverConfig.SkipEdkiiNondiscoverableInstall, TRUE);
  UT_ASSERT_EQUAL (AsciiStrCmp (gDeviceCompatibilityMap[0].Compatibility, "nvidia,*-dpaux3-padctl"), 0);
  UT_ASSERT_EQUAL ((UINTN)gDeviceCompatibilityMap[0].DeviceType, (UINTN)&gNVIDIANonDiscoverableNVIDIADpAuxDeviceGuid);
  UT_ASSERT_EQUAL ((UINTN)gDeviceCompatibilityMap[1].Compatibility, (UINTN)NULL);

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
             "TegraPinControlDxe DeviceDiscovery and Protocol",
             "TegraPinControlDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "DPAUX Enable programs MMIO and rejects wrong pin", "DpAuxEnable", TestDpAuxEnableProgramsMmioAndRejectsWrongPin, PinControlUnitTestSetup, PinControlUnitTestTeardown, NULL);
  AddTestCase (Suite, "Parent Enable scans sub protocols", "ParentEnableScan", TestPinControlEnableScansSubProtocols, PinControlUnitTestSetup, PinControlUnitTestTeardown, NULL);
  AddTestCase (Suite, "Parent Enable returns HandleProtocol sub error and not found", "ParentEnableErrors", TestPinControlEnableReturnsErrorsAndNotFound, PinControlUnitTestSetup, PinControlUnitTestTeardown, NULL);
  AddTestCase (Suite, "Start installs sub pin-control protocol", "StartSuccess", TestStartInstallsSubPinControlProtocol, PinControlUnitTestSetup, PinControlUnitTestTeardown, NULL);
  AddTestCase (Suite, "Start returns allocation MMIO subnode and install failures", "StartFailures", TestStartReturnsAllocationMmioSubnodeAndInstallFailures, PinControlUnitTestSetup, PinControlUnitTestTeardown, NULL);
  AddTestCase (Suite, "Enumeration completed installs parent protocol", "EnumSuccess", TestEnumerationCompletedInstallsParentProtocol, PinControlUnitTestSetup, PinControlUnitTestTeardown, NULL);
  AddTestCase (Suite, "Enumeration completed handles no sub protocols", "EnumNoSubProtocols", TestEnumerationCompletedHandlesNoSubProtocols, PinControlUnitTestSetup, PinControlUnitTestTeardown, NULL);
  AddTestCase (Suite, "Enumeration completed returns allocation locate and install failures", "EnumFailures", TestEnumerationCompletedReturnsAllocationLocateAndInstallFailures, PinControlUnitTestSetup, PinControlUnitTestTeardown, NULL);
  AddTestCase (Suite, "Stop unhandled phases and config are covered", "StopUnhandledConfig", TestStopUnhandledPhasesAndConfiguration, PinControlUnitTestSetup, PinControlUnitTestTeardown, NULL);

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
