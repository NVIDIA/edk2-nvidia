/** @file

  Host-based unit tests for SmbiosBmcTransfer.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Guid/NVIDIAPublicVariableGuid.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#include <Library/BaseCryptLib.h>
#include <Library/BaseMemoryLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "SmbiosBmcTransfer Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC BOOLEAN  mSha256HashStatus;
STATIC UINT8    mSha256HashValue[SHA256_DIGEST_SIZE];

#include "../SmbiosBmcTransfer.c"

BOOLEAN
EFIAPI
__wrap_Sha256HashAll (
  IN CONST VOID  *Data,
  IN UINTN       DataSize,
  OUT UINT8      *HashValue
  )
{
  if (!mSha256HashStatus) {
    return FALSE;
  }

  CopyMem (HashValue, mSha256HashValue, SHA256_DIGEST_SIZE);
  return TRUE;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  UINTN  Index;

  mSha256HashStatus = TRUE;
  for (Index = 0; Index < SHA256_DIGEST_SIZE; Index++) {
    mSha256HashValue[Index] = (UINT8)Index;
  }
}

STATIC
UNIT_TEST_STATUS
EFIAPI
SmbiosBmcUnitTestSetup (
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
SmbiosBmcUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiRuntimeServicesTableDeinit (FALSE);
}

STATIC
UNIT_TEST_STATUS
EFIAPI
SmbiosBmcBootServicesSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
SmbiosBmcBootServicesTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDetectSmbiosChangeStoresHash (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8       SmbiosData[4];
  UINT8       StoredHash[SHA256_DIGEST_SIZE];
  UINTN       StoredHashSize;
  EFI_STATUS  Status;

  SmbiosData[0] = 0x10;
  SmbiosData[1] = 0x20;
  SmbiosData[2] = 0x30;
  SmbiosData[3] = 0x40;

  UT_ASSERT_TRUE (DetectSmbiosChange (SmbiosData, sizeof (SmbiosData)));

  StoredHashSize = sizeof (StoredHash);
  Status         = gRT->GetVariable (
                          L"SmbiosHash",
                          &gNVIDIAPublicVariableGuid,
                          NULL,
                          &StoredHashSize,
                          StoredHash
                          );
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (StoredHashSize, SHA256_DIGEST_SIZE);
  UT_ASSERT_MEM_EQUAL (StoredHash, mSha256HashValue, SHA256_DIGEST_SIZE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDetectSmbiosChangeSkipsMatchingHash (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  SmbiosData[4];

  SmbiosData[0] = 0xAA;
  SmbiosData[1] = 0xBB;
  SmbiosData[2] = 0xCC;
  SmbiosData[3] = 0xDD;

  UT_ASSERT_TRUE (DetectSmbiosChange (SmbiosData, sizeof (SmbiosData)));
  UT_ASSERT_FALSE (DetectSmbiosChange (SmbiosData, sizeof (SmbiosData)));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDetectSmbiosChangeDeletesHashOnDigestFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8       SmbiosData[4];
  UINT8       StoredHash[SHA256_DIGEST_SIZE];
  UINTN       StoredHashSize;
  EFI_STATUS  Status;

  SmbiosData[0] = 0x11;
  SmbiosData[1] = 0x22;
  SmbiosData[2] = 0x33;
  SmbiosData[3] = 0x44;

  UT_ASSERT_TRUE (DetectSmbiosChange (SmbiosData, sizeof (SmbiosData)));

  mSha256HashStatus = FALSE;
  UT_ASSERT_TRUE (DetectSmbiosChange (SmbiosData, sizeof (SmbiosData)));

  StoredHashSize = sizeof (StoredHash);
  Status         = gRT->GetVariable (
                          L"SmbiosHash",
                          &gNVIDIAPublicVariableGuid,
                          NULL,
                          &StoredHashSize,
                          StoredHash
                          );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryRegistersReadyToBoot (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_EVENT  Event;

  Event = NULL;
  MockUefiCreateEventEx (&gEfiEventReadyToBootGuid, &Event, EFI_SUCCESS);

  UT_ASSERT_NOT_EFI_ERROR (SmbiosBmcTransferEntry (NULL, NULL));
  UT_ASSERT_NOT_EQUAL (Event, NULL);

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
             "SMBIOS BMC transfer",
             "SmbiosBmcTransfer",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Store a new SMBIOS hash",
    "StoreHash",
    TestDetectSmbiosChangeStoresHash,
    SmbiosBmcUnitTestSetup,
    SmbiosBmcUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip transfer when SMBIOS hash matches",
    "MatchingHash",
    TestDetectSmbiosChangeSkipsMatchingHash,
    SmbiosBmcUnitTestSetup,
    SmbiosBmcUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Delete the hash when digest generation fails",
    "DigestFailure",
    TestDetectSmbiosChangeDeletesHashOnDigestFailure,
    SmbiosBmcUnitTestSetup,
    SmbiosBmcUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Register ReadyToBoot callback",
    "EntryReadyToBoot",
    TestEntryRegistersReadyToBoot,
    SmbiosBmcBootServicesSetup,
    SmbiosBmcBootServicesTeardown,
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
