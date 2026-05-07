/** @file

  Host-based unit tests for RedfishBmcResetDxe.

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
#include <IndustryStandard/RedfishHostInterface.h>
#include <IndustryStandard/SmBios.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/RedfishLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/EdkIIRedfishConfigHandler.h>
#include <Protocol/RestEx.h>
#include <Protocol/ServiceBinding.h>
#include <Protocol/Smbios.h>

#define UNIT_TEST_NAME     "RedfishBmcResetDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_DRIVER_HANDLE         ((EFI_HANDLE)(UINTN)0xB5000001)
#define TEST_IMAGE_HANDLE          ((EFI_HANDLE)(UINTN)0xB5000002)
#define TEST_ORIGINAL_REST_HANDLE  ((EFI_HANDLE)(UINTN)0xB5000003)
#define TEST_FRESH_REST_HANDLE     ((EFI_HANDLE)(UINTN)0xB5000004)
#define TEST_CONTROLLER_HANDLE     ((EFI_HANDLE)(UINTN)0xB5000005)
#define TEST_REDFISH_SERVICE       ((REDFISH_SERVICE)(UINTN)0xB5000006)
#define TEST_BMC_LOCATION          L"bmc-test"
#define TEST_BMC_LOCATION_2        L"bmc-test-2"
#define TEST_USERNAME              "admin"
#define TEST_PASSWORD              "password"

typedef struct {
  SMBIOS_TABLE_TYPE42              Type42;
  UINT8                            ProtocolCount;
  UINT8                            ProtocolType;
  UINT8                            ProtocolLength;
  REDFISH_OVER_IP_PROTOCOL_DATA    ProtocolData;
  UINT8                            EndOfRecord[2];
} TEST_SMBIOS_TYPE42_RECORD;

STATIC EFI_STATUS                          mInstallStatus;
STATIC EFI_STATUS                          mUninstallStatus;
STATIC EFI_STATUS                          mLocateHandleBufferStatus;
STATIC EFI_STATUS                          mLocateSmbiosStatus;
STATIC EFI_STATUS                          mOpenServiceBindingStatus;
STATIC EFI_STATUS                          mOpenRestExStatus;
STATIC EFI_STATUS                          mCreateChildStatus;
STATIC EFI_STATUS                          mDestroyChildStatus;
STATIC EFI_STATUS                          mConfigureStatus;
STATIC EFI_STATUS                          mPostStatus;
STATIC REDFISH_SERVICE                     mCreateServiceReturn;
STATIC BOOLEAN                             mPostReturnsStatusCode;
STATIC EFI_HTTP_STATUS_CODE                mPostHttpStatusCode;
STATIC UINTN                               mInstallCallCount;
STATIC UINTN                               mUninstallCallCount;
STATIC UINTN                               mLocateHandleBufferCallCount;
STATIC UINTN                               mLocateSmbiosCallCount;
STATIC UINTN                               mSmbiosGetNextCallCount;
STATIC UINTN                               mOpenServiceBindingCallCount;
STATIC UINTN                               mOpenRestExCallCount;
STATIC UINTN                               mCreateChildCallCount;
STATIC UINTN                               mDestroyChildCallCount;
STATIC UINTN                               mConfigureCallCount;
STATIC UINTN                               mCreateServiceCallCount;
STATIC UINTN                               mPostCallCount;
STATIC UINTN                               mFreeResponseCallCount;
STATIC UINTN                               mCleanupServiceCallCount;
STATIC VOID                                *mInstalledConfigHandler;
STATIC VOID                                *mInstalledBmcResetProtocol;
STATIC EFI_HANDLE                          mUninstallHandle;
STATIC EFI_HANDLE                          mLocatedControllers[1];
STATIC UINTN                               mLocatedControllerCount;
STATIC EFI_SMBIOS_PROTOCOL                 mSmbiosProtocol;
STATIC TEST_SMBIOS_TYPE42_RECORD           mType42Record;
STATIC BOOLEAN                             mUseType42Record;
STATIC BOOLEAN                             mType42RecordReturned;
STATIC EFI_REST_EX_PROTOCOL                mRestExProtocol;
STATIC EFI_SERVICE_BINDING_PROTOCOL        mServiceBindingProtocol;
STATIC EFI_REST_EX_HTTP_CONFIG_DATA        mCapturedHttpConfig;
STATIC EFI_HTTPv4_ACCESS_POINT             mCapturedIpv4Node;
STATIC EFI_HANDLE                          mCreatedChildHandle;
STATIC EFI_HANDLE                          mDestroyedChildHandle;
STATIC REDFISH_CONFIG_SERVICE_INFORMATION  mCapturedServiceInfo;
STATIC EDKII_REDFISH_AUTH_METHOD           mCapturedAuthMethod;
STATIC CONST CHAR8                         *mCapturedUsername;
STATIC CONST CHAR8                         *mCapturedPassword;
STATIC CONST CHAR8                         *mCapturedPostUri;
STATIC CONST CHAR8                         *mCapturedPostContent;
STATIC UINTN                               mCapturedPostContentSize;
STATIC CONST CHAR8                         *mCapturedPostContentType;

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  VA_LIST   Args;
  EFI_GUID  *Protocol;
  VOID      *Interface;
  VOID      *ConfigHandler;
  VOID      *BmcResetProtocol;

  mInstallCallCount++;
  ConfigHandler    = NULL;
  BmcResetProtocol = NULL;

  VA_START (Args, Handle);
  while (TRUE) {
    Protocol = VA_ARG (Args, EFI_GUID *);
    if (Protocol == NULL) {
      break;
    }

    Interface = VA_ARG (Args, VOID *);
    if (CompareGuid (Protocol, &gEdkIIRedfishConfigHandlerProtocolGuid)) {
      ConfigHandler = Interface;
    } else if (CompareGuid (Protocol, &gNvidiaBmcResetProtocolGuid)) {
      BmcResetProtocol = Interface;
    }
  }

  VA_END (Args);

  if (!EFI_ERROR (mInstallStatus)) {
    mInstalledConfigHandler    = ConfigHandler;
    mInstalledBmcResetProtocol = BmcResetProtocol;
    if ((Handle != NULL) && (*Handle == NULL)) {
      *Handle = TEST_DRIVER_HANDLE;
    }
  }

  return mInstallStatus;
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
  mUninstallHandle = Handle;

  return mUninstallStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateHandleBuffer (
  IN     EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN     EFI_GUID                *Protocol OPTIONAL,
  IN     VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN                   *NoHandles,
  OUT    EFI_HANDLE              **Buffer
  )
{
  mLocateHandleBufferCallCount++;
  assert_int_equal (SearchType, ByProtocol);
  assert_true (CompareGuid (Protocol, &gEfiRestExServiceBindingProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (NoHandles);
  assert_non_null (Buffer);

  if (EFI_ERROR (mLocateHandleBufferStatus)) {
    return mLocateHandleBufferStatus;
  }

  *NoHandles = mLocatedControllerCount;
  *Buffer    = AllocateCopyPool (
                 sizeof (EFI_HANDLE) * mLocatedControllerCount,
                 mLocatedControllers
                 );
  assert_non_null (*Buffer);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateProtocol (
  IN  EFI_GUID *Protocol,
  IN  VOID *Registration, OPTIONAL
  OUT VOID      **Interface
  )
{
  assert_null (Registration);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gEfiSmbiosProtocolGuid)) {
    mLocateSmbiosCallCount++;
    if (EFI_ERROR (mLocateSmbiosStatus)) {
      return mLocateSmbiosStatus;
    }

    *Interface = &mSmbiosProtocol;
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestOpenProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface OPTIONAL,
  IN  EFI_HANDLE  AgentHandle,
  IN  EFI_HANDLE  ControllerHandle,
  IN  UINT32      Attributes
  )
{
  assert_non_null (Interface);
  assert_int_equal (Attributes, EFI_OPEN_PROTOCOL_GET_PROTOCOL);

  if (CompareGuid (Protocol, &gEfiRestExServiceBindingProtocolGuid)) {
    mOpenServiceBindingCallCount++;
    if (EFI_ERROR (mOpenServiceBindingStatus)) {
      return mOpenServiceBindingStatus;
    }

    *Interface = &mServiceBindingProtocol;
    return EFI_SUCCESS;
  }

  if (CompareGuid (Protocol, &gEfiRestExProtocolGuid)) {
    mOpenRestExCallCount++;
    assert_ptr_equal (Handle, TEST_FRESH_REST_HANDLE);
    if (EFI_ERROR (mOpenRestExStatus)) {
      return mOpenRestExStatus;
    }

    *Interface = &mRestExProtocol;
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSmbiosGetNext (
  IN     CONST EFI_SMBIOS_PROTOCOL  *This,
  IN OUT EFI_SMBIOS_HANDLE          *SmbiosHandle,
  IN     EFI_SMBIOS_TYPE            *Type OPTIONAL,
  OUT    EFI_SMBIOS_TABLE_HEADER    **Record,
  OUT    EFI_HANDLE                 *ProducerHandle OPTIONAL
  )
{
  mSmbiosGetNextCallCount++;
  assert_ptr_equal (This, &mSmbiosProtocol);
  assert_non_null (SmbiosHandle);
  assert_null (Type);
  assert_non_null (Record);
  assert_null (ProducerHandle);

  if (!mUseType42Record || mType42RecordReturned) {
    *SmbiosHandle = SMBIOS_HANDLE_PI_RESERVED;
    return EFI_NOT_FOUND;
  }

  mType42RecordReturned = TRUE;
  *SmbiosHandle         = 1;
  *Record               = (EFI_SMBIOS_TABLE_HEADER *)&mType42Record;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestRestExConfigure (
  IN EFI_REST_EX_PROTOCOL     *This,
  IN EFI_REST_EX_CONFIG_DATA  RestExConfigData
  )
{
  EFI_REST_EX_HTTP_CONFIG_DATA  *Config;

  mConfigureCallCount++;
  assert_ptr_equal (This, &mRestExProtocol);
  assert_non_null (RestExConfigData);

  Config = (EFI_REST_EX_HTTP_CONFIG_DATA *)RestExConfigData;
  CopyMem (&mCapturedHttpConfig, Config, sizeof (mCapturedHttpConfig));
  if (!Config->HttpConfigData.LocalAddressIsIPv6 &&
      (Config->HttpConfigData.AccessPoint.IPv4Node != NULL))
  {
    CopyMem (
      &mCapturedIpv4Node,
      Config->HttpConfigData.AccessPoint.IPv4Node,
      sizeof (mCapturedIpv4Node)
      );
    mCapturedHttpConfig.HttpConfigData.AccessPoint.IPv4Node = &mCapturedIpv4Node;
  }

  return mConfigureStatus;
}

#include "../RedfishBmcResetDxe.c"

STATIC
VOID
ResetDriverState (
  VOID
  )
{
  if (mCachedBmcLocation != NULL) {
    FreePool (mCachedBmcLocation);
    mCachedBmcLocation = NULL;
  }

  if (mCachedHttpConfig != NULL) {
    if (!mCachedHttpConfig->HttpConfigData.LocalAddressIsIPv6) {
      if (mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node != NULL) {
        FreePool (mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node);
      }
    } else if (mCachedHttpConfig->HttpConfigData.AccessPoint.IPv6Node != NULL) {
      FreePool (mCachedHttpConfig->HttpConfigData.AccessPoint.IPv6Node);
    }

    FreePool (mCachedHttpConfig);
    mCachedHttpConfig = NULL;
  }

  ZeroMem (&mBmcResetProtocol, sizeof (mBmcResetProtocol));
  ZeroMem (&mConfigHandler, sizeof (mConfigHandler));
  mDriverHandle      = NULL;
  mImageHandle       = NULL;
  mProtocolInstalled = FALSE;
  mCachedController  = NULL;
  mCachedUseHttps    = FALSE;
}

EFI_STATUS
EFIAPI
NetLibCreateServiceChild (
  IN     EFI_HANDLE  Controller,
  IN     EFI_HANDLE  Image,
  IN     EFI_GUID    *ServiceBindingGuid,
  IN OUT EFI_HANDLE  *ChildHandle
  )
{
  mCreateChildCallCount++;
  assert_ptr_equal (Controller, TEST_CONTROLLER_HANDLE);
  assert_ptr_equal (Image, TEST_IMAGE_HANDLE);
  assert_true (CompareGuid (ServiceBindingGuid, &gEfiRestExServiceBindingProtocolGuid));
  assert_non_null (ChildHandle);

  if (EFI_ERROR (mCreateChildStatus)) {
    return mCreateChildStatus;
  }

  *ChildHandle        = TEST_FRESH_REST_HANDLE;
  mCreatedChildHandle = *ChildHandle;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NetLibDestroyServiceChild (
  IN EFI_HANDLE  Controller,
  IN EFI_HANDLE  Image,
  IN EFI_GUID    *ServiceBindingGuid,
  IN EFI_HANDLE  ChildHandle
  )
{
  mDestroyChildCallCount++;
  assert_ptr_equal (Controller, TEST_CONTROLLER_HANDLE);
  assert_ptr_equal (Image, TEST_IMAGE_HANDLE);
  assert_true (CompareGuid (ServiceBindingGuid, &gEfiRestExServiceBindingProtocolGuid));

  mDestroyedChildHandle = ChildHandle;

  return mDestroyChildStatus;
}

REDFISH_SERVICE
EFIAPI
RedfishCreateServiceWithCredential (
  IN REDFISH_CONFIG_SERVICE_INFORMATION  *RedfishConfigServiceInfo,
  IN EDKII_REDFISH_AUTH_METHOD           AuthMethod,
  IN CHAR8                               *UserId,
  IN CHAR8                               *Password
  )
{
  mCreateServiceCallCount++;
  assert_non_null (RedfishConfigServiceInfo);

  CopyMem (
    &mCapturedServiceInfo,
    RedfishConfigServiceInfo,
    sizeof (mCapturedServiceInfo)
    );
  mCapturedAuthMethod = AuthMethod;
  mCapturedUsername   = UserId;
  mCapturedPassword   = Password;

  return mCreateServiceReturn;
}

VOID
EFIAPI
RedfishCleanupService (
  IN REDFISH_SERVICE  RedfishService
  )
{
  mCleanupServiceCallCount++;
  assert_ptr_equal (RedfishService, TEST_REDFISH_SERVICE);
}

EFI_STATUS
EFIAPI
RedfishPostToUri (
  IN     REDFISH_SERVICE   RedfishService,
  IN     CONST CHAR8       *Uri,
  IN     CONST CHAR8       *Content,
  IN     UINTN             ContentSize OPTIONAL,
  IN     CONST CHAR8       *ContentType OPTIONAL,
  OUT    REDFISH_RESPONSE  *RedResponse
  )
{
  mPostCallCount++;
  assert_ptr_equal (RedfishService, TEST_REDFISH_SERVICE);
  assert_non_null (RedResponse);

  mCapturedPostUri         = Uri;
  mCapturedPostContent     = Content;
  mCapturedPostContentSize = ContentSize;
  mCapturedPostContentType = ContentType;

  if (mPostReturnsStatusCode) {
    RedResponse->StatusCode = AllocateCopyPool (
                                sizeof (*RedResponse->StatusCode),
                                &mPostHttpStatusCode
                                );
    assert_non_null (RedResponse->StatusCode);
  }

  return mPostStatus;
}

VOID
RedfishFreeResponse (
  IN EFI_HTTP_STATUS_CODE  *StatusCode,
  IN UINTN                 HeaderCount,
  IN EFI_HTTP_HEADER       *Headers,
  IN REDFISH_PAYLOAD       Payload
  )
{
  mFreeResponseCallCount++;
  assert_non_null (StatusCode);
  assert_int_equal (HeaderCount, 0);
  assert_null (Headers);
  assert_null (Payload);

  FreePool (StatusCode);
}

STATIC
VOID
BuildType42Record (
  IN UINT8  HostIp0,
  IN UINT8  HostIp1,
  IN UINT8  HostIp2,
  IN UINT8  HostIp3
  )
{
  ZeroMem (&mType42Record, sizeof (mType42Record));

  mType42Record.Type42.Hdr.Type                        = SMBIOS_TYPE_MANAGEMENT_CONTROLLER_HOST_INTERFACE;
  mType42Record.Type42.Hdr.Length                      = sizeof (SMBIOS_TABLE_TYPE42);
  mType42Record.Type42.InterfaceType                   = MCHostInterfaceTypeNetworkHostInterface;
  mType42Record.Type42.InterfaceTypeSpecificDataLength =
    sizeof (mType42Record.Type42.InterfaceTypeSpecificData);
  mType42Record.ProtocolCount  = 1;
  mType42Record.ProtocolType   = MCHostInterfaceProtocolTypeRedfishOverIP;
  mType42Record.ProtocolLength = sizeof (REDFISH_OVER_IP_PROTOCOL_DATA);

  mType42Record.ProtocolData.HostIpAddress[0] = HostIp0;
  mType42Record.ProtocolData.HostIpAddress[1] = HostIp1;
  mType42Record.ProtocolData.HostIpAddress[2] = HostIp2;
  mType42Record.ProtocolData.HostIpAddress[3] = HostIp3;
  mType42Record.ProtocolData.HostIpMask[0]    = 255;
  mType42Record.ProtocolData.HostIpMask[1]    = 255;
  mType42Record.ProtocolData.HostIpMask[2]    = 255;
  mType42Record.ProtocolData.HostIpMask[3]    = 0;
}

STATIC
VOID
SeedCachedService (
  VOID
  )
{
  mImageHandle       = TEST_IMAGE_HANDLE;
  mCachedController  = TEST_CONTROLLER_HANDLE;
  mCachedUseHttps    = TRUE;
  mCachedBmcLocation = AllocateCopyPool (
                         sizeof (TEST_BMC_LOCATION),
                         TEST_BMC_LOCATION
                         );
  assert_non_null (mCachedBmcLocation);

  mCachedHttpConfig = AllocateZeroPool (sizeof (*mCachedHttpConfig));
  assert_non_null (mCachedHttpConfig);
  mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node =
    AllocateZeroPool (sizeof (EFI_HTTPv4_ACCESS_POINT));
  assert_non_null (mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node);

  mCachedHttpConfig->SendReceiveTimeout                                     = BMC_RESET_HTTP_TIMEOUT_MS;
  mCachedHttpConfig->HttpConfigData.HttpVersion                             = HttpVersion11;
  mCachedHttpConfig->HttpConfigData.LocalAddressIsIPv6                      = FALSE;
  mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->UseDefaultAddress =
    FALSE;
  mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->LocalAddress.Addr[0] =
    192;
  mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->LocalAddress.Addr[1] =
    168;
  mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->LocalAddress.Addr[2] =
    12;
  mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->LocalAddress.Addr[3] =
    34;
}

STATIC
VOID
SeedCachedServiceWithoutHttpConfig (
  VOID
  )
{
  mImageHandle       = TEST_IMAGE_HANDLE;
  mCachedController  = TEST_CONTROLLER_HANDLE;
  mCachedUseHttps    = TRUE;
  mCachedBmcLocation = AllocateCopyPool (
                         sizeof (TEST_BMC_LOCATION),
                         TEST_BMC_LOCATION
                         );
  assert_non_null (mCachedBmcLocation);
}

STATIC
VOID
SeedCachedIpv6Service (
  VOID
  )
{
  SeedCachedServiceWithoutHttpConfig ();

  mCachedHttpConfig = AllocateZeroPool (sizeof (*mCachedHttpConfig));
  assert_non_null (mCachedHttpConfig);
  mCachedHttpConfig->HttpConfigData.AccessPoint.IPv6Node =
    AllocateZeroPool (sizeof (EFI_HTTPv6_ACCESS_POINT));
  assert_non_null (mCachedHttpConfig->HttpConfigData.AccessPoint.IPv6Node);

  mCachedHttpConfig->SendReceiveTimeout                                         = BMC_RESET_HTTP_TIMEOUT_MS;
  mCachedHttpConfig->HttpConfigData.HttpVersion                                 = HttpVersion11;
  mCachedHttpConfig->HttpConfigData.LocalAddressIsIPv6                          = TRUE;
  mCachedHttpConfig->HttpConfigData.AccessPoint.IPv6Node->LocalAddress.Addr[15] =
    1;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ResetDriverState ();

  mInstallStatus               = EFI_SUCCESS;
  mUninstallStatus             = EFI_SUCCESS;
  mLocateHandleBufferStatus    = EFI_SUCCESS;
  mLocateSmbiosStatus          = EFI_SUCCESS;
  mOpenServiceBindingStatus    = EFI_NOT_FOUND;
  mOpenRestExStatus            = EFI_SUCCESS;
  mCreateChildStatus           = EFI_SUCCESS;
  mDestroyChildStatus          = EFI_SUCCESS;
  mConfigureStatus             = EFI_SUCCESS;
  mPostStatus                  = EFI_SUCCESS;
  mCreateServiceReturn         = TEST_REDFISH_SERVICE;
  mPostReturnsStatusCode       = TRUE;
  mPostHttpStatusCode          = HTTP_STATUS_204_NO_CONTENT;
  mInstallCallCount            = 0;
  mUninstallCallCount          = 0;
  mLocateHandleBufferCallCount = 0;
  mLocateSmbiosCallCount       = 0;
  mSmbiosGetNextCallCount      = 0;
  mOpenServiceBindingCallCount = 0;
  mOpenRestExCallCount         = 0;
  mCreateChildCallCount        = 0;
  mDestroyChildCallCount       = 0;
  mConfigureCallCount          = 0;
  mCreateServiceCallCount      = 0;
  mPostCallCount               = 0;
  mFreeResponseCallCount       = 0;
  mCleanupServiceCallCount     = 0;
  mInstalledConfigHandler      = NULL;
  mInstalledBmcResetProtocol   = NULL;
  mUninstallHandle             = NULL;
  mLocatedControllers[0]       = TEST_CONTROLLER_HANDLE;
  mLocatedControllerCount      = ARRAY_SIZE (mLocatedControllers);
  mUseType42Record             = FALSE;
  mType42RecordReturned        = FALSE;
  mCreatedChildHandle          = NULL;
  mDestroyedChildHandle        = NULL;
  mCapturedAuthMethod          = AuthMethodNone;
  mCapturedUsername            = NULL;
  mCapturedPassword            = NULL;
  mCapturedPostUri             = NULL;
  mCapturedPostContent         = NULL;
  mCapturedPostContentSize     = 0;
  mCapturedPostContentType     = NULL;

  ZeroMem (&mSmbiosProtocol, sizeof (mSmbiosProtocol));
  ZeroMem (&mRestExProtocol, sizeof (mRestExProtocol));
  ZeroMem (&mServiceBindingProtocol, sizeof (mServiceBindingProtocol));
  ZeroMem (&mCapturedHttpConfig, sizeof (mCapturedHttpConfig));
  ZeroMem (&mCapturedIpv4Node, sizeof (mCapturedIpv4Node));
  ZeroMem (&mCapturedServiceInfo, sizeof (mCapturedServiceInfo));
  ZeroMem (&mType42Record, sizeof (mType42Record));

  mSmbiosProtocol.GetNext   = UnitTestSmbiosGetNext;
  mRestExProtocol.Configure = UnitTestRestExConfigure;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
RedfishBmcResetUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  gBS->InstallMultipleProtocolInterfaces =
    UnitTestInstallMultipleProtocolInterfaces;
  gBS->UninstallMultipleProtocolInterfaces =
    UnitTestUninstallMultipleProtocolInterfaces;
  gBS->LocateHandleBuffer = UnitTestLocateHandleBuffer;
  gBS->LocateProtocol     = UnitTestLocateProtocol;
  gBS->OpenProtocol       = UnitTestOpenProtocol;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
RedfishBmcResetUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetDriverState ();
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryInstallsConfigAndBmcProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetEntryPoint (
      TEST_IMAGE_HANDLE,
      NULL
      )
    );

  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHandle, TEST_DRIVER_HANDLE);
  UT_ASSERT_EQUAL (mImageHandle, TEST_IMAGE_HANDLE);
  UT_ASSERT_EQUAL (mInstalledConfigHandler, &mConfigHandler);
  UT_ASSERT_EQUAL (mInstalledBmcResetProtocol, &mBmcResetProtocol);
  UT_ASSERT_EQUAL (mConfigHandler.Init, RedfishBmcResetInit);
  UT_ASSERT_EQUAL (mConfigHandler.Stop, RedfishBmcResetStop);
  UT_ASSERT_EQUAL (mBmcResetProtocol.FactoryReset, BmcResetFactoryReset);
  UT_ASSERT_EQUAL (mBmcResetProtocol.IsAvailable, BmcResetIsAvailable);
  UT_ASSERT_TRUE (mProtocolInstalled);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryReturnsInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    RedfishBmcResetEntryPoint (
      TEST_IMAGE_HANDLE,
      NULL
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_FALSE (mProtocolInstalled);
  UT_ASSERT_EQUAL (mInstalledConfigHandler, NULL);
  UT_ASSERT_EQUAL (mInstalledBmcResetProtocol, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitCachesControllerLocationAndHostIp (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_CONFIG_SERVICE_INFORMATION  ServiceInfo;

  ZeroMem (&ServiceInfo, sizeof (ServiceInfo));
  BuildType42Record (192, 168, 12, 34);
  mUseType42Record = TRUE;

  ServiceInfo.RedfishServiceRestExHandle = TEST_ORIGINAL_REST_HANDLE;
  ServiceInfo.RedfishServiceLocation     = TEST_BMC_LOCATION;
  ServiceInfo.RedfishServiceUseHttps     = TRUE;

  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );

  UT_ASSERT_EQUAL (mOpenServiceBindingCallCount, 1);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mLocateSmbiosCallCount, 1);
  UT_ASSERT_EQUAL (mSmbiosGetNextCallCount, 1);
  UT_ASSERT_EQUAL (mCachedController, TEST_CONTROLLER_HANDLE);
  UT_ASSERT_NOT_EQUAL (mCachedBmcLocation, ServiceInfo.RedfishServiceLocation);
  UT_ASSERT_EQUAL (StrCmp (mCachedBmcLocation, TEST_BMC_LOCATION), 0);
  UT_ASSERT_TRUE (mCachedUseHttps);
  UT_ASSERT_NOT_EQUAL (mCachedHttpConfig, NULL);
  UT_ASSERT_NOT_EQUAL (
    mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node,
    NULL
    );
  UT_ASSERT_EQUAL (
    mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->LocalAddress.Addr[0],
    192
    );
  UT_ASSERT_EQUAL (
    mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->LocalAddress.Addr[1],
    168
    );
  UT_ASSERT_EQUAL (
    mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->LocalAddress.Addr[2],
    12
    );
  UT_ASSERT_EQUAL (
    mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->LocalAddress.Addr[3],
    34
    );
  UT_ASSERT_TRUE (BmcResetIsAvailable (&mBmcResetProtocol));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitIgnoresMissingServiceInfo (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_CONFIG_SERVICE_INFORMATION  ServiceInfo;

  UT_ASSERT_NOT_EFI_ERROR (RedfishBmcResetInit (&mConfigHandler, NULL));
  UT_ASSERT_FALSE (BmcResetIsAvailable (&mBmcResetProtocol));

  ZeroMem (&ServiceInfo, sizeof (ServiceInfo));
  ServiceInfo.RedfishServiceLocation = TEST_BMC_LOCATION;

  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );
  UT_ASSERT_FALSE (BmcResetIsAvailable (&mBmcResetProtocol));
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitHandlesSmbiosFailureAndVariants (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_CONFIG_SERVICE_INFORMATION  ServiceInfo;

  ZeroMem (&ServiceInfo, sizeof (ServiceInfo));
  ServiceInfo.RedfishServiceRestExHandle = TEST_ORIGINAL_REST_HANDLE;
  ServiceInfo.RedfishServiceLocation     = TEST_BMC_LOCATION;

  mLocateSmbiosStatus = EFI_NOT_FOUND;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );
  UT_ASSERT_EQUAL (mLocateSmbiosCallCount, 1);
  UT_ASSERT_EQUAL (mCachedController, TEST_CONTROLLER_HANDLE);
  UT_ASSERT_EQUAL (mCachedHttpConfig, NULL);

  ResetTestState ();
  UefiBootServicesTableDeinit ();
  UefiBootServicesTableInit ();
  gBS->LocateHandleBuffer = UnitTestLocateHandleBuffer;
  gBS->LocateProtocol     = UnitTestLocateProtocol;
  gBS->OpenProtocol       = UnitTestOpenProtocol;

  BuildType42Record (0, 0, 0, 1);
  mUseType42Record = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );
  UT_ASSERT_NOT_EQUAL (mCachedHttpConfig, NULL);
  UT_ASSERT_EQUAL (
    mCachedHttpConfig->HttpConfigData.AccessPoint.IPv4Node->LocalAddress.Addr[3],
    1
    );

  ResetTestState ();
  UefiBootServicesTableDeinit ();
  UefiBootServicesTableInit ();
  gBS->LocateHandleBuffer = UnitTestLocateHandleBuffer;
  gBS->LocateProtocol     = UnitTestLocateProtocol;
  gBS->OpenProtocol       = UnitTestOpenProtocol;

  BuildType42Record (0, 0, 0, 0);
  mUseType42Record = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );
  UT_ASSERT_EQUAL (mCachedHttpConfig, NULL);

  ResetTestState ();
  UefiBootServicesTableDeinit ();
  UefiBootServicesTableInit ();
  gBS->LocateHandleBuffer = UnitTestLocateHandleBuffer;
  gBS->LocateProtocol     = UnitTestLocateProtocol;
  gBS->OpenProtocol       = UnitTestOpenProtocol;

  BuildType42Record (192, 168, 12, 34);
  mType42Record.ProtocolType = 0xFF;
  mUseType42Record           = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );
  UT_ASSERT_EQUAL (mCachedHttpConfig, NULL);

  ResetTestState ();
  UefiBootServicesTableDeinit ();
  UefiBootServicesTableInit ();
  gBS->LocateHandleBuffer = UnitTestLocateHandleBuffer;
  gBS->LocateProtocol     = UnitTestLocateProtocol;
  gBS->OpenProtocol       = UnitTestOpenProtocol;

  BuildType42Record (192, 168, 12, 34);
  mType42Record.Type42.InterfaceType = MCHostInterfaceTypeOemDefined;
  mUseType42Record                   = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );
  UT_ASSERT_EQUAL (mCachedHttpConfig, NULL);

  ResetTestState ();
  UefiBootServicesTableDeinit ();
  UefiBootServicesTableInit ();
  gBS->LocateHandleBuffer = UnitTestLocateHandleBuffer;
  gBS->LocateProtocol     = UnitTestLocateProtocol;
  gBS->OpenProtocol       = UnitTestOpenProtocol;

  BuildType42Record (192, 168, 12, 34);
  mType42Record.Type42.Hdr.Type = 0;
  mUseType42Record              = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );
  UT_ASSERT_EQUAL (mSmbiosGetNextCallCount, 2);
  UT_ASSERT_EQUAL (mCachedHttpConfig, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitPropagatesControllerFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_CONFIG_SERVICE_INFORMATION  ServiceInfo;

  ZeroMem (&ServiceInfo, sizeof (ServiceInfo));
  ServiceInfo.RedfishServiceRestExHandle = TEST_ORIGINAL_REST_HANDLE;
  ServiceInfo.RedfishServiceLocation     = TEST_BMC_LOCATION;
  mLocateHandleBufferStatus              = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mCachedController, NULL);
  UT_ASSERT_EQUAL (mCachedBmcLocation, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitMatchesServiceBindingAndReplacesLocation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_CONFIG_SERVICE_INFORMATION  ServiceInfo;

  ZeroMem (&ServiceInfo, sizeof (ServiceInfo));
  ServiceInfo.RedfishServiceRestExHandle = TEST_ORIGINAL_REST_HANDLE;
  ServiceInfo.RedfishServiceLocation     = TEST_BMC_LOCATION;
  mOpenServiceBindingStatus              = EFI_SUCCESS;

  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );
  UT_ASSERT_EQUAL (mOpenServiceBindingCallCount, 2);
  UT_ASSERT_EQUAL (mCachedController, TEST_CONTROLLER_HANDLE);

  ServiceInfo.RedfishServiceLocation = TEST_BMC_LOCATION_2;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      )
    );
  UT_ASSERT_EQUAL (StrCmp (mCachedBmcLocation, TEST_BMC_LOCATION_2), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitFailsWithoutControllerMatch (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_CONFIG_SERVICE_INFORMATION  ServiceInfo;

  ZeroMem (&ServiceInfo, sizeof (ServiceInfo));
  ServiceInfo.RedfishServiceRestExHandle = TEST_ORIGINAL_REST_HANDLE;
  ServiceInfo.RedfishServiceLocation     = TEST_BMC_LOCATION;
  mLocatedControllers[0]                 = NULL;

  UT_ASSERT_STATUS_EQUAL (
    RedfishBmcResetInit (
      &mConfigHandler,
      &ServiceInfo
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mCachedController, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetPostsPayloadAndCleansUp (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedService ();

  UT_ASSERT_NOT_EFI_ERROR (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      )
    );

  UT_ASSERT_EQUAL (mCreateChildCallCount, 1);
  UT_ASSERT_EQUAL (mCreatedChildHandle, TEST_FRESH_REST_HANDLE);
  UT_ASSERT_EQUAL (mOpenRestExCallCount, 1);
  UT_ASSERT_EQUAL (mConfigureCallCount, 1);
  UT_ASSERT_EQUAL (mCreateServiceCallCount, 1);
  UT_ASSERT_EQUAL (mPostCallCount, 1);
  UT_ASSERT_EQUAL (mFreeResponseCallCount, 1);
  UT_ASSERT_EQUAL (mCleanupServiceCallCount, 1);
  UT_ASSERT_EQUAL (mDestroyChildCallCount, 1);
  UT_ASSERT_EQUAL (mDestroyedChildHandle, TEST_FRESH_REST_HANDLE);
  UT_ASSERT_EQUAL (
    mCapturedHttpConfig.SendReceiveTimeout,
    BMC_RESET_HTTP_TIMEOUT_MS
    );
  UT_ASSERT_EQUAL (mCapturedIpv4Node.LocalAddress.Addr[0], 192);
  UT_ASSERT_EQUAL (mCapturedIpv4Node.LocalAddress.Addr[1], 168);
  UT_ASSERT_EQUAL (mCapturedIpv4Node.LocalAddress.Addr[2], 12);
  UT_ASSERT_EQUAL (mCapturedIpv4Node.LocalAddress.Addr[3], 34);
  UT_ASSERT_EQUAL (
    mCapturedServiceInfo.RedfishServiceRestExHandle,
    TEST_FRESH_REST_HANDLE
    );
  UT_ASSERT_EQUAL (
    StrCmp (mCapturedServiceInfo.RedfishServiceLocation, TEST_BMC_LOCATION),
    0
    );
  UT_ASSERT_TRUE (mCapturedServiceInfo.RedfishServiceUseHttps);
  UT_ASSERT_EQUAL (mCapturedAuthMethod, AuthMethodHttpBasic);
  UT_ASSERT_EQUAL (mCapturedUsername, TEST_USERNAME);
  UT_ASSERT_EQUAL (mCapturedPassword, TEST_PASSWORD);
  UT_ASSERT_EQUAL (
    AsciiStrCmp (mCapturedPostUri, BMC_RESET_TO_DEFAULTS_URI),
    0
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (mCapturedPostContent, BMC_RESET_PAYLOAD),
    0
    );
  UT_ASSERT_EQUAL (mCapturedPostContentSize, AsciiStrLen (BMC_RESET_PAYLOAD));
  UT_ASSERT_EQUAL (
    AsciiStrCmp (mCapturedPostContentType, BMC_RESET_CONTENT_TYPE),
    0
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetTreatsDroppedConnectionAsSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedService ();
  mPostStatus            = EFI_DEVICE_ERROR;
  mPostReturnsStatusCode = FALSE;

  UT_ASSERT_NOT_EFI_ERROR (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      )
    );

  UT_ASSERT_EQUAL (mPostCallCount, 1);
  UT_ASSERT_EQUAL (mFreeResponseCallCount, 0);
  UT_ASSERT_EQUAL (mCleanupServiceCallCount, 1);
  UT_ASSERT_EQUAL (mDestroyChildCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetRejectsMissingCredentialsOrCache (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      NULL,
      TEST_PASSWORD
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      NULL
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      ),
    EFI_NOT_READY
    );
  UT_ASSERT_EQUAL (mCreateChildCallCount, 0);
  UT_ASSERT_EQUAL (mPostCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetConfigureFailureDestroysChild (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedService ();
  mConfigureStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      ),
    EFI_DEVICE_ERROR
    );

  UT_ASSERT_EQUAL (mCreateChildCallCount, 1);
  UT_ASSERT_EQUAL (mConfigureCallCount, 1);
  UT_ASSERT_EQUAL (mCreateServiceCallCount, 0);
  UT_ASSERT_EQUAL (mPostCallCount, 0);
  UT_ASSERT_EQUAL (mDestroyChildCallCount, 1);
  UT_ASSERT_EQUAL (mDestroyedChildHandle, TEST_FRESH_REST_HANDLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestExecuteRejectsInvalidDirectState (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    ExecuteBmcFactoryReset (
      NULL,
      TEST_PASSWORD
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    ExecuteBmcFactoryReset (
      TEST_USERNAME,
      NULL
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    ExecuteBmcFactoryReset (
      TEST_USERNAME,
      TEST_PASSWORD
      ),
    EFI_NOT_READY
    );
  UT_ASSERT_EQUAL (mCreateChildCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetCreateChildFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedService ();
  mCreateChildStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mCreateChildCallCount, 1);
  UT_ASSERT_EQUAL (mOpenRestExCallCount, 0);
  UT_ASSERT_EQUAL (mDestroyChildCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetOpenRestExFailureDestroysChild (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedService ();
  mOpenRestExStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mCreateChildCallCount, 1);
  UT_ASSERT_EQUAL (mOpenRestExCallCount, 1);
  UT_ASSERT_EQUAL (mConfigureCallCount, 0);
  UT_ASSERT_EQUAL (mDestroyChildCallCount, 1);
  UT_ASSERT_EQUAL (mDestroyedChildHandle, TEST_FRESH_REST_HANDLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetFailsWithoutHttpConfig (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedServiceWithoutHttpConfig ();

  UT_ASSERT_STATUS_EQUAL (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      ),
    EFI_NOT_READY
    );
  UT_ASSERT_EQUAL (mCreateChildCallCount, 1);
  UT_ASSERT_EQUAL (mOpenRestExCallCount, 1);
  UT_ASSERT_EQUAL (mConfigureCallCount, 0);
  UT_ASSERT_EQUAL (mDestroyChildCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetCreateServiceFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedService ();
  mCreateServiceReturn = NULL;

  UT_ASSERT_STATUS_EQUAL (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mConfigureCallCount, 1);
  UT_ASSERT_EQUAL (mCreateServiceCallCount, 1);
  UT_ASSERT_EQUAL (mPostCallCount, 0);
  UT_ASSERT_EQUAL (mCleanupServiceCallCount, 0);
  UT_ASSERT_EQUAL (mDestroyChildCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetPostFailureWithStatusCode (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedService ();
  mPostStatus         = EFI_DEVICE_ERROR;
  mPostHttpStatusCode = HTTP_STATUS_500_INTERNAL_SERVER_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mPostCallCount, 1);
  UT_ASSERT_EQUAL (mFreeResponseCallCount, 1);
  UT_ASSERT_EQUAL (mCleanupServiceCallCount, 1);
  UT_ASSERT_EQUAL (mDestroyChildCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFactoryResetUsesIpv6HttpConfig (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedIpv6Service ();

  UT_ASSERT_NOT_EFI_ERROR (
    BmcResetFactoryReset (
      &mBmcResetProtocol,
      TEST_USERNAME,
      TEST_PASSWORD
      )
    );
  UT_ASSERT_EQUAL (mConfigureCallCount, 1);
  UT_ASSERT_TRUE (mCapturedHttpConfig.HttpConfigData.LocalAddressIsIPv6);
  UT_ASSERT_EQUAL (mCleanupServiceCallCount, 1);
  UT_ASSERT_EQUAL (mDestroyChildCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopFreesIpv6CachedHttpConfig (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedIpv6Service ();

  UT_ASSERT_NOT_EFI_ERROR (RedfishBmcResetStop (&mConfigHandler));
  UT_ASSERT_EQUAL (mCachedBmcLocation, NULL);
  UT_ASSERT_EQUAL (mCachedHttpConfig, NULL);
  UT_ASSERT_EQUAL (mCachedController, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnloadStopsAndUninstallsProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SeedCachedService ();
  mProtocolInstalled = TRUE;
  mDriverHandle      = TEST_DRIVER_HANDLE;

  UT_ASSERT_NOT_EFI_ERROR (RedfishBmcResetUnload (TEST_IMAGE_HANDLE));

  UT_ASSERT_EQUAL (mCachedBmcLocation, NULL);
  UT_ASSERT_EQUAL (mCachedHttpConfig, NULL);
  UT_ASSERT_EQUAL (mCachedController, NULL);
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallHandle, TEST_DRIVER_HANDLE);
  UT_ASSERT_FALSE (mProtocolInstalled);
  UT_ASSERT_EQUAL (mDriverHandle, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnloadReturnsUninstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mProtocolInstalled = TRUE;
  mDriverHandle      = TEST_DRIVER_HANDLE;
  mUninstallStatus   = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    RedfishBmcResetUnload (
      TEST_IMAGE_HANDLE
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mUninstallCallCount, 1);
  UT_ASSERT_TRUE (mProtocolInstalled);
  UT_ASSERT_EQUAL (mDriverHandle, TEST_DRIVER_HANDLE);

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
             "Redfish BMC Reset Tests",
             "RedfishBmcReset",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto EXIT;
  }

  AddTestCase (
    Suite,
    "Entry installs Redfish config and BMC reset protocols",
    "EntryInstallsProtocols",
    TestEntryInstallsConfigAndBmcProtocols,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry propagates protocol install failure",
    "EntryInstallFailure",
    TestEntryReturnsInstallFailure,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Init caches controller, BMC location, and SMBIOS host IP",
    "InitCachesServiceInfo",
    TestInitCachesControllerLocationAndHostIp,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Init ignores missing Redfish service information",
    "InitMissingServiceInfo",
    TestInitIgnoresMissingServiceInfo,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Init handles SMBIOS Type 42 failure and variants",
    "InitSmbiosVariants",
    TestInitHandlesSmbiosFailureAndVariants,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Init propagates REST EX controller discovery failure",
    "InitControllerFailure",
    TestInitPropagatesControllerFailure,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Init matches service binding and replaces BMC location",
    "InitServiceBindingAndReplaceLocation",
    TestInitMatchesServiceBindingAndReplacesLocation,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Init fails when no controller handle can be selected",
    "InitNoControllerMatch",
    TestInitFailsWithoutControllerMatch,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset posts ResetToDefaults and cleans up resources",
    "FactoryResetPosts",
    TestFactoryResetPostsPayloadAndCleansUp,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset treats connection drop without status as success",
    "FactoryResetDroppedConnection",
    TestFactoryResetTreatsDroppedConnectionAsSuccess,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset rejects missing credentials and unavailable cache",
    "FactoryResetInvalidInputs",
    TestFactoryResetRejectsMissingCredentialsOrCache,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset destroys REST EX child on configure failure",
    "FactoryResetConfigureFailure",
    TestFactoryResetConfigureFailureDestroysChild,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Execute rejects invalid direct state",
    "ExecuteInvalidDirectState",
    TestExecuteRejectsInvalidDirectState,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset returns REST EX child creation failure",
    "FactoryResetCreateChildFailure",
    TestFactoryResetCreateChildFailure,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset destroys child on OpenProtocol failure",
    "FactoryResetOpenRestExFailure",
    TestFactoryResetOpenRestExFailureDestroysChild,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset fails when SMBIOS host IP was not cached",
    "FactoryResetNoHttpConfig",
    TestFactoryResetFailsWithoutHttpConfig,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset returns Redfish service creation failure",
    "FactoryResetCreateServiceFailure",
    TestFactoryResetCreateServiceFailure,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset returns POST failure with HTTP status",
    "FactoryResetPostFailureWithStatus",
    TestFactoryResetPostFailureWithStatusCode,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "FactoryReset handles IPv6 cached HTTP config",
    "FactoryResetIpv6Config",
    TestFactoryResetUsesIpv6HttpConfig,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Stop frees cached IPv6 HTTP config",
    "StopFreesIpv6Config",
    TestStopFreesIpv6CachedHttpConfig,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Unload stops cached state and uninstalls protocols",
    "UnloadStopsAndUninstalls",
    TestUnloadStopsAndUninstallsProtocols,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Unload returns protocol uninstall failure",
    "UnloadUninstallFailure",
    TestUnloadReturnsUninstallFailure,
    RedfishBmcResetUnitTestSetup,
    RedfishBmcResetUnitTestTeardown,
    NULL
    );

  Status = RunAllTestSuites (Framework);

EXIT:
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
