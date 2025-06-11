/** @file

  Host-based unit tests for CedtParser().

  Tests cover the reachable branches of the top-level CedtParser function:
    1. NULL ParserHandle -> EFI_INVALID_PARAMETER (NV_ASSERT_RETURN guard).
    2. gBS->LocateHandleBuffer returns EFI_NOT_FOUND ->
         CedtParser returns EFI_NOT_FOUND.
    3. Valid protocol instance with CxlBrgBase == 0 ->
         CreateHostBridgeInfo returns EFI_INVALID_PARAMETER ->
         CedtParser propagates EFI_INVALID_PARAMETER.

  NvAllocateCmTokens, NvExtendCmObj, NvAddMultipleCmObjGetTokens,
  NvAddMultipleCmObjWithTokens, NvAddAcpiTableGenerator, and
  ConfigManagerDataRepoRegisterParser are all defined as inline stubs here
  because their implementations (NvCmObjectDescUtility.c) are not compiled
  into the test binary.

  gBS is provided by UefiBootServicesTableStubLib; LocateHandleBuffer and
  HandleProtocol are set as function pointers in each test.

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

#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>

#include "../CedtParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "CedtParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// Inline stubs for NvCmObjectDescUtility functions and repo helpers.
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
NvAllocateCmTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        UINT32                 Count,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr
  )
{
  *TokenMapPtr = AllocateZeroPool (Count * sizeof (CM_OBJECT_TOKEN));
  return (*TokenMapPtr != NULL) ? EFI_SUCCESS : EFI_OUT_OF_RESOURCES;
}

EFI_STATUS
EFIAPI
NvExtendCmObj (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN  CONST CM_OBJ_DESCRIPTOR      *CmObjDesc,
  IN        CM_OBJECT_TOKEN        Token,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr OPTIONAL
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
NvAddMultipleCmObjGetTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN  CONST CM_OBJ_DESCRIPTOR      *CmObjDesc,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr OPTIONAL,
  OUT       CM_OBJECT_TOKEN        *TokenPtr OPTIONAL
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvAddMultipleCmObjWithTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN  CONST CM_OBJ_DESCRIPTOR      *CmObjDesc,
  IN        CM_OBJECT_TOKEN        *ElementTokenMap,
  IN        CM_OBJECT_TOKEN        Token
  )
{
  return EFI_SUCCESS;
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
// Configurable gBS stub implementations for LocateHandleBuffer and
// HandleProtocol.  Each test sets gBS->LocateHandleBuffer / HandleProtocol
// to the appropriate static function before calling CedtParser.
// ---------------------------------------------------------------------------

// Test 2: LocateHandleBuffer returns EFI_NOT_FOUND.
static EFI_STATUS
EFIAPI
StubLocateHandleBuffer_NotFound (
  IN     EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN     EFI_GUID                *Protocol OPTIONAL,
  IN     VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN                   *BufferSize,
  OUT    EFI_HANDLE              **Buffer
  )
{
  return EFI_NOT_FOUND;
}

// Test 3: LocateHandleBuffer succeeds and returns one fake handle.
static EFI_HANDLE  mFakeHandle = (EFI_HANDLE)(UINTN)0xABCD;

static EFI_STATUS
EFIAPI
StubLocateHandleBuffer_OneHandle (
  IN     EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN     EFI_GUID                *Protocol OPTIONAL,
  IN     VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN                   *BufferSize,
  OUT    EFI_HANDLE              **Buffer
  )
{
  EFI_HANDLE  *HandleBuf;

  HandleBuf = AllocatePool (sizeof (EFI_HANDLE));
  if (HandleBuf == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  HandleBuf[0] = mFakeHandle;
  *Buffer      = HandleBuf;
  *BufferSize  = 1;
  return EFI_SUCCESS;
}

// Test 3: Protocol instance with CxlBrgBase == 0 (triggers EFI_INVALID_PARAMETER
// inside CreateHostBridgeInfo because the base address validation fails).
static NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  mProtocolInvalidBrg = {
  .UID        = 0,
  .CxlBrgBase = 0,        // zero base → CreateHostBridgeInfo returns EFI_INVALID_PARAMETER
};

static EFI_STATUS
EFIAPI
StubHandleProtocol_ZeroBrgBase (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  *Interface = &mProtocolInvalidBrg;
  return EFI_SUCCESS;
}

// ---------------------------------------------------------------------------
// Dummy parser handle (HW_INFO_PARSER_HANDLE is VOID *).
// ---------------------------------------------------------------------------
static UINTN  mHandleSentinel = 0xCAFE;

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestCedt_NullHandle (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_EXPECT_ASSERT_FAILURE (CedtParser (NULL, 0), NULL);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestCedt_LocateFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  gBS->LocateHandleBuffer = StubLocateHandleBuffer_NotFound;

  UT_ASSERT_STATUS_EQUAL (
    CedtParser (&mHandleSentinel, 0),
    EFI_NOT_FOUND
    );

  UefiBootServicesTableDeinit ();
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestCedt_ZeroBrgBaseRejected (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  gBS->LocateHandleBuffer = StubLocateHandleBuffer_OneHandle;
  gBS->HandleProtocol     = StubHandleProtocol_ZeroBrgBase;

  UT_ASSERT_STATUS_EQUAL (
    CedtParser (&mHandleSentinel, 0),
    EFI_INVALID_PARAMETER
    );

  UefiBootServicesTableDeinit ();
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
             "CedtParser",
             "Cedt.Parser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "NULL handle rejected", "NullHandle", TestCedt_NullHandle, NULL, NULL, NULL);
  AddTestCase (Suite, "LocateHandleBuffer failure", "LocateFails", TestCedt_LocateFails, NULL, NULL, NULL);
  AddTestCase (Suite, "Zero CxlBrgBase rejected", "ZeroBrgBase", TestCedt_ZeroBrgBaseRejected, NULL, NULL, NULL);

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
