/** @file

  Host-based unit tests for CpuFreqMonitorDxe.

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
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "CpuFreqMonitorDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif

#define TEST_MPIDR  0x80000001ULL

STATIC UINTN       mGetInfoCallCount;
STATIC EFI_STATUS  mGetInfoStatus;
STATIC UINT64      mLastMpidr;

STATIC
UINT64
UnitTestArmReadMpidr (
  VOID
  )
{
  return TEST_MPIDR;
}

#define ARM_LIB_H_
#define ArmReadMpidr  UnitTestArmReadMpidr
#include "../CpuFreqMonitorDxe.c"
#undef ArmReadMpidr
#undef ARM_LIB_H_

STATIC NVIDIA_TEGRA_CPU_FREQ_PROTOCOL  mCpuFreqProtocol;

STATIC
EFI_STATUS
EFIAPI
UnitTestCpuFreqGetInfo (
  IN  NVIDIA_TEGRA_CPU_FREQ_PROTOCOL  *This,
  IN  UINT64                          Mpidr,
  OUT UINT64                          *CurrentFrequency OPTIONAL,
  OUT UINT64                          *HighestFrequency OPTIONAL,
  OUT UINT64                          *NominalFrequency OPTIONAL,
  OUT UINT64                          *LowestNonlinearFrequency OPTIONAL,
  OUT UINT64                          *LowestFrequency OPTIONAL
  )
{
  mGetInfoCallCount++;
  mLastMpidr = Mpidr;

  assert_ptr_equal (This, &mCpuFreqProtocol);

  if (!EFI_ERROR (mGetInfoStatus)) {
    assert_non_null (CurrentFrequency);
    assert_non_null (HighestFrequency);
    assert_non_null (NominalFrequency);
    assert_non_null (LowestNonlinearFrequency);
    assert_non_null (LowestFrequency);

    *CurrentFrequency         = 2100000000ULL;
    *HighestFrequency         = 3300000000ULL;
    *NominalFrequency         = 2400000000ULL;
    *LowestNonlinearFrequency = 1200000000ULL;
    *LowestFrequency          = 800000000ULL;
  }

  return mGetInfoStatus;
}

STATIC
VOID
ResetCpuFreqMonitorState (
  VOID
  )
{
  mGetInfoCallCount           = 0;
  mGetInfoStatus              = EFI_SUCCESS;
  mLastMpidr                  = 0;
  mCpuFreqProtocol.GetInfo    = UnitTestCpuFreqGetInfo;
  mCpuFreqProtocol.Set        = NULL;
  mCpuFreqProtocol.GetCpcInfo = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
CpuFreqMonitorUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableInit ();
  ResetCpuFreqMonitorState ();
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
CpuFreqMonitorUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsSuccessWhenProtocolMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiLocateProtocol (
    &gNVIDIATegraCpuFrequencyProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );

  UT_ASSERT_NOT_EFI_ERROR (CpuFreqMonitorInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mGetInfoCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsSuccessWhenGetInfoFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetInfoStatus = EFI_DEVICE_ERROR;

  MockUefiLocateProtocol (
    &gNVIDIATegraCpuFrequencyProtocolGuid,
    &mCpuFreqProtocol,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (CpuFreqMonitorInitialize ((EFI_HANDLE)(UINTN)1, NULL));
  UT_ASSERT_EQUAL (mGetInfoCallCount, 1);
  UT_ASSERT_EQUAL (mLastMpidr, TEST_MPIDR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeLogsFrequencyInfoWhenGetInfoSucceeds (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiLocateProtocol (
    &gNVIDIATegraCpuFrequencyProtocolGuid,
    &mCpuFreqProtocol,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (CpuFreqMonitorInitialize ((EFI_HANDLE)(UINTN)1, NULL));
  UT_ASSERT_EQUAL (mGetInfoCallCount, 1);
  UT_ASSERT_EQUAL (mLastMpidr, TEST_MPIDR);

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
             "CpuFreqMonitorDxe",
             "Drivers.CpuFreqMonitorDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Return success when CPU frequency protocol is missing",
    "ProtocolMissing",
    TestInitializeReturnsSuccessWhenProtocolMissing,
    CpuFreqMonitorUnitTestSetup,
    CpuFreqMonitorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return success when GetInfo fails",
    "GetInfoFailure",
    TestInitializeReturnsSuccessWhenGetInfoFails,
    CpuFreqMonitorUnitTestSetup,
    CpuFreqMonitorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Read and log CPU frequency information",
    "GetInfoSuccess",
    TestInitializeLogsFrequencyInfoWhenGetInfoSucceeds,
    CpuFreqMonitorUnitTestSetup,
    CpuFreqMonitorUnitTestTeardown,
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
