/** @file

  Host-based unit tests for ApmtParser().

  ApmtParser walks the device tree to build an APMT ACPI table.  In a host
  test environment there is no real DTB, so DeviceTreeGetNextCompatibleNode
  is stubbed to return EFI_NOT_FOUND, causing both enumeration loops to skip.
  The parser then calls NvAddAcpiTableGenerator with the (empty) table; this
  stub's return value drives the two testable branches:

    1. NvAddAcpiTableGenerator succeeds -> EFI_SUCCESS
    2. NvAddAcpiTableGenerator fails    -> error propagated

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
#include <Library/DeviceTreeHelperLib.h>

#include "../ApmtParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "ApmtParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// Configurable return value for the NvAddAcpiTableGenerator stub.
// ---------------------------------------------------------------------------

static EFI_STATUS  mNvAddStatus = EFI_SUCCESS;

EFI_STATUS
EFIAPI
NvAddAcpiTableGenerator (
  IN  CONST HW_INFO_PARSER_HANDLE       ParserHandle,
  IN        CM_STD_OBJ_ACPI_TABLE_INFO  *NewGenerator
  )
{
  return mNvAddStatus;
}

// NvFindCacheIdByPhandle is called only inside the device-iteration loop
// which is never reached when the DTB is empty.  Stub satisfies the linker.
EFI_STATUS
EFIAPI
NvFindCacheIdByPhandle (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        UINT32                 pHandle,
  IN        BOOLEAN                ICache,
  OUT       UINT32                 *CacheId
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
// DeviceTreeHelperLib stubs.
// DeviceTreeGetNextCompatibleNode always returns EFI_NOT_FOUND so both
// enumeration loops in ApmtParser exit immediately without processing nodes.
// The remaining stubs are never reached at runtime but the linker requires
// them because ApmtParser.c references them inside the loop body.
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
DeviceTreeGetNextCompatibleNode (
  IN      CONST CHAR8  **CompatibleInfo,
  IN OUT        INT32  *NodeOffset
  )
{
  return EFI_NOT_FOUND;
}

CONST CHAR8 *
EFIAPI
DeviceTreeGetNodeName (
  IN INT32  NodeOffset
  )
{
  return "stub";
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodeProperty (
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Property,
  OUT CONST VOID   **PropertyData OPTIONAL,
  OUT UINT32       *PropertySize OPTIONAL
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetParentOffset (
  IN  INT32  NodeOffset,
  OUT INT32  *ParentOffset
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodePropertyValue32 (
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Property,
  OUT UINT32       *PropertyValue
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodePropertyValue64 (
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Property,
  OUT UINT64       *PropertyValue
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetRegisters (
  IN        INT32                             NodeOffset,
  OUT       NVIDIA_DEVICE_TREE_REGISTER_DATA  *RegisterArray OPTIONAL,
  IN OUT    UINT32                            *NumberOfRegisters
  )
{
  *NumberOfRegisters = 0;
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetInterrupts (
  IN        INT32                              NodeOffset,
  OUT       NVIDIA_DEVICE_TREE_INTERRUPT_DATA  *InterruptArray OPTIONAL,
  IN OUT    UINT32                             *NumberOfInterrupts
  )
{
  *NumberOfInterrupts = 0;
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodeByPHandle (
  IN  UINT32  NodePHandle,
  OUT INT32   *NodeOffset
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeNodeIsEnabled (
  IN INT32  NodeOffset
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeCheckNodeSingleCompatibility (
  IN      CONST CHAR8  *Compatible,
  IN            INT32  NodeOffset
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodePHandle (
  IN  INT32   NodeOffset,
  OUT UINT32  *NodePHandle
  )
{
  return EFI_NOT_FOUND;
}

// ---------------------------------------------------------------------------
// Dummy parser handle (HW_INFO_PARSER_HANDLE is VOID *).
// ---------------------------------------------------------------------------
static UINTN  mHandleSentinel = 0xDEAD;

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestApmt_Success (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNvAddStatus = EFI_SUCCESS;
  UT_ASSERT_NOT_EFI_ERROR (ApmtParser (&mHandleSentinel, 0));
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestApmt_PropagatesError (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNvAddStatus = EFI_ABORTED;
  UT_ASSERT_STATUS_EQUAL (
    ApmtParser (&mHandleSentinel, 0),
    EFI_ABORTED
    );
  mNvAddStatus = EFI_SUCCESS;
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
             "ApmtParser",
             "Apmt.Parser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Success propagated", "Success", TestApmt_Success, NULL, NULL, NULL);
  AddTestCase (Suite, "Error propagated", "PropagateError", TestApmt_PropagatesError, NULL, NULL, NULL);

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
