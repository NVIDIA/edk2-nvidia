/** @file

  Host-based unit tests for EFuseDxe.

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
#include <Protocol/EFuse.h>

#define UNIT_TEST_NAME       "EFuseDxe Unit Tests"
#define UNIT_TEST_VERSION    "1.0"
#define TEST_DRIVER_HANDLE   ((EFI_HANDLE)(UINTN)0x11110000)
#define TEST_CONTROLLER      ((EFI_HANDLE)(UINTN)0x22220000)
#define TEST_FDT_BASE        ((VOID *)(UINTN)0x33330000)
#define TEST_NODE_OFFSET     0x44
#define TEST_EFUSE_BASE      0x10000000ULL
#define TEST_EFUSE_SIZE      0x1000
#define TEST_SOCKET          3
#define TEST_REGISTER_VALUE  0xA5A55A5A

STATIC NVIDIA_DEVICE_TREE_NODE_PROTOCOL  mDeviceTreeNode;
STATIC EFI_STATUS                        mMmioStatus;
STATIC UINTN                             mMmioCallCount;
STATIC EFI_PHYSICAL_ADDRESS              mMmioBase;
STATIC UINTN                             mMmioSize;
STATIC UINT32                            mMmioReadValue;
STATIC UINTN                             mLastMmioReadAddress;
STATIC UINTN                             mMmioReadCallCount;
STATIC BOOLEAN                           mHwInstancePresent;
STATIC UINT32                            mHwInstanceProperty;
STATIC CONST CHAR8                       *mLastFdtPropertyName;
STATIC UINTN                             mFdtGetPropCallCount;
STATIC EFI_STATUS                        mInstallStatus;
STATIC EFI_STATUS                        mHandleProtocolStatus;
STATIC EFI_STATUS                        mUninstallStatus;
STATIC UINTN                             mInstallCallCount;
STATIC UINTN                             mHandleProtocolCallCount;
STATIC UINTN                             mUninstallCallCount;
STATIC EFI_HANDLE                        mInstallHandle;
STATIC NVIDIA_EFUSE_PROTOCOL             *mInstalledProtocol;
STATIC NVIDIA_EFUSE_PROTOCOL             *mHandleProtocolInterface;
STATIC VOID                              *mLastFreedBuffer;
STATIC UINTN                             mFreePoolCallCount;
STATIC UINTN                             mAllocatePoolCallCount;
STATIC UINTN                             mAllocationLimit;
STATIC VOID                              *mAllocatedBuffers[8];
STATIC UINTN                             mAllocatedBufferCount;

VOID *
EFIAPI
UnitTestAllocatePool (
  IN UINTN  AllocationSize
  );

VOID
EFIAPI
UnitTestFreePool (
  IN VOID  *Buffer
  );

#define MDEPKG_NDEBUG
#define AllocatePool  UnitTestAllocatePool
#define FreePool      UnitTestFreePool
#undef STATIC
#define STATIC
#include "../EFuseDxe.c"
#undef STATIC
#define STATIC  static
#undef FreePool
#undef AllocatePool

VOID *
EFIAPI
UnitTestAllocatePool (
  IN UINTN  AllocationSize
  )
{
  VOID  *Buffer;

  mAllocatePoolCallCount++;
  if (mAllocationLimit == 0) {
    return NULL;
  }

  mAllocationLimit--;
  Buffer = malloc (AllocationSize);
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
MmioRead32 (
  IN UINTN  Address
  )
{
  mMmioReadCallCount++;
  mLastMmioReadAddress = Address;

  return mMmioReadValue;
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
  mLastFdtPropertyName = Name;
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);
  assert_string_equal (Name, "nvidia,hw-instance-id");

  if (Length != NULL) {
    *Length = sizeof (mHwInstanceProperty);
  }

  if (!mHwInstancePresent) {
    return NULL;
  }

  return &mHwInstanceProperty;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  VA_LIST                Args;
  EFI_GUID               *Protocol;
  NVIDIA_EFUSE_PROTOCOL  *ProtocolInterface;

  mInstallCallCount++;
  assert_non_null (Handle);
  assert_ptr_equal (*Handle, TEST_CONTROLLER);

  VA_START (Args, Handle);
  Protocol          = VA_ARG (Args, EFI_GUID *);
  ProtocolInterface = VA_ARG (Args, NVIDIA_EFUSE_PROTOCOL *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  assert_true (CompareGuid (Protocol, &gNVIDIAEFuseProtocolGuid));

  if (!EFI_ERROR (mInstallStatus)) {
    mInstallHandle     = *Handle;
    mInstalledProtocol = ProtocolInterface;
  }

  return mInstallStatus;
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
  assert_ptr_equal (UserHandle, TEST_CONTROLLER);
  assert_true (CompareGuid (Protocol, &gNVIDIAEFuseProtocolGuid));
  assert_non_null (Interface);

  if (!EFI_ERROR (mHandleProtocolStatus)) {
    *Interface = mHandleProtocolInterface;
  }

  return mHandleProtocolStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestUninstallMultipleProtocolInterfaces (
  IN EFI_HANDLE  Handle,
  ...
  )
{
  VA_LIST                Args;
  EFI_GUID               *Protocol;
  NVIDIA_EFUSE_PROTOCOL  *ProtocolInterface;

  mUninstallCallCount++;
  assert_ptr_equal (Handle, TEST_CONTROLLER);

  VA_START (Args, Handle);
  Protocol          = VA_ARG (Args, EFI_GUID *);
  ProtocolInterface = VA_ARG (Args, NVIDIA_EFUSE_PROTOCOL *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  assert_true (CompareGuid (Protocol, &gNVIDIAEFuseProtocolGuid));
  assert_ptr_equal (ProtocolInterface, mHandleProtocolInterface);

  return mUninstallStatus;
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
  ZeroMem (mAllocatedBuffers, sizeof (mAllocatedBuffers));
  mDeviceTreeNode.DeviceTreeBase = TEST_FDT_BASE;
  mDeviceTreeNode.NodeOffset     = TEST_NODE_OFFSET;
  mMmioStatus                    = EFI_SUCCESS;
  mMmioCallCount                 = 0;
  mMmioBase                      = TEST_EFUSE_BASE;
  mMmioSize                      = TEST_EFUSE_SIZE;
  mMmioReadValue                 = TEST_REGISTER_VALUE;
  mLastMmioReadAddress           = 0;
  mMmioReadCallCount             = 0;
  mHwInstancePresent             = FALSE;
  mHwInstanceProperty            = SwapBytes32 (TEST_SOCKET);
  mLastFdtPropertyName           = NULL;
  mFdtGetPropCallCount           = 0;
  mInstallStatus                 = EFI_SUCCESS;
  mHandleProtocolStatus          = EFI_SUCCESS;
  mUninstallStatus               = EFI_SUCCESS;
  mInstallCallCount              = 0;
  mHandleProtocolCallCount       = 0;
  mUninstallCallCount            = 0;
  mInstallHandle                 = NULL;
  mInstalledProtocol             = NULL;
  mHandleProtocolInterface       = NULL;
  mLastFreedBuffer               = NULL;
  mFreePoolCallCount             = 0;
  mAllocatePoolCallCount         = 0;
  mAllocationLimit               = MAX_UINTN;
  mAllocatedBufferCount          = 0;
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

  gBS->InstallMultipleProtocolInterfaces   = UnitTestInstallMultipleProtocolInterfaces;
  gBS->HandleProtocol                      = UnitTestHandleProtocol;
  gBS->UninstallMultipleProtocolInterfaces = UnitTestUninstallMultipleProtocolInterfaces;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
EFuseUnitTestSetup (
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
EFuseUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetTestState ();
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
TestStartInstallsProtocolAndReadsRegister (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32      RegisterValue;
  EFI_STATUS  Status;

  Status = InvokeNotify (DeviceDiscoveryDriverBindingStart);
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mMmioCallCount, 1);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mInstallHandle, TEST_CONTROLLER);
  UT_ASSERT_NOT_NULL (mInstalledProtocol);
  UT_ASSERT_EQUAL (mInstalledProtocol->Socket, 0);

  RegisterValue = 0;
  Status        = mInstalledProtocol->ReadReg (mInstalledProtocol, 0x20, &RegisterValue);
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (RegisterValue, TEST_REGISTER_VALUE);
  UT_ASSERT_EQUAL (mMmioReadCallCount, 1);
  UT_ASSERT_EQUAL (mLastMmioReadAddress, TEST_EFUSE_BASE + 0x20);

  Status = mInstalledProtocol->ReadReg (
                                 mInstalledProtocol,
                                 (UINT32)(TEST_EFUSE_SIZE - sizeof (UINT32)),
                                 &RegisterValue
                                 );
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mLastMmioReadAddress, TEST_EFUSE_BASE + TEST_EFUSE_SIZE - sizeof (UINT32));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartUsesSocketProperty (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHwInstancePresent = TRUE;

  UT_ASSERT_NOT_EFI_ERROR (InvokeNotify (DeviceDiscoveryDriverBindingStart));
  UT_ASSERT_EQUAL (mInstalledProtocol->Socket, TEST_SOCKET);
  UT_ASSERT_EQUAL (AsciiStrCmp (mLastFdtPropertyName, "nvidia,hw-instance-id"), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadRejectsInvalidParametersAndWriteFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFUSE_DXE_PRIVATE  Private;
  UINT32             RegisterValue;

  ZeroMem (&Private, sizeof (Private));
  Private.Signature              = EFUSE_SIGNATURE;
  Private.BaseAddress            = TEST_EFUSE_BASE;
  Private.RegionSize             = TEST_EFUSE_SIZE;
  Private.EFuseProtocol.ReadReg  = EfuseReadRegister;
  Private.EFuseProtocol.WriteReg = EfuseWriteRegister;

  UT_ASSERT_STATUS_EQUAL (
    Private.EFuseProtocol.ReadReg (&Private.EFuseProtocol, TEST_EFUSE_SIZE, &RegisterValue),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    Private.EFuseProtocol.ReadReg (&Private.EFuseProtocol, 0, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mMmioReadCallCount, 0);

  RegisterValue = 0x55;
  UT_ASSERT_STATUS_EQUAL (
    Private.EFuseProtocol.WriteReg (&Private.EFuseProtocol, 0, &RegisterValue),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartReturnsMmioAllocationAndInstallFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMmioStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryDriverBindingStart), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  ResetTestState ();
  InitTestBootServices ();
  mAllocationLimit = 0;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryDriverBindingStart), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  ResetTestState ();
  InitTestBootServices ();
  mInstallStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryDriverBindingStart), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopUninstallsProtocolAndFreesPrivate (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFUSE_DXE_PRIVATE  *Private;

  Private = UnitTestAllocatePool (sizeof (*Private));
  UT_ASSERT_NOT_NULL (Private);
  ZeroMem (Private, sizeof (*Private));
  Private->Signature       = EFUSE_SIGNATURE;
  mHandleProtocolInterface = &Private->EFuseProtocol;

  UT_ASSERT_NOT_EFI_ERROR (InvokeNotify (DeviceDiscoveryDriverBindingStop));
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 1);
  UT_ASSERT_EQUAL (mLastFreedBuffer, Private);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopReturnsHandleAndUninstallFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFUSE_DXE_PRIVATE  Private;

  mHandleProtocolStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryDriverBindingStop), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mUninstallCallCount, 0);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 0);

  ResetTestState ();
  InitTestBootServices ();
  ZeroMem (&Private, sizeof (Private));
  Private.Signature        = EFUSE_SIGNATURE;
  mHandleProtocolInterface = &Private.EFuseProtocol;
  mUninstallStatus         = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (InvokeNotify (DeviceDiscoveryDriverBindingStop), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnhandledPhasesAndConfiguration (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (InvokeNotify (DeviceDiscoveryDriverStart));
  UT_ASSERT_EQUAL (mInstallCallCount, 0);
  UT_ASSERT_EQUAL (gDeviceDiscoverDriverConfig.AutoEnableClocks, TRUE);
  UT_ASSERT_EQUAL (gDeviceDiscoverDriverConfig.AutoDeassertReset, TRUE);
  UT_ASSERT_EQUAL (gDeviceDiscoverDriverConfig.SkipEdkiiNondiscoverableInstall, TRUE);
  UT_ASSERT_EQUAL (gDeviceDiscoverDriverConfig.SkipAutoDeinitControllerOnExitBootServices, TRUE);
  UT_ASSERT_EQUAL (AsciiStrCmp (gDeviceCompatibilityMap[0].Compatibility, "nvidia,*-efuse"), 0);
  UT_ASSERT_EQUAL ((UINTN)gDeviceCompatibilityMap[0].DeviceType, (UINTN)&gNVIDIANonDiscoverableEFuseDeviceGuid);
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
             "EFuseDxe DeviceDiscovery and Protocol",
             "EFuseDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Start installs protocol and ReadReg reads MMIO", "StartReadSuccess", TestStartInstallsProtocolAndReadsRegister, EFuseUnitTestSetup, EFuseUnitTestTeardown, NULL);
  AddTestCase (Suite, "Start uses nvidia hw instance socket property", "StartSocketProperty", TestStartUsesSocketProperty, EFuseUnitTestSetup, EFuseUnitTestTeardown, NULL);
  AddTestCase (Suite, "ReadReg rejects invalid parameters and WriteReg fails", "ReadWriteErrors", TestReadRejectsInvalidParametersAndWriteFails, EFuseUnitTestSetup, EFuseUnitTestTeardown, NULL);
  AddTestCase (Suite, "Start returns MMIO allocation and install failures", "StartFailures", TestStartReturnsMmioAllocationAndInstallFailures, EFuseUnitTestSetup, EFuseUnitTestTeardown, NULL);
  AddTestCase (Suite, "Stop uninstalls EFuse protocol and frees private data", "StopSuccess", TestStopUninstallsProtocolAndFreesPrivate, EFuseUnitTestSetup, EFuseUnitTestTeardown, NULL);
  AddTestCase (Suite, "Stop returns HandleProtocol and uninstall failures", "StopFailures", TestStopReturnsHandleAndUninstallFailures, EFuseUnitTestSetup, EFuseUnitTestTeardown, NULL);
  AddTestCase (Suite, "Unhandled phases return success and config is covered", "UnhandledConfig", TestUnhandledPhasesAndConfiguration, EFuseUnitTestSetup, EFuseUnitTestTeardown, NULL);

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
