/** @file

  Host-based unit tests for PciInfoParser().

  Tests cover the directly reachable branches of the top-level
  PciInfoParser function:

    1. gBS->LocateHandleBuffer fails -> parser goes to CleanupAndReturn
       and returns EFI_NOT_FOUND.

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

#include <Library/NvCmObjectDescUtility.h>
#include <Library/SortLib.h>

#include "../PciInfoParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "PciInfoParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// GUID for the PCI configuration data protocol.
// ---------------------------------------------------------------------------

EFI_GUID  gNVIDIAPciConfigurationDataProtocolGuid = {
  0xa1c086ea, 0x3b51, 0x4575, { 0xb1, 0x78, 0x0e, 0xb9, 0x0f, 0x5c, 0x69, 0xb5 }
};

// ---------------------------------------------------------------------------
// gBS stub with LocateHandleBuffer returning EFI_NOT_FOUND.
// ---------------------------------------------------------------------------

static EFI_STATUS
EFIAPI
StubLocateHandleBuffer (
  IN     EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN     EFI_GUID                *Protocol   OPTIONAL,
  IN     VOID                    *SearchKey  OPTIONAL,
  OUT    UINTN                   *NoHandles,
  OUT    EFI_HANDLE              **Buffer
  )
{
  if (NoHandles != NULL) {
    *NoHandles = 0;
  }

  return EFI_NOT_FOUND;
}

static EFI_STATUS
EFIAPI
StubHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  return EFI_NOT_FOUND;
}

static EFI_BOOT_SERVICES  mBootServices = {
  .LocateHandleBuffer = StubLocateHandleBuffer,
  .HandleProtocol     = StubHandleProtocol,
};

EFI_BOOT_SERVICES  *gBS = &mBootServices;

// ---------------------------------------------------------------------------
// SortLib stub (linker only; never called in tested path).
// ---------------------------------------------------------------------------

VOID
EFIAPI
PerformQuickSort (
  IN OUT VOID            *BufferToSort,
  IN CONST UINTN         Count,
  IN CONST UINTN         ElementSize,
  IN       SORT_COMPARE  CompareFunction
  )
{
}

// ---------------------------------------------------------------------------
// NvCmObjectDescUtility stubs.
// ---------------------------------------------------------------------------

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
NvAddMultipleCmObjGetTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN  CONST CM_OBJ_DESCRIPTOR      *CmObjDesc,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr OPTIONAL,
  OUT       CM_OBJECT_TOKEN        *TokenPtr OPTIONAL
  )
{
  return EFI_SUCCESS;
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

static UINTN  mHandleSentinel = 0xA9B2C7D6;

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestPciInfo_LocateHandleBufferFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  // LocateHandleBuffer returns EFI_NOT_FOUND -> parser goes to
  // CleanupAndReturn and returns EFI_NOT_FOUND.
  UT_ASSERT_STATUS_EQUAL (PciInfoParser (&mHandleSentinel, 0), EFI_NOT_FOUND);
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
             "PciInfoParser",
             "Pci.InfoParser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "LocateHandleBuffer failure returns EFI_NOT_FOUND", "LocateHandleBufferFails", TestPciInfo_LocateHandleBufferFails, NULL, NULL, NULL);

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
