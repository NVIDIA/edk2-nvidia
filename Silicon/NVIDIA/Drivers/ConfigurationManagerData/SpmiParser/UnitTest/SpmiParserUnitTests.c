/** @file

  Host-based unit tests for SpmiParser().

  Tests cover the directly reachable branches of the top-level SpmiParser
  function:

    1. mIpmiDevCmInstalled is FALSE -> parser returns EFI_SUCCESS
       without calling any other functions.
    2. Missing IPMI CM object skips SPMI generation.
    3. Unsupported IPMI interface type is rejected.
    4. SSIF IPMI data installs SPMI CM object and ACPI generator.
    5. CM object and ACPI generator failures are returned.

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
#include <IndustryStandard/Acpi.h>
#include <IndustryStandard/ServiceProcessorManagementInterfaceTable.h>

#include "../SpmiParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "SpmiParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"
#define TEST_OEM_TABLE_ID  SIGNATURE_64 ('T', '4', '1', '0', 'T', 'E', 'S', 'T')
#define TEST_OEM_REVISION  0x12345678

// ---------------------------------------------------------------------------
// External variable required by SpmiParser.c.
// ---------------------------------------------------------------------------

BOOLEAN  mIpmiDevCmInstalled = FALSE;

extern UINT64  mTestPcdAcpiDefaultOemTableId;
extern UINT64  mTestPcdAcpiDefaultOemRevision;

// ---------------------------------------------------------------------------
// Configurable stubs.
// ---------------------------------------------------------------------------

static EFI_STATUS                          mFindEntryStatus;
static CM_OBJ_DESCRIPTOR                   mIpmiDesc;
static CM_SMBIOS_IPMI_DEVICE_INFO          mIpmiDeviceInfo;
static EFI_STATUS                          mAddSingleCmObjStatus;
static UINTN                               mAddSingleCmObjCount;
static CM_ARCH_COMMON_SPMI_INTERFACE_INFO  mLastSpmiInfo;
static EFI_STATUS                          mAddGeneratorStatus;
static UINTN                               mAddGeneratorCount;
static CM_STD_OBJ_ACPI_TABLE_INFO          mLastGenerator;
static UINTN                               mHandleSentinel = 0xA1C9E53F;

EFI_STATUS
EFIAPI
NvFindEntry (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        CM_OBJECT_ID           ObjectId,
  IN        CM_OBJECT_TOKEN        Token,
  OUT       CM_OBJ_DESCRIPTOR      **DescPtr
  )
{
  assert_ptr_equal (ParserHandle, &mHandleSentinel);
  assert_non_null (DescPtr);

  if (EFI_ERROR (mFindEntryStatus)) {
    *DescPtr = NULL;
    return mFindEntryStatus;
  }

  *DescPtr = &mIpmiDesc;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvAddSingleCmObj (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        CM_OBJECT_ID           ObjectId,
  IN        VOID                   *Data,
  IN        UINT32                 DataSize,
  OUT       CM_OBJECT_TOKEN        *Token    OPTIONAL
  )
{
  assert_ptr_equal (ParserHandle, &mHandleSentinel);
  assert_int_equal (ObjectId, CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjSpmiInterfaceInfo));
  assert_int_equal (DataSize, sizeof (CM_ARCH_COMMON_SPMI_INTERFACE_INFO));
  assert_non_null (Data);

  mAddSingleCmObjCount++;
  CopyMem (&mLastSpmiInfo, Data, sizeof (mLastSpmiInfo));

  return mAddSingleCmObjStatus;
}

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
ResetSpmiTestState (
  VOID
  )
{
  mTestPcdAcpiDefaultOemTableId  = TEST_OEM_TABLE_ID;
  mTestPcdAcpiDefaultOemRevision = TEST_OEM_REVISION;

  mIpmiDevCmInstalled = TRUE;
  mFindEntryStatus    = EFI_SUCCESS;
  ZeroMem (&mIpmiDeviceInfo, sizeof (mIpmiDeviceInfo));
  mIpmiDeviceInfo.IpmiIntfType    = IPMIDeviceInfoInterfaceTypeSSIF;
  mIpmiDeviceInfo.IpmiBaseAddress = 0x20;

  ZeroMem (&mIpmiDesc, sizeof (mIpmiDesc));
  mIpmiDesc.Count = 1;
  mIpmiDesc.Data  = &mIpmiDeviceInfo;

  mAddSingleCmObjStatus = EFI_SUCCESS;
  mAddSingleCmObjCount  = 0;
  ZeroMem (&mLastSpmiInfo, sizeof (mLastSpmiInfo));

  mAddGeneratorStatus = EFI_SUCCESS;
  mAddGeneratorCount  = 0;
  ZeroMem (&mLastGenerator, sizeof (mLastGenerator));
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestSpmi_NoIpmiDevice (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetSpmiTestState ();
  mIpmiDevCmInstalled = FALSE;

  UT_ASSERT_STATUS_EQUAL (
    SpmiParser (&mHandleSentinel, 0),
    EFI_SUCCESS
    );
  UT_ASSERT_EQUAL (mAddSingleCmObjCount, 0);
  UT_ASSERT_EQUAL (mAddGeneratorCount, 0);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestSpmi_NoIpmiDescriptor (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetSpmiTestState ();
  mFindEntryStatus = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (
    SpmiParser (&mHandleSentinel, 0),
    EFI_SUCCESS
    );
  UT_ASSERT_EQUAL (mAddSingleCmObjCount, 0);
  UT_ASSERT_EQUAL (mAddGeneratorCount, 0);

  ResetSpmiTestState ();
  mIpmiDesc.Count = 0;

  UT_ASSERT_STATUS_EQUAL (
    SpmiParser (&mHandleSentinel, 0),
    EFI_SUCCESS
    );
  UT_ASSERT_EQUAL (mAddSingleCmObjCount, 0);
  UT_ASSERT_EQUAL (mAddGeneratorCount, 0);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestSpmi_UnsupportedInterface (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetSpmiTestState ();
  mIpmiDeviceInfo.IpmiIntfType = IPMIDeviceInfoInterfaceTypeBT;

  UT_ASSERT_STATUS_EQUAL (
    SpmiParser (&mHandleSentinel, 0),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mAddSingleCmObjCount, 0);
  UT_ASSERT_EQUAL (mAddGeneratorCount, 0);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestSpmi_AddSingleCmObjFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetSpmiTestState ();
  mAddSingleCmObjStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    SpmiParser (&mHandleSentinel, 0),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mAddSingleCmObjCount, 1);
  UT_ASSERT_EQUAL (mAddGeneratorCount, 0);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestSpmi_AddsSsifTable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetSpmiTestState ();

  UT_ASSERT_STATUS_EQUAL (
    SpmiParser (&mHandleSentinel, 0),
    EFI_SUCCESS
    );

  UT_ASSERT_EQUAL (mAddSingleCmObjCount, 1);
  UT_ASSERT_EQUAL (mLastSpmiInfo.InterfaceType, EFI_ACPI_SPMI_INTERFACE_TYPE_SSIF);
  UT_ASSERT_EQUAL (mLastSpmiInfo.BaseAddress.AddressSpaceId, EFI_ACPI_6_6_SMBUS);
  UT_ASSERT_EQUAL (mLastSpmiInfo.BaseAddress.RegisterBitWidth, 8);
  UT_ASSERT_EQUAL (mLastSpmiInfo.BaseAddress.AccessSize, EFI_ACPI_6_6_BYTE);
  UT_ASSERT_EQUAL (mLastSpmiInfo.BaseAddress.Address, mIpmiDeviceInfo.IpmiBaseAddress);

  UT_ASSERT_EQUAL (mAddGeneratorCount, 1);
  UT_ASSERT_EQUAL (
    mLastGenerator.AcpiTableSignature,
    EFI_ACPI_6_6_SERVER_PLATFORM_MANAGEMENT_INTERFACE_TABLE_SIGNATURE
    );
  UT_ASSERT_EQUAL (
    mLastGenerator.AcpiTableRevision,
    EFI_ACPI_SERVICE_PROCESSOR_MANAGEMENT_INTERFACE_5_TABLE_REVISION
    );
  UT_ASSERT_EQUAL (mLastGenerator.OemTableId, TEST_OEM_TABLE_ID);
  UT_ASSERT_EQUAL (mLastGenerator.OemRevision, TEST_OEM_REVISION);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestSpmi_AddGeneratorFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetSpmiTestState ();
  mAddGeneratorStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    SpmiParser (&mHandleSentinel, 0),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mAddSingleCmObjCount, 1);
  UT_ASSERT_EQUAL (mAddGeneratorCount, 1);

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
             "SpmiParser",
             "Spmi.Parser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "No IPMI device returns EFI_SUCCESS", "NoIpmiDevice", TestSpmi_NoIpmiDevice, NULL, NULL, NULL);
  AddTestCase (Suite, "Missing IPMI descriptor skips table", "NoIpmiDescriptor", TestSpmi_NoIpmiDescriptor, NULL, NULL, NULL);
  AddTestCase (Suite, "Unsupported IPMI interface is rejected", "UnsupportedInterface", TestSpmi_UnsupportedInterface, NULL, NULL, NULL);
  AddTestCase (Suite, "CM object failure is returned", "AddSingleCmObjFails", TestSpmi_AddSingleCmObjFails, NULL, NULL, NULL);
  AddTestCase (Suite, "SSIF SPMI table is registered", "AddsSsifTable", TestSpmi_AddsSsifTable, NULL, NULL, NULL);
  AddTestCase (Suite, "ACPI generator failure is returned", "AddGeneratorFails", TestSpmi_AddGeneratorFails, NULL, NULL, NULL);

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
