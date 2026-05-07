/** @file

  Host-based unit tests for BpmpI2cDxe.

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
#include <Library/Crc8Lib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/BpmpIpc.h>
#include <Protocol/DevicePath.h>
#include <Protocol/DriverHealth.h>
#include <Protocol/I2cBusConfigurationManagement.h>
#include <Protocol/I2cEnumerate.h>
#include <Protocol/I2cMaster.h>

#include "../BpmpI2c.h"

#define UNIT_TEST_NAME     "BpmpI2cDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define UNIT_TEST_MAX_DT_NODES        8
#define UNIT_TEST_MAX_START_REQUESTS  8
#define BPMP_I2C_STOP_BIT             0x8000
#define TEST_FDT_BASE                 ((VOID *)0xBEE00000)
#define TEST_PARENT_NODE              4
#define TEST_BPMP_I2C_NODE            5

typedef struct {
  UINTN                OperationCount;
  EFI_I2C_OPERATION    Operation[3];
} TEST_I2C_REQUEST_PACKET;

typedef struct {
  INT32      Node;
  INT32      Depth;
  UINT32     Phandle;
  CHAR8      Compatible[32];
  BOOLEAN    StatusPresent;
  CHAR8      Status[12];
  BOOLEAN    RegPresent;
  UINT32     Reg;
  BOOLEAN    VrsInitPresent;
  UINT32     VrsInit[3];
  INT32      VrsInitLength;
} UNIT_TEST_DT_NODE;

STATIC NVIDIA_BPMP_IPC_PROTOCOL  mBpmpIpcProtocol;
STATIC BPMP_I2C_REQUEST          mLastIpcRequest;
STATIC BPMP_I2C_RESPONSE         mIpcResponse;
STATIC EFI_STATUS                mCommunicateStatus;
STATIC UINTN                     mCommunicateCallCount;
STATIC NVIDIA_BPMP_IPC_TOKEN     *mLastIpcToken;
STATIC UINT32                    mLastBpmpPhandle;
STATIC UINT32                    mLastMessageRequest;
STATIC UINTN                     mLastTxDataSize;
STATIC UINTN                     mLastRxDataSize;
STATIC INT32                     mMessageError;

STATIC EFI_STATUS  mVrsStartRequestStatus[UNIT_TEST_MAX_START_REQUESTS];
STATIC UINTN       mVrsStartRequestStatusCount;
STATIC UINTN       mVrsStartRequestCallCount;
STATIC UINT8       mVrsCtl2Value;
STATIC UINT8       mVrsRegisterValue;
STATIC UINTN       mVrsLastSlaveAddress;
STATIC UINT32      mVrsLastWriteFlags;
STATIC UINT8       mVrsLastWriteBuffer[4];
STATIC UINTN       mVrsLastWriteLength;

STATIC UNIT_TEST_DT_NODE  mDtNodes[UNIT_TEST_MAX_DT_NODES];
STATIC UINTN              mDtNodeCount;
STATIC EFI_STATUS         mDtPlatformLoadStatus;
STATIC EFI_STATUS         mDeviceTreeGetCompatibleStatus;
STATIC INT32              mDeviceTreeCompatibleNode;
STATIC INT32              mFdtParentOffset;
STATIC UINT32             mFdtParentPhandle;
STATIC BOOLEAN            mBpmpBusIdPresent;
STATIC BOOLEAN            mAdapterPresent;
STATIC UINT32             mBpmpBusId;
STATIC UINT32             mAdapterBusId;

STATIC EFI_STATUS                mOpenBpmpIpcTestStatus;
STATIC EFI_STATUS                mOpenBpmpIpcGetStatus;
STATIC EFI_STATUS                mOpenCallerIdTestStatus;
STATIC EFI_STATUS                mOpenCallerIdByChildStatus;
STATIC EFI_STATUS                mOpenDevicePathStatus;
STATIC EFI_STATUS                mOpenI2cMasterStatus;
STATIC EFI_STATUS                mCreateEventStatus;
STATIC EFI_STATUS                mInstallStatus[2];
STATIC EFI_STATUS                mUninstallStatus;
STATIC EFI_STATUS                mCloseProtocolStatus;
STATIC EFI_STATUS                mLocateHandleBufferStatus;
STATIC UINTN                     mInstallStatusCount;
STATIC UINTN                     mOpenProtocolCallCount;
STATIC UINTN                     mCreateEventCallCount;
STATIC UINTN                     mInstallCallCount;
STATIC UINTN                     mUninstallCallCount;
STATIC UINTN                     mCloseProtocolCallCount;
STATIC UINTN                     mLocateHandleBufferCallCount;
STATIC UINTN                     mConnectControllerCallCount;
STATIC UINTN                     mSignalEventCallCount;
STATIC UINTN                     mSetDriverHealthStatusCallCount;
STATIC EFI_DRIVER_HEALTH_STATUS  mDriverHealthStatus;
STATIC EFI_EVENT                 mLastSignalEvent;
STATIC EFI_EVENT                 mTokenEvent;
STATIC EFI_EVENT_NOTIFY          mCreatedNotifyFunction;
STATIC VOID                      *mCreatedNotifyContext;
STATIC EFI_HANDLE                mControllerHandle;
STATIC EFI_HANDLE                mDriverHandle;
STATIC EFI_HANDLE                mChildHandle;
STATIC EFI_I2C_MASTER_PROTOCOL   *mInstalledI2cMaster;
STATIC EFI_DEVICE_PATH_PROTOCOL  *mInstalledDevicePath;
STATIC EFI_DEVICE_PATH_PROTOCOL  mParentDevicePath[] = {
  {
    END_DEVICE_PATH_TYPE,
    END_ENTIRE_DEVICE_PATH_SUBTYPE,
    { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 }
  }
};

#undef STATIC
#define STATIC
#include "../BpmpI2cDxe.c"
#undef STATIC
#define STATIC  static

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
  (VOID)SystemTable;
  (VOID)DriverName;
  (VOID)ControllerName;
  (VOID)ControllerProtocolGuid;

  DriverBinding->ImageHandle         = ImageHandle;
  DriverBinding->DriverBindingHandle = DriverBindingHandle;
  return gBS->InstallMultipleProtocolInterfaces (
                &DriverBindingHandle,
                &gEfiDriverBindingProtocolGuid,
                DriverBinding,
                NULL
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

STATIC
EFI_STATUS
EFIAPI
UnitTestBpmpIpcCommunicate (
  IN  NVIDIA_BPMP_IPC_PROTOCOL   *This,
  IN  OUT NVIDIA_BPMP_IPC_TOKEN  *Token OPTIONAL,
  IN  UINT32                     BpmpPhandle,
  IN  UINT32                     MessageRequest,
  IN  VOID                       *TxData,
  IN  UINTN                      TxDataSize,
  OUT VOID                       *RxData,
  IN  UINTN                      RxDataSize,
  IN  INT32                      *MessageError OPTIONAL
  );

STATIC
VOID
ResetDtState (
  VOID
  )
{
  ZeroMem (mDtNodes, sizeof (mDtNodes));
  mDtNodeCount                   = 0;
  mDtPlatformLoadStatus          = EFI_SUCCESS;
  mDeviceTreeGetCompatibleStatus = EFI_SUCCESS;
  mDeviceTreeCompatibleNode      = TEST_BPMP_I2C_NODE;
  mFdtParentOffset               = TEST_PARENT_NODE;
  mFdtParentPhandle              = 0x7000;
  mBpmpBusIdPresent              = TRUE;
  mAdapterPresent                = FALSE;
  mBpmpBusId                     = SwapBytes32 (0x11);
  mAdapterBusId                  = SwapBytes32 (0x22);
}

STATIC
UNIT_TEST_DT_NODE *
FindDtNode (
  IN INT32  Node
  )
{
  UINTN  Index;

  for (Index = 0; Index < mDtNodeCount; Index++) {
    if (mDtNodes[Index].Node == Node) {
      return &mDtNodes[Index];
    }
  }

  return NULL;
}

STATIC
UNIT_TEST_DT_NODE *
AddDtNode (
  IN INT32        Node,
  IN INT32        Depth,
  IN UINT32       Phandle,
  IN CONST CHAR8  *Compatible OPTIONAL
  )
{
  UNIT_TEST_DT_NODE  *DtNode;

  assert_true (mDtNodeCount < ARRAY_SIZE (mDtNodes));

  DtNode          = &mDtNodes[mDtNodeCount++];
  DtNode->Node    = Node;
  DtNode->Depth   = Depth;
  DtNode->Phandle = Phandle;
  if (Compatible != NULL) {
    AsciiStrCpyS (DtNode->Compatible, sizeof (DtNode->Compatible), Compatible);
  }

  return DtNode;
}

STATIC
VOID
SetNodeReg (
  IN UNIT_TEST_DT_NODE  *DtNode,
  IN UINT32             Reg
  )
{
  DtNode->RegPresent = TRUE;
  DtNode->Reg        = SwapBytes32 (Reg);
}

STATIC
VOID
SetNodeStatus (
  IN UNIT_TEST_DT_NODE  *DtNode,
  IN CONST CHAR8        *Status
  )
{
  DtNode->StatusPresent = TRUE;
  AsciiStrCpyS (DtNode->Status, sizeof (DtNode->Status), Status);
}

STATIC
VOID
SetNodeVrsInit (
  IN UNIT_TEST_DT_NODE  *DtNode,
  IN UINT32             RegisterOffset,
  IN UINT32             Data,
  IN UINT32             Operation
  )
{
  DtNode->VrsInitPresent = TRUE;
  DtNode->VrsInitLength  = sizeof (DtNode->VrsInit);
  DtNode->VrsInit[0]     = SwapBytes32 (RegisterOffset);
  DtNode->VrsInit[1]     = SwapBytes32 (Data);
  DtNode->VrsInit[2]     = SwapBytes32 (Operation);
}

STATIC
VOID
InitBpmpPrivate (
  OUT NVIDIA_BPMP_I2C_PRIVATE_DATA  *Private
  )
{
  ZeroMem (Private, sizeof (*Private));
  Private->Signature                                  = BPMP_I2C_SIGNATURE;
  Private->I2cMaster.SetBusFrequency                  = BpmpI2cSetBusFrequency;
  Private->I2cMaster.Reset                            = BpmpI2cReset;
  Private->I2cMaster.StartRequest                     = BpmpI2cStartRequest;
  Private->I2cEnumerate.Enumerate                     = BpmpI2cEnumerate;
  Private->I2cEnumerate.GetBusFrequency               = BpmpI2cGetBusFrequency;
  Private->I2CConfiguration.EnableI2cBusConfiguration =
    BpmpI2cEnableI2cBusConfiguration;
  Private->BpmpIpc            = &mBpmpIpcProtocol;
  Private->BusId              = 0xAB;
  Private->BpmpPhandle        = 0x1234;
  Private->BpmpIpcToken.Event = mTokenEvent;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mBpmpIpcProtocol, sizeof (mBpmpIpcProtocol));
  ZeroMem (&mLastIpcRequest, sizeof (mLastIpcRequest));
  ZeroMem (&mIpcResponse, sizeof (mIpcResponse));
  ZeroMem (mVrsStartRequestStatus, sizeof (mVrsStartRequestStatus));
  ZeroMem (mVrsLastWriteBuffer, sizeof (mVrsLastWriteBuffer));
  ZeroMem (mInstallStatus, sizeof (mInstallStatus));

  mCommunicateStatus          = EFI_SUCCESS;
  mCommunicateCallCount       = 0;
  mLastIpcToken               = NULL;
  mLastBpmpPhandle            = 0;
  mLastMessageRequest         = 0;
  mLastTxDataSize             = 0;
  mLastRxDataSize             = 0;
  mMessageError               = 0;
  mVrsStartRequestStatusCount = 0;
  mVrsStartRequestCallCount   = 0;
  mVrsCtl2Value               = 0;
  mVrsRegisterValue           = 0;
  mVrsLastSlaveAddress        = 0;
  mVrsLastWriteFlags          = 0;
  mVrsLastWriteLength         = 0;

  ResetDtState ();

  mOpenBpmpIpcTestStatus          = EFI_SUCCESS;
  mOpenBpmpIpcGetStatus           = EFI_SUCCESS;
  mOpenCallerIdTestStatus         = EFI_NOT_FOUND;
  mOpenCallerIdByChildStatus      = EFI_SUCCESS;
  mOpenDevicePathStatus           = EFI_SUCCESS;
  mOpenI2cMasterStatus            = EFI_SUCCESS;
  mCreateEventStatus              = EFI_SUCCESS;
  mInstallStatus[0]               = EFI_SUCCESS;
  mInstallStatus[1]               = EFI_SUCCESS;
  mUninstallStatus                = EFI_SUCCESS;
  mCloseProtocolStatus            = EFI_SUCCESS;
  mLocateHandleBufferStatus       = EFI_SUCCESS;
  mInstallStatusCount             = 2;
  mOpenProtocolCallCount          = 0;
  mCreateEventCallCount           = 0;
  mInstallCallCount               = 0;
  mUninstallCallCount             = 0;
  mCloseProtocolCallCount         = 0;
  mLocateHandleBufferCallCount    = 0;
  mConnectControllerCallCount     = 0;
  mSignalEventCallCount           = 0;
  mSetDriverHealthStatusCallCount = 0;
  mDriverHealthStatus             = EfiDriverHealthStatusHealthy;
  mLastSignalEvent                = NULL;
  mTokenEvent                     = (EFI_EVENT)0xCAFE;
  mCreatedNotifyFunction          = NULL;
  mCreatedNotifyContext           = NULL;
  mControllerHandle               = (EFI_HANDLE)0x1000;
  mDriverHandle                   = (EFI_HANDLE)0x2000;
  mChildHandle                    = (EFI_HANDLE)0x3000;
  mInstalledI2cMaster             = NULL;
  mInstalledDevicePath            = NULL;

  mBpmpIpcProtocol.Communicate = UnitTestBpmpIpcCommunicate;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestBpmpIpcCommunicate (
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
  mCommunicateCallCount++;
  assert_ptr_equal (This, &mBpmpIpcProtocol);
  assert_non_null (TxData);
  assert_non_null (RxData);

  mLastIpcToken       = Token;
  mLastBpmpPhandle    = BpmpPhandle;
  mLastMessageRequest = MessageRequest;
  mLastTxDataSize     = TxDataSize;
  mLastRxDataSize     = RxDataSize;
  CopyMem (&mLastIpcRequest, TxData, MIN (TxDataSize, sizeof (mLastIpcRequest)));

  if (MessageError != NULL) {
    *MessageError = mMessageError;
  }

  CopyMem (RxData, &mIpcResponse, MIN (RxDataSize, sizeof (mIpcResponse)));

  return mCommunicateStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestVrsStartRequest (
  IN CONST EFI_I2C_MASTER_PROTOCOL  *This,
  IN UINTN                          SlaveAddress,
  IN EFI_I2C_REQUEST_PACKET         *RequestPacket,
  IN EFI_EVENT                      Event OPTIONAL,
  OUT EFI_STATUS                    *I2cStatus OPTIONAL
  )
{
  EFI_STATUS  Status;
  UINTN       CallIndex;

  CallIndex = mVrsStartRequestCallCount++;
  assert_true (CallIndex < UNIT_TEST_MAX_START_REQUESTS);
  assert_non_null (RequestPacket);
  assert_null (Event);
  assert_null (I2cStatus);

  mVrsLastSlaveAddress = SlaveAddress;

  Status = (CallIndex < mVrsStartRequestStatusCount) ?
           mVrsStartRequestStatus[CallIndex] :
           EFI_SUCCESS;
  if (EFI_ERROR (Status)) {
    return Status;
  }

  switch (CallIndex) {
    case 0:
      assert_int_equal (RequestPacket->OperationCount, 2);
      assert_int_equal (RequestPacket->Operation[0].Flags, 0);
      assert_int_equal (RequestPacket->Operation[0].LengthInBytes, sizeof (UINT8));
      assert_int_equal (*(UINT8 *)RequestPacket->Operation[0].Buffer, VRS_CTL_2);
      assert_int_equal (RequestPacket->Operation[1].Flags, I2C_FLAG_READ);
      assert_int_equal (RequestPacket->Operation[1].LengthInBytes, sizeof (UINT8));
      *(UINT8 *)RequestPacket->Operation[1].Buffer = mVrsCtl2Value;
      break;

    case 1:
      assert_int_equal (RequestPacket->OperationCount, 2);
      assert_int_equal (RequestPacket->Operation[0].Flags, 0);
      assert_int_equal (RequestPacket->Operation[1].Flags, I2C_FLAG_READ);
      *(UINT8 *)RequestPacket->Operation[1].Buffer = mVrsRegisterValue;
      break;

    case 2:
      assert_int_equal (RequestPacket->OperationCount, 1);
      mVrsLastWriteFlags  = RequestPacket->Operation[0].Flags;
      mVrsLastWriteLength = RequestPacket->Operation[0].LengthInBytes;
      CopyMem (
        mVrsLastWriteBuffer,
        RequestPacket->Operation[0].Buffer,
        MIN (sizeof (mVrsLastWriteBuffer), mVrsLastWriteLength)
        );
      break;

    default:
      assert_true (FALSE);
      break;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
DeviceTreeCheckNodeSingleCompatibility (
  IN CONST CHAR8  *Compatible,
  IN INT32        NodeOffset
  )
{
  UNIT_TEST_DT_NODE  *DtNode;

  DtNode = FindDtNode (NodeOffset);
  if ((DtNode != NULL) &&
      (DtNode->Compatible[0] != '\0') &&
      (AsciiStrCmp (Compatible, DtNode->Compatible) == 0))
  {
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNextCompatibleNode (
  IN CONST CHAR8  **CompatibleInfo,
  IN OUT INT32    *NodeOffset
  )
{
  assert_non_null (CompatibleInfo);
  assert_non_null (NodeOffset);
  assert_string_equal (CompatibleInfo[0], "nvidia,tegra186-bpmp-i2c");

  if (EFI_ERROR (mDeviceTreeGetCompatibleStatus)) {
    return mDeviceTreeGetCompatibleStatus;
  }

  *NodeOffset = mDeviceTreeCompatibleNode;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
DtPlatformLoadDtb (
  OUT VOID   **Dtb,
  OUT UINTN  *DtbSize
  )
{
  assert_non_null (Dtb);
  assert_non_null (DtbSize);

  if (EFI_ERROR (mDtPlatformLoadStatus)) {
    return mDtPlatformLoadStatus;
  }

  *Dtb     = TEST_FDT_BASE;
  *DtbSize = 0x1000;
  return EFI_SUCCESS;
}

INT32
EFIAPI
FdtFirstSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       Offset
  )
{
  if ((Fdt == TEST_FDT_BASE) &&
      ((Offset == TEST_PARENT_NODE) || (Offset == TEST_BPMP_I2C_NODE)) &&
      (mDtNodeCount != 0))
  {
    return mDtNodes[0].Node;
  }

  return -1;
}

INT32
EFIAPI
FdtNextSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       Offset
  )
{
  UINTN  Index;

  if (Fdt != TEST_FDT_BASE) {
    return -1;
  }

  for (Index = 0; Index < mDtNodeCount; Index++) {
    if (mDtNodes[Index].Node == Offset) {
      return ((Index + 1) < mDtNodeCount) ? mDtNodes[Index + 1].Node : -1;
    }
  }

  return -1;
}

INT32
EFIAPI
FdtParentOffset (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, TEST_BPMP_I2C_NODE);

  return mFdtParentOffset;
}

UINT32
EFIAPI
FdtGetPhandle (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  UNIT_TEST_DT_NODE  *DtNode;

  assert_ptr_equal (Fdt, TEST_FDT_BASE);

  if (NodeOffset == TEST_PARENT_NODE) {
    return mFdtParentPhandle;
  }

  DtNode = FindDtNode (NodeOffset);
  if (DtNode != NULL) {
    return DtNode->Phandle;
  }

  return 0;
}

INT32
EFIAPI
FdtNodeDepth (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  UNIT_TEST_DT_NODE  *DtNode;

  assert_ptr_equal (Fdt, TEST_FDT_BASE);

  if ((NodeOffset == TEST_PARENT_NODE) || (NodeOffset == TEST_BPMP_I2C_NODE)) {
    return 1;
  }

  DtNode = FindDtNode (NodeOffset);
  if (DtNode != NULL) {
    return DtNode->Depth;
  }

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
  UNIT_TEST_DT_NODE  *DtNode;

  assert_ptr_equal (Fdt, TEST_FDT_BASE);

  if ((NodeOffset == TEST_BPMP_I2C_NODE) &&
      (AsciiStrCmp (Name, "nvidia,bpmp-bus-id") == 0) &&
      mBpmpBusIdPresent)
  {
    if (Length != NULL) {
      *Length = sizeof (mBpmpBusId);
    }

    return &mBpmpBusId;
  }

  if ((NodeOffset == TEST_BPMP_I2C_NODE) &&
      (AsciiStrCmp (Name, "adapter") == 0) &&
      mAdapterPresent)
  {
    if (Length != NULL) {
      *Length = sizeof (mAdapterBusId);
    }

    return &mAdapterBusId;
  }

  DtNode = FindDtNode (NodeOffset);
  if (DtNode == NULL) {
    if (Length != NULL) {
      *Length = -1;
    }

    return NULL;
  }

  if ((AsciiStrCmp (Name, "status") == 0) && DtNode->StatusPresent) {
    if (Length != NULL) {
      *Length = (INT32)AsciiStrSize (DtNode->Status);
    }

    return DtNode->Status;
  }

  if ((AsciiStrCmp (Name, "reg") == 0) && DtNode->RegPresent) {
    if (Length != NULL) {
      *Length = sizeof (DtNode->Reg);
    }

    return &DtNode->Reg;
  }

  if ((AsciiStrCmp (Name, "nvidia,uefi-vrs-pseq-init") == 0) &&
      DtNode->VrsInitPresent)
  {
    if (Length != NULL) {
      *Length = DtNode->VrsInitLength;
    }

    return DtNode->VrsInit;
  }

  if (Length != NULL) {
    *Length = -1;
  }

  return NULL;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSignalEvent (
  IN EFI_EVENT  Event
  )
{
  mSignalEventCallCount++;
  mLastSignalEvent = Event;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCreateEvent (
  IN UINT32            Type,
  IN EFI_TPL           NotifyTpl,
  IN EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN VOID              *NotifyContext OPTIONAL,
  OUT EFI_EVENT        *Event
  )
{
  mCreateEventCallCount++;
  assert_int_equal (Type, EVT_NOTIFY_SIGNAL);
  assert_int_equal (NotifyTpl, TPL_NOTIFY);
  assert_ptr_equal (NotifyFunction, BpmpIpcProcess);
  assert_non_null (NotifyContext);
  assert_non_null (Event);

  if (EFI_ERROR (mCreateEventStatus)) {
    return mCreateEventStatus;
  }

  mCreatedNotifyFunction = NotifyFunction;
  mCreatedNotifyContext  = NotifyContext;
  *Event                 = mTokenEvent;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestOpenProtocol (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *Protocol,
  OUT VOID       **Interface OPTIONAL,
  IN EFI_HANDLE  AgentHandle,
  IN EFI_HANDLE  ControllerHandle,
  IN UINT32      Attributes
  )
{
  mOpenProtocolCallCount++;

  if (CompareGuid (Protocol, &gNVIDIABpmpIpcProtocolGuid)) {
    if (Attributes == EFI_OPEN_PROTOCOL_TEST_PROTOCOL) {
      return mOpenBpmpIpcTestStatus;
    }

    assert_int_equal (Attributes, EFI_OPEN_PROTOCOL_GET_PROTOCOL);
    if (EFI_ERROR (mOpenBpmpIpcGetStatus)) {
      return mOpenBpmpIpcGetStatus;
    }

    if (Interface != NULL) {
      *Interface = &mBpmpIpcProtocol;
    }

    return EFI_SUCCESS;
  }

  if (CompareGuid (Protocol, &gEfiDevicePathProtocolGuid)) {
    if (EFI_ERROR (mOpenDevicePathStatus)) {
      return mOpenDevicePathStatus;
    }

    if (Interface != NULL) {
      *Interface = mParentDevicePath;
    }

    return EFI_SUCCESS;
  }

  if (CompareGuid (Protocol, &gEfiCallerIdGuid)) {
    if (Attributes == EFI_OPEN_PROTOCOL_TEST_PROTOCOL) {
      return mOpenCallerIdTestStatus;
    }

    assert_int_equal (Attributes, EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER);
    return mOpenCallerIdByChildStatus;
  }

  if (CompareGuid (Protocol, &gEfiI2cMasterProtocolGuid)) {
    if (EFI_ERROR (mOpenI2cMasterStatus)) {
      return mOpenI2cMasterStatus;
    }

    assert_non_null (Interface);
    *Interface = mInstalledI2cMaster;
    return EFI_SUCCESS;
  }

  assert_true (FALSE);
  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseProtocol (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *Protocol,
  IN EFI_HANDLE  AgentHandle,
  IN EFI_HANDLE  ControllerHandle
  )
{
  mCloseProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gEfiCallerIdGuid));
  return mCloseProtocolStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  VA_LIST     Args;
  EFI_GUID    *Protocol;
  VOID        *Interface;
  EFI_STATUS  Status;

  assert_non_null (Handle);
  assert_true (mInstallCallCount < ARRAY_SIZE (mInstallStatus));

  Status = (mInstallCallCount < mInstallStatusCount) ?
           mInstallStatus[mInstallCallCount] :
           EFI_SUCCESS;
  mInstallCallCount++;

  VA_START (Args, Handle);
  Protocol = VA_ARG (Args, EFI_GUID *);
  while (Protocol != NULL) {
    Interface = VA_ARG (Args, VOID *);

    if (CompareGuid (Protocol, &gEfiI2cMasterProtocolGuid)) {
      mInstalledI2cMaster = (EFI_I2C_MASTER_PROTOCOL *)Interface;
      if (*Handle == NULL) {
        *Handle = mChildHandle;
      }
    } else if (CompareGuid (Protocol, &gEfiDevicePathProtocolGuid)) {
      mInstalledDevicePath = (EFI_DEVICE_PATH_PROTOCOL *)Interface;
    } else if (CompareGuid (Protocol, &gEfiCallerIdGuid)) {
      assert_null (Interface);
    }

    Protocol = VA_ARG (Args, EFI_GUID *);
  }

  VA_END (Args);
  return Status;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestUninstallMultipleProtocolInterfaces (
  IN EFI_HANDLE  Handle,
  ...
  )
{
  mUninstallCallCount++;
  return mUninstallStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateHandleBuffer (
  IN EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN EFI_GUID                *Protocol OPTIONAL,
  IN VOID                    *SearchKey OPTIONAL,
  OUT UINTN                  *NoHandles,
  OUT EFI_HANDLE             **Buffer
  )
{
  EFI_HANDLE  *HandleBuffer;

  mLocateHandleBufferCallCount++;
  assert_int_equal (SearchType, ByProtocol);
  assert_true (CompareGuid (Protocol, &gNVIDIABpmpIpcProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (NoHandles);
  assert_non_null (Buffer);

  if (EFI_ERROR (mLocateHandleBufferStatus)) {
    return mLocateHandleBufferStatus;
  }

  HandleBuffer = AllocateZeroPool (2 * sizeof (EFI_HANDLE));
  assert_non_null (HandleBuffer);
  HandleBuffer[0] = mControllerHandle;
  HandleBuffer[1] = (EFI_HANDLE)0x4000;

  *NoHandles = 2;
  *Buffer    = HandleBuffer;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestConnectController (
  IN EFI_HANDLE                ControllerHandle,
  IN EFI_HANDLE                *DriverImageHandle OPTIONAL,
  IN EFI_DEVICE_PATH_PROTOCOL  *RemainingDevicePath OPTIONAL,
  IN BOOLEAN                   Recursive
  )
{
  mConnectControllerCallCount++;
  assert_non_null (DriverImageHandle);
  assert_null (RemainingDevicePath);
  assert_true (Recursive);

  return EFI_SUCCESS;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
BpmpI2cUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  gBS->SignalEvent                         = UnitTestSignalEvent;
  gBS->CreateEvent                         = UnitTestCreateEvent;
  gBS->OpenProtocol                        = UnitTestOpenProtocol;
  gBS->CloseProtocol                       = UnitTestCloseProtocol;
  gBS->InstallMultipleProtocolInterfaces   = UnitTestInstallMultipleProtocolInterfaces;
  gBS->UninstallMultipleProtocolInterfaces =
    UnitTestUninstallMultipleProtocolInterfaces;
  gBS->LocateHandleBuffer = UnitTestLocateHandleBuffer;
  gBS->ConnectController  = UnitTestConnectController;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
BpmpI2cUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartRequestRejectsInvalidParameters (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  TEST_I2C_REQUEST_PACKET       Request;

  InitBpmpPrivate (&Private);
  ZeroMem (&Request, sizeof (Request));
  Request.OperationCount = 1;

  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cStartRequest (NULL, 0x52, (EFI_I2C_REQUEST_PACKET *)&Request, NULL, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cStartRequest (&Private.I2cMaster, 0x52, NULL, NULL, NULL),
    EFI_INVALID_PARAMETER
    );

  Private.RequestPacket = (EFI_I2C_REQUEST_PACKET *)&Request;
  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cStartRequest (&Private.I2cMaster, 0x52, (EFI_I2C_REQUEST_PACKET *)&Request, NULL, NULL),
    EFI_ALREADY_STARTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartRequestFormatsWriteReadTransaction (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  TEST_I2C_REQUEST_PACKET       Request;
  UINT8                         WriteData[3] = { 0x10, 0x20, 0x30 };
  UINT8                         ReadData[2]  = { 0 };
  BPMP_I2C_REQUEST_OP           *WriteOp;
  BPMP_I2C_REQUEST_OP           *ReadOp;

  InitBpmpPrivate (&Private);
  ((UINT8 *)mIpcResponse.Data)[0] = 0xA5;
  ((UINT8 *)mIpcResponse.Data)[1] = 0x5A;
  mIpcResponse.DataSize           = sizeof (ReadData);

  ZeroMem (&Request, sizeof (Request));
  Request.OperationCount             = 2;
  Request.Operation[0].Flags         = 0;
  Request.Operation[0].LengthInBytes = sizeof (WriteData);
  Request.Operation[0].Buffer        = WriteData;
  Request.Operation[1].Flags         = I2C_FLAG_READ;
  Request.Operation[1].LengthInBytes = sizeof (ReadData);
  Request.Operation[1].Buffer        = ReadData;

  UT_ASSERT_NOT_EFI_ERROR (
    BpmpI2cStartRequest (&Private.I2cMaster, 0x52, (EFI_I2C_REQUEST_PACKET *)&Request, NULL, NULL)
    );

  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastIpcToken, NULL);
  UT_ASSERT_EQUAL (mLastBpmpPhandle, Private.BpmpPhandle);
  UT_ASSERT_EQUAL (mLastMessageRequest, MRQ_I2C);
  UT_ASSERT_EQUAL (mLastIpcRequest.Command, BPMP_I2C_CMD_TRANSFER);
  UT_ASSERT_EQUAL (mLastIpcRequest.BusId, Private.BusId);
  UT_ASSERT_EQUAL (
    mLastIpcRequest.DataSize,
    sizeof (BPMP_I2C_REQUEST_OP) + sizeof (WriteData) + sizeof (BPMP_I2C_REQUEST_OP)
    );
  UT_ASSERT_EQUAL (mLastTxDataSize, (3 * sizeof (UINT32)) + mLastIpcRequest.DataSize);
  UT_ASSERT_EQUAL (mLastRxDataSize, sizeof (UINT32) + sizeof (ReadData));

  WriteOp = (BPMP_I2C_REQUEST_OP *)mLastIpcRequest.Data;
  UT_ASSERT_EQUAL (WriteOp->SlaveAddress, 0x52);
  UT_ASSERT_EQUAL (WriteOp->Flags, 0);
  UT_ASSERT_EQUAL (WriteOp->Length, sizeof (WriteData));
  UT_ASSERT_MEM_EQUAL (WriteOp->Data, WriteData, sizeof (WriteData));

  ReadOp = (BPMP_I2C_REQUEST_OP *)(mLastIpcRequest.Data + sizeof (BPMP_I2C_REQUEST_OP) + sizeof (WriteData));
  UT_ASSERT_EQUAL (ReadOp->SlaveAddress, 0x52);
  UT_ASSERT_TRUE ((ReadOp->Flags & BIT0) != 0);
  UT_ASSERT_TRUE ((ReadOp->Flags & BPMP_I2C_STOP_BIT) != 0);
  UT_ASSERT_EQUAL (ReadOp->Length, sizeof (ReadData));
  UT_ASSERT_MEM_EQUAL (ReadData, ((UINT8 *)mIpcResponse.Data), sizeof (ReadData));
  UT_ASSERT_EQUAL (Private.RequestPacket, NULL);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartRequestAppendsPecForSmbusWrite (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  TEST_I2C_REQUEST_PACKET       Request;
  UINT8                         WriteData[2] = { 0xA0, 0x0F };
  UINT8                         Address;
  UINT8                         Crc8;
  BPMP_I2C_REQUEST_OP           *WriteOp;

  InitBpmpPrivate (&Private);
  ZeroMem (&Request, sizeof (Request));
  Request.OperationCount             = 1;
  Request.Operation[0].Flags         = I2C_FLAG_SMBUS_PEC;
  Request.Operation[0].LengthInBytes = sizeof (WriteData);
  Request.Operation[0].Buffer        = WriteData;

  UT_ASSERT_NOT_EFI_ERROR (
    BpmpI2cStartRequest (&Private.I2cMaster, 0x2A, (EFI_I2C_REQUEST_PACKET *)&Request, NULL, NULL)
    );

  Address = 0x2A << 1;
  Crc8    = CalculateCrc8 (&Address, 1, 0, TYPE_CRC8);
  Crc8    = CalculateCrc8 (WriteData, sizeof (WriteData), Crc8, TYPE_CRC8);

  WriteOp = (BPMP_I2C_REQUEST_OP *)mLastIpcRequest.Data;
  UT_ASSERT_EQUAL (WriteOp->SlaveAddress, 0x2A);
  UT_ASSERT_TRUE ((WriteOp->Flags & BPMP_I2C_STOP_BIT) != 0);
  UT_ASSERT_EQUAL (WriteOp->Length, sizeof (WriteData) + 1);
  UT_ASSERT_MEM_EQUAL (WriteOp->Data, WriteData, sizeof (WriteData));
  UT_ASSERT_EQUAL (WriteOp->Data[sizeof (WriteData)], Crc8);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartRequestReturnsUnsupportedBeforeIpc (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  TEST_I2C_REQUEST_PACKET       Request;
  UINT8                         WriteData[1] = { 0x01 };

  InitBpmpPrivate (&Private);
  ZeroMem (&Request, sizeof (Request));
  Request.OperationCount             = 1;
  Request.Operation[0].Flags         = I2C_FLAG_SMBUS_BLOCK;
  Request.Operation[0].LengthInBytes = sizeof (WriteData);
  Request.Operation[0].Buffer        = WriteData;

  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cStartRequest (&Private.I2cMaster, 0x52, (EFI_I2C_REQUEST_PACKET *)&Request, NULL, NULL),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 0);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 0);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartRequestMapsIpcFailureToDeviceError (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  TEST_I2C_REQUEST_PACKET       Request;
  UINT8                         WriteData[1] = { 0x01 };

  InitBpmpPrivate (&Private);
  mCommunicateStatus = EFI_TIMEOUT;
  mMessageError      = BPMP_ETIMEDOUT;

  ZeroMem (&Request, sizeof (Request));
  Request.OperationCount             = 1;
  Request.Operation[0].Flags         = 0;
  Request.Operation[0].LengthInBytes = sizeof (WriteData);
  Request.Operation[0].Buffer        = WriteData;

  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cStartRequest (&Private.I2cMaster, 0x52, (EFI_I2C_REQUEST_PACKET *)&Request, NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (Private.RequestPacket, NULL);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAsyncCompletionPropagatesTokenFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  TEST_I2C_REQUEST_PACKET       Request;
  UINT8                         WriteData[1] = { 0x01 };
  EFI_STATUS                    I2cStatus;
  EFI_EVENT                     CompletionEvent;

  InitBpmpPrivate (&Private);
  CompletionEvent = (EFI_EVENT)0x8888;
  I2cStatus       = EFI_SUCCESS;

  ZeroMem (&Request, sizeof (Request));
  Request.OperationCount             = 1;
  Request.Operation[0].Flags         = 0;
  Request.Operation[0].LengthInBytes = sizeof (WriteData);
  Request.Operation[0].Buffer        = WriteData;

  UT_ASSERT_NOT_EFI_ERROR (
    BpmpI2cStartRequest (
      &Private.I2cMaster,
      0x52,
      (EFI_I2C_REQUEST_PACKET *)&Request,
      CompletionEvent,
      &I2cStatus
      )
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_NOT_NULL (mLastIpcToken);
  UT_ASSERT_TRUE (Private.TransferInProgress);
  UT_ASSERT_EQUAL (mSignalEventCallCount, 0);

  Private.BpmpIpcToken.TransactionStatus = EFI_TIMEOUT;
  BpmpIpcProcess (Private.BpmpIpcToken.Event, &Private);

  UT_ASSERT_STATUS_EQUAL (I2cStatus, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mSignalEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastSignalEvent, CompletionEvent);
  UT_ASSERT_EQUAL (Private.RequestPacket, NULL);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAsyncCompletionCopiesReadDataAndSignals (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  TEST_I2C_REQUEST_PACKET       Request;
  UINT8                         ReadData[2];
  EFI_EVENT                     CompletionEvent;

  InitBpmpPrivate (&Private);
  CompletionEvent                 = (EFI_EVENT)0x7777;
  ((UINT8 *)mIpcResponse.Data)[0] = 0x44;
  ((UINT8 *)mIpcResponse.Data)[1] = 0x55;
  mIpcResponse.DataSize           = sizeof (ReadData);

  ZeroMem (&Request, sizeof (Request));
  ZeroMem (ReadData, sizeof (ReadData));
  Request.OperationCount             = 1;
  Request.Operation[0].Flags         = I2C_FLAG_READ;
  Request.Operation[0].LengthInBytes = sizeof (ReadData);
  Request.Operation[0].Buffer        = ReadData;

  UT_ASSERT_NOT_EFI_ERROR (
    BpmpI2cStartRequest (
      &Private.I2cMaster,
      0x52,
      (EFI_I2C_REQUEST_PACKET *)&Request,
      CompletionEvent,
      NULL
      )
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_NOT_NULL (mLastIpcToken);
  UT_ASSERT_TRUE (Private.TransferInProgress);
  UT_ASSERT_EQUAL (mSignalEventCallCount, 0);

  Private.BpmpIpcToken.TransactionStatus = EFI_SUCCESS;
  BpmpIpcProcess (Private.BpmpIpcToken.Event, &Private);

  UT_ASSERT_STATUS_EQUAL (Private.PrivateTransactionStatus, EFI_SUCCESS);
  UT_ASSERT_MEM_EQUAL (ReadData, mIpcResponse.Data, sizeof (ReadData));
  UT_ASSERT_EQUAL (mSignalEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastSignalEvent, CompletionEvent);
  UT_ASSERT_EQUAL (Private.RequestPacket, NULL);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAsyncRequestSignalsImmediateFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  TEST_I2C_REQUEST_PACKET       Request;
  UINT8                         WriteData[1] = { 0x01 };
  EFI_STATUS                    I2cStatus;
  EFI_EVENT                     CompletionEvent;

  InitBpmpPrivate (&Private);
  CompletionEvent = (EFI_EVENT)0x6666;
  I2cStatus       = EFI_SUCCESS;

  ZeroMem (&Request, sizeof (Request));
  Request.OperationCount             = 1;
  Request.Operation[0].Flags         = I2C_FLAG_SMBUS_BLOCK;
  Request.Operation[0].LengthInBytes = sizeof (WriteData);
  Request.Operation[0].Buffer        = WriteData;

  UT_ASSERT_NOT_EFI_ERROR (
    BpmpI2cStartRequest (
      &Private.I2cMaster,
      0x52,
      (EFI_I2C_REQUEST_PACKET *)&Request,
      CompletionEvent,
      &I2cStatus
      )
    );
  UT_ASSERT_STATUS_EQUAL (I2cStatus, EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mCommunicateCallCount, 0);
  UT_ASSERT_EQUAL (mSignalEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastSignalEvent, CompletionEvent);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 0);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  ResetTestState ();
  InitBpmpPrivate (&Private);
  CompletionEvent            = (EFI_EVENT)0x5555;
  I2cStatus                  = EFI_SUCCESS;
  mCommunicateStatus         = EFI_TIMEOUT;
  mMessageError              = BPMP_ETIMEDOUT;
  Request.Operation[0].Flags = 0;

  UT_ASSERT_NOT_EFI_ERROR (
    BpmpI2cStartRequest (
      &Private.I2cMaster,
      0x52,
      (EFI_I2C_REQUEST_PACKET *)&Request,
      CompletionEvent,
      &I2cStatus
      )
    );
  UT_ASSERT_STATUS_EQUAL (I2cStatus, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mSignalEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastSignalEvent, CompletionEvent);
  UT_ASSERT_EQUAL (Private.RequestPacket, NULL);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnumerateWalksDevicesAndRejectsUnknownPointer (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  EFI_I2C_DEVICE                Devices[2];
  CONST EFI_I2C_DEVICE          *Device;
  EFI_I2C_DEVICE                OtherDevice;

  InitBpmpPrivate (&Private);
  ZeroMem (Devices, sizeof (Devices));
  ZeroMem (&OtherDevice, sizeof (OtherDevice));
  Private.I2cDevices         = Devices;
  Private.NumberOfI2cDevices = ARRAY_SIZE (Devices);

  Device = NULL;
  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cEnumerate (&Private.I2cEnumerate, &Device));
  UT_ASSERT_EQUAL (Device, &Devices[0]);
  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cEnumerate (&Private.I2cEnumerate, &Device));
  UT_ASSERT_EQUAL (Device, &Devices[1]);
  UT_ASSERT_STATUS_EQUAL (BpmpI2cEnumerate (&Private.I2cEnumerate, &Device), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (Device, NULL);

  Device = &OtherDevice;
  UT_ASSERT_STATUS_EQUAL (BpmpI2cEnumerate (&Private.I2cEnumerate, &Device), EFI_NO_MAPPING);
  UT_ASSERT_STATUS_EQUAL (BpmpI2cEnumerate (NULL, &Device), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (BpmpI2cEnumerate (&Private.I2cEnumerate, NULL), EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBusFrequencyAndConfigurationManagement (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  UINTN                         BusClockHertz;
  EFI_STATUS                    I2cStatus;
  EFI_EVENT                     Event;

  InitBpmpPrivate (&Private);
  BusClockHertz = 0;
  I2cStatus     = EFI_DEVICE_ERROR;
  Event         = (EFI_EVENT)0x9999;

  UT_ASSERT_STATUS_EQUAL (BpmpI2cSetBusFrequency (&Private.I2cMaster, &BusClockHertz), EFI_UNSUPPORTED);
  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cReset (&Private.I2cMaster));

  UT_ASSERT_STATUS_EQUAL (BpmpI2cGetBusFrequency (&Private.I2cEnumerate, 0, NULL), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (BpmpI2cGetBusFrequency (&Private.I2cEnumerate, 1, &BusClockHertz), EFI_NO_MAPPING);
  UT_ASSERT_STATUS_EQUAL (BpmpI2cGetBusFrequency (&Private.I2cEnumerate, 0, &BusClockHertz), EFI_UNSUPPORTED);

  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cEnableI2cBusConfiguration (&Private.I2CConfiguration, 1, NULL, NULL),
    EFI_NO_MAPPING
    );
  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cEnableI2cBusConfiguration (&Private.I2CConfiguration, 0, Event, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_NOT_EFI_ERROR (
    BpmpI2cEnableI2cBusConfiguration (&Private.I2CConfiguration, 0, Event, &I2cStatus)
    );
  UT_ASSERT_STATUS_EQUAL (I2cStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mSignalEventCallCount, 1);
  UT_ASSERT_EQUAL (mLastSignalEvent, Event);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildI2cDevicesMapsCompatibilityAndAdditionalSlave (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  UNIT_TEST_DT_NODE             *DtNode;

  InitBpmpPrivate (&Private);
  Private.DeviceTreeBase       = TEST_FDT_BASE;
  Private.DeviceTreeNodeOffset = TEST_PARENT_NODE;

  DtNode = AddDtNode (10, 2, 0x1010, "maxim,max77620");
  SetNodeReg (DtNode, 0x3C);
  DtNode = AddDtNode (11, 3, 0x1111, "ti,tca9539");
  SetNodeReg (DtNode, 0x74);
  DtNode = AddDtNode (12, 2, 0x1212, "ti,tca9539");
  SetNodeStatus (DtNode, "disabled");
  SetNodeReg (DtNode, 0x75);

  UT_ASSERT_NOT_EFI_ERROR (BuildI2cDevices (&Private));
  UT_ASSERT_EQUAL (Private.NumberOfI2cDevices, 2);
  UT_ASSERT_NOT_NULL (Private.I2cDevices);
  UT_ASSERT_NOT_NULL (Private.SlaveAddressArray);
  UT_ASSERT_TRUE (CompareGuid (Private.I2cDevices[0].DeviceGuid, &gNVIDIAI2cMaxim77620));
  UT_ASSERT_EQUAL (Private.I2cDevices[0].DeviceIndex, 0x1010);
  UT_ASSERT_EQUAL (Private.I2cDevices[0].SlaveAddressCount, 2);
  UT_ASSERT_EQUAL (Private.I2cDevices[0].SlaveAddressArray[0], 0x3C);
  UT_ASSERT_EQUAL (Private.I2cDevices[0].SlaveAddressArray[1], (0x3C & 0x22) | 0x48);
  UT_ASSERT_TRUE (CompareGuid (Private.I2cDevices[1].DeviceGuid, &gNVIDIAI2cUnknown));

  FreePool (Private.I2cDevices);
  FreePool (Private.SlaveAddressArray);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildI2cDevicesHandlesDepthAndMissingRegFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;

  InitBpmpPrivate (&Private);
  Private.DeviceTreeBase       = TEST_FDT_BASE;
  Private.DeviceTreeNodeOffset = 0xBAD;

  UT_ASSERT_STATUS_EQUAL (BuildI2cDevices (&Private), EFI_DEVICE_ERROR);

  InitBpmpPrivate (&Private);
  Private.DeviceTreeBase       = TEST_FDT_BASE;
  Private.DeviceTreeNodeOffset = TEST_PARENT_NODE;
  AddDtNode (10, 2, 0x1010, "ti,tca9539");

  UT_ASSERT_NOT_EFI_ERROR (BuildI2cDevices (&Private));
  UT_ASSERT_EQUAL (Private.NumberOfI2cDevices, 1);
  UT_ASSERT_EQUAL (Private.I2cDevices[0].SlaveAddressCount, 0);
  UT_ASSERT_EQUAL (Private.I2cDevices[0].SlaveAddressArray, NULL);

  FreePool (Private.I2cDevices);
  FreePool (Private.SlaveAddressArray);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildI2cDevicesHandlesEmptyAndVrsInitFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  UNIT_TEST_DT_NODE             *DtNode;

  InitBpmpPrivate (&Private);
  Private.DeviceTreeBase       = TEST_FDT_BASE;
  Private.DeviceTreeNodeOffset = TEST_BPMP_I2C_NODE;

  UT_ASSERT_NOT_EFI_ERROR (BuildI2cDevices (&Private));
  UT_ASSERT_EQUAL (Private.NumberOfI2cDevices, 0);
  UT_ASSERT_EQUAL (Private.I2cDevices, NULL);
  UT_ASSERT_EQUAL (Private.SlaveAddressArray, NULL);

  InitBpmpPrivate (&Private);
  Private.DeviceTreeBase         = TEST_FDT_BASE;
  Private.DeviceTreeNodeOffset   = TEST_BPMP_I2C_NODE;
  Private.I2cMaster.StartRequest = UnitTestVrsStartRequest;
  mVrsStartRequestStatus[0]      = EFI_DEVICE_ERROR;
  mVrsStartRequestStatusCount    = 1;

  DtNode = AddDtNode (20, 2, 0x2020, "nvidia,vrs-pseq");
  SetNodeReg (DtNode, 0x61);
  SetNodeVrsInit (DtNode, 0x2B, 0x05, 0);

  UT_ASSERT_NOT_EFI_ERROR (BuildI2cDevices (&Private));
  UT_ASSERT_EQUAL (Private.NumberOfI2cDevices, 1);
  UT_ASSERT_TRUE (CompareGuid (Private.I2cDevices[0].DeviceGuid, &gNVIDIAI2cVrsPseq));
  UT_ASSERT_EQUAL (Private.I2cDevices[0].SlaveAddressArray[0], 0x61);
  UT_ASSERT_EQUAL (mVrsStartRequestCallCount, 1);

  FreePool (Private.I2cDevices);
  FreePool (Private.SlaveAddressArray);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeVrsPseqAppliesOrWithPec (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  EFI_I2C_DEVICE                Device;
  UINT32                        SlaveAddress;
  UNIT_TEST_DT_NODE             *DtNode;

  InitBpmpPrivate (&Private);
  ZeroMem (&Device, sizeof (Device));
  SlaveAddress                   = 0x61;
  Private.I2cMaster.StartRequest = UnitTestVrsStartRequest;
  Private.DeviceTreeBase         = TEST_FDT_BASE;
  Private.I2cDevices             = &Device;
  Private.SlaveAddressArray      = &SlaveAddress;
  Private.NumberOfI2cDevices     = 1;
  mVrsCtl2Value                  = VRS_CTL_2_EN_PEC;
  mVrsRegisterValue              = 0x40;

  DtNode = AddDtNode (20, 2, 0x2020, "nvidia,vrs-pseq");
  SetNodeVrsInit (DtNode, 0x2B, 0x05, 0);

  UT_ASSERT_NOT_EFI_ERROR (InitializeVrsPseq (&Private, 0, 20));
  UT_ASSERT_EQUAL (mVrsStartRequestCallCount, 3);
  UT_ASSERT_EQUAL (mVrsLastSlaveAddress, SlaveAddress);
  UT_ASSERT_EQUAL (mVrsLastWriteFlags, I2C_FLAG_SMBUS_PEC);
  UT_ASSERT_EQUAL (mVrsLastWriteLength, 2);
  UT_ASSERT_EQUAL (mVrsLastWriteBuffer[0], 0x2B);
  UT_ASSERT_EQUAL (mVrsLastWriteBuffer[1], (0x40 | 0x05));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeVrsPseqAppliesAndWithoutPec (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  EFI_I2C_DEVICE                Device;
  UINT32                        SlaveAddress;
  UNIT_TEST_DT_NODE             *DtNode;

  InitBpmpPrivate (&Private);
  ZeroMem (&Device, sizeof (Device));
  SlaveAddress                   = 0x61;
  Private.I2cMaster.StartRequest = UnitTestVrsStartRequest;
  Private.DeviceTreeBase         = TEST_FDT_BASE;
  Private.I2cDevices             = &Device;
  Private.SlaveAddressArray      = &SlaveAddress;
  Private.NumberOfI2cDevices     = 1;
  mVrsCtl2Value                  = 0;
  mVrsRegisterValue              = 0xF3;

  DtNode = AddDtNode (20, 2, 0x2020, "nvidia,vrs-pseq");
  SetNodeVrsInit (DtNode, 0x2B, 0x0F, 1);

  UT_ASSERT_NOT_EFI_ERROR (InitializeVrsPseq (&Private, 0, 20));
  UT_ASSERT_EQUAL (mVrsStartRequestCallCount, 3);
  UT_ASSERT_EQUAL (mVrsLastWriteFlags, 0);
  UT_ASSERT_EQUAL (mVrsLastWriteLength, 2);
  UT_ASSERT_EQUAL (mVrsLastWriteBuffer[0], 0x2B);
  UT_ASSERT_EQUAL (mVrsLastWriteBuffer[1], (0xF3 & 0x0F));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeVrsPseqValidatesInputsAndProperty (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  EFI_I2C_DEVICE                Device;
  UINT32                        SlaveAddress;
  UNIT_TEST_DT_NODE             *DtNode;

  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (NULL, 0, 0), EFI_INVALID_PARAMETER);

  InitBpmpPrivate (&Private);
  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (&Private, 0, 0), EFI_INVALID_PARAMETER);

  Private.DeviceTreeBase = TEST_FDT_BASE;
  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (&Private, 0, 0), EFI_INVALID_PARAMETER);

  Private.SlaveAddressArray  = &SlaveAddress;
  Private.I2cDevices         = &Device;
  Private.NumberOfI2cDevices = 1;
  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (&Private, 1, 0), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (&Private, 0, -1), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (&Private, 0, 20), EFI_NOT_FOUND);

  DtNode = AddDtNode (20, 2, 0x2020, "nvidia,vrs-pseq");
  SetNodeVrsInit (DtNode, 0x100, 0x05, 0);
  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (&Private, 0, 20), EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeVrsPseqPropagatesReadFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  EFI_I2C_DEVICE                Device;
  UINT32                        SlaveAddress;
  UNIT_TEST_DT_NODE             *DtNode;

  InitBpmpPrivate (&Private);
  ZeroMem (&Device, sizeof (Device));
  SlaveAddress                   = 0x61;
  Private.I2cMaster.StartRequest = UnitTestVrsStartRequest;
  Private.DeviceTreeBase         = TEST_FDT_BASE;
  Private.I2cDevices             = &Device;
  Private.SlaveAddressArray      = &SlaveAddress;
  Private.NumberOfI2cDevices     = 1;
  mVrsStartRequestStatus[1]      = EFI_DEVICE_ERROR;
  mVrsStartRequestStatusCount    = 2;

  DtNode = AddDtNode (20, 2, 0x2020, "nvidia,vrs-pseq");
  SetNodeVrsInit (DtNode, 0x2B, 0xF0, 1);

  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (&Private, 0, 20), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mVrsStartRequestCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeVrsPseqPropagatesCtl2AndWriteFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_BPMP_I2C_PRIVATE_DATA  Private;
  EFI_I2C_DEVICE                Device;
  UINT32                        SlaveAddress;
  UNIT_TEST_DT_NODE             *DtNode;

  InitBpmpPrivate (&Private);
  ZeroMem (&Device, sizeof (Device));
  SlaveAddress                   = 0x61;
  Private.I2cMaster.StartRequest = UnitTestVrsStartRequest;
  Private.DeviceTreeBase         = TEST_FDT_BASE;
  Private.I2cDevices             = &Device;
  Private.SlaveAddressArray      = &SlaveAddress;
  Private.NumberOfI2cDevices     = 1;
  mVrsStartRequestStatus[0]      = EFI_DEVICE_ERROR;
  mVrsStartRequestStatusCount    = 1;

  DtNode = AddDtNode (20, 2, 0x2020, "nvidia,vrs-pseq");
  SetNodeVrsInit (DtNode, 0x2B, 0xF0, 1);

  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (&Private, 0, 20), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mVrsStartRequestCallCount, 1);

  ResetTestState ();
  InitBpmpPrivate (&Private);
  ZeroMem (&Device, sizeof (Device));
  Private.I2cMaster.StartRequest = UnitTestVrsStartRequest;
  Private.DeviceTreeBase         = TEST_FDT_BASE;
  Private.I2cDevices             = &Device;
  Private.SlaveAddressArray      = &SlaveAddress;
  Private.NumberOfI2cDevices     = 1;
  mVrsCtl2Value                  = 0;
  mVrsRegisterValue              = 0xF3;
  mVrsStartRequestStatus[2]      = EFI_DEVICE_ERROR;
  mVrsStartRequestStatusCount    = 3;

  DtNode = AddDtNode (20, 2, 0x2020, "nvidia,vrs-pseq");
  SetNodeVrsInit (DtNode, 0x2B, 0x0F, 1);

  UT_ASSERT_STATUS_EQUAL (InitializeVrsPseq (&Private, 0, 20), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mVrsStartRequestCallCount, 3);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedChecksBpmpAndCallerIdProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_DRIVER_BINDING_PROTOCOL  DriverBinding;

  ZeroMem (&DriverBinding, sizeof (DriverBinding));
  DriverBinding.DriverBindingHandle = mDriverHandle;

  mOpenBpmpIpcTestStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cSupported (&DriverBinding, mControllerHandle, NULL),
    EFI_NOT_FOUND
    );

  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->OpenProtocol       = UnitTestOpenProtocol;
  mOpenCallerIdTestStatus = EFI_SUCCESS;
  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cSupported (&DriverBinding, mControllerHandle, NULL),
    EFI_ALREADY_STARTED
    );

  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->OpenProtocol = UnitTestOpenProtocol;
  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cSupported (&DriverBinding, mControllerHandle, NULL));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartInstallsProtocolsForController (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_DRIVER_BINDING_PROTOCOL   DriverBinding;
  NVIDIA_BPMP_I2C_PRIVATE_DATA  *Private;

  ZeroMem (&DriverBinding, sizeof (DriverBinding));
  DriverBinding.DriverBindingHandle = mDriverHandle;

  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL));
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);
  UT_ASSERT_NOT_NULL (mInstalledI2cMaster);
  UT_ASSERT_NOT_NULL (mInstalledDevicePath);

  Private = BPMP_I2C_PRIVATE_DATA_FROM_MASTER (mInstalledI2cMaster);
  UT_ASSERT_EQUAL (Private->Parent, mControllerHandle);
  UT_ASSERT_EQUAL (Private->Child, mChildHandle);
  UT_ASSERT_EQUAL (Private->DriverBindingHandle, mDriverHandle);
  UT_ASSERT_EQUAL (Private->BpmpIpc, &mBpmpIpcProtocol);
  UT_ASSERT_EQUAL (Private->DeviceTreeBase, TEST_FDT_BASE);
  UT_ASSERT_EQUAL (Private->DeviceTreeNodeOffset, TEST_BPMP_I2C_NODE);
  UT_ASSERT_EQUAL (Private->BpmpPhandle, mFdtParentPhandle);
  UT_ASSERT_EQUAL (Private->BusId, 0x11);
  UT_ASSERT_TRUE (Private->ProtocolsInstalled);
  UT_ASSERT_EQUAL (Private->BpmpIpcToken.Event, mTokenEvent);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartFallsBackToAdapterProperty (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_DRIVER_BINDING_PROTOCOL   DriverBinding;
  NVIDIA_BPMP_I2C_PRIVATE_DATA  *Private;

  ZeroMem (&DriverBinding, sizeof (DriverBinding));
  DriverBinding.DriverBindingHandle = mDriverHandle;
  mBpmpBusIdPresent                 = FALSE;
  mAdapterPresent                   = TRUE;

  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL));

  Private = BPMP_I2C_PRIVATE_DATA_FROM_MASTER (mInstalledI2cMaster);
  UT_ASSERT_EQUAL (Private->BusId, 0x22);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartReturnsDeviceTreeAndInstallFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_DRIVER_BINDING_PROTOCOL  DriverBinding;

  ZeroMem (&DriverBinding, sizeof (DriverBinding));
  DriverBinding.DriverBindingHandle = mDriverHandle;
  mBpmpBusIdPresent                 = FALSE;
  mAdapterPresent                   = FALSE;

  UT_ASSERT_STATUS_EQUAL (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);

  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->SignalEvent                         = UnitTestSignalEvent;
  gBS->CreateEvent                         = UnitTestCreateEvent;
  gBS->OpenProtocol                        = UnitTestOpenProtocol;
  gBS->InstallMultipleProtocolInterfaces   = UnitTestInstallMultipleProtocolInterfaces;
  gBS->UninstallMultipleProtocolInterfaces = UnitTestUninstallMultipleProtocolInterfaces;
  mInstallStatus[0]                        = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartReturnsProtocolAndCleanupFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_DRIVER_BINDING_PROTOCOL  DriverBinding;

  ZeroMem (&DriverBinding, sizeof (DriverBinding));
  DriverBinding.DriverBindingHandle = mDriverHandle;

  mOpenBpmpIpcGetStatus = EFI_NOT_READY;
  UT_ASSERT_STATUS_EQUAL (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL), EFI_NOT_READY);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);

  ResetTestState ();
  mDtPlatformLoadStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mUninstallCallCount, 0);

  ResetTestState ();
  mDeviceTreeGetCompatibleStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);

  ResetTestState ();
  mCreateEventStatus = EFI_OUT_OF_RESOURCES;
  UT_ASSERT_STATUS_EQUAL (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);

  ResetTestState ();
  mInstallStatus[1] = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);
  UT_ASSERT_EQUAL (mUninstallCallCount, 2);

  ResetTestState ();
  mOpenCallerIdByChildStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);
  UT_ASSERT_EQUAL (mUninstallCallCount, 2);

  ResetTestState ();
  mOpenDevicePathStatus = EFI_NOT_FOUND;
  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cStart (&DriverBinding, mControllerHandle, NULL));
  UT_ASSERT_EQUAL (mInstallCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopHandlesControllerAndChildPaths (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_DRIVER_BINDING_PROTOCOL   DriverBinding;
  NVIDIA_BPMP_I2C_PRIVATE_DATA  *Private;
  EFI_HANDLE                    ChildHandle;

  ZeroMem (&DriverBinding, sizeof (DriverBinding));
  DriverBinding.DriverBindingHandle = mDriverHandle;

  mUninstallStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cStop (&DriverBinding, mControllerHandle, 0, NULL),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);

  ResetTestState ();
  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cStop (&DriverBinding, mControllerHandle, 0, NULL));
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);

  ResetTestState ();
  ChildHandle          = mChildHandle;
  mOpenI2cMasterStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cStop (&DriverBinding, mControllerHandle, 1, &ChildHandle),
    EFI_DEVICE_ERROR
    );

  ResetTestState ();
  Private = AllocateZeroPool (sizeof (*Private));
  UT_ASSERT_NOT_NULL (Private);
  InitBpmpPrivate (Private);
  ChildHandle          = mChildHandle;
  mInstalledI2cMaster  = &Private->I2cMaster;
  mCloseProtocolStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cStop (&DriverBinding, mControllerHandle, 1, &ChildHandle),
    EFI_ACCESS_DENIED
    );
  FreePool (Private);

  ResetTestState ();
  Private = AllocateZeroPool (sizeof (*Private));
  UT_ASSERT_NOT_NULL (Private);
  InitBpmpPrivate (Private);
  ChildHandle         = mChildHandle;
  mInstalledI2cMaster = &Private->I2cMaster;
  mUninstallStatus    = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    BpmpI2cStop (&DriverBinding, mControllerHandle, 1, &ChildHandle),
    EFI_ACCESS_DENIED
    );
  FreePool (Private);

  ResetTestState ();
  Private = AllocateZeroPool (sizeof (*Private));
  UT_ASSERT_NOT_NULL (Private);
  InitBpmpPrivate (Private);
  ChildHandle         = mChildHandle;
  mInstalledI2cMaster = &Private->I2cMaster;
  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cStop (&DriverBinding, mControllerHandle, 1, &ChildHandle));
  UT_ASSERT_EQUAL (mCloseProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallsBindingAndConnectsControllers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_SYSTEM_TABLE  SystemTable;
  EFI_HANDLE        ImageHandle;

  ZeroMem (&SystemTable, sizeof (SystemTable));
  ImageHandle = (EFI_HANDLE)0x4242;

  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cInitialize (ImageHandle, &SystemTable));
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mConnectControllerCallCount, 2);

  ResetTestState ();
  mLocateHandleBufferStatus = EFI_NOT_FOUND;
  UT_ASSERT_NOT_EFI_ERROR (BpmpI2cInitialize (ImageHandle, &SystemTable));
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mConnectControllerCallCount, 0);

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
             "BPMP I2C DXE",
             "BpmpI2cDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Reject invalid StartRequest inputs", "StartRequestInvalidParameters", TestStartRequestRejectsInvalidParameters, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Format write/read IPC transaction", "StartRequestWriteReadFormat", TestStartRequestFormatsWriteReadTransaction, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Append SMBus PEC byte", "StartRequestPecWrite", TestStartRequestAppendsPecForSmbusWrite, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Reject unsupported transfer flags before IPC", "StartRequestUnsupportedFlags", TestStartRequestReturnsUnsupportedBeforeIpc, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Map synchronous IPC failure to device error", "StartRequestIpcFailure", TestStartRequestMapsIpcFailureToDeviceError, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Propagate asynchronous IPC token failure", "AsyncTokenFailure", TestAsyncCompletionPropagatesTokenFailure, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Copy asynchronous read data and signal completion", "AsyncSuccess", TestAsyncCompletionCopiesReadDataAndSignals, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Signal asynchronous immediate failures", "AsyncImmediateFailures", TestAsyncRequestSignalsImmediateFailures, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Walk I2C device enumeration", "EnumerateDevices", TestEnumerateWalksDevicesAndRejectsUnknownPointer, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Validate bus frequency/configuration paths", "BusConfiguration", TestBusFrequencyAndConfigurationManagement, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Map DT-compatible I2C child devices", "BuildI2cDevicesMap", TestBuildI2cDevicesMapsCompatibilityAndAdditionalSlave, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Handle DT depth and missing reg branches", "BuildI2cDevicesFailures", TestBuildI2cDevicesHandlesDepthAndMissingRegFailures, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Handle empty DT and VRS init failures", "BuildI2cDevicesEmptyVrs", TestBuildI2cDevicesHandlesEmptyAndVrsInitFailure, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Initialize VRS PSEQ with PEC write", "InitializeVrsPseqPec", TestInitializeVrsPseqAppliesOrWithPec, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Initialize VRS PSEQ without PEC", "InitializeVrsPseqNoPec", TestInitializeVrsPseqAppliesAndWithoutPec, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Validate VRS PSEQ inputs and property values", "InitializeVrsPseqValidation", TestInitializeVrsPseqValidatesInputsAndProperty, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Propagate VRS PSEQ read failure", "InitializeVrsPseqReadFailure", TestInitializeVrsPseqPropagatesReadFailure, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Propagate VRS PSEQ setup and write failures", "InitializeVrsPseqMoreFailures", TestInitializeVrsPseqPropagatesCtl2AndWriteFailures, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Check Supported protocol probes", "SupportedProtocolProbes", TestSupportedChecksBpmpAndCallerIdProtocols, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Install I2C protocols on Start", "StartInstallsProtocols", TestStartInstallsProtocolsForController, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Use adapter DT property fallback", "StartAdapterFallback", TestStartFallsBackToAdapterProperty, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return DT and protocol install failures", "StartFailureBranches", TestStartReturnsDeviceTreeAndInstallFailures, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Return protocol and cleanup failures", "StartCleanupFailures", TestStartReturnsProtocolAndCleanupFailures, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Stop controller and child paths", "StopPaths", TestStopHandlesControllerAndChildPaths, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);
  AddTestCase (Suite, "Initialize driver binding and connect controllers", "InitializeDriver", TestInitializeInstallsBindingAndConnectsControllers, BpmpI2cUnitTestSetup, BpmpI2cUnitTestTeardown, NULL);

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
