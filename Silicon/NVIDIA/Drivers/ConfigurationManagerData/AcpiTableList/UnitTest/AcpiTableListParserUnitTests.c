/** @file

  Host-based unit tests for AcpiTableListParser().

  Tests cover the directly reachable branches of the top-level
  AcpiTableListParser function:

    1. NULL ParserHandle triggers ASSERT.
    2. NvGetCmPatchProtocol fails -> parser goes to CleanupAndReturn and
       returns the error.
    3. Unknown ChipID (not T234/T264/TH500/T410) -> parser returns
       EFI_NOT_FOUND via the default switch case.

  All external library functions are stubbed inline.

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

#include <Library/MpCoreInfoLib.h>
#include <Library/NvCmObjectDescUtility.h>
#include <Library/TegraPlatformInfoLib.h>

#include "../AcpiTableListParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "AcpiTableListParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// Configurable stubs.
// ---------------------------------------------------------------------------

static EFI_STATUS  mPatchProtocolStatus = EFI_NOT_FOUND;
static UINT32      mChipID              = 0xFFFF;

// ---------------------------------------------------------------------------
// TegraPlatformInfoLib stubs (NOT EFIAPI).
// ---------------------------------------------------------------------------

UINT32
TegraGetChipID (
  VOID
  )
{
  return mChipID;
}

// ---------------------------------------------------------------------------
// NvCmObjectDescUtility stubs.
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
NvGetCmPatchProtocol (
  IN  CONST HW_INFO_PARSER_HANDLE      ParserHandle,
  OUT       NVIDIA_AML_PATCH_PROTOCOL  **ProtocolPtr
  )
{
  if (!EFI_ERROR (mPatchProtocolStatus) && (ProtocolPtr != NULL)) {
    *ProtocolPtr = NULL;
  }

  return mPatchProtocolStatus;
}

EFI_STATUS
EFIAPI
NvAddAcpiTableGenerator (
  IN  CONST HW_INFO_PARSER_HANDLE       ParserHandle,
  IN        CM_STD_OBJ_ACPI_TABLE_INFO  *NewGenerator
  )
{
  return EFI_SUCCESS;
}

// ---------------------------------------------------------------------------
// MpCoreInfoLib stubs (linker only; never called in tested paths).
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
MpCoreInfoGetPlatformInfo (
  OUT UINT32  *NumEnabledCores    OPTIONAL,
  OUT UINT32  *MaxSocket          OPTIONAL,
  OUT UINT32  *MaxCluster         OPTIONAL,
  OUT UINT32  *MaxCore            OPTIONAL,
  OUT UINT32  *MaxThread          OPTIONAL
  )
{
  return EFI_DEVICE_ERROR;
}

EFI_STATUS
EFIAPI
MpCoreInfoGetSocketInfo (
  IN  UINT32  Socket,
  OUT UINT32  *NumEnabledCores    OPTIONAL,
  OUT UINT32  *MaxCluster         OPTIONAL,
  OUT UINT32  *MaxCore            OPTIONAL,
  OUT UINT32  *MaxThread          OPTIONAL,
  OUT UINT64  *FirstCoreId        OPTIONAL
  )
{
  return EFI_NOT_FOUND;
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
// Dummy parser handle (HW_INFO_PARSER_HANDLE is VOID *).
// ---------------------------------------------------------------------------

static UINTN  mHandleSentinel = 0xB0C3D8E7;

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestAcpiTableList_NullHandle (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_EXPECT_ASSERT_FAILURE (AcpiTableListParser (NULL, 0), NULL);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestAcpiTableList_PatchProtocolFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPatchProtocolStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    AcpiTableListParser (&mHandleSentinel, 0),
    EFI_NOT_FOUND
    );
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestAcpiTableList_UnknownChipId (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  // NvGetCmPatchProtocol succeeds; unknown chip ID triggers default case.
  mPatchProtocolStatus = EFI_SUCCESS;
  mChipID              = 0xFFFF;
  UT_ASSERT_STATUS_EQUAL (
    AcpiTableListParser (&mHandleSentinel, 0),
    EFI_NOT_FOUND
    );
  mPatchProtocolStatus = EFI_NOT_FOUND;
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
             "AcpiTableListParser",
             "AcpiTableList.Parser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "NULL handle triggers ASSERT", "NullHandle", TestAcpiTableList_NullHandle, NULL, NULL, NULL);
  AddTestCase (Suite, "NvGetCmPatchProtocol failure propagated", "PatchProtocolFails", TestAcpiTableList_PatchProtocolFails, NULL, NULL, NULL);
  AddTestCase (Suite, "Unknown chip ID returns EFI_NOT_FOUND", "UnknownChipId", TestAcpiTableList_UnknownChipId, NULL, NULL, NULL);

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
