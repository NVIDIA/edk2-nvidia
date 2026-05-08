/** @file

  Host-based unit tests for Tcg2ConfigDxe.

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
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#include <IndustryStandard/TpmPtp.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#include "../Tcg2ConfigImpl.h"

#define UNIT_TEST_NAME     "Tcg2ConfigDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define STR_TPM2_ACPI_HID_CONTENT                     0x1001
#define STR_TCG2_DEVICE_STATE_CONTENT                 0x1002
#define STR_TPM2_ACTIVE_HASH_ALGO_CONTENT             0x1003
#define STR_TPM2_SUPPORTED_HASH_ALGO_CONTENT          0x1004
#define STR_BIOS_HASH_ALGO_CONTENT                    0x1005
#define STR_TCG2_SUPPORTED_EVENT_LOG_FORMAT_CONTENT   0x1006
#define STR_TCG2_HASH_ALGO_BITMAP_CONTENT             0x1007
#define STR_TCG2_NUMBER_OF_PCR_BANKS_CONTENT          0x1008
#define STR_TCG2_ACTIVE_PCR_BANKS_CONTENT             0x1009
#define STR_TCG2_DEVICE_INTERFACE_STATE_CONTENT       0x100A
#define STR_TCG2_DEVICE_INTERFACE_CAPABILITY_CONTENT  0x100B
#define STR_TCG2_PPI_VERSION_STATE_CONTENT            0x100C
#define STR_TPM2_ACPI_REVISION_STATE_CONTENT          0x100D

UINT8  Tcg2ConfigBin[sizeof (UINT32) + sizeof (EFI_HII_PACKAGE_HEADER)];
UINT8  Tcg2ConfigDxeStrings[1];

STATIC UINT8                     mPcdActiveTpmInterfaceType;
STATIC UINT64                    mPcdTpmBaseAddress;
STATIC UINT32                    mPcdTcg2HashAlgorithmBitmap;
STATIC CHAR8                     mPcdTcgPhysicalPresenceInterfaceVer[] = "1.3";
STATIC UINT8                     mPcdTpm2AcpiTableRev;
STATIC UINTN                     mPpSubmitCallCount;
STATIC UINT32                    mLastPpOperationRequest;
STATIC UINT32                    mLastPpRequestParameter;
STATIC UINT32                    mPpSubmitReturnCode;
STATIC UINTN                     mHiiSetStringCallCount;
STATIC EFI_HII_HANDLE            mLastHiiHandle;
STATIC EFI_STRING_ID             mLastStringId;
STATIC CHAR16                    mLastString[64];
STATIC UINTN                     mHiiRemovePackagesCallCount;
STATIC EFI_HII_HANDLE            mLastRemovedHiiHandle;
STATIC UINTN                     mHiiAddPackagesCallCount;
STATIC EFI_HII_HANDLE            mHiiAddPackagesReturn;
STATIC UINTN                     mInstallProtocolCallCount;
STATIC EFI_STATUS                mInstallProtocolStatus;
STATIC EFI_HANDLE                mLastInstallHandle;
STATIC UINTN                     mCreatePopUpCallCount;
STATIC UINTN                     mUninstallProtocolCallCount;
STATIC EFI_HANDLE                mLastUninstallHandle;
STATIC EFI_STATUS                mUninstallProtocolStatus;
STATIC EFI_STATUS                mTpm2GetCapabilityPcrsStatus;
STATIC TPML_PCR_SELECTION        mTpm2Pcrs;
STATIC EFI_STATUS                mTpm2CommandImplementedStatus;
STATIC BOOLEAN                   mTpm2CommandImplemented;
STATIC UINTN                     mSetVariableCallCount;
STATIC EFI_STATUS                mSetVariableStatus;
STATIC UINTN                     mLastSetVariableSize;
STATIC TCG2_CONFIGURATION_INFO   mLastConfigInfo;
STATIC TCG2_CONFIG_PRIVATE_DATA  mPrivate;
STATIC PTP_CRB_REGISTERS         mPtpRegisters;

STATIC
UINT8
UnitTestPcdGet8_PcdActiveTpmInterfaceType (
  VOID
  )
{
  return mPcdActiveTpmInterfaceType;
}

STATIC
UINT8
UnitTestPcdGet8_PcdTpm2AcpiTableRev (
  VOID
  )
{
  return mPcdTpm2AcpiTableRev;
}

STATIC
UINT32
UnitTestPcdGet32_PcdTcg2HashAlgorithmBitmap (
  VOID
  )
{
  return mPcdTcg2HashAlgorithmBitmap;
}

STATIC
UINT64
UnitTestPcdGet64_PcdTpmBaseAddress (
  VOID
  )
{
  return mPcdTpmBaseAddress;
}

STATIC
VOID *
UnitTestPcdGetPtr_PcdTcgPhysicalPresenceInterfaceVer (
  VOID
  )
{
  return mPcdTcgPhysicalPresenceInterfaceVer;
}

#undef PcdGet8
#define PcdGet8(TokenName)  UnitTestPcdGet8_##TokenName ()

#undef PcdGet32
#define PcdGet32(TokenName)  UnitTestPcdGet32_##TokenName ()

#undef PcdGet64
#define PcdGet64(TokenName)  UnitTestPcdGet64_##TokenName ()

#undef PcdGetPtr
#define PcdGetPtr(TokenName)  UnitTestPcdGetPtr_##TokenName ()

#include "../Tcg2ConfigImpl.c"

UINT32
EFIAPI
Tcg2PhysicalPresenceLibSubmitRequestToPreOSFunction (
  IN UINT32  OperationRequest,
  IN UINT32  RequestParameter
  )
{
  mPpSubmitCallCount++;
  mLastPpOperationRequest = OperationRequest;
  mLastPpRequestParameter = RequestParameter;

  return mPpSubmitReturnCode;
}

EFI_STATUS
EFIAPI
Tpm2GetCapabilityPcrs (
  OUT TPML_PCR_SELECTION  *Pcrs
  )
{
  CopyMem (Pcrs, &mTpm2Pcrs, sizeof (*Pcrs));

  return mTpm2GetCapabilityPcrsStatus;
}

EFI_STATUS
EFIAPI
Tpm2GetCapabilityIsCommandImplemented (
  IN  TPM_CC   Command,
  OUT BOOLEAN  *IsCmdImpl
  )
{
  *IsCmdImpl = mTpm2CommandImplemented;

  return mTpm2CommandImplementedStatus;
}

EFI_HII_HANDLE
EFIAPI
HiiAddPackages (
  IN CONST EFI_GUID    *PackageListGuid,
  IN       EFI_HANDLE  DeviceHandle  OPTIONAL,
  ...
  )
{
  mHiiAddPackagesCallCount++;

  return mHiiAddPackagesReturn;
}

VOID
EFIAPI
HiiRemovePackages (
  IN EFI_HII_HANDLE  HiiHandle
  )
{
  mHiiRemovePackagesCallCount++;
  mLastRemovedHiiHandle = HiiHandle;
}

EFI_STRING_ID
EFIAPI
HiiSetString (
  IN EFI_HII_HANDLE    HiiHandle,
  IN EFI_STRING_ID     StringId             OPTIONAL,
  IN CONST EFI_STRING  String,
  IN CONST CHAR8       *SupportedLanguages  OPTIONAL
  )
{
  mHiiSetStringCallCount++;
  mLastHiiHandle = HiiHandle;
  mLastStringId  = StringId;
  StrnCpyS (mLastString, ARRAY_SIZE (mLastString), String, ARRAY_SIZE (mLastString) - 1);

  return StringId;
}

EFI_STRING
EFIAPI
HiiConstructConfigHdr (
  IN CONST EFI_GUID  *Guid   OPTIONAL,
  IN CONST CHAR16    *Name   OPTIONAL,
  IN EFI_HANDLE      DriverHandle
  )
{
  return AllocateCopyPool (sizeof (L"Hdr"), L"Hdr");
}

BOOLEAN
EFIAPI
HiiSetToDefaults (
  IN CONST EFI_STRING  Request   OPTIONAL,
  IN UINT16            DefaultId
  )
{
  return TRUE;
}

BOOLEAN
EFIAPI
HiiValidateSettings (
  IN CONST EFI_STRING  Request  OPTIONAL
  )
{
  return TRUE;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSetVariable (
  IN CHAR16    *Name,
  IN EFI_GUID  *Guid,
  IN UINT32    Attributes,
  IN UINTN     DataSize,
  IN VOID      *Data
  )
{
  mSetVariableCallCount++;
  assert_int_equal (StrCmp (Name, TCG2_STORAGE_INFO_NAME), 0);
  assert_true (CompareGuid (Guid, &gTcg2ConfigFormSetGuid));
  assert_int_equal (Attributes, EFI_VARIABLE_BOOTSERVICE_ACCESS);
  assert_int_equal (DataSize, sizeof (TCG2_CONFIGURATION_INFO));
  assert_non_null (Data);

  mLastSetVariableSize = DataSize;
  CopyMem (&mLastConfigInfo, Data, sizeof (mLastConfigInfo));

  return mSetVariableStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  EFI_GUID  *ProtocolGuid;
  VOID      *Interface;
  VA_LIST   Args;

  mInstallProtocolCallCount++;
  assert_non_null (Handle);
  assert_null (*Handle);

  VA_START (Args, Handle);

  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  Interface    = VA_ARG (Args, VOID *);
  assert_true (CompareGuid (ProtocolGuid, &gEfiDevicePathProtocolGuid));
  assert_ptr_equal (Interface, &mTcg2HiiVendorDevicePath);

  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  Interface    = VA_ARG (Args, VOID *);
  assert_true (CompareGuid (ProtocolGuid, &gEfiHiiConfigAccessProtocolGuid));
  assert_ptr_equal (Interface, &mPrivate.ConfigAccess);

  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  assert_null (ProtocolGuid);

  VA_END (Args);

  if (!EFI_ERROR (mInstallProtocolStatus)) {
    *Handle            = (EFI_HANDLE)(UINTN)0x7654;
    mLastInstallHandle = *Handle;
  }

  return mInstallProtocolStatus;
}

VOID
EFIAPI
CreatePopUp (
  IN  UINTN          Attribute,
  OUT EFI_INPUT_KEY  *Key       OPTIONAL,
  ...
  )
{
  mCreatePopUpCallCount++;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestUninstallMultipleProtocolInterfaces (
  IN EFI_HANDLE  Handle,
  ...
  )
{
  EFI_GUID  *ProtocolGuid;
  VOID      *Interface;
  VA_LIST   Args;

  mUninstallProtocolCallCount++;
  mLastUninstallHandle = Handle;

  VA_START (Args, Handle);

  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  Interface    = VA_ARG (Args, VOID *);
  assert_true (CompareGuid (ProtocolGuid, &gEfiDevicePathProtocolGuid));
  assert_ptr_equal (Interface, &mTcg2HiiVendorDevicePath);

  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  Interface    = VA_ARG (Args, VOID *);
  assert_true (CompareGuid (ProtocolGuid, &gEfiHiiConfigAccessProtocolGuid));

  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  assert_null (ProtocolGuid);

  VA_END (Args);

  return mUninstallProtocolStatus;
}

STATIC
VOID
RestoreServiceOverrides (
  VOID
  )
{
  gBS->UninstallMultipleProtocolInterfaces =
    UnitTestUninstallMultipleProtocolInterfaces;
  gBS->InstallMultipleProtocolInterfaces =
    UnitTestInstallMultipleProtocolInterfaces;
  gRT->SetVariable = UnitTestSetVariable;
}

STATIC
VOID
SetInterfaceId (
  IN UINT32   InterfaceType,
  IN BOOLEAN  CapFifo,
  IN BOOLEAN  CapCrb,
  IN BOOLEAN  Locked
  )
{
  PTP_CRB_INTERFACE_IDENTIFIER  InterfaceId;

  InterfaceId.Uint32                 = 0;
  InterfaceId.Bits.InterfaceType     = InterfaceType;
  InterfaceId.Bits.CapFIFO           = CapFifo;
  InterfaceId.Bits.CapCRB            = CapCrb;
  InterfaceId.Bits.IntfSelLock       = Locked;
  InterfaceId.Bits.InterfaceSelector = PTP_INTERFACE_IDENTIFIER_INTERFACE_SELECTOR_CRB;
  MmioWrite32 ((UINTN)&mPtpRegisters.InterfaceId, InterfaceId.Uint32);
}

STATIC
VOID
AddPcrSelection (
  IN UINTN    Index,
  IN UINT16   Hash,
  IN BOOLEAN  Active
  )
{
  mTpm2Pcrs.pcrSelections[Index].hash         = Hash;
  mTpm2Pcrs.pcrSelections[Index].sizeofSelect = 1;
  mTpm2Pcrs.pcrSelections[Index].pcrSelect[0] = Active ? BIT0 : 0;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mPrivate, sizeof (mPrivate));
  ZeroMem (&mPtpRegisters, sizeof (mPtpRegisters));
  ZeroMem (mLastString, sizeof (mLastString));

  mPcdActiveTpmInterfaceType    = Tpm2PtpInterfaceCrb;
  mPcdTpmBaseAddress            = (UINT64)(UINTN)&mPtpRegisters;
  mPcdTcg2HashAlgorithmBitmap   = 0;
  mPcdTpm2AcpiTableRev          = EFI_TPM2_ACPI_TABLE_REVISION_3;
  mPpSubmitCallCount            = 0;
  mLastPpOperationRequest       = 0;
  mLastPpRequestParameter       = 0;
  mPpSubmitReturnCode           = TCG_PP_SUBMIT_REQUEST_TO_PREOS_SUCCESS;
  mHiiSetStringCallCount        = 0;
  mLastHiiHandle                = NULL;
  mLastStringId                 = 0;
  mHiiRemovePackagesCallCount   = 0;
  mLastRemovedHiiHandle         = NULL;
  mHiiAddPackagesCallCount      = 0;
  mHiiAddPackagesReturn         = (EFI_HII_HANDLE)0x1234;
  mInstallProtocolCallCount     = 0;
  mInstallProtocolStatus        = EFI_SUCCESS;
  mLastInstallHandle            = NULL;
  mCreatePopUpCallCount         = 0;
  mUninstallProtocolCallCount   = 0;
  mLastUninstallHandle          = NULL;
  mUninstallProtocolStatus      = EFI_SUCCESS;
  mTpm2GetCapabilityPcrsStatus  = EFI_NOT_FOUND;
  mTpm2CommandImplementedStatus = EFI_NOT_FOUND;
  mTpm2CommandImplemented       = FALSE;
  mSetVariableCallCount         = 0;
  mSetVariableStatus            = EFI_SUCCESS;
  mLastSetVariableSize          = 0;
  mCurrentPpRequest             = 0;

  mPrivate               = mTcg2ConfigPrivateDateTemplate;
  mPrivate.HiiHandle     = (EFI_HII_HANDLE)0xCAFE;
  mPrivate.DriverHandle  = (EFI_HANDLE)0xFACE;
  mTcg2ConfigPrivateDate = &mPrivate;

  ZeroMem (&mTpm2Pcrs, sizeof (mTpm2Pcrs));
  ZeroMem (&mLastConfigInfo, sizeof (mLastConfigInfo));
}

STATIC
UNIT_TEST_STATUS
EFIAPI
Tcg2ConfigUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);
  ResetTestState ();
  RestoreServiceOverrides ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
Tcg2ConfigUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiRuntimeServicesTableDeinit (FALSE);
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigAccessRejectsNullOutputs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;

  Progress = NULL;
  Results  = NULL;

  UT_ASSERT_STATUS_EQUAL (
    Tcg2ExtractConfig (&mPrivate.ConfigAccess, L"Request", NULL, &Results),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    Tcg2ExtractConfig (&mPrivate.ConfigAccess, L"Request", &Progress, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    Tcg2RouteConfig (&mPrivate.ConfigAccess, NULL, &Progress),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    Tcg2RouteConfig (&mPrivate.ConfigAccess, L"Config", NULL),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStringHelpersCoverKnownAlgorithms (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CHAR16                   Buffer[128];
  TCG2_CONFIGURATION_INFO  ConfigInfo;

  Buffer[0] = L'\0';
  AppendBufferWithTpmAlgHash (Buffer, sizeof (Buffer), TPM_ALG_SHA1);
  AppendBufferWithTpmAlgHash (Buffer, sizeof (Buffer), TPM_ALG_SHA256);
  AppendBufferWithTpmAlgHash (Buffer, sizeof (Buffer), TPM_ALG_SHA384);
  AppendBufferWithTpmAlgHash (Buffer, sizeof (Buffer), TPM_ALG_SHA512);
  AppendBufferWithTpmAlgHash (Buffer, sizeof (Buffer), TPM_ALG_SM3_256);
  AppendBufferWithTpmAlgHash (Buffer, sizeof (Buffer), TPM_ALG_ERROR);
  UT_ASSERT_EQUAL (
    StrCmp (Buffer, L"SHA1, SHA256, SHA384, SHA512, SM3_256"),
    0
    );

  StrCpyS (Buffer, ARRAY_SIZE (Buffer), L"Existing");
  AppendBufferWithTpmAlgHash (Buffer, sizeof (Buffer), TPM_ALG_SHA1);
  UT_ASSERT_EQUAL (StrCmp (Buffer, L"Existing, SHA1"), 0);

  FillBufferWithBootHashAlg (
    Buffer,
    sizeof (Buffer),
    EFI_TCG2_BOOT_HASH_ALG_SHA1 |
    EFI_TCG2_BOOT_HASH_ALG_SHA256 |
    EFI_TCG2_BOOT_HASH_ALG_SHA384 |
    EFI_TCG2_BOOT_HASH_ALG_SHA512 |
    EFI_TCG2_BOOT_HASH_ALG_SM3_256
    );
  UT_ASSERT_EQUAL (
    StrCmp (Buffer, L"SHA1, SHA256, SHA384, SHA512, SM3_256"),
    0
    );

  FillBufferWithTCG2EventLogFormat (
    Buffer,
    sizeof (Buffer),
    EFI_TCG2_EVENT_LOG_FORMAT_TCG_1_2 |
    EFI_TCG2_EVENT_LOG_FORMAT_TCG_2 |
    BIT31
    );
  UT_ASSERT_EQUAL (StrCmp (Buffer, L"TCG_1_2, TCG_2, UNKNOWN"), 0);

  ZeroMem (&ConfigInfo, sizeof (ConfigInfo));
  SetConfigInfo (&ConfigInfo, TPM_ALG_SHA1);
  SetConfigInfo (&ConfigInfo, TPM_ALG_SHA256);
  SetConfigInfo (&ConfigInfo, TPM_ALG_SHA384);
  SetConfigInfo (&ConfigInfo, TPM_ALG_SHA512);
  SetConfigInfo (&ConfigInfo, TPM_ALG_SM3_256);
  SetConfigInfo (&ConfigInfo, TPM_ALG_ERROR);
  UT_ASSERT_TRUE (ConfigInfo.Sha1Supported);
  UT_ASSERT_TRUE (ConfigInfo.Sha256Supported);
  UT_ASSERT_TRUE (ConfigInfo.Sha384Supported);
  UT_ASSERT_TRUE (ConfigInfo.Sha512Supported);
  UT_ASSERT_TRUE (ConfigInfo.Sm3Supported);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInstallFormPopulatesTpm2Capabilities (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPrivate.TpmDeviceDetected                     = TPM_DEVICE_2_0_DTPM;
  mPrivate.ProtocolCapability.SupportedEventLogs =
    EFI_TCG2_EVENT_LOG_FORMAT_TCG_1_2 |
    EFI_TCG2_EVENT_LOG_FORMAT_TCG_2;
  mPrivate.ProtocolCapability.HashAlgorithmBitmap =
    EFI_TCG2_BOOT_HASH_ALG_SHA1 |
    EFI_TCG2_BOOT_HASH_ALG_SHA256;
  mPrivate.ProtocolCapability.NumberOfPCRBanks = 2;
  mPrivate.ProtocolCapability.ActivePcrBanks   =
    EFI_TCG2_BOOT_HASH_ALG_SHA256;
  mPcdTcg2HashAlgorithmBitmap =
    EFI_TCG2_BOOT_HASH_ALG_SHA1 |
    EFI_TCG2_BOOT_HASH_ALG_SHA384;
  mPcdActiveTpmInterfaceType    = Tpm2PtpInterfaceCrb;
  mTpm2GetCapabilityPcrsStatus  = EFI_SUCCESS;
  mTpm2CommandImplementedStatus = EFI_SUCCESS;
  mTpm2CommandImplemented       = TRUE;
  mTpm2Pcrs.count               = 3;
  AddPcrSelection (0, TPM_ALG_SHA1, TRUE);
  AddPcrSelection (1, TPM_ALG_SHA256, FALSE);
  AddPcrSelection (2, TPM_ALG_SHA384, TRUE);
  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_CRB, TRUE, TRUE, FALSE);

  UT_ASSERT_NOT_EFI_ERROR (InstallTcg2ConfigForm (&mPrivate));
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mPrivate.DriverHandle, (UINTN)mLastInstallHandle);
  UT_ASSERT_EQUAL ((UINTN)mPrivate.HiiHandle, (UINTN)mHiiAddPackagesReturn);
  UT_ASSERT_TRUE (mHiiSetStringCallCount >= 10);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mLastSetVariableSize, sizeof (TCG2_CONFIGURATION_INFO));
  UT_ASSERT_TRUE (mLastConfigInfo.Sha1Supported);
  UT_ASSERT_TRUE (mLastConfigInfo.Sha256Supported);
  UT_ASSERT_TRUE (mLastConfigInfo.Sha384Supported);
  UT_ASSERT_FALSE (mLastConfigInfo.Sha512Supported);
  UT_ASSERT_FALSE (mLastConfigInfo.Sm3Supported);
  UT_ASSERT_TRUE (mLastConfigInfo.ChangeEPSSupported);
  UT_ASSERT_EQUAL (
    mLastConfigInfo.TpmDeviceInterfaceAttempt,
    Tpm2PtpInterfaceCrb
    );
  UT_ASSERT_TRUE (mLastConfigInfo.TpmDeviceInterfacePtpFifoSupported);
  UT_ASSERT_TRUE (mLastConfigInfo.TpmDeviceInterfacePtpCrbSupported);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInstallFormCoversDeviceAndInterfaceVariants (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPrivate.TpmDeviceDetected = TPM_DEVICE_NULL;
  mSetVariableStatus         = EFI_DEVICE_ERROR;

  UT_ASSERT_NOT_EFI_ERROR (InstallTcg2ConfigForm (&mPrivate));
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);

  ResetTestState ();
  RestoreServiceOverrides ();
  mPrivate.TpmDeviceDetected = TPM_DEVICE_1_2;

  UT_ASSERT_NOT_EFI_ERROR (InstallTcg2ConfigForm (&mPrivate));
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);

  ResetTestState ();
  RestoreServiceOverrides ();
  mPrivate.TpmDeviceDetected   = (TPM_DEVICE_MAX + 1);
  mTpm2GetCapabilityPcrsStatus = EFI_SUCCESS;
  mTpm2Pcrs.count              = 1;
  AddPcrSelection (0, TPM_ALG_SHA512, TRUE);

  UT_ASSERT_NOT_EFI_ERROR (InstallTcg2ConfigForm (&mPrivate));
  UT_ASSERT_TRUE (mLastConfigInfo.Sha512Supported);

  ResetTestState ();
  RestoreServiceOverrides ();
  mPrivate.TpmDeviceDetected = TPM_DEVICE_2_0_DTPM;
  mPcdActiveTpmInterfaceType = Tpm2PtpInterfaceTis;

  UT_ASSERT_NOT_EFI_ERROR (InstallTcg2ConfigForm (&mPrivate));
  UT_ASSERT_EQUAL (
    mLastConfigInfo.TpmDeviceInterfaceAttempt,
    Tpm2PtpInterfaceTis
    );
  UT_ASSERT_FALSE (mLastConfigInfo.TpmDeviceInterfacePtpFifoSupported);
  UT_ASSERT_FALSE (mLastConfigInfo.TpmDeviceInterfacePtpCrbSupported);

  ResetTestState ();
  RestoreServiceOverrides ();
  mPrivate.TpmDeviceDetected = TPM_DEVICE_2_0_DTPM;
  mPcdActiveTpmInterfaceType = Tpm2PtpInterfaceFifo;
  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_FIFO, TRUE, FALSE, FALSE);

  UT_ASSERT_NOT_EFI_ERROR (InstallTcg2ConfigForm (&mPrivate));
  UT_ASSERT_EQUAL (
    mLastConfigInfo.TpmDeviceInterfaceAttempt,
    Tpm2PtpInterfaceFifo
    );
  UT_ASSERT_TRUE (mLastConfigInfo.TpmDeviceInterfacePtpFifoSupported);
  UT_ASSERT_FALSE (mLastConfigInfo.TpmDeviceInterfacePtpCrbSupported);

  ResetTestState ();
  RestoreServiceOverrides ();
  mPrivate.TpmDeviceDetected = TPM_DEVICE_2_0_DTPM;
  mPcdActiveTpmInterfaceType = Tpm2PtpInterfaceMax;

  UT_ASSERT_NOT_EFI_ERROR (InstallTcg2ConfigForm (&mPrivate));
  UT_ASSERT_EQUAL (
    mLastConfigInfo.TpmDeviceInterfaceAttempt,
    Tpm2PtpInterfaceMax
    );
  UT_ASSERT_FALSE (mLastConfigInfo.TpmDeviceInterfacePtpFifoSupported);
  UT_ASSERT_FALSE (mLastConfigInfo.TpmDeviceInterfacePtpCrbSupported);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInstallFormHandlesSetupFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallProtocolStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    InstallTcg2ConfigForm (&mPrivate),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mHiiAddPackagesCallCount, 0);

  ResetTestState ();
  RestoreServiceOverrides ();
  gRT->SetVariable           = UnitTestSetVariable;
  mHiiAddPackagesReturn      = NULL;
  mPrivate.DriverHandle      = NULL;
  mPrivate.TpmDeviceDetected = TPM_DEVICE_NULL;

  UT_ASSERT_STATUS_EQUAL (
    InstallTcg2ConfigForm (&mPrivate),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigAccessReturnsNotFoundAndProgress (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;
  CHAR16      Request[] = L"GUID=6339D487";
  CHAR16      Config[]  = L"GUID=6339D487&NAME=TCG2_CONFIGURATION";

  Progress = NULL;
  Results  = (EFI_STRING)(UINTN)0x5A5A;
  UT_ASSERT_STATUS_EQUAL (
    Tcg2ExtractConfig (&mPrivate.ConfigAccess, Request, &Progress, &Results),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL ((UINTN)Progress, (UINTN)Request);

  Progress = NULL;
  UT_ASSERT_STATUS_EQUAL (
    Tcg2RouteConfig (&mPrivate.ConfigAccess, Config, &Progress),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL ((UINTN)Progress, (UINTN)Config);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPpRequestStatusMapping (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPpSubmitReturnCode = TCG_PP_SUBMIT_REQUEST_TO_PREOS_SUCCESS;
  UT_ASSERT_NOT_EFI_ERROR (SaveTcg2PpRequest (TCG2_PHYSICAL_PRESENCE_CLEAR));
  UT_ASSERT_EQUAL (mPpSubmitCallCount, 1);
  UT_ASSERT_EQUAL (mLastPpOperationRequest, TCG2_PHYSICAL_PRESENCE_CLEAR);
  UT_ASSERT_EQUAL (mLastPpRequestParameter, 0);
  UT_ASSERT_EQUAL (mCurrentPpRequest, TCG2_PHYSICAL_PRESENCE_CLEAR);

  mPpSubmitReturnCode = TCG_PP_SUBMIT_REQUEST_TO_PREOS_GENERAL_FAILURE;
  UT_ASSERT_STATUS_EQUAL (
    SaveTcg2PpRequest (TCG2_PHYSICAL_PRESENCE_ENABLE),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mCurrentPpRequest, TCG2_PHYSICAL_PRESENCE_CLEAR);

  mPpSubmitReturnCode = TCG_PP_SUBMIT_REQUEST_TO_PREOS_NOT_IMPLEMENTED;
  UT_ASSERT_STATUS_EQUAL (
    SaveTcg2PpRequest (TCG2_PHYSICAL_PRESENCE_ENABLE),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    SaveTcg2PpRequestParameter (0x11223344),
    EFI_UNSUPPORTED
    );

  mPpSubmitReturnCode = TCG_PP_SUBMIT_REQUEST_TO_PREOS_GENERAL_FAILURE;
  UT_ASSERT_STATUS_EQUAL (
    SaveTcg2PpRequestParameter (0x11223344),
    EFI_OUT_OF_RESOURCES
    );

  mPpSubmitReturnCode = MAX_UINT32;
  UT_ASSERT_STATUS_EQUAL (
    SaveTcg2PpRequest (TCG2_PHYSICAL_PRESENCE_ENABLE),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_STATUS_EQUAL (
    SaveTcg2PpRequestParameter (0x55667788),
    EFI_DEVICE_ERROR
    );

  mPpSubmitReturnCode = TCG_PP_SUBMIT_REQUEST_TO_PREOS_GENERAL_FAILURE;
  UT_ASSERT_STATUS_EQUAL (
    SaveTcg2PCRBanksRequest (1, TRUE),
    EFI_OUT_OF_RESOURCES
    );

  mPpSubmitReturnCode = TCG_PP_SUBMIT_REQUEST_TO_PREOS_NOT_IMPLEMENTED;
  UT_ASSERT_STATUS_EQUAL (
    SaveTcg2PCRBanksRequest (1, FALSE),
    EFI_UNSUPPORTED
    );

  mPpSubmitReturnCode = MAX_UINT32;
  UT_ASSERT_STATUS_EQUAL (
    SaveTcg2PCRBanksRequest (1, TRUE),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCallbackRejectsInvalidAndUnsupportedInputs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_IFR_TYPE_VALUE          Value;
  EFI_BROWSER_ACTION_REQUEST  ActionRequest;

  ZeroMem (&Value, sizeof (Value));
  ActionRequest = EFI_BROWSER_ACTION_REQUEST_NONE;

  UT_ASSERT_STATUS_EQUAL (
    Tcg2Callback (NULL, EFI_BROWSER_ACTION_CHANGED, KEY_TPM2_OPERATION, 0, &Value, &ActionRequest),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_CHANGED, KEY_TPM2_OPERATION, 0, NULL, &ActionRequest),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_CHANGED, KEY_TPM2_OPERATION, 0, &Value, NULL),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_STATUS_EQUAL (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_DEFAULT_STANDARD, KEY_TPM2_OPERATION, 0, &Value, &ActionRequest),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_NOT_EFI_ERROR (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_CHANGED, KEY_TPM_DEVICE, 0, &Value, &ActionRequest)
    );
  UT_ASSERT_EQUAL (mPpSubmitCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCallbackRoutesChangedRequests (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_IFR_TYPE_VALUE          Value;
  EFI_BROWSER_ACTION_REQUEST  ActionRequest;

  ZeroMem (&Value, sizeof (Value));
  ActionRequest = EFI_BROWSER_ACTION_REQUEST_NONE;

  Value.u8 = TCG2_PHYSICAL_PRESENCE_CLEAR;
  UT_ASSERT_NOT_EFI_ERROR (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_CHANGED, KEY_TPM2_OPERATION, EFI_IFR_TYPE_NUM_SIZE_8, &Value, &ActionRequest)
    );
  UT_ASSERT_EQUAL (mCurrentPpRequest, TCG2_PHYSICAL_PRESENCE_CLEAR);
  UT_ASSERT_EQUAL (mLastPpOperationRequest, TCG2_PHYSICAL_PRESENCE_CLEAR);
  UT_ASSERT_EQUAL (mLastPpRequestParameter, 0);

  Value.u32 = 0xA5A55A5A;
  UT_ASSERT_NOT_EFI_ERROR (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_CHANGED, KEY_TPM2_OPERATION_PARAMETER, EFI_IFR_TYPE_NUM_SIZE_32, &Value, &ActionRequest)
    );
  UT_ASSERT_EQUAL (mLastPpOperationRequest, TCG2_PHYSICAL_PRESENCE_CLEAR);
  UT_ASSERT_EQUAL (mLastPpRequestParameter, 0xA5A55A5A);

  mPrivate.PCRBanksDesired = BIT0;
  Value.b                  = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_CHANGED, KEY_TPM2_PCR_BANKS_REQUEST_2, EFI_IFR_TYPE_BOOLEAN, &Value, &ActionRequest)
    );
  UT_ASSERT_EQUAL (mPrivate.PCRBanksDesired, BIT0 | BIT2);
  UT_ASSERT_EQUAL (mLastPpOperationRequest, TCG2_PHYSICAL_PRESENCE_SET_PCR_BANKS);
  UT_ASSERT_EQUAL (mLastPpRequestParameter, BIT0 | BIT2);

  Value.b = FALSE;
  UT_ASSERT_NOT_EFI_ERROR (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_CHANGED, KEY_TPM2_PCR_BANKS_REQUEST_0, EFI_IFR_TYPE_BOOLEAN, &Value, &ActionRequest)
    );
  UT_ASSERT_EQUAL (mPrivate.PCRBanksDesired, BIT2);
  UT_ASSERT_EQUAL (mLastPpRequestParameter, BIT2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCallbackCoversChangingAndSubmittedWarnings (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_IFR_TYPE_VALUE          Value;
  EFI_BROWSER_ACTION_REQUEST  ActionRequest;

  ZeroMem (&Value, sizeof (Value));
  ActionRequest = EFI_BROWSER_ACTION_REQUEST_NONE;

  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_CRB, FALSE, TRUE, FALSE);
  Value.u8 = Tpm2PtpInterfaceFifo;
  UT_ASSERT_STATUS_EQUAL (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_CHANGING, KEY_TPM_DEVICE_INTERFACE, EFI_IFR_TYPE_NUM_SIZE_8, &Value, &ActionRequest),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mCreatePopUpCallCount, 1);

  Value.u64 = 0;
  UT_ASSERT_NOT_EFI_ERROR (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_SUBMITTED, KEY_TCG2_PPI_VERSION, EFI_IFR_TYPE_NUM_SIZE_64, &Value, &ActionRequest)
    );
  UT_ASSERT_EQUAL (mCreatePopUpCallCount, 2);

  Value.u8 = (UINT8)(mPcdTpm2AcpiTableRev + 1);
  UT_ASSERT_NOT_EFI_ERROR (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_SUBMITTED, KEY_TPM2_ACPI_REVISION, EFI_IFR_TYPE_NUM_SIZE_8, &Value, &ActionRequest)
    );
  UT_ASSERT_EQUAL (mCreatePopUpCallCount, 3);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCallbackFormOpenUpdatesHidString (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_IFR_TYPE_VALUE          Value;
  EFI_BROWSER_ACTION_REQUEST  ActionRequest;

  ZeroMem (&Value, sizeof (Value));
  ActionRequest = EFI_BROWSER_ACTION_REQUEST_NONE;

  UT_ASSERT_NOT_EFI_ERROR (
    Tcg2Callback (&mPrivate.ConfigAccess, EFI_BROWSER_ACTION_FORM_OPEN, 0, 0, &Value, &ActionRequest)
    );
  UT_ASSERT_EQUAL (mHiiSetStringCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mLastHiiHandle, (UINTN)mPrivate.HiiHandle);
  UT_ASSERT_EQUAL (mLastStringId, STR_TPM2_ACPI_HID_CONTENT);
  UT_ASSERT_EQUAL (StrCmp (mLastString, L"PRP0001"), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPtpSupportAndSelectorUpdates (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PTP_CRB_INTERFACE_IDENTIFIER  InterfaceId;

  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_CRB, TRUE, TRUE, FALSE);
  UT_ASSERT_TRUE (IsPtpFifoSupported (&mPtpRegisters));
  UT_ASSERT_TRUE (IsPtpCrbSupported (&mPtpRegisters));

  UT_ASSERT_NOT_EFI_ERROR (SetPtpInterface (&mPtpRegisters, Tpm2PtpInterfaceFifo));
  InterfaceId.Uint32 = MmioRead32 ((UINTN)&mPtpRegisters.InterfaceId);
  UT_ASSERT_EQUAL (
    InterfaceId.Bits.InterfaceSelector,
    PTP_INTERFACE_IDENTIFIER_INTERFACE_SELECTOR_FIFO
    );

  UT_ASSERT_NOT_EFI_ERROR (SetPtpInterface (&mPtpRegisters, Tpm2PtpInterfaceCrb));
  InterfaceId.Uint32 = MmioRead32 ((UINTN)&mPtpRegisters.InterfaceId);
  UT_ASSERT_EQUAL (
    InterfaceId.Bits.InterfaceSelector,
    PTP_INTERFACE_IDENTIFIER_INTERFACE_SELECTOR_CRB
    );

  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_TIS, TRUE, TRUE, FALSE);
  UT_ASSERT_FALSE (IsPtpFifoSupported (&mPtpRegisters));
  UT_ASSERT_FALSE (IsPtpCrbSupported (&mPtpRegisters));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPtpInterfaceRejectsUnsupportedInputs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPcdActiveTpmInterfaceType = Tpm2PtpInterfaceTis;
  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_CRB, TRUE, TRUE, FALSE);
  UT_ASSERT_STATUS_EQUAL (
    SetPtpInterface (&mPtpRegisters, Tpm2PtpInterfaceFifo),
    EFI_UNSUPPORTED
    );

  mPcdActiveTpmInterfaceType = Tpm2PtpInterfaceCrb;
  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_CRB, TRUE, TRUE, TRUE);
  UT_ASSERT_STATUS_EQUAL (
    SetPtpInterface (&mPtpRegisters, Tpm2PtpInterfaceFifo),
    EFI_WRITE_PROTECTED
    );

  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_CRB, FALSE, TRUE, FALSE);
  UT_ASSERT_STATUS_EQUAL (
    SetPtpInterface (&mPtpRegisters, Tpm2PtpInterfaceFifo),
    EFI_UNSUPPORTED
    );

  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_CRB, TRUE, FALSE, FALSE);
  UT_ASSERT_STATUS_EQUAL (
    SetPtpInterface (&mPtpRegisters, Tpm2PtpInterfaceCrb),
    EFI_UNSUPPORTED
    );

  SetInterfaceId (PTP_INTERFACE_IDENTIFIER_INTERFACE_TYPE_CRB, TRUE, TRUE, FALSE);
  UT_ASSERT_STATUS_EQUAL (
    SetPtpInterface (&mPtpRegisters, Tpm2PtpInterfaceMax),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUninstallRemovesHiiAndProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TCG2_CONFIG_PRIVATE_DATA  *PrivateData;

  PrivateData = AllocateCopyPool (sizeof (*PrivateData), &mTcg2ConfigPrivateDateTemplate);
  UT_ASSERT_NOT_NULL (PrivateData);

  PrivateData->HiiHandle    = (EFI_HII_HANDLE)0x2468;
  PrivateData->DriverHandle = (EFI_HANDLE)0x1357;

  UninstallTcg2ConfigForm (PrivateData);

  UT_ASSERT_EQUAL (mHiiRemovePackagesCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mLastRemovedHiiHandle, (UINTN)(EFI_HII_HANDLE)0x2468);
  UT_ASSERT_EQUAL (mUninstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mLastUninstallHandle, (UINTN)(EFI_HANDLE)0x1357);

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
  Suite     = NULL;

  Status = InitUnitTestFramework (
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
             "TCG2 config access and callbacks",
             "Tcg2Config",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Reject invalid ConfigAccess output parameters",
    "ConfigAccess.InvalidOutputs",
    TestConfigAccessRejectsNullOutputs,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return not-found with progress at request/config",
    "ConfigAccess.NotFoundProgress",
    TestConfigAccessReturnsNotFoundAndProgress,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Map physical-presence submit return codes",
    "Callback.PpStatusMapping",
    TestPpRequestStatusMapping,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid callback inputs and unsupported action",
    "Callback.InvalidUnsupported",
    TestCallbackRejectsInvalidAndUnsupportedInputs,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Route changed callback requests",
    "Callback.ChangedRouting",
    TestCallbackRoutesChangedRequests,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Cover changing and submitted callback warnings",
    "Callback.ChangingSubmittedWarnings",
    TestCallbackCoversChangingAndSubmittedWarnings,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Cover hash and event-log string helpers",
    "Helpers.Strings",
    TestStringHelpersCoverKnownAlgorithms,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install form and publish TPM2 capabilities",
    "Install.Tpm2Capabilities",
    TestInstallFormPopulatesTpm2Capabilities,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install form with TPM state and interface variants",
    "Install.StateInterfaceVariants",
    TestInstallFormCoversDeviceAndInterfaceVariants,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Handle install protocol and HII package failures",
    "Install.Failures",
    TestInstallFormHandlesSetupFailures,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Update HID string on form open",
    "Callback.FormOpenHid",
    TestCallbackFormOpenUpdatesHidString,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Detect PTP support and update selector",
    "Ptp.SetSelector",
    TestPtpSupportAndSelectorUpdates,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject unsupported PTP interface updates",
    "Ptp.UnsupportedInputs",
    TestPtpInterfaceRejectsUnsupportedInputs,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Remove HII packages and config-access protocol",
    "Cleanup.Uninstall",
    TestUninstallRemovesHiiAndProtocol,
    Tcg2ConfigUnitTestSetup,
    Tcg2ConfigUnitTestTeardown,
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
