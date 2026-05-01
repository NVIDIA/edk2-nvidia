/** @file

  Host-based unit tests for RegisterGicParsers().

  Tests cover the directly reachable branches of the CONSTRUCTOR function
  RegisterGicParsers, which calls four RegisterXxxParser helpers in
  sequence and returns the last status:

    1. ConfigManagerDataRepoRegisterParser succeeds for every parser ->
       RegisterGicParsers returns EFI_SUCCESS.
    2. ConfigManagerDataRepoRegisterParser fails for every parser ->
       RegisterGicParsers returns EFI_DEVICE_ERROR (last status).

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

#include <Library/DeviceTreeHelperLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/MpCoreInfoLib.h>

#include "../GicParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "GicParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// Configurable stubs.
// ---------------------------------------------------------------------------

static EFI_STATUS  mRegisterStatus = EFI_SUCCESS;

// ---------------------------------------------------------------------------
// PlatformResourceLib / DeviceTreeHelperLib stubs (linker only; never called).
// ---------------------------------------------------------------------------

BOOLEAN
EFIAPI
GetGicInfo (
  OUT TEGRA_GIC_INFO  *GicInfo
  )
{
  return FALSE;
}

EFI_STATUS
EFIAPI
GetMatchingEnabledDeviceTreeNodes (
  IN      CONST CHAR8   *CompatibleString,
  OUT           UINT32  *NodeHandleArray OPTIONAL,
  IN OUT        UINT32  *NumberOfNodes
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
GetDeviceTreeRegisters (
  IN      UINT32                            Handle,
  OUT     NVIDIA_DEVICE_TREE_REGISTER_DATA  *RegisterArray OPTIONAL,
  IN OUT  UINT32                            *NumberOfRegisters
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
GetDeviceTreeNode (
  IN  UINT32  Handle,
  OUT VOID    **DeviceTreeBase,
  OUT INT32   *NodeOffset
  )
{
  return EFI_NOT_FOUND;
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
// MpCoreInfoLib stubs (linker only; never called).
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
MpCoreInfoGetPlatformInfo (
  OUT UINT32  *NumEnabledCores OPTIONAL,
  OUT UINT32  *MaxSocket       OPTIONAL,
  OUT UINT32  *MaxCluster      OPTIONAL,
  OUT UINT32  *MaxCore         OPTIONAL,
  OUT UINT32  *MaxThread       OPTIONAL
  )
{
  return EFI_DEVICE_ERROR;
}

EFI_STATUS
EFIAPI
MpCoreInfoGetSocketInfo (
  IN  UINT32  Socket,
  OUT UINT32  *NumEnabledCores OPTIONAL,
  OUT UINT32  *MaxCluster      OPTIONAL,
  OUT UINT32  *MaxCore         OPTIONAL,
  OUT UINT32  *MaxThread       OPTIONAL,
  OUT UINT64  *FirstCoreId     OPTIONAL
  )
{
  return EFI_NOT_FOUND;
}

// ---------------------------------------------------------------------------
// NvCmObjectDescUtility stubs (linker only; never called).
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
NvAddSingleCmObj (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        CM_OBJECT_ID           ObjectId,
  IN        VOID                   *Data,
  IN        UINT32                 Size,
  OUT       CM_OBJECT_TOKEN        *Token OPTIONAL
  )
{
  return EFI_UNSUPPORTED;
}

EFI_STATUS
EFIAPI
NvAddMultipleCmObjGetTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN  CONST CM_OBJ_DESCRIPTOR      *CmObjDesc,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr OPTIONAL,
  OUT       CM_OBJECT_TOKEN        *TokenPtr     OPTIONAL
  )
{
  return EFI_UNSUPPORTED;
}

// ---------------------------------------------------------------------------
// IoLib stub (linker only; never called).
// ---------------------------------------------------------------------------

UINT64
EFIAPI
MmioRead64 (
  IN UINTN  Address
  )
{
  return 0;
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
  return mRegisterStatus;
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestGic_RegisterSucceeds (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mRegisterStatus = EFI_SUCCESS;
  UT_ASSERT_STATUS_EQUAL (
    RegisterGicParsers (NULL, NULL),
    EFI_SUCCESS
    );
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestGic_RegisterFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mRegisterStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    RegisterGicParsers (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  mRegisterStatus = EFI_SUCCESS;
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
             "GicParser",
             "Gic.Parser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "All parsers registered successfully", "RegisterSucceeds", TestGic_RegisterSucceeds, NULL, NULL, NULL);
  AddTestCase (Suite, "Registration failure propagated", "RegisterFails", TestGic_RegisterFails, NULL, NULL, NULL);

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
