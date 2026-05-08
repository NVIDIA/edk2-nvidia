/** @file
  Host-based unit tests for NvSecureBootProvisionDxe.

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

#include <Guid/EventGroup.h>
#include <Guid/ImageAuthentication.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/DevicePath.h>
#include <Protocol/LoadedImage.h>

#include "../NvSecureBootProvisionDxe.c"

#define UNIT_TEST_NAME     "NvSecureBootProvisionDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"
#define MAX_SET_RECORDS    8
#define MAX_SET_DATA_SIZE  256

typedef struct {
  CHAR16      Name[32];
  EFI_GUID    Guid;
  UINT32      Attributes;
  UINTN       Size;
  UINT8       Data[MAX_SET_DATA_SIZE];
} SET_VARIABLE_RECORD;

STATIC
EFI_STATUS                  (
  EFIAPI  *mOriginalSetVariable
  )(CHAR16 *, EFI_GUID *, UINT32, UINTN, VOID *);

STATIC SET_VARIABLE_RECORD        mSetRecords[MAX_SET_RECORDS];
STATIC UINTN                      mSetVariableCallCount;
STATIC EFI_STATUS                 mGetSetupModeStatus;
STATIC UINT8                      mSetupMode;
STATIC UINTN                      mGetSetupModeCallCount;
STATIC BOOLEAN                    mSha256Return;
STATIC UINT8                      mHashSeed;
STATIC UINTN                      mSha256CallCount;
STATIC UINTN                      mGetVariable2CallCount;
STATIC EFI_LOADED_IMAGE_PROTOCOL  mLoadedImage;
STATIC EFI_HANDLE                 mDriverImageHandle;
STATIC EFI_HANDLE                 mLoadedImageDeviceHandle;
STATIC EFI_HANDLE                 mLoadedAppImageHandle;
STATIC EFI_DEVICE_PATH_PROTOCOL   mBaseDevicePath;
STATIC EFI_DEVICE_PATH_PROTOCOL   mAppendedDevicePath;
STATIC EFI_DEVICE_PATH_PROTOCOL   *mDevicePathFromHandleReturn;
STATIC EFI_DEVICE_PATH_PROTOCOL   *mAppendDevicePathNodeReturn;
STATIC UINTN                      mHandleProtocolCallCount;
STATIC EFI_STATUS                 mHandleProtocolStatus;
STATIC UINTN                      mDevicePathFromHandleCallCount;
STATIC UINTN                      mInitializeFwVolNodeCallCount;
STATIC UINTN                      mAppendDevicePathNodeCallCount;
STATIC UINTN                      mLoadImageCallCount;
STATIC EFI_STATUS                 mLoadImageStatus;
STATIC UINTN                      mStartImageCallCount;
STATIC EFI_STATUS                 mStartImageStatus;
STATIC UINTN                      mCloseEventCallCount;
STATIC EFI_EVENT                  mLastClosedEvent;
STATIC BOOLEAN                    mProtocolNotifyReturnNull;
STATIC UINTN                      mProtocolNotifyCallCount;
STATIC EFI_EVENT_NOTIFY           mProtocolNotifyNotify;
STATIC VOID                       *mProtocolNotifyContext;
STATIC EFI_EVENT                  mProtocolNotifyEvent;
STATIC VOID                       *mProtocolRegistration;
STATIC EFI_EVENT                  mEndOfDxeEvent;

STATIC
VOID
SetExpectedHash (
  IN UINT8  Seed
  )
{
  mHashSeed = Seed;
}

STATIC
VOID
BuildExpectedHash (
  OUT UINT8  *Hash
  )
{
  UINTN  Index;

  for (Index = 0; Index < SHA256_DIGEST_SIZE; Index++) {
    Hash[Index] = (UINT8)(mHashSeed + Index);
  }
}

STATIC
VOID
ResetSetRecords (
  VOID
  )
{
  ZeroMem (mSetRecords, sizeof (mSetRecords));
  mSetVariableCallCount = 0;
}

STATIC
VOID
SetTestVariable (
  IN CHAR16    *Name,
  IN EFI_GUID  *Guid,
  IN UINT32    Attributes,
  IN UINTN     Size,
  IN VOID      *Data
  )
{
  assert_int_equal (
    mOriginalSetVariable (
      Name,
      Guid,
      Attributes,
      Size,
      Data
      ),
    EFI_SUCCESS
    );
}

STATIC
EFI_STATUS
GetTestVariable (
  IN  CHAR16    *Name,
  IN  EFI_GUID  *Guid,
  OUT UINT32    *Attributes OPTIONAL,
  IN OUT UINTN  *Size,
  OUT VOID      *Data
  )
{
  return gRT->GetVariable (
                Name,
                Guid,
                Attributes,
                Size,
                Data
                );
}

STATIC
VOID
SetNodeLength (
  IN OUT EFI_DEVICE_PATH_PROTOCOL  *Node,
  IN UINTN                         Length
  )
{
  Node->Length[0] = (UINT8)Length;
  Node->Length[1] = (UINT8)(Length >> 8);
}

STATIC
VOID
FillSignedPayload (
  OUT UINT8  *SignedPayload,
  IN UINTN   SignedPayloadSize,
  IN UINT8   *Payload,
  IN UINTN   PayloadSize
  )
{
  EFI_VARIABLE_AUTHENTICATION_2  *Auth;
  UINTN                          CertSize;

  CertSize = SignedPayloadSize - OFFSET_OF_AUTHINFO2_CERT_DATA - PayloadSize;
  ZeroMem (SignedPayload, SignedPayloadSize);

  Auth                                                        = (EFI_VARIABLE_AUTHENTICATION_2 *)SignedPayload;
  Auth->AuthInfo.Hdr.dwLength                                 = (UINT32)(OFFSET_OF (WIN_CERTIFICATE_UEFI_GUID, CertData) + CertSize);
  Auth->AuthInfo.Hdr.wCertificateType                         = WIN_CERT_TYPE_EFI_GUID;
  Auth->AuthInfo.Hdr.wRevision                                = 0x0200;
  Auth->AuthInfo.CertType                                     = gEfiCertPkcs7Guid;
  Auth->AuthInfo.CertData[0]                                  = 0x5A;
  SignedPayload[OFFSET_OF_AUTHINFO2_CERT_DATA + CertSize - 1] = 0xA5;
  CopyMem (
    SignedPayload + OFFSET_OF_AUTHINFO2_CERT_DATA + CertSize,
    Payload,
    PayloadSize
    );
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSetVariable (
  IN CHAR16    *Name,
  IN EFI_GUID  *Guid,
  IN UINT32    Attributes,
  IN UINTN     Size,
  IN VOID      *Data
  )
{
  SET_VARIABLE_RECORD  *Record;
  UINTN                NameSize;
  UINTN                DataSize;

  if (mSetVariableCallCount < MAX_SET_RECORDS) {
    Record = &mSetRecords[mSetVariableCallCount];
    ZeroMem (Record, sizeof (*Record));
    NameSize = MIN (StrSize (Name), sizeof (Record->Name));
    CopyMem (Record->Name, Name, NameSize);
    Record->Name[ARRAY_SIZE (Record->Name) - 1] = L'\0';
    Record->Guid                                = *Guid;
    Record->Attributes                          = Attributes;
    Record->Size                                = Size;

    if (Data != NULL) {
      DataSize = MIN (Size, sizeof (Record->Data));
      CopyMem (Record->Data, Data, DataSize);
    }
  }

  mSetVariableCallCount++;

  return mOriginalSetVariable (
           Name,
           Guid,
           Attributes,
           Size,
           Data
           );
}

EFI_STATUS
EFIAPI
GetVariable2 (
  IN CONST CHAR16    *Name,
  IN CONST EFI_GUID  *Guid,
  OUT VOID           **Value,
  OUT UINTN          *Size OPTIONAL
  )
{
  EFI_STATUS  Status;
  UINTN       DataSize;
  VOID        *Buffer;

  mGetVariable2CallCount++;
  DataSize = 0;
  Buffer   = NULL;

  Status = gRT->GetVariable (
                  (CHAR16 *)Name,
                  (EFI_GUID *)Guid,
                  NULL,
                  &DataSize,
                  NULL
                  );
  if (Status != EFI_BUFFER_TOO_SMALL) {
    return Status;
  }

  Buffer = AllocateZeroPool (DataSize);
  if (Buffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = gRT->GetVariable (
                  (CHAR16 *)Name,
                  (EFI_GUID *)Guid,
                  NULL,
                  &DataSize,
                  Buffer
                  );
  if (EFI_ERROR (Status)) {
    FreePool (Buffer);
    return Status;
  }

  *Value = Buffer;
  if (Size != NULL) {
    *Size = DataSize;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
GetSetupMode (
  OUT UINT8  *SetupMode
  )
{
  mGetSetupModeCallCount++;
  if (EFI_ERROR (mGetSetupModeStatus)) {
    return mGetSetupModeStatus;
  }

  *SetupMode = mSetupMode;
  return EFI_SUCCESS;
}

BOOLEAN
EFIAPI
Sha256HashAll (
  IN  CONST VOID  *Data,
  IN  UINTN       DataSize,
  OUT UINT8       *HashValue
  )
{
  mSha256CallCount++;
  assert_non_null (Data);
  assert_true (DataSize > 0);
  assert_non_null (HashValue);

  if (!mSha256Return) {
    return FALSE;
  }

  BuildExpectedHash (HashValue);
  return TRUE;
}

EFI_DEVICE_PATH_PROTOCOL *
EFIAPI
DevicePathFromHandle (
  IN EFI_HANDLE  Handle
  )
{
  mDevicePathFromHandleCallCount++;
  assert_ptr_equal (Handle, mLoadedImageDeviceHandle);
  return mDevicePathFromHandleReturn;
}

VOID
EFIAPI
EfiInitializeFwVolDevicepathNode (
  IN OUT MEDIA_FW_VOL_FILEPATH_DEVICE_PATH  *FvDevicePathNode,
  IN CONST EFI_GUID                         *NameGuid
  )
{
  mInitializeFwVolNodeCallCount++;
  assert_non_null (FvDevicePathNode);
  assert_true (CompareGuid (NameGuid, &gEnrollFromDefaultKeysAppFileGuid));

  ZeroMem (FvDevicePathNode, sizeof (*FvDevicePathNode));
  FvDevicePathNode->Header.Type    = MEDIA_DEVICE_PATH;
  FvDevicePathNode->Header.SubType = MEDIA_PIWG_FW_FILE_DP;
  SetNodeLength (
    &FvDevicePathNode->Header,
    sizeof (MEDIA_FW_VOL_FILEPATH_DEVICE_PATH)
    );
  CopyGuid (&FvDevicePathNode->FvFileName, NameGuid);
}

EFI_DEVICE_PATH_PROTOCOL *
EFIAPI
AppendDevicePathNode (
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *DevicePath OPTIONAL,
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *DevicePathNode OPTIONAL
  )
{
  MEDIA_FW_VOL_FILEPATH_DEVICE_PATH  *FileNode;

  mAppendDevicePathNodeCallCount++;
  assert_ptr_equal (DevicePath, mDevicePathFromHandleReturn);
  assert_non_null (DevicePathNode);

  FileNode = (MEDIA_FW_VOL_FILEPATH_DEVICE_PATH *)DevicePathNode;
  assert_true (
    CompareGuid (&FileNode->FvFileName, &gEnrollFromDefaultKeysAppFileGuid)
    );

  return mAppendDevicePathNodeReturn;
}

EFI_EVENT
EFIAPI
EfiCreateProtocolNotifyEvent (
  IN  EFI_GUID          *ProtocolGuid,
  IN  EFI_TPL           NotifyTpl,
  IN  EFI_EVENT_NOTIFY  NotifyFunction,
  IN  VOID              *NotifyContext OPTIONAL,
  OUT VOID              **Registration
  )
{
  mProtocolNotifyCallCount++;
  assert_true (CompareGuid (ProtocolGuid, &gNVIDIADefaultVarDoneGuid));
  assert_int_equal (NotifyTpl, TPL_CALLBACK);
  assert_ptr_equal (NotifyFunction, DefaultVarDriverReady);
  assert_null (NotifyContext);
  assert_non_null (Registration);

  if (mProtocolNotifyReturnNull) {
    return NULL;
  }

  mProtocolNotifyNotify  = NotifyFunction;
  mProtocolNotifyContext = NotifyContext;
  *Registration          = &mProtocolRegistration;
  return mProtocolNotifyEvent;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  mHandleProtocolCallCount++;
  assert_ptr_equal (Handle, gImageHandle);
  assert_true (CompareGuid (Protocol, &gEfiLoadedImageProtocolGuid));
  assert_non_null (Interface);

  if (EFI_ERROR (mHandleProtocolStatus)) {
    return mHandleProtocolStatus;
  }

  *Interface = &mLoadedImage;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLoadImage (
  IN  BOOLEAN                   BootPolicy,
  IN  EFI_HANDLE                ParentImageHandle,
  IN  EFI_DEVICE_PATH_PROTOCOL  *DevicePath,
  IN  VOID                      *SourceBuffer OPTIONAL,
  IN  UINTN                     SourceSize,
  OUT EFI_HANDLE                *ImageHandle
  )
{
  mLoadImageCallCount++;
  assert_false (BootPolicy);
  assert_ptr_equal (ParentImageHandle, mDriverImageHandle);
  assert_ptr_equal (DevicePath, mAppendDevicePathNodeReturn);
  assert_null (SourceBuffer);
  assert_int_equal (SourceSize, 0);
  assert_non_null (ImageHandle);

  if (EFI_ERROR (mLoadImageStatus)) {
    return mLoadImageStatus;
  }

  *ImageHandle = mLoadedAppImageHandle;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestStartImage (
  IN  EFI_HANDLE  ImageHandle,
  OUT UINTN       *ExitDataSize,
  OUT CHAR16      **ExitData OPTIONAL
  )
{
  mStartImageCallCount++;
  assert_ptr_equal (ImageHandle, mLoadedAppImageHandle);
  assert_null (ExitDataSize);
  assert_null (ExitData);

  return mStartImageStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  mCloseEventCallCount++;
  mLastClosedEvent = Event;
  return EFI_SUCCESS;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);

  mOriginalSetVariable = gRT->SetVariable;
  gRT->SetVariable     = UnitTestSetVariable;
  gBS->HandleProtocol  = UnitTestHandleProtocol;
  gBS->LoadImage       = UnitTestLoadImage;
  gBS->StartImage      = UnitTestStartImage;
  gBS->CloseEvent      = UnitTestCloseEvent;

  ResetSetRecords ();
  Registration                   = NULL;
  mGetSetupModeStatus            = EFI_SUCCESS;
  mSetupMode                     = USER_MODE;
  mGetSetupModeCallCount         = 0;
  mSha256Return                  = TRUE;
  mSha256CallCount               = 0;
  mGetVariable2CallCount         = 0;
  mDriverImageHandle             = (EFI_HANDLE)(UINTN)0x1000;
  mLoadedImageDeviceHandle       = (EFI_HANDLE)(UINTN)0x2000;
  mLoadedAppImageHandle          = (EFI_HANDLE)(UINTN)0x3000;
  mLoadedImage.DeviceHandle      = mLoadedImageDeviceHandle;
  mDevicePathFromHandleReturn    = &mBaseDevicePath;
  mAppendDevicePathNodeReturn    = &mAppendedDevicePath;
  mHandleProtocolCallCount       = 0;
  mHandleProtocolStatus          = EFI_SUCCESS;
  mDevicePathFromHandleCallCount = 0;
  mInitializeFwVolNodeCallCount  = 0;
  mAppendDevicePathNodeCallCount = 0;
  mLoadImageCallCount            = 0;
  mLoadImageStatus               = EFI_SUCCESS;
  mStartImageCallCount           = 0;
  mStartImageStatus              = EFI_SUCCESS;
  mCloseEventCallCount           = 0;
  mLastClosedEvent               = NULL;
  mProtocolNotifyReturnNull      = FALSE;
  mProtocolNotifyCallCount       = 0;
  mProtocolNotifyNotify          = NULL;
  mProtocolNotifyContext         = NULL;
  mProtocolNotifyEvent           = (EFI_EVENT)(UINTN)0x4000;
  mProtocolRegistration          = NULL;
  mEndOfDxeEvent                 = NULL;
  gImageHandle                   = (EFI_HANDLE)(UINTN)0x5000;

  ZeroMem (&mBaseDevicePath, sizeof (mBaseDevicePath));
  ZeroMem (&mAppendedDevicePath, sizeof (mAppendedDevicePath));
  SetExpectedHash (0xA0);

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gRT != NULL) {
    gRT->SetVariable = mOriginalSetVariable;
  }

  UefiRuntimeServicesTableDeinit (FALSE);
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestOneTimeProvisionSkipsWithoutRequest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_FALSE (OneTimeSecurityProvision ());
  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestOneTimeProvisionSkipsUserMode (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  EnrollDefaultKeys;

  EnrollDefaultKeys = 1;
  SetTestVariable (
    L"EnrollDefaultSecurityKeys",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (EnrollDefaultKeys),
    &EnrollDefaultKeys
    );
  ResetSetRecords ();
  mSetupMode = USER_MODE;

  UT_ASSERT_FALSE (OneTimeSecurityProvision ());
  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestOneTimeProvisionLaunchesInSetupMode (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  EnrollDefaultKeys;

  EnrollDefaultKeys = 1;
  SetTestVariable (
    L"EnrollDefaultSecurityKeys",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (EnrollDefaultKeys),
    &EnrollDefaultKeys
    );
  ResetSetRecords ();
  mSetupMode = SETUP_MODE;

  UT_ASSERT_TRUE (OneTimeSecurityProvision ());
  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestOneTimeProvisionSkipsSetupModeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  EnrollDefaultKeys;

  EnrollDefaultKeys = 1;
  SetTestVariable (
    L"EnrollDefaultSecurityKeys",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (EnrollDefaultKeys),
    &EnrollDefaultKeys
    );
  ResetSetRecords ();
  mGetSetupModeStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_FALSE (OneTimeSecurityProvision ());
  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestLaunchEnrollKeysAppHandleProtocolFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHandleProtocolStatus = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (
    LaunchEnrollKeysApp (mDriverImageHandle),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mDevicePathFromHandleCallCount, 0);
  UT_ASSERT_EQUAL (mLoadImageCallCount, 0);
  UT_ASSERT_EQUAL (mStartImageCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestLaunchEnrollKeysAppMissingDevicePath (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDevicePathFromHandleReturn = NULL;

  UT_ASSERT_STATUS_EQUAL (
    LaunchEnrollKeysApp (mDriverImageHandle),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mDevicePathFromHandleCallCount, 1);
  UT_ASSERT_EQUAL (mInitializeFwVolNodeCallCount, 1);
  UT_ASSERT_EQUAL (mAppendDevicePathNodeCallCount, 0);
  UT_ASSERT_EQUAL (mLoadImageCallCount, 0);
  UT_ASSERT_EQUAL (mStartImageCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestLaunchEnrollKeysAppAppendDevicePathFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mAppendDevicePathNodeReturn = NULL;

  UT_ASSERT_STATUS_EQUAL (
    LaunchEnrollKeysApp (mDriverImageHandle),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mDevicePathFromHandleCallCount, 1);
  UT_ASSERT_EQUAL (mInitializeFwVolNodeCallCount, 1);
  UT_ASSERT_EQUAL (mAppendDevicePathNodeCallCount, 1);
  UT_ASSERT_EQUAL (mLoadImageCallCount, 0);
  UT_ASSERT_EQUAL (mStartImageCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestLaunchEnrollKeysAppLoadFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLoadImageStatus = EFI_SECURITY_VIOLATION;

  UT_ASSERT_STATUS_EQUAL (
    LaunchEnrollKeysApp (mDriverImageHandle),
    EFI_SECURITY_VIOLATION
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mDevicePathFromHandleCallCount, 1);
  UT_ASSERT_EQUAL (mInitializeFwVolNodeCallCount, 1);
  UT_ASSERT_EQUAL (mAppendDevicePathNodeCallCount, 1);
  UT_ASSERT_EQUAL (mLoadImageCallCount, 1);
  UT_ASSERT_EQUAL (mStartImageCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestLaunchEnrollKeysAppStartFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mStartImageStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    LaunchEnrollKeysApp (mDriverImageHandle),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mDevicePathFromHandleCallCount, 1);
  UT_ASSERT_EQUAL (mInitializeFwVolNodeCallCount, 1);
  UT_ASSERT_EQUAL (mAppendDevicePathNodeCallCount, 1);
  UT_ASSERT_EQUAL (mLoadImageCallCount, 1);
  UT_ASSERT_EQUAL (mStartImageCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestLaunchEnrollKeysAppSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (LaunchEnrollKeysApp (mDriverImageHandle));
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mDevicePathFromHandleCallCount, 1);
  UT_ASSERT_EQUAL (mInitializeFwVolNodeCallCount, 1);
  UT_ASSERT_EQUAL (mAppendDevicePathNodeCallCount, 1);
  UT_ASSERT_EQUAL (mLoadImageCallCount, 1);
  UT_ASSERT_EQUAL (mStartImageCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysReturnsMissingSignedPayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      USER_MODE
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 0);
  UT_ASSERT_EQUAL (mSha256CallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysSkipsWhenHashMatches (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8       SignedPayload[OFFSET_OF_AUTHINFO2_CERT_DATA + 4] = { 0x11, 0x22, 0x33 };
  UINT8       Hash[SHA256_DIGEST_SIZE];
  UINT8       Data[MAX_SET_DATA_SIZE];
  UINTN       Size;
  EFI_STATUS  Status;

  BuildExpectedHash (Hash);
  SetTestVariable (
    L"dbSigned_0",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (SignedPayload),
    SignedPayload
    );
  SetTestVariable (
    L"dbSigned_0Hash",
    &gNVIDIATokenSpaceGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (Hash),
    Hash
    );
  ResetSetRecords ();

  UT_ASSERT_NOT_EFI_ERROR (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      USER_MODE
      )
    );
  UT_ASSERT_EQUAL (mSha256CallCount, 1);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 0);

  Size   = sizeof (Data);
  Status = GetTestVariable (
             L"db",
             &gEfiImageSecurityDatabaseGuid,
             NULL,
             &Size,
             Data
             );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysSkipsWhenHashComputeFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  SignedPayload[OFFSET_OF_AUTHINFO2_CERT_DATA + 4] = { 0x41, 0x42, 0x43 };

  SetTestVariable (
    L"dbSigned_0",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (SignedPayload),
    SignedPayload
    );
  ResetSetRecords ();
  mSha256Return = FALSE;

  UT_ASSERT_NOT_EFI_ERROR (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      USER_MODE
      )
    );
  UT_ASSERT_EQUAL (mSha256CallCount, 1);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysTreatsInvalidStoredHashAsUpdateNeeded (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  SignedPayload[OFFSET_OF_AUTHINFO2_CERT_DATA + 4] = { 0x51, 0x52, 0x53 };
  UINT8  ShortHash[4]                                     = { 0x01, 0x02, 0x03, 0x04 };

  SetTestVariable (
    L"dbSigned_0",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (SignedPayload),
    SignedPayload
    );
  SetTestVariable (
    L"dbSigned_0Hash",
    &gNVIDIATokenSpaceGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (ShortHash),
    ShortHash
    );
  ResetSetRecords ();

  UT_ASSERT_NOT_EFI_ERROR (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      USER_MODE
      )
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 2);
  UT_ASSERT_EQUAL (StrCmp (mSetRecords[0].Name, L"db"), 0);
  UT_ASSERT_EQUAL (StrCmp (mSetRecords[1].Name, L"dbSigned_0Hash"), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysUserModeWritesSecureDbAndHash (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8   SignedPayload[OFFSET_OF_AUTHINFO2_CERT_DATA + 4] = { 0x21, 0x22, 0x23, 0x24 };
  UINT8   ExpectedHash[SHA256_DIGEST_SIZE];
  UINT8   Data[MAX_SET_DATA_SIZE];
  UINT32  Attributes;
  UINTN   Size;

  BuildExpectedHash (ExpectedHash);
  SetTestVariable (
    L"dbSigned_0",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (SignedPayload),
    SignedPayload
    );
  ResetSetRecords ();

  UT_ASSERT_NOT_EFI_ERROR (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      USER_MODE
      )
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 2);

  UT_ASSERT_EQUAL (StrCmp (mSetRecords[0].Name, L"db"), 0);
  UT_ASSERT_TRUE (
    CompareGuid (&mSetRecords[0].Guid, &gEfiImageSecurityDatabaseGuid)
    );
  UT_ASSERT_EQUAL (mSetRecords[0].Size, sizeof (SignedPayload));
  UT_ASSERT_MEM_EQUAL (
    mSetRecords[0].Data,
    SignedPayload,
    sizeof (SignedPayload)
    );
  UT_ASSERT_EQUAL (
    mSetRecords[0].Attributes,
    (EFI_VARIABLE_NON_VOLATILE |
     EFI_VARIABLE_BOOTSERVICE_ACCESS |
     EFI_VARIABLE_RUNTIME_ACCESS |
     EFI_VARIABLE_TIME_BASED_AUTHENTICATED_WRITE_ACCESS |
     EFI_VARIABLE_APPEND_WRITE)
    );

  UT_ASSERT_EQUAL (StrCmp (mSetRecords[1].Name, L"dbSigned_0Hash"), 0);
  UT_ASSERT_TRUE (
    CompareGuid (&mSetRecords[1].Guid, &gNVIDIATokenSpaceGuid)
    );
  UT_ASSERT_EQUAL (mSetRecords[1].Size, sizeof (ExpectedHash));
  UT_ASSERT_MEM_EQUAL (
    mSetRecords[1].Data,
    ExpectedHash,
    sizeof (ExpectedHash)
    );
  UT_ASSERT_EQUAL (
    mSetRecords[1].Attributes,
    (EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS)
    );

  Size = sizeof (Data);
  UT_ASSERT_NOT_EFI_ERROR (
    GetTestVariable (
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      &Attributes,
      &Size,
      Data
      )
    );
  UT_ASSERT_MEM_EQUAL (Data, SignedPayload, sizeof (SignedPayload));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysSetupModeWritesDefaultAndHash (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Payload[] = { 0xDE, 0xAD, 0xBE, 0xEF };
  UINT8  ExpectedHash[SHA256_DIGEST_SIZE];
  UINT8  SignedPayload[
                       OFFSET_OF_AUTHINFO2_CERT_DATA + 4 + sizeof (Payload)
  ];
  UINT8   Data[MAX_SET_DATA_SIZE];
  UINT32  Attributes;
  UINTN   Size;

  BuildExpectedHash (ExpectedHash);
  FillSignedPayload (
    SignedPayload,
    sizeof (SignedPayload),
    Payload,
    sizeof (Payload)
    );
  SetTestVariable (
    L"dbSigned_0",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (SignedPayload),
    SignedPayload
    );
  ResetSetRecords ();

  UT_ASSERT_NOT_EFI_ERROR (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      SETUP_MODE
      )
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 2);

  UT_ASSERT_EQUAL (StrCmp (mSetRecords[0].Name, L"dbDefault"), 0);
  UT_ASSERT_TRUE (
    CompareGuid (&mSetRecords[0].Guid, &gEfiGlobalVariableGuid)
    );
  UT_ASSERT_EQUAL (mSetRecords[0].Size, sizeof (Payload));
  UT_ASSERT_MEM_EQUAL (mSetRecords[0].Data, Payload, sizeof (Payload));
  UT_ASSERT_EQUAL (
    mSetRecords[0].Attributes,
    EFI_VARIABLE_BOOTSERVICE_ACCESS
    );

  UT_ASSERT_EQUAL (StrCmp (mSetRecords[1].Name, L"dbSigned_0Hash"), 0);
  UT_ASSERT_TRUE (
    CompareGuid (&mSetRecords[1].Guid, &gNVIDIATokenSpaceGuid)
    );
  UT_ASSERT_EQUAL (mSetRecords[1].Size, sizeof (ExpectedHash));
  UT_ASSERT_MEM_EQUAL (
    mSetRecords[1].Data,
    ExpectedHash,
    sizeof (ExpectedHash)
    );

  Size = sizeof (Data);
  UT_ASSERT_NOT_EFI_ERROR (
    GetTestVariable (
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      &Attributes,
      &Size,
      Data
      )
    );
  UT_ASSERT_MEM_EQUAL (Data, Payload, sizeof (Payload));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysSetupModeAppendsExistingDefault (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Existing[] = { 0xAA };
  UINT8  Payload[]  = { 0xCA, 0xFE };
  UINT8  SignedPayload[
                       OFFSET_OF_AUTHINFO2_CERT_DATA + 4 + sizeof (Payload)
  ];

  FillSignedPayload (
    SignedPayload,
    sizeof (SignedPayload),
    Payload,
    sizeof (Payload)
    );
  SetTestVariable (
    L"dbSigned_0",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (SignedPayload),
    SignedPayload
    );
  SetTestVariable (
    L"dbDefault",
    &gEfiGlobalVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (Existing),
    Existing
    );
  ResetSetRecords ();

  UT_ASSERT_NOT_EFI_ERROR (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      SETUP_MODE
      )
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 2);
  UT_ASSERT_EQUAL (StrCmp (mSetRecords[0].Name, L"dbDefault"), 0);
  UT_ASSERT_EQUAL (mSetRecords[0].Size, sizeof (Payload));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysSecureDbFailureSkipsHash (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8       SignedPayload[OFFSET_OF_AUTHINFO2_CERT_DATA + 4] = { 0x31, 0x32, 0x33 };
  UINT8       Data[MAX_SET_DATA_SIZE];
  UINTN       Size;
  EFI_STATUS  Status;

  SetTestVariable (
    L"dbSigned_0",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (SignedPayload),
    SignedPayload
    );
  MockUefiSetVariable (
    L"db",
    &gEfiImageSecurityDatabaseGuid,
    EFI_WRITE_PROTECTED
    );
  ResetSetRecords ();

  UT_ASSERT_STATUS_EQUAL (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      USER_MODE
      ),
    EFI_WRITE_PROTECTED
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);

  Size   = sizeof (Data);
  Status = GetTestVariable (
             L"dbSigned_0Hash",
             &gNVIDIATokenSpaceGuid,
             NULL,
             &Size,
             Data
             );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysSetupModeDefaultFailureSkipsHash (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Payload[] = { 0xBA, 0xAD };
  UINT8  SignedPayload[
                       OFFSET_OF_AUTHINFO2_CERT_DATA + 4 + sizeof (Payload)
  ];

  FillSignedPayload (
    SignedPayload,
    sizeof (SignedPayload),
    Payload,
    sizeof (Payload)
    );
  SetTestVariable (
    L"dbSigned_0",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (SignedPayload),
    SignedPayload
    );
  MockUefiSetVariable (
    L"dbDefault",
    &gEfiGlobalVariableGuid,
    EFI_WRITE_PROTECTED
    );
  ResetSetRecords ();

  UT_ASSERT_STATUS_EQUAL (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      SETUP_MODE
      ),
    EFI_WRITE_PROTECTED
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (StrCmp (mSetRecords[0].Name, L"dbDefault"), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendKeysHashWriteFailureReturnsError (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  SignedPayload[OFFSET_OF_AUTHINFO2_CERT_DATA + 4] = { 0x61, 0x62, 0x63 };

  SetTestVariable (
    L"dbSigned_0",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (SignedPayload),
    SignedPayload
    );
  MockUefiSetVariable (
    L"dbSigned_0Hash",
    &gNVIDIATokenSpaceGuid,
    EFI_WRITE_PROTECTED
    );
  ResetSetRecords ();

  UT_ASSERT_STATUS_EQUAL (
    AppendKeys (
      L"dbSigned_0",
      &gNVIDIAPublicVariableGuid,
      L"db",
      &gEfiImageSecurityDatabaseGuid,
      L"dbDefault",
      &gEfiGlobalVariableGuid,
      USER_MODE
      ),
    EFI_WRITE_PROTECTED
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 2);
  UT_ASSERT_EQUAL (StrCmp (mSetRecords[1].Name, L"dbSigned_0Hash"), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUpdateSignedKeysSkipsOnSetupModeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetSetupModeStatus = EFI_NOT_READY;

  NvSecureBootUpdateSignedKeys ();
  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 1);
  UT_ASSERT_EQUAL (mGetVariable2CallCount, 0);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUpdateSignedKeysStopsEachDbOnFirstMissingPayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSetupMode = USER_MODE;

  NvSecureBootUpdateSignedKeys ();
  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 1);
  UT_ASSERT_EQUAL (mGetVariable2CallCount, NUM_DBS);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEndOfDxeClosesEventAndAttemptsSignedKeyUpdate (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetSetupModeStatus = EFI_NOT_READY;

  NvSecureBootProvisionEndOfDxe (
    (EFI_EVENT)(UINTN)0x6000,
    mDriverImageHandle
    );
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mLastClosedEvent, 0x6000);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEndOfDxeLaunchFailureSkipsSignedKeyUpdate (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  EnrollDefaultKeys;

  EnrollDefaultKeys = 1;
  SetTestVariable (
    L"EnrollDefaultSecurityKeys",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (EnrollDefaultKeys),
    &EnrollDefaultKeys
    );
  ResetSetRecords ();
  mSetupMode            = SETUP_MODE;
  mHandleProtocolStatus = EFI_NOT_FOUND;

  NvSecureBootProvisionEndOfDxe (
    (EFI_EVENT)(UINTN)0x6001,
    mDriverImageHandle
    );
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mLastClosedEvent, 0x6001);
  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 1);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mGetVariable2CallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEndOfDxeLaunchSuccessThenUpdatesSignedKeys (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  EnrollDefaultKeys;

  EnrollDefaultKeys = 1;
  SetTestVariable (
    L"EnrollDefaultSecurityKeys",
    &gNVIDIAPublicVariableGuid,
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    sizeof (EnrollDefaultKeys),
    &EnrollDefaultKeys
    );
  ResetSetRecords ();
  mSetupMode = SETUP_MODE;

  NvSecureBootProvisionEndOfDxe (
    (EFI_EVENT)(UINTN)0x6002,
    mDriverImageHandle
    );
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mLoadImageCallCount, 1);
  UT_ASSERT_EQUAL (mStartImageCallCount, 1);
  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 2);
  UT_ASSERT_EQUAL (mGetVariable2CallCount, 1 + NUM_DBS);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsOutOfResourcesWhenNotifyEventFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mProtocolNotifyReturnNull = TRUE;

  UT_ASSERT_STATUS_EQUAL (
    NvSecureBootProvisionDxeInitialize (mDriverImageHandle, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mProtocolNotifyCallCount, 1);
  UT_ASSERT_EQUAL (mEndOfDxeEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsCreateEventFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiCreateEventEx (
    &gEfiEndOfDxeEventGroupGuid,
    &mEndOfDxeEvent,
    EFI_OUT_OF_RESOURCES
    );

  UT_ASSERT_STATUS_EQUAL (
    NvSecureBootProvisionDxeInitialize (mDriverImageHandle, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mProtocolNotifyCallCount, 1);
  UT_ASSERT_EQUAL (mEndOfDxeEvent, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRegistersDefaultVarAndEndOfDxeEvents (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiCreateEventEx (
    &gEfiEndOfDxeEventGroupGuid,
    &mEndOfDxeEvent,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (
    NvSecureBootProvisionDxeInitialize (mDriverImageHandle, NULL)
    );
  UT_ASSERT_EQUAL (mProtocolNotifyCallCount, 1);
  UT_ASSERT_EQUAL (Registration, &mProtocolRegistration);
  UT_ASSERT_NOT_NULL (mProtocolNotifyNotify);
  UT_ASSERT_NOT_NULL (mEndOfDxeEvent);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDefaultVarReadyCallbackRunsSignedKeyUpdate (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiCreateEventEx (
    &gEfiEndOfDxeEventGroupGuid,
    &mEndOfDxeEvent,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (
    NvSecureBootProvisionDxeInitialize (mDriverImageHandle, NULL)
    );
  mGetSetupModeStatus = EFI_NOT_READY;
  mProtocolNotifyNotify (mProtocolNotifyEvent, mProtocolNotifyContext);

  UT_ASSERT_EQUAL (mGetSetupModeCallCount, 1);
  UT_ASSERT_EQUAL (mGetVariable2CallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
EFI_STATUS
AddProvisionTests (
  IN UNIT_TEST_FRAMEWORK_HANDLE  Framework
  )
{
  EFI_STATUS              Status;
  UNIT_TEST_SUITE_HANDLE  Suite;

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "Provision guards",
             "NvSecureBootProvisionDxe.ProvisionGuards",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AddTestCase (
    Suite,
    "Skip one-time provisioning without request variable",
    "OneTime.NoRequest",
    TestOneTimeProvisionSkipsWithoutRequest,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip one-time provisioning in USER_MODE",
    "OneTime.UserMode",
    TestOneTimeProvisionSkipsUserMode,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Launch one-time provisioning in SETUP_MODE",
    "OneTime.SetupMode",
    TestOneTimeProvisionLaunchesInSetupMode,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip one-time provisioning when SetupMode lookup fails",
    "OneTime.SetupModeFailure",
    TestOneTimeProvisionSkipsSetupModeFailure,
    TestSetup,
    TestTeardown,
    NULL
    );

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
AddLaunchTests (
  IN UNIT_TEST_FRAMEWORK_HANDLE  Framework
  )
{
  EFI_STATUS              Status;
  UNIT_TEST_SUITE_HANDLE  Suite;

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "Enroll app launch",
             "NvSecureBootProvisionDxe.Launch",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AddTestCase (
    Suite,
    "Return HandleProtocol failure",
    "Launch.HandleProtocolFailure",
    TestLaunchEnrollKeysAppHandleProtocolFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return unsupported when loaded-image device path is missing",
    "Launch.MissingDevicePath",
    TestLaunchEnrollKeysAppMissingDevicePath,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return LoadImage failure",
    "Launch.LoadImageFailure",
    TestLaunchEnrollKeysAppLoadFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return unsupported when appending the device path fails",
    "Launch.AppendDevicePathFailure",
    TestLaunchEnrollKeysAppAppendDevicePathFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return StartImage failure",
    "Launch.StartImageFailure",
    TestLaunchEnrollKeysAppStartFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Load and start the enroll app",
    "Launch.Success",
    TestLaunchEnrollKeysAppSuccess,
    TestSetup,
    TestTeardown,
    NULL
    );

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
AddKeyUpdateTests (
  IN UNIT_TEST_FRAMEWORK_HANDLE  Framework
  )
{
  EFI_STATUS              Status;
  UNIT_TEST_SUITE_HANDLE  Suite;

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "Signed key update",
             "NvSecureBootProvisionDxe.SignedKeyUpdate",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AddTestCase (
    Suite,
    "Return missing signed payload without writes",
    "AppendKeys.MissingSignedPayload",
    TestAppendKeysReturnsMissingSignedPayload,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip write when stored hash matches signed payload",
    "AppendKeys.HashMatch",
    TestAppendKeysSkipsWhenHashMatches,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip write when hash computation fails",
    "AppendKeys.HashFailure",
    TestAppendKeysSkipsWhenHashComputeFails,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Treat invalid stored hash size as update needed",
    "AppendKeys.InvalidStoredHashSize",
    TestAppendKeysTreatsInvalidStoredHashAsUpdateNeeded,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Write authenticated secure DB and hash in USER_MODE",
    "AppendKeys.UserMode",
    TestAppendKeysUserModeWritesSecureDbAndHash,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Write default DB payload and hash in SETUP_MODE",
    "AppendKeys.SetupMode",
    TestAppendKeysSetupModeWritesDefaultAndHash,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Append when default variable already exists in SETUP_MODE",
    "AppendKeys.SetupModeExistingDefault",
    TestAppendKeysSetupModeAppendsExistingDefault,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip hash write after secure DB update failure",
    "AppendKeys.DbFailure",
    TestAppendKeysSecureDbFailureSkipsHash,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip hash write after default DB update failure",
    "AppendKeys.DefaultFailure",
    TestAppendKeysSetupModeDefaultFailureSkipsHash,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return hash write failure after secure DB update",
    "AppendKeys.HashWriteFailure",
    TestAppendKeysHashWriteFailureReturnsError,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip signed-key loop when SetupMode lookup fails",
    "UpdateSignedKeys.SetupModeFailure",
    TestUpdateSignedKeysSkipsOnSetupModeFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Stop each DB scan on first missing signed payload",
    "UpdateSignedKeys.FirstMissing",
    TestUpdateSignedKeysStopsEachDbOnFirstMissingPayload,
    TestSetup,
    TestTeardown,
    NULL
    );

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
AddEventTests (
  IN UNIT_TEST_FRAMEWORK_HANDLE  Framework
  )
{
  EFI_STATUS              Status;
  UNIT_TEST_SUITE_HANDLE  Suite;

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "Event callbacks",
             "NvSecureBootProvisionDxe.Events",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AddTestCase (
    Suite,
    "Close EndOfDxe event and attempt signed-key update",
    "EndOfDxe.CloseAndUpdate",
    TestEndOfDxeClosesEventAndAttemptsSignedKeyUpdate,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip signed-key update when one-time launch fails",
    "EndOfDxe.LaunchFailure",
    TestEndOfDxeLaunchFailureSkipsSignedKeyUpdate,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Launch app then update signed keys at EndOfDxe",
    "EndOfDxe.LaunchSuccess",
    TestEndOfDxeLaunchSuccessThenUpdatesSignedKeys,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return out of resources when protocol notify event creation fails",
    "Initialize.ProtocolNotifyFailure",
    TestInitializeReturnsOutOfResourcesWhenNotifyEventFails,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return CreateEventEx failure",
    "Initialize.CreateEventFailure",
    TestInitializeReturnsCreateEventFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Register DefaultVarDone notify and EndOfDxe events",
    "Initialize.RegisterEvents",
    TestInitializeRegistersDefaultVarAndEndOfDxeEvents,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Run signed-key update from DefaultVarDone callback",
    "DefaultVarReady.UpdateSignedKeys",
    TestDefaultVarReadyCallbackRunsSignedKeyUpdate,
    TestSetup,
    TestTeardown,
    NULL
    );

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
UefiTestMain (
  VOID
  )
{
  EFI_STATUS                  Status;
  UNIT_TEST_FRAMEWORK_HANDLE  Framework;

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

  Status = AddProvisionTests (Framework);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  Status = AddLaunchTests (Framework);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  Status = AddKeyUpdateTests (Framework);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  Status = AddEventTests (Framework);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

Done:
  if (!EFI_ERROR (Status)) {
    Status = RunAllTestSuites (Framework);
  }

  FreeUnitTestFramework (Framework);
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
