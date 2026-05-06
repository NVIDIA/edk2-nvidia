/** @file

  Host-based unit tests for ConfigurationManagerTokenDxe.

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
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "ConfigurationManagerTokenDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC EFI_STATUS  mAllocatePoolStatus;
STATIC UINTN       mAllocatePoolCallCount;

#include "../ConfigurationManagerTokenDxe.c"

STATIC
EFI_STATUS
EFIAPI
UnitTestAllocatePool (
  IN EFI_MEMORY_TYPE  PoolType,
  IN UINTN            Size,
  OUT VOID            **Buffer
  )
{
  mAllocatePoolCallCount++;
  assert_non_null (Buffer);

  if (EFI_ERROR (mAllocatePoolStatus)) {
    *Buffer = NULL;
    return mAllocatePoolStatus;
  }

  *Buffer = AllocateZeroPool (Size);
  if (*Buffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  return EFI_SUCCESS;
}

STATIC
VOID
FreeTokenProtocol (
  IN NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol
  )
{
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL_PRIVATE_DATA  *Private;

  if (Protocol == NULL) {
    return;
  }

  Private = NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL_PRIVATE_DATA_FROM_PROTOCOL (
              Protocol
              );
  FreePool (Private);
}

STATIC
EFI_STATUS
CreateTokenProtocol (
  OUT NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  **Protocol
  )
{
  EFI_STATUS  Status;

  *Protocol = NULL;

  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAConfigurationManagerTokenProtocolGuid,
    Protocol,
    NULL
    );

  Status = ConfigurationManagerTokenProtocolInit (NULL, NULL);
  return Status;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
InitTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  gBS->AllocatePool = UnitTestAllocatePool;

  mAllocatePoolStatus    = EFI_SUCCESS;
  mAllocatePoolCallCount = 0;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
CleanTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointInstallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                   Status;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol;

  Status = CreateTokenProtocol (&Protocol);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (Protocol);
  UT_ASSERT_NOT_NULL (Protocol->AllocateTokens);
  UT_ASSERT_NOT_NULL (Protocol->SanityCheck);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 1);

  FreeTokenProtocol (Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsAllocateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mAllocatePoolStatus = EFI_OUT_OF_RESOURCES;

  Status = ConfigurationManagerTokenProtocolInit (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                   Status;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol;

  Protocol = NULL;

  MockInstallMultipleProtocolInterfaces (
    EFI_DEVICE_ERROR,
    &gNVIDIAConfigurationManagerTokenProtocolGuid,
    &Protocol,
    NULL
    );

  Status = ConfigurationManagerTokenProtocolInit (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (Protocol, NULL);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAllocateTokensReturnsSequentialTokens (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                   Status;
  CM_OBJECT_TOKEN                              *TokenMap;
  CM_OBJECT_TOKEN                              *NextTokenMap;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol;

  TokenMap     = NULL;
  NextTokenMap = NULL;

  Status = CreateTokenProtocol (&Protocol);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Status = Protocol->AllocateTokens (Protocol, 3, &TokenMap);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (TokenMap);
  UT_ASSERT_EQUAL (TokenMap[0], INITIAL_TOKEN_VALUE);
  UT_ASSERT_EQUAL (TokenMap[1], INITIAL_TOKEN_VALUE + 1);
  UT_ASSERT_EQUAL (TokenMap[2], INITIAL_TOKEN_VALUE + 2);

  Status = Protocol->AllocateTokens (Protocol, 1, &NextTokenMap);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (NextTokenMap[0], INITIAL_TOKEN_VALUE + 3);

  FreePool (TokenMap);
  FreePool (NextTokenMap);
  FreeTokenProtocol (Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAllocateTokensHandlesZeroCount (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                   Status;
  CM_OBJECT_TOKEN                              *TokenMap;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol;

  TokenMap = (CM_OBJECT_TOKEN *)(UINTN)0xCAFE;

  Status = CreateTokenProtocol (&Protocol);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Status = Protocol->AllocateTokens (Protocol, 0, &TokenMap);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (TokenMap, NULL);

  Status = Protocol->AllocateTokens (Protocol, 0, NULL);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  FreeTokenProtocol (Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAllocateTokensRejectsBadParameters (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                   Status;
  CM_OBJECT_TOKEN                              *TokenMap;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol;

  TokenMap = NULL;

  Status = CreateTokenProtocol (&Protocol);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  UT_EXPECT_ASSERT_FAILURE (
    Protocol->AllocateTokens (NULL, 1, &TokenMap),
    NULL
    );

  UT_EXPECT_ASSERT_FAILURE (
    Protocol->AllocateTokens (Protocol, 1, NULL),
    NULL
    );

  FreeTokenProtocol (Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAllocateTokensRejectsOverflow (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                                Status;
  CM_OBJECT_TOKEN                                           *TokenMap;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL               *Protocol;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL_PRIVATE_DATA  *Private;

  TokenMap = NULL;

  Status = CreateTokenProtocol (&Protocol);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Private = NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL_PRIVATE_DATA_FROM_PROTOCOL (
              Protocol
              );
  Private->NextToken = MAX_UINT32;

  Status = Protocol->AllocateTokens (Protocol, 2, &TokenMap);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (TokenMap, NULL);

  FreeTokenProtocol (Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSanityCheckAcceptsAllocatedTokens (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                   Status;
  CM_OBJECT_TOKEN                              *TokenMap;
  EDKII_PLATFORM_REPOSITORY_INFO_ENTRY         Entries[1];
  EDKII_PLATFORM_REPOSITORY_INFO               Repo;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol;

  TokenMap = NULL;
  ZeroMem (&Entries, sizeof (Entries));
  ZeroMem (&Repo, sizeof (Repo));

  Status = CreateTokenProtocol (&Protocol);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Status = Protocol->AllocateTokens (Protocol, 3, &TokenMap);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Entries[0].Token              = TokenMap[0];
  Entries[0].ElementTokenMap    = &TokenMap[1];
  Entries[0].CmObjectDesc.Count = 2;
  Repo.Entries                  = Entries;
  Repo.EntryCount               = ARRAY_SIZE (Entries);

  Status = Protocol->SanityCheck (Protocol, &Repo);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  FreePool (TokenMap);
  FreeTokenProtocol (Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSanityCheckAcceptsNullToken (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                   Status;
  CM_OBJECT_TOKEN                              *TokenMap;
  EDKII_PLATFORM_REPOSITORY_INFO_ENTRY         Entries[1];
  EDKII_PLATFORM_REPOSITORY_INFO               Repo;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol;

  TokenMap = NULL;
  ZeroMem (&Entries, sizeof (Entries));
  ZeroMem (&Repo, sizeof (Repo));

  Status = CreateTokenProtocol (&Protocol);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Status = Protocol->AllocateTokens (Protocol, 1, &TokenMap);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Entries[0].Token              = CM_NULL_TOKEN;
  Entries[0].ElementTokenMap    = TokenMap;
  Entries[0].CmObjectDesc.Count = 1;
  Repo.Entries                  = Entries;
  Repo.EntryCount               = ARRAY_SIZE (Entries);

  Status = Protocol->SanityCheck (Protocol, &Repo);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  FreePool (TokenMap);
  FreeTokenProtocol (Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSanityCheckRejectsDuplicateToken (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                   Status;
  CM_OBJECT_TOKEN                              *TokenMap;
  EDKII_PLATFORM_REPOSITORY_INFO_ENTRY         Entries[1];
  EDKII_PLATFORM_REPOSITORY_INFO               Repo;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol;

  TokenMap = NULL;
  ZeroMem (&Entries, sizeof (Entries));
  ZeroMem (&Repo, sizeof (Repo));

  Status = CreateTokenProtocol (&Protocol);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Status = Protocol->AllocateTokens (Protocol, 1, &TokenMap);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Entries[0].Token              = TokenMap[0];
  Entries[0].ElementTokenMap    = TokenMap;
  Entries[0].CmObjectDesc.Count = 1;
  Repo.Entries                  = Entries;
  Repo.EntryCount               = ARRAY_SIZE (Entries);

  Status = Protocol->SanityCheck (Protocol, &Repo);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  FreePool (TokenMap);
  FreeTokenProtocol (Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSanityCheckRejectsOutOfRangeToken (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                                   Status;
  CM_OBJECT_TOKEN                              *TokenMap;
  EDKII_PLATFORM_REPOSITORY_INFO_ENTRY         Entries[1];
  EDKII_PLATFORM_REPOSITORY_INFO               Repo;
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *Protocol;

  TokenMap = NULL;
  ZeroMem (&Entries, sizeof (Entries));
  ZeroMem (&Repo, sizeof (Repo));

  Status = CreateTokenProtocol (&Protocol);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Status = Protocol->AllocateTokens (Protocol, 1, &TokenMap);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  Entries[0].Token              = TokenMap[0] + 1;
  Entries[0].CmObjectDesc.Count = 1;
  Repo.Entries                  = Entries;
  Repo.EntryCount               = ARRAY_SIZE (Entries);

  Status = Protocol->SanityCheck (Protocol, &Repo);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);

  FreePool (TokenMap);
  FreeTokenProtocol (Protocol);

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
  Suite     = NULL;

  Status = InitUnitTestFramework (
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
             "ConfigurationManagerTokenDxe",
             "ConfigurationManagerTokenDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (
    Suite,
    "Entry point installs token protocol",
    "EntryInstallsProtocol",
    TestEntryPointInstallsProtocol,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point returns allocation failure",
    "EntryAllocateFailure",
    TestEntryPointReturnsAllocateFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point returns install failure",
    "EntryInstallFailure",
    TestEntryPointReturnsInstallFailure,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "AllocateTokens returns sequential tokens",
    "AllocateSequentialTokens",
    TestAllocateTokensReturnsSequentialTokens,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "AllocateTokens handles zero count",
    "AllocateZeroCount",
    TestAllocateTokensHandlesZeroCount,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "AllocateTokens rejects bad parameters",
    "AllocateBadParameters",
    TestAllocateTokensRejectsBadParameters,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "AllocateTokens rejects token overflow",
    "AllocateOverflow",
    TestAllocateTokensRejectsOverflow,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "SanityCheck accepts allocated tokens",
    "SanityCheckAllocatedTokens",
    TestSanityCheckAcceptsAllocatedTokens,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "SanityCheck accepts NULL token",
    "SanityCheckNullToken",
    TestSanityCheckAcceptsNullToken,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "SanityCheck rejects duplicate tokens",
    "SanityCheckDuplicateToken",
    TestSanityCheckRejectsDuplicateToken,
    InitTest,
    CleanTest,
    NULL
    );
  AddTestCase (
    Suite,
    "SanityCheck rejects out-of-range tokens",
    "SanityCheckOutOfRangeToken",
    TestSanityCheckRejectsOutOfRangeToken,
    InitTest,
    CleanTest,
    NULL
    );

  Status = RunAllTestSuites (Framework);

Exit:
  FreeUnitTestFramework (Framework);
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
