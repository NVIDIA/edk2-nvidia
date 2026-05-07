/** @file

  Host-based unit tests for TegraGpioDxe.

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
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/DeviceTreeNode.h>
#include <Protocol/EmbeddedGpio.h>
#include <Protocol/NonDiscoverableDevice.h>

#define UNIT_TEST_NAME     "TegraGpioDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_MMIO_BASE     0x10000000U
#define MAX_MMIO_RECORDS   64
#define MAX_MMIO_ACCESSES  64

typedef struct {
  BOOLEAN    Valid;
  UINTN      Address;
  UINT32     Value;
} MMIO_RECORD;

typedef struct {
  UINTN     Address;
  UINT32    Value;
} MMIO_WRITE;

STATIC MMIO_RECORD                       mMmioRecords[MAX_MMIO_RECORDS];
STATIC UINTN                             mMmioReadAddresses[MAX_MMIO_ACCESSES];
STATIC MMIO_WRITE                        mMmioWrites[MAX_MMIO_ACCESSES];
STATIC UINTN                             mMmioReadCount;
STATIC UINTN                             mMmioWriteCount;
STATIC GPIO_CONTROLLER                   mTestGpioEntries[3];
STATIC PLATFORM_GPIO_CONTROLLER          mTestPlatformGpioController;
STATIC EMBEDDED_GPIO                     mExpanderGpioProtocol;
STATIC EFI_STATUS                        mExpanderGetStatus;
STATIC EFI_STATUS                        mExpanderSetStatus;
STATIC EFI_STATUS                        mExpanderGetModeStatus;
STATIC UINTN                             mExpanderValue;
STATIC EMBEDDED_GPIO_MODE                mExpanderMode;
STATIC UINTN                             mExpanderGetCallCount;
STATIC UINTN                             mExpanderSetCallCount;
STATIC UINTN                             mExpanderGetModeCallCount;
STATIC EMBEDDED_GPIO_PIN                 mLastExpanderGpio;
STATIC EMBEDDED_GPIO_PIN                 mLastExpanderSetGpio;
STATIC EMBEDDED_GPIO_PIN                 mLastExpanderGetModeGpio;
STATIC EMBEDDED_GPIO_MODE                mLastExpanderSetMode;
STATIC GPIO_CONTROLLER                   mInstallExpanderGpioEntries[2];
STATIC PLATFORM_GPIO_CONTROLLER          mInstallExpanderPlatformGpioController;
STATIC EFI_STATUS                        mDiscoveryMmioStatus;
STATIC EFI_HANDLE                        mDiscoveryControllerHandle;
STATIC EFI_PHYSICAL_ADDRESS              mDiscoveryMmioBase;
STATIC UINTN                             mDiscoveryMmioSize;
STATIC UINT32                            mDiscoveryPhandle;
STATIC UINTN                             mDiscoveryMmioCallCount;
STATIC UINTN                             mFdtGetPhandleCallCount;
STATIC EFI_STATUS                        mHandleProtocolStatus;
STATIC UINTN                             mHandleProtocolCallCount;
STATIC NON_DISCOVERABLE_DEVICE           mNonDiscoverableDevice;
STATIC NVIDIA_DEVICE_TREE_NODE_PROTOCOL  mDeviceTreeNode;

STATIC EFI_GUID  mUnknownDeviceGuid = {
  0x6f613911, 0x5496, 0x4d3a, { 0x9d, 0x7d, 0x33, 0x4f, 0xa6, 0x43, 0xaf, 0x48 }
};

#undef STATIC
#define STATIC
#include "../TegraGpioDxe.c"
#undef STATIC
#define STATIC  static

STATIC
MMIO_RECORD *
FindMmioRecord (
  IN UINTN    Address,
  IN BOOLEAN  Create
  )
{
  UINTN  Index;

  for (Index = 0; Index < ARRAY_SIZE (mMmioRecords); Index++) {
    if (mMmioRecords[Index].Valid && (mMmioRecords[Index].Address == Address)) {
      return &mMmioRecords[Index];
    }
  }

  if (!Create) {
    return NULL;
  }

  for (Index = 0; Index < ARRAY_SIZE (mMmioRecords); Index++) {
    if (!mMmioRecords[Index].Valid) {
      mMmioRecords[Index].Valid   = TRUE;
      mMmioRecords[Index].Address = Address;
      mMmioRecords[Index].Value   = 0;
      return &mMmioRecords[Index];
    }
  }

  assert_true (FALSE);
  return NULL;
}

STATIC
VOID
SetMmio32 (
  IN UINTN   Address,
  IN UINT32  Value
  )
{
  MMIO_RECORD  *Record;

  Record        = FindMmioRecord (Address, TRUE);
  Record->Value = Value;
}

UINT32
EFIAPI
MmioRead32 (
  IN UINTN  Address
  )
{
  MMIO_RECORD  *Record;

  assert_true (mMmioReadCount < ARRAY_SIZE (mMmioReadAddresses));
  mMmioReadAddresses[mMmioReadCount++] = Address;

  Record = FindMmioRecord (Address, FALSE);
  if (Record == NULL) {
    return 0;
  }

  return Record->Value;
}

UINT32
EFIAPI
MmioWrite32 (
  IN UINTN   Address,
  IN UINT32  Value
  )
{
  assert_true (mMmioWriteCount < ARRAY_SIZE (mMmioWrites));
  mMmioWrites[mMmioWriteCount].Address = Address;
  mMmioWrites[mMmioWriteCount].Value   = Value;
  mMmioWriteCount++;

  SetMmio32 (Address, Value);
  return Value;
}

UINT32
EFIAPI
MmioBitFieldWrite32 (
  IN UINTN   Address,
  IN UINTN   StartBit,
  IN UINTN   EndBit,
  IN UINT32  Value
  )
{
  UINT32  CurrentValue;
  UINT32  Mask;
  UINT32  NewValue;

  assert_true (StartBit <= EndBit);
  assert_true (EndBit < 32);

  Mask = (MAX_UINT32 >> (31 - (EndBit - StartBit))) << StartBit;
  assert_true ((Value << StartBit) <= Mask);

  CurrentValue = MmioRead32 (Address);
  NewValue     = (CurrentValue & ~Mask) | ((Value << StartBit) & Mask);

  return MmioWrite32 (Address, NewValue);
}

EFI_STATUS
DeviceDiscoveryGetMmioRegion (
  IN  EFI_HANDLE            ControllerHandle,
  IN  UINTN                 Region,
  OUT EFI_PHYSICAL_ADDRESS  *RegionBase,
  OUT UINTN                 *RegionSize
  )
{
  mDiscoveryMmioCallCount++;
  assert_ptr_equal (ControllerHandle, mDiscoveryControllerHandle);
  assert_int_equal (Region, 1);
  assert_non_null (RegionBase);
  assert_non_null (RegionSize);

  if (EFI_ERROR (mDiscoveryMmioStatus)) {
    return mDiscoveryMmioStatus;
  }

  *RegionBase = mDiscoveryMmioBase;
  *RegionSize = mDiscoveryMmioSize;
  return EFI_SUCCESS;
}

UINT32
EFIAPI
FdtGetPhandle (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  mFdtGetPhandleCallCount++;
  assert_ptr_equal (Fdt, mDeviceTreeNode.DeviceTreeBase);
  assert_int_equal (NodeOffset, mDeviceTreeNode.NodeOffset);

  return mDiscoveryPhandle;
}

STATIC
EFI_STATUS
EFIAPI
MockHandleProtocol (
  IN EFI_HANDLE  UserHandle,
  IN EFI_GUID    *Protocol,
  OUT VOID       **Interface
  )
{
  mHandleProtocolCallCount++;
  assert_ptr_equal (UserHandle, mDiscoveryControllerHandle);
  assert_true (CompareGuid (Protocol, &gNVIDIANonDiscoverableDeviceProtocolGuid));
  assert_non_null (Interface);

  if (EFI_ERROR (mHandleProtocolStatus)) {
    return mHandleProtocolStatus;
  }

  *Interface = &mNonDiscoverableDevice;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockExpanderGet (
  IN  EMBEDDED_GPIO      *This,
  IN  EMBEDDED_GPIO_PIN  Gpio,
  OUT UINTN              *Value
  )
{
  mExpanderGetCallCount++;
  mLastExpanderGpio = Gpio;
  assert_ptr_equal (This, &mExpanderGpioProtocol);
  assert_non_null (Value);

  if (EFI_ERROR (mExpanderGetStatus)) {
    return mExpanderGetStatus;
  }

  *Value = mExpanderValue;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockExpanderSet (
  IN EMBEDDED_GPIO       *This,
  IN EMBEDDED_GPIO_PIN   Gpio,
  IN EMBEDDED_GPIO_MODE  Mode
  )
{
  mExpanderSetCallCount++;
  mLastExpanderSetGpio = Gpio;
  mLastExpanderSetMode = Mode;
  assert_ptr_equal (This, &mExpanderGpioProtocol);

  return mExpanderSetStatus;
}

STATIC
EFI_STATUS
EFIAPI
MockExpanderGetMode (
  IN  EMBEDDED_GPIO       *This,
  IN  EMBEDDED_GPIO_PIN   Gpio,
  OUT EMBEDDED_GPIO_MODE  *Mode
  )
{
  mExpanderGetModeCallCount++;
  mLastExpanderGetModeGpio = Gpio;
  assert_ptr_equal (This, &mExpanderGpioProtocol);
  assert_non_null (Mode);

  if (EFI_ERROR (mExpanderGetModeStatus)) {
    return mExpanderGetModeStatus;
  }

  *Mode = mExpanderMode;
  return EFI_SUCCESS;
}

STATIC
VOID
FreeTegraDriverAllocations (
  VOID
  )
{
  if (mGpioController != NULL) {
    if (mGpioController != &mTestPlatformGpioController) {
      FreePool (mGpioController);
    }

    mGpioController = NULL;
  }

  if (mControllerArray != NULL) {
    FreePool (mControllerArray);
    mControllerArray = NULL;
  }

  mControllerCount = 0;
}

STATIC
VOID
ResetTegraTestState (
  VOID
  )
{
  FreeTegraDriverAllocations ();

  ZeroMem (mMmioRecords, sizeof (mMmioRecords));
  ZeroMem (mMmioReadAddresses, sizeof (mMmioReadAddresses));
  ZeroMem (mMmioWrites, sizeof (mMmioWrites));
  ZeroMem (mTestGpioEntries, sizeof (mTestGpioEntries));
  ZeroMem (&mTestPlatformGpioController, sizeof (mTestPlatformGpioController));
  ZeroMem (&mExpanderGpioProtocol, sizeof (mExpanderGpioProtocol));
  ZeroMem (mInstallExpanderGpioEntries, sizeof (mInstallExpanderGpioEntries));
  ZeroMem (&mInstallExpanderPlatformGpioController, sizeof (mInstallExpanderPlatformGpioController));
  ZeroMem (&mNonDiscoverableDevice, sizeof (mNonDiscoverableDevice));
  ZeroMem (&mDeviceTreeNode, sizeof (mDeviceTreeNode));

  mMmioReadCount                 = 0;
  mMmioWriteCount                = 0;
  mExpanderGetStatus             = EFI_SUCCESS;
  mExpanderSetStatus             = EFI_SUCCESS;
  mExpanderGetModeStatus         = EFI_SUCCESS;
  mExpanderValue                 = 0;
  mExpanderMode                  = GPIO_MODE_INPUT;
  mExpanderGetCallCount          = 0;
  mExpanderSetCallCount          = 0;
  mExpanderGetModeCallCount      = 0;
  mLastExpanderGpio              = 0;
  mLastExpanderSetGpio           = 0;
  mLastExpanderGetModeGpio       = 0;
  mLastExpanderSetMode           = GPIO_MODE_INPUT;
  mI2cExpanderGpio               = NULL;
  mDiscoveryMmioStatus           = EFI_SUCCESS;
  mDiscoveryControllerHandle     = (EFI_HANDLE)(UINTN)0xC011;
  mDiscoveryMmioBase             = 0x80000000;
  mDiscoveryMmioSize             = SIZE_4KB;
  mDiscoveryPhandle              = 0x24;
  mDiscoveryMmioCallCount        = 0;
  mFdtGetPhandleCallCount        = 0;
  mHandleProtocolStatus          = EFI_SUCCESS;
  mHandleProtocolCallCount       = 0;
  mDeviceTreeNode.DeviceTreeBase = &mDeviceTreeNode;
  mDeviceTreeNode.NodeOffset     = 7;
}

STATIC
VOID
SetupDirectGpioController (
  VOID
  )
{
  mTestGpioEntries[0].RegisterBase      = TEST_MMIO_BASE;
  mTestGpioEntries[0].GpioIndex         = GPIO (0x20, 0);
  mTestGpioEntries[0].InternalGpioCount = 8;
  mTestGpioEntries[1].RegisterBase      = 0;
  mTestGpioEntries[1].GpioIndex         = GPIO (0x21, 0);
  mTestGpioEntries[1].InternalGpioCount = 16;

  mTestPlatformGpioController.GpioCount           = 24;
  mTestPlatformGpioController.GpioControllerCount = 2;
  mTestPlatformGpioController.GpioController      = mTestGpioEntries;

  mExpanderGpioProtocol.Get     = MockExpanderGet;
  mExpanderGpioProtocol.Set     = MockExpanderSet;
  mExpanderGpioProtocol.GetMode = MockExpanderGetMode;

  mGpioController  = &mTestPlatformGpioController;
  mI2cExpanderGpio = &mExpanderGpioProtocol;
}

STATIC
VOID
SetupT410ControllerArray (
  VOID
  )
{
  mControllerArray = AllocateZeroPool (2 * sizeof (*mControllerArray));
  assert_non_null (mControllerArray);

  mControllerArray[0].BaseAddress       = 0x100000;
  mControllerArray[0].Handle            = 0x12;
  mControllerArray[0].ControllerCount   = ARRAY_SIZE (T410ComputeGpioControllers);
  mControllerArray[0].ControllerDefault = T410ComputeGpioControllers;
  mControllerArray[1].BaseAddress       = 0x200000;
  mControllerArray[1].Handle            = 0x34;
  mControllerArray[1].ControllerCount   = ARRAY_SIZE (T410SystemGpioControllers);
  mControllerArray[1].ControllerDefault = T410SystemGpioControllers;
  mControllerCount                      = 2;
}

STATIC
VOID
SetupInstallExpanderController (
  VOID
  )
{
  mInstallExpanderGpioEntries[0].GpioIndex         = GPIO (0x80, 0);
  mInstallExpanderGpioEntries[0].RegisterBase      = 0;
  mInstallExpanderGpioEntries[0].InternalGpioCount = 16;

  mInstallExpanderPlatformGpioController.GpioCount           = 16;
  mInstallExpanderPlatformGpioController.GpioControllerCount = 1;
  mInstallExpanderPlatformGpioController.GpioController      = mInstallExpanderGpioEntries;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TegraGpioUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetTegraTestState ();
  UefiBootServicesTableInit ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TegraGpioUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetTegraTestState ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetGpioAddressValidation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Address;

  SetupDirectGpioController ();

  UT_ASSERT_STATUS_EQUAL (GetGpioAddress (GPIO (0x20, 0), NULL), EFI_INVALID_PARAMETER);
  UT_ASSERT_NOT_EFI_ERROR (GetGpioAddress (GPIO (0x20, 3), &Address));
  UT_ASSERT_EQUAL (Address, TEST_MMIO_BASE + (3 * GPIO_REGISTER_SPACING));
  UT_ASSERT_NOT_EFI_ERROR (GetGpioAddress (GPIO (0x21, 9), &Address));
  UT_ASSERT_EQUAL (Address, 0);
  UT_ASSERT_STATUS_EQUAL (GetGpioAddress (GPIO (0x20, 8), &Address), EFI_NOT_FOUND);
  UT_ASSERT_STATUS_EQUAL (GetGpioAddress (GPIO (0x22, 0), &Address), EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetGpioStateReadsMmioOrExpander (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Address;
  UINTN  Value;

  SetupDirectGpioController ();

  Value = 0;
  UT_ASSERT_STATUS_EQUAL (GetGpioState (NULL, GPIO (0x20, 3), &Value), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 3), NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 8), &Value),
    EFI_NOT_FOUND
    );

  Address = TEST_MMIO_BASE + (3 * GPIO_REGISTER_SPACING);
  SetMmio32 (Address + GPIO_ENABLE_CONFIG_OFFSET, 0);
  SetMmio32 (Address + GPIO_INPUT_VALUE_OFFSET, 0xA5);
  SetMmio32 (Address + GPIO_OUTPUT_VALUE_OFFSET, 0x5A);

  UT_ASSERT_NOT_EFI_ERROR (
    GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 3), &Value)
    );
  UT_ASSERT_EQUAL (Value, 0xA5);
  UT_ASSERT_EQUAL (mMmioReadCount, 2);
  UT_ASSERT_EQUAL (mMmioReadAddresses[0], Address + GPIO_ENABLE_CONFIG_OFFSET);
  UT_ASSERT_EQUAL (mMmioReadAddresses[1], Address + GPIO_INPUT_VALUE_OFFSET);

  mMmioReadCount = 0;
  SetMmio32 (Address + GPIO_ENABLE_CONFIG_OFFSET, GPIO_OUTPUT_BIT_VALUE);
  UT_ASSERT_NOT_EFI_ERROR (
    GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 3), &Value)
    );
  UT_ASSERT_EQUAL (Value, 0x5A);
  UT_ASSERT_EQUAL (mMmioReadAddresses[1], Address + GPIO_OUTPUT_VALUE_OFFSET);

  mExpanderValue = 1;
  UT_ASSERT_NOT_EFI_ERROR (
    GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x21, 4), &Value)
    );
  UT_ASSERT_EQUAL (Value, 1);
  UT_ASSERT_EQUAL (mExpanderGetCallCount, 1);
  UT_ASSERT_EQUAL (mLastExpanderGpio, GPIO (0x21, 4));

  mExpanderGetStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x21, 4), &Value),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetGpioStateWritesMmioAndDelegatesExpander (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Address;

  SetupDirectGpioController ();

  UT_ASSERT_STATUS_EQUAL (SetGpioState (NULL, GPIO (0x20, 3), GPIO_MODE_INPUT), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 8), GPIO_MODE_INPUT),
    EFI_NOT_FOUND
    );
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState (
      (EMBEDDED_GPIO *)&mGpioEmbeddedProtocol,
      GPIO (0x20, 3),
      GPIO_MODE_SPECIAL_FUNCTION_2
      ),
    EFI_UNSUPPORTED
    );

  Address = TEST_MMIO_BASE + (3 * GPIO_REGISTER_SPACING);
  SetMmio32 (Address + GPIO_ENABLE_CONFIG_OFFSET, 0xA0);
  UT_ASSERT_NOT_EFI_ERROR (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 3), GPIO_MODE_INPUT)
    );
  UT_ASSERT_EQUAL (mMmioWriteCount, 1);
  UT_ASSERT_EQUAL (mMmioWrites[0].Address, Address + GPIO_ENABLE_CONFIG_OFFSET);
  UT_ASSERT_EQUAL (mMmioWrites[0].Value, 0xA1);

  mMmioReadCount  = 0;
  mMmioWriteCount = 0;
  SetMmio32 (Address + GPIO_ENABLE_CONFIG_OFFSET, 0xA0);
  UT_ASSERT_NOT_EFI_ERROR (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 3), GPIO_MODE_OUTPUT_1)
    );
  UT_ASSERT_EQUAL (mMmioWriteCount, 3);
  UT_ASSERT_EQUAL (mMmioWrites[0].Address, Address + GPIO_OUTPUT_VALUE_OFFSET);
  UT_ASSERT_EQUAL (mMmioWrites[0].Value, 1);
  UT_ASSERT_EQUAL (mMmioWrites[1].Address, Address + GPIO_OUTPUT_CONTROL_OFFET);
  UT_ASSERT_EQUAL (mMmioWrites[1].Value, 0);
  UT_ASSERT_EQUAL (mMmioWrites[2].Address, Address + GPIO_ENABLE_CONFIG_OFFSET);
  UT_ASSERT_EQUAL (mMmioWrites[2].Value, 0xA3);

  mMmioReadCount  = 0;
  mMmioWriteCount = 0;
  SetMmio32 (Address + GPIO_ENABLE_CONFIG_OFFSET, 0);
  UT_ASSERT_NOT_EFI_ERROR (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 3), GPIO_MODE_OUTPUT_0)
    );
  UT_ASSERT_EQUAL (mMmioWrites[0].Value, 0);
  UT_ASSERT_EQUAL (mMmioWrites[2].Value, GPIO_ENABLE_BIT_VALUE | GPIO_OUTPUT_BIT_VALUE);

  UT_ASSERT_NOT_EFI_ERROR (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x21, 5), GPIO_MODE_OUTPUT_1)
    );
  UT_ASSERT_EQUAL (mExpanderSetCallCount, 1);
  UT_ASSERT_EQUAL (mLastExpanderSetGpio, GPIO (0x21, 5));
  UT_ASSERT_EQUAL (mLastExpanderSetMode, GPIO_MODE_OUTPUT_1);

  mExpanderSetStatus = EFI_TIMEOUT;
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x21, 5), GPIO_MODE_OUTPUT_0),
    EFI_TIMEOUT
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetGpioModeReadsMmioAndDelegatesExpander (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN               Address;
  EMBEDDED_GPIO_MODE  Mode;

  SetupDirectGpioController ();

  UT_ASSERT_STATUS_EQUAL (GetGpioMode (NULL, GPIO (0x20, 2), &Mode), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 2), NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 8), &Mode), EFI_NOT_FOUND);

  Address = TEST_MMIO_BASE + (2 * GPIO_REGISTER_SPACING);
  SetMmio32 (Address + GPIO_ENABLE_CONFIG_OFFSET, 0);
  UT_ASSERT_NOT_EFI_ERROR (
    GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 2), &Mode)
    );
  UT_ASSERT_EQUAL (Mode, GPIO_MODE_INPUT);

  SetMmio32 (Address + GPIO_ENABLE_CONFIG_OFFSET, GPIO_OUTPUT_BIT_VALUE);
  SetMmio32 (Address + GPIO_OUTPUT_VALUE_OFFSET, 0);
  UT_ASSERT_NOT_EFI_ERROR (
    GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 2), &Mode)
    );
  UT_ASSERT_EQUAL (Mode, GPIO_MODE_OUTPUT_0);

  SetMmio32 (Address + GPIO_OUTPUT_VALUE_OFFSET, 1);
  UT_ASSERT_NOT_EFI_ERROR (
    GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 2), &Mode)
    );
  UT_ASSERT_EQUAL (Mode, GPIO_MODE_OUTPUT_1);

  mExpanderMode = GPIO_MODE_OUTPUT_1;
  UT_ASSERT_NOT_EFI_ERROR (
    GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x21, 6), &Mode)
    );
  UT_ASSERT_EQUAL (Mode, GPIO_MODE_OUTPUT_1);
  UT_ASSERT_EQUAL (mExpanderGetModeCallCount, 1);
  UT_ASSERT_EQUAL (mLastExpanderGetModeGpio, GPIO (0x21, 6));

  mExpanderGetModeStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x21, 6), &Mode),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetGpioPullUnsupported (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    SetGpioPull ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (0x20, 1), GPIO_PULL_DOWN),
    EFI_UNSUPPORTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInstallGpioProtocolsBuildsT410ControllerTable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                Status;
  EFI_HANDLE                DriverHandle;
  VOID                      *InstalledPlatform;
  VOID                      *InstalledEmbedded;
  PLATFORM_GPIO_CONTROLLER  *InstalledController;
  UINTN                     SystemControllerIndex;
  UINTN                     ExpanderControllerIndex;

  SetupT410ControllerArray ();
  SetupInstallExpanderController ();

  MockUefiLocateProtocol (
    &gNVIDIAI2cExpanderGpioProtocolGuid,
    &mExpanderGpioProtocol,
    EFI_SUCCESS
    );
  MockUefiLocateProtocol (
    &gNVIDIAI2cExpanderPlatformGpioProtocolGuid,
    &mInstallExpanderPlatformGpioController,
    EFI_SUCCESS
    );

  InstalledPlatform = NULL;
  InstalledEmbedded = NULL;
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gPlatformGpioProtocolGuid,
    &InstalledPlatform,
    &gEmbeddedGpioProtocolGuid,
    &InstalledEmbedded,
    NULL
    );

  DriverHandle = (EFI_HANDLE)(UINTN)0xD00D;
  Status       = InstallGpioProtocols (DriverHandle);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (InstalledPlatform, mGpioController);
  UT_ASSERT_EQUAL (InstalledEmbedded, &mGpioEmbeddedProtocol);

  InstalledController     = (PLATFORM_GPIO_CONTROLLER *)InstalledPlatform;
  SystemControllerIndex   = ARRAY_SIZE (T410ComputeGpioControllers);
  ExpanderControllerIndex = SystemControllerIndex + ARRAY_SIZE (T410SystemGpioControllers);

  UT_ASSERT_EQUAL (InstalledController->GpioControllerCount, ExpanderControllerIndex + 1);
  UT_ASSERT_EQUAL (InstalledController->GpioCount, (ExpanderControllerIndex * GPIO_PINS_PER_CONTROLLER) + 16);
  UT_ASSERT_EQUAL (
    InstalledController->GpioController[0].GpioIndex,
    GPIO (0x12, T410ComputeGpioControllers[0].GpioIndex)
    );
  UT_ASSERT_EQUAL (
    InstalledController->GpioController[0].RegisterBase,
    0x100000 + T410ComputeGpioControllers[0].RegisterBase
    );
  UT_ASSERT_EQUAL (
    InstalledController->GpioController[SystemControllerIndex].GpioIndex,
    GPIO (0x34, T410SystemGpioControllers[0].GpioIndex)
    );
  UT_ASSERT_EQUAL (
    InstalledController->GpioController[SystemControllerIndex].RegisterBase,
    0x200000 + T410SystemGpioControllers[0].RegisterBase
    );
  UT_ASSERT_EQUAL (InstalledController->GpioController[ExpanderControllerIndex].GpioIndex, GPIO (0x80, 0));
  UT_ASSERT_EQUAL (InstalledController->GpioController[ExpanderControllerIndex].RegisterBase, 0);
  UT_ASSERT_EQUAL (InstalledController->GpioController[ExpanderControllerIndex].InternalGpioCount, 16);
  UT_ASSERT_EQUAL (mI2cExpanderGpio, &mExpanderGpioProtocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInstallGpioProtocolsReturnsDependencyFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  VOID  *InstalledPlatform;
  VOID  *InstalledEmbedded;

  MockUefiLocateProtocol (
    &gNVIDIAI2cExpanderGpioProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );
  UT_ASSERT_STATUS_EQUAL (InstallGpioProtocols (NULL), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mGpioController, NULL);

  MockUefiLocateProtocol (
    &gNVIDIAI2cExpanderGpioProtocolGuid,
    &mExpanderGpioProtocol,
    EFI_SUCCESS
    );
  MockUefiLocateProtocol (
    &gNVIDIAI2cExpanderPlatformGpioProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );
  UT_ASSERT_STATUS_EQUAL (InstallGpioProtocols (NULL), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mGpioController, NULL);

  SetupT410ControllerArray ();
  SetupInstallExpanderController ();
  MockUefiLocateProtocol (
    &gNVIDIAI2cExpanderGpioProtocolGuid,
    &mExpanderGpioProtocol,
    EFI_SUCCESS
    );
  MockUefiLocateProtocol (
    &gNVIDIAI2cExpanderPlatformGpioProtocolGuid,
    &mInstallExpanderPlatformGpioController,
    EFI_SUCCESS
    );

  InstalledPlatform = NULL;
  InstalledEmbedded = NULL;
  MockInstallMultipleProtocolInterfaces (
    EFI_DEVICE_ERROR,
    &gPlatformGpioProtocolGuid,
    &InstalledPlatform,
    &gEmbeddedGpioProtocolGuid,
    &InstalledEmbedded,
    NULL
    );
  UT_ASSERT_STATUS_EQUAL (InstallGpioProtocols (NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mGpioController, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDeviceDiscoveryBindingStartRegistersT410Controllers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  gBS->HandleProtocol         = MockHandleProtocol;
  mNonDiscoverableDevice.Type = &gNVIDIANonDiscoverableT410ComputeGpioDeviceGuid;

  Status = DeviceDiscoveryNotify (
             DeviceDiscoveryDriverBindingStart,
             NULL,
             mDiscoveryControllerHandle,
             &mDeviceTreeNode
             );

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mControllerCount, 1);
  UT_ASSERT_EQUAL (mControllerArray[0].BaseAddress, mDiscoveryMmioBase);
  UT_ASSERT_EQUAL (mControllerArray[0].Handle, mDiscoveryPhandle);
  UT_ASSERT_EQUAL (mControllerArray[0].ControllerCount, ARRAY_SIZE (T410ComputeGpioControllers));
  UT_ASSERT_EQUAL (mControllerArray[0].ControllerDefault, T410ComputeGpioControllers);

  mNonDiscoverableDevice.Type = &gNVIDIANonDiscoverableT410SystemGpioDeviceGuid;
  mDiscoveryMmioBase          = 0x81000000;
  mDiscoveryPhandle           = 0x31;

  Status = DeviceDiscoveryNotify (
             DeviceDiscoveryDriverBindingStart,
             NULL,
             mDiscoveryControllerHandle,
             &mDeviceTreeNode
             );

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mControllerCount, 2);
  UT_ASSERT_EQUAL (mControllerArray[1].BaseAddress, 0x81000000);
  UT_ASSERT_EQUAL (mControllerArray[1].Handle, 0x31);
  UT_ASSERT_EQUAL (mControllerArray[1].ControllerCount, ARRAY_SIZE (T410SystemGpioControllers));
  UT_ASSERT_EQUAL (mControllerArray[1].ControllerDefault, T410SystemGpioControllers);
  UT_ASSERT_EQUAL (mDiscoveryMmioCallCount, 2);
  UT_ASSERT_EQUAL (mFdtGetPhandleCallCount, 2);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDeviceDiscoveryBindingStartReturnsFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  gBS->HandleProtocol = MockHandleProtocol;

  mDiscoveryMmioStatus = EFI_DEVICE_ERROR;
  Status               = DeviceDiscoveryNotify (
                           DeviceDiscoveryDriverBindingStart,
                           NULL,
                           mDiscoveryControllerHandle,
                           &mDeviceTreeNode
                           );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mControllerCount, 0);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 0);

  ResetTegraTestState ();
  UefiBootServicesTableInit ();
  gBS->HandleProtocol         = MockHandleProtocol;
  mHandleProtocolStatus       = EFI_NOT_FOUND;
  mNonDiscoverableDevice.Type = &gNVIDIANonDiscoverableT410ComputeGpioDeviceGuid;
  Status                      = DeviceDiscoveryNotify (
                                  DeviceDiscoveryDriverBindingStart,
                                  NULL,
                                  mDiscoveryControllerHandle,
                                  &mDeviceTreeNode
                                  );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mControllerCount, 0);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);

  ResetTegraTestState ();
  UefiBootServicesTableInit ();
  gBS->HandleProtocol         = MockHandleProtocol;
  mNonDiscoverableDevice.Type = &mUnknownDeviceGuid;
  Status                      = DeviceDiscoveryNotify (
                                  DeviceDiscoveryDriverBindingStart,
                                  NULL,
                                  mDiscoveryControllerHandle,
                                  &mDeviceTreeNode
                                  );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mControllerCount, 0);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDeviceDiscoveryEnumerationCompletedInstallsProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  EFI_HANDLE  DriverHandle;
  VOID        *InstalledPlatform;
  VOID        *InstalledEmbedded;

  SetupT410ControllerArray ();
  SetupInstallExpanderController ();

  MockUefiLocateProtocol (
    &gNVIDIAI2cExpanderGpioProtocolGuid,
    &mExpanderGpioProtocol,
    EFI_SUCCESS
    );
  MockUefiLocateProtocol (
    &gNVIDIAI2cExpanderPlatformGpioProtocolGuid,
    &mInstallExpanderPlatformGpioController,
    EFI_SUCCESS
    );

  InstalledPlatform = NULL;
  InstalledEmbedded = NULL;
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gPlatformGpioProtocolGuid,
    &InstalledPlatform,
    &gEmbeddedGpioProtocolGuid,
    &InstalledEmbedded,
    NULL
    );

  DriverHandle = (EFI_HANDLE)(UINTN)0xD15C;
  Status       = DeviceDiscoveryNotify (
                   DeviceDiscoveryEnumerationCompleted,
                   DriverHandle,
                   NULL,
                   NULL
                   );

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (InstalledPlatform, mGpioController);
  UT_ASSERT_EQUAL (InstalledEmbedded, &mGpioEmbeddedProtocol);
  UT_ASSERT_NOT_EFI_ERROR (DeviceDiscoveryNotify (DeviceDiscoveryDriverStart, NULL, NULL, NULL));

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
             "Tegra GPIO DXE",
             "TegraGpioDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Validate GPIO address resolution",
    "GetAddress",
    TestGetGpioAddressValidation,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Read GPIO state from MMIO or I2C expander",
    "GetState",
    TestGetGpioStateReadsMmioOrExpander,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Set GPIO state through MMIO or I2C expander",
    "SetState",
    TestSetGpioStateWritesMmioAndDelegatesExpander,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Read GPIO mode through MMIO or I2C expander",
    "GetMode",
    TestGetGpioModeReadsMmioAndDelegatesExpander,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return unsupported for pull configuration",
    "SetPull",
    TestSetGpioPullUnsupported,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Build and install T410 GPIO protocol tables",
    "InstallProtocols",
    TestInstallGpioProtocolsBuildsT410ControllerTable,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return GPIO protocol dependency and install failures",
    "InstallFailures",
    TestInstallGpioProtocolsReturnsDependencyFailures,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Register T410 controllers during discovery start",
    "DiscoveryStart",
    TestDeviceDiscoveryBindingStartRegistersT410Controllers,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return discovery dependency failures",
    "DiscoveryFailures",
    TestDeviceDiscoveryBindingStartReturnsFailures,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install protocols on discovery enumeration completion",
    "DiscoveryInstall",
    TestDeviceDiscoveryEnumerationCompletedInstallsProtocols,
    TegraGpioUnitTestSetup,
    TegraGpioUnitTestTeardown,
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
