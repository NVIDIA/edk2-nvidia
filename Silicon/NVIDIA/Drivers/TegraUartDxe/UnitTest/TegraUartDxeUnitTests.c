/** @file

  Host-based unit tests for TegraUartDxe.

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
#include <Library/DeviceDiscoveryDriverLib.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/TegraSerialPortLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <NVIDIAConfiguration.h>
#include <Protocol/SerialIo.h>

#define UNIT_TEST_NAME      "TegraUartDxe Unit Tests"
#define UNIT_TEST_VERSION   "1.0"
#define TEST_DRIVER_HANDLE  ((EFI_HANDLE)(UINTN)0x1111)
#define TEST_CONTROLLER     ((EFI_HANDLE)(UINTN)0x2222)
#define TEST_NODE_OFFSET    0x30
#define TEST_SBSA_BASE      0x10000000ULL
#define TEST_UTC_TX_BASE    0x20000000ULL
#define TEST_MMIO_SIZE      0x1000
#define TEST_CLOCK_ID       7

typedef enum {
  TestNodeSbsa,
  TestNodeUtc,
  TestNodeTcu,
  TestNodeUnknown
} TEST_NODE_TYPE;

STATIC UINT8                             mSerialPortConfig;
STATIC UINT8                             mSerialTypeConfig;
STATIC TEST_NODE_TYPE                    mNodeType;
STATIC NVIDIA_DEVICE_TREE_NODE_PROTOCOL  mDeviceTreeNode;

STATIC EFI_STATUS            mClockNamesStatus;
STATIC CONST CHAR8           *mClockName;
STATIC UINTN                 mNodePropertyCallCount;
STATIC CONST CHAR8           *mLastNodePropertyName;
STATIC UINTN                 mCompatibilityCheckCount;
STATIC UINTN                 mSingleCompatibilityCheckCount;
STATIC CONST CHAR8           *mLastSingleCompatible;
STATIC EFI_STATUS            mClockGetStatus;
STATIC EFI_STATUS            mClockSetStatus;
STATIC UINTN                 mClockGetCallCount;
STATIC UINTN                 mClockSetCallCount;
STATIC CONST CHAR8           *mLastClockGetName;
STATIC CONST CHAR8           *mLastClockSetName;
STATIC UINT32                mLastClockId;
STATIC UINT64                mLastClockRate;
STATIC EFI_STATUS            mMmioStatus;
STATIC UINTN                 mMmioCallCount;
STATIC UINTN                 mLastMmioRegion;
STATIC EFI_PHYSICAL_ADDRESS  mMmioBase;
STATIC UINTN                 mMmioSize;

STATIC EFI_SERIAL_IO_PROTOCOL  mSbsaSerialIo;
STATIC EFI_SERIAL_IO_PROTOCOL  mUtcSerialIo;
STATIC EFI_SERIAL_IO_PROTOCOL  mTcuSerialIo;
STATIC EFI_SERIAL_IO_PROTOCOL  *mSbsaInitializeReturn;
STATIC EFI_SERIAL_IO_PROTOCOL  *mUtcInitializeReturn;
STATIC EFI_SERIAL_IO_PROTOCOL  *mTcuInitializeReturn;
STATIC UINTN                   mSbsaInitializeCallCount;
STATIC UINTN                   mUtcInitializeCallCount;
STATIC UINTN                   mTcuInitializeCallCount;
STATIC UINTN                   mLastSbsaBaseAddress;
STATIC UINTN                   mLastUtcBaseAddress;
STATIC EFI_STATUS              mResetStatus;
STATIC UINTN                   mResetCallCount;
STATIC EFI_SERIAL_IO_PROTOCOL  *mLastResetInterface;

STATIC EFI_STATUS              mInstallStatus;
STATIC UINTN                   mInstallCallCount;
STATIC EFI_HANDLE              mInstallHandle;
STATIC EFI_SERIAL_IO_PROTOCOL  *mInstalledInterface;
STATIC EFI_STATUS              mHandleProtocolStatus;
STATIC EFI_STATUS              mUninstallStatus;
STATIC EFI_SERIAL_IO_PROTOCOL  *mHandleProtocolInterface;
STATIC UINTN                   mHandleProtocolCallCount;
STATIC UINTN                   mUninstallCallCount;
STATIC UINTN                   mFreePoolCallCount;
STATIC VOID                    *mFreedPool;

STATIC
UINT8
UnitTestPcdGet8_PcdSerialPortConfig (
  VOID
  )
{
  return mSerialPortConfig;
}

STATIC
UINT8
UnitTestPcdGet8_PcdSerialTypeConfig (
  VOID
  )
{
  return mSerialTypeConfig;
}

#undef PcdGet8
#define PcdGet8(TokenName)  UnitTestPcdGet8_##TokenName ()

#include "../TegraUartDxe.c"

STATIC
BOOLEAN
CompatibilityListContains (
  IN CONST CHAR8  **CompatibleInfo,
  IN CONST CHAR8  *Expected
  )
{
  UINTN  Index;

  for (Index = 0; CompatibleInfo[Index] != NULL; Index++) {
    if (AsciiStrCmp (CompatibleInfo[Index], Expected) == 0) {
      return TRUE;
    }
  }

  return FALSE;
}

EFI_STATUS
EFIAPI
DeviceTreeCheckNodeCompatibility (
  IN CONST CHAR8  **CompatibleInfo,
  IN INT32        NodeOffset
  )
{
  mCompatibilityCheckCount++;

  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);

  if ((mNodeType == TestNodeSbsa) &&
      (CompatibilityListContains (CompatibleInfo, "arm,sbsa-uart") ||
       CompatibilityListContains (CompatibleInfo, "arm,pl011")))
  {
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeCheckNodeSingleCompatibility (
  IN CONST CHAR8  *Compatible,
  IN INT32        NodeOffset
  )
{
  mSingleCompatibilityCheckCount++;
  mLastSingleCompatible = Compatible;

  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);

  if (((mNodeType == TestNodeUtc) &&
       (AsciiStrCmp (Compatible, "nvidia,*-utc") == 0)) ||
      ((mNodeType == TestNodeTcu) &&
       (AsciiStrCmp (Compatible, "nvidia,*-tcu") == 0)))
  {
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodeProperty (
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Property,
  OUT CONST VOID   **PropertyData OPTIONAL,
  OUT UINT32       *PropertySize OPTIONAL
  )
{
  mNodePropertyCallCount++;
  mLastNodePropertyName = Property;

  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);
  assert_string_equal (Property, "clock-names");

  if (EFI_ERROR (mClockNamesStatus)) {
    return mClockNamesStatus;
  }

  if (PropertyData != NULL) {
    *PropertyData = mClockName;
  }

  if (PropertySize != NULL) {
    *PropertySize = (UINT32)AsciiStrSize (mClockName);
  }

  return EFI_SUCCESS;
}

CONST CHAR8 *
EFIAPI
DeviceTreeGetNodeName (
  IN INT32  NodeOffset
  )
{
  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);

  return "test-uart";
}

EFI_STATUS
DeviceDiscoveryGetClockId (
  IN  EFI_HANDLE   ControllerHandle,
  IN  CONST CHAR8  *ClockName,
  OUT UINT32       *ClockId
  )
{
  mClockGetCallCount++;
  mLastClockGetName = ClockName;

  assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);
  assert_non_null (ClockId);

  *ClockId = TEST_CLOCK_ID;

  return mClockGetStatus;
}

EFI_STATUS
DeviceDiscoverySetClockFreq (
  IN EFI_HANDLE   ControllerHandle,
  IN CONST CHAR8  *ClockName,
  IN UINT64       Frequency
  )
{
  mClockSetCallCount++;
  mLastClockSetName = ClockName;
  mLastClockRate    = Frequency;

  assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);

  return mClockSetStatus;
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
  mLastMmioRegion = Region;

  assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);
  assert_non_null (RegionBase);
  assert_non_null (RegionSize);

  if (!EFI_ERROR (mMmioStatus)) {
    *RegionBase = mMmioBase;
    *RegionSize = mMmioSize;
  }

  return mMmioStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSerialReset (
  IN EFI_SERIAL_IO_PROTOCOL  *This
  )
{
  mResetCallCount++;
  mLastResetInterface = This;

  assert_true (
    (This == &mSbsaSerialIo) ||
    (This == &mUtcSerialIo) ||
    (This == &mTcuSerialIo)
    );

  return mResetStatus;
}

EFI_SERIAL_IO_PROTOCOL *
EFIAPI
SerialSbsaIoInitialize (
  IN UINTN  SerialBaseAddress
  )
{
  mSbsaInitializeCallCount++;
  mLastSbsaBaseAddress = SerialBaseAddress;

  return mSbsaInitializeReturn;
}

EFI_SERIAL_IO_PROTOCOL *
EFIAPI
SerialUtcIoInitialize (
  IN UINTN  SerialBaseAddress
  )
{
  mUtcInitializeCallCount++;
  mLastUtcBaseAddress = SerialBaseAddress;

  return mUtcInitializeReturn;
}

EFI_SERIAL_IO_PROTOCOL *
EFIAPI
SerialTCUIoInitialize (
  VOID
  )
{
  mTcuInitializeCallCount++;

  return mTcuInitializeReturn;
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
  mInstallHandle = *Handle;

  VA_START (Args, Handle);
  Protocol  = VA_ARG (Args, EFI_GUID *);
  Interface = VA_ARG (Args, VOID *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  assert_true (CompareGuid (Protocol, &gEfiSerialIoProtocolGuid));

  mInstalledInterface = Interface;

  return mInstallStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestHandleProtocol (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *Protocol,
  OUT VOID       **Interface
  )
{
  mHandleProtocolCallCount++;

  assert_ptr_equal (Handle, TEST_CONTROLLER);
  assert_true (CompareGuid (Protocol, &gEfiSerialIoProtocolGuid));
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
  VA_LIST   Args;
  EFI_GUID  *Protocol;
  VOID      *Interface;

  mUninstallCallCount++;

  assert_ptr_equal (Handle, TEST_CONTROLLER);

  VA_START (Args, Handle);
  Protocol  = VA_ARG (Args, EFI_GUID *);
  Interface = VA_ARG (Args, VOID *);
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  assert_true (CompareGuid (Protocol, &gEfiSerialIoProtocolGuid));
  assert_ptr_equal (Interface, mHandleProtocolInterface);

  return mUninstallStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestFreePool (
  IN VOID  *Buffer
  )
{
  mFreePoolCallCount++;
  mFreedPool = Buffer;

  return EFI_SUCCESS;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mSerialPortConfig = NVIDIA_SERIAL_PORT_SPCR_SBSA;
  mSerialTypeConfig = NVIDIA_SERIAL_PORT_TYPE_SBSA;
  mNodeType         = TestNodeSbsa;

  ZeroMem (&mDeviceTreeNode, sizeof (mDeviceTreeNode));
  mDeviceTreeNode.NodeOffset = TEST_NODE_OFFSET;

  mClockNamesStatus              = EFI_SUCCESS;
  mClockName                     = "uart";
  mNodePropertyCallCount         = 0;
  mLastNodePropertyName          = NULL;
  mCompatibilityCheckCount       = 0;
  mSingleCompatibilityCheckCount = 0;
  mLastSingleCompatible          = NULL;
  mClockGetStatus                = EFI_SUCCESS;
  mClockSetStatus                = EFI_SUCCESS;
  mClockGetCallCount             = 0;
  mClockSetCallCount             = 0;
  mLastClockGetName              = NULL;
  mLastClockSetName              = NULL;
  mLastClockId                   = 0;
  mLastClockRate                 = 0;
  mMmioStatus                    = EFI_SUCCESS;
  mMmioCallCount                 = 0;
  mLastMmioRegion                = MAX_UINTN;
  mMmioBase                      = TEST_SBSA_BASE;
  mMmioSize                      = TEST_MMIO_SIZE;

  ZeroMem (&mSbsaSerialIo, sizeof (mSbsaSerialIo));
  ZeroMem (&mUtcSerialIo, sizeof (mUtcSerialIo));
  ZeroMem (&mTcuSerialIo, sizeof (mTcuSerialIo));
  mSbsaSerialIo.Reset = UnitTestSerialReset;
  mUtcSerialIo.Reset  = UnitTestSerialReset;
  mTcuSerialIo.Reset  = UnitTestSerialReset;

  mSbsaInitializeReturn    = &mSbsaSerialIo;
  mUtcInitializeReturn     = &mUtcSerialIo;
  mTcuInitializeReturn     = &mTcuSerialIo;
  mSbsaInitializeCallCount = 0;
  mUtcInitializeCallCount  = 0;
  mTcuInitializeCallCount  = 0;
  mLastSbsaBaseAddress     = 0;
  mLastUtcBaseAddress      = 0;
  mResetStatus             = EFI_SUCCESS;
  mResetCallCount          = 0;
  mLastResetInterface      = NULL;
  mInstallStatus           = EFI_SUCCESS;
  mInstallCallCount        = 0;
  mInstallHandle           = NULL;
  mInstalledInterface      = NULL;
  mHandleProtocolStatus    = EFI_SUCCESS;
  mUninstallStatus         = EFI_SUCCESS;
  mHandleProtocolInterface = &mSbsaSerialIo;
  mHandleProtocolCallCount = 0;
  mUninstallCallCount      = 0;
  mFreePoolCallCount       = 0;
  mFreedPool               = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TegraUartUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  gBS->InstallMultipleProtocolInterfaces   = UnitTestInstallMultipleProtocolInterfaces;
  gBS->HandleProtocol                      = UnitTestHandleProtocol;
  gBS->UninstallMultipleProtocolInterfaces = UnitTestUninstallMultipleProtocolInterfaces;
  gBS->FreePool                            = UnitTestFreePool;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TegraUartUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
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
TestSupportedAcceptsSbsaWhenConfigured (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    InvokeNotify (DeviceDiscoveryDriverBindingSupported)
    );
  UT_ASSERT_EQUAL (mCompatibilityCheckCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedRejectsDisabledSbsa (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSerialPortConfig = NVIDIA_SERIAL_PORT_DISABLED;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingSupported),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mCompatibilityCheckCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedRejectsNonSbsaSerialType (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSerialTypeConfig = NVIDIA_SERIAL_PORT_TYPE_UNDEFINED;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingSupported),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mCompatibilityCheckCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartRejectsDisabledSbsa (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSerialPortConfig = NVIDIA_SERIAL_PORT_DISABLED;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStart),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mClockGetCallCount, 0);
  UT_ASSERT_EQUAL (mMmioCallCount, 0);
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartRejectsNonSbsaSerialType (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSerialTypeConfig = NVIDIA_SERIAL_PORT_TYPE_UNDEFINED;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStart),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mClockGetCallCount, 0);
  UT_ASSERT_EQUAL (mMmioCallCount, 0);
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSbsaStartProgramsClockAndInstallsSerialIo (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mClockName = "uart-clk";
  mMmioBase  = TEST_SBSA_BASE;

  UT_ASSERT_NOT_EFI_ERROR (
    InvokeNotify (DeviceDiscoveryDriverBindingStart)
    );
  UT_ASSERT_EQUAL (mNodePropertyCallCount, 1);
  UT_ASSERT_EQUAL (mClockGetCallCount, 1);
  UT_ASSERT_MEM_EQUAL (mLastClockGetName, "uart-clk", AsciiStrSize ("uart-clk"));
  UT_ASSERT_EQUAL (mClockSetCallCount, 1);
  UT_ASSERT_MEM_EQUAL (mLastClockSetName, "uart-clk", AsciiStrSize ("uart-clk"));
  UT_ASSERT_EQUAL (mLastClockRate, UART_CLOCK_RATE);
  UT_ASSERT_EQUAL (mMmioCallCount, 1);
  UT_ASSERT_EQUAL (mLastMmioRegion, 0);
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mLastSbsaBaseAddress, TEST_SBSA_BASE);
  UT_ASSERT_EQUAL (mResetCallCount, 1);
  UT_ASSERT_EQUAL (mLastResetInterface, &mSbsaSerialIo);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mInstallHandle, TEST_CONTROLLER);
  UT_ASSERT_EQUAL (mInstalledInterface, &mSbsaSerialIo);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSbsaStartFallsBackToDefaultClockName (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mClockNamesStatus = EFI_NOT_FOUND;

  UT_ASSERT_NOT_EFI_ERROR (
    InvokeNotify (DeviceDiscoveryDriverBindingStart)
    );
  UT_ASSERT_EQUAL (mNodePropertyCallCount, 1);
  UT_ASSERT_EQUAL (mClockGetCallCount, 1);
  UT_ASSERT_MEM_EQUAL (mLastClockGetName, UART_CLOCK_NAME, AsciiStrSize (UART_CLOCK_NAME));
  UT_ASSERT_EQUAL (mClockSetCallCount, 1);
  UT_ASSERT_MEM_EQUAL (mLastClockSetName, UART_CLOCK_NAME, AsciiStrSize (UART_CLOCK_NAME));
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSbsaStartIgnoresMissingClockId (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mClockGetStatus = EFI_NOT_FOUND;

  UT_ASSERT_NOT_EFI_ERROR (
    InvokeNotify (DeviceDiscoveryDriverBindingStart)
    );
  UT_ASSERT_EQUAL (mClockGetCallCount, 1);
  UT_ASSERT_EQUAL (mClockSetCallCount, 0);
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSbsaStartReturnsClockSetFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mClockSetStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStart),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mClockGetCallCount, 1);
  UT_ASSERT_EQUAL (mClockSetCallCount, 1);
  UT_ASSERT_EQUAL (mMmioCallCount, 0);
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSbsaStartReturnsMmioFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMmioStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStart),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mMmioCallCount, 1);
  UT_ASSERT_EQUAL (mLastMmioRegion, 0);
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSbsaStartReturnsNotStartedWhenInitFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSbsaInitializeReturn = NULL;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStart),
    EFI_NOT_STARTED
    );
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mResetCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSbsaDbg2StartSkipsSerialIoInstall (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSerialPortConfig = NVIDIA_SERIAL_PORT_DBG2_SBSA;

  UT_ASSERT_NOT_EFI_ERROR (
    InvokeNotify (DeviceDiscoveryDriverBindingStart)
    );
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mResetCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartReturnsResetFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mResetStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStart),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mResetCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartReturnsInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStart),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mSbsaInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mResetCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUtcStartUsesTxRegionAndInstallsSerialIo (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNodeType = TestNodeUtc;
  mMmioBase = TEST_UTC_TX_BASE;

  UT_ASSERT_NOT_EFI_ERROR (
    InvokeNotify (DeviceDiscoveryDriverBindingStart)
    );
  UT_ASSERT_EQUAL (mCompatibilityCheckCount, 1);
  UT_ASSERT_EQUAL (mSingleCompatibilityCheckCount, 1);
  UT_ASSERT_MEM_EQUAL (mLastSingleCompatible, "nvidia,*-utc", AsciiStrSize ("nvidia,*-utc"));
  UT_ASSERT_EQUAL (mClockGetCallCount, 0);
  UT_ASSERT_EQUAL (mMmioCallCount, 1);
  UT_ASSERT_EQUAL (mLastMmioRegion, 1);
  UT_ASSERT_EQUAL (mUtcInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mLastUtcBaseAddress, TEST_UTC_TX_BASE);
  UT_ASSERT_EQUAL (mResetCallCount, 1);
  UT_ASSERT_EQUAL (mLastResetInterface, &mUtcSerialIo);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledInterface, &mUtcSerialIo);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUtcStartReturnsMmioFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNodeType   = TestNodeUtc;
  mMmioStatus = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStart),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mMmioCallCount, 1);
  UT_ASSERT_EQUAL (mLastMmioRegion, 1);
  UT_ASSERT_EQUAL (mUtcInitializeCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestTcuStartInstallsSerialIoWithoutMmio (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNodeType = TestNodeTcu;

  UT_ASSERT_NOT_EFI_ERROR (
    InvokeNotify (DeviceDiscoveryDriverBindingStart)
    );
  UT_ASSERT_EQUAL (mCompatibilityCheckCount, 1);
  UT_ASSERT_EQUAL (mSingleCompatibilityCheckCount, 2);
  UT_ASSERT_MEM_EQUAL (mLastSingleCompatible, "nvidia,*-tcu", AsciiStrSize ("nvidia,*-tcu"));
  UT_ASSERT_EQUAL (mClockGetCallCount, 0);
  UT_ASSERT_EQUAL (mMmioCallCount, 0);
  UT_ASSERT_EQUAL (mTcuInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mResetCallCount, 1);
  UT_ASSERT_EQUAL (mLastResetInterface, &mTcuSerialIo);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledInterface, &mTcuSerialIo);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUtcStartReturnsNotStartedWhenInitFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNodeType            = TestNodeUtc;
  mUtcInitializeReturn = NULL;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStart),
    EFI_NOT_STARTED
    );
  UT_ASSERT_EQUAL (mUtcInitializeCallCount, 1);
  UT_ASSERT_EQUAL (mResetCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnhandledPhaseReturnsSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryEnumerationCompleted,
      TEST_DRIVER_HANDLE,
      TEST_CONTROLLER,
      NULL
      )
    );
  UT_ASSERT_EQUAL (mCompatibilityCheckCount, 0);
  UT_ASSERT_EQUAL (mClockGetCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopUninstallsAndFreesSerialIo (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHandleProtocolInterface = &mSbsaSerialIo;

  UT_ASSERT_NOT_EFI_ERROR (
    InvokeNotify (DeviceDiscoveryDriverBindingStop)
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 1);
  UT_ASSERT_EQUAL (mFreedPool, &mSbsaSerialIo);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopReturnsHandleProtocolFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHandleProtocolStatus = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStop),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 0);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopReturnsUninstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mUninstallStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    InvokeNotify (DeviceDiscoveryDriverBindingStop),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 0);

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
             "Tegra UART DXE DeviceDiscoveryNotify",
             "TegraUartDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Accept SBSA supported phase when configured", "SupportedSbsa", TestSupportedAcceptsSbsaWhenConfigured, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Reject disabled SBSA supported phase", "SupportedDisabledSbsa", TestSupportedRejectsDisabledSbsa, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Reject non-SBSA serial type supported phase", "SupportedNonSbsaType", TestSupportedRejectsNonSbsaSerialType, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Reject disabled SBSA start phase", "StartDisabledSbsa", TestStartRejectsDisabledSbsa, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Reject non-SBSA serial type start phase", "StartNonSbsaType", TestStartRejectsNonSbsaSerialType, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Program SBSA clock and install Serial IO", "SbsaStartInstall", TestSbsaStartProgramsClockAndInstallsSerialIo, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Use default SBSA clock name when property is absent", "SbsaClockFallback", TestSbsaStartFallsBackToDefaultClockName, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Continue SBSA start when clock ID is absent", "SbsaMissingClockId", TestSbsaStartIgnoresMissingClockId, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return SBSA clock-set failure", "SbsaClockSetFailure", TestSbsaStartReturnsClockSetFailure, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return SBSA MMIO lookup failure", "SbsaMmioFailure", TestSbsaStartReturnsMmioFailure, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return SBSA serial init failure", "SbsaInitFailure", TestSbsaStartReturnsNotStartedWhenInitFails, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Skip Serial IO install for DBG2 SBSA", "SbsaDbg2NoInstall", TestSbsaDbg2StartSkipsSerialIoInstall, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return serial reset failure", "ResetFailure", TestStartReturnsResetFailure, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return Serial IO install failure", "InstallFailure", TestStartReturnsInstallFailure, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Use UTC TX MMIO region and install Serial IO", "UtcStartInstall", TestUtcStartUsesTxRegionAndInstallsSerialIo, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return UTC MMIO lookup failure", "UtcMmioFailure", TestUtcStartReturnsMmioFailure, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Install TCU Serial IO without MMIO lookup", "TcuStartInstall", TestTcuStartInstallsSerialIoWithoutMmio, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return UTC serial init failure", "UtcInitFailure", TestUtcStartReturnsNotStartedWhenInitFails, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return success for unhandled phase", "UnhandledPhase", TestUnhandledPhaseReturnsSuccess, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Stop phase uninstalls and frees Serial IO", "StopSuccess", TestStopUninstallsAndFreesSerialIo, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return stop HandleProtocol failure", "StopHandleFailure", TestStopReturnsHandleProtocolFailure, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return stop uninstall failure", "StopUninstallFailure", TestStopReturnsUninstallFailure, TegraUartUnitTestSetup, TegraUartUnitTestTeardown, NULL);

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
