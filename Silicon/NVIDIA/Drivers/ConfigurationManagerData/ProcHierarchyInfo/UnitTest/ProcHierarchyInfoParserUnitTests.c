/** @file

  Host-based unit tests for ProcHierarchyInfoParser().

  Tests cover the directly reachable branches of the top-level
  ProcHierarchyInfoParser function:

    1. NULL ParserHandle triggers ASSERT (via NV_ASSERT_RETURN).
    2. MpCoreInfoGetPlatformInfo fails -> parser returns the error.

  All external library functions are stubbed inline.  gBS is defined as
  NULL because protocol lookups are never reached in these paths.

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

#include "../ProcHierarchyInfoParser.h"
#include "../../Gic/GicParser.h"
#include "../../CacheInfo/CacheInfoParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "ProcHierarchyInfoParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// Global stubs required by the parser translation unit.
// ---------------------------------------------------------------------------

EFI_BOOT_SERVICES  *gBS = NULL;

EFI_GUID  gNVIDIATegraCpuFrequencyProtocolGuid = {
  0xa20bb97e, 0x4de7, 0x426e, { 0xac, 0xd6, 0x3a, 0x5e, 0xaa, 0x6a, 0xd6, 0xc5 }
};

// ---------------------------------------------------------------------------
// MpCoreInfoLib stubs.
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

EFI_STATUS
EFIAPI
MpCoreInfoGetProcessorIdFromLocation (
  IN  UINT32  Socket,
  IN  UINT32  Cluster,
  IN  UINT32  Core,
  IN  UINT32  Thread,
  OUT UINT64  *ProcessorId
  )
{
  return EFI_NOT_FOUND;
}

UINT32
EFIAPI
MpCoreInfoGetFirstEnabledSocket (
  VOID
  )
{
  return MAX_UINT32;
}

EFI_STATUS
EFIAPI
MpCoreInfoGetNextEnabledSocket (
  IN OUT UINT32  *SocketId
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
MpCoreInfoGetSocketClusterInfo (
  IN  UINT32  Socket,
  IN  UINT32  Cluster,
  OUT UINT32  *NumEnabledCores    OPTIONAL,
  OUT UINT32  *MaxCore            OPTIONAL,
  OUT UINT32  *MaxThread          OPTIONAL,
  OUT UINT64  *FirstCoreId        OPTIONAL
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
MpCoreInfoGetProcessorIdFromIndex (
  IN  UINT32  Index,
  OUT UINT64  *ProcessorId
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
MpCoreInfoGetProcessorLocation (
  IN  UINT64  ProcessorId,
  OUT UINT32  *Socket   OPTIONAL,
  OUT UINT32  *Cluster  OPTIONAL,
  OUT UINT32  *Core     OPTIONAL,
  OUT UINT32  *Thread   OPTIONAL
  )
{
  return EFI_NOT_FOUND;
}

// ---------------------------------------------------------------------------
// Sub-parser stubs (LpiParser, CacheInfoParser, GicCParser).
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
LpiParser (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        INT32                  FdtBranch,
  OUT CM_OBJECT_TOKEN              *Token OPTIONAL
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
CacheInfoParser (
  IN  CONST HW_INFO_PARSER_HANDLE        ParserHandle,
  IN        INT32                        FdtBranch,
  OUT       CACHE_HIERARCHY_INFO_SOCKET  **HierarchyInfo
  )
{
  if (HierarchyInfo != NULL) {
    *HierarchyInfo = NULL;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
GicCParser (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        INT32                  FdtBranch,
  OUT CM_OBJECT_TOKEN              **TokenMapPtr OPTIONAL
  )
{
  if (TokenMapPtr != NULL) {
    *TokenMapPtr = NULL;
  }

  return EFI_SUCCESS;
}

// ---------------------------------------------------------------------------
// CacheInfoParser helper stubs (AllocateCacheHierarchyInfo, FreeCacheHierarchyInfo).
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
AllocateCacheHierarchyInfo (
  CACHE_HIERARCHY_INFO_SOCKET  **HierarchyInfoPtr
  )
{
  if (HierarchyInfoPtr != NULL) {
    *HierarchyInfoPtr = NULL;
  }

  return EFI_SUCCESS;
}

VOID
FreeCacheHierarchyInfo (
  CACHE_HIERARCHY_INFO_SOCKET  *Socket
  )
{
}

// ---------------------------------------------------------------------------
// NvCmObjectDescUtility stubs.
// ---------------------------------------------------------------------------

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
  IN        CM_OBJECT_TOKEN        *TokenMap,
  IN        CM_OBJECT_TOKEN        Token
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvAllocateCmTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        UINT32                 Count,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr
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

static UINTN  mHandleSentinel = 0xD6E9F4A3;

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestProcHierarchy_NullHandle (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_EXPECT_ASSERT_FAILURE (ProcHierarchyInfoParser (NULL, 0), NULL);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestProcHierarchy_MpCoreInfoFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  // MpCoreInfoGetPlatformInfo returns EFI_DEVICE_ERROR -> parser propagates error.
  UT_ASSERT_STATUS_EQUAL (ProcHierarchyInfoParser (&mHandleSentinel, 0), EFI_DEVICE_ERROR);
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
             "ProcHierarchyInfoParser",
             "ProcHierarchy.InfoParser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "NULL handle triggers ASSERT", "NullHandle", TestProcHierarchy_NullHandle, NULL, NULL, NULL);
  AddTestCase (Suite, "MpCoreInfoGetPlatformInfo failure propagated", "MpCoreInfoFails", TestProcHierarchy_MpCoreInfoFails, NULL, NULL, NULL);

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
