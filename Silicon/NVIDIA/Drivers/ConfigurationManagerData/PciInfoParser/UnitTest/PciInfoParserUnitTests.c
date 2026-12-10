/** @file

  Host-based unit tests for PciInfoParser().

  Tests cover the directly reachable branches of the top-level
  PciInfoParser function:

    1. gBS->LocateHandleBuffer fails -> parser goes to CleanupAndReturn
       and returns EFI_NOT_FOUND.
    2. gBS->HandleProtocol fails -> parser frees buffers and propagates error.
    3. NvAddMultipleCmObjGetTokens fails -> parser propagates error without
       registering ACPI table generators.
    4. Multiple PCI segments are sorted by PciSegmentGroupNumber and both
       MCFG and PCIe SSDT ACPI table generators are registered.
    5. NvAddAcpiTableGenerator fails -> parser propagates error.

  All external library functions are stubbed inline or via HostBasedTestStubLib.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/DebugLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/BaseMemoryLib.h>

#include <Library/NvCmObjectDescUtility.h>
#include <Library/SortLib.h>
#include <IndustryStandard/MemoryMappedConfigurationSpaceAccessTable.h>

#include "../PciInfoParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "PciInfoParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_MAX_HANDLES  4

// ---------------------------------------------------------------------------
// GUID for the PCI configuration data protocol.
// ---------------------------------------------------------------------------

EFI_GUID  gNVIDIAPciConfigurationDataProtocolGuid = {
  0xa1c086ea, 0x3b51, 0x4575, { 0xb1, 0x78, 0x0e, 0xb9, 0x0f, 0x5c, 0x69, 0xb5 }
};

// ---------------------------------------------------------------------------
// Configurable gBS and ConfigurationManagerData stubs.
// ---------------------------------------------------------------------------

static EFI_STATUS                            mLocateHandleBufferStatus = EFI_NOT_FOUND;
static UINTN                                 mNumberOfHandles          = 0;
static EFI_STATUS                            mHandleProtocolStatus     = EFI_SUCCESS;
static CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO  mMockConfigSpaces[TEST_MAX_HANDLES];
static EFI_STATUS                            mAddCmObjStatus = EFI_SUCCESS;
static UINT32                                mRecordedObjCount = 0;
static CM_OBJECT_ID                          mRecordedObjId    = 0;
static CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO  mRecordedConfigSpaces[TEST_MAX_HANDLES];
static EFI_STATUS                            mAddAcpiTableStatus[2]  = { EFI_SUCCESS, EFI_SUCCESS };
static UINTN                                 mAddAcpiTableCallCount  = 0;
static CM_STD_OBJ_ACPI_TABLE_INFO            mRecordedAcpiTables[2];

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
  UINTN       Index;
  EFI_HANDLE  *Handles;

  if (EFI_ERROR (mLocateHandleBufferStatus)) {
    if (NoHandles != NULL) {
      *NoHandles = 0;
    }

    return mLocateHandleBufferStatus;
  }

  Handles = AllocateZeroPool (mNumberOfHandles * sizeof (EFI_HANDLE));
  if (Handles == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  for (Index = 0; Index < mNumberOfHandles; Index++) {
    Handles[Index] = (EFI_HANDLE)(UINTN)(Index + 1);
  }

  *NoHandles = mNumberOfHandles;
  *Buffer    = Handles;
  return EFI_SUCCESS;
}

static EFI_STATUS
EFIAPI
StubHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  UINTN  Index;

  if (EFI_ERROR (mHandleProtocolStatus)) {
    return mHandleProtocolStatus;
  }

  Index = (UINTN)Handle - 1;
  if (Index >= mNumberOfHandles) {
    return EFI_NOT_FOUND;
  }

  *Interface = &mMockConfigSpaces[Index];
  return EFI_SUCCESS;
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
  UINTN  CallIndex;

  CallIndex = mAddAcpiTableCallCount++;
  if (CallIndex < ARRAY_SIZE (mRecordedAcpiTables)) {
    CopyMem (&mRecordedAcpiTables[CallIndex], NewGenerator, sizeof (*NewGenerator));
    return mAddAcpiTableStatus[CallIndex];
  }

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
  if (EFI_ERROR (mAddCmObjStatus)) {
    return mAddCmObjStatus;
  }

  mRecordedObjId    = CmObjDesc->ObjectId;
  mRecordedObjCount = CmObjDesc->Count;
  if ((CmObjDesc->Data != NULL) && (CmObjDesc->Count <= TEST_MAX_HANDLES)) {
    CopyMem (
      mRecordedConfigSpaces,
      CmObjDesc->Data,
      CmObjDesc->Count * sizeof (CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO)
      );
  }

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

static
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  gBS->LocateHandleBuffer = StubLocateHandleBuffer;
  gBS->HandleProtocol     = StubHandleProtocol;

  mLocateHandleBufferStatus = EFI_SUCCESS;
  mNumberOfHandles          = 0;
  mHandleProtocolStatus     = EFI_SUCCESS;
  ZeroMem (mMockConfigSpaces, sizeof (mMockConfigSpaces));
  mAddCmObjStatus   = EFI_SUCCESS;
  mRecordedObjCount = 0;
  mRecordedObjId    = 0;
  ZeroMem (mRecordedConfigSpaces, sizeof (mRecordedConfigSpaces));
  mAddAcpiTableStatus[0] = EFI_SUCCESS;
  mAddAcpiTableStatus[1] = EFI_SUCCESS;
  mAddAcpiTableCallCount = 0;
  ZeroMem (mRecordedAcpiTables, sizeof (mRecordedAcpiTables));

  return UNIT_TEST_PASSED;
}

static
VOID
EFIAPI
TestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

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
  mLocateHandleBufferStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (PciInfoParser (&mHandleSentinel, 0), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mRecordedObjCount, 0);
  UT_ASSERT_EQUAL (mAddAcpiTableCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestPciInfo_HandleProtocolFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNumberOfHandles      = 1;
  mHandleProtocolStatus = EFI_UNSUPPORTED;

  UT_ASSERT_STATUS_EQUAL (PciInfoParser (&mHandleSentinel, 0), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mRecordedObjCount, 0);
  UT_ASSERT_EQUAL (mAddAcpiTableCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestPciInfo_AddCmObjFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNumberOfHandles                           = 1;
  mMockConfigSpaces[0].PciSegmentGroupNumber = 0;
  mAddCmObjStatus                            = EFI_ABORTED;

  UT_ASSERT_STATUS_EQUAL (PciInfoParser (&mHandleSentinel, 0), EFI_ABORTED);
  UT_ASSERT_EQUAL (mAddAcpiTableCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestPciInfo_SortsSegmentsAndInstallsTables (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNumberOfHandles                           = 2;
  mMockConfigSpaces[0].BaseAddress           = 0x30000000ULL;
  mMockConfigSpaces[0].PciSegmentGroupNumber = 2;
  mMockConfigSpaces[0].StartBusNumber        = 0;
  mMockConfigSpaces[0].EndBusNumber          = 0xFF;

  mMockConfigSpaces[1].BaseAddress           = 0x20000000ULL;
  mMockConfigSpaces[1].PciSegmentGroupNumber = 0;
  mMockConfigSpaces[1].StartBusNumber        = 0;
  mMockConfigSpaces[1].EndBusNumber          = 0x7F;

  UT_ASSERT_STATUS_EQUAL (PciInfoParser (&mHandleSentinel, 0), EFI_SUCCESS);

  UT_ASSERT_EQUAL (
    mRecordedObjId,
    CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjPciConfigSpaceInfo)
    );
  UT_ASSERT_EQUAL (mRecordedObjCount, 2);
  UT_ASSERT_EQUAL (mRecordedConfigSpaces[0].PciSegmentGroupNumber, 0);
  UT_ASSERT_EQUAL (mRecordedConfigSpaces[0].BaseAddress, 0x20000000ULL);
  UT_ASSERT_EQUAL (mRecordedConfigSpaces[1].PciSegmentGroupNumber, 2);
  UT_ASSERT_EQUAL (mRecordedConfigSpaces[1].BaseAddress, 0x30000000ULL);

  UT_ASSERT_EQUAL (mAddAcpiTableCallCount, 2);
  UT_ASSERT_EQUAL (
    mRecordedAcpiTables[0].AcpiTableSignature,
    EFI_ACPI_6_6_PCI_EXPRESS_MEMORY_MAPPED_CONFIGURATION_SPACE_BASE_ADDRESS_DESCRIPTION_TABLE_SIGNATURE
    );
  UT_ASSERT_EQUAL (
    mRecordedAcpiTables[1].AcpiTableSignature,
    EFI_ACPI_6_6_SECONDARY_SYSTEM_DESCRIPTION_TABLE_SIGNATURE
    );

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestPciInfo_AddAcpiTableFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNumberOfHandles                           = 1;
  mMockConfigSpaces[0].PciSegmentGroupNumber = 0;
  mAddAcpiTableStatus[1]                     = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (PciInfoParser (&mHandleSentinel, 0), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mAddAcpiTableCallCount, 2);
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

  AddTestCase (Suite, "LocateHandleBuffer failure returns EFI_NOT_FOUND", "LocateHandleBufferFails", TestPciInfo_LocateHandleBufferFails, TestSetup, TestTeardown, NULL);
  AddTestCase (Suite, "HandleProtocol failure propagates error", "HandleProtocolFails", TestPciInfo_HandleProtocolFails, TestSetup, TestTeardown, NULL);
  AddTestCase (Suite, "NvAddMultipleCmObjGetTokens failure propagates error", "AddCmObjFails", TestPciInfo_AddCmObjFails, TestSetup, TestTeardown, NULL);
  AddTestCase (Suite, "Sorts PCI segments and adds MCFG and SSDT generators", "SortsAndInstallsTables", TestPciInfo_SortsSegmentsAndInstallsTables, TestSetup, TestTeardown, NULL);
  AddTestCase (Suite, "NvAddAcpiTableGenerator failure propagates error", "AddAcpiTableFails", TestPciInfo_AddAcpiTableFails, TestSetup, TestTeardown, NULL);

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
