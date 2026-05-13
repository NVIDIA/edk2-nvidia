/** @file

  Host-based unit tests for PscFwStandaloneMm.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <PiMm.h>
#include <HostBasedTestStubLib/MmServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/StandaloneMmOpteeDeviceMem.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/PscFwProtocol.h>
#include <Protocol/PscMailbox.h>
#include <T410/T410Definitions.h>

#include "../PscFwMmCommMsgs.h"

#define UNIT_TEST_NAME     "PscFwStandaloneMm Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_HANDLE0         ((EFI_HANDLE)(UINTN)0x1000)
#define TEST_HANDLE1         ((EFI_HANDLE)(UINTN)0x2000)
#define TEST_HANDLER_HANDLE  ((EFI_HANDLE)(UINTN)0x3000)

typedef struct {
  PSC_FW_VERSION_INFO    Info;
  CHAR8                  String[PSC_FW_VERSION_INFO_STRING_MAX_LENGTH];
} TEST_PSC_FW_VERSION_INFO;

STATIC NVIDIA_PSC_MAILBOX_PROTOCOL  mMailboxProtocols[T410_MAX_SOCKETS];
STATIC UINT32                       mSocketIds[T410_MAX_SOCKETS];
STATIC EFI_HANDLE                   mHandles[T410_MAX_SOCKETS];
STATIC UINTN                        mHandleCount;
STATIC EFI_STATUS                   mLocateHandleStatus;
STATIC EFI_STATUS                   mMailboxHandleStatus;
STATIC EFI_STATUS                   mSocketHandleStatus;
STATIC BOOLEAN                      mReturnBadSocket;
STATIC BOOLEAN                      mUseSocketIdOverrides;
STATIC EFI_STATUS                   mRegisterStatus;
STATIC UINTN                        mRegisterCallCount;
STATIC EFI_STATUS                   mDoCommandStatus;
STATIC UINT32                       mResponseStatus;
STATIC UINTN                        mDoCommandCallCount;
STATIC UINT32                       mLastSocket;
STATIC UINT32                       mLastCommand;
STATIC EFI_STATUS                   mGetRegionsStatus;
STATIC BOOLEAN                      mGetRegionsAllocationFails;
STATIC UINT32                       mNumRegions;
STATIC EFI_MM_DEVICE_REGION         mMssRegion;
STATIC UINT32                       mMssRegs[0x2000 / sizeof (UINT32)];
STATIC TEST_PSC_FW_VERSION_INFO     mVersionInfo;
STATIC UINT8                        mCarveoutImage[4096];
//
// GET_MEASUREMENT_DATA payload is OFFSET_OF(..., MeasurementData) + MaxLength bytes.
//
#define TEST_GET_MEASUREMENT_PAYLOAD_MAX  512
STATIC UINT8  mCommBuffer[
                          PSC_FW_COMM_HEADER_SIZE +
                          OFFSET_OF (PSC_FW_COMM_GET_MEASUREMENT_DATA, MeasurementData) +
                          TEST_GET_MEASUREMENT_PAYLOAD_MAX
];

extern EFI_GUID  gNVIDIASocketIdProtocolGuid;

EFI_STATUS
EFIAPI
PscFwMmHandler (
  IN     EFI_HANDLE  DispatchHandle,
  IN     CONST VOID  *RegisterContext,
  IN OUT VOID        *CommBuffer,
  IN OUT UINTN       *CommBufferSize
  );

UINT32
EFIAPI
MmioRead32 (
  IN UINTN  Address
  )
{
  UINTN  Offset;

  Offset = Address - (UINTN)mMssRegs;
  assert_true (Offset < sizeof (mMssRegs));
  assert_int_equal (Offset % sizeof (UINT32), 0);

  return mMssRegs[Offset / sizeof (UINT32)];
}

UINT32
EFIAPI
MmioBitFieldRead32 (
  IN UINTN  Address,
  IN UINTN  StartBit,
  IN UINTN  EndBit
  )
{
  UINT32  Mask;

  Mask = (UINT32)(((UINT64)1 << (EndBit - StartBit + 1)) - 1);
  return (MmioRead32 (Address) >> StartBit) & Mask;
}

EFI_STATUS
EFIAPI
GetDeviceTypeRegions (
  CONST CHAR8           *DeviceType,
  EFI_MM_DEVICE_REGION  **DeviceRegions,
  UINT32                *NumRegions
  )
{
  EFI_MM_DEVICE_REGION  *Regions;
  UINT32                Index;

  assert_string_equal (DeviceType, "mss-security-sys");
  if (EFI_ERROR (mGetRegionsStatus)) {
    return mGetRegionsStatus;
  }

  *DeviceRegions = NULL;
  *NumRegions    = 0;
  if (mGetRegionsAllocationFails) {
    return EFI_OUT_OF_RESOURCES;
  }

  if (mNumRegions == 0) {
    return EFI_SUCCESS;
  }

  Regions = AllocatePool (sizeof (EFI_MM_DEVICE_REGION) * mNumRegions);
  if (Regions == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  for (Index = 0; Index < mNumRegions; Index++) {
    CopyMem (&Regions[Index], &mMssRegion, sizeof (mMssRegion));
  }

  *DeviceRegions = Regions;
  *NumRegions    = mNumRegions;

  return EFI_SUCCESS;
}

/**
  Host stub: PscFwStandaloneMm.c calls GetDeviceSocketNum from StandaloneMmOpteeLib,
  which is not linked for this HOST_APPLICATION. Behavior matches StandaloneMmOpteeLib
  (socket from "-socketN" suffix; otherwise 0 for names like mss-security-sys@0).
**/
UINT32
EFIAPI
GetDeviceSocketNum (
  CONST CHAR8  *DeviceRegionName
  )
{
  CHAR8   *SockStr;
  UINT32  SockNum;

  if (DeviceRegionName == NULL) {
    return MAX_UINT32;
  }

  SockStr = AsciiStrStr (DeviceRegionName, "-socket");
  if (SockStr != NULL) {
    SockNum = (UINT32)AsciiStrDecimalToUintn (
                        (SockStr + AsciiStrLen ("-socket"))
                        );
  } else {
    SockNum = 0;
  }

  return SockNum;
}

