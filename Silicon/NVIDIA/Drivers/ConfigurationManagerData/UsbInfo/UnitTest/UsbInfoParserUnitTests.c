/** @file

  Host-based unit tests for UsbInfoParser().

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <IndustryStandard/Acpi.h>
#include <Library/DebugLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/BaseMemoryLib.h>

#include "../UsbInfoParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME        "UsbInfoParser Unit Tests"
#define UNIT_TEST_VERSION     "1.0"
#define TEST_HANDLE           ((HW_INFO_PARSER_HANDLE)(UINTN)0xE4B72C91)
#define TEST_NODE_OFFSET      0x48
#define TEST_MEMORY_TOKEN     ((CM_OBJECT_TOKEN)0x1234)
#define TEST_INTERRUPT_TOKEN  ((CM_OBJECT_TOKEN)0x5678)
#define TEST_OEM_REVISION     0x20260515

extern UINT64  mTestPcdAcpiDefaultOemRevision;

STATIC EFI_STATUS                  mCreateStatus;
STATIC EFI_STATUS                  mNextNodeStatus;
STATIC EFI_STATUS                  mMemoryRangeStatus;
STATIC EFI_STATUS                  mInterruptStatus;
STATIC EFI_STATUS                  mExtendStatus;
STATIC EFI_STATUS                  mAddObjectStatus;
STATIC EFI_STATUS                  mAddAcpiStatus;
STATIC UINT32                      mNodeCount;
STATIC UINTN                       mNextNodeCallCount;
STATIC UINTN                       mMemoryRangeCallCount;
STATIC UINTN                       mInterruptCallCount;
STATIC UINTN                       mExtendCallCount;
STATIC UINTN                       mAddObjectCallCount;
STATIC UINTN                       mAddAcpiCallCount;
STATIC CM_ARM_GENERIC_DEVICE_INFO  mLastDeviceInfo;
STATIC CM_STD_OBJ_ACPI_TABLE_INFO  mLastAcpiTable;

STATIC
VOID
ResetUsbStubs (
  VOID
  )
{
  mTestPcdAcpiDefaultOemRevision = TEST_OEM_REVISION;
  mCreateStatus                  = EFI_SUCCESS;
  mNextNodeStatus                = EFI_SUCCESS;
  mMemoryRangeStatus             = EFI_SUCCESS;
  mInterruptStatus               = EFI_SUCCESS;
  mExtendStatus                  = EFI_NOT_FOUND;
  mAddObjectStatus               = EFI_SUCCESS;
  mAddAcpiStatus                 = EFI_SUCCESS;
  mNodeCount                     = 1;
  mNextNodeCallCount             = 0;
  mMemoryRangeCallCount          = 0;
  mInterruptCallCount            = 0;
  mExtendCallCount               = 0;
  mAddObjectCallCount            = 0;
  mAddAcpiCallCount              = 0;
  ZeroMem (&mLastDeviceInfo, sizeof (mLastDeviceInfo));
  ZeroMem (&mLastAcpiTable, sizeof (mLastAcpiTable));
}

STATIC
VOID
CaptureDeviceInfo (
  IN CONST CM_OBJ_DESCRIPTOR  *CmObjDesc
  )
{
  if ((CmObjDesc != NULL) && (CmObjDesc->Data != NULL)) {
    CopyMem (&mLastDeviceInfo, CmObjDesc->Data, sizeof (mLastDeviceInfo));
  }
}

EFI_STATUS
EFIAPI
NvCreateCmObjDesc (
  IN  CM_OBJECT_ID       ObjectId,
  IN  UINT32             Count,
  IN  VOID               *Data,
  IN  UINT32             Size,
  OUT CM_OBJ_DESCRIPTOR  **NewCmObjDesc
  )
{
  CM_OBJ_DESCRIPTOR  *Desc;

  if (EFI_ERROR (mCreateStatus)) {
    return mCreateStatus;
  }

  Desc = AllocateZeroPool (sizeof (*Desc));
  if (Desc == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Desc->ObjectId = ObjectId;
  Desc->Count    = Count;
  Desc->Data     = Data;
  Desc->Size     = Size;
  *NewCmObjDesc  = Desc;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNextCompatibleNode (
  IN      CONST CHAR8  **CompatibleInfo,
  IN OUT        INT32  *NodeOffset
  )
{
  if (mNextNodeCallCount >= mNodeCount) {
    return EFI_NOT_FOUND;
  }

  mNextNodeCallCount++;
  if (EFI_ERROR (mNextNodeStatus)) {
    return mNextNodeStatus;
  }

  *NodeOffset = TEST_NODE_OFFSET;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
CreateMemoryRangesObject (
  IN  CONST HW_INFO_PARSER_HANDLE                   ParserHandle,
  IN        INT32                                   NodeOffset,
  IN        INT32                                   ResourceMax,
  OUT       CM_ARCH_COMMON_MEMORY_RANGE_DESCRIPTOR  **MemoryRanges OPTIONAL,
  OUT       UINT32                                  *MemoryRangeCount OPTIONAL,
  OUT       CM_OBJECT_TOKEN                         *Token OPTIONAL
  )
{
  mMemoryRangeCallCount++;
  assert_ptr_equal (ParserHandle, TEST_HANDLE);
  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);
  assert_int_equal (ResourceMax, 1);

  if (EFI_ERROR (mMemoryRangeStatus)) {
    return mMemoryRangeStatus;
  }

  *Token = TEST_MEMORY_TOKEN;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
CreateInterruptsObject (
  IN  CONST HW_INFO_PARSER_HANDLE     ParserHandle,
  IN        INT32                     NodeOffset,
  IN        INT32                     ResourceMax,
  OUT       CM_ARM_GENERIC_INTERRUPT  *Interrupts OPTIONAL,
  OUT       UINT32                    *InterruptCount OPTIONAL,
  OUT       CM_OBJECT_TOKEN           *Token OPTIONAL
  )
{
  mInterruptCallCount++;
  assert_ptr_equal (ParserHandle, TEST_HANDLE);
  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);
  assert_int_equal (ResourceMax, 1);

  if (EFI_ERROR (mInterruptStatus)) {
    return mInterruptStatus;
  }

  *Token = TEST_INTERRUPT_TOKEN;
  return EFI_SUCCESS;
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
  mExtendCallCount++;
  assert_ptr_equal (ParserHandle, TEST_HANDLE);
  CaptureDeviceInfo (CmObjDesc);
  return mExtendStatus;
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
  mAddObjectCallCount++;
  assert_ptr_equal (ParserHandle, TEST_HANDLE);
  CaptureDeviceInfo (CmObjDesc);
  return mAddObjectStatus;
}

EFI_STATUS
EFIAPI
NvAddAcpiTableGenerator (
  IN  CONST HW_INFO_PARSER_HANDLE       ParserHandle,
  IN        CM_STD_OBJ_ACPI_TABLE_INFO  *NewGenerator
  )
{
  mAddAcpiCallCount++;
  assert_ptr_equal (ParserHandle, TEST_HANDLE);
  CopyMem (&mLastAcpiTable, NewGenerator, sizeof (mLastAcpiTable));
  return mAddAcpiStatus;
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

STATIC
UNIT_TEST_STATUS
VerifyUsbDeviceAndTable (
  VOID
  )
{
  UT_ASSERT_EQUAL (mLastDeviceInfo.Name[0], 'U');
  UT_ASSERT_EQUAL (mLastDeviceInfo.Name[1], 'S');
  UT_ASSERT_EQUAL (mLastDeviceInfo.Name[2], 'B');
  UT_ASSERT_EQUAL (mLastDeviceInfo.Name[3], '0');
  UT_ASSERT_EQUAL (mLastDeviceInfo.CidValid, TRUE);
  UT_ASSERT_EQUAL (mLastDeviceInfo.HrvValid, FALSE);
  UT_ASSERT_EQUAL (mLastDeviceInfo.Cca, TRUE);
  UT_ASSERT_EQUAL (mLastDeviceInfo.Uid, 0);
  UT_ASSERT_EQUAL (mLastDeviceInfo.AddressResourceToken, TEST_MEMORY_TOKEN);
  UT_ASSERT_EQUAL (mLastDeviceInfo.InterruptResourceToken, TEST_INTERRUPT_TOKEN);
  UT_ASSERT_EQUAL (
    mLastAcpiTable.AcpiTableSignature,
    EFI_ACPI_6_6_SECONDARY_SYSTEM_DESCRIPTION_TABLE_SIGNATURE
    );
  UT_ASSERT_EQUAL (
    mLastAcpiTable.TableGeneratorId,
    CREATE_STD_ACPI_TABLE_GEN_ID (EStdAcpiTableIdSsdtGenericDevice)
    );
  UT_ASSERT_EQUAL (mLastAcpiTable.OemRevision, TEST_OEM_REVISION);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestUsb_CreateDescFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetUsbStubs ();
  mCreateStatus = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_STATUS_EQUAL (
    UsbInfoParser (TEST_HANDLE, 0),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mNextNodeCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestUsb_NoDtNodes (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetUsbStubs ();
  mNodeCount = 0;

  UT_ASSERT_STATUS_EQUAL (UsbInfoParser (TEST_HANDLE, 0), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mMemoryRangeCallCount, 0);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestUsb_MemoryRangeFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetUsbStubs ();
  mMemoryRangeStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (UsbInfoParser (TEST_HANDLE, 0), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mMemoryRangeCallCount, 1);
  UT_ASSERT_EQUAL (mInterruptCallCount, 0);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestUsb_InterruptFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetUsbStubs ();
  mInterruptStatus = EFI_NOT_READY;

  UT_ASSERT_STATUS_EQUAL (UsbInfoParser (TEST_HANDLE, 0), EFI_NOT_READY);
  UT_ASSERT_EQUAL (mMemoryRangeCallCount, 1);
  UT_ASSERT_EQUAL (mInterruptCallCount, 1);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestUsb_AddObjectFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetUsbStubs ();
  mAddObjectStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (UsbInfoParser (TEST_HANDLE, 0), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mExtendCallCount, 1);
  UT_ASSERT_EQUAL (mAddObjectCallCount, 1);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestUsb_AddAcpiFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetUsbStubs ();
  mAddAcpiStatus = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_STATUS_EQUAL (
    UsbInfoParser (TEST_HANDLE, 0),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 1);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestUsb_ExtendSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetUsbStubs ();
  mExtendStatus = EFI_SUCCESS;

  UT_ASSERT_STATUS_EQUAL (UsbInfoParser (TEST_HANDLE, 0), EFI_SUCCESS);
  UT_ASSERT_EQUAL (mExtendCallCount, 1);
  UT_ASSERT_EQUAL (mAddObjectCallCount, 0);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 1);
  return VerifyUsbDeviceAndTable ();
}

UNIT_TEST_STATUS
EFIAPI
TestUsb_AddFallbackSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetUsbStubs ();

  UT_ASSERT_STATUS_EQUAL (UsbInfoParser (TEST_HANDLE, 0), EFI_SUCCESS);
  UT_ASSERT_EQUAL (mExtendCallCount, 1);
  UT_ASSERT_EQUAL (mAddObjectCallCount, 1);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 1);
  return VerifyUsbDeviceAndTable ();
}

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
             "UsbInfoParser",
             "Usb.InfoParser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "CM object descriptor creation failure propagated", "CreateDescFail", TestUsb_CreateDescFails, NULL, NULL, NULL);
  AddTestCase (Suite, "No compatible DT nodes returns EFI_NOT_FOUND", "NoDtNodes", TestUsb_NoDtNodes, NULL, NULL, NULL);
  AddTestCase (Suite, "Memory range failure propagated", "MemoryRangeFail", TestUsb_MemoryRangeFails, NULL, NULL, NULL);
  AddTestCase (Suite, "Interrupt failure propagated", "InterruptFail", TestUsb_InterruptFails, NULL, NULL, NULL);
  AddTestCase (Suite, "CM object add failure propagated", "AddObjectFail", TestUsb_AddObjectFails, NULL, NULL, NULL);
  AddTestCase (Suite, "ACPI table add failure propagated", "AddAcpiFail", TestUsb_AddAcpiFails, NULL, NULL, NULL);
  AddTestCase (Suite, "Existing USB CM object is extended", "ExtendSuccess", TestUsb_ExtendSuccess, NULL, NULL, NULL);
  AddTestCase (Suite, "Missing USB CM object is added", "AddFallbackSuccess", TestUsb_AddFallbackSuccess, NULL, NULL, NULL);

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
