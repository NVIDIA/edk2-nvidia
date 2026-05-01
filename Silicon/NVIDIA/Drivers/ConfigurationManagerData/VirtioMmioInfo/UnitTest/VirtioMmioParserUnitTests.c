/** @file

  Host-based unit tests for VirtioMmioParser().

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
#include <IndustryStandard/DebugPort2Table.h>
#include <Library/DebugLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/BaseMemoryLib.h>

#include "../VirtioMmioParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME        "VirtioMmioParser Unit Tests"
#define UNIT_TEST_VERSION     "1.0"
#define TEST_HANDLE           ((HW_INFO_PARSER_HANDLE)(UINTN)0xF5A83D20)
#define TEST_NODE_OFFSET      0x58
#define TEST_MEMORY_TOKEN     ((CM_OBJECT_TOKEN)0x6677)
#define TEST_INTERRUPT_TOKEN  ((CM_OBJECT_TOKEN)0x8899)
#define TEST_OEM_TABLE_ID     SIGNATURE_64 ('T','E','G','R','A','U','A','R')
#define TEST_OEM_REVISION     0x20260515
#define TEST_VIRTIO_SUBTYPE   0x1AF4

extern UINT64  mTestPcdAcpiTegraUartOemTableId;
extern UINT64  mTestPcdAcpiDefaultOemRevision;

STATIC EFI_STATUS                       mCreateStatus[2];
STATIC EFI_STATUS                       mNextNodeStatus;
STATIC EFI_STATUS                       mMemoryRangeStatus;
STATIC EFI_STATUS                       mInterruptStatus;
STATIC EFI_STATUS                       mExtendStatus[2];
STATIC EFI_STATUS                       mAddObjectStatus[2];
STATIC EFI_STATUS                       mAddAcpiStatus[2];
STATIC UINT32                           mNodeCount;
STATIC UINTN                            mCreateCallCount;
STATIC UINTN                            mNextNodeCallCount;
STATIC UINTN                            mMemoryRangeCallCount;
STATIC UINTN                            mInterruptCallCount;
STATIC UINTN                            mExtendCallCount;
STATIC UINTN                            mAddObjectCallCount;
STATIC UINTN                            mAddAcpiCallCount;
STATIC CM_ARM_GENERIC_DEVICE_INFO       mLastGenericDevice;
STATIC CM_ARCH_COMMON_DBG2_DEVICE_INFO  mLastDbg2Device;
STATIC CM_STD_OBJ_ACPI_TABLE_INFO       mLastAcpiTable[2];

STATIC
VOID
ResetVirtioStubs (
  VOID
  )
{
  mTestPcdAcpiTegraUartOemTableId = TEST_OEM_TABLE_ID;
  mTestPcdAcpiDefaultOemRevision  = TEST_OEM_REVISION;
  mCreateStatus[0]                = EFI_SUCCESS;
  mCreateStatus[1]                = EFI_SUCCESS;
  mNextNodeStatus                 = EFI_SUCCESS;
  mMemoryRangeStatus              = EFI_SUCCESS;
  mInterruptStatus                = EFI_SUCCESS;
  mExtendStatus[0]                = EFI_NOT_FOUND;
  mExtendStatus[1]                = EFI_NOT_FOUND;
  mAddObjectStatus[0]             = EFI_SUCCESS;
  mAddObjectStatus[1]             = EFI_SUCCESS;
  mAddAcpiStatus[0]               = EFI_SUCCESS;
  mAddAcpiStatus[1]               = EFI_SUCCESS;
  mNodeCount                      = 1;
  mCreateCallCount                = 0;
  mNextNodeCallCount              = 0;
  mMemoryRangeCallCount           = 0;
  mInterruptCallCount             = 0;
  mExtendCallCount                = 0;
  mAddObjectCallCount             = 0;
  mAddAcpiCallCount               = 0;
  ZeroMem (&mLastGenericDevice, sizeof (mLastGenericDevice));
  ZeroMem (&mLastDbg2Device, sizeof (mLastDbg2Device));
  ZeroMem (&mLastAcpiTable, sizeof (mLastAcpiTable));
}

STATIC
VOID
CaptureCmObject (
  IN CONST CM_OBJ_DESCRIPTOR  *CmObjDesc
  )
{
  if ((CmObjDesc == NULL) || (CmObjDesc->Data == NULL)) {
    return;
  }

  if (CmObjDesc->ObjectId == CREATE_CM_ARM_OBJECT_ID (EArmObjGenericDeviceInfo)) {
    CopyMem (&mLastGenericDevice, CmObjDesc->Data, sizeof (mLastGenericDevice));
  } else if (CmObjDesc->ObjectId == CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjGenericDbg2DeviceInfo)) {
    CopyMem (&mLastDbg2Device, CmObjDesc->Data, sizeof (mLastDbg2Device));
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
  UINTN              Index;

  Index = MIN (mCreateCallCount, ARRAY_SIZE (mCreateStatus) - 1);
  mCreateCallCount++;
  if (EFI_ERROR (mCreateStatus[Index])) {
    return mCreateStatus[Index];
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
  UINTN  Index;

  assert_ptr_equal (ParserHandle, TEST_HANDLE);
  Index = MIN (mExtendCallCount, ARRAY_SIZE (mExtendStatus) - 1);
  mExtendCallCount++;
  CaptureCmObject (CmObjDesc);
  return mExtendStatus[Index];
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
  UINTN  Index;

  assert_ptr_equal (ParserHandle, TEST_HANDLE);
  Index = MIN (mAddObjectCallCount, ARRAY_SIZE (mAddObjectStatus) - 1);
  mAddObjectCallCount++;
  CaptureCmObject (CmObjDesc);
  return mAddObjectStatus[Index];
}

EFI_STATUS
EFIAPI
NvAddAcpiTableGenerator (
  IN  CONST HW_INFO_PARSER_HANDLE       ParserHandle,
  IN        CM_STD_OBJ_ACPI_TABLE_INFO  *NewGenerator
  )
{
  UINTN  Index;

  assert_ptr_equal (ParserHandle, TEST_HANDLE);
  Index = MIN (mAddAcpiCallCount, ARRAY_SIZE (mAddAcpiStatus) - 1);
  CopyMem (&mLastAcpiTable[Index], NewGenerator, sizeof (mLastAcpiTable[Index]));
  mAddAcpiCallCount++;
  return mAddAcpiStatus[Index];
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
VerifyVirtioSuccess (
  VOID
  )
{
  UT_ASSERT_EQUAL (mLastGenericDevice.Name[0], 'V');
  UT_ASSERT_EQUAL (mLastGenericDevice.Name[1], 'I');
  UT_ASSERT_EQUAL (mLastGenericDevice.Name[2], 'R');
  UT_ASSERT_EQUAL (mLastGenericDevice.Name[3], '0');
  UT_ASSERT_EQUAL (mLastGenericDevice.CidValid, FALSE);
  UT_ASSERT_EQUAL (mLastGenericDevice.Cca, TRUE);
  UT_ASSERT_EQUAL (mLastGenericDevice.AddressResourceToken, TEST_MEMORY_TOKEN);
  UT_ASSERT_EQUAL (mLastGenericDevice.InterruptResourceToken, TEST_INTERRUPT_TOKEN);
  UT_ASSERT_EQUAL (mLastDbg2Device.AddressResourceToken, TEST_MEMORY_TOKEN);
  UT_ASSERT_EQUAL (mLastDbg2Device.PortType, EFI_ACPI_DBG2_PORT_TYPE_NET);
  UT_ASSERT_EQUAL (mLastDbg2Device.PortSubtype, TEST_VIRTIO_SUBTYPE);
  UT_ASSERT_EQUAL (mLastDbg2Device.AccessSize, EFI_ACPI_6_6_DWORD);
  UT_ASSERT_EQUAL (mLastDbg2Device.ObjectName[0], 'V');
  UT_ASSERT_EQUAL (mLastDbg2Device.ObjectName[3], '0');
  UT_ASSERT_EQUAL (
    mLastAcpiTable[0].AcpiTableSignature,
    EFI_ACPI_6_6_DEBUG_PORT_2_TABLE_SIGNATURE
    );
  UT_ASSERT_EQUAL (
    mLastAcpiTable[0].TableGeneratorId,
    CREATE_STD_ACPI_TABLE_GEN_ID (EStdAcpiTableIdDbg2)
    );
  UT_ASSERT_EQUAL (mLastAcpiTable[0].OemTableId, TEST_OEM_TABLE_ID);
  UT_ASSERT_EQUAL (
    mLastAcpiTable[1].AcpiTableSignature,
    EFI_ACPI_6_6_SECONDARY_SYSTEM_DESCRIPTION_TABLE_SIGNATURE
    );
  UT_ASSERT_EQUAL (
    mLastAcpiTable[1].TableGeneratorId,
    CREATE_STD_ACPI_TABLE_GEN_ID (EStdAcpiTableIdSsdtGenericDevice)
    );
  UT_ASSERT_EQUAL (mLastAcpiTable[1].OemRevision, TEST_OEM_REVISION);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_CreateDescFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();
  mCreateStatus[0] = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_STATUS_EQUAL (
    VirtioMmioParser (TEST_HANDLE, 0),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mCreateCallCount, 1);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_SecondCreateDescFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();
  mCreateStatus[1] = EFI_ABORTED;

  UT_ASSERT_STATUS_EQUAL (VirtioMmioParser (TEST_HANDLE, 0), EFI_ABORTED);
  UT_ASSERT_EQUAL (mCreateCallCount, 2);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_NoDtNodes (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();
  mNodeCount = 0;

  UT_ASSERT_STATUS_EQUAL (VirtioMmioParser (TEST_HANDLE, 0), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mMemoryRangeCallCount, 0);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_MemoryRangeFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();
  mMemoryRangeStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (VirtioMmioParser (TEST_HANDLE, 0), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mMemoryRangeCallCount, 1);
  UT_ASSERT_EQUAL (mInterruptCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_InterruptFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();
  mInterruptStatus = EFI_NOT_READY;

  UT_ASSERT_STATUS_EQUAL (VirtioMmioParser (TEST_HANDLE, 0), EFI_NOT_READY);
  UT_ASSERT_EQUAL (mMemoryRangeCallCount, 1);
  UT_ASSERT_EQUAL (mInterruptCallCount, 1);
  UT_ASSERT_EQUAL (mExtendCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_GenericAddFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();
  mAddObjectStatus[0] = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (VirtioMmioParser (TEST_HANDLE, 0), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mExtendCallCount, 1);
  UT_ASSERT_EQUAL (mAddObjectCallCount, 1);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_Dbg2AddFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();
  mAddObjectStatus[1] = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (VirtioMmioParser (TEST_HANDLE, 0), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mExtendCallCount, 2);
  UT_ASSERT_EQUAL (mAddObjectCallCount, 2);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_Dbg2AcpiAddFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();
  mAddAcpiStatus[0] = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_STATUS_EQUAL (
    VirtioMmioParser (TEST_HANDLE, 0),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 1);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_SsdtAcpiAddFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();
  mAddAcpiStatus[1] = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (VirtioMmioParser (TEST_HANDLE, 0), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 2);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestVirtio_AddFallbackSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetVirtioStubs ();

  UT_ASSERT_STATUS_EQUAL (VirtioMmioParser (TEST_HANDLE, 0), EFI_SUCCESS);
  UT_ASSERT_EQUAL (mExtendCallCount, 2);
  UT_ASSERT_EQUAL (mAddObjectCallCount, 2);
  UT_ASSERT_EQUAL (mAddAcpiCallCount, 2);
  return VerifyVirtioSuccess ();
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
             "VirtioMmioParser",
             "VirtioMmio.Parser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "First CM object descriptor failure propagated", "CreateDescFail", TestVirtio_CreateDescFails, NULL, NULL, NULL);
  AddTestCase (Suite, "Second CM object descriptor failure propagated", "SecondCreateDescFail", TestVirtio_SecondCreateDescFails, NULL, NULL, NULL);
  AddTestCase (Suite, "No compatible DT nodes returns EFI_NOT_FOUND", "NoDtNodes", TestVirtio_NoDtNodes, NULL, NULL, NULL);
  AddTestCase (Suite, "Memory range failure propagated", "MemoryRangeFail", TestVirtio_MemoryRangeFails, NULL, NULL, NULL);
  AddTestCase (Suite, "Interrupt failure propagated", "InterruptFail", TestVirtio_InterruptFails, NULL, NULL, NULL);
  AddTestCase (Suite, "Generic device add failure propagated", "GenericAddFail", TestVirtio_GenericAddFails, NULL, NULL, NULL);
  AddTestCase (Suite, "DBG2 device add failure propagated", "Dbg2AddFail", TestVirtio_Dbg2AddFails, NULL, NULL, NULL);
  AddTestCase (Suite, "DBG2 ACPI table failure propagated", "Dbg2AcpiFail", TestVirtio_Dbg2AcpiAddFails, NULL, NULL, NULL);
  AddTestCase (Suite, "SSDT ACPI table failure propagated", "SsdtAcpiFail", TestVirtio_SsdtAcpiAddFails, NULL, NULL, NULL);
  AddTestCase (Suite, "VirtIO MMIO objects and tables are added", "AddFallbackSuccess", TestVirtio_AddFallbackSuccess, NULL, NULL, NULL);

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
