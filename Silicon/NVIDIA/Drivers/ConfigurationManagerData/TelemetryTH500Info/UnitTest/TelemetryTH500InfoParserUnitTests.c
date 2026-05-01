/** @file

  Host-based unit tests for TelemetryTH500InfoParser().

  Tests cover the directly reachable branches of the top-level
  TelemetryTH500InfoParser function:

    1. NULL ParserHandle triggers ASSERT.
    2. NvGetCmPatchProtocol fails -> parser returns EFI_NOT_FOUND.
    3. NvGetCmPatchProtocol succeeds; DeviceTreeGetNextCompatibleNode
       returns EFI_NOT_FOUND -> Status set to EFI_SUCCESS, goto ErrorExit
       -> parser returns EFI_SUCCESS.

  All external library functions are stubbed inline.  gBS is defined as
  NULL because the BPMP LocateProtocol call is never reached in these
  test paths.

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

#include "../TelemetryTH500InfoParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "TelemetryTH500InfoParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// Global stubs for symbols that TelemetryTH500InfoParser.c references
// externally.
// ---------------------------------------------------------------------------

// UefiBootServicesTableLib: gBS is never dereferenced in our test paths.
EFI_BOOT_SERVICES  *gBS = NULL;

// GUID stubs (symbols referenced by compiled-in code paths).
EFI_GUID  gEfiNVIDIAGpuDSDAMLGenerationProtocolGuid = {
  0x0078c06c, 0xe263, 0x4639,
  { 0xb8,     0xa6,   0x79,  0x7e,0xe9, 0x16, 0x07, 0x72 }
};

EFI_GUID  gNVIDIABpmpIpcProtocolGuid = {
  0x3c671b30, 0x9f8c, 0x46b1,
  { 0xa7,     0x90,   0x8d,  0xb9,0x3c, 0xe3, 0xc6, 0xaa }
};

EFI_GUID  gNVIDIAPlatformResourceDataGuid = {
  0x782B95B2, 0x71BF, 0x4955,
  { 0x92,     0x72,   0x6C,  0x3F,0x76, 0x87, 0x7A, 0xEF }
};

// ---------------------------------------------------------------------------
// Configurable stubs.
// ---------------------------------------------------------------------------

static EFI_STATUS  mPatchProtoStatus = EFI_NOT_FOUND;
static EFI_STATUS  mDtNodeStatus     = EFI_NOT_FOUND;

// Dummy patch protocol instance (function pointers are NULL; never called
// in the test paths exercised here).
static NVIDIA_AML_PATCH_PROTOCOL  mDummyPatchProto;

EFI_STATUS
EFIAPI
NvGetCmPatchProtocol (
  IN  CONST HW_INFO_PARSER_HANDLE      ParserHandle,
  OUT       NVIDIA_AML_PATCH_PROTOCOL  **ProtocolPtr
  )
{
  if (EFI_ERROR (mPatchProtoStatus)) {
    return mPatchProtoStatus;
  }

  *ProtocolPtr = &mDummyPatchProto;
  return EFI_SUCCESS;
}

// ---------------------------------------------------------------------------
// DeviceTreeHelperLib stubs.
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
DeviceTreeGetNextCompatibleNode (
  IN      CONST CHAR8  **CompatibleInfo,
  IN OUT        INT32  *NodeOffset
  )
{
  return mDtNodeStatus;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodePropertyValue32 (
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *PropertyName,
  OUT UINT32       *PropertyValue
  )
{
  return EFI_NOT_FOUND;
}

// ---------------------------------------------------------------------------
// FloorSweepingLib stub.
// ---------------------------------------------------------------------------

BOOLEAN
EFIAPI
IsSocketEnabled (
  IN UINT32  SocketIndex
  )
{
  return FALSE;
}

// ---------------------------------------------------------------------------
// HobLib stub.
// ---------------------------------------------------------------------------

VOID *
EFIAPI
GetFirstGuidHob (
  IN CONST EFI_GUID  *Guid
  )
{
  return NULL;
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
static UINTN  mHandleSentinel = 0xC2F14A83;

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestTelemetry_NullHandle (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_EXPECT_ASSERT_FAILURE (TelemetryTH500InfoParser (NULL, 0), NULL);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestTelemetry_PatchProtoFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPatchProtoStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    TelemetryTH500InfoParser (&mHandleSentinel, 0),
    EFI_NOT_FOUND
    );
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestTelemetry_NoDtNodes (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPatchProtoStatus = EFI_SUCCESS;
  mDtNodeStatus     = EFI_NOT_FOUND;
  UT_ASSERT_NOT_EFI_ERROR (TelemetryTH500InfoParser (&mHandleSentinel, 0));
  mPatchProtoStatus = EFI_NOT_FOUND;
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
             "TelemetryTH500InfoParser",
             "Telemetry.TH500.InfoParser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "NULL handle triggers ASSERT", "NullHandle", TestTelemetry_NullHandle, NULL, NULL, NULL);
  AddTestCase (Suite, "Patch protocol failure propagated", "PatchProtoFail", TestTelemetry_PatchProtoFails, NULL, NULL, NULL);
  AddTestCase (Suite, "No DT nodes returns success", "NoDtNodes", TestTelemetry_NoDtNodes, NULL, NULL, NULL);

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
