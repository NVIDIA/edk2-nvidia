/** @file

  Host-based unit tests for SmbiosHmcTransfer.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#include <Library/BaseMemoryLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "SmbiosHmcTransfer Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC EFI_STATUS  mLoadDtbStatus;
STATIC INT32       mFdtPathOffset;
STATIC INT32       mFdtProperty[4];
STATIC INT32       mFdtPropertyLength;
STATIC VOID        *mDtbBase;

#include "../SmbiosHmcTransfer.c"

EFI_STATUS
EFIAPI
DtPlatformLoadDtb (
  OUT VOID   **DtbBase,
  OUT UINTN  *DtbSize
  )
{
  if (EFI_ERROR (mLoadDtbStatus)) {
    return mLoadDtbStatus;
  }

  *DtbBase = mDtbBase;
  *DtbSize = 0x1000;

  return EFI_SUCCESS;
}

INT32
EFIAPI
FdtPathOffset (
  IN CONST VOID   *Fdt,
  IN CONST CHAR8  *Path
  )
{
  return mFdtPathOffset;
}

CONST VOID *
EFIAPI
FdtGetProp (
  IN CONST VOID   *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN INT32        *Length
  )
{
  if (Length != NULL) {
    *Length = mFdtPropertyLength;
  }

  if (mFdtPropertyLength == 0) {
    return NULL;
  }

  return mFdtProperty;
}

UINT32
EFIAPI
Fdt32ToCpu (
  IN UINT32  Value
  )
{
  return Value;
}

UINTN
GetSmbiosTableStringsSize (
  IN EFI_SMBIOS_TABLE_HEADER  *Hdr
  )
{
  return 2;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  if (HmcSmbiosTypes != NULL) {
    FreePool (HmcSmbiosTypes);
    HmcSmbiosTypes = NULL;
  }

  HmcSmbiosTypeCount = 0;
  mLoadDtbStatus     = EFI_NOT_FOUND;
  mFdtPathOffset     = -1;
  mFdtPropertyLength = 0;
  mDtbBase           = (VOID *)0x4444;

  ZeroMem (mFdtProperty, sizeof (mFdtProperty));
}

STATIC
UNIT_TEST_STATUS
EFIAPI
SmbiosHmcUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiRuntimeServicesTableInit (FALSE);

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
SmbiosHmcUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiRuntimeServicesTableDeinit (FALSE);
  ResetTestState ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
SmbiosHmcBootServicesSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SmbiosHmcUnitTestSetup (Context);
  UefiBootServicesTableInit ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
SmbiosHmcBootServicesTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
  SmbiosHmcUnitTestTeardown (Context);
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestIsHmcSupportReturnsFalseWhenDtbMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_FALSE (IsHmcSupport ());
  UT_ASSERT_EQUAL (HmcSmbiosTypeCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestIsHmcSupportReadsTableTypes (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLoadDtbStatus     = EFI_SUCCESS;
  mFdtPathOffset     = 1;
  mFdtProperty[0]    = 3;
  mFdtProperty[1]    = 17;
  mFdtPropertyLength = sizeof (INT32) * 2;

  UT_ASSERT_TRUE (IsHmcSupport ());
  UT_ASSERT_EQUAL (HmcSmbiosTypeCount, 2);
  UT_ASSERT_EQUAL (HmcSmbiosTypes[0], 3);
  UT_ASSERT_EQUAL (HmcSmbiosTypes[1], 17);
  UT_ASSERT_TRUE (IsTypeSupport (3));
  UT_ASSERT_TRUE (IsTypeSupport (17));
  UT_ASSERT_FALSE (IsTypeSupport (4));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntrySetsTransferNeededFalse (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       TransNeeded;
  UINTN       Size;

  UT_ASSERT_NOT_EFI_ERROR (SmbiosHmcTransferEntry (NULL, NULL));

  Size   = sizeof (TransNeeded);
  Status = gRT->GetVariable (
                  VAR_SMBIOS_TRANS_NEEDED,
                  &gNVIDIAHmcSmbiosVariableGuid,
                  NULL,
                  &Size,
                  &TransNeeded
                  );
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (TransNeeded, FALSE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryRegistersEndOfPostEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  Event;
  UINT8      TransNeeded;
  UINTN      Size;

  mLoadDtbStatus     = EFI_SUCCESS;
  mFdtPathOffset     = 1;
  mFdtProperty[0]    = 1;
  mFdtPropertyLength = sizeof (INT32);

  Event = NULL;
  MockUefiCreateEventEx (&gNVIDIAEndOfPostToBmcGuid, &Event, EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (SmbiosHmcTransferEntry (NULL, NULL));
  UT_ASSERT_NOT_EQUAL (Event, NULL);

  Size = sizeof (TransNeeded);
  UT_ASSERT_NOT_EFI_ERROR (
    gRT->GetVariable (
           VAR_SMBIOS_TRANS_NEEDED,
           &gNVIDIAHmcSmbiosVariableGuid,
           NULL,
           &Size,
           &TransNeeded
           )
    );
  UT_ASSERT_EQUAL (TransNeeded, TRUE);

  return UNIT_TEST_PASSED;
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
             "SMBIOS HMC transfer",
             "SmbiosHmcTransfer",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Return false when the DTB is unavailable",
    "DtbMissing",
    TestIsHmcSupportReturnsFalseWhenDtbMissing,
    SmbiosHmcUnitTestSetup,
    SmbiosHmcUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Read selected SMBIOS table types from DTB",
    "DtbTypes",
    TestIsHmcSupportReadsTableTypes,
    SmbiosHmcUnitTestSetup,
    SmbiosHmcUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Set transfer-needed variable to false",
    "TransferNeededFalse",
    TestEntrySetsTransferNeededFalse,
    SmbiosHmcUnitTestSetup,
    SmbiosHmcUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Register EndOfPost event when HMC is supported",
    "EndOfPostEvent",
    TestEntryRegistersEndOfPostEvent,
    SmbiosHmcBootServicesSetup,
    SmbiosHmcBootServicesTeardown,
    NULL
    );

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
