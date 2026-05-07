/** @file

  Host-based unit tests for ConfigurationManagerDataDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/PcdStubLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/ConfigurationManagerDataLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/TegraPlatformInfoLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "ConfigurationManagerDataDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_OEM_TABLE_ID  SIGNATURE_64 ('T', '4', '1', '0', 'T', 'E', 'S', 'T')

STATIC UINT32                                mChipId;
STATIC EFI_STATUS                            mDtbLoadStatus;
STATIC EFI_STATUS                            mParserInitStatus;
STATIC EFI_STATUS                            mParseStatus;
STATIC EFI_STATUS                            mFindParserStatus;
STATIC EFI_STATUS                            mFindAcpiStatus;
STATIC EFI_STATUS                            mSanityCheckStatus;
STATIC UINTN                                 mDtbLoadCallCount;
STATIC UINTN                                 mParserInitCallCount;
STATIC UINTN                                 mParseCallCount;
STATIC UINTN                                 mFindParserCallCount;
STATIC UINTN                                 mFindAcpiCallCount;
STATIC UINTN                                 mSanityCheckCallCount;
STATIC UINT8                                 mDtb[16];
STATIC UINT8                                 mParserHandleStorage;
STATIC PARSER_INFO                           mParserTable[2];
STATIC CM_STD_OBJ_ACPI_TABLE_INFO            mAcpiTableInfo[2];
STATIC EDKII_PLATFORM_REPOSITORY_INFO        mRepo;
STATIC EDKII_PLATFORM_REPOSITORY_INFO_ENTRY  mParserEntry;
STATIC EDKII_PLATFORM_REPOSITORY_INFO_ENTRY  mAcpiEntry;
STATIC NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL
  mTokenProtocol;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#include "../ConfigurationManagerDataDxe.c"
#pragma GCC diagnostic pop

UINT32
TegraGetChipID (
  VOID
  )
{
  return mChipId;
}

EFI_STATUS
EFIAPI
DtPlatformLoadDtb (
  OUT VOID   **Dtb,
  OUT UINTN  *DtbSize
  )
{
  mDtbLoadCallCount++;
  assert_non_null (Dtb);
  assert_non_null (DtbSize);

  if (EFI_ERROR (mDtbLoadStatus)) {
    return mDtbLoadStatus;
  }

  *Dtb     = mDtb;
  *DtbSize = sizeof (mDtb);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
HwInfoParserInit (
  IN  VOID                   *HwDataSource,
  IN  VOID                   *Context,
  IN  HW_INFO_ADD_OBJECT     HwInfoAdd,
  OUT HW_INFO_PARSER_HANDLE  *ParserHandle
  )
{
  mParserInitCallCount++;
  assert_ptr_equal (HwDataSource, mDtb);
  assert_ptr_equal (Context, &mRepo);
  assert_ptr_equal (HwInfoAdd, NvHwInfoAdd);
  assert_non_null (ParserHandle);

  if (EFI_ERROR (mParserInitStatus)) {
    return mParserInitStatus;
  }

  *ParserHandle = &mParserHandleStorage;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvHwInfoParse (
  IN CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN       INT32                  FdtBranch,
  IN CONST PARSER_INFO            *HwInfoParserTable,
  IN       UINT32                 TableSize
  )
{
  mParseCallCount++;
  assert_ptr_equal (ParserHandle, &mParserHandleStorage);
  assert_int_equal (FdtBranch, -1);
  assert_ptr_equal (HwInfoParserTable, mParserTable);
  assert_int_equal (TableSize, ARRAY_SIZE (mParserTable));

  return mParseStatus;
}

EFI_STATUS
EFIAPI
NvHwInfoAdd (
  IN        HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        VOID                   *Context,
  IN  CONST CM_OBJ_DESCRIPTOR      *CmObjDesc,
  IN  CONST CM_OBJECT_TOKEN        NewToken,
  OUT       CM_OBJECT_TOKEN        *TokenPtr OPTIONAL
  )
{
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
UnitTestFindEntry (
  IN  EDKII_PLATFORM_REPOSITORY_INFO        *This,
  IN  CM_OBJECT_ID                          CmObjectId,
  IN  CM_OBJECT_TOKEN                       Token,
  OUT EDKII_PLATFORM_REPOSITORY_INFO_ENTRY  **Entry
  )
{
  assert_ptr_equal (This, &mRepo);
  assert_int_equal (Token, CM_NULL_TOKEN);
  assert_non_null (Entry);

  if (CmObjectId == CREATE_CM_OEM_OBJECT_ID (EOemObjCmParser)) {
    mFindParserCallCount++;
    if (EFI_ERROR (mFindParserStatus)) {
      return mFindParserStatus;
    }

    *Entry = &mParserEntry;
    return EFI_SUCCESS;
  }

  if (CmObjectId == CREATE_CM_STD_OBJECT_ID (EStdObjAcpiTableList)) {
    mFindAcpiCallCount++;
    if (EFI_ERROR (mFindAcpiStatus)) {
      return mFindAcpiStatus;
    }

    *Entry = &mAcpiEntry;
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSanityCheck (
  IN NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *This,
  IN EDKII_PLATFORM_REPOSITORY_INFO               *Repo
  )
{
  mSanityCheckCallCount++;
  assert_ptr_equal (This, &mTokenProtocol);
  assert_ptr_equal (Repo, &mRepo);

  return mSanityCheckStatus;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mRepo, sizeof (mRepo));
  ZeroMem (&mParserEntry, sizeof (mParserEntry));
  ZeroMem (&mAcpiEntry, sizeof (mAcpiEntry));
  ZeroMem (mParserTable, sizeof (mParserTable));
  ZeroMem (mAcpiTableInfo, sizeof (mAcpiTableInfo));

  mChipId            = T410_CHIP_ID;
  mDtbLoadStatus     = EFI_SUCCESS;
  mParserInitStatus  = EFI_SUCCESS;
  mParseStatus       = EFI_SUCCESS;
  mFindParserStatus  = EFI_SUCCESS;
  mFindAcpiStatus    = EFI_SUCCESS;
  mSanityCheckStatus = EFI_SUCCESS;

  mDtbLoadCallCount     = 0;
  mParserInitCallCount  = 0;
  mParseCallCount       = 0;
  mFindParserCallCount  = 0;
  mFindAcpiCallCount    = 0;
  mSanityCheckCallCount = 0;

  mParserEntry.CmObjectDesc.ObjectId =
    CREATE_CM_OEM_OBJECT_ID (EOemObjCmParser);
  mParserEntry.CmObjectDesc.Size  = sizeof (mParserTable);
  mParserEntry.CmObjectDesc.Data  = mParserTable;
  mParserEntry.CmObjectDesc.Count = ARRAY_SIZE (mParserTable);

  mAcpiTableInfo[0].OemTableId = SIGNATURE_64 ('O', 'L', 'D', '0', '0', '0', '0', '0');
  mAcpiTableInfo[1].OemTableId = SIGNATURE_64 ('O', 'L', 'D', '1', '1', '1', '1', '1');

  mAcpiEntry.CmObjectDesc.ObjectId =
    CREATE_CM_STD_OBJECT_ID (EStdObjAcpiTableList);
  mAcpiEntry.CmObjectDesc.Size  = sizeof (mAcpiTableInfo);
  mAcpiEntry.CmObjectDesc.Data  = mAcpiTableInfo;
  mAcpiEntry.CmObjectDesc.Count = ARRAY_SIZE (mAcpiTableInfo);

  mTokenProtocol.SanityCheck    = UnitTestSanityCheck;
  mRepo.TokenProtocol           = &mTokenProtocol;
  mRepo.FindEntry               = UnitTestFindEntry;
  mNVIDIAPlatformRepositoryInfo = &mRepo;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
InitTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  UefiPcdClear ();
  MockLibPcdGet64 (_PCD_TOKEN_PcdAcpiDefaultOemTableId, TEST_OEM_TABLE_ID);
  ResetTestState ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
CleanTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNVIDIAPlatformRepositoryInfo = NULL;
  UefiPcdClear ();
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRepositoryUpdatesT410OemTableIds (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = InitializePlatformRepository ();

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mDtbLoadCallCount, 1);
  UT_ASSERT_EQUAL (mParserInitCallCount, 1);
  UT_ASSERT_EQUAL (mFindParserCallCount, 1);
  UT_ASSERT_EQUAL (mParseCallCount, 1);
  UT_ASSERT_EQUAL (mFindAcpiCallCount, 1);
  UT_ASSERT_EQUAL (mAcpiTableInfo[0].OemTableId, TEST_OEM_TABLE_ID);
  UT_ASSERT_EQUAL (mAcpiTableInfo[1].OemTableId, TEST_OEM_TABLE_ID);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRepositorySkipsClientOemTableIds (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT64      FirstOemTableId;
  UINT64      SecondOemTableId;

  FirstOemTableId  = mAcpiTableInfo[0].OemTableId;
  SecondOemTableId = mAcpiTableInfo[1].OemTableId;
  mChipId          = T234_CHIP_ID;

  Status = InitializePlatformRepository ();

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mFindParserCallCount, 1);
  UT_ASSERT_EQUAL (mFindAcpiCallCount, 0);
  UT_ASSERT_EQUAL (mAcpiTableInfo[0].OemTableId, FirstOemTableId);
  UT_ASSERT_EQUAL (mAcpiTableInfo[1].OemTableId, SecondOemTableId);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRepositoryReturnsDtbLoadFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mDtbLoadStatus = EFI_NOT_FOUND;

  Status = InitializePlatformRepository ();

  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mDtbLoadCallCount, 1);
  UT_ASSERT_EQUAL (mParserInitCallCount, 0);
  UT_ASSERT_EQUAL (mFindParserCallCount, 0);
  UT_ASSERT_EQUAL (mParseCallCount, 0);
  UT_ASSERT_EQUAL (mFindAcpiCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRepositoryReturnsParserInitFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mParserInitStatus = EFI_DEVICE_ERROR;

  Status = InitializePlatformRepository ();

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mDtbLoadCallCount, 1);
  UT_ASSERT_EQUAL (mParserInitCallCount, 1);
  UT_ASSERT_EQUAL (mFindParserCallCount, 0);
  UT_ASSERT_EQUAL (mParseCallCount, 0);
  UT_ASSERT_EQUAL (mFindAcpiCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRepositoryContinuesAfterParseFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mParseStatus = EFI_ABORTED;

  Status = InitializePlatformRepository ();

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mParseCallCount, 1);
  UT_ASSERT_EQUAL (mFindAcpiCallCount, 1);
  UT_ASSERT_EQUAL (mAcpiTableInfo[0].OemTableId, TEST_OEM_TABLE_ID);
  UT_ASSERT_EQUAL (mAcpiTableInfo[1].OemTableId, TEST_OEM_TABLE_ID);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRepositoryReturnsParserFindFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mFindParserStatus = EFI_NOT_FOUND;

  Status = InitializePlatformRepository ();

  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mFindParserCallCount, 1);
  UT_ASSERT_EQUAL (mParseCallCount, 0);
  UT_ASSERT_EQUAL (mFindAcpiCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRepositoryReturnsAcpiFindFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mFindAcpiStatus = EFI_NOT_FOUND;

  Status = InitializePlatformRepository ();

  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mFindParserCallCount, 1);
  UT_ASSERT_EQUAL (mParseCallCount, 1);
  UT_ASSERT_EQUAL (mFindAcpiCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointInstallsRepository (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  ImageHandle;
  EFI_STATUS  Status;
  VOID        *InstalledRepo;

  ImageHandle   = NULL;
  InstalledRepo = NULL;

  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAConfigurationManagerDataProtocolGuid,
    &InstalledRepo,
    NULL
    );

  Status = ConfigurationManagerDataDxeInitialize (ImageHandle, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mSanityCheckCallCount, 1);
  UT_ASSERT_EQUAL (InstalledRepo, &mRepo);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointContinuesAfterRepositoryFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  VOID        *InstalledRepo;

  InstalledRepo  = NULL;
  mDtbLoadStatus = EFI_NOT_FOUND;

  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAConfigurationManagerDataProtocolGuid,
    &InstalledRepo,
    NULL
    );

  Status = ConfigurationManagerDataDxeInitialize (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mSanityCheckCallCount, 1);
  UT_ASSERT_EQUAL (InstalledRepo, &mRepo);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsSanityFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mSanityCheckStatus = EFI_SECURITY_VIOLATION;

  Status = ConfigurationManagerDataDxeInitialize (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SECURITY_VIOLATION);
  UT_ASSERT_EQUAL (mSanityCheckCallCount, 1);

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
  VOID        *InstalledRepo;

  InstalledRepo = NULL;

  MockInstallMultipleProtocolInterfaces (
    EFI_OUT_OF_RESOURCES,
    &gNVIDIAConfigurationManagerDataProtocolGuid,
    &InstalledRepo,
    NULL
    );

  Status = ConfigurationManagerDataDxeInitialize (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mSanityCheckCallCount, 1);
  UT_ASSERT_EQUAL (InstalledRepo, NULL);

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
             "ConfigurationManagerDataDxe",
             "ConfigurationManagerDataDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (
    Suite,
    "T410 repository initialization updates OEM table IDs",
    "T410OemTableIds",
    TestInitializeRepositoryUpdatesT410OemTableIds,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Client chip IDs leave OEM table IDs unchanged",
    "ClientOemTableIds",
    TestInitializeRepositorySkipsClientOemTableIds,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Repository initialization returns DTB load failure",
    "DtbLoadFailure",
    TestInitializeRepositoryReturnsDtbLoadFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Repository initialization returns parser init failure",
    "ParserInitFailure",
    TestInitializeRepositoryReturnsParserInitFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Repository initialization continues after parse failure",
    "ParseFailureContinues",
    TestInitializeRepositoryContinuesAfterParseFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Repository initialization returns parser entry lookup failure",
    "ParserEntryFailure",
    TestInitializeRepositoryReturnsParserFindFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Repository initialization returns ACPI entry lookup failure",
    "AcpiEntryFailure",
    TestInitializeRepositoryReturnsAcpiFindFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point installs repository protocol",
    "EntryInstallsRepo",
    TestEntryPointInstallsRepository,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point continues after repository init failure",
    "EntryContinuesAfterRepoFailure",
    TestEntryPointContinuesAfterRepositoryFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point returns sanity check failure",
    "EntrySanityFailure",
    TestEntryPointReturnsSanityFailure,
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
