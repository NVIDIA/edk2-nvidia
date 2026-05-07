/** @file

  Host-based unit tests for TegraControllerEnableDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "TegraControllerEnableDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif

#define TEST_CONTROLLER  ((EFI_HANDLE)(UINTN)0x1000)
#define TEST_NODE        0x4D
#define TEST_CLOCK_ID    0x18

STATIC EFI_STATUS   mCompatibilityStatus;
STATIC EFI_STATUS   mGetClockIdStatus;
STATIC EFI_STATUS   mSetClockFreqStatus;
STATIC UINTN        mCompatibilityCallCount;
STATIC UINTN        mGetClockIdCallCount;
STATIC UINTN        mSetClockFreqCallCount;
STATIC CONST CHAR8  *mLastCompatibility;
STATIC CONST CHAR8  *mLastGetClockName;
STATIC CONST CHAR8  *mLastSetClockName;
STATIC UINT64       mLastSetClockFreq;

#include "../TegraControllerEnableDxe.c"

EFI_STATUS
EFIAPI
DeviceTreeCheckNodeSingleCompatibility (
  IN CONST CHAR8  *Compatible,
  IN INT32        NodeOffset
  )
{
  mCompatibilityCallCount++;
  mLastCompatibility = Compatible;

  assert_int_equal (NodeOffset, TEST_NODE);
  assert_non_null (Compatible);

  return mCompatibilityStatus;
}

EFI_STATUS
DeviceDiscoveryGetClockId (
  IN  EFI_HANDLE   ControllerHandle,
  IN  CONST CHAR8  *ClockName,
  OUT UINT32       *ClockId
  )
{
  mGetClockIdCallCount++;
  mLastGetClockName = ClockName;

  assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);
  assert_non_null (ClockName);
  assert_non_null (ClockId);

  if (!EFI_ERROR (mGetClockIdStatus)) {
    *ClockId = TEST_CLOCK_ID;
  }

  return mGetClockIdStatus;
}

EFI_STATUS
DeviceDiscoverySetClockFreq (
  IN EFI_HANDLE   ControllerHandle,
  IN CONST CHAR8  *ClockName,
  IN UINT64       Frequency
  )
{
  mSetClockFreqCallCount++;
  mLastSetClockName = ClockName;
  mLastSetClockFreq = Frequency;

  assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);
  assert_non_null (ClockName);

  return mSetClockFreqStatus;
}

STATIC
VOID
ResetTegraControllerEnableState (
  VOID
  )
{
  mCompatibilityStatus    = EFI_SUCCESS;
  mGetClockIdStatus       = EFI_SUCCESS;
  mSetClockFreqStatus     = EFI_SUCCESS;
  mCompatibilityCallCount = 0;
  mGetClockIdCallCount    = 0;
  mSetClockFreqCallCount  = 0;
  mLastCompatibility      = NULL;
  mLastGetClockName       = NULL;
  mLastSetClockName       = NULL;
  mLastSetClockFreq       = 0;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TegraControllerEnableUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTegraControllerEnableState ();
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDiscoveryConfigHasExpectedEnablePolicy (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_TRUE (gDeviceDiscoverDriverConfig.AutoEnableClocks);
  UT_ASSERT_TRUE (gDeviceDiscoverDriverConfig.AutoResetModule);
  UT_ASSERT_TRUE (gDeviceDiscoverDriverConfig.AutoDeassertPg);
  UT_ASSERT_TRUE (gDeviceDiscoverDriverConfig.SkipEdkiiNondiscoverableInstall);
  UT_ASSERT_TRUE (gDeviceDiscoverDriverConfig.SkipAutoDeinitControllerOnExitBootServices);
  UT_ASSERT_EQUAL (AsciiStrCmp (gDeviceCompatibilityMap[0].Compatibility, "nvidia,gv11b"), 0);
  UT_ASSERT_EQUAL (AsciiStrCmp (gDeviceCompatibilityMap[3].Compatibility, "nvidia,*-soc-hwpm"), 0);
  UT_ASSERT_NOT_NULL (gDeviceCompatibilityMap[6].DeviceType);
  UT_ASSERT_TRUE (gDeviceCompatibilityMap[7].Compatibility == NULL);
  UT_ASSERT_TRUE (gDeviceCompatibilityMap[7].DeviceType == NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNotifyIgnoresUnhandledPhase (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_DEVICE_TREE_NODE_PROTOCOL  Node;

  Node.NodeOffset = TEST_NODE;

  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverStart,
      NULL,
      TEST_CONTROLLER,
      &Node
      )
    );
  UT_ASSERT_EQUAL (mCompatibilityCallCount, 0);
  UT_ASSERT_EQUAL (mGetClockIdCallCount, 0);
  UT_ASSERT_EQUAL (mSetClockFreqCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNotifyBindingStartAllowsNullDeviceTreeNode (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      NULL,
      TEST_CONTROLLER,
      NULL
      )
    );
  UT_ASSERT_EQUAL (mCompatibilityCallCount, 0);
  UT_ASSERT_EQUAL (mGetClockIdCallCount, 0);
  UT_ASSERT_EQUAL (mSetClockFreqCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNotifyBindingStartSkipsNonHwpmNode (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_DEVICE_TREE_NODE_PROTOCOL  Node;

  Node.NodeOffset      = TEST_NODE;
  mCompatibilityStatus = EFI_NOT_FOUND;

  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      NULL,
      TEST_CONTROLLER,
      &Node
      )
    );
  UT_ASSERT_EQUAL (mCompatibilityCallCount, 1);
  UT_ASSERT_EQUAL (AsciiStrCmp (mLastCompatibility, "nvidia,*-soc-hwpm"), 0);
  UT_ASSERT_EQUAL (mGetClockIdCallCount, 0);
  UT_ASSERT_EQUAL (mSetClockFreqCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNotifyBindingStartSkipsSetWhenClockLookupFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_DEVICE_TREE_NODE_PROTOCOL  Node;

  Node.NodeOffset   = TEST_NODE;
  mGetClockIdStatus = EFI_NOT_FOUND;

  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      NULL,
      TEST_CONTROLLER,
      &Node
      )
    );
  UT_ASSERT_EQUAL (mCompatibilityCallCount, 1);
  UT_ASSERT_EQUAL (mGetClockIdCallCount, 1);
  UT_ASSERT_EQUAL (AsciiStrCmp (mLastGetClockName, "la"), 0);
  UT_ASSERT_EQUAL (mSetClockFreqCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNotifyBindingStartSetsHwpmLaClock (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_DEVICE_TREE_NODE_PROTOCOL  Node;

  Node.NodeOffset = TEST_NODE;

  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      NULL,
      TEST_CONTROLLER,
      &Node
      )
    );
  UT_ASSERT_EQUAL (mCompatibilityCallCount, 1);
  UT_ASSERT_EQUAL (mGetClockIdCallCount, 1);
  UT_ASSERT_EQUAL (mSetClockFreqCallCount, 1);
  UT_ASSERT_EQUAL (AsciiStrCmp (mLastSetClockName, "la"), 0);
  UT_ASSERT_EQUAL (mLastSetClockFreq, 625000000);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNotifyBindingStartConsumesSetClockFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_DEVICE_TREE_NODE_PROTOCOL  Node;

  Node.NodeOffset     = TEST_NODE;
  mSetClockFreqStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      NULL,
      TEST_CONTROLLER,
      &Node
      )
    );
  UT_ASSERT_EQUAL (mCompatibilityCallCount, 1);
  UT_ASSERT_EQUAL (mGetClockIdCallCount, 1);
  UT_ASSERT_EQUAL (mSetClockFreqCallCount, 1);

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
             "TegraControllerEnableDxe",
             "Drivers.TegraControllerEnableDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Expose expected discovery config",
    "DiscoveryConfig",
    TestDiscoveryConfigHasExpectedEnablePolicy,
    TegraControllerEnableUnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Ignore unhandled discovery phases",
    "UnhandledPhase",
    TestNotifyIgnoresUnhandledPhase,
    TegraControllerEnableUnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Allow null device tree node",
    "NullDeviceTreeNode",
    TestNotifyBindingStartAllowsNullDeviceTreeNode,
    TegraControllerEnableUnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip non-HWPM nodes",
    "NonHwpmNode",
    TestNotifyBindingStartSkipsNonHwpmNode,
    TegraControllerEnableUnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip frequency set when clock lookup fails",
    "ClockLookupFailure",
    TestNotifyBindingStartSkipsSetWhenClockLookupFails,
    TegraControllerEnableUnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Set HWPM LA clock frequency",
    "SetHwpmLaClock",
    TestNotifyBindingStartSetsHwpmLaClock,
    TegraControllerEnableUnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Consume HWPM LA clock set failure",
    "SetHwpmLaClockFailure",
    TestNotifyBindingStartConsumesSetClockFailure,
    TegraControllerEnableUnitTestSetup,
    NULL,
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
