/** @file

  Host-based unit tests for MctpMmDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiMm.h>
#include <Uefi.h>
#include <HostBasedTestStubLib/MmServicesTableStubLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DtPlatformDtbLoaderLib.h>
#include <Library/FdtLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/MctpProtocol.h>
#include <Protocol/MmCommunication2.h>

#include "../MctpMmComm.h"

#define UNIT_TEST_NAME     "MctpMmDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_HANDLER_HANDLE  ((EFI_HANDLE)(UINTN)0x1234)
#define TEST_PHYSICAL        ((VOID *)(UINTN)0xAABBCCDD)
#define TEST_HANDLE_COUNT    4
#define TEST_DATA_SIZE       32
#define TEST_DTB_BASE        ((VOID *)(UINTN)0x55667788)
#define TEST_SOCKET_OFFSET   0x10
#define TEST_SPI_OFFSET      0x20
#define TEST_EROT_OFFSET     0x30

typedef struct {
  NVIDIA_MCTP_PROTOCOL    Protocol;
  CHAR16                  Name[MCTP_MM_DEVICE_NAME_LENGTH];
  UINT8                   DeviceType;
  UINT8                   Socket;
} TEST_MCTP_DEVICE;

STATIC UINT8                           mCommBuffer[MCTP_COMM_BUFFER_SIZE];
STATIC EFI_MM_COMMUNICATION2_PROTOCOL  mMmCommunication;
STATIC EFI_STATUS                      mCommunicateStatus;
STATIC EFI_STATUS                      mMmReturnStatus;
STATIC UINTN                           mCommunicateCallCount;
STATIC UINTN                           mLastCommSize;
STATIC UINTN                           mLastFunction;
STATIC UINTN                           mLastMaxCount;
STATIC UINT8                           mLastMmIndex;
STATIC BOOLEAN                         mLastIsRequest;
STATIC UINT8                           mLastRspMsgTag;
STATIC UINT8                           mLastReqMsgTag;
STATIC UINTN                           mLastTimeoutMs;
STATIC UINTN                           mLastLength;
STATIC UINTN                           mLastRequestLength;
STATIC UINTN                           mLastResponseBufferLength;
STATIC UINT8                           mLastData[TEST_DATA_SIZE];
STATIC UINT8                           mReplyData[TEST_DATA_SIZE];
STATIC UINTN                           mInitializeNumDevices;
STATIC UINTN                           mGetDevicesCount;
STATIC MCTP_MM_DEVICE_INFO             mGetDevicesInfo[TEST_HANDLE_COUNT];
STATIC UINT8                           mReplyMsgTag;
STATIC UINTN                           mReplyLength;
STATIC UINTN                           mReplyResponseLength;

STATIC EFI_STATUS  mDtPlatformLoadDtbStatus;
STATIC UINTN       mDtPlatformLoadDtbCallCount;
STATIC VOID        *mDtPlatformDtb;
STATIC UINTN       mDtPlatformDtbSize;
STATIC UINTN       mConvertPointerCallCount;
STATIC EFI_STATUS  mConvertPointerStatus;

STATIC TEST_MCTP_DEVICE  mTestDevices[TEST_HANDLE_COUNT];
STATIC EFI_HANDLE        mMmHandles[TEST_HANDLE_COUNT];
STATIC UINTN             mMmHandleCount;
STATIC EFI_STATUS        mMmLocateHandleStatus;
STATIC EFI_STATUS        mMmHandleProtocolStatus;
STATIC INTN              mMmHandleProtocolFailIndex;
STATIC BOOLEAN           mMmHandleProtocolReturnsNull;
STATIC UINTN             mMmLocateHandleCallCount;
STATIC UINTN             mMmHandleProtocolCallCount;
STATIC UINTN             mMmiHandlerRegisterCallCount;
STATIC EFI_STATUS        mMmiHandlerRegisterStatus;

STATIC UINTN       mProtocolGetAttributesCallCount;
STATIC UINTN       mProtocolSendCallCount;
STATIC UINTN       mProtocolRecvCallCount;
STATIC UINTN       mProtocolDoRequestCallCount;
STATIC EFI_STATUS  mProtocolSendStatus;
STATIC EFI_STATUS  mProtocolRecvStatus;
STATIC EFI_STATUS  mProtocolDoRequestStatus;
STATIC UINTN       mProtocolLastIndex;
STATIC UINT8       mProtocolLastData[TEST_DATA_SIZE];
STATIC UINTN       mProtocolLastLength;
STATIC UINTN       mProtocolLastTimeoutMs;
STATIC UINTN       mProtocolLastResponseBufferLength;
STATIC UINT8       mProtocolResponseData[TEST_DATA_SIZE];
STATIC UINTN       mProtocolResponseLength;
STATIC UINT8       mProtocolReplyMsgTag;

STATIC CHAR8    mSpiName[]        = "spi@0";
STATIC CHAR8    mErotName[]       = "erot@0";
STATIC CHAR8    mOtherName[]      = "flash@0";
STATIC CHAR8    mDisabledStatus[] = "disabled";
STATIC UINT32   mFdtRegProperty;
STATIC UINTN    mFdtSocketCount;
STATIC INT32    mFdtFirstSubnode;
STATIC BOOLEAN  mFdtUseErotSubnodeName;
STATIC BOOLEAN  mFdtHasReg;
STATIC BOOLEAN  mFdtBadRegLength;
STATIC BOOLEAN  mFdtSpiDisabled;
STATIC BOOLEAN  mFdtErotDisabled;
STATIC UINT32   mFdtNodeChipSelect;

STATIC EFI_STATUS  mLocateProtocolStatus;
STATIC UINTN       mLocateProtocolCallCount;
STATIC EFI_STATUS  mInstallStatus;
STATIC UINTN       mInstallCallCount;
STATIC EFI_STATUS  mCreateEventStatus;
STATIC UINTN       mCreateEventCallCount;
STATIC UINTN       mCloseEventCallCount;

UINT32
EFIAPI
Fdt32ToCpu (
  IN UINT32  Value
  )
{
  return SwapBytes32 (Value);
}

INT32
EFIAPI
FdtPathOffset (
  IN CONST VOID   *Fdt,
  IN CONST CHAR8  *Path
  )
{
  UINTN  Socket;

  assert_ptr_equal (Fdt, TEST_DTB_BASE);
  assert_non_null (Path);

  if (AsciiStrnCmp (Path, "/socket@", AsciiStrLen ("/socket@")) != 0) {
    return -FDT_ERR_NOTFOUND;
  }

  Socket = AsciiStrDecimalToUintn (Path + AsciiStrLen ("/socket@"));
  if (Socket >= mFdtSocketCount) {
    return -FDT_ERR_NOTFOUND;
  }

  return TEST_SOCKET_OFFSET + (INT32)Socket;
}

INT32
EFIAPI
FdtFirstSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       ParentOffset
  )
{
  assert_ptr_equal (Fdt, TEST_DTB_BASE);

  if ((ParentOffset >= TEST_SOCKET_OFFSET) &&
      (ParentOffset < TEST_SOCKET_OFFSET + (INT32)mFdtSocketCount))
  {
    return TEST_SPI_OFFSET;
  }

  if (ParentOffset == TEST_SPI_OFFSET) {
    return mFdtFirstSubnode;
  }

  return -FDT_ERR_NOTFOUND;
}

INT32
EFIAPI
FdtNextSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  assert_ptr_equal (Fdt, TEST_DTB_BASE);
  assert_true ((NodeOffset == TEST_SPI_OFFSET) || (NodeOffset == mFdtFirstSubnode));

  return -FDT_ERR_NOTFOUND;
}

CONST CHAR8 *
EFIAPI
FdtGetName (
  IN  VOID   *Fdt,
  IN  INT32  NodeOffset,
  OUT INT32  *Length OPTIONAL
  )
{
  CONST CHAR8  *Name;

  assert_ptr_equal (Fdt, TEST_DTB_BASE);

  switch (NodeOffset) {
    case TEST_SPI_OFFSET:
      Name = mSpiName;
      break;
    case TEST_EROT_OFFSET:
      Name = mFdtUseErotSubnodeName ? mErotName : mOtherName;
      break;
    default:
      fail_msg ("unexpected FDT node offset %d", NodeOffset);
      return NULL;
  }

  if (Length != NULL) {
    *Length = (INT32)AsciiStrLen (Name);
  }

  return Name;
}

CONST VOID *
EFIAPI
FdtGetProp (
  IN  CONST VOID   *Fdt,
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Name,
  OUT INT32        *Length OPTIONAL
  )
{
  assert_ptr_equal (Fdt, TEST_DTB_BASE);

  if (AsciiStrCmp (Name, "status") == 0) {
    if (((NodeOffset == TEST_SPI_OFFSET) && !mFdtSpiDisabled) ||
        ((NodeOffset == TEST_EROT_OFFSET) && !mFdtErotDisabled))
    {
      return NULL;
    }

    if (Length != NULL) {
      *Length = sizeof (mDisabledStatus);
    }

    return mDisabledStatus;
  }

  assert_int_equal (NodeOffset, TEST_EROT_OFFSET);
  assert_string_equal (Name, "reg");
  if (!mFdtHasReg) {
    return NULL;
  }

  if (Length != NULL) {
    *Length = mFdtBadRegLength ? (INT32)sizeof (UINT16) : (INT32)sizeof (mFdtRegProperty);
  }

  mFdtRegProperty = SwapBytes32 (mFdtNodeChipSelect);
  return &mFdtRegProperty;
}

#include "../MctpMmDxe.c"
#include "../MctpMmComm.c"

#define mNumDevices  mStandaloneNumDevices
#include "../MctpStandaloneMm.c"
#undef mNumDevices

EFI_STATUS
EFIAPI
DtPlatformLoadDtb (
  OUT VOID   **DtbBase,
  OUT UINTN  *DtbSize
  )
{
  mDtPlatformLoadDtbCallCount++;

  if (EFI_ERROR (mDtPlatformLoadDtbStatus)) {
    return mDtPlatformLoadDtbStatus;
  }

  *DtbBase = mDtPlatformDtb;
  *DtbSize = mDtPlatformDtbSize;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
EfiConvertPointer (
  IN UINTN  DebugDisposition,
  IN VOID   **Address
  )
{
  mConvertPointerCallCount++;
  assert_int_equal (DebugDisposition, 0);
  assert_non_null (Address);

  return mConvertPointerStatus;
}

STATIC
UINTN
DeviceIndexFromProtocol (
  IN NVIDIA_MCTP_PROTOCOL  *Protocol
  )
{
  UINTN  Index;

  for (Index = 0; Index < ARRAY_SIZE (mTestDevices); Index++) {
    if (Protocol == &mTestDevices[Index].Protocol) {
      return Index;
    }
  }

  assert_true (FALSE);
  return MAX_UINTN;
}

STATIC
EFI_STATUS
EFIAPI
TestProtocolGetDeviceAttributes (
  IN  NVIDIA_MCTP_PROTOCOL    *This,
  OUT MCTP_DEVICE_ATTRIBUTES  *Attributes
  )
{
  UINTN  Index;

  mProtocolGetAttributesCallCount++;
  Index = DeviceIndexFromProtocol (This);

  Attributes->DeviceName = mTestDevices[Index].Name;
  Attributes->DeviceType = mTestDevices[Index].DeviceType;
  Attributes->Socket     = mTestDevices[Index].Socket;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestProtocolSend (
  IN     NVIDIA_MCTP_PROTOCOL  *This,
  IN     BOOLEAN               IsRequest,
  IN     CONST VOID            *Message,
  IN     UINTN                 Length,
  IN OUT UINT8                 *MsgTag
  )
{
  mProtocolSendCallCount++;
  mProtocolLastIndex  = DeviceIndexFromProtocol (This);
  mLastIsRequest      = IsRequest;
  mProtocolLastLength = Length;
  assert_true (Length <= sizeof (mProtocolLastData));
  CopyMem (mProtocolLastData, Message, Length);

  if (!EFI_ERROR (mProtocolSendStatus)) {
    *MsgTag = mProtocolReplyMsgTag;
  }

  return mProtocolSendStatus;
}

STATIC
EFI_STATUS
EFIAPI
TestProtocolRecv (
  IN     NVIDIA_MCTP_PROTOCOL  *This,
  IN     UINTN                 TimeoutMs,
  OUT    VOID                  *Message,
  IN OUT UINTN                 *Length,
  OUT    UINT8                 *MsgTag
  )
{
  mProtocolRecvCallCount++;
  mProtocolLastIndex     = DeviceIndexFromProtocol (This);
  mProtocolLastTimeoutMs = TimeoutMs;
  mProtocolLastLength    = *Length;

  if (!EFI_ERROR (mProtocolRecvStatus)) {
    assert_true (mProtocolResponseLength <= *Length);
    CopyMem (Message, mProtocolResponseData, mProtocolResponseLength);
    *Length = mProtocolResponseLength;
    *MsgTag = mProtocolReplyMsgTag;
  }

  return mProtocolRecvStatus;
}

STATIC
EFI_STATUS
EFIAPI
TestProtocolDoRequest (
  IN  NVIDIA_MCTP_PROTOCOL  *This,
  IN  VOID                  *Request,
  IN  UINTN                 RequestLength,
  OUT VOID                  *ResponseBuffer,
  IN  UINTN                 ResponseBufferLength,
  OUT UINTN                 *ResponseLength
  )
{
  mProtocolDoRequestCallCount++;
  mProtocolLastIndex                = DeviceIndexFromProtocol (This);
  mProtocolLastLength               = RequestLength;
  mProtocolLastResponseBufferLength = ResponseBufferLength;
  assert_true (RequestLength <= sizeof (mProtocolLastData));
  CopyMem (mProtocolLastData, Request, RequestLength);

  if (!EFI_ERROR (mProtocolDoRequestStatus)) {
    assert_true (mProtocolResponseLength <= ResponseBufferLength);
    CopyMem (ResponseBuffer, mProtocolResponseData, mProtocolResponseLength);
    *ResponseLength = mProtocolResponseLength;
  }

  return mProtocolDoRequestStatus;
}

STATIC
VOID
InitTestDevice (
  IN UINTN         Index,
  IN CONST CHAR16  *Name,
  IN UINT8         DeviceType,
  IN UINT8         Socket
  )
{
  ZeroMem (&mTestDevices[Index], sizeof (mTestDevices[Index]));

  mTestDevices[Index].Protocol.GetDeviceAttributes = TestProtocolGetDeviceAttributes;
  mTestDevices[Index].Protocol.Send                = TestProtocolSend;
  mTestDevices[Index].Protocol.Recv                = TestProtocolRecv;
  mTestDevices[Index].Protocol.DoRequest           = TestProtocolDoRequest;
  mTestDevices[Index].DeviceType                   = DeviceType;
  mTestDevices[Index].Socket                       = Socket;
  StrCpyS (mTestDevices[Index].Name, MCTP_MM_DEVICE_NAME_LENGTH, Name);
}

STATIC
EFI_STATUS
EFIAPI
TestMmLocateHandle (
  IN     EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN     EFI_GUID                *Protocol OPTIONAL,
  IN     VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN                   *BufferSize,
  OUT    EFI_HANDLE              *Buffer
  )
{
  UINTN  Index;
  UINTN  RequiredSize;

  mMmLocateHandleCallCount++;
  assert_int_equal (SearchType, ByProtocol);
  assert_true (CompareGuid (Protocol, &gNVIDIAMctpProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (BufferSize);

  if (EFI_ERROR (mMmLocateHandleStatus)) {
    return mMmLocateHandleStatus;
  }

  RequiredSize = mMmHandleCount * sizeof (EFI_HANDLE);
  if (*BufferSize < RequiredSize) {
    *BufferSize = RequiredSize;
    return EFI_BUFFER_TOO_SMALL;
  }

  assert_non_null (Buffer);
  for (Index = 0; Index < mMmHandleCount; Index++) {
    Buffer[Index] = mMmHandles[Index];
  }

  *BufferSize = RequiredSize;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestMmHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  UINTN  Index;

  mMmHandleProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gNVIDIAMctpProtocolGuid));
  assert_non_null (Interface);

  for (Index = 0; Index < mMmHandleCount; Index++) {
    if (Handle != mMmHandles[Index]) {
      continue;
    }

    if ((mMmHandleProtocolFailIndex >= 0) &&
        ((UINTN)mMmHandleProtocolFailIndex == Index))
    {
      return mMmHandleProtocolStatus;
    }

    *Interface = mMmHandleProtocolReturnsNull ? NULL : &mTestDevices[Index].Protocol;
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
TestMmiHandlerRegister (
  IN  EFI_MM_HANDLER_ENTRY_POINT  Handler,
  IN  CONST EFI_GUID              *HandlerType OPTIONAL,
  OUT EFI_HANDLE                  *DispatchHandle
  )
{
  mMmiHandlerRegisterCallCount++;
  assert_ptr_equal (Handler, MctpMmHandler);
  assert_true (CompareGuid (HandlerType, &gNVIDIAMctpProtocolGuid));
  assert_non_null (DispatchHandle);

  if (!EFI_ERROR (mMmiHandlerRegisterStatus)) {
    *DispatchHandle = TEST_HANDLER_HANDLE;
  }

  return mMmiHandlerRegisterStatus;
}

STATIC
EFI_STATUS
EFIAPI
TestLocateProtocol (
  IN  EFI_GUID  *Protocol,
  IN  VOID      *Registration OPTIONAL,
  OUT VOID      **Interface
  )
{
  mLocateProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gEfiMmCommunication2ProtocolGuid));
  assert_null (Registration);
  assert_non_null (Interface);

  if (EFI_ERROR (mLocateProtocolStatus)) {
    return mLocateProtocolStatus;
  }

  *Interface = &mMmCommunication;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  VA_LIST   Args;
  EFI_GUID  *Protocol;
  VOID      *Interface;

  mInstallCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  Protocol = VA_ARG (Args, EFI_GUID *);
  assert_true (CompareGuid (Protocol, &gNVIDIAMctpProtocolGuid));
  Interface = VA_ARG (Args, VOID *);
  assert_non_null (Interface);
  Protocol = VA_ARG (Args, EFI_GUID *);
  assert_null (Protocol);
  VA_END (Args);

  return mInstallStatus;
}

STATIC
EFI_STATUS
EFIAPI
TestCreateEventEx (
  IN  UINT32            Type,
  IN  EFI_TPL           NotifyTpl,
  IN  EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN  CONST VOID        *NotifyContext OPTIONAL,
  IN  CONST EFI_GUID    *EventGroup OPTIONAL,
  OUT EFI_EVENT         *Event
  )
{
  mCreateEventCallCount++;
  assert_int_equal (Type, EVT_NOTIFY_SIGNAL);
  assert_int_equal (NotifyTpl, TPL_NOTIFY);
  assert_ptr_equal (NotifyFunction, MctpMmAddressChangeNotify);
  assert_null (NotifyContext);
  assert_true (CompareGuid (EventGroup, &gEfiEventVirtualAddressChangeGuid));
  assert_non_null (Event);

  if (EFI_ERROR (mCreateEventStatus)) {
    return mCreateEventStatus;
  }

  *Event = (EFI_EVENT)(UINTN)0x12345678;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  mCloseEventCallCount++;
  assert_non_null (Event);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestMmCommunicate (
  IN CONST EFI_MM_COMMUNICATION2_PROTOCOL  *This,
  IN OUT VOID                              *CommBufferPhysical,
  IN OUT VOID                              *CommBufferVirtual,
  IN OUT UINTN                             *CommSize OPTIONAL
  )
{
  EFI_MM_COMMUNICATE_HEADER  *MmHeader;
  MCTP_COMM_HEADER           *CommHeader;
  MCTP_COMM_INITIALIZE       *InitializePayload;
  MCTP_COMM_GET_DEVICES      *GetDevicesPayload;
  MCTP_COMM_SEND             *SendPayload;
  MCTP_COMM_RECV             *RecvPayload;
  MCTP_COMM_DO_REQUEST       *DoRequestPayload;
  UINTN                      Index;
  UINTN                      CopyCount;

  mCommunicateCallCount++;
  assert_ptr_equal (This, mMctpMmCommProtocol);
  assert_ptr_equal (CommBufferPhysical, mMctpMmCommBufferPhysical);
  assert_ptr_equal (CommBufferVirtual, mMctpMmCommBuffer);
  assert_non_null (CommSize);
  mLastCommSize = *CommSize;

  if (EFI_ERROR (mCommunicateStatus)) {
    return mCommunicateStatus;
  }

  MmHeader   = (EFI_MM_COMMUNICATE_HEADER *)CommBufferVirtual;
  CommHeader = (MCTP_COMM_HEADER *)MmHeader->Data;
  assert_true (CompareGuid (&MmHeader->HeaderGuid, &gNVIDIAMctpProtocolGuid));

  mLastFunction            = CommHeader->Function;
  CommHeader->ReturnStatus = mMmReturnStatus;
  if (EFI_ERROR (mMmReturnStatus)) {
    return EFI_SUCCESS;
  }

  switch (CommHeader->Function) {
    case MCTP_COMM_FUNCTION_INITIALIZE:
      InitializePayload             = (MCTP_COMM_INITIALIZE *)CommHeader->Data;
      InitializePayload->NumDevices = mInitializeNumDevices;
      break;

    case MCTP_COMM_FUNCTION_GET_DEVICES:
      GetDevicesPayload        = (MCTP_COMM_GET_DEVICES *)CommHeader->Data;
      mLastMaxCount            = GetDevicesPayload->MaxCount;
      GetDevicesPayload->Count = mGetDevicesCount;
      CopyCount                = MIN (mGetDevicesCount, GetDevicesPayload->MaxCount);
      for (Index = 0; Index < CopyCount; Index++) {
        CopyMem (
          &GetDevicesPayload->Devices[Index],
          &mGetDevicesInfo[Index],
          sizeof (GetDevicesPayload->Devices[Index])
          );
      }

      break;

    case MCTP_COMM_FUNCTION_SEND:
      SendPayload    = (MCTP_COMM_SEND *)CommHeader->Data;
      mLastMmIndex   = SendPayload->MmIndex;
      mLastIsRequest = SendPayload->IsRequest;
      mLastRspMsgTag = SendPayload->RspMsgTag;
      mLastLength    = SendPayload->Length;
      assert_true (SendPayload->Length <= sizeof (mLastData));
      CopyMem (mLastData, SendPayload->Data, SendPayload->Length);
      SendPayload->ReqMsgTag = mReplyMsgTag;
      break;

    case MCTP_COMM_FUNCTION_RECV:
      RecvPayload         = (MCTP_COMM_RECV *)CommHeader->Data;
      mLastMmIndex        = RecvPayload->MmIndex;
      mLastTimeoutMs      = RecvPayload->TimeoutMs;
      mLastLength         = RecvPayload->MaxLength;
      RecvPayload->Length = mReplyLength;
      RecvPayload->MsgTag = mReplyMsgTag;
      assert_true (mReplyLength <= RecvPayload->MaxLength);
      CopyMem (RecvPayload->Data, mReplyData, mReplyLength);
      break;

    case MCTP_COMM_FUNCTION_DO_REQUEST:
      DoRequestPayload          = (MCTP_COMM_DO_REQUEST *)CommHeader->Data;
      mLastMmIndex              = DoRequestPayload->MmIndex;
      mLastRequestLength        = DoRequestPayload->RequestLength;
      mLastResponseBufferLength = DoRequestPayload->ResponseBufferLength;
      assert_true (DoRequestPayload->RequestLength <= sizeof (mLastData));
      CopyMem (mLastData, DoRequestPayload->Data, DoRequestPayload->RequestLength);
      DoRequestPayload->ResponseLength = mReplyResponseLength;
      if (mReplyResponseLength <= DoRequestPayload->ResponseBufferLength) {
        CopyMem (DoRequestPayload->Data, mReplyData, mReplyResponseLength);
      }

      break;

    default:
      break;
  }

  return EFI_SUCCESS;
}

STATIC
VOID
FreeDriverAllocations (
  VOID
  )
{
  if (mPrivate != NULL) {
    FreePool (mPrivate);
    mPrivate = NULL;
  }

  if ((mMctpMmCommBuffer != NULL) && (mMctpMmCommBuffer != mCommBuffer)) {
    FreePool (mMctpMmCommBuffer);
  }

  mMctpMmCommBuffer = NULL;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  UINTN  Index;

  FreeDriverAllocations ();

  ZeroMem (mCommBuffer, sizeof (mCommBuffer));
  ZeroMem (&mMmCommunication, sizeof (mMmCommunication));
  ZeroMem (mGetDevicesInfo, sizeof (mGetDevicesInfo));
  ZeroMem (mLastData, sizeof (mLastData));
  ZeroMem (mReplyData, sizeof (mReplyData));
  ZeroMem (mTestDevices, sizeof (mTestDevices));
  ZeroMem (mMmHandles, sizeof (mMmHandles));
  ZeroMem (mProtocols, sizeof (mProtocols));
  ZeroMem (mProtocolLastData, sizeof (mProtocolLastData));
  ZeroMem (mProtocolResponseData, sizeof (mProtocolResponseData));

  mMmCommunication.Communicate = TestMmCommunicate;
  mMctpMmCommProtocol          = &mMmCommunication;
  mMctpMmCommBuffer            = mCommBuffer;
  mMctpMmCommBufferPhysical    = TEST_PHYSICAL;
  mCommunicateStatus           = EFI_SUCCESS;
  mMmReturnStatus              = EFI_SUCCESS;
  mCommunicateCallCount        = 0;
  mLastCommSize                = 0;
  mLastFunction                = MCTP_COMM_FUNCTION_NOOP;
  mLastMaxCount                = 0;
  mLastMmIndex                 = MAX_UINT8;
  mLastIsRequest               = FALSE;
  mLastRspMsgTag               = 0;
  mLastReqMsgTag               = 0;
  mLastTimeoutMs               = 0;
  mLastLength                  = 0;
  mLastRequestLength           = 0;
  mLastResponseBufferLength    = 0;
  mInitializeNumDevices        = 0;
  mGetDevicesCount             = 0;
  mReplyMsgTag                 = 0x5A;
  mReplyLength                 = 0;
  mReplyResponseLength         = 0;

  mDtPlatformLoadDtbStatus    = EFI_NOT_FOUND;
  mDtPlatformLoadDtbCallCount = 0;
  mDtPlatformDtb              = TEST_DTB_BASE;
  mDtPlatformDtbSize          = 0;
  mConvertPointerCallCount    = 0;
  mConvertPointerStatus       = EFI_SUCCESS;
  mFdtSocketCount             = 0;
  mFdtFirstSubnode            = TEST_EROT_OFFSET;
  mFdtUseErotSubnodeName      = TRUE;
  mFdtHasReg                  = TRUE;
  mFdtBadRegLength            = FALSE;
  mFdtSpiDisabled             = FALSE;
  mFdtErotDisabled            = FALSE;
  mFdtNodeChipSelect          = 0;
  mLocateProtocolStatus       = EFI_SUCCESS;
  mLocateProtocolCallCount    = 0;
  mInstallStatus              = EFI_SUCCESS;
  mInstallCallCount           = 0;
  mCreateEventStatus          = EFI_SUCCESS;
  mCreateEventCallCount       = 0;
  mCloseEventCallCount        = 0;

  mPrivate            = NULL;
  mNumDevices         = 0;
  mAddressChangeEvent = NULL;

  mStandaloneNumDevices        = 0;
  mHandlerHandle               = NULL;
  mMmHandleCount               = 2;
  mMmLocateHandleStatus        = EFI_SUCCESS;
  mMmHandleProtocolStatus      = EFI_NOT_FOUND;
  mMmHandleProtocolFailIndex   = -1;
  mMmHandleProtocolReturnsNull = FALSE;
  mMmLocateHandleCallCount     = 0;
  mMmHandleProtocolCallCount   = 0;
  mMmiHandlerRegisterCallCount = 0;
  mMmiHandlerRegisterStatus    = EFI_SUCCESS;

  mProtocolGetAttributesCallCount   = 0;
  mProtocolSendCallCount            = 0;
  mProtocolRecvCallCount            = 0;
  mProtocolDoRequestCallCount       = 0;
  mProtocolSendStatus               = EFI_SUCCESS;
  mProtocolRecvStatus               = EFI_SUCCESS;
  mProtocolDoRequestStatus          = EFI_SUCCESS;
  mProtocolLastIndex                = MAX_UINTN;
  mProtocolLastLength               = 0;
  mProtocolLastTimeoutMs            = 0;
  mProtocolLastResponseBufferLength = 0;
  mProtocolResponseLength           = 0;
  mProtocolReplyMsgTag              = 0x6B;

  for (Index = 0; Index < ARRAY_SIZE (mMmHandles); Index++) {
    mMmHandles[Index] = (EFI_HANDLE)(UINTN)(0x1000 + Index);
  }

  InitTestDevice (0, L"EROT0", DEVICE_TYPE_EROT, 0);
  InitTestDevice (1, L"EROT1", DEVICE_TYPE_EROT, 1);
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  UefiBootServicesTableInit ();
  if (gMmst != NULL) {
    MmServicesTableDeinit ();
  }

  MmServicesTableInit ();
  gMmst->MmLocateHandle                  = TestMmLocateHandle;
  gMmst->MmHandleProtocol                = TestMmHandleProtocol;
  gMmst->MmiHandlerRegister              = TestMmiHandlerRegister;
  gBS->LocateProtocol                    = TestLocateProtocol;
  gBS->InstallMultipleProtocolInterfaces = TestInstallMultipleProtocolInterfaces;
  gBS->CreateEventEx                     = TestCreateEventEx;
  gBS->CloseEvent                        = TestCloseEvent;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestCleanup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FreeDriverAllocations ();

  UefiBootServicesTableDeinit ();
  if (gMmst != NULL) {
    MmServicesTableDeinit ();
  }
}

STATIC
MCTP_COMM_HEADER *
BuildHandlerMessage (
  IN OUT UINT8  *Buffer,
  IN     UINTN  Function,
  IN     UINTN  PayloadSize,
  OUT    UINTN  *CommBufferSize
  )
{
  MCTP_COMM_HEADER  *Header;

  ZeroMem (Buffer, MCTP_COMM_BUFFER_SIZE);
  Header               = (MCTP_COMM_HEADER *)Buffer;
  Header->Function     = Function;
  Header->ReturnStatus = EFI_NOT_READY;
  *CommBufferSize      = MCTP_COMM_HEADER_SIZE + PayloadSize;

  return Header;
}

STATIC
VOID
SetStandaloneProtocols (
  IN UINTN  Count
  )
{
  UINTN  Index;

  mStandaloneNumDevices = Count;
  for (Index = 0; Index < Count; Index++) {
    mProtocols[Index] = &mTestDevices[Index].Protocol;
  }
}

STATIC
VOID
SetGetDevicesInfo (
  IN UINTN   Index,
  IN UINT8   MmIndex,
  IN UINT8   Type,
  IN UINT8   Socket,
  IN CHAR16  *Name
  )
{
  mGetDevicesInfo[Index].MmIndex = MmIndex;
  mGetDevicesInfo[Index].Type    = Type;
  mGetDevicesInfo[Index].Socket  = Socket;
  StrCpyS (mGetDevicesInfo[Index].Name, MCTP_MM_DEVICE_NAME_LENGTH, Name);
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitCommBufferBuildsHeader (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *MmHeader;
  MCTP_COMM_HEADER           *CommHeader;
  VOID                       *DataPtr;

  DataPtr = NULL;
  UT_ASSERT_NOT_EFI_ERROR (
    MctpMmInitCommBuffer (
      &DataPtr,
      sizeof (UINT32),
      MCTP_COMM_FUNCTION_SEND
      )
    );

  MmHeader   = (EFI_MM_COMMUNICATE_HEADER *)mCommBuffer;
  CommHeader = (MCTP_COMM_HEADER *)MmHeader->Data;
  UT_ASSERT_TRUE (CompareGuid (&MmHeader->HeaderGuid, &gNVIDIAMctpProtocolGuid));
  UT_ASSERT_EQUAL (MmHeader->MessageLength, sizeof (UINT32) + MCTP_COMM_HEADER_SIZE);
  UT_ASSERT_EQUAL (CommHeader->Function, MCTP_COMM_FUNCTION_SEND);
  UT_ASSERT_EQUAL (CommHeader->ReturnStatus, EFI_PROTOCOL_ERROR);
  UT_ASSERT_EQUAL (DataPtr, CommHeader->Data);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitCommBufferRejectsOversize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    MctpMmInitCommBuffer (NULL, MCTP_COMM_BUFFER_SIZE, MCTP_COMM_FUNCTION_SEND),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendInitializeCopiesNumDevices (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NumDevices;

  NumDevices            = 0;
  mInitializeNumDevices = 3;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmSendInitialize (&NumDevices));
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, MCTP_COMM_FUNCTION_INITIALIZE);
  UT_ASSERT_EQUAL (NumDevices, 3);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendGetDevicesCopiesReply (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_MM_DEVICE_INFO  Devices[2];
  UINTN                Count;

  SetGetDevicesInfo (0, 7, DEVICE_TYPE_EROT, 2, L"EROT-A");
  SetGetDevicesInfo (1, 9, DEVICE_TYPE_UNKNOWN, 3, L"EROT-B");
  mGetDevicesCount = 2;
  ZeroMem (Devices, sizeof (Devices));
  Count = 0;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmSendGetDevices (ARRAY_SIZE (Devices), &Count, Devices));
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, MCTP_COMM_FUNCTION_GET_DEVICES);
  UT_ASSERT_EQUAL (mLastMaxCount, ARRAY_SIZE (Devices));
  UT_ASSERT_EQUAL (Count, 2);
  UT_ASSERT_EQUAL (Devices[0].MmIndex, 7);
  UT_ASSERT_EQUAL (Devices[0].Socket, 2);
  UT_ASSERT_EQUAL (StrCmp (Devices[0].Name, L"EROT-A"), 0);
  UT_ASSERT_EQUAL (Devices[1].Type, DEVICE_TYPE_UNKNOWN);
  UT_ASSERT_EQUAL (StrCmp (Devices[1].Name, L"EROT-B"), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendGetDevicesRejectsTooManyReplyDevices (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_MM_DEVICE_INFO  Devices[1];
  UINTN                Count;

  mGetDevicesCount = 2;
  Count            = 0;

  UT_EXPECT_ASSERT_FAILURE (
    MctpMmSendGetDevices (ARRAY_SIZE (Devices), &Count, Devices),
    NULL
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, MCTP_COMM_FUNCTION_GET_DEVICES);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendSendPacksPayloadAndReturnsTag (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Message[] = { 0x10, 0x11, 0x12 };
  UINT8  MsgTag;

  MsgTag       = 0x34;
  mReplyMsgTag = 0x7C;

  UT_ASSERT_NOT_EFI_ERROR (
    MctpMmSendSend (2, TRUE, Message, sizeof (Message), &MsgTag)
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, MCTP_COMM_FUNCTION_SEND);
  UT_ASSERT_EQUAL (mLastMmIndex, 2);
  UT_ASSERT_TRUE (mLastIsRequest);
  UT_ASSERT_EQUAL (mLastRspMsgTag, 0x34);
  UT_ASSERT_EQUAL (mLastLength, sizeof (Message));
  UT_ASSERT_MEM_EQUAL (mLastData, Message, sizeof (Message));
  UT_ASSERT_EQUAL (MsgTag, 0x7C);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendRecvCopiesReply (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Expected[] = { 0x21, 0x22, 0x23, 0x24 };
  UINT8  Buffer[8];
  UINT8  MsgTag;
  UINTN  Length;

  CopyMem (mReplyData, Expected, sizeof (Expected));
  mReplyLength = sizeof (Expected);
  mReplyMsgTag = 0x51;
  ZeroMem (Buffer, sizeof (Buffer));
  Length = sizeof (Buffer);
  MsgTag = 0;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmSendRecv (3, 500, Buffer, &Length, &MsgTag));
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, MCTP_COMM_FUNCTION_RECV);
  UT_ASSERT_EQUAL (mLastMmIndex, 3);
  UT_ASSERT_EQUAL (mLastTimeoutMs, 500);
  UT_ASSERT_EQUAL (mLastLength, sizeof (Buffer));
  UT_ASSERT_EQUAL (Length, sizeof (Expected));
  UT_ASSERT_EQUAL (MsgTag, 0x51);
  UT_ASSERT_MEM_EQUAL (Buffer, Expected, sizeof (Expected));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendDoRequestCopiesResponse (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Request[]  = { 0xA0, 0xA1, 0xA2 };
  UINT8  Expected[] = { 0xB0, 0xB1, 0xB2, 0xB3 };
  UINT8  Response[8];
  UINTN  ResponseLength;

  CopyMem (mReplyData, Expected, sizeof (Expected));
  mReplyResponseLength = sizeof (Expected);
  ResponseLength       = 0;
  ZeroMem (Response, sizeof (Response));

  UT_ASSERT_NOT_EFI_ERROR (
    MctpMmSendDoRequest (
      1,
      Request,
      sizeof (Request),
      Response,
      sizeof (Response),
      &ResponseLength
      )
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mLastFunction, MCTP_COMM_FUNCTION_DO_REQUEST);
  UT_ASSERT_EQUAL (mLastMmIndex, 1);
  UT_ASSERT_EQUAL (mLastRequestLength, sizeof (Request));
  UT_ASSERT_EQUAL (mLastResponseBufferLength, sizeof (Response));
  UT_ASSERT_MEM_EQUAL (mLastData, Request, sizeof (Request));
  UT_ASSERT_EQUAL (ResponseLength, sizeof (Expected));
  UT_ASSERT_MEM_EQUAL (Response, Expected, sizeof (Expected));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendDoRequestRejectsOversizedResponse (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Request[] = { 0xA0, 0xA1 };
  UINT8  Response[2];
  UINTN  ResponseLength;

  mReplyResponseLength = sizeof (Response) + 1;
  ResponseLength       = 0;

  UT_ASSERT_STATUS_EQUAL (
    MctpMmSendDoRequest (
      1,
      Request,
      sizeof (Request),
      Response,
      sizeof (Response),
      &ResponseLength
      ),
    EFI_BUFFER_TOO_SMALL
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendReturnsMmStatus (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Message[] = { 0x01 };
  UINT8  MsgTag;

  MsgTag          = 0x44;
  mMmReturnStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    MctpMmSendSend (0, FALSE, Message, sizeof (Message), &MsgTag),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (MsgTag, 0x44);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSendRejectsOversizePayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  MsgTag;

  MsgTag = 0;
  UT_ASSERT_STATUS_EQUAL (
    MctpMmSendSend (0, FALSE, mCommBuffer, MCTP_COMM_BUFFER_SIZE, &MsgTag),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mCommunicateCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestQspiNodeRejectsUntruncatedChipSelect (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  ChipSelect;

  mFdtNodeChipSelect = 256;
  ChipSelect         = 0xff;

  UT_ASSERT_FALSE (MctpMmQspiNodeHasErot (TEST_DTB_BASE, TEST_SPI_OFFSET, MAX_UINT8, &ChipSelect));
  UT_ASSERT_EQUAL (ChipSelect, 0xff);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHasErotDiscoversPresentErot (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtPlatformLoadDtbStatus = EFI_SUCCESS;
  mFdtSocketCount          = 1;

  UT_ASSERT_TRUE (MctpMmHasErot ());
  UT_ASSERT_EQUAL (mDtPlatformLoadDtbCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHasErotReturnsFalseForDiscoveryMisses (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtPlatformLoadDtbStatus = EFI_SUCCESS;
  mFdtSocketCount          = 0;
  UT_ASSERT_FALSE (MctpMmHasErot ());

  mFdtSocketCount = 1;
  mFdtSpiDisabled = TRUE;
  UT_ASSERT_FALSE (MctpMmHasErot ());

  mFdtSpiDisabled        = FALSE;
  mFdtUseErotSubnodeName = FALSE;
  UT_ASSERT_FALSE (MctpMmHasErot ());

  mFdtUseErotSubnodeName = TRUE;
  mFdtErotDisabled       = TRUE;
  UT_ASSERT_FALSE (MctpMmHasErot ());

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAddDevicesEnumeratesAndForwardsProtocolCalls (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_DEVICE_ATTRIBUTES  Attributes;
  UINT8                   SendMessage[]  = { 0x31, 0x32, 0x33 };
  UINT8                   RecvExpected[] = { 0x41, 0x42, 0x43 };
  UINT8                   RecvBuffer[8];
  UINT8                   Request[]          = { 0x50, 0x51 };
  UINT8                   ResponseExpected[] = { 0x60, 0x61, 0x62 };
  UINT8                   Response[8];
  UINTN                   Length;
  UINTN                   ResponseLength;
  UINT8                   MsgTag;

  SetGetDevicesInfo (0, 5, DEVICE_TYPE_EROT, 0, L"EROT0");
  SetGetDevicesInfo (1, 6, DEVICE_TYPE_UNKNOWN, 1, L"EROT1");
  mGetDevicesCount = 2;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmAddDevices (4));
  UT_ASSERT_NOT_NULL (mPrivate);
  UT_ASSERT_EQUAL (mNumDevices, 2);
  UT_ASSERT_EQUAL (mPrivate[0].MmIndex, 5);
  UT_ASSERT_EQUAL (mPrivate[1].MmIndex, 6);
  UT_ASSERT_EQUAL (StrCmp (mPrivate[0].Name, L"EROT0"), 0);
  UT_ASSERT_EQUAL (StrCmp (mPrivate[1].Name, L"EROT1"), 0);

  UT_ASSERT_NOT_EFI_ERROR (
    mPrivate[0].Protocol.GetDeviceAttributes (&mPrivate[0].Protocol, &Attributes)
    );
  UT_ASSERT_EQUAL (Attributes.DeviceName, mPrivate[0].Name);
  UT_ASSERT_EQUAL (Attributes.DeviceType, DEVICE_TYPE_EROT);
  UT_ASSERT_EQUAL (Attributes.Socket, 0);

  MsgTag       = 0x02;
  mReplyMsgTag = 0x03;
  UT_ASSERT_NOT_EFI_ERROR (
    mPrivate[1].Protocol.Send (
                           &mPrivate[1].Protocol,
                           TRUE,
                           SendMessage,
                           sizeof (SendMessage),
                           &MsgTag
                           )
    );
  UT_ASSERT_EQUAL (mLastFunction, MCTP_COMM_FUNCTION_SEND);
  UT_ASSERT_EQUAL (mLastMmIndex, 6);
  UT_ASSERT_EQUAL (MsgTag, 0x03);

  CopyMem (mReplyData, RecvExpected, sizeof (RecvExpected));
  mReplyLength = sizeof (RecvExpected);
  mReplyMsgTag = 0x04;
  Length       = sizeof (RecvBuffer);
  MsgTag       = 0;
  ZeroMem (RecvBuffer, sizeof (RecvBuffer));
  UT_ASSERT_NOT_EFI_ERROR (
    mPrivate[0].Protocol.Recv (
                           &mPrivate[0].Protocol,
                           750,
                           RecvBuffer,
                           &Length,
                           &MsgTag
                           )
    );
  UT_ASSERT_EQUAL (mLastFunction, MCTP_COMM_FUNCTION_RECV);
  UT_ASSERT_EQUAL (mLastMmIndex, 5);
  UT_ASSERT_EQUAL (mLastTimeoutMs, 750);
  UT_ASSERT_EQUAL (Length, sizeof (RecvExpected));
  UT_ASSERT_MEM_EQUAL (RecvBuffer, RecvExpected, sizeof (RecvExpected));
  UT_ASSERT_EQUAL (MsgTag, 0x04);

  CopyMem (mReplyData, ResponseExpected, sizeof (ResponseExpected));
  mReplyResponseLength = sizeof (ResponseExpected);
  ResponseLength       = 0;
  ZeroMem (Response, sizeof (Response));
  UT_ASSERT_NOT_EFI_ERROR (
    mPrivate[1].Protocol.DoRequest (
                           &mPrivate[1].Protocol,
                           Request,
                           sizeof (Request),
                           Response,
                           sizeof (Response),
                           &ResponseLength
                           )
    );
  UT_ASSERT_EQUAL (mLastFunction, MCTP_COMM_FUNCTION_DO_REQUEST);
  UT_ASSERT_EQUAL (mLastMmIndex, 6);
  UT_ASSERT_EQUAL (ResponseLength, sizeof (ResponseExpected));
  UT_ASSERT_MEM_EQUAL (Response, ResponseExpected, sizeof (ResponseExpected));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAddDevicesNoDevicesCleansUp (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetDevicesCount = 0;

  UT_ASSERT_STATUS_EQUAL (MctpMmAddDevices (4), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mPrivate, NULL);
  UT_ASSERT_EQUAL (mNumDevices, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAddDevicesCommErrorCleansUp (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMmReturnStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (MctpMmAddDevices (4), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mPrivate, NULL);
  UT_ASSERT_EQUAL (mNumDevices, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeInitializeCleansCommBufferOnInitializeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMctpMmCommProtocol       = NULL;
  mMctpMmCommBuffer         = NULL;
  mMctpMmCommBufferPhysical = NULL;
  mDtPlatformLoadDtbStatus  = EFI_SUCCESS;
  mFdtSocketCount           = 1;
  mMmReturnStatus           = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (MctpMmDxeInitialize (NULL, NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mCommunicateCallCount, 1);
  UT_ASSERT_EQUAL (mMctpMmCommBuffer, NULL);
  UT_ASSERT_EQUAL (mMctpMmCommBufferPhysical, NULL);
  UT_ASSERT_EQUAL (mPrivate, NULL);

  mMctpMmCommBuffer = mCommBuffer;
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAddressChangeConvertsRuntimePointers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SetGetDevicesInfo (0, 0, DEVICE_TYPE_EROT, 0, L"EROT0");
  mGetDevicesCount = 1;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmAddDevices (1));
  mConvertPointerCallCount = 0;

  MctpMmAddressChangeNotify (NULL, NULL);
  UT_ASSERT_EQUAL (mConvertPointerCallCount, 7);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDxeInitializeSkipsMissingErot (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMctpMmCommProtocol       = NULL;
  mMctpMmCommBuffer         = NULL;
  mMctpMmCommBufferPhysical = NULL;
  mDtPlatformLoadDtbStatus  = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (MctpMmDxeInitialize (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mDtPlatformLoadDtbCallCount, 1);
  UT_ASSERT_EQUAL (mMctpMmCommProtocol, NULL);
  UT_ASSERT_EQUAL (mMctpMmCommBuffer, NULL);

  mMctpMmCommBuffer = mCommBuffer;
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStandaloneInitializeRegistersHandler (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (MctpStandaloneMmInitialize (NULL, gMmst));
  UT_ASSERT_EQUAL (mMmiHandlerRegisterCallCount, 1);
  UT_ASSERT_EQUAL (mHandlerHandle, TEST_HANDLER_HANDLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsInvalidBuffers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Size;
  UINT8  Buffer[sizeof (MCTP_COMM_HEADER)];

  Size = 0;
  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, NULL, &Size));
  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Buffer, NULL));

  Size = sizeof (MCTP_COMM_HEADER) - 1;
  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Buffer, &Size));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsUnsupportedFunction (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER  *Header;
  UINTN             Size;

  Header = BuildHandlerMessage (
             mCommBuffer,
             MAX_UINTN,
             sizeof (MCTP_COMM_HEADER) - MCTP_COMM_HEADER_SIZE,
             &Size
             );

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_UNSUPPORTED);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerInitializeFindsProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER      *Header;
  MCTP_COMM_INITIALIZE  *Payload;
  UINTN                 Size;

  Header = BuildHandlerMessage (
             mCommBuffer,
             MCTP_COMM_FUNCTION_INITIALIZE,
             sizeof (*Payload),
             &Size
             );
  Payload = (MCTP_COMM_INITIALIZE *)Header->Data;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (Payload->NumDevices, 2);
  UT_ASSERT_EQUAL (mStandaloneNumDevices, 2);
  UT_ASSERT_EQUAL (mMmLocateHandleCallCount, 1);
  UT_ASSERT_EQUAL (mMmHandleProtocolCallCount, 2);
  UT_ASSERT_EQUAL (mProtocols[0], &mTestDevices[0].Protocol);
  UT_ASSERT_EQUAL (mProtocols[1], &mTestDevices[1].Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerInitializeLocateFailureReturnsNotFound (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER      *Header;
  MCTP_COMM_INITIALIZE  *Payload;
  UINTN                 Size;

  mMmLocateHandleStatus = EFI_DEVICE_ERROR;
  Header                = BuildHandlerMessage (
                            mCommBuffer,
                            MCTP_COMM_FUNCTION_INITIALIZE,
                            sizeof (*Payload),
                            &Size
                            );

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mStandaloneNumDevices, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerGetDevicesCopiesAttributes (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER       *Header;
  MCTP_COMM_GET_DEVICES  *Payload;
  UINTN                  PayloadSize;
  UINTN                  Size;

  SetStandaloneProtocols (2);
  PayloadSize = OFFSET_OF (MCTP_COMM_GET_DEVICES, Devices) +
                (2 * sizeof (Payload->Devices[0]));
  Header = BuildHandlerMessage (
             mCommBuffer,
             MCTP_COMM_FUNCTION_GET_DEVICES,
             PayloadSize,
             &Size
             );
  Payload           = (MCTP_COMM_GET_DEVICES *)Header->Data;
  Payload->MaxCount = 2;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (Payload->Count, 2);
  UT_ASSERT_EQUAL (Payload->Devices[0].MmIndex, 0);
  UT_ASSERT_EQUAL (Payload->Devices[0].Type, DEVICE_TYPE_EROT);
  UT_ASSERT_EQUAL (Payload->Devices[0].Socket, 0);
  UT_ASSERT_EQUAL (StrCmp (Payload->Devices[0].Name, L"EROT0"), 0);
  UT_ASSERT_EQUAL (Payload->Devices[1].MmIndex, 1);
  UT_ASSERT_EQUAL (Payload->Devices[1].Socket, 1);
  UT_ASSERT_EQUAL (StrCmp (Payload->Devices[1].Name, L"EROT1"), 0);
  UT_ASSERT_EQUAL (mProtocolGetAttributesCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerGetDevicesRejectsInvalidSize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER       *Header;
  MCTP_COMM_GET_DEVICES  *Payload;
  UINTN                  PayloadSize;
  UINTN                  Size;

  SetStandaloneProtocols (1);
  PayloadSize = OFFSET_OF (MCTP_COMM_GET_DEVICES, Devices);
  Header      = BuildHandlerMessage (
                  mCommBuffer,
                  MCTP_COMM_FUNCTION_GET_DEVICES,
                  PayloadSize,
                  &Size
                  );
  Payload           = (MCTP_COMM_GET_DEVICES *)Header->Data;
  Payload->MaxCount = 1;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (mProtocolGetAttributesCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerSendCallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER  *Header;
  MCTP_COMM_SEND    *Payload;
  UINT8             Message[] = { 0x01, 0x02, 0x03 };
  UINTN             PayloadSize;
  UINTN             Size;

  SetStandaloneProtocols (2);
  mProtocolReplyMsgTag = 0x71;
  PayloadSize          = OFFSET_OF (MCTP_COMM_SEND, Data) + sizeof (Message);
  Header               = BuildHandlerMessage (mCommBuffer, MCTP_COMM_FUNCTION_SEND, PayloadSize, &Size);
  Payload              = (MCTP_COMM_SEND *)Header->Data;
  Payload->MmIndex     = 1;
  Payload->IsRequest   = TRUE;
  Payload->RspMsgTag   = 0x32;
  Payload->Length      = sizeof (Message);
  CopyMem (Payload->Data, Message, sizeof (Message));

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mProtocolSendCallCount, 1);
  UT_ASSERT_EQUAL (mProtocolLastIndex, 1);
  UT_ASSERT_TRUE (mLastIsRequest);
  UT_ASSERT_EQUAL (mProtocolLastLength, sizeof (Message));
  UT_ASSERT_MEM_EQUAL (mProtocolLastData, Message, sizeof (Message));
  UT_ASSERT_EQUAL (Payload->ReqMsgTag, 0x71);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerSendRejectsInvalidSize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER  *Header;
  MCTP_COMM_SEND    *Payload;
  UINTN             PayloadSize;
  UINTN             Size;

  SetStandaloneProtocols (1);
  PayloadSize      = OFFSET_OF (MCTP_COMM_SEND, Data) + 1;
  Header           = BuildHandlerMessage (mCommBuffer, MCTP_COMM_FUNCTION_SEND, PayloadSize, &Size);
  Payload          = (MCTP_COMM_SEND *)Header->Data;
  Payload->MmIndex = 0;
  Payload->Length  = 2;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (mProtocolSendCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRecvCallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER  *Header;
  MCTP_COMM_RECV    *Payload;
  UINT8             Expected[] = { 0x80, 0x81, 0x82 };
  UINTN             PayloadSize;
  UINTN             Size;

  SetStandaloneProtocols (1);
  CopyMem (mProtocolResponseData, Expected, sizeof (Expected));
  mProtocolResponseLength = sizeof (Expected);
  mProtocolReplyMsgTag    = 0x22;
  PayloadSize             = OFFSET_OF (MCTP_COMM_RECV, Data) + 8;
  Header                  = BuildHandlerMessage (mCommBuffer, MCTP_COMM_FUNCTION_RECV, PayloadSize, &Size);
  Payload                 = (MCTP_COMM_RECV *)Header->Data;
  Payload->MmIndex        = 0;
  Payload->TimeoutMs      = 250;
  Payload->MaxLength      = 8;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mProtocolRecvCallCount, 1);
  UT_ASSERT_EQUAL (mProtocolLastTimeoutMs, 250);
  UT_ASSERT_EQUAL (mProtocolLastLength, 8);
  UT_ASSERT_EQUAL (Payload->Length, sizeof (Expected));
  UT_ASSERT_EQUAL (Payload->MsgTag, 0x22);
  UT_ASSERT_MEM_EQUAL (Payload->Data, Expected, sizeof (Expected));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRecvRejectsInvalidSize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER  *Header;
  MCTP_COMM_RECV    *Payload;
  UINTN             PayloadSize;
  UINTN             Size;

  SetStandaloneProtocols (1);
  PayloadSize        = OFFSET_OF (MCTP_COMM_RECV, Data) + 3;
  Header             = BuildHandlerMessage (mCommBuffer, MCTP_COMM_FUNCTION_RECV, PayloadSize, &Size);
  Payload            = (MCTP_COMM_RECV *)Header->Data;
  Payload->MmIndex   = 0;
  Payload->MaxLength = 4;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (mProtocolRecvCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerDoRequestCallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER      *Header;
  MCTP_COMM_DO_REQUEST  *Payload;
  UINT8                 Request[]  = { 0x90, 0x91, 0x92, 0x93 };
  UINT8                 Expected[] = { 0xA0, 0xA1, 0xA2 };
  UINTN                 PayloadSize;
  UINTN                 Size;

  SetStandaloneProtocols (1);
  CopyMem (mProtocolResponseData, Expected, sizeof (Expected));
  mProtocolResponseLength = sizeof (Expected);
  PayloadSize             = OFFSET_OF (MCTP_COMM_DO_REQUEST, Data) + 8;
  Header                  = BuildHandlerMessage (
                              mCommBuffer,
                              MCTP_COMM_FUNCTION_DO_REQUEST,
                              PayloadSize,
                              &Size
                              );
  Payload                       = (MCTP_COMM_DO_REQUEST *)Header->Data;
  Payload->MmIndex              = 0;
  Payload->RequestLength        = sizeof (Request);
  Payload->ResponseBufferLength = 8;
  CopyMem (Payload->Data, Request, sizeof (Request));

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mProtocolDoRequestCallCount, 1);
  UT_ASSERT_EQUAL (mProtocolLastLength, sizeof (Request));
  UT_ASSERT_EQUAL (mProtocolLastResponseBufferLength, 8);
  UT_ASSERT_MEM_EQUAL (mProtocolLastData, Request, sizeof (Request));
  UT_ASSERT_EQUAL (Payload->ResponseLength, sizeof (Expected));
  UT_ASSERT_MEM_EQUAL (Payload->Data, Expected, sizeof (Expected));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerDoRequestRejectsInvalidSize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER      *Header;
  MCTP_COMM_DO_REQUEST  *Payload;
  UINTN                 PayloadSize;
  UINTN                 Size;

  SetStandaloneProtocols (1);
  PayloadSize = OFFSET_OF (MCTP_COMM_DO_REQUEST, Data) + 4;
  Header      = BuildHandlerMessage (
                  mCommBuffer,
                  MCTP_COMM_FUNCTION_DO_REQUEST,
                  PayloadSize,
                  &Size
                  );
  Payload                       = (MCTP_COMM_DO_REQUEST *)Header->Data;
  Payload->MmIndex              = 0;
  Payload->RequestLength        = 4;
  Payload->ResponseBufferLength = 8;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (mProtocolDoRequestCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerReturnsProtocolStatus (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MCTP_COMM_HEADER  *Header;
  MCTP_COMM_RECV    *Payload;
  UINTN             PayloadSize;
  UINTN             Size;

  SetStandaloneProtocols (1);
  mProtocolRecvStatus = EFI_TIMEOUT;
  PayloadSize         = OFFSET_OF (MCTP_COMM_RECV, Data) + 4;
  Header              = BuildHandlerMessage (mCommBuffer, MCTP_COMM_FUNCTION_RECV, PayloadSize, &Size);
  Payload             = (MCTP_COMM_RECV *)Header->Data;
  Payload->MmIndex    = 0;
  Payload->TimeoutMs  = 5;
  Payload->MaxLength  = 4;

  UT_ASSERT_NOT_EFI_ERROR (MctpMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_TIMEOUT);
  UT_ASSERT_EQUAL (mProtocolRecvCallCount, 1);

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
  UNIT_TEST_SUITE_HANDLE      CommSuite;
  UNIT_TEST_SUITE_HANDLE      DxeSuite;
  UNIT_TEST_SUITE_HANDLE      HandlerSuite;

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
             &CommSuite,
             Framework,
             "MCTP MM communication client",
             "MctpMmComm",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (CommSuite, "Build MM communication headers", "InitCommBuffer", TestInitCommBufferBuildsHeader, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Reject oversized MM communication payloads", "InitCommBufferOversize", TestInitCommBufferRejectsOversize, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Copy initialize device count", "SendInitialize", TestSendInitializeCopiesNumDevices, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Copy get-devices reply", "SendGetDevices", TestSendGetDevicesCopiesReply, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Reject oversized get-devices reply", "SendGetDevicesTooMany", TestSendGetDevicesRejectsTooManyReplyDevices, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Pack send request and return message tag", "SendSend", TestSendSendPacksPayloadAndReturnsTag, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Copy receive reply data", "SendRecv", TestSendRecvCopiesReply, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Pack do-request and copy response", "SendDoRequest", TestSendDoRequestCopiesResponse, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Reject oversized do-request response", "SendDoRequestTooSmall", TestSendDoRequestRejectsOversizedResponse, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Return MM status from send", "SendMmStatus", TestSendReturnsMmStatus, TestSetup, TestCleanup, NULL);
  AddTestCase (CommSuite, "Reject oversized send payload", "SendOversize", TestSendRejectsOversizePayload, TestSetup, TestCleanup, NULL);

  Status = CreateUnitTestSuite (
             &DxeSuite,
             Framework,
             "MCTP MM DXE device wrapper",
             "MctpMmDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (DxeSuite, "Enumerate MM devices and forward protocol calls", "AddDevicesForward", TestAddDevicesEnumeratesAndForwardsProtocolCalls, TestSetup, TestCleanup, NULL);
  AddTestCase (DxeSuite, "Clean up when MM reports no devices", "AddDevicesNoDevices", TestAddDevicesNoDevicesCleansUp, TestSetup, TestCleanup, NULL);
  AddTestCase (DxeSuite, "Clean up when MM get-devices fails", "AddDevicesCommError", TestAddDevicesCommErrorCleansUp, TestSetup, TestCleanup, NULL);
  AddTestCase (DxeSuite, "Reject untruncated ERoT reg value", "Reg256", TestQspiNodeRejectsUntruncatedChipSelect, TestSetup, TestCleanup, NULL);
  AddTestCase (DxeSuite, "Discover ERoT through DT sockets", "HasErotPresent", TestHasErotDiscoversPresentErot, TestSetup, TestCleanup, NULL);
  AddTestCase (DxeSuite, "Return false for DT discovery misses", "HasErotMisses", TestHasErotReturnsFalseForDiscoveryMisses, TestSetup, TestCleanup, NULL);
  AddTestCase (DxeSuite, "Clean comm buffer when initialize fails", "DxeInitCommCleanup", TestDxeInitializeCleansCommBufferOnInitializeFailure, TestSetup, TestCleanup, NULL);
  AddTestCase (DxeSuite, "Convert runtime protocol and global pointers", "AddressChange", TestAddressChangeConvertsRuntimePointers, TestSetup, TestCleanup, NULL);
  AddTestCase (DxeSuite, "Skip DXE initialize when EROT is absent", "DxeInitNoErot", TestDxeInitializeSkipsMissingErot, TestSetup, TestCleanup, NULL);

  Status = CreateUnitTestSuite (
             &HandlerSuite,
             Framework,
             "MCTP standalone MM handler",
             "MctpStandaloneMm",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (HandlerSuite, "Register standalone MM handler", "StandaloneInit", TestStandaloneInitializeRegistersHandler, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Reject invalid communication buffers", "HandlerInvalidBuffers", TestHandlerRejectsInvalidBuffers, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Reject unsupported function", "HandlerUnsupportedFunction", TestHandlerRejectsUnsupportedFunction, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Initialize protocol table from MM handles", "HandlerInitialize", TestHandlerInitializeFindsProtocols, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Return not found when handle locate fails", "HandlerInitializeLocateFailure", TestHandlerInitializeLocateFailureReturnsNotFound, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Copy get-devices attributes", "HandlerGetDevices", TestHandlerGetDevicesCopiesAttributes, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Reject invalid get-devices size", "HandlerGetDevicesInvalidSize", TestHandlerGetDevicesRejectsInvalidSize, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Call send protocol", "HandlerSend", TestHandlerSendCallsProtocol, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Reject invalid send size", "HandlerSendInvalidSize", TestHandlerSendRejectsInvalidSize, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Call receive protocol", "HandlerRecv", TestHandlerRecvCallsProtocol, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Reject invalid receive size", "HandlerRecvInvalidSize", TestHandlerRecvRejectsInvalidSize, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Call do-request protocol", "HandlerDoRequest", TestHandlerDoRequestCallsProtocol, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Reject invalid do-request size", "HandlerDoRequestInvalidSize", TestHandlerDoRequestRejectsInvalidSize, TestSetup, TestCleanup, NULL);
  AddTestCase (HandlerSuite, "Return protocol status to MM client", "HandlerProtocolStatus", TestHandlerReturnsProtocolStatus, TestSetup, TestCleanup, NULL);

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
