/** @file

  Host-based unit tests for GpioBootCompleteDxe.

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
#include <Protocol/EmbeddedGpio.h>

#define UNIT_TEST_NAME     "GpioBootCompleteDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC EMBEDDED_GPIO       mGpioProtocol;
STATIC EFI_STATUS          mMatchStatus;
STATIC EFI_STATUS          mGetNodeStatus;
STATIC UINT32              mNodeCount;
STATIC UINT32              mNodeHandle;
STATIC UINT32              mGpiosProperty[3];
STATIC BOOLEAN             mGpiosPropertyPresent;
STATIC UINTN               mGetMatchingCallCount;
STATIC UINTN               mGetNodeCallCount;
STATIC UINTN               mFdtGetPropCallCount;
STATIC UINTN               mGpioSetCallCount;
STATIC EMBEDDED_GPIO_PIN   mGpioSetPin;
STATIC EMBEDDED_GPIO_MODE  mGpioSetMode;
STATIC EFI_STATUS          mGpioSetStatus;

#include "../GpioBootCompleteDxe.c"

STATIC
VOID
SetGpioProperty (
  IN UINT32  ControllerPhandle,
  IN UINT32  GpioNum
  )
{
  mGpiosProperty[0] = SwapBytes32 (ControllerPhandle);
  mGpiosProperty[1] = SwapBytes32 (GpioNum);
  mGpiosProperty[2] = 0;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mGpioProtocol, sizeof (mGpioProtocol));
  ZeroMem (mGpiosProperty, sizeof (mGpiosProperty));

  mMatchStatus          = EFI_NOT_FOUND;
  mGetNodeStatus        = EFI_SUCCESS;
  mNodeCount            = 0;
  mNodeHandle           = 0;
  mGpiosPropertyPresent = FALSE;
  mGetMatchingCallCount = 0;
  mGetNodeCallCount     = 0;
  mFdtGetPropCallCount  = 0;
  mGpioSetCallCount     = 0;
  mGpioSetPin           = 0;
  mGpioSetMode          = GPIO_MODE_INPUT;
  mGpioSetStatus        = EFI_SUCCESS;

  mGpio             = NULL;
  mGpioPin          = 0;
  mReadyToBootEvent = NULL;
}

EFI_STATUS
EFIAPI
GetMatchingEnabledDeviceTreeNodes (
  IN CONST CHAR8  *CompatibleString,
  OUT UINT32      *NodeHandleArray OPTIONAL,
  IN OUT UINT32   *NumberOfNodes
  )
{
  mGetMatchingCallCount++;
  assert_string_equal (CompatibleString, "gpio-boot-complete");
  assert_non_null (NumberOfNodes);

  if (EFI_ERROR (mMatchStatus)) {
    *NumberOfNodes = mNodeCount;
    return mMatchStatus;
  }

  assert_non_null (NodeHandleArray);
  assert_true (*NumberOfNodes >= mNodeCount);

  if (mNodeCount > 0) {
    NodeHandleArray[0] = mNodeHandle;
  }

  *NumberOfNodes = mNodeCount;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
GetDeviceTreeNode (
  IN UINT32  Handle,
  OUT VOID   **DeviceTreeBase,
  OUT INT32  *NodeOffset
  )
{
  mGetNodeCallCount++;
  assert_int_equal (Handle, mNodeHandle);
  assert_non_null (DeviceTreeBase);
  assert_non_null (NodeOffset);

  if (EFI_ERROR (mGetNodeStatus)) {
    return mGetNodeStatus;
  }

  *DeviceTreeBase = mGpiosProperty;
  *NodeOffset     = (INT32)mNodeHandle;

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
  assert_ptr_equal (Fdt, mGpiosProperty);
  assert_int_equal (NodeOffset, mNodeHandle);
  assert_string_equal (Name, "gpios");

  if (Length != NULL) {
    *Length = sizeof (mGpiosProperty);
  }

  if (!mGpiosPropertyPresent) {
    return NULL;
  }

  return mGpiosProperty;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestGpioSet (
  IN EMBEDDED_GPIO       *This,
  IN EMBEDDED_GPIO_PIN   Gpio,
  IN EMBEDDED_GPIO_MODE  Mode
  )
{
  assert_ptr_equal (This, &mGpioProtocol);

  mGpioSetPin  = Gpio;
  mGpioSetMode = Mode;
  mGpioSetCallCount++;

  return mGpioSetStatus;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
GpioBootCompleteUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  mGpioProtocol.Set = UnitTestGpioSet;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
GpioBootCompleteUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
VOID
SetValidNode (
  VOID
  )
{
  mMatchStatus          = EFI_SUCCESS;
  mNodeCount            = 1;
  mNodeHandle           = 0x23;
  mGpiosPropertyPresent = TRUE;
  SetGpioProperty (0x44, 7);
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNoNodeReturnsSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMatchStatus = EFI_NOT_FOUND;

  UT_ASSERT_NOT_EFI_ERROR (GpioBootCompleteDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 1);
  UT_ASSERT_EQUAL (mGetNodeCallCount, 0);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 0);
  UT_ASSERT_EQUAL (mGpioSetCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMatchingErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMatchStatus = EFI_BUFFER_TOO_SMALL;
  mNodeCount   = 2;

  UT_ASSERT_STATUS_EQUAL (
    GpioBootCompleteDxeInitialize (NULL, NULL),
    EFI_BUFFER_TOO_SMALL
    );
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 1);
  UT_ASSERT_EQUAL (mGetNodeCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetNodeErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  mGetNodeStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    GpioBootCompleteDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mGetNodeCallCount, 1);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMissingGpioPropertyIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  mGpiosPropertyPresent = FALSE;

  UT_ASSERT_STATUS_EQUAL (
    GpioBootCompleteDxeInitialize (NULL, NULL),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMissingGpioProtocolIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidNode ();
  MockUefiLocateProtocol (
    &gEmbeddedGpioProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );

  UT_ASSERT_STATUS_EQUAL (
    GpioBootCompleteDxeInitialize (NULL, NULL),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mReadyToBootEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCreateEventFailureIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  Event;

  Event = NULL;
  SetValidNode ();
  MockUefiLocateProtocol (
    &gEmbeddedGpioProtocolGuid,
    &mGpioProtocol,
    EFI_SUCCESS
    );
  MockUefiCreateEventEx (
    &gEfiEventReadyToBootGuid,
    &Event,
    EFI_OUT_OF_RESOURCES
    );

  UT_ASSERT_STATUS_EQUAL (
    GpioBootCompleteDxeInitialize (NULL, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (Event, NULL);
  UT_ASSERT_EQUAL (mGpioPin, GPIO (0x44, 7));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyToBootSetsGpioHigh (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  Event;

  Event = NULL;
  SetValidNode ();
  MockUefiLocateProtocol (
    &gEmbeddedGpioProtocolGuid,
    &mGpioProtocol,
    EFI_SUCCESS
    );
  MockUefiCreateEventEx (&gEfiEventReadyToBootGuid, &Event, EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (GpioBootCompleteDxeInitialize (NULL, NULL));
  UT_ASSERT_NOT_EQUAL (Event, NULL);
  UT_ASSERT_EQUAL (mReadyToBootEvent, Event);
  UT_ASSERT_EQUAL (mGpioPin, GPIO (0x44, 7));
  UT_ASSERT_EQUAL (mGpioSetCallCount, 0);

  UT_ASSERT_NOT_EFI_ERROR (gBS->SignalEvent (Event));
  UT_ASSERT_EQUAL (mGpioSetCallCount, 1);
  UT_ASSERT_EQUAL (mGpioSetPin, GPIO (0x44, 7));
  UT_ASSERT_EQUAL (mGpioSetMode, GPIO_MODE_OUTPUT_1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyToBootSetFailureLeavesEventOpen (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  Event;

  Event = NULL;
  SetValidNode ();
  mGpioSetStatus = EFI_DEVICE_ERROR;
  MockUefiLocateProtocol (
    &gEmbeddedGpioProtocolGuid,
    &mGpioProtocol,
    EFI_SUCCESS
    );
  MockUefiCreateEventEx (&gEfiEventReadyToBootGuid, &Event, EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (GpioBootCompleteDxeInitialize (NULL, NULL));
  UT_ASSERT_NOT_EFI_ERROR (gBS->SignalEvent (Event));
  UT_ASSERT_EQUAL (mGpioSetCallCount, 1);
  UT_ASSERT_EQUAL (mGpioSetPin, GPIO (0x44, 7));
  UT_ASSERT_EQUAL (mGpioSetMode, GPIO_MODE_OUTPUT_1);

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
             "GPIO Boot Complete DXE",
             "GpioBootCompleteDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Return success when no node exists",
    "NoNode",
    TestNoNodeReturnsSuccess,
    GpioBootCompleteUnitTestSetup,
    GpioBootCompleteUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return matching node errors",
    "MatchingError",
    TestMatchingErrorIsReturned,
    GpioBootCompleteUnitTestSetup,
    GpioBootCompleteUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return device tree node errors",
    "GetNodeError",
    TestGetNodeErrorIsReturned,
    GpioBootCompleteUnitTestSetup,
    GpioBootCompleteUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing GPIO property",
    "MissingGpios",
    TestMissingGpioPropertyIsReturned,
    GpioBootCompleteUnitTestSetup,
    GpioBootCompleteUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing GPIO protocol",
    "MissingGpioProtocol",
    TestMissingGpioProtocolIsReturned,
    GpioBootCompleteUnitTestSetup,
    GpioBootCompleteUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return ReadyToBoot event creation failure",
    "CreateEventFailure",
    TestCreateEventFailureIsReturned,
    GpioBootCompleteUnitTestSetup,
    GpioBootCompleteUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Set boot-complete GPIO high at ReadyToBoot",
    "ReadyToBootSetHigh",
    TestReadyToBootSetsGpioHigh,
    GpioBootCompleteUnitTestSetup,
    GpioBootCompleteUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Leave ReadyToBoot event open when GPIO set fails",
    "ReadyToBootSetFailure",
    TestReadyToBootSetFailureLeavesEventOpen,
    GpioBootCompleteUnitTestSetup,
    GpioBootCompleteUnitTestTeardown,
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