STATIC
EFI_STATUS
EFIAPI
TestDoCommand (
  IN  NVIDIA_PSC_MAILBOX_PROTOCOL  *This,
  IN  UINTN                        TimeoutMs,
  IN  CONST PSC_MAILBOX_COMMAND    *Command,
  IN  UINTN                        CommandSize,
  OUT PSC_MAILBOX_RESPONSE         *Response,
  IN  UINTN                        ResponseSize
  )
{
  UINTN  Index;

  mDoCommandCallCount++;
  mLastCommand = Command->Raw.Command;
  for (Index = 0; Index < T410_MAX_SOCKETS; Index++) {
    if (This == &mMailboxProtocols[Index]) {
      mLastSocket = (UINT32)Index;
      break;
    }
  }

  UT_ASSERT_EQUAL (TimeoutMs, PSC_MAILBOX_DEFAULT_TIMEOUT_MS);

  if (EFI_ERROR (mDoCommandStatus)) {
    return mDoCommandStatus;
  }

  ZeroMem (Response, ResponseSize);
  Response->Raw.Status = mResponseStatus;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestMmLocateHandle (
  IN EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN EFI_GUID                *Protocol OPTIONAL,
  IN VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN               *BufferSize,
  OUT EFI_HANDLE             *Buffer
  )
{
  UINTN  Index;

  assert_int_equal (SearchType, ByProtocol);
  assert_true (CompareGuid (Protocol, &gNVIDIAPscMailboxProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (BufferSize);

  if (EFI_ERROR (mLocateHandleStatus)) {
    return mLocateHandleStatus;
  }

  *BufferSize = mHandleCount * sizeof (EFI_HANDLE);
  for (Index = 0; Index < mHandleCount; Index++) {
    Buffer[Index] = mHandles[Index];
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestMmHandleProtocol (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *Protocol,
  OUT VOID       **Interface
  )
{
  UINTN  Index;

  assert_non_null (Interface);
  for (Index = 0; Index < T410_MAX_SOCKETS; Index++) {
    if (Handle != mHandles[Index]) {
      continue;
    }

    if (CompareGuid (Protocol, &gNVIDIAPscMailboxProtocolGuid)) {
      if (EFI_ERROR (mMailboxHandleStatus)) {
        return mMailboxHandleStatus;
      }

      *Interface = &mMailboxProtocols[Index];
      return EFI_SUCCESS;
    }

    if (CompareGuid (Protocol, &gNVIDIASocketIdProtocolGuid)) {
      if (EFI_ERROR (mSocketHandleStatus)) {
        return mSocketHandleStatus;
      }

      if (!mUseSocketIdOverrides) {
        mSocketIds[Index] = mReturnBadSocket ? T410_MAX_SOCKETS : (UINT32)Index;
      }

      *Interface = &mSocketIds[Index];
      return EFI_SUCCESS;
    }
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
  mRegisterCallCount++;
  assert_ptr_equal (Handler, PscFwMmHandler);
  assert_true (CompareGuid (HandlerType, &gNVIDIAPscFwProtocolGuid));
  assert_non_null (DispatchHandle);

  if (!EFI_ERROR (mRegisterStatus)) {
    *DispatchHandle = TEST_HANDLER_HANDLE;
  }

  return mRegisterStatus;
}

#undef STATIC
#define STATIC
#include "../PscFwStandaloneMm.c"
#undef STATIC
#define STATIC  static

STATIC
VOID
FillDefaultCarveoutBlob (
  VOID
  )
{
  PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *B;
  UINTN                                BlobBody;

  ZeroMem (mCarveoutImage, sizeof (mCarveoutImage));
  B                                           = (PSC_FW_CARVEOUT_INITIALIZATION_BLOB *)mCarveoutImage;
  B->Magic                                    = PSC_FW_CARVEOUT_INITIALIZATION_BLOB_MAGIC;
  B->BlobVersion                              = PSC_FW_CARVEOUT_INITIALIZATION_BLOB_V1;
  B->MeasurementSize                          = 0;
  BlobBody                                    = OFFSET_OF (PSC_FW_CARVEOUT_INITIALIZATION_BLOB, MeasurementData);
  B->BlobSize                                 = (UINT32)BlobBody;
  B->NvVersionInfo.ActiveComparisonStamp      = 0x01020304;
  B->NvVersionInfo.ActiveVersionStringLength  = 0;
  B->OemVersionInfo.ActiveComparisonStamp     = 0xAABBCCDD;
  B->OemVersionInfo.ActiveVersionStringLength = 5;
  CopyMem (B->OemVersionInfo.ActiveVersionString, "1.2.3", 5);
}

/**
  Fill mCarveoutImage with a valid PSC init blob including MeasurementSize bytes.

  @param[in]  MeasurementSize  Number of measurement bytes (BlobSize updated to match).
  @param[in]  Pattern          Optional pattern; if NULL, fill with 0x5C.
**/
STATIC
VOID
FillCarveoutWithMeasurement (
  IN UINT32       MeasurementSize,
  IN CONST UINT8  *Pattern  OPTIONAL
  )
{
  PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *B;
  UINTN                                Body;

  FillDefaultCarveoutBlob ();
  B                  = (PSC_FW_CARVEOUT_INITIALIZATION_BLOB *)mCarveoutImage;
  B->MeasurementSize = MeasurementSize;
  Body               = OFFSET_OF (PSC_FW_CARVEOUT_INITIALIZATION_BLOB, MeasurementData) + MeasurementSize;
  B->BlobSize        = (UINT32)Body;
  if (Pattern != NULL) {
    CopyMem (B->MeasurementData, Pattern, MeasurementSize);
  } else {
    SetMem (B->MeasurementData, MeasurementSize, 0x5C);
  }
}

STATIC
VOID
InstallPrimaryBlobFromCarveoutImage (
  VOID
  )
{
  PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *Src;
  PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *Copy;

  Src  = (PSC_FW_CARVEOUT_INITIALIZATION_BLOB *)mCarveoutImage;
  Copy = AllocateCopyPool ((UINTN)Src->BlobSize, Src);
  assert_non_null (Copy);
  mPscCarveoutInitBlob[T410_PRIMARY_SOCKET]     = Copy;
  mPscCarveoutInitBlobSize[T410_PRIMARY_SOCKET] = (UINTN)Src->BlobSize;
}

STATIC
PSC_FW_COMM_HEADER *
BuildMessage (
  IN  UINTN  Function,
  IN  UINTN  PayloadSize,
  OUT UINTN  *CommBufferSize
  )
{
  PSC_FW_COMM_HEADER  *Header;

  ZeroMem (mCommBuffer, sizeof (mCommBuffer));
  Header               = (PSC_FW_COMM_HEADER *)mCommBuffer;
  Header->Function     = Function;
  Header->ReturnStatus = EFI_NOT_READY;
  *CommBufferSize      = PSC_FW_COMM_HEADER_SIZE + PayloadSize;

  return Header;
}

STATIC
PSC_FW_COMM_GET_ACTIVE_FW_VERSION *
BuildGetVersionPayload (
  OUT PSC_FW_COMM_HEADER  **Header,
  OUT UINTN               *CommBufferSize,
  IN  UINT32              FwComponentId
  )
{
  PSC_FW_COMM_GET_ACTIVE_FW_VERSION  *Payload;

  *Header = BuildMessage (
              PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION,
              sizeof (PSC_FW_COMM_GET_ACTIVE_FW_VERSION),
              CommBufferSize
              );
  Payload                = (PSC_FW_COMM_GET_ACTIVE_FW_VERSION *)(*Header)->Data;
  Payload->FwComponentId = FwComponentId;

  return Payload;
}

STATIC
PSC_FW_COMM_GET_MEASUREMENT_DATA *
BuildGetMeasurementPayload (
  OUT PSC_FW_COMM_HEADER  **Header,
  OUT UINTN               *CommBufferSize,
  IN  UINT32              Socket,
  IN  UINTN               MaxLength
  )
{
  PSC_FW_COMM_GET_MEASUREMENT_DATA  *Payload;
  UINTN                             PayloadBytes;

  assert_true (MaxLength <= TEST_GET_MEASUREMENT_PAYLOAD_MAX);
  PayloadBytes = OFFSET_OF (PSC_FW_COMM_GET_MEASUREMENT_DATA, MeasurementData) + MaxLength;
  *Header      = BuildMessage (
                   PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA,
                   PayloadBytes,
                   CommBufferSize
                   );
  Payload            = (PSC_FW_COMM_GET_MEASUREMENT_DATA *)(*Header)->Data;
  Payload->Socket    = Socket;
  Payload->MaxLength = MaxLength;
  Payload->Length    = 0;

  return Payload;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  UINTN             Index;
  PHYSICAL_ADDRESS  CarveoutBase;

  PscFwClearCarveoutInitBlob ();
  ZeroMem (mPscCarveoutBaseAddr, sizeof (mPscCarveoutBaseAddr));
  ZeroMem (mPscCarveoutSize, sizeof (mPscCarveoutSize));

  ZeroMem (mMailboxProtocols, sizeof (mMailboxProtocols));
  ZeroMem (mSocketIds, sizeof (mSocketIds));
  ZeroMem (mMssRegs, sizeof (mMssRegs));
  ZeroMem (&mVersionInfo, sizeof (mVersionInfo));
  ZeroMem (mPscMailboxProtocols, sizeof (mPscMailboxProtocols));

  mHandleCount               = T410_MAX_SOCKETS;
  mLocateHandleStatus        = EFI_SUCCESS;
  mMailboxHandleStatus       = EFI_SUCCESS;
  mSocketHandleStatus        = EFI_SUCCESS;
  mReturnBadSocket           = FALSE;
  mUseSocketIdOverrides      = FALSE;
  mRegisterStatus            = EFI_SUCCESS;
  mRegisterCallCount         = 0;
  mDoCommandStatus           = EFI_SUCCESS;
  mResponseStatus            = PSC_MAILBOX_RESPONSE_OK;
  mDoCommandCallCount        = 0;
  mLastSocket                = MAX_UINT32;
  mLastCommand               = 0;
  mGetRegionsStatus          = EFI_SUCCESS;
  mGetRegionsAllocationFails = FALSE;
  mNumRegions                = 1;

  for (Index = 0; Index < T410_MAX_SOCKETS; Index++) {
    mMailboxProtocols[Index].DoCommand = TestDoCommand;
    mHandles[Index]                    = (EFI_HANDLE)(UINTN)(0x1000 + Index);
  }

  FillDefaultCarveoutBlob ();

  mMssRegion.DeviceRegionStart = (EFI_VIRTUAL_ADDRESS)(UINTN)mMssRegs;
  mMssRegion.DeviceRegionSize  = sizeof (mMssRegs);
  AsciiStrCpyS (mMssRegion.DeviceRegionName, sizeof (mMssRegion.DeviceRegionName), "mss-security-sys@0");

  CarveoutBase                                                  = (PHYSICAL_ADDRESS)(UINTN)mCarveoutImage;
  mMssRegs[T410_MSS_CARVEOUT17_BOM_LO_OFFSET / sizeof (UINT32)] = (UINT32)CarveoutBase;
  mMssRegs[T410_MSS_CARVEOUT17_BOM_HI_OFFSET / sizeof (UINT32)] = (UINT32)(CarveoutBase >> 32);
  mMssRegs[T410_MSS_CARVEOUT17_SIZE_OFFSET / sizeof (UINT32)]   = 1U << T410_MSS_CARVEOUT17_SIZE_4K_START_BIT;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  if (gMmst != NULL) {
    MmServicesTableDeinit ();
  }

  MmServicesTableInit ();
  gMmst->MmLocateHandle     = TestMmLocateHandle;
  gMmst->MmHandleProtocol   = TestMmHandleProtocol;
  gMmst->MmiHandlerRegister = TestMmiHandlerRegister;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestCleanup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gMmst != NULL) {
    MmServicesTableDeinit ();
  }
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsMalformedRequests (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER  *Header;
  UINTN               Size;

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, NULL, &Size));
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, mCommBuffer, NULL));

  Header = BuildMessage (PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION, 0, &Size);
  Size   = OFFSET_OF (PSC_FW_COMM_HEADER, Data) - 1;
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));

  Header = BuildMessage (PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION, 0, &Size);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerBootCompleteSuccessAndFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER  *Header;
  UINTN               Size;

  mPscMailboxProtocols[0] = &mMailboxProtocols[0];
  mPscMailboxProtocols[1] = &mMailboxProtocols[1];
  Header                  = BuildMessage (PSC_FW_COMM_FUNCTION_BOOT_COMPLETE, 0, &Size);

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mDoCommandCallCount, 2);
  UT_ASSERT_EQUAL (mLastCommand, PSC_MAILBOX_COMMAND_CODE_BOOT_COMPLETE);

  mDoCommandStatus = EFI_TIMEOUT;
  Header           = BuildMessage (PSC_FW_COMM_FUNCTION_BOOT_COMPLETE, 0, &Size);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_TIMEOUT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerGetVersionValidation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER                 *Header;
  PSC_FW_COMM_GET_ACTIVE_FW_VERSION  *Payload;
  UINTN                              Size;

  Header                 = BuildMessage (PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION, sizeof (*Payload), &Size);
  Payload                = (PSC_FW_COMM_GET_ACTIVE_FW_VERSION *)Header->Data;
  Payload->FwComponentId = 0xBAD;
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);

  Header = BuildMessage (
             PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION,
             sizeof (*Payload) - 1,
             &Size
             );
  Payload                = (PSC_FW_COMM_GET_ACTIVE_FW_VERSION *)Header->Data;
  Payload->FwComponentId = PSC_OEM_FW_COMPONENT_ID;
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerGetVersionSuccessAndStatusTranslation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER                 *Header;
  PSC_FW_COMM_GET_ACTIVE_FW_VERSION  *Payload;
  UINTN                              Size;

  InstallPrimaryBlobFromCarveoutImage ();
  Payload = BuildGetVersionPayload (&Header, &Size, PSC_OEM_FW_COMPONENT_ID);
  UT_ASSERT_NOT_NULL (Payload);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mDoCommandCallCount, 0);
  UT_ASSERT_EQUAL (Payload->VersionInfo.ActiveComparisonStamp, 0xAABBCCDD);
  UT_ASSERT_MEM_EQUAL (Payload->VersionInfo.ActiveVersionString, "1.2.3", 5);

  ResetTestState ();
  InstallPrimaryBlobFromCarveoutImage ();
  Payload = BuildGetVersionPayload (&Header, &Size, PSC_NV_FW_COMPONENT_ID);
  UT_ASSERT_NOT_NULL (Payload);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (Payload->VersionInfo.ActiveComparisonStamp, 0x01020304);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerGetVersionPropagatesMailboxFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER                 *Header;
  PSC_FW_COMM_GET_ACTIVE_FW_VERSION  *Payload;
  UINTN                              Size;

  Header  = NULL;
  Payload = BuildGetVersionPayload (&Header, &Size, PSC_OEM_FW_COMPONENT_ID);
  UT_ASSERT_NOT_NULL (Payload);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_NOT_READY);
  UT_ASSERT_EQUAL (mDoCommandCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerGetVersionRejectsShortResultBuffers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER                 *Header;
  PSC_FW_COMM_GET_ACTIVE_FW_VERSION  *Payload;
  UINTN                              Size;

  InstallPrimaryBlobFromCarveoutImage ();
  mPscCarveoutInitBlob[T410_PRIMARY_SOCKET]->OemVersionInfo.ActiveVersionStringLength =
    PSC_FW_VERSION_INFO_STRING_MAX_LENGTH + 1;
  Payload = BuildGetVersionPayload (&Header, &Size, PSC_OEM_FW_COMPONENT_ID);
  UT_ASSERT_NOT_NULL (Payload);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerGetVersionRejectsCarveoutData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER                 *Header;
  PSC_FW_COMM_GET_ACTIVE_FW_VERSION  *Payload;
  UINTN                              Size;

  InstallPrimaryBlobFromCarveoutImage ();
  mPscCarveoutInitBlob[T410_PRIMARY_SOCKET]->NvVersionInfo.ActiveVersionStringLength =
    PSC_FW_VERSION_INFO_STRING_MAX_LENGTH + 1;
  Payload = BuildGetVersionPayload (&Header, &Size, PSC_NV_FW_COMPONENT_ID);
  UT_ASSERT_NOT_NULL (Payload);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerGetMeasurementValidation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER                *Header;
  PSC_FW_COMM_GET_MEASUREMENT_DATA  *Payload;
  UINTN                             Size;
  UINTN                             MinPayload;
  CONST UINT8                       Pattern[] = { 0x01, 0x02, 0x03, 0x04 };

  MinPayload = OFFSET_OF (PSC_FW_COMM_GET_MEASUREMENT_DATA, MeasurementData);

  Header = BuildMessage (
             PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA,
             MinPayload > 0 ? MinPayload - 1 : 0,
             &Size
             );
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);

  Payload = BuildGetMeasurementPayload (&Header, &Size, 0, 64);
  UT_ASSERT_NOT_NULL (Payload);
  Payload->MaxLength = PSC_FW_MEASUREMENT_DATA_MAX + 1;
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);

  Payload = BuildGetMeasurementPayload (&Header, &Size, 0, 100);
  UT_ASSERT_NOT_NULL (Payload);
  Size = PSC_FW_COMM_HEADER_SIZE + MinPayload + 50;
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);

  Payload = BuildGetMeasurementPayload (&Header, &Size, T410_MAX_SOCKETS, 64);
  UT_ASSERT_NOT_NULL (Payload);
  Size = PSC_FW_COMM_HEADER_SIZE + OFFSET_OF (PSC_FW_COMM_GET_MEASUREMENT_DATA, MeasurementData) + 64;
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_INVALID_PARAMETER);

  Payload = BuildGetMeasurementPayload (&Header, &Size, 0, 64);
  UT_ASSERT_NOT_NULL (Payload);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_NOT_READY);

  FillCarveoutWithMeasurement (100, NULL);
  InstallPrimaryBlobFromCarveoutImage ();
  Payload = BuildGetMeasurementPayload (&Header, &Size, 0, 50);
  UT_ASSERT_NOT_NULL (Payload);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_BAD_BUFFER_SIZE);

  PscFwClearCarveoutInitBlob ();
  FillCarveoutWithMeasurement (4, Pattern);
  InstallPrimaryBlobFromCarveoutImage ();
  Payload = BuildGetMeasurementPayload (&Header, &Size, 1, 64);
  UT_ASSERT_NOT_NULL (Payload);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_NOT_READY);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerGetMeasurementSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER                *Header;
  PSC_FW_COMM_GET_MEASUREMENT_DATA  *Payload;
  UINTN                             Size;
  CONST UINT8                       Pattern[] = { 0xAA, 0x55, 0xCC, 0x33, 0x99, 0x77 };

  FillCarveoutWithMeasurement (sizeof (Pattern), Pattern);
  InstallPrimaryBlobFromCarveoutImage ();

  Payload = BuildGetMeasurementPayload (&Header, &Size, 0, 128);
  UT_ASSERT_NOT_NULL (Payload);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_EQUAL (Payload->Length, (UINTN)sizeof (Pattern));
  UT_ASSERT_MEM_EQUAL (Payload->MeasurementData, Pattern, sizeof (Pattern));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerInitializeReportsVersionMismatchLog (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *PrimaryBlob;
  PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *SecondaryBlob;
  PSC_FW_COMM_HEADER                   *Header;
  PSC_FW_COMM_INITIALIZE               *Payload;
  UINTN                                Size;

  PscFwClearCarveoutInitBlob ();
  FillDefaultCarveoutBlob ();
  PrimaryBlob = AllocateCopyPool (
                  ((PSC_FW_CARVEOUT_INITIALIZATION_BLOB *)mCarveoutImage)->BlobSize,
                  mCarveoutImage
                  );
  UT_ASSERT_NOT_NULL (PrimaryBlob);

  SecondaryBlob = AllocateCopyPool (
                    PrimaryBlob->BlobSize,
                    PrimaryBlob
                    );
  UT_ASSERT_NOT_NULL (SecondaryBlob);
  SecondaryBlob->NvVersionInfo.ActiveComparisonStamp =
    PrimaryBlob->NvVersionInfo.ActiveComparisonStamp + 1;

  mPscCarveoutInitBlob[T410_PRIMARY_SOCKET]     = PrimaryBlob;
  mPscCarveoutInitBlobSize[T410_PRIMARY_SOCKET] = PrimaryBlob->BlobSize;
  mPscCarveoutInitBlob[1]                       = SecondaryBlob;
  mPscCarveoutInitBlobSize[1]                   = SecondaryBlob->BlobSize;

  UT_ASSERT_TRUE (PscFwWarnSecondaryBlobVersionInfoAgainstPrimary (1));
  mPscFwVersionMismatch = TRUE;

  Header = BuildMessage (
             PSC_FW_COMM_FUNCTION_INITIALIZE,
             sizeof (PSC_FW_COMM_INITIALIZE),
             &Size
             );
  Payload = (PSC_FW_COMM_INITIALIZE *)Header->Data;

  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_SUCCESS);
  UT_ASSERT_TRUE (Payload->VersionMismatch);
  UT_ASSERT_NOT_NULL (
    AsciiStrStr (
      Payload->VersionMismatchLog,
      "ComparisonStamp mismatch"
      )
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerUnsupportedFunctions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_COMM_HEADER  *Header;
  UINTN               Size;

  Header = BuildMessage (PSC_FW_COMM_FUNCTION_COPY_TO_CARVEOUT, 0, &Size);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_UNSUPPORTED);

  Header = BuildMessage (PSC_FW_COMM_FUNCTION_UPDATE_FIRMWARE, 0, &Size);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_UNSUPPORTED);

  Header = BuildMessage (MAX_UINTN, 0, &Size);
  UT_ASSERT_NOT_EFI_ERROR (PscFwMmHandler (NULL, NULL, Header, &Size));
  UT_ASSERT_EQUAL (Header->ReturnStatus, EFI_UNSUPPORTED);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStandaloneInitSuccessAndFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (PscFwStandaloneMmInitialize (NULL, gMmst));
  UT_ASSERT_EQUAL (mRegisterCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[0], (UINTN)&mMailboxProtocols[0]);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[1], (UINTN)&mMailboxProtocols[1]);
  UT_ASSERT_NOT_EQUAL (mPscCarveoutBaseAddr[T410_PRIMARY_SOCKET], (PHYSICAL_ADDRESS)0);
  UT_ASSERT_NOT_EQUAL (mPscCarveoutSize[T410_PRIMARY_SOCKET], (UINT64)0);

  ResetTestState ();
  mLocateHandleStatus = EFI_NOT_FOUND;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);

  ResetTestState ();
  mMailboxHandleStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_DEVICE_ERROR);

  ResetTestState ();
  mSocketHandleStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_ACCESS_DENIED);

  ResetTestState ();
  mReturnBadSocket = TRUE;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_INVALID_PARAMETER);

  ResetTestState ();
  mHandleCount          = 1;
  mSocketIds[0]         = 1;
  mUseSocketIdOverrides = TRUE;
  UT_EXPECT_ASSERT_FAILURE (PscFwStandaloneMmInitialize (NULL, gMmst), NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStandaloneInitRegionAndRegisterFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetRegionsStatus = EFI_NOT_FOUND;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_NOT_FOUND);

  ResetTestState ();
  mGetRegionsAllocationFails = TRUE;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[0], (UINTN)NULL);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[1], (UINTN)NULL);
  UT_ASSERT_EQUAL (mPscCarveoutBaseAddr[T410_PRIMARY_SOCKET], (PHYSICAL_ADDRESS)0);
  UT_ASSERT_EQUAL (mPscCarveoutSize[T410_PRIMARY_SOCKET], (UINT64)0);

  ResetTestState ();
  mHandleCount = 1;
  mNumRegions  = 2;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_UNSUPPORTED);

  ResetTestState ();
  mMssRegs[T410_MSS_CARVEOUT17_SIZE_OFFSET / sizeof (UINT32)] = 0;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_INVALID_PARAMETER);

  ResetTestState ();
  mRegisterStatus = EFI_OUT_OF_RESOURCES;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mRegisterCallCount, 1);
  UT_ASSERT_EQUAL (mPscCarveoutBaseAddr[T410_PRIMARY_SOCKET], (PHYSICAL_ADDRESS)0);
  UT_ASSERT_EQUAL (mPscCarveoutSize[T410_PRIMARY_SOCKET], (UINT64)0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStandaloneInitInvalidCarveoutBlob (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *Blob;

  Blob = (PSC_FW_CARVEOUT_INITIALIZATION_BLOB *)mCarveoutImage;

  ResetTestState ();
  Blob->Magic = 0xDEADBEEF;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_VOLUME_CORRUPTED);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);
  UT_ASSERT_EQUAL (mPscCarveoutBaseAddr[T410_PRIMARY_SOCKET], 0);
  UT_ASSERT_EQUAL (mPscCarveoutSize[T410_PRIMARY_SOCKET], 0);

  ResetTestState ();
  Blob->BlobVersion = PSC_FW_CARVEOUT_INITIALIZATION_BLOB_V1 + 1;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);
  UT_ASSERT_EQUAL (mPscCarveoutBaseAddr[T410_PRIMARY_SOCKET], 0);

  ResetTestState ();
  Blob->MeasurementSize = PSC_FW_MEASUREMENT_DATA_MAX + 1;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_VOLUME_CORRUPTED);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);

  ResetTestState ();
  Blob->BlobSize =
    OFFSET_OF (PSC_FW_CARVEOUT_INITIALIZATION_BLOB, MeasurementData) +
    Blob->MeasurementSize +
    1;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_VOLUME_CORRUPTED);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);

  ResetTestState ();
  Blob->BlobSize = SIZE_4KB;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_VOLUME_CORRUPTED);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStandaloneInitCleansUpProtocolFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocateHandleStatus = EFI_NOT_FOUND;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[0], (UINTN)NULL);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[1], (UINTN)NULL);
  UT_ASSERT_EQUAL (mPscCarveoutBaseAddr[T410_PRIMARY_SOCKET], (PHYSICAL_ADDRESS)0);
  UT_ASSERT_EQUAL (mPscCarveoutSize[T410_PRIMARY_SOCKET], (UINT64)0);

  ResetTestState ();
  mHandleCount = 0;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[0], (UINTN)NULL);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[1], (UINTN)NULL);
  UT_ASSERT_EQUAL (mPscCarveoutBaseAddr[T410_PRIMARY_SOCKET], (PHYSICAL_ADDRESS)0);
  UT_ASSERT_EQUAL (mPscCarveoutSize[T410_PRIMARY_SOCKET], (UINT64)0);

  ResetTestState ();
  mMailboxHandleStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_EQUAL (PscFwStandaloneMmInitialize (NULL, gMmst), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[0], (UINTN)NULL);
  UT_ASSERT_EQUAL ((UINTN)mPscMailboxProtocols[1], (UINTN)NULL);
  UT_ASSERT_EQUAL (mPscCarveoutBaseAddr[T410_PRIMARY_SOCKET], (PHYSICAL_ADDRESS)0);
  UT_ASSERT_EQUAL (mPscCarveoutSize[T410_PRIMARY_SOCKET], (UINT64)0);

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
  Status    = InitUnitTestFramework (&Framework, UNIT_TEST_NAME, gEfiCallerBaseName, UNIT_TEST_VERSION);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (&Suite, Framework, "PSC FW standalone MM", "PscFwStandaloneMm", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Reject malformed handler requests", "HandlerMalformed", TestHandlerRejectsMalformedRequests, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Boot complete success and failure", "HandlerBootComplete", TestHandlerBootCompleteSuccessAndFailure, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Validate get-version request", "HandlerGetVersionValidation", TestHandlerGetVersionValidation, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Get version from init blob (OEM and NV)", "HandlerGetVersionSuccess", TestHandlerGetVersionSuccessAndStatusTranslation, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Get version when primary init blob is missing", "HandlerGetVersionBlobMissing", TestHandlerGetVersionPropagatesMailboxFailures, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Reject get-version when OEM blob string length is invalid", "HandlerGetVersionOemInvalid", TestHandlerGetVersionRejectsShortResultBuffers, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Reject get-version when NV blob string length is invalid", "HandlerGetVersionNvInvalid", TestHandlerGetVersionRejectsCarveoutData, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Validate get-measurement STMM messages", "HandlerGetMeasurementValidation", TestHandlerGetMeasurementValidation, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Return measurement data from init blob", "HandlerGetMeasurementSuccess", TestHandlerGetMeasurementSuccess, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Return version mismatch state from initialize", "HandlerInitializeMismatch", TestHandlerInitializeReportsVersionMismatchLog, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Return unsupported functions", "HandlerUnsupported", TestHandlerUnsupportedFunctions, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Standalone init success and protocol failures", "StandaloneInitProtocols", TestStandaloneInitSuccessAndFailures, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Standalone init region/register failures", "StandaloneInitRegions", TestStandaloneInitRegionAndRegisterFailures, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Standalone init rejects invalid PSC carveout init blob", "StandaloneInitBadBlob", TestStandaloneInitInvalidCarveoutBlob, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Standalone init protocol cleanup failures", "StandaloneInitProtocolCleanup", TestStandaloneInitCleansUpProtocolFailures, TestSetup, TestCleanup, NULL);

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
