/** @file

  Host-based unit tests for ServerPowerControlDxe.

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
#include <Protocol/BpmpIpc.h>

#define UNIT_TEST_NAME     "ServerPowerControlDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define UNIT_TEST_MAX_NODES     4
#define UNIT_TEST_MAX_REQUESTS  12
#define TEST_DTB_BASE           ((VOID *)0x90000000)

typedef struct {
  UINT32    Command;
  UINT32    SubCommand;
} UNIT_TEST_ABI_PACKET;

typedef struct {
  UINT32    Command;
  UINT32    ControlId;
  UINT32    BypassStatus;
} UNIT_TEST_COMMAND_PACKET;

typedef struct {
  UINTN     Size;
  UINT32    BpmpPhandle;
  UINT32    MessageRequest;
  UINT32    Word[3];
} UNIT_TEST_BPMP_REQUEST;

STATIC NVIDIA_BPMP_IPC_PROTOCOL  mBpmpIpcProtocol;
STATIC EFI_STATUS                mBpmpCommunicateStatus;
STATIC UINTN                     mBpmpCommunicateCallCount;
STATIC UNIT_TEST_BPMP_REQUEST    mBpmpRequests[UNIT_TEST_MAX_REQUESTS];

STATIC EFI_STATUS  mMatchStatus;
STATIC EFI_STATUS  mSecondMatchStatus;
STATIC EFI_STATUS  mGetNodeStatus;
STATIC UINT32      mNodeCount;
STATIC UINT32      mNodeHandles[UNIT_TEST_MAX_NODES];
STATIC UINT32      mNodePhandles[UNIT_TEST_MAX_NODES];
STATIC UINT32      mNodeProperty[UNIT_TEST_MAX_NODES];
STATIC BOOLEAN     mBpmpPropertyPresent;
STATIC INT32       mBpmpPropertyLength;
STATIC UINTN       mGetMatchingCallCount;
STATIC UINTN       mGetNodeCallCount;
STATIC UINTN       mFdtGetPropCallCount;

#include "../ServerPowerControlDxe.c"

STATIC
VOID
ResetTestState (
  VOID
  )
{
  UINTN  Index;

  ZeroMem (&mBpmpIpcProtocol, sizeof (mBpmpIpcProtocol));
  ZeroMem (mBpmpRequests, sizeof (mBpmpRequests));
  ZeroMem (mNodeHandles, sizeof (mNodeHandles));
  ZeroMem (mNodePhandles, sizeof (mNodePhandles));
  ZeroMem (mNodeProperty, sizeof (mNodeProperty));

  mBpmpIpcProtocol.Communicate = NULL;
  mBpmpCommunicateStatus       = EFI_SUCCESS;
  mBpmpCommunicateCallCount    = 0;
  mMatchStatus                 = EFI_NOT_FOUND;
  mSecondMatchStatus           = EFI_SUCCESS;
  mGetNodeStatus               = EFI_SUCCESS;
  mNodeCount                   = 0;
  mBpmpPropertyPresent         = TRUE;
  mBpmpPropertyLength          = sizeof (UINT32);
  mGetMatchingCallCount        = 0;
  mGetNodeCallCount            = 0;
  mFdtGetPropCallCount         = 0;

  for (Index = 0; Index < ARRAY_SIZE (mNodeHandles); Index++) {
    mNodeHandles[Index]  = (UINT32)(0x40 + Index);
    mNodePhandles[Index] = (UINT32)(0x100 + Index);
    mNodeProperty[Index] = SwapBytes32 (mNodePhandles[Index]);
  }

  ZeroMem (&mServerPowerControlProtocol, sizeof (mServerPowerControlProtocol));
}

STATIC
VOID
SetDeviceTreeNodes (
  IN UINT32  NodeCount
  )
{
  assert_true (NodeCount <= ARRAY_SIZE (mNodeHandles));

  mMatchStatus = EFI_BUFFER_TOO_SMALL;
  mNodeCount   = NodeCount;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
ServerPowerControlUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
ServerPowerControlUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
EFI_STATUS
EFIAPI
UnitTestBpmpCommunicate (
  IN  NVIDIA_BPMP_IPC_PROTOCOL   *This,
  IN  OUT NVIDIA_BPMP_IPC_TOKEN  *Token OPTIONAL,
  IN  UINT32                     BpmpPhandle,
  IN  UINT32                     MessageRequest,
  IN  VOID                       *TxData,
  IN  UINTN                      TxDataSize,
  OUT VOID                       *RxData,
  IN  UINTN                      RxDataSize,
  IN  INT32                      *MessageError OPTIONAL
  )
{
  UNIT_TEST_BPMP_REQUEST  *Request;
  UINTN                   Index;

  assert_ptr_equal (This, &mBpmpIpcProtocol);
  assert_null (Token);
  assert_non_null (TxData);
  assert_null (RxData);
  assert_int_equal (RxDataSize, 0);
  assert_null (MessageError);
  assert_true (mBpmpCommunicateCallCount < ARRAY_SIZE (mBpmpRequests));

  Request                 = &mBpmpRequests[mBpmpCommunicateCallCount++];
  Request->Size           = TxDataSize;
  Request->BpmpPhandle    = BpmpPhandle;
  Request->MessageRequest = MessageRequest;

  for (Index = 0; Index < ARRAY_SIZE (Request->Word); Index++) {
    if (TxDataSize >= ((Index + 1) * sizeof (UINT32))) {
      Request->Word[Index] = ((UINT32 *)TxData)[Index];
    }
  }

  return mBpmpCommunicateStatus;
}

EFI_STATUS
EFIAPI
GetMatchingEnabledDeviceTreeNodes (
  IN CONST CHAR8  *CompatibleString,
  OUT UINT32      *NodeHandleArray OPTIONAL,
  IN OUT UINT32   *NumberOfNodes
  )
{
  UINTN  Index;

  mGetMatchingCallCount++;
  assert_string_equal (CompatibleString, "nvidia,th500-powercontrol");
  assert_non_null (NumberOfNodes);

  if (NodeHandleArray == NULL) {
    *NumberOfNodes = mNodeCount;

    return mMatchStatus;
  }

  if ((mMatchStatus != EFI_BUFFER_TOO_SMALL) && EFI_ERROR (mMatchStatus)) {
    *NumberOfNodes = mNodeCount;

    return mMatchStatus;
  }

  if (EFI_ERROR (mSecondMatchStatus)) {
    *NumberOfNodes = mNodeCount;
    return mSecondMatchStatus;
  }

  assert_non_null (NodeHandleArray);
  assert_true (*NumberOfNodes >= mNodeCount);
  for (Index = 0; Index < mNodeCount; Index++) {
    NodeHandleArray[Index] = mNodeHandles[Index];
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
  UINTN  Index;

  mGetNodeCallCount++;
  assert_non_null (DeviceTreeBase);
  assert_non_null (NodeOffset);

  if (EFI_ERROR (mGetNodeStatus)) {
    return mGetNodeStatus;
  }

  for (Index = 0; Index < mNodeCount; Index++) {
    if (Handle == mNodeHandles[Index]) {
      *DeviceTreeBase = TEST_DTB_BASE;
      *NodeOffset     = (INT32)Index;
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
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
  assert_ptr_equal (Fdt, TEST_DTB_BASE);
  assert_true (NodeOffset >= 0);
  assert_true (NodeOffset < (INT32)mNodeCount);
  assert_string_equal (Name, "bpmp");
  assert_non_null (Length);

  *Length = mBpmpPropertyLength;
  if (!mBpmpPropertyPresent) {
    return NULL;
  }

  return &mNodeProperty[NodeOffset];
}

STATIC
VOID
ExpectBpmpProtocol (
  IN EFI_STATUS  Status
  )
{
  mBpmpIpcProtocol.Communicate = UnitTestBpmpCommunicate;
  MockUefiLocateProtocol (
    &gNVIDIABpmpIpcProtocolGuid,
    EFI_ERROR (Status) ? NULL : &mBpmpIpcProtocol,
    Status
    );
}

STATIC
VOID
AssertAbiRequest (
  IN UINTN   Index,
  IN UINT32  BpmpPhandle
  )
{
  assert_true (Index < mBpmpCommunicateCallCount);
  assert_int_equal (mBpmpRequests[Index].BpmpPhandle, BpmpPhandle);
  assert_int_equal (mBpmpRequests[Index].MessageRequest, MRQ_PWR_CNTRL);
  assert_int_equal (mBpmpRequests[Index].Size, sizeof (UNIT_TEST_ABI_PACKET));
  assert_int_equal (mBpmpRequests[Index].Word[0], CmdPwrCntrlQueryAbi);
  assert_int_equal (mBpmpRequests[Index].Word[1], CmdPwrCntrlBypassSet);
}

STATIC
VOID
AssertCommandRequest (
  IN UINTN   Index,
  IN UINT32  BpmpPhandle,
  IN UINT32  ControlId,
  IN UINT32  BypassStatus
  )
{
  assert_true (Index < mBpmpCommunicateCallCount);
  assert_int_equal (mBpmpRequests[Index].BpmpPhandle, BpmpPhandle);
  assert_int_equal (mBpmpRequests[Index].MessageRequest, MRQ_PWR_CNTRL);
  assert_int_equal (mBpmpRequests[Index].Size, sizeof (UNIT_TEST_COMMAND_PACKET));
  assert_int_equal (mBpmpRequests[Index].Word[0], CmdPwrCntrlBypassSet);
  assert_int_equal (mBpmpRequests[Index].Word[1], ControlId);
  assert_int_equal (mBpmpRequests[Index].Word[2], BypassStatus);
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBpmpProcessRejectsInvalidParameters (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32  Request;

  Request                      = 0;
  mBpmpIpcProtocol.Communicate = UnitTestBpmpCommunicate;

  UT_ASSERT_STATUS_EQUAL (
    BpmpProcessPowerControlCommand (&mBpmpIpcProtocol, 1, NULL, sizeof (Request)),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    BpmpProcessPowerControlCommand (NULL, 1, &Request, sizeof (Request)),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    BpmpProcessPowerControlCommand (&mBpmpIpcProtocol, MAX_UINT32, &Request, sizeof (Request)),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    BpmpProcessPowerControlCommand (&mBpmpIpcProtocol, 1, &Request, 0),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBpmpProcessMapsCommunicateStatuses (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32  Request;

  Request                      = 0x55;
  mBpmpIpcProtocol.Communicate = UnitTestBpmpCommunicate;
  mBpmpCommunicateStatus       = EFI_SUCCESS;
  mBpmpCommunicateCallCount    = 0;
  UT_ASSERT_NOT_EFI_ERROR (
    BpmpProcessPowerControlCommand (&mBpmpIpcProtocol, 0x22, &Request, sizeof (Request))
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 1);

  mBpmpCommunicateStatus    = EFI_UNSUPPORTED;
  mBpmpCommunicateCallCount = 0;
  UT_ASSERT_NOT_EFI_ERROR (
    BpmpProcessPowerControlCommand (&mBpmpIpcProtocol, 0x22, &Request, sizeof (Request))
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 1);

  mBpmpCommunicateStatus    = EFI_TIMEOUT;
  mBpmpCommunicateCallCount = 0;
  UT_ASSERT_STATUS_EQUAL (
    BpmpProcessPowerControlCommand (&mBpmpIpcProtocol, 0x22, &Request, sizeof (Request)),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsLocateProtocolFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_NOT_FOUND);

  UT_ASSERT_STATUS_EQUAL (
    ServerPowerControlDxeInitialize (NULL, NULL),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 0);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsNoNodeStatus (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  mMatchStatus = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (
    ServerPowerControlDxeInitialize (NULL, NULL),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 1);
  UT_ASSERT_EQUAL (mGetNodeCallCount, 0);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsSecondLookupFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (2);
  mSecondMatchStatus = EFI_BUFFER_TOO_SMALL;

  UT_ASSERT_STATUS_EQUAL (
    ServerPowerControlDxeInitialize (NULL, NULL),
    EFI_BUFFER_TOO_SMALL
    );
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 2);
  UT_ASSERT_EQUAL (mGetNodeCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsGetNodeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);
  mGetNodeStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    ServerPowerControlDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mGetNodeCallCount, 1);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsMissingBpmpProperty (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);
  mBpmpPropertyPresent = FALSE;

  UT_ASSERT_STATUS_EQUAL (
    ServerPowerControlDxeInitialize (NULL, NULL),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 1);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsBadBpmpPropertyLength (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);
  mBpmpPropertyLength = sizeof (UINT64);

  UT_ASSERT_STATUS_EQUAL (
    ServerPowerControlDxeInitialize (NULL, NULL),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 1);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeQueriesAbiAndInstallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  ImageHandle;
  VOID        *InstalledProtocol;

  ImageHandle       = (EFI_HANDLE)0x1234;
  InstalledProtocol = NULL;

  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (2);
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gServerPowerControlProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_NOT_EFI_ERROR (
    ServerPowerControlDxeInitialize (ImageHandle, NULL)
    );
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 2);
  UT_ASSERT_EQUAL (mGetNodeCallCount, 2);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 2);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 2);
  AssertAbiRequest (0, mNodePhandles[0]);
  AssertAbiRequest (1, mNodePhandles[1]);
  UT_ASSERT_EQUAL ((UINTN)InstalledProtocol, (UINTN)&mServerPowerControlProtocol);
  UT_ASSERT_EQUAL (
    (UINTN)mServerPowerControlProtocol.ConfigurePowerControl,
    (UINTN)ConfigurePowerControl
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallsWhenAbiUnsupported (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  ImageHandle;
  VOID        *InstalledProtocol;

  ImageHandle            = (EFI_HANDLE)0x2345;
  InstalledProtocol      = NULL;
  mBpmpCommunicateStatus = EFI_UNSUPPORTED;
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gServerPowerControlProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_NOT_EFI_ERROR (
    ServerPowerControlDxeInitialize (ImageHandle, NULL)
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 1);
  AssertAbiRequest (0, mNodePhandles[0]);
  UT_ASSERT_EQUAL ((UINTN)InstalledProtocol, (UINTN)&mServerPowerControlProtocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsBpmpDeviceError (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);
  mBpmpCommunicateStatus = EFI_TIMEOUT;

  UT_ASSERT_STATUS_EQUAL (
    ServerPowerControlDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  ImageHandle;
  VOID        *InstalledProtocol;

  ImageHandle       = (EFI_HANDLE)0x3456;
  InstalledProtocol = NULL;
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);
  MockInstallMultipleProtocolInterfaces (
    EFI_OUT_OF_RESOURCES,
    &gServerPowerControlProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  UT_ASSERT_STATUS_EQUAL (
    ServerPowerControlDxeInitialize (ImageHandle, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)InstalledProtocol, (UINTN)NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureRejectsInvalidParameters (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    ConfigurePowerControl (NULL, ServerPowerControlInputPowerCapping50ms),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCappingMax
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureReturnsLocateProtocolFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_NOT_FOUND);

  UT_ASSERT_STATUS_EQUAL (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCapping50ms
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureReturnsDeviceTreeFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  mMatchStatus = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCapping1s
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 1);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureReturnsGetNodeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);
  mGetNodeStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCapping1s
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mGetNodeCallCount, 1);
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 0);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureReturnsMissingBpmpProperty (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);
  mBpmpPropertyPresent = FALSE;

  UT_ASSERT_STATUS_EQUAL (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCapping5s
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mFdtGetPropCallCount, 1);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureFormats50msBypassCommands (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);

  UT_ASSERT_NOT_EFI_ERROR (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCapping50ms
      )
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 2);
  AssertCommandRequest (0, mNodePhandles[0], PwrCntrlIdInpEdpcEx1, BYPASS_ENTER);
  AssertCommandRequest (1, mNodePhandles[0], PwrCntrlIdInpEdpcEx2, BYPASS_ENTER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureFormats1sCommandsForEachNode (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (2);

  UT_ASSERT_NOT_EFI_ERROR (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCapping1s
      )
    );
  UT_ASSERT_EQUAL (mGetNodeCallCount, 2);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 2);
  AssertCommandRequest (0, mNodePhandles[0], PwrCntrlIdInpEdpcEx2, BYPASS_EXIT);
  AssertCommandRequest (1, mNodePhandles[1], PwrCntrlIdInpEdpcEx2, BYPASS_EXIT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureFormats5sBypassCommand (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);

  UT_ASSERT_NOT_EFI_ERROR (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCapping5s
      )
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 1);
  AssertCommandRequest (0, mNodePhandles[0], PwrCntrlIdInpEdpcEx1, BYPASS_EXIT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureStopsOnBpmpFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (2);
  mBpmpCommunicateStatus = EFI_TIMEOUT;

  UT_ASSERT_STATUS_EQUAL (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCapping1s
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mGetNodeCallCount, 1);
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 1);
  AssertCommandRequest (0, mNodePhandles[0], PwrCntrlIdInpEdpcEx2, BYPASS_EXIT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigureTreatsUnsupportedAsSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ExpectBpmpProtocol (EFI_SUCCESS);
  SetDeviceTreeNodes (1);
  mBpmpCommunicateStatus = EFI_UNSUPPORTED;

  UT_ASSERT_NOT_EFI_ERROR (
    ConfigurePowerControl (
      &mServerPowerControlProtocol,
      ServerPowerControlInputPowerCapping5s
      )
    );
  UT_ASSERT_EQUAL (mBpmpCommunicateCallCount, 1);
  AssertCommandRequest (0, mNodePhandles[0], PwrCntrlIdInpEdpcEx1, BYPASS_EXIT);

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
             "Server Power Control DXE",
             "ServerPowerControlDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Reject invalid BPMP command parameters",
    "BpmpProcessInvalidParameters",
    TestBpmpProcessRejectsInvalidParameters,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Map BPMP communicate statuses",
    "BpmpProcessStatusMapping",
    TestBpmpProcessMapsCommunicateStatuses,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return LocateProtocol failure during initialize",
    "InitializeLocateProtocolFailure",
    TestInitializeReturnsLocateProtocolFailure,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return no-node status during initialize",
    "InitializeNoNode",
    TestInitializeReturnsNoNodeStatus,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return second DT lookup failure during initialize",
    "InitializeSecondLookupFailure",
    TestInitializeReturnsSecondLookupFailure,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return GetDeviceTreeNode failure during initialize",
    "InitializeGetNodeFailure",
    TestInitializeReturnsGetNodeFailure,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing BPMP property status during initialize",
    "InitializeMissingBpmpProperty",
    TestInitializeReturnsMissingBpmpProperty,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return bad BPMP property length status during initialize",
    "InitializeBadBpmpPropertyLength",
    TestInitializeReturnsBadBpmpPropertyLength,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Query ABI and install protocol",
    "InitializeQueriesAbiAndInstalls",
    TestInitializeQueriesAbiAndInstallsProtocol,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install protocol when ABI is unsupported",
    "InitializeAbiUnsupported",
    TestInitializeInstallsWhenAbiUnsupported,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return BPMP device error during initialize",
    "InitializeBpmpFailure",
    TestInitializeReturnsBpmpDeviceError,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return install failure",
    "InitializeInstallFailure",
    TestInitializeReturnsInstallFailure,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid configure parameters",
    "ConfigureInvalidParameters",
    TestConfigureRejectsInvalidParameters,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return LocateProtocol failure during configure",
    "ConfigureLocateProtocolFailure",
    TestConfigureReturnsLocateProtocolFailure,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return device tree failures during configure",
    "ConfigureDeviceTreeFailure",
    TestConfigureReturnsDeviceTreeFailures,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return GetDeviceTreeNode failure during configure",
    "ConfigureGetNodeFailure",
    TestConfigureReturnsGetNodeFailure,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return missing BPMP property during configure",
    "ConfigureMissingBpmpProperty",
    TestConfigureReturnsMissingBpmpProperty,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Format 50ms bypass commands",
    "Configure50msCommands",
    TestConfigureFormats50msBypassCommands,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Format 1s commands for each DT node",
    "Configure1sCommands",
    TestConfigureFormats1sCommandsForEachNode,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Format 5s bypass command",
    "Configure5sCommand",
    TestConfigureFormats5sBypassCommand,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Stop configure on BPMP failure",
    "ConfigureBpmpFailure",
    TestConfigureStopsOnBpmpFailure,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Treat unsupported BPMP command as success",
    "ConfigureUnsupportedSuccess",
    TestConfigureTreatsUnsupportedAsSuccess,
    ServerPowerControlUnitTestSetup,
    ServerPowerControlUnitTestTeardown,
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
