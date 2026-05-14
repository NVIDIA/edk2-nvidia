/** @file

  Host-based unit tests for EepromDxe.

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
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/Crc8Lib.h>
#include <Library/NvidiaDriverModelProtocolLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/Eeprom.h>
#include <Protocol/DriverHealth.h>

#define UNIT_TEST_NAME     "EepromDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC UINT32                        mChipId;
STATIC TEGRA_PLATFORM_TYPE           mPlatformType;
STATIC EFI_DRIVER_HEALTH_STATUS      mDriverHealthStatus;
STATIC EFI_STATUS                    mInstallMultipleProtocolInterfacesStatus;
STATIC UINTN                         mInstallMultipleProtocolInterfacesCallCount;
STATIC UINTN                         mInstalledProtocolCount;
STATIC EFI_GUID                      *mInstalledProtocolGuid[2];
STATIC VOID                          *mInstalledProtocolInterface[2];
STATIC EFI_STATUS                    mInstallDriverModelProtocolsStatus;
STATIC UINTN                         mInstallDriverModelProtocolsCallCount;
STATIC EFI_BOOT_SERVICES             mBootServices;
STATIC BOOLEAN                       mReturnPlatformResourceHob;
STATIC TEGRA_PLATFORM_RESOURCE_INFO  mPlatformResourceInfo;
STATIC TEGRABL_EEPROM_DATA           mPlatformResourceEepromData;

typedef struct {
  EFI_HOB_GUID_TYPE               Hob;
  TEGRA_PLATFORM_RESOURCE_INFO    ResourceInfo;
} TEST_PLATFORM_RESOURCE_HOB;

STATIC TEST_PLATFORM_RESOURCE_HOB  mPlatformResourceHob;

UINT32
TegraGetChipID (
  VOID
  )
{
  return mChipId;
}

TEGRA_PLATFORM_TYPE
TegraGetPlatform (
  VOID
  )
{
  return mPlatformType;
}

VOID *
EFIAPI
GetFirstGuidHob (
  IN CONST EFI_GUID  *Guid
  )
{
  if (mReturnPlatformResourceHob &&
      (Guid != NULL) &&
      CompareGuid (Guid, &gNVIDIAPlatformResourceDataGuid))
  {
    return &mPlatformResourceHob;
  }

  return NULL;
}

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
  mInstallDriverModelProtocolsCallCount++;
  return mInstallDriverModelProtocolsStatus;
}

EFI_STATUS
EFIAPI
NvidiaSetDriverHealthStatus (
  IN EFI_DRIVER_HEALTH_STATUS  HealthStatus
  )
{
  mDriverHealthStatus = HealthStatus;
  return EFI_SUCCESS;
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

  mInstallMultipleProtocolInterfacesCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  while (ProtocolGuid != NULL) {
    Interface = VA_ARG (Args, VOID *);
    assert_true (mInstalledProtocolCount < ARRAY_SIZE (mInstalledProtocolGuid));

    mInstalledProtocolGuid[mInstalledProtocolCount]        = ProtocolGuid;
    mInstalledProtocolInterface[mInstalledProtocolCount++] = Interface;
    ProtocolGuid                                           = VA_ARG (Args, EFI_GUID *);
  }

  VA_END (Args);

  if (!EFI_ERROR (mInstallMultipleProtocolInterfacesStatus) &&
      (*Handle == NULL))
  {
    *Handle = (EFI_HANDLE)(UINTN)0xEED00000;
  }

  return mInstallMultipleProtocolInterfacesStatus;
}

#include "../Eeprom.c"

STATIC
VOID
FinalizeChecksum (
  IN OUT T234_EEPROM_DATA  *EepromData
  )
{
  EepromData->Checksum = CalculateCrc8 (
                           (UINT8 *)EepromData,
                           EEPROM_DATA_SIZE - 1,
                           0,
                           TYPE_CRC8_MAXIM
                           );
}

STATIC
VOID
BuildValidEepromData (
  OUT T234_EEPROM_DATA  *EepromData
  )
{
  STATIC CONST UINT8  DefaultMac[NET_ETHER_ADDR_LEN]  = { 0x00, 0x04, 0x4b, 0x11, 0x22, 0x33 };
  STATIC CONST UINT8  CustomerMac[NET_ETHER_ADDR_LEN] = { 0x00, 0x04, 0x4b, 0xaa, 0xbb, 0xcc };

  ZeroMem (EepromData, sizeof (*EepromData));

  EepromData->Version = T234_EEPROM_VERSION;
  EepromData->Size    = sizeof (*EepromData);
  CopyMem (EepromData->PartNumber.TegraEepromPartNumber.Leading, "699", 3);
  EepromData->PartNumber.TegraEepromPartNumber.Separator0 = '-';
  EepromData->PartNumber.TegraEepromPartNumber.Class      = '8';
  CopyMem (EepromData->PartNumber.TegraEepromPartNumber.Id, "1234", 4);
  EepromData->PartNumber.TegraEepromPartNumber.Separator1 = '-';
  CopyMem (EepromData->PartNumber.TegraEepromPartNumber.Sku, "0001", 4);
  EepromData->PartNumber.TegraEepromPartNumber.Separator2 = '-';
  CopyMem (EepromData->PartNumber.TegraEepromPartNumber.Fab, "100", 3);
  EepromData->PartNumber.TegraEepromPartNumber.Separator3 = ' ';
  EepromData->PartNumber.TegraEepromPartNumber.Revision   = 'A';
  EepromData->PartNumber.TegraEepromPartNumber.Separator4 = '.';
  EepromData->PartNumber.TegraEepromPartNumber.Ending     = '0';
  CopyMem (EepromData->SerialNumber, "SN123456789012", sizeof (EepromData->SerialNumber));
  CopyMem (EepromData->EthernetMacAddress, DefaultMac, sizeof (DefaultMac));
  CopyMem (EepromData->CustomerEthernetMacAddress, CustomerMac, sizeof (CustomerMac));
  EepromData->NumEthernetMacs         = 1;
  EepromData->CustomerNumEthernetMacs = 2;

  FinalizeChecksum (EepromData);
}

STATIC
VOID
CopyEepromDataToBootloaderBuffer (
  OUT UINT8    *Destination,
  OUT UINT32   *DestinationSize,
  IN  BOOLEAN  ValidData
  )
{
  T234_EEPROM_DATA  EepromData;

  BuildValidEepromData (&EepromData);
  if (!ValidData) {
    EepromData.Checksum++;
  }

  CopyMem (Destination, &EepromData, sizeof (EepromData));
  *DestinationSize = sizeof (EepromData);
}

STATIC
VOID
BuildPlatformResourceHob (
  IN BOOLEAN  ValidCvmData,
  IN BOOLEAN  ValidCvbData
  )
{
  ZeroMem (&mPlatformResourceInfo, sizeof (mPlatformResourceInfo));
  ZeroMem (&mPlatformResourceEepromData, sizeof (mPlatformResourceEepromData));
  ZeroMem (&mPlatformResourceHob, sizeof (mPlatformResourceHob));

  CopyEepromDataToBootloaderBuffer (
    mPlatformResourceEepromData.CvmEepromData,
    &mPlatformResourceEepromData.CvmEepromDataSize,
    ValidCvmData
    );
  CopyEepromDataToBootloaderBuffer (
    mPlatformResourceEepromData.CvbEepromData,
    &mPlatformResourceEepromData.CvbEepromDataSize,
    ValidCvbData
    );

  mPlatformResourceInfo.EepromData          = &mPlatformResourceEepromData;
  mPlatformResourceHob.Hob.Header.HobType   = EFI_HOB_TYPE_GUID_EXTENSION;
  mPlatformResourceHob.Hob.Header.HobLength =
    sizeof (EFI_HOB_GUID_TYPE) + sizeof (TEGRA_PLATFORM_RESOURCE_INFO);
  mPlatformResourceHob.Hob.Name     = gNVIDIAPlatformResourceDataGuid;
  mPlatformResourceHob.ResourceInfo = mPlatformResourceInfo;
  mReturnPlatformResourceHob        = TRUE;
}

STATIC
VOID
AssertInstalledEepromProtocol (
  IN UINTN     Index,
  IN EFI_GUID  *ExpectedProtocolGuid
  )
{
  assert_true (Index < mInstalledProtocolCount);
  assert_true (CompareGuid (mInstalledProtocolGuid[Index], ExpectedProtocolGuid));
  assert_non_null (mInstalledProtocolInterface[Index]);
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidateEepromDataAcceptsValidT234Data (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  T234_EEPROM_DATA  EepromData;

  //
  // Requirement: EEPROM data validation shall accept supported chip data when
  // version, size, and CRC are valid.
  //
  BuildValidEepromData (&EepromData);

  Status = ValidateEepromData ((UINT8 *)&EepromData, FALSE, FALSE);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidateEepromDataRejectsInvalidVersion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  T234_EEPROM_DATA  EepromData;

  //
  // Requirement: EEPROM data validation shall reject an unexpected EEPROM
  // version unless the caller explicitly disables the version check.
  //
  BuildValidEepromData (&EepromData);
  EepromData.Version++;
  FinalizeChecksum (&EepromData);

  Status = ValidateEepromData ((UINT8 *)&EepromData, FALSE, FALSE);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidateEepromDataAllowsIgnoredVersion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  T234_EEPROM_DATA  EepromData;

  //
  // Requirement: EEPROM data validation shall allow the controller binding
  // path to skip version validation for compatible EEPROM payloads.
  //
  BuildValidEepromData (&EepromData);
  EepromData.Version++;
  FinalizeChecksum (&EepromData);

  Status = ValidateEepromData ((UINT8 *)&EepromData, TRUE, FALSE);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidateEepromDataRejectsShortSize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  T234_EEPROM_DATA  EepromData;

  //
  // Requirement: EEPROM data validation shall reject EEPROM payloads whose
  // reported size cannot cover required board data fields.
  //
  BuildValidEepromData (&EepromData);
  EepromData.Size = 1;
  FinalizeChecksum (&EepromData);

  Status = ValidateEepromData ((UINT8 *)&EepromData, FALSE, FALSE);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidateEepromDataRejectsBadCrc (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  T234_EEPROM_DATA  EepromData;

  //
  // Requirement: EEPROM data validation shall reject CRC mismatches when CRC
  // validation is enabled.
  //
  BuildValidEepromData (&EepromData);
  EepromData.Checksum++;

  Status = ValidateEepromData ((UINT8 *)&EepromData, FALSE, FALSE);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidateEepromDataAllowsIgnoredCrc (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  T234_EEPROM_DATA  EepromData;

  //
  // Requirement: EEPROM data validation shall allow selected controller paths
  // to skip CRC validation while preserving other field checks.
  //
  BuildValidEepromData (&EepromData);
  EepromData.Checksum++;

  Status = ValidateEepromData ((UINT8 *)&EepromData, FALSE, TRUE);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidateEepromDataRejectsUnsupportedChip (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  T234_EEPROM_DATA  EepromData;

  //
  // Requirement: EEPROM data validation shall reject chip IDs without a
  // supported EEPROM layout.
  //
  BuildValidEepromData (&EepromData);
  mChipId = T410_CHIP_ID;

  Status = ValidateEepromData ((UINT8 *)&EepromData, FALSE, FALSE);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_UNSUPPORTED);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPopulateEepromDataUsesDefaultMac (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS               Status;
  T234_EEPROM_DATA         EepromData;
  TEGRA_EEPROM_BOARD_INFO  BoardInfo;

  //
  // Requirement: EEPROM board-info population shall use the default Ethernet
  // MAC fields when customer MAC signatures are absent.
  //
  BuildValidEepromData (&EepromData);
  ZeroMem (&BoardInfo, sizeof (BoardInfo));

  Status = PopulateEepromData ((UINT8 *)&EepromData, &BoardInfo);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_MEM_EQUAL (BoardInfo.ProductId, &EepromData.PartNumber, sizeof (EepromData.PartNumber));
  UT_ASSERT_MEM_EQUAL (BoardInfo.SerialNumber, EepromData.SerialNumber, sizeof (EepromData.SerialNumber));
  UT_ASSERT_MEM_EQUAL (BoardInfo.MacAddr, EepromData.EthernetMacAddress, sizeof (EepromData.EthernetMacAddress));
  UT_ASSERT_EQUAL (BoardInfo.NumMacs, EepromData.NumEthernetMacs);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPopulateEepromDataPrefersCustomerMac (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS               Status;
  T234_EEPROM_DATA         EepromData;
  TEGRA_EEPROM_BOARD_INFO  BoardInfo;

  //
  // Requirement: EEPROM board-info population shall prefer customer Ethernet
  // MAC fields when customer block and type signatures are valid.
  //
  BuildValidEepromData (&EepromData);
  CopyMem (EepromData.CustomerBlockSignature, EEPROM_CUSTOMER_BLOCK_SIGNATURE, sizeof (EepromData.CustomerBlockSignature));
  CopyMem (EepromData.CustomerTypeSignature, EEPROM_CUSTOMER_TYPE_SIGNATURE, sizeof (EepromData.CustomerTypeSignature));
  ZeroMem (&BoardInfo, sizeof (BoardInfo));

  Status = PopulateEepromData ((UINT8 *)&EepromData, &BoardInfo);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_MEM_EQUAL (BoardInfo.MacAddr, EepromData.CustomerEthernetMacAddress, sizeof (EepromData.CustomerEthernetMacAddress));
  UT_ASSERT_EQUAL (BoardInfo.NumMacs, EepromData.CustomerNumEthernetMacs);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSiliconNoHobInstallsDummyAndHealthy (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS               Status;
  TEGRA_EEPROM_BOARD_INFO  *BoardInfo;

  Status = InitializeEepromDxe ((EFI_HANDLE)(UINTN)0x1234, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mInstallMultipleProtocolInterfacesCallCount, 1);
  UT_ASSERT_EQUAL (mInstallDriverModelProtocolsCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);
  AssertInstalledEepromProtocol (0, &gNVIDIACvmEepromProtocolGuid);

  BoardInfo = (TEGRA_EEPROM_BOARD_INFO *)mInstalledProtocolInterface[0];
  UT_ASSERT_EQUAL (AsciiStrCmp (BoardInfo->BoardId, EEPROM_DUMMY_BOARDID), 0);
  UT_ASSERT_EQUAL (AsciiStrCmp (BoardInfo->ProductId, EEPROM_DUMMY_PRODUCTID), 0);
  UT_ASSERT_EQUAL (AsciiStrCmp (BoardInfo->SerialNumber, EEPROM_DUMMY_SERIALNUM), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSiliconValidHobInstallsCvmCvbHealthy (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS               Status;
  TEGRA_EEPROM_BOARD_INFO  *CvmBoardInfo;
  TEGRA_EEPROM_BOARD_INFO  *CvbBoardInfo;
  T234_EEPROM_DATA         *CvmEepromData;
  T234_EEPROM_DATA         *CvbEepromData;

  BuildPlatformResourceHob (TRUE, TRUE);

  Status = InitializeEepromDxe ((EFI_HANDLE)(UINTN)0x1234, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mInstallMultipleProtocolInterfacesCallCount, 2);
  UT_ASSERT_EQUAL (mInstallDriverModelProtocolsCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);
  AssertInstalledEepromProtocol (0, &gNVIDIACvmEepromProtocolGuid);
  AssertInstalledEepromProtocol (1, &gNVIDIACvbEepromProtocolGuid);

  CvmBoardInfo  = (TEGRA_EEPROM_BOARD_INFO *)mInstalledProtocolInterface[0];
  CvbBoardInfo  = (TEGRA_EEPROM_BOARD_INFO *)mInstalledProtocolInterface[1];
  CvmEepromData = (T234_EEPROM_DATA *)mPlatformResourceEepromData.CvmEepromData;
  CvbEepromData = (T234_EEPROM_DATA *)mPlatformResourceEepromData.CvbEepromData;
  UT_ASSERT_MEM_EQUAL (CvmBoardInfo->MacAddr, CvmEepromData->EthernetMacAddress, NET_ETHER_ADDR_LEN);
  UT_ASSERT_MEM_EQUAL (CvbBoardInfo->MacAddr, CvbEepromData->EthernetMacAddress, NET_ETHER_ADDR_LEN);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSiliconInvalidCvbRequiresConfig (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  BuildPlatformResourceHob (TRUE, FALSE);

  Status = InitializeEepromDxe ((EFI_HANDLE)(UINTN)0x1234, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mInstallMultipleProtocolInterfacesCallCount, 1);
  UT_ASSERT_EQUAL (mInstallDriverModelProtocolsCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusConfigurationRequired);
  AssertInstalledEepromProtocol (0, &gNVIDIACvmEepromProtocolGuid);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeNonSiliconNoHobInstallsDummyHealthy (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mPlatformType = TEGRA_PLATFORM_QT;

  Status = InitializeEepromDxe ((EFI_HANDLE)(UINTN)0x1234, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mInstallMultipleProtocolInterfacesCallCount, 1);
  UT_ASSERT_EQUAL (mInstallDriverModelProtocolsCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);
  AssertInstalledEepromProtocol (0, &gNVIDIACvmEepromProtocolGuid);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeProtocolInstallFailureSkipsHealth (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mDriverHealthStatus                      = EfiDriverHealthStatusRebootRequired;
  mInstallMultipleProtocolInterfacesStatus = EFI_ACCESS_DENIED;

  Status = InitializeEepromDxe ((EFI_HANDLE)(UINTN)0x1234, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallMultipleProtocolInterfacesCallCount, 1);
  UT_ASSERT_EQUAL (mInstallDriverModelProtocolsCallCount, 0);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusRebootRequired);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mChipId                                     = T234_CHIP_ID;
  mPlatformType                               = TEGRA_PLATFORM_SILICON;
  mDriverHealthStatus                         = EfiDriverHealthStatusHealthy;
  mInstallMultipleProtocolInterfacesStatus    = EFI_SUCCESS;
  mInstallMultipleProtocolInterfacesCallCount = 0;
  mInstalledProtocolCount                     = 0;
  ZeroMem (mInstalledProtocolGuid, sizeof (mInstalledProtocolGuid));
  ZeroMem (mInstalledProtocolInterface, sizeof (mInstalledProtocolInterface));
  mInstallDriverModelProtocolsStatus    = EFI_SUCCESS;
  mInstallDriverModelProtocolsCallCount = 0;
  ZeroMem (&mBootServices, sizeof (mBootServices));
  mBootServices.InstallMultipleProtocolInterfaces = UnitTestInstallMultipleProtocolInterfaces;
  gBS                                             = &mBootServices;
  mReturnPlatformResourceHob                      = FALSE;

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
             "EepromDxe Data Handling",
             "EepromDxe.Data",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (
    Suite,
    "Accept valid T234 EEPROM data",
    "ValidateEepromDataAcceptsValidT234Data",
    TestValidateEepromDataAcceptsValidT234Data,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid EEPROM versions",
    "ValidateEepromDataRejectsInvalidVersion",
    TestValidateEepromDataRejectsInvalidVersion,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Allow ignored EEPROM versions",
    "ValidateEepromDataAllowsIgnoredVersion",
    TestValidateEepromDataAllowsIgnoredVersion,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject short EEPROM sizes",
    "ValidateEepromDataRejectsShortSize",
    TestValidateEepromDataRejectsShortSize,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject CRC mismatches",
    "ValidateEepromDataRejectsBadCrc",
    TestValidateEepromDataRejectsBadCrc,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Allow ignored CRC mismatches",
    "ValidateEepromDataAllowsIgnoredCrc",
    TestValidateEepromDataAllowsIgnoredCrc,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject unsupported chip IDs",
    "ValidateEepromDataRejectsUnsupportedChip",
    TestValidateEepromDataRejectsUnsupportedChip,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Populate default MAC data",
    "PopulateEepromDataUsesDefaultMac",
    TestPopulateEepromDataUsesDefaultMac,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Prefer customer MAC data",
    "PopulateEepromDataPrefersCustomerMac",
    TestPopulateEepromDataPrefersCustomerMac,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Silicon without EEPROM HOB installs dummy data and stays healthy",
    "InitializeSiliconNoHobInstallsDummyAndHealthy",
    TestInitializeSiliconNoHobInstallsDummyAndHealthy,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Silicon valid EEPROM HOB installs CVM and CVB data",
    "InitializeSiliconValidHobInstallsCvmCvbHealthy",
    TestInitializeSiliconValidHobInstallsCvmCvbHealthy,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Silicon invalid CVB EEPROM marks driver health degraded",
    "InitializeSiliconInvalidCvbRequiresConfig",
    TestInitializeSiliconInvalidCvbRequiresConfig,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Non-silicon dummy EEPROM data remains healthy",
    "InitializeNonSiliconNoHobInstallsDummyHealthy",
    TestInitializeNonSiliconNoHobInstallsDummyHealthy,
    TestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Protocol install failure skips driver health publication",
    "InitializeProtocolInstallFailureSkipsHealth",
    TestInitializeProtocolInstallFailureSkipsHealth,
    TestSetup,
    NULL,
    NULL
    );

  Status = RunAllTestSuites (Framework);

Exit:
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
