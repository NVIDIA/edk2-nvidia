/** @file

  Host-based unit tests for ConfigurationManagerDxe.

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
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "ConfigurationManagerDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#include "../ConfigurationManagerDxe.c"

EFI_STATUS
EFIAPI
NVIDIAPlatformGetObject (
  IN  CONST EDKII_CONFIGURATION_MANAGER_PROTOCOL  *CONST  This,
  IN  CONST CM_OBJECT_ID                                  CmObjectId,
  IN  CONST CM_OBJECT_TOKEN                               Token OPTIONAL,
  IN  OUT   CM_OBJ_DESCRIPTOR                     *CONST  CmObject
  )
{
  return EFI_NOT_FOUND;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
InitTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
CleanTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetObjectUnsupported (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = NVIDIAPlatformSetObject (NULL, 0, CM_NULL_TOKEN, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_UNSUPPORTED);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointInstallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE                            ImageHandle;
  EFI_STATUS                            Status;
  VOID                                  *InstalledProtocol;
  EDKII_CONFIGURATION_MANAGER_PROTOCOL  *Protocol;
  UINT8                                 RepoInfo;

  ImageHandle       = NULL;
  InstalledProtocol = NULL;
  Protocol          = NULL;

  MockUefiLocateProtocol (
    &gNVIDIAConfigurationManagerDataProtocolGuid,
    &RepoInfo,
    EFI_SUCCESS
    );
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gEdkiiConfigurationManagerProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  Status = ConfigurationManagerDxeInitialize (ImageHandle, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (InstalledProtocol);

  Protocol = (EDKII_CONFIGURATION_MANAGER_PROTOCOL *)InstalledProtocol;
  UT_ASSERT_EQUAL (Protocol->PlatRepoInfo, &RepoInfo);
  UT_ASSERT_EQUAL (Protocol->SetObject, NVIDIAPlatformSetObject);
  UT_ASSERT_EQUAL (Protocol->GetObject, NVIDIAPlatformGetObject);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsLocateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  MockUefiLocateProtocol (
    &gNVIDIAConfigurationManagerDataProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );

  Status = ConfigurationManagerDxeInitialize (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       RepoInfo;
  VOID        *InstalledProtocol;

  InstalledProtocol = NULL;

  MockUefiLocateProtocol (
    &gNVIDIAConfigurationManagerDataProtocolGuid,
    &RepoInfo,
    EFI_SUCCESS
    );
  MockInstallMultipleProtocolInterfaces (
    EFI_DEVICE_ERROR,
    &gEdkiiConfigurationManagerProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  Status = ConfigurationManagerDxeInitialize (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (InstalledProtocol, NULL);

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
             "ConfigurationManagerDxe",
             "ConfigurationManagerDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (
    Suite,
    "SetObject returns unsupported",
    "SetObjectUnsupported",
    TestSetObjectUnsupported,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point installs protocol",
    "EntryInstallsProtocol",
    TestEntryPointInstallsProtocol,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point returns locate failure",
    "EntryLocateFailure",
    TestEntryPointReturnsLocateFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point returns install failure",
    "EntryInstallFailure",
    TestEntryPointReturnsInstallFailure,
    InitTest,
    CleanTest,
    NULL
    );

  Status = RunAllTestSuites (Framework);

Exit:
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
