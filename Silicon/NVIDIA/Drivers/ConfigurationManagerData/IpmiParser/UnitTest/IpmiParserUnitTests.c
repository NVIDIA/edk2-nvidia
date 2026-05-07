/** @file

  Host-based unit tests for IpmiParser().

  Tests cover the directly reachable branches of the top-level IpmiParser
  function, including SSIF node discovery, slave-address extraction, CM
  descriptor publication, error propagation, and the installed guard.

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

#include "../IpmiParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "IpmiParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// Configurable stubs.
// ---------------------------------------------------------------------------

static EFI_STATUS                  mCountStatus        = EFI_NOT_FOUND;
static UINT32                      mNodeCount          = 0;
static EFI_STATUS                  mNvAddObjWithStatus = EFI_SUCCESS;
static EFI_STATUS                  mPropertyStatus     = EFI_SUCCESS;
static INT32                       mNodeOffsets[2];
static UINT32                      mSlaveAddresses[2];
static UINT32                      mNextNodeIndex;
static UINT32                      mNvAddObjCallCount;
static UINT32                      mAllocatedTokenCount;
static UINT32                      mLastCmObjCount;
static UINT32                      mLastCmObjSize;
static UINT32                      mLastCmObjId;
static CM_OBJECT_TOKEN             *mLastTokenMap;
static CM_SMBIOS_IPMI_DEVICE_INFO  *mLastIpmiInfo;

extern BOOLEAN  mIpmiDevCmInstalled;

STATIC
VOID
ResetTestState (
  VOID
  )
{
  if (mLastIpmiInfo != NULL) {
    FreePool (mLastIpmiInfo);
  }

  mCountStatus         = EFI_NOT_FOUND;
  mNodeCount           = 0;
  mNvAddObjWithStatus  = EFI_SUCCESS;
  mPropertyStatus      = EFI_SUCCESS;
  mNodeOffsets[0]      = 10;
  mNodeOffsets[1]      = 20;
  mSlaveAddresses[0]   = 0x20;
  mSlaveAddresses[1]   = 0x30;
  mNextNodeIndex       = 0;
  mNvAddObjCallCount   = 0;
  mAllocatedTokenCount = 0;
  mLastCmObjCount      = 0;
  mLastCmObjSize       = 0;
  mLastCmObjId         = 0;
  mLastTokenMap        = NULL;
  mLastIpmiInfo        = NULL;
  mIpmiDevCmInstalled  = FALSE;
}

EFI_STATUS
EFIAPI
DeviceTreeGetCompatibleNodeCount (
  IN      CONST CHAR8  **CompatibleInfo,
  OUT UINT32           *NodeCount
  )
{
  *NodeCount = mNodeCount;
  return mCountStatus;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNextCompatibleNode (
  IN      CONST CHAR8  **CompatibleInfo,
  IN OUT        INT32  *NodeOffset
  )
{
  if (mNextNodeIndex < mNodeCount) {
    *NodeOffset = mNodeOffsets[mNextNodeIndex];
    mNextNodeIndex++;
    return EFI_SUCCESS;
  }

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
  UINT32  Index;

  if (EFI_ERROR (mPropertyStatus)) {
    return mPropertyStatus;
  }

  for (Index = 0; Index < mNodeCount; Index++) {
    if (NodeOffset == mNodeOffsets[Index]) {
      *PropertyValue = mSlaveAddresses[Index];
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
NvAllocateCmTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        UINT32                 Count,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr
  )
{
  UINT32  Index;

  *TokenMapPtr = AllocateZeroPool (Count * sizeof (CM_OBJECT_TOKEN));
  if (*TokenMapPtr == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  mAllocatedTokenCount = Count;
  for (Index = 0; Index < Count; Index++) {
    (*TokenMapPtr)[Index] = (CM_OBJECT_TOKEN)(0x1000 + Index);
  }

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
  mNvAddObjCallCount++;
  mLastCmObjCount = CmObjDesc->Count;
  mLastCmObjSize  = CmObjDesc->Size;
  mLastCmObjId    = CmObjDesc->ObjectId;
  mLastTokenMap   = ElementTokenMap;
  mLastIpmiInfo   = CmObjDesc->Data;

  return mNvAddObjWithStatus;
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
// Dummy parser handle (HW_INFO_PARSER_HANDLE is VOID *).
// ---------------------------------------------------------------------------
static UINTN  mHandleSentinel = 0x1421;

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestIpmi_CountFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  mCountStatus = EFI_DEVICE_ERROR;
  mNodeCount   = 0;
  UT_ASSERT_STATUS_EQUAL (
    IpmiParser (&mHandleSentinel, 0),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mNvAddObjCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestIpmi_AddsSsifDevices (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CM_SMBIOS_IPMI_DEVICE_INFO  *Info;

  ResetTestState ();

  mCountStatus = EFI_SUCCESS;
  mNodeCount   = 2;

  UT_ASSERT_STATUS_EQUAL (IpmiParser (&mHandleSentinel, 0), EFI_SUCCESS);
  UT_ASSERT_TRUE (mIpmiDevCmInstalled);
  UT_ASSERT_EQUAL (mNvAddObjCallCount, 1);
  UT_ASSERT_EQUAL (mAllocatedTokenCount, 2);
  UT_ASSERT_EQUAL (mLastCmObjCount, 2);
  UT_ASSERT_EQUAL (mLastCmObjSize, sizeof (CM_SMBIOS_IPMI_DEVICE_INFO) * 2);
  UT_ASSERT_EQUAL (
    mLastCmObjId,
    CREATE_CM_SMBIOS_OBJECT_ID (ESmbiosObjIpmiDeviceInfo)
    );

  Info = mLastIpmiInfo;
  UT_ASSERT_NOT_NULL (Info);
  UT_ASSERT_EQUAL (Info[0].IpmiIntfType, IPMIDeviceInfoInterfaceTypeSSIF);
  UT_ASSERT_EQUAL (Info[0].IpmiSpecRevision, 0x20);
  UT_ASSERT_EQUAL (Info[0].IpmiI2CSlaveAddress, 0x20);
  UT_ASSERT_EQUAL (Info[0].IpmiBaseAddress, 0x20);
  UT_ASSERT_EQUAL (Info[0].IpmiUid, 0);
  UT_ASSERT_EQUAL (Info[0].IpmiDeviceInfoToken, 0x1000);
  UT_ASSERT_EQUAL (Info[1].IpmiIntfType, IPMIDeviceInfoInterfaceTypeSSIF);
  UT_ASSERT_EQUAL (Info[1].IpmiSpecRevision, 0x20);
  UT_ASSERT_EQUAL (Info[1].IpmiI2CSlaveAddress, 0x30);
  UT_ASSERT_EQUAL (Info[1].IpmiBaseAddress, 0x30);
  UT_ASSERT_EQUAL (Info[1].IpmiUid, 1);
  UT_ASSERT_EQUAL (Info[1].IpmiDeviceInfoToken, 0x1001);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestIpmi_PropertyFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  mCountStatus    = EFI_SUCCESS;
  mNodeCount      = 1;
  mPropertyStatus = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (IpmiParser (&mHandleSentinel, 0), EFI_NOT_FOUND);
  UT_ASSERT_FALSE (mIpmiDevCmInstalled);
  UT_ASSERT_EQUAL (mNvAddObjCallCount, 0);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestIpmi_AddObjectFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  mCountStatus        = EFI_SUCCESS;
  mNodeCount          = 1;
  mNvAddObjWithStatus = EFI_ABORTED;
  UT_ASSERT_STATUS_EQUAL (
    IpmiParser (&mHandleSentinel, 0),
    EFI_ABORTED
    );
  UT_ASSERT_FALSE (mIpmiDevCmInstalled);
  UT_ASSERT_EQUAL (mNvAddObjCallCount, 1);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestIpmi_AlreadyInstalled (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  mIpmiDevCmInstalled = TRUE;
  mCountStatus        = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (IpmiParser (&mHandleSentinel, 0), EFI_SUCCESS);
  UT_ASSERT_EQUAL (mNvAddObjCallCount, 0);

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
             "IpmiParser",
             "Ipmi.Parser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Count failure propagated", "CountFail", TestIpmi_CountFails, NULL, NULL, NULL);
  AddTestCase (Suite, "SSIF devices added", "SsifDevices", TestIpmi_AddsSsifDevices, NULL, NULL, NULL);
  AddTestCase (Suite, "Property failure propagated", "PropertyFail", TestIpmi_PropertyFailure, NULL, NULL, NULL);
  AddTestCase (Suite, "AddObject failure propagated", "AddObjectFail", TestIpmi_AddObjectFails, NULL, NULL, NULL);
  AddTestCase (Suite, "Already installed returns success", "AlreadyInstalled", TestIpmi_AlreadyInstalled, NULL, NULL, NULL);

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
