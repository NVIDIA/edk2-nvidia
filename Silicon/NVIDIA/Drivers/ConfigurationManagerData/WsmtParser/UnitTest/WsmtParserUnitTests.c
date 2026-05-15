/** @file

  Host-based unit tests for WsmtParser().

  Tests cover the directly reachable branches of the top-level WsmtParser
  function:

    1. NULL ParserHandle triggers ASSERT.
    2. WSMT table construction succeeds and installs the raw ACPI table.
    3. ACPI table generator registration failure is returned.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/DebugLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/BaseMemoryLib.h>

#include <Library/NvCmObjectDescUtility.h>
#include <IndustryStandard/WindowsSmmSecurityMitigationTable.h>

#include "../WsmtParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "WsmtParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"
#define TEST_OEM_TABLE_ID  SIGNATURE_64 ('T', '4', '1', '0', 'T', 'E', 'S', 'T')
#define TEST_OEM_REVISION  0x12345678
#define TEST_CREATOR_ID    SIGNATURE_32 ('U', 'T', 'S', 'T')
#define TEST_CREATOR_REV   0x20260515

// ---------------------------------------------------------------------------
// Configurable stubs.
// ---------------------------------------------------------------------------

extern VOID    *mTestPcdAcpiDefaultOemId;
extern UINT32  mTestPcdAcpiDefaultCreatorId;
extern UINT32  mTestPcdAcpiDefaultCreatorRevision;
extern UINT64  mTestPcdAcpiDefaultOemTableId;
extern UINT64  mTestPcdAcpiDefaultOemRevision;

static EFI_STATUS                  mAddGeneratorStatus = EFI_SUCCESS;
static UINTN                       mAddGeneratorCount;
static CM_STD_OBJ_ACPI_TABLE_INFO  mLastGenerator;
static CHAR8                       mTestOemId[6]   = { 'N', 'V', 'I', 'D', 'I', 'A' };
static UINTN                       mHandleSentinel = 0xA1C9E53F;

EFI_STATUS
EFIAPI
NvAddAcpiTableGenerator (
  IN  CONST HW_INFO_PARSER_HANDLE       ParserHandle,
  IN        CM_STD_OBJ_ACPI_TABLE_INFO  *NewGenerator
  )
{
  assert_ptr_equal (ParserHandle, &mHandleSentinel);
  assert_non_null (NewGenerator);

  mAddGeneratorCount++;
  CopyMem (&mLastGenerator, NewGenerator, sizeof (mLastGenerator));

  return mAddGeneratorStatus;
}

// ---------------------------------------------------------------------------
// ConfigurationManagerDataRepoLib stub.
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
ConfigManagerDataRepoRegisterParser (
  PARSER_INFO  *Parser,
  CHAR8        *ParserSkipString
  )
{
  return EFI_SUCCESS;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

STATIC
VOID
ResetWsmtTestState (
  VOID
  )
{
  mTestPcdAcpiDefaultOemId           = mTestOemId;
  mTestPcdAcpiDefaultOemTableId      = TEST_OEM_TABLE_ID;
  mTestPcdAcpiDefaultOemRevision     = TEST_OEM_REVISION;
  mTestPcdAcpiDefaultCreatorId       = TEST_CREATOR_ID;
  mTestPcdAcpiDefaultCreatorRevision = TEST_CREATOR_REV;

  mAddGeneratorStatus = EFI_SUCCESS;
  mAddGeneratorCount  = 0;
  ZeroMem (&mLastGenerator, sizeof (mLastGenerator));
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestWsmt_NullHandle (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_EXPECT_ASSERT_FAILURE (WsmtParser (NULL, 0), NULL);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestWsmt_AddsWsmtTable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_ACPI_WSMT_TABLE  *WsmtTable;

  ResetWsmtTestState ();

  UT_ASSERT_STATUS_EQUAL (
    WsmtParser (&mHandleSentinel, 0),
    EFI_SUCCESS
    );

  UT_ASSERT_EQUAL (mAddGeneratorCount, 1);
  UT_ASSERT_EQUAL (
    mLastGenerator.AcpiTableSignature,
    EFI_ACPI_WINDOWS_SMM_SECURITY_MITIGATION_TABLE_SIGNATURE
    );
  UT_ASSERT_EQUAL (mLastGenerator.AcpiTableRevision, EFI_WSMT_TABLE_REVISION);
  UT_ASSERT_EQUAL (mLastGenerator.OemTableId, TEST_OEM_TABLE_ID);
  UT_ASSERT_EQUAL (mLastGenerator.OemRevision, TEST_OEM_REVISION);
  UT_ASSERT_NOT_NULL (mLastGenerator.AcpiTableData);

  WsmtTable = (EFI_ACPI_WSMT_TABLE *)mLastGenerator.AcpiTableData;
  UT_ASSERT_EQUAL (WsmtTable->Header.Length, sizeof (EFI_ACPI_WSMT_TABLE));
  UT_ASSERT_MEM_EQUAL (WsmtTable->Header.OemId, mTestOemId, sizeof (WsmtTable->Header.OemId));
  UT_ASSERT_EQUAL (WsmtTable->Header.OemTableId, TEST_OEM_TABLE_ID);
  UT_ASSERT_EQUAL (WsmtTable->Header.OemRevision, TEST_OEM_REVISION);
  UT_ASSERT_EQUAL (WsmtTable->Header.CreatorId, TEST_CREATOR_ID);
  UT_ASSERT_EQUAL (WsmtTable->Header.CreatorRevision, TEST_CREATOR_REV);
  UT_ASSERT_EQUAL (
    WsmtTable->ProtectionFlags,
    EFI_WSMT_PROTECTION_FLAGS_FIXED_COMM_BUFFERS |
    EFI_WSMT_PROTECTION_FLAGS_COMM_BUFFER_NESTED_PTR_PROTECTION |
    EFI_WSMT_PROTECTION_FLAGS_SYSTEM_RESOURCE_PROTECTION
    );

  FreePool (WsmtTable);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestWsmt_AddGeneratorFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetWsmtTestState ();
  mAddGeneratorStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    WsmtParser (&mHandleSentinel, 0),
    EFI_DEVICE_ERROR
    );

  UT_ASSERT_EQUAL (mAddGeneratorCount, 1);
  FreePool (mLastGenerator.AcpiTableData);
  return UNIT_TEST_PASSED;
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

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
             "WsmtParser",
             "Wsmt.Parser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "NULL handle triggers ASSERT", "NullHandle", TestWsmt_NullHandle, NULL, NULL, NULL);
  AddTestCase (Suite, "WSMT table is registered", "AddsWsmtTable", TestWsmt_AddsWsmtTable, NULL, NULL, NULL);
  AddTestCase (Suite, "ACPI generator failure is returned", "AddGeneratorFails", TestWsmt_AddGeneratorFails, NULL, NULL, NULL);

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
