/** @file

  Host-based unit tests for UphyConfigurationDxe.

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
#include <HostBasedTestStubLib/HobStubLib.h>
#include <HostBasedTestStubLib/PcdStubLib.h>
#include <HostBasedTestStubLib/TegraPlatformInfoStubLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/EmbeddedGpio.h>
#include <TH500/TH500Definitions.h>
#include <TH500/TH500MB1Configuration.h>

#define UNIT_TEST_NAME     "UphyConfigurationDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_MAX_NODES     4
#define TEST_MAX_GPIO_SET  12
#define TEST_MAX_STALLS    4

typedef struct {
  EFI_HOB_GUID_TYPE               Hob;
  TEGRABL_EARLY_BOOT_VARIABLES    Data[TEGRABL_SOC_MAX_SOCKETS];
} TEST_TH500_EBV_HOB;

typedef struct {
  UINT32     Handle;
  BOOLEAN    GpioPresent;
  UINT32     GpioProperty[2];
  BOOLEAN    HwInstancePresent;
  UINT32     HwInstanceProperty[1];
} TEST_DT_NODE;

typedef struct {
  EMBEDDED_GPIO_PIN     Pin;
  EMBEDDED_GPIO_MODE    Mode;
} TEST_GPIO_SET_CALL;

STATIC TEST_TH500_EBV_HOB  mTh500Hob;
STATIC EMBEDDED_GPIO       mGpioProtocol;
STATIC EFI_STATUS          mConfigFirstStatus;
STATIC EFI_STATUS          mConfigSecondStatus;
STATIC UINT32              mConfigNodeCount;
STATIC TEST_DT_NODE        mConfigNodes[TEST_MAX_NODES];
STATIC EFI_STATUS          mApplyFirstStatus;
STATIC EFI_STATUS          mApplySecondStatus;
STATIC UINT32              mApplyNodeCount;
STATIC TEST_DT_NODE        mApplyNodes[TEST_MAX_NODES];
STATIC EFI_STATUS          mGetNodeStatus;
STATIC UINTN               mConfigMatchCallCount;
STATIC UINTN               mApplyMatchCallCount;
STATIC UINTN               mGetNodeCallCount;
STATIC UINTN               mFdtGetPropCallCount;
STATIC UINTN               mGpioGetModeCallCount;
STATIC EFI_STATUS          mGpioGetModeStatus;
STATIC EMBEDDED_GPIO_MODE  mGpioGetModes[TEST_MAX_NODES];
STATIC UINTN               mGpioSetCallCount;
STATIC TEST_GPIO_SET_CALL  mGpioSetCalls[TEST_MAX_GPIO_SET];
STATIC UINTN               mGpioSetFailOnCall;
STATIC EFI_STATUS          mGpioSetFailStatus;
STATIC UINTN               mStallCallCount;
STATIC UINTN               mStallDelays[TEST_MAX_STALLS];

#include "../UphyConfigurationDxe.c"

STATIC
VOID
InitTh500Hob (
  VOID
  )
{
  ZeroMem (&mTh500Hob, sizeof (mTh500Hob));
  mTh500Hob.Hob.Header.HobType   = EFI_HOB_TYPE_GUID_EXTENSION;
  mTh500Hob.Hob.Header.HobLength = sizeof (mTh500Hob);
  CopyGuid (&mTh500Hob.Hob.Name, &gNVIDIATH500MB1DataGuid);
}

STATIC
VOID
SetUphyConfig (
  IN UINT32  SocketId,
  IN UINT32  UphyId,
  IN UINT8   Value
  )
{
  mTh500Hob.Data[0].Data.Mb1Data.UphyConfig.UphyConfig[SocketId][UphyId] = Value;
}

STATIC
VOID
SetNodeGpio (
  IN OUT TEST_DT_NODE  *Node,
  IN     UINT32        ControllerPhandle,
  IN     UINT32        GpioNum
  )
{
  Node->GpioPresent     = TRUE;
  Node->GpioProperty[0] = SwapBytes32 (ControllerPhandle);
  Node->GpioProperty[1] = SwapBytes32 (GpioNum);
}

STATIC
VOID
SetNodeHwInstance (
  IN OUT TEST_DT_NODE  *Node,
  IN     UINT32        SocketId,
  IN     UINT32        UphyId
  )
{
  Node->HwInstancePresent     = TRUE;
  Node->HwInstanceProperty[0] = SwapBytes32 (((SocketId & 0xF) << 4) | (UphyId & 0xF));
}

STATIC
VOID
SetConfigNode (
  IN UINT32  Index,
  IN UINT32  Handle,
  IN UINT32  ControllerPhandle,
  IN UINT32  GpioNum,
  IN UINT32  SocketId,
  IN UINT32  UphyId
  )
{
  mConfigNodes[Index].Handle = Handle;
  SetNodeGpio (&mConfigNodes[Index], ControllerPhandle, GpioNum);
  SetNodeHwInstance (&mConfigNodes[Index], SocketId, UphyId);
}

STATIC
VOID
SetApplyNode (
  IN UINT32  Index,
  IN UINT32  Handle,
  IN UINT32  ControllerPhandle,
  IN UINT32  GpioNum
  )
{
  mApplyNodes[Index].Handle = Handle;
  SetNodeGpio (&mApplyNodes[Index], ControllerPhandle, GpioNum);
}

STATIC
VOID
SetValidConfigAndApplyNodes (
  VOID
  )
{
  mConfigFirstStatus  = EFI_BUFFER_TOO_SMALL;
  mConfigSecondStatus = EFI_SUCCESS;
  mConfigNodeCount    = 1;
  SetConfigNode (0, 0x10, 0x44, 7, 0, 1);

  mApplyFirstStatus  = EFI_BUFFER_TOO_SMALL;
  mApplySecondStatus = EFI_SUCCESS;
  mApplyNodeCount    = 1;
  SetApplyNode (0, 0x20, 0x55, 8);
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mGpioProtocol, sizeof (mGpioProtocol));
  ZeroMem (mConfigNodes, sizeof (mConfigNodes));
  ZeroMem (mApplyNodes, sizeof (mApplyNodes));
  ZeroMem (mGpioGetModes, sizeof (mGpioGetModes));
  ZeroMem (mGpioSetCalls, sizeof (mGpioSetCalls));
  ZeroMem (mStallDelays, sizeof (mStallDelays));

  InitTh500Hob ();
  mConfigFirstStatus    = EFI_NOT_FOUND;
  mConfigSecondStatus   = EFI_SUCCESS;
  mConfigNodeCount      = 0;
  mApplyFirstStatus     = EFI_NOT_FOUND;
  mApplySecondStatus    = EFI_SUCCESS;
  mApplyNodeCount       = 0;
  mGetNodeStatus        = EFI_SUCCESS;
  mConfigMatchCallCount = 0;
  mApplyMatchCallCount  = 0;
  mGetNodeCallCount     = 0;
  mFdtGetPropCallCount  = 0;
  mGpioGetModeCallCount = 0;
  mGpioGetModeStatus    = EFI_SUCCESS;
  mGpioSetCallCount     = 0;
  mGpioSetFailOnCall    = 0;
  mGpioSetFailStatus    = EFI_SUCCESS;
  mStallCallCount       = 0;
}

STATIC
EFI_STATUS
EFIAPI
MockGpioGetMode (
  IN  EMBEDDED_GPIO       *This,
  IN  EMBEDDED_GPIO_PIN   Gpio,
  OUT EMBEDDED_GPIO_MODE  *Mode
  )
{
  assert_ptr_equal (This, &mGpioProtocol);
  assert_non_null (Mode);
  assert_true (mGpioGetModeCallCount < ARRAY_SIZE (mGpioGetModes));

  if (EFI_ERROR (mGpioGetModeStatus)) {
    return mGpioGetModeStatus;
  }

  *Mode = mGpioGetModes[mGpioGetModeCallCount];
  mGpioGetModeCallCount++;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockGpioSet (
  IN EMBEDDED_GPIO       *This,
  IN EMBEDDED_GPIO_PIN   Gpio,
  IN EMBEDDED_GPIO_MODE  Mode
  )
{
  assert_ptr_equal (This, &mGpioProtocol);
  assert_true (mGpioSetCallCount < ARRAY_SIZE (mGpioSetCalls));

  mGpioSetCalls[mGpioSetCallCount].Pin  = Gpio;
  mGpioSetCalls[mGpioSetCallCount].Mode = Mode;
  mGpioSetCallCount++;

  if ((mGpioSetFailOnCall != 0) && (mGpioSetCallCount == mGpioSetFailOnCall)) {
    return mGpioSetFailStatus;
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockStall (
  IN UINTN  Microseconds
  )
{
  assert_true (mStallCallCount < ARRAY_SIZE (mStallDelays));

  mStallDelays[mStallCallCount] = Microseconds;
  mStallCallCount++;

  return EFI_SUCCESS;
}

STATIC
TEST_DT_NODE *
FindNode (
  IN UINT32  Handle
  )
{
  UINT32  Index;

  for (Index = 0; Index < mConfigNodeCount; Index++) {
    if (mConfigNodes[Index].Handle == Handle) {
      return &mConfigNodes[Index];
    }
  }

  for (Index = 0; Index < mApplyNodeCount; Index++) {
    if (mApplyNodes[Index].Handle == Handle) {
      return &mApplyNodes[Index];
    }
  }

  return NULL;
}

EFI_STATUS
EFIAPI
GetMatchingEnabledDeviceTreeNodes (
  IN CONST CHAR8  *CompatibleString,
  OUT UINT32      *NodeHandleArray OPTIONAL,
  IN OUT UINT32   *NumberOfNodes
  )
{
  UINT32  Index;

  assert_non_null (CompatibleString);
  assert_non_null (NumberOfNodes);

  if (AsciiStrCmp (CompatibleString, "nvidia,th500-uphy-configuration") == 0) {
    mConfigMatchCallCount++;
    *NumberOfNodes = mConfigNodeCount;
    if (NodeHandleArray == NULL) {
      return mConfigFirstStatus;
    }

    if (EFI_ERROR (mConfigSecondStatus)) {
      return mConfigSecondStatus;
    }

    for (Index = 0; Index < mConfigNodeCount; Index++) {
      NodeHandleArray[Index] = mConfigNodes[Index].Handle;
    }

    return mConfigSecondStatus;
  }

  assert_string_equal (CompatibleString, "nvidia,th500-uphy-configuration-apply");
  mApplyMatchCallCount++;
  *NumberOfNodes = mApplyNodeCount;
  if (NodeHandleArray == NULL) {
    return mApplyFirstStatus;
  }

  if (EFI_ERROR (mApplySecondStatus)) {
    return mApplySecondStatus;
  }

  for (Index = 0; Index < mApplyNodeCount; Index++) {
    NodeHandleArray[Index] = mApplyNodes[Index].Handle;
  }

  return mApplySecondStatus;
}

EFI_STATUS
EFIAPI
GetDeviceTreeNode (
  IN UINT32  Handle,
  OUT VOID   **DeviceTreeBase,
  OUT INT32  *NodeOffset
  )
{
  TEST_DT_NODE  *Node;

  mGetNodeCallCount++;
  assert_non_null (DeviceTreeBase);
  assert_non_null (NodeOffset);

  if (EFI_ERROR (mGetNodeStatus)) {
    return mGetNodeStatus;
  }

  Node = FindNode (Handle);
  assert_non_null (Node);

  *DeviceTreeBase = Node;
  *NodeOffset     = (INT32)Handle;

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
  CONST TEST_DT_NODE  *Node;

  mFdtGetPropCallCount++;
  assert_non_null (Fdt);
  assert_non_null (Name);

  Node = (CONST TEST_DT_NODE *)Fdt;
  assert_int_equal (NodeOffset, Node->Handle);

  if (AsciiStrCmp (Name, "gpio") == 0) {
    if (Length != NULL) {
      *Length = sizeof (Node->GpioProperty);
    }

    if (!Node->GpioPresent) {
      return NULL;
    }

    return Node->GpioProperty;
  }

  assert_string_equal (Name, "nvidia,hw-instance-id");
  if (Length != NULL) {
    *Length = sizeof (Node->HwInstanceProperty);
  }

  if (!Node->HwInstancePresent) {
    return NULL;
  }

  return Node->HwInstanceProperty;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
UphyUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiPcdClear ();
  UefiBootServicesTableInit ();

  MockLibPcdGet32 (_PCD_TOKEN_PcdTegraMaxSockets, TEGRABL_SOC_MAX_SOCKETS);
  gBS->Stall            = MockStall;
  mGpioProtocol.GetMode = MockGpioGetMode;
  mGpioProtocol.Set     = MockGpioSet;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
UphyUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
  UefiPcdClear ();
}

STATIC
VOID
ExpectTh500WithGpio (
  VOID
  )
{
  MockTegraGetChipID (TH500_CHIP_ID);
  MockGetFirstGuidHob (&gNVIDIATH500MB1DataGuid, &mTh500Hob.Hob);
  MockUefiLocateProtocol (
    &gEmbeddedGpioProtocolGuid,
    &mGpioProtocol,
    EFI_SUCCESS
    );
}

STATIC
VOID
ExpectCompletionInstall (
  IN EFI_STATUS  Status
  )
{
  VOID  *InstalledProtocol;

  InstalledProtocol = (VOID *)1;
  MockInstallMultipleProtocolInterfaces (
    Status,
    &gNVIDIAUphyConfigurationCompleteGuid,
    &InstalledProtocol,
    NULL
    );
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNonTh500SkipsConfigurationAndInstallsCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockTegraGetChipID (0);
  ExpectCompletionInstall (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (UphyConfigurationDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mConfigMatchCallCount, 0);
  UT_ASSERT_EQUAL (mApplyMatchCallCount, 0);
  UT_ASSERT_EQUAL (mGpioSetCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCompletionInstallFailureIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockTegraGetChipID (0);
  ExpectCompletionInstall (EFI_DEVICE_ERROR);

  UT_ASSERT_STATUS_EQUAL (
    UphyConfigurationDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMissingGpioProtocolReturnsError (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockTegraGetChipID (TH500_CHIP_ID);
  MockGetFirstGuidHob (&gNVIDIATH500MB1DataGuid, &mTh500Hob.Hob);
  MockUefiLocateProtocol (&gEmbeddedGpioProtocolGuid, NULL, EFI_NOT_FOUND);

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mConfigMatchCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNoConfigNodesInstallsCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectTh500WithGpio ();
  ExpectCompletionInstall (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (UphyConfigurationDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mConfigMatchCallCount, 1);
  UT_ASSERT_EQUAL (mApplyMatchCallCount, 0);
  UT_ASSERT_EQUAL (mGpioSetCallCount, 0);
  UT_ASSERT_EQUAL (mStallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestApplyNodesMissingSkipsConfiguration (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mConfigFirstStatus  = EFI_BUFFER_TOO_SMALL;
  mConfigSecondStatus = EFI_SUCCESS;
  mConfigNodeCount    = 1;
  SetConfigNode (0, 0x10, 0x44, 7, 0, 1);
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_X16);

  ExpectTh500WithGpio ();
  ExpectCompletionInstall (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (UphyConfigurationDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mConfigMatchCallCount, 2);
  UT_ASSERT_EQUAL (mApplyMatchCallCount, 1);
  UT_ASSERT_EQUAL (mGetNodeCallCount, 0);
  UT_ASSERT_EQUAL (mGpioGetModeCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMatchingConfigSecondCallErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mConfigFirstStatus  = EFI_BUFFER_TOO_SMALL;
  mConfigSecondStatus = EFI_DEVICE_ERROR;
  mConfigNodeCount    = 1;

  ExpectTh500WithGpio ();

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mConfigMatchCallCount, 2);
  UT_ASSERT_EQUAL (mApplyMatchCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMatchingApplySecondCallErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  mApplySecondStatus = EFI_DEVICE_ERROR;

  ExpectTh500WithGpio ();

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mConfigMatchCallCount, 2);
  UT_ASSERT_EQUAL (mApplyMatchCallCount, 2);
  UT_ASSERT_EQUAL (mGetNodeCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestX16AlreadyConfiguredDoesNotPulseApplyGpios (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_X16);
  mGpioGetModes[0] = GPIO_MODE_OUTPUT_0;

  ExpectTh500WithGpio ();
  ExpectCompletionInstall (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (UphyConfigurationDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mGpioGetModeCallCount, 1);
  UT_ASSERT_EQUAL (mGpioSetCallCount, 0);
  UT_ASSERT_EQUAL (mStallCallCount, 0);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestX16ChangeSetsConfigAndPulsesApplyGpios (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  SetConfigNode (0, 0x10, 0x44, 7, 2, 3);
  mApplyNodeCount = 2;
  SetApplyNode (1, 0x21, 0x56, 9);
  SetUphyConfig (2, 3, UPHY_LANE_BIFURCATION_X16);
  mGpioGetModes[0] = GPIO_MODE_INPUT;

  ExpectTh500WithGpio ();
  ExpectCompletionInstall (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (UphyConfigurationDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mGpioGetModeCallCount, 1);
  UT_ASSERT_EQUAL (mGpioSetCallCount, 5);
  UT_ASSERT_EQUAL (mGpioSetCalls[0].Pin, GPIO (0x44, 7));
  UT_ASSERT_EQUAL (mGpioSetCalls[0].Mode, GPIO_MODE_OUTPUT_0);
  UT_ASSERT_EQUAL (mGpioSetCalls[1].Pin, GPIO (0x55, 8));
  UT_ASSERT_EQUAL (mGpioSetCalls[1].Mode, GPIO_MODE_OUTPUT_0);
  UT_ASSERT_EQUAL (mGpioSetCalls[2].Pin, GPIO (0x56, 9));
  UT_ASSERT_EQUAL (mGpioSetCalls[2].Mode, GPIO_MODE_OUTPUT_0);
  UT_ASSERT_EQUAL (mGpioSetCalls[3].Pin, GPIO (0x55, 8));
  UT_ASSERT_EQUAL (mGpioSetCalls[3].Mode, GPIO_MODE_OUTPUT_1);
  UT_ASSERT_EQUAL (mGpioSetCalls[4].Pin, GPIO (0x56, 9));
  UT_ASSERT_EQUAL (mGpioSetCalls[4].Mode, GPIO_MODE_OUTPUT_1);
  UT_ASSERT_EQUAL (mStallCallCount, 2);
  UT_ASSERT_EQUAL (mStallDelays[0], UPHY_LANE_BIFURCATION_DELAY_OFF);
  UT_ASSERT_EQUAL (mStallDelays[1], UPHY_LANE_BIFURCATION_DELAY_ON);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestTwoByEightChangeSetsGpioHighAndPulsesApplyGpio (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_2X8);
  mGpioGetModes[0] = GPIO_MODE_OUTPUT_0;

  ExpectTh500WithGpio ();
  ExpectCompletionInstall (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (UphyConfigurationDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mGpioSetCallCount, 3);
  UT_ASSERT_EQUAL (mGpioSetCalls[0].Pin, GPIO (0x44, 7));
  UT_ASSERT_EQUAL (mGpioSetCalls[0].Mode, GPIO_MODE_OUTPUT_1);
  UT_ASSERT_EQUAL (mGpioSetCalls[1].Pin, GPIO (0x55, 8));
  UT_ASSERT_EQUAL (mGpioSetCalls[1].Mode, GPIO_MODE_OUTPUT_0);
  UT_ASSERT_EQUAL (mGpioSetCalls[2].Pin, GPIO (0x55, 8));
  UT_ASSERT_EQUAL (mGpioSetCalls[2].Mode, GPIO_MODE_OUTPUT_1);
  UT_ASSERT_EQUAL (mStallCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnsupportedUphyConfigSkipsGpioOperations (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  SetUphyConfig (0, 1, 4);

  ExpectTh500WithGpio ();
  ExpectCompletionInstall (EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (UphyConfigurationDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mGpioGetModeCallCount, 0);
  UT_ASSERT_EQUAL (mGpioSetCallCount, 0);
  UT_ASSERT_EQUAL (mStallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetConfigNodeErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_X16);
  mGetNodeStatus = EFI_DEVICE_ERROR;

  ExpectTh500WithGpio ();

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mGetNodeCallCount, 1);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMissingConfigGpioPropertyIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  mConfigNodes[0].GpioPresent = FALSE;
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_X16);

  ExpectTh500WithGpio ();

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMissingHwInstancePropertyIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  mConfigNodes[0].HwInstancePresent = FALSE;
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_X16);

  ExpectTh500WithGpio ();

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGpioGetModeErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_X16);
  mGpioGetModeStatus = EFI_DEVICE_ERROR;

  ExpectTh500WithGpio ();

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mGpioSetCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigGpioSetErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_2X8);
  mGpioGetModes[0]   = GPIO_MODE_OUTPUT_0;
  mGpioSetFailOnCall = 1;
  mGpioSetFailStatus = EFI_DEVICE_ERROR;

  ExpectTh500WithGpio ();

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mGpioSetCallCount, 1);
  UT_ASSERT_EQUAL (mStallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMissingApplyGpioPropertyIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_X16);
  mGpioGetModes[0]           = GPIO_MODE_INPUT;
  mApplyNodes[0].GpioPresent = FALSE;

  ExpectTh500WithGpio ();

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mGpioSetCallCount, 1);
  UT_ASSERT_EQUAL (mStallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestApplyGpioSetErrorIsReturned (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetValidConfigAndApplyNodes ();
  SetUphyConfig (0, 1, UPHY_LANE_BIFURCATION_X16);
  mGpioGetModes[0]   = GPIO_MODE_INPUT;
  mGpioSetFailOnCall = 2;
  mGpioSetFailStatus = EFI_DEVICE_ERROR;

  ExpectTh500WithGpio ();

  UT_EXPECT_ASSERT_FAILURE (
    UphyConfigurationDxeInitialize (NULL, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mGpioSetCallCount, 2);
  UT_ASSERT_EQUAL (mStallCallCount, 0);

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
             "UPHY Configuration DXE",
             "UphyConfigurationDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Skip TH500 configuration on other chips and install completion protocol",
    "NonTh500Skip",
    TestNonTh500SkipsConfigurationAndInstallsCompletion,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return completion protocol install failure",
    "CompletionInstallFailure",
    TestCompletionInstallFailureIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing GPIO protocol failure",
    "MissingGpioProtocol",
    TestMissingGpioProtocolReturnsError,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install completion protocol when no TH500 config nodes exist",
    "NoConfigNodes",
    TestNoConfigNodesInstallsCompletion,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip configuration when apply nodes are absent",
    "NoApplyNodes",
    TestApplyNodesMissingSkipsConfiguration,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return config node second enumeration error",
    "ConfigSecondEnumerationError",
    TestMatchingConfigSecondCallErrorIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return apply node second enumeration error",
    "ApplySecondEnumerationError",
    TestMatchingApplySecondCallErrorIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Do not pulse apply GPIOs when X16 mode already matches",
    "X16AlreadyConfigured",
    TestX16AlreadyConfiguredDoesNotPulseApplyGpios,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Set X16 config GPIO low and pulse apply GPIOs when mode changes",
    "X16Change",
    TestX16ChangeSetsConfigAndPulsesApplyGpios,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Set 2x8 config GPIO high and pulse apply GPIO when mode changes",
    "TwoByEightChange",
    TestTwoByEightChangeSetsGpioHighAndPulsesApplyGpio,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip unsupported UPHY config values",
    "UnsupportedUphyConfig",
    TestUnsupportedUphyConfigSkipsGpioOperations,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return config device tree node lookup error",
    "ConfigGetNodeError",
    TestGetConfigNodeErrorIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing config GPIO property",
    "MissingConfigGpio",
    TestMissingConfigGpioPropertyIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing UPHY hardware instance property",
    "MissingHwInstance",
    TestMissingHwInstancePropertyIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return GPIO GetMode failure",
    "GpioGetModeFailure",
    TestGpioGetModeErrorIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return config GPIO Set failure",
    "ConfigGpioSetFailure",
    TestConfigGpioSetErrorIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing apply GPIO property after config changes",
    "MissingApplyGpio",
    TestMissingApplyGpioPropertyIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return apply GPIO Set failure before delays",
    "ApplyGpioSetFailure",
    TestApplyGpioSetErrorIsReturned,
    UphyUnitTestSetup,
    UphyUnitTestTeardown,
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
