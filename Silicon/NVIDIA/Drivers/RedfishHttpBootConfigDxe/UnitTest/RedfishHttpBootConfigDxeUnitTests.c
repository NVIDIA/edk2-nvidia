/** @file

  Host-based unit tests for RedfishHttpBootConfigDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Guid/GlobalVariable.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#include "../RedfishHttpBootConfigDxe.h"

extern EFI_HII_HANDLE                         mHiiHandle;
extern EFI_HANDLE                             mDriverHandle;
extern HTTP_BOOT_URI_STORAGE                  mHttpBootUriConfig;
extern CHAR16                                 mHttpBootUriVarName[];
extern HII_VENDOR_DEVICE_PATH                 mHiiVendorDevicePath;
extern REDFISH_HTTP_BOOT_CONFIG_PRIVATE_DATA  mPrivateData;

UINT8  RedfishHttpBootConfigVfrBin[1]     = { 0 };
UINT8  RedfishHttpBootConfigDxeStrings[1] = { 0 };

#include "../RedfishHttpBootConfigDxe.c"

STATIC EFI_STATUS             mInstallStatus;
STATIC EFI_STATUS             mUninstallStatus;
STATIC UINTN                  mInstallCallCount;
STATIC UINTN                  mUninstallCallCount;
STATIC EFI_HANDLE             mInstalledHandle;
STATIC EFI_HANDLE             mUninstalledHandle;
STATIC VOID                   *mInstalledDevicePath;
STATIC VOID                   *mInstalledConfigAccess;
STATIC VOID                   *mUninstalledDevicePath;
STATIC VOID                   *mUninstalledConfigAccess;
STATIC BOOLEAN                mConfigHdrMatch;
STATIC UINTN                  mConfigHdrMatchCallCount;
STATIC EFI_STATUS             mConfigToBlockStatus;
STATIC UINTN                  mConfigToBlockCallCount;
STATIC HTTP_BOOT_URI_STORAGE  mConfigToBlockStorage;
STATIC EFI_STATUS             mBlockToConfigStatus;
STATIC UINTN                  mBlockToConfigCallCount;
STATIC HTTP_BOOT_URI_STORAGE  mLastBlockToConfigData;
STATIC CHAR16                 mBlockToConfigResult[] = L"RESULT";
STATIC BOOLEAN                mConstructConfigHdrFails;
STATIC UINTN                  mConstructConfigHdrCallCount;
STATIC CHAR16                 mConstructConfigHdrString[] = L"FULL_REQUEST";
STATIC EFI_HII_HANDLE         mHiiAddPackagesReturn;
STATIC UINTN                  mHiiAddPackagesCallCount;
STATIC EFI_HANDLE             mHiiAddPackagesDeviceHandle;
STATIC CONST EFI_GUID         *mHiiAddPackagesGuid;
STATIC EFI_STATUS             mParseStatus;
STATIC UINTN                  mParseCallCount;
STATIC EFI_MAC_ADDRESS        mParsedMac;
STATIC BOOLEAN                mParsedOnce;
STATIC CHAR16                 mParsedUri[] = L"http://192.0.2.1/boot.img";
STATIC EFI_STATUS             mCreateBootOptionStatus;
STATIC UINTN                  mCreateBootOptionCallCount;
STATIC EFI_MAC_ADDRESS        mCreateBootOptionMac;
STATIC CONST CHAR16           *mCreateBootOptionUri;
STATIC UINT16                 mCreatedBootOptionNumber;
STATIC EFI_STATUS             mCompareAndSyncStatus;
STATIC UINTN                  mCompareAndSyncCallCount;

STATIC
CHAR16 *
DuplicateString (
  IN CONST CHAR16  *String
  )
{
  return AllocateCopyPool (StrSize (String), String);
}

STATIC
VOID
SetConfigToBlockUri (
  IN CONST CHAR16  *Uri
  )
{
  ZeroMem (&mConfigToBlockStorage, sizeof (mConfigToBlockStorage));
  StrCpyS (
    mConfigToBlockStorage.HttpBootUri,
    ARRAY_SIZE (mConfigToBlockStorage.HttpBootUri),
    Uri
    );
}

STATIC
EFI_STATUS
SetHttpBootVariable (
  IN CONST CHAR16  *Uri
  )
{
  HTTP_BOOT_URI_STORAGE  Storage;

  ZeroMem (&Storage, sizeof (Storage));
  StrCpyS (Storage.HttpBootUri, ARRAY_SIZE (Storage.HttpBootUri), Uri);

  return gRT->SetVariable (
                mHttpBootUriVarName,
                &gNvidiaHttpBootConfigGuid,
                EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_NON_VOLATILE,
                sizeof (Storage),
                &Storage
                );
}

STATIC
EFI_STATUS
GetHttpBootVariable (
  OUT HTTP_BOOT_URI_STORAGE  *Storage
  )
{
  UINTN  Size;

  Size = sizeof (*Storage);
  return gRT->GetVariable (
                mHttpBootUriVarName,
                &gNvidiaHttpBootConfigGuid,
                NULL,
                &Size,
                Storage
                );
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mInstallStatus               = EFI_SUCCESS;
  mUninstallStatus             = EFI_SUCCESS;
  mInstallCallCount            = 0;
  mUninstallCallCount          = 0;
  mInstalledHandle             = (EFI_HANDLE)(UINTN)0xB0070001;
  mUninstalledHandle           = NULL;
  mInstalledDevicePath         = NULL;
  mInstalledConfigAccess       = NULL;
  mUninstalledDevicePath       = NULL;
  mUninstalledConfigAccess     = NULL;
  mConfigHdrMatch              = TRUE;
  mConfigHdrMatchCallCount     = 0;
  mConfigToBlockStatus         = EFI_SUCCESS;
  mConfigToBlockCallCount      = 0;
  mBlockToConfigStatus         = EFI_SUCCESS;
  mBlockToConfigCallCount      = 0;
  mConstructConfigHdrFails     = FALSE;
  mConstructConfigHdrCallCount = 0;
  mHiiAddPackagesReturn        = (EFI_HII_HANDLE)(UINTN)0xB0070002;
  mHiiAddPackagesCallCount     = 0;
  mHiiAddPackagesDeviceHandle  = NULL;
  mHiiAddPackagesGuid          = NULL;
  mParseStatus                 = EFI_SUCCESS;
  mParseCallCount              = 0;
  mParsedOnce                  = FALSE;
  mCreateBootOptionStatus      = EFI_SUCCESS;
  mCreateBootOptionCallCount   = 0;
  mCreateBootOptionUri         = NULL;
  mCreatedBootOptionNumber     = 0x8C7D;
  mCompareAndSyncStatus        = EFI_SUCCESS;
  mCompareAndSyncCallCount     = 0;

  ZeroMem (&mConfigToBlockStorage, sizeof (mConfigToBlockStorage));
  ZeroMem (&mLastBlockToConfigData, sizeof (mLastBlockToConfigData));
  ZeroMem (&mParsedMac, sizeof (mParsedMac));
  ZeroMem (&mCreateBootOptionMac, sizeof (mCreateBootOptionMac));
  ZeroMem (&mHttpBootUriConfig, sizeof (mHttpBootUriConfig));
  mDriverHandle = NULL;
  mHiiHandle    = NULL;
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
  EFI_GUID  *ProtocolGuid;
  VOID      *Interface;

  mInstallCallCount++;
  if (EFI_ERROR (mInstallStatus)) {
    return mInstallStatus;
  }

  if (Handle != NULL) {
    *Handle = mInstalledHandle;
  }

  VA_START (Args, Handle);
  while (TRUE) {
    ProtocolGuid = VA_ARG (Args, EFI_GUID *);
    if (ProtocolGuid == NULL) {
      break;
    }

    Interface = VA_ARG (Args, VOID *);
    if (CompareGuid (ProtocolGuid, &gEfiDevicePathProtocolGuid)) {
      mInstalledDevicePath = Interface;
    } else if (CompareGuid (ProtocolGuid, &gEfiHiiConfigAccessProtocolGuid)) {
      mInstalledConfigAccess = Interface;
    }
  }

  VA_END (Args);
  return EFI_SUCCESS;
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
  EFI_GUID  *ProtocolGuid;
  VOID      *Interface;

  mUninstallCallCount++;
  mUninstalledHandle = Handle;

  VA_START (Args, Handle);
  while (TRUE) {
    ProtocolGuid = VA_ARG (Args, EFI_GUID *);
    if (ProtocolGuid == NULL) {
      break;
    }

    Interface = VA_ARG (Args, VOID *);
    if (CompareGuid (ProtocolGuid, &gEfiDevicePathProtocolGuid)) {
      mUninstalledDevicePath = Interface;
    } else if (CompareGuid (ProtocolGuid, &gEfiHiiConfigAccessProtocolGuid)) {
      mUninstalledConfigAccess = Interface;
    }
  }

  VA_END (Args);
  return mUninstallStatus;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
HttpBootConfigUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);
  gBS->InstallMultipleProtocolInterfaces   = UnitTestInstallMultipleProtocolInterfaces;
  gBS->UninstallMultipleProtocolInterfaces = UnitTestUninstallMultipleProtocolInterfaces;
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
HttpBootConfigUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiRuntimeServicesTableDeinit (FALSE);
  UefiBootServicesTableDeinit ();
}

EFI_HII_HANDLE
EFIAPI
HiiAddPackages (
  IN CONST EFI_GUID    *PackageListGuid,
  IN       EFI_HANDLE  DeviceHandle OPTIONAL,
  ...
  )
{
  mHiiAddPackagesCallCount++;
  mHiiAddPackagesGuid         = PackageListGuid;
  mHiiAddPackagesDeviceHandle = DeviceHandle;
  return mHiiAddPackagesReturn;
}

VOID
EFIAPI
HiiRemovePackages (
  IN EFI_HII_HANDLE  HiiHandle
  )
{
}

EFI_STRING
EFIAPI
HiiConstructConfigHdr (
  IN CONST EFI_GUID  *Guid OPTIONAL,
  IN CONST CHAR16    *Name OPTIONAL,
  IN EFI_HANDLE      DriverHandle
  )
{
  mConstructConfigHdrCallCount++;
  if (mConstructConfigHdrFails) {
    return NULL;
  }

  return DuplicateString (mConstructConfigHdrString);
}

BOOLEAN
EFIAPI
HiiIsConfigHdrMatch (
  IN CONST EFI_STRING  ConfigHdr,
  IN CONST EFI_GUID    *Guid OPTIONAL,
  IN CONST CHAR16      *Name OPTIONAL
  )
{
  mConfigHdrMatchCallCount++;
  return mConfigHdrMatch;
}

EFI_STATUS
EFIAPI
HiiConfigConfigToBlock (
  IN     EFI_GUID    *FormsetGuid,
  IN     CHAR16      *VarStoreName,
  IN     EFI_STRING  Configuration,
  IN OUT VOID        *ConfigData,
  IN OUT UINTN       *ConfigDataSize,
  OUT    EFI_STRING  *Progress
  )
{
  mConfigToBlockCallCount++;
  if (Progress != NULL) {
    *Progress = Configuration + StrLen (Configuration);
  }

  if (EFI_ERROR (mConfigToBlockStatus)) {
    return mConfigToBlockStatus;
  }

  if (*ConfigDataSize < sizeof (mConfigToBlockStorage)) {
    *ConfigDataSize = sizeof (mConfigToBlockStorage);
    return EFI_BUFFER_TOO_SMALL;
  }

  CopyMem (ConfigData, &mConfigToBlockStorage, sizeof (mConfigToBlockStorage));
  *ConfigDataSize = sizeof (mConfigToBlockStorage);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
HiiConfigBlockToConfig (
  IN  EFI_GUID    *FormsetGuid,
  IN  CHAR16      *VarStoreName,
  IN  EFI_HANDLE  DriverHandle,
  IN  VOID        *ConfigData,
  IN  UINTN       ConfigDataSize,
  IN  EFI_STRING  Request,
  OUT EFI_STRING  *Progress,
  OUT EFI_STRING  *Results
  )
{
  mBlockToConfigCallCount++;
  CopyMem (&mLastBlockToConfigData, ConfigData, sizeof (mLastBlockToConfigData));
  if (Progress != NULL) {
    *Progress = Request + StrLen (Request);
  }

  if (EFI_ERROR (mBlockToConfigStatus)) {
    return mBlockToConfigStatus;
  }

  *Results = DuplicateString (mBlockToConfigResult);
  return (*Results == NULL) ? EFI_OUT_OF_RESOURCES : EFI_SUCCESS;
}

EFI_STATUS
ParseHttpBootUri (
  IN OUT CHAR16           *Input,
  OUT    EFI_MAC_ADDRESS  *MacAddr,
  OUT    BOOLEAN          *Once,
  OUT    CHAR16           **Uri
  )
{
  mParseCallCount++;
  if (EFI_ERROR (mParseStatus)) {
    return mParseStatus;
  }

  CopyMem (MacAddr, &mParsedMac, sizeof (*MacAddr));
  *Once = mParsedOnce;
  *Uri  = mParsedUri;
  return EFI_SUCCESS;
}

EFI_STATUS
CreateHttpBootOption (
  IN  EFI_MAC_ADDRESS  *MacAddr,
  IN  CONST CHAR16     *Uri,
  OUT UINT16           *OptionNum
  )
{
  mCreateBootOptionCallCount++;
  CopyMem (&mCreateBootOptionMac, MacAddr, sizeof (mCreateBootOptionMac));
  mCreateBootOptionUri = Uri;
  if (EFI_ERROR (mCreateBootOptionStatus)) {
    return mCreateBootOptionStatus;
  }

  *OptionNum = mCreatedBootOptionNumber;
  return EFI_SUCCESS;
}

EFI_STATUS
CompareAndSyncBootOptions (
  VOID
  )
{
  mCompareAndSyncCallCount++;
  return mCompareAndSyncStatus;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigInputValidation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  CHAR16      Config[] = L"CONFIG";

  Progress = NULL;
  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigRouteConfig (&mPrivateData.ConfigAccess, NULL, &Progress),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigRouteConfig (&mPrivateData.ConfigAccess, Config, NULL),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigRequiresMatchingHeader (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  CHAR16      Config[] = L"CONFIG";

  mConfigHdrMatch = FALSE;
  Progress        = NULL;

  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigRouteConfig (&mPrivateData.ConfigAccess, Config, &Progress),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (Progress, Config);
  UT_ASSERT_EQUAL (mConfigToBlockCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigPropagatesConfigToBlockFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  CHAR16      Config[] = L"CONFIG";

  mConfigToBlockStatus = EFI_BAD_BUFFER_SIZE;
  Progress             = NULL;

  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigRouteConfig (&mPrivateData.ConfigAccess, Config, &Progress),
    EFI_BAD_BUFFER_SIZE
    );
  UT_ASSERT_EQUAL (mConfigToBlockCallCount, 1);
  UT_ASSERT_EQUAL (mParseCallCount, 0);
  UT_ASSERT_EQUAL (mCreateBootOptionCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigDeletesEmptyVariable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS             Status;
  EFI_STRING             Progress;
  CHAR16                 Config[] = L"CONFIG";
  HTTP_BOOT_URI_STORAGE  Storage;

  UT_ASSERT_NOT_EFI_ERROR (SetHttpBootVariable (L"http://old.example/boot.img"));

  Progress = NULL;
  Status   = HttpBootConfigRouteConfig (
               &mPrivateData.ConfigAccess,
               Config,
               &Progress
               );

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_STATUS_EQUAL (GetHttpBootVariable (&Storage), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (Progress, Config + StrLen (Config));
  UT_ASSERT_EQUAL (mParseCallCount, 0);
  UT_ASSERT_EQUAL (mCreateBootOptionCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigToleratesEmptyDeleteFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  CHAR16      Config[] = L"CONFIG";

  MockUefiSetVariable (
    mHttpBootUriVarName,
    &gNvidiaHttpBootConfigGuid,
    EFI_ACCESS_DENIED
    );
  Progress = NULL;

  UT_ASSERT_NOT_EFI_ERROR (
    HttpBootConfigRouteConfig (&mPrivateData.ConfigAccess, Config, &Progress)
    );
  UT_ASSERT_EQUAL (Progress, Config + StrLen (Config));
  UT_ASSERT_EQUAL (mParseCallCount, 0);
  UT_ASSERT_EQUAL (mCreateBootOptionCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigRejectsInvalidUri (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING             Progress;
  CHAR16                 Config[] = L"CONFIG";
  HTTP_BOOT_URI_STORAGE  Storage;

  SetConfigToBlockUri (L"not-a-uri");
  mParseStatus = EFI_INVALID_PARAMETER;
  Progress     = NULL;

  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigRouteConfig (&mPrivateData.ConfigAccess, Config, &Progress),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (GetHttpBootVariable (&Storage), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (Progress, Config + StrLen (Config));
  UT_ASSERT_EQUAL (mCreateBootOptionCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigPropagatesVariableWriteFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  CHAR16      Config[] = L"CONFIG";

  SetConfigToBlockUri (L"http://192.0.2.1/boot.img");
  MockUefiSetVariable (
    mHttpBootUriVarName,
    &gNvidiaHttpBootConfigGuid,
    EFI_ACCESS_DENIED
    );
  Progress = NULL;

  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigRouteConfig (&mPrivateData.ConfigAccess, Config, &Progress),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (Progress, Config + StrLen (Config));
  UT_ASSERT_EQUAL (mParseCallCount, 1);
  UT_ASSERT_EQUAL (mCreateBootOptionCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigCleansUpCreateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING             Progress;
  CHAR16                 Config[] = L"CONFIG";
  HTTP_BOOT_URI_STORAGE  Storage;

  SetConfigToBlockUri (L"http://192.0.2.1/boot.img");
  mCreateBootOptionStatus = EFI_NOT_FOUND;
  Progress                = NULL;

  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigRouteConfig (&mPrivateData.ConfigAccess, Config, &Progress),
    EFI_NOT_FOUND
    );
  UT_ASSERT_STATUS_EQUAL (GetHttpBootVariable (&Storage), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (Progress, Config + StrLen (Config));
  UT_ASSERT_EQUAL (mCreateBootOptionCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestExtractConfigHandlesNullRequestFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;

  mConstructConfigHdrFails = TRUE;
  Progress                 = NULL;
  Results                  = NULL;
  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigExtractConfig (
      &mPrivateData.ConfigAccess,
      NULL,
      &Progress,
      &Results
      ),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mConstructConfigHdrCallCount, 1);
  UT_ASSERT_EQUAL (mBlockToConfigCallCount, 0);

  ResetTestState ();
  MockUefiGetVariable (
    mHttpBootUriVarName,
    &gNvidiaHttpBootConfigGuid,
    EFI_ACCESS_DENIED
    );
  Progress = NULL;
  Results  = NULL;
  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigExtractConfig (
      &mPrivateData.ConfigAccess,
      NULL,
      &Progress,
      &Results
      ),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mConstructConfigHdrCallCount, 1);
  UT_ASSERT_EQUAL (mBlockToConfigCallCount, 0);
  UT_ASSERT_EQUAL (Results, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigPersistsValidUri (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING             Progress;
  CHAR16                 Config[] = L"CONFIG";
  HTTP_BOOT_URI_STORAGE  Storage;

  SetConfigToBlockUri (L"http://192.0.2.1/boot.img");
  mParsedMac.Addr[0] = 0xAA;
  mParsedMac.Addr[5] = 0x55;
  Progress           = NULL;

  UT_ASSERT_NOT_EFI_ERROR (
    HttpBootConfigRouteConfig (&mPrivateData.ConfigAccess, Config, &Progress)
    );
  UT_ASSERT_NOT_EFI_ERROR (GetHttpBootVariable (&Storage));
  UT_ASSERT_EQUAL (StrCmp (Storage.HttpBootUri, L"http://192.0.2.1/boot.img"), 0);
  UT_ASSERT_EQUAL (Progress, Config + StrLen (Config));
  UT_ASSERT_EQUAL (mCreateBootOptionCallCount, 1);
  UT_ASSERT_EQUAL (mCreateBootOptionMac.Addr[0], 0xAA);
  UT_ASSERT_EQUAL (mCreateBootOptionMac.Addr[5], 0x55);
  UT_ASSERT_EQUAL (StrCmp (mCreateBootOptionUri, mParsedUri), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestExtractConfigInputValidation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;
  CHAR16      Request[] = L"REQUEST";

  Results = NULL;
  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigExtractConfig (
      &mPrivateData.ConfigAccess,
      Request,
      NULL,
      &Results
      ),
    EFI_INVALID_PARAMETER
    );

  Progress = NULL;
  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigExtractConfig (
      &mPrivateData.ConfigAccess,
      Request,
      &Progress,
      NULL
      ),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestExtractConfigRequiresMatchingHeader (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;
  CHAR16      Request[] = L"REQUEST";

  mConfigHdrMatch = FALSE;
  Progress        = NULL;
  Results         = (EFI_STRING)(UINTN)0xBAD;

  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigExtractConfig (
      &mPrivateData.ConfigAccess,
      Request,
      &Progress,
      &Results
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (Progress, Request);
  UT_ASSERT_EQUAL (Results, NULL);
  UT_ASSERT_EQUAL (mBlockToConfigCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestExtractConfigBuildsFullRequest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;

  UT_ASSERT_NOT_EFI_ERROR (SetHttpBootVariable (L"http://192.0.2.1/boot.img"));
  Progress = NULL;
  Results  = NULL;

  UT_ASSERT_NOT_EFI_ERROR (
    HttpBootConfigExtractConfig (
      &mPrivateData.ConfigAccess,
      NULL,
      &Progress,
      &Results
      )
    );
  UT_ASSERT_EQUAL (mConstructConfigHdrCallCount, 1);
  UT_ASSERT_EQUAL (mBlockToConfigCallCount, 1);
  UT_ASSERT_EQUAL (
    StrCmp (mLastBlockToConfigData.HttpBootUri, L"http://192.0.2.1/boot.img"),
    0
    );
  UT_ASSERT_EQUAL (StrCmp (Results, mBlockToConfigResult), 0);

  FreePool (Results);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestExtractConfigZerosMissingVariable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;
  CHAR16      Request[] = L"REQUEST";

  Progress = NULL;
  Results  = NULL;

  UT_ASSERT_NOT_EFI_ERROR (
    HttpBootConfigExtractConfig (
      &mPrivateData.ConfigAccess,
      Request,
      &Progress,
      &Results
      )
    );
  UT_ASSERT_EQUAL (mLastBlockToConfigData.HttpBootUri[0], L'\0');
  UT_ASSERT_EQUAL (StrCmp (Results, mBlockToConfigResult), 0);

  FreePool (Results);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestExtractConfigPropagatesGetVariableFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;
  CHAR16      Request[] = L"REQUEST";

  MockUefiGetVariable (
    mHttpBootUriVarName,
    &gNvidiaHttpBootConfigGuid,
    EFI_ACCESS_DENIED
    );
  Progress = NULL;
  Results  = NULL;

  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigExtractConfig (
      &mPrivateData.ConfigAccess,
      Request,
      &Progress,
      &Results
      ),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mBlockToConfigCallCount, 0);
  UT_ASSERT_EQUAL (Results, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointInstallsHiiAndSyncs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mCompareAndSyncStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_NOT_EFI_ERROR (RedfishHttpBootConfigEntryPoint (NULL, NULL));
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mHiiAddPackagesCallCount, 1);
  UT_ASSERT_EQUAL (mCompareAndSyncCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHandle, mInstalledHandle);
  UT_ASSERT_EQUAL (mHiiHandle, mHiiAddPackagesReturn);
  UT_ASSERT_EQUAL (mInstalledDevicePath, &mHiiVendorDevicePath);
  UT_ASSERT_EQUAL (mInstalledConfigAccess, &mPrivateData.ConfigAccess);
  UT_ASSERT_EQUAL (mHiiAddPackagesDeviceHandle, mInstalledHandle);
  UT_ASSERT_EQUAL (mHiiAddPackagesGuid, &gRedfishHttpBootConfigFormsetGuid);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointPropagatesInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    RedfishHttpBootConfigEntryPoint (NULL, NULL),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mHiiAddPackagesCallCount, 0);
  UT_ASSERT_EQUAL (mCompareAndSyncCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointUninstallsOnHiiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHiiAddPackagesReturn = NULL;

  UT_ASSERT_STATUS_EQUAL (
    RedfishHttpBootConfigEntryPoint (NULL, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mHiiAddPackagesCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mCompareAndSyncCallCount, 0);
  UT_ASSERT_EQUAL (mUninstalledHandle, mInstalledHandle);
  UT_ASSERT_EQUAL (mUninstalledDevicePath, &mHiiVendorDevicePath);
  UT_ASSERT_EQUAL (mUninstalledConfigAccess, &mPrivateData.ConfigAccess);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCallbackIsUnsupported (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_IFR_TYPE_VALUE          Value;
  EFI_BROWSER_ACTION_REQUEST  ActionRequest;

  ZeroMem (&Value, sizeof (Value));
  ActionRequest = EFI_BROWSER_ACTION_REQUEST_NONE;

  UT_ASSERT_STATUS_EQUAL (
    HttpBootConfigCallback (
      &mPrivateData.ConfigAccess,
      EFI_BROWSER_ACTION_CHANGING,
      0,
      EFI_IFR_TYPE_STRING,
      &Value,
      &ActionRequest
      ),
    EFI_UNSUPPORTED
    );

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
             "RedfishHttpBootConfigDxe Unit Tests",
             gEfiCallerBaseName,
             "1.0"
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "Redfish HTTP Boot Config Tests",
             "RedfishHttpBootConfigDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "rejects invalid RouteConfig inputs",
    "RouteConfig.InputValidation",
    TestRouteConfigInputValidation,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "rejects RouteConfig for other varstores",
    "RouteConfig.HeaderMismatch",
    TestRouteConfigRequiresMatchingHeader,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "propagates RouteConfig block parsing failures",
    "RouteConfig.ConfigToBlockFailure",
    TestRouteConfigPropagatesConfigToBlockFailure,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "deletes the HTTP boot variable for empty URI",
    "RouteConfig.EmptyUri",
    TestRouteConfigDeletesEmptyVariable,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "tolerates delete failures for empty URI",
    "RouteConfig.EmptyDeleteFailure",
    TestRouteConfigToleratesEmptyDeleteFailure,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "rejects invalid HTTP boot URI",
    "RouteConfig.InvalidUri",
    TestRouteConfigRejectsInvalidUri,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "propagates variable write failures",
    "RouteConfig.VariableWriteFailure",
    TestRouteConfigPropagatesVariableWriteFailure,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "cleans variable after boot-option creation failure",
    "RouteConfig.CreateFailure",
    TestRouteConfigCleansUpCreateFailure,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "persists valid URI and creates boot option",
    "RouteConfig.ValidUri",
    TestRouteConfigPersistsValidUri,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "rejects invalid ExtractConfig inputs",
    "ExtractConfig.InputValidation",
    TestExtractConfigInputValidation,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "rejects ExtractConfig for other varstores",
    "ExtractConfig.HeaderMismatch",
    TestExtractConfigRequiresMatchingHeader,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "builds full request for NULL ExtractConfig request",
    "ExtractConfig.FullRequest",
    TestExtractConfigBuildsFullRequest,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "handles NULL ExtractConfig request failures",
    "ExtractConfig.NullRequestFailures",
    TestExtractConfigHandlesNullRequestFailures,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "returns zeroed config when variable is missing",
    "ExtractConfig.MissingVariable",
    TestExtractConfigZerosMissingVariable,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "propagates variable read failures",
    "ExtractConfig.GetVariableFailure",
    TestExtractConfigPropagatesGetVariableFailure,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "installs HII protocols and syncs boot options",
    "EntryPoint.Success",
    TestEntryPointInstallsHiiAndSyncs,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "propagates protocol install failure",
    "EntryPoint.InstallFailure",
    TestEntryPointPropagatesInstallFailure,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "uninstalls protocols when HII package install fails",
    "EntryPoint.HiiFailure",
    TestEntryPointUninstallsOnHiiFailure,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "keeps callback unsupported",
    "Callback.Unsupported",
    TestCallbackIsUnsupported,
    HttpBootConfigUnitTestSetup,
    HttpBootConfigUnitTestTeardown,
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
