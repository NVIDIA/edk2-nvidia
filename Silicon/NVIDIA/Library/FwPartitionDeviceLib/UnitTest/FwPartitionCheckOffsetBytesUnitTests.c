/** @file

  Host-based unit tests for FwPartitionCheckOffsetAndBytes().

  Tests cover all branches of the bounds-checking function:
    - Zero-size accesses (should succeed as long as offset <= MaxOffset)
    - Accesses that exactly fill the device
    - Offset overflow (Offset > MaxOffset)
    - Byte overflow (Bytes > MaxOffset)
    - Combined overflow (Offset + Bytes > MaxOffset)
    - Edge cases near UINT64 limits

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/FwPartitionDeviceLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#define UNIT_TEST_NAME     "FwPartitionCheckOffsetAndBytes Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// Suite 1: Success paths
// ---------------------------------------------------------------------------

// All zeros: zero-size device, zero-byte read at offset 0.
UNIT_TEST_STATUS
EFIAPI
TestCheck_AllZeros (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (FwPartitionCheckOffsetAndBytes (0, 0, 0));
  return UNIT_TEST_PASSED;
}

// Read from the middle of a 1 KiB device.
UNIT_TEST_STATUS
EFIAPI
TestCheck_MiddleAccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (FwPartitionCheckOffsetAndBytes (1024, 256, 256));
  return UNIT_TEST_PASSED;
}

// Read the entire device: Offset=0, Bytes=MaxOffset.
UNIT_TEST_STATUS
EFIAPI
TestCheck_FullDevice (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (FwPartitionCheckOffsetAndBytes (1024, 0, 1024));
  return UNIT_TEST_PASSED;
}

// Read up to but not past the boundary: Offset+Bytes == MaxOffset.
UNIT_TEST_STATUS
EFIAPI
TestCheck_ExactBoundary (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (FwPartitionCheckOffsetAndBytes (1024, 512, 512));
  return UNIT_TEST_PASSED;
}

// Zero-byte read at the end of the device: Offset == MaxOffset.
// The check Offset > MaxOffset is false (1024 > 1024 is false), so this
// is a valid degenerate case (seeking to end, reading nothing).
UNIT_TEST_STATUS
EFIAPI
TestCheck_ZeroBytesAtEnd (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (FwPartitionCheckOffsetAndBytes (1024, 1024, 0));
  return UNIT_TEST_PASSED;
}

// Large device, access well within range.
UNIT_TEST_STATUS
EFIAPI
TestCheck_LargeDevice (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    FwPartitionCheckOffsetAndBytes (0x10000000ULL, 0x0FFF0000ULL, 0x10000)
    );
  return UNIT_TEST_PASSED;
}

// ---------------------------------------------------------------------------
// Suite 2: Failure paths — Offset > MaxOffset
// ---------------------------------------------------------------------------

// Offset one byte past the device size, zero bytes.
UNIT_TEST_STATUS
EFIAPI
TestCheck_OffsetExceedsMax (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    FwPartitionCheckOffsetAndBytes (1024, 1025, 0),
    EFI_INVALID_PARAMETER
    );
  return UNIT_TEST_PASSED;
}

// Zero-size device (MaxOffset=0), non-zero offset.
UNIT_TEST_STATUS
EFIAPI
TestCheck_NonZeroOffsetEmptyDevice (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    FwPartitionCheckOffsetAndBytes (0, 1, 0),
    EFI_INVALID_PARAMETER
    );
  return UNIT_TEST_PASSED;
}

// ---------------------------------------------------------------------------
// Suite 3: Failure paths — Bytes > MaxOffset
// ---------------------------------------------------------------------------

// Bytes alone exceed the device size (even though Offset is zero).
UNIT_TEST_STATUS
EFIAPI
TestCheck_BytesExceedMax (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    FwPartitionCheckOffsetAndBytes (1024, 0, 1025),
    EFI_INVALID_PARAMETER
    );
  return UNIT_TEST_PASSED;
}

// ---------------------------------------------------------------------------
// Suite 4: Failure paths — Offset + Bytes > MaxOffset
// ---------------------------------------------------------------------------

// Offset and Bytes each within range individually, but their sum overflows.
UNIT_TEST_STATUS
EFIAPI
TestCheck_SumExceedsMax (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  // Offset=513, Bytes=512: both individually <= 1024, but 513+512=1025 > 1024.
  UT_ASSERT_STATUS_EQUAL (
    FwPartitionCheckOffsetAndBytes (1024, 513, 512),
    EFI_INVALID_PARAMETER
    );
  return UNIT_TEST_PASSED;
}

// Off-by-one: Offset+Bytes exceeds MaxOffset by exactly one byte.
UNIT_TEST_STATUS
EFIAPI
TestCheck_OffByOne (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    FwPartitionCheckOffsetAndBytes (64, 33, 32),
    EFI_INVALID_PARAMETER
    );
  return UNIT_TEST_PASSED;
}

// Large values: access starts near end, bytes push past.
UNIT_TEST_STATUS
EFIAPI
TestCheck_LargeValuesOverflow (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT64  MaxOffset = 0x10000000ULL;

  UT_ASSERT_STATUS_EQUAL (
    FwPartitionCheckOffsetAndBytes (MaxOffset, 0x0FFFF000ULL, 0x2000),
    EFI_INVALID_PARAMETER
    );
  return UNIT_TEST_PASSED;
}

// UINT64 wraparound: Offset+Bytes wraps below MaxOffset unless checked by
// subtraction from the remaining device size.
UNIT_TEST_STATUS
EFIAPI
TestCheck_Uint64AdditionWrap (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    FwPartitionCheckOffsetAndBytes (MAX_UINT64, MAX_UINT64 - 1, 2),
    EFI_INVALID_PARAMETER
    );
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

  // --- Success paths ---
  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "SuccessPaths",
             "FwPartition.CheckOffsetBytes.Success",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "All zeros", "AllZeros", TestCheck_AllZeros, NULL, NULL, NULL);
  AddTestCase (Suite, "Middle access", "Middle", TestCheck_MiddleAccess, NULL, NULL, NULL);
  AddTestCase (Suite, "Full device read", "FullDevice", TestCheck_FullDevice, NULL, NULL, NULL);
  AddTestCase (Suite, "Exact boundary", "ExactBoundary", TestCheck_ExactBoundary, NULL, NULL, NULL);
  AddTestCase (Suite, "Zero bytes at end", "ZeroBytesEnd", TestCheck_ZeroBytesAtEnd, NULL, NULL, NULL);
  AddTestCase (Suite, "Large device", "LargeDevice", TestCheck_LargeDevice, NULL, NULL, NULL);

  // --- Offset overflow ---
  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "OffsetOverflow",
             "FwPartition.CheckOffsetBytes.OffsetOverflow",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Offset > MaxOffset", "OffsetExceedsMax", TestCheck_OffsetExceedsMax, NULL, NULL, NULL);
  AddTestCase (Suite, "Non-zero in empty dev", "EmptyDevNonZeroOffset", TestCheck_NonZeroOffsetEmptyDevice, NULL, NULL, NULL);

  // --- Byte overflow ---
  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "BytesOverflow",
             "FwPartition.CheckOffsetBytes.BytesOverflow",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Bytes > MaxOffset", "BytesExceedMax", TestCheck_BytesExceedMax, NULL, NULL, NULL);

  // --- Sum overflow ---
  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "SumOverflow",
             "FwPartition.CheckOffsetBytes.SumOverflow",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Sum exceeds MaxOffset", "SumExceedsMax", TestCheck_SumExceedsMax, NULL, NULL, NULL);
  AddTestCase (Suite, "Off-by-one sum", "SumOffByOne", TestCheck_OffByOne, NULL, NULL, NULL);
  AddTestCase (Suite, "Large values overflow", "LargeValOverflow", TestCheck_LargeValuesOverflow, NULL, NULL, NULL);
  AddTestCase (Suite, "UINT64 addition wrap", "Uint64AdditionWrap", TestCheck_Uint64AdditionWrap, NULL, NULL, NULL);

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
