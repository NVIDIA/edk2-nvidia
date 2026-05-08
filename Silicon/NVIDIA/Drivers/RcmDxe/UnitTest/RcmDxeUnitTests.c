/** @file

  Host-based unit tests for RcmDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiDxe.h>
#include <Uefi.h>
#include <HostBasedTestStubLib/HobStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/PcdLib.h>
#include <Library/PlatformResourceLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#include "../RcmDxe.h"

#define UNIT_TEST_NAME                 "RcmDxe Unit Tests"
#define UNIT_TEST_VERSION              "1.0"
#define UNIT_TEST_PAYLOAD_SIZE         64
#define UNIT_TEST_KERNEL_SIZE          16
#define UNIT_TEST_CARVEOUT_SIZE        32
#define UNIT_TEST_PCD_RCM_KERNEL_BASE  1
#define UNIT_TEST_PCD_RCM_KERNEL_SIZE  2

typedef struct {
  EFI_HOB_GUID_TYPE               Hob;
  TEGRA_PLATFORM_RESOURCE_INFO    Data;
} TEST_PLATFORM_RESOURCE_HOB;

typedef struct {
  TEGRABL_BLOBHEADER    Header;
  UINT8                 Payload[UNIT_TEST_PAYLOAD_SIZE];
} TEST_RCM_BLOB;

STATIC TEST_PLATFORM_RESOURCE_HOB  mPlatformResourceHob;
STATIC TEST_RCM_BLOB               mRcmBlob;
STATIC UINT8                       mOsCarveout[UNIT_TEST_CARVEOUT_SIZE];
STATIC UINT64                      mPcdRcmKernelBase;
STATIC UINT64                      mPcdRcmKernelSize;
STATIC UINTN                       mPcdSet64CallCount;
STATIC UINTN                       mPcdGet64CallCount;
STATIC UINTN                       mPcdSet64Ids[2];
STATIC UINT64                      mPcdSet64Values[2];

STATIC
RETURN_STATUS
EFIAPI
UnitTestRecordPcdSet64 (
  IN UINTN   PcdId,
  IN UINT64  Value
  )
{
  if (mPcdSet64CallCount < ARRAY_SIZE (mPcdSet64Ids)) {
    mPcdSet64Ids[mPcdSet64CallCount]    = PcdId;
    mPcdSet64Values[mPcdSet64CallCount] = Value;
  }

  mPcdSet64CallCount++;

  switch (PcdId) {
    case UNIT_TEST_PCD_RCM_KERNEL_BASE:
      mPcdRcmKernelBase = Value;
      break;
    case UNIT_TEST_PCD_RCM_KERNEL_SIZE:
      mPcdRcmKernelSize = Value;
      break;
    default:
      assert_false (TRUE);
      break;
  }

  return RETURN_SUCCESS;
}

STATIC
RETURN_STATUS
EFIAPI
UnitTestPcdSet64S_PcdRcmKernelBase (
  IN UINT64  Value
  )
{
  return UnitTestRecordPcdSet64 (UNIT_TEST_PCD_RCM_KERNEL_BASE, Value);
}

STATIC
RETURN_STATUS
EFIAPI
UnitTestPcdSet64S_PcdRcmKernelSize (
  IN UINT64  Value
  )
{
  return UnitTestRecordPcdSet64 (UNIT_TEST_PCD_RCM_KERNEL_SIZE, Value);
}

STATIC
UINT64
UnitTestPcdGet64_PcdRcmKernelBase (
  VOID
  )
{
  mPcdGet64CallCount++;

  return mPcdRcmKernelBase;
}

STATIC
UINT64
UnitTestPcdGet64_PcdRcmKernelSize (
  VOID
  )
{
  mPcdGet64CallCount++;

  return mPcdRcmKernelSize;
}

#undef PcdSet64S
#define PcdSet64S(TokenName, Value)  UnitTestPcdSet64S_##TokenName (Value)

#undef PcdGet64
#define PcdGet64(TokenName)  UnitTestPcdGet64_##TokenName ()

#include "../RcmDxe.c"

#undef PcdGet64
#undef PcdSet64S

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mPlatformResourceHob, sizeof (mPlatformResourceHob));
  ZeroMem (&mRcmBlob, sizeof (mRcmBlob));
  SetMem (mOsCarveout, sizeof (mOsCarveout), 0xA5);
  ZeroMem (mPcdSet64Ids, sizeof (mPcdSet64Ids));
  ZeroMem (mPcdSet64Values, sizeof (mPcdSet64Values));

  mPcdRcmKernelBase  = 0;
  mPcdRcmKernelSize  = 0;
  mPcdSet64CallCount = 0;
  mPcdGet64CallCount = 0;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
InitPlatformResourceHob (
  IN TEGRA_BOOT_TYPE  BootType
  )
{
  mPlatformResourceHob.Hob.Header.HobType   = EFI_HOB_TYPE_GUID_EXTENSION;
  mPlatformResourceHob.Hob.Header.HobLength = sizeof (mPlatformResourceHob);
  CopyGuid (
    &mPlatformResourceHob.Hob.Name,
    &gNVIDIAPlatformResourceDataGuid
    );
  mPlatformResourceHob.Data.BootType = BootType;
}

STATIC
VOID
MockPlatformResourceHob (
  VOID
  )
{
  MockGetFirstGuidHob (
    &gNVIDIAPlatformResourceDataGuid,
    &mPlatformResourceHob.Hob
    );
}

STATIC
VOID
InitRcmBlob (
  IN UINT32  KernelIndex
  )
{
  UINT32  Index;

  CopyMem (mRcmBlob.Header.BlobMagic, "blob", sizeof (mRcmBlob.Header.BlobMagic));
  mRcmBlob.Header.BlobEntries = KernelIndex + 1;

  for (Index = 0; Index < mRcmBlob.Header.BlobEntries; Index++) {
    mRcmBlob.Header.BlobInfo[Index].ImgType = Index + 1;
    mRcmBlob.Header.BlobInfo[Index].Offset  =
      (UINT32)OFFSET_OF (TEST_RCM_BLOB, Payload);
    mRcmBlob.Header.BlobInfo[Index].Size = UNIT_TEST_KERNEL_SIZE;
  }

  mRcmBlob.Header.BlobInfo[KernelIndex].ImgType = IMAGE_TYPE_KERNEL;

  for (Index = 0; Index < UNIT_TEST_PAYLOAD_SIZE; Index++) {
    mRcmBlob.Payload[Index] = (UINT8)(0x40 + Index);
  }
}

STATIC
VOID
InitRcmPlatformResource (
  VOID
  )
{
  InitPlatformResourceHob (TegrablBootRcm);
  mPlatformResourceHob.Data.RcmBlobInfo.Base   = (UINTN)&mRcmBlob.Header;
  mPlatformResourceHob.Data.RcmBlobInfo.Size   = sizeof (mRcmBlob);
  mPlatformResourceHob.Data.RamdiskOSInfo.Base = (UINTN)mOsCarveout;
  mPlatformResourceHob.Data.RamdiskOSInfo.Size = sizeof (mOsCarveout);
}

STATIC
UNIT_TEST_STATUS
AssertPcdsNotWritten (
  VOID
  )
{
  UT_ASSERT_EQUAL (mPcdSet64CallCount, 0);
  UT_ASSERT_EQUAL (mPcdGet64CallCount, 0);
  UT_ASSERT_EQUAL (mPcdRcmKernelBase, 0);
  UT_ASSERT_EQUAL (mPcdRcmKernelSize, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeFailsWithoutPlatformResourceHob (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockGetFirstGuidHob (&gNVIDIAPlatformResourceDataGuid, NULL);

  UT_ASSERT_STATUS_EQUAL (RcmDxeInitialize (NULL, NULL), EFI_NOT_FOUND);

  return AssertPcdsNotWritten ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeFailsWithWrongPlatformResourceHobSize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitPlatformResourceHob (TegrablBootRcm);
  mPlatformResourceHob.Hob.Header.HobLength =
    sizeof (EFI_HOB_GUID_TYPE) + sizeof (UINT32);
  MockPlatformResourceHob ();

  UT_ASSERT_STATUS_EQUAL (RcmDxeInitialize (NULL, NULL), EFI_NOT_FOUND);

  return AssertPcdsNotWritten ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeIgnoresNonRcmBoot (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitPlatformResourceHob (TegrablBootColdBoot);
  MockPlatformResourceHob ();

  UT_ASSERT_NOT_EFI_ERROR (RcmDxeInitialize (NULL, NULL));

  return AssertPcdsNotWritten ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeFailsWhenRcmBlobBaseMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitRcmPlatformResource ();
  mPlatformResourceHob.Data.RcmBlobInfo.Base = 0;
  MockPlatformResourceHob ();

  UT_ASSERT_STATUS_EQUAL (RcmDxeInitialize (NULL, NULL), EFI_NOT_FOUND);

  return AssertPcdsNotWritten ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeFailsWhenRcmBlobSizeMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitRcmPlatformResource ();
  mPlatformResourceHob.Data.RcmBlobInfo.Size = 0;
  MockPlatformResourceHob ();

  UT_ASSERT_STATUS_EQUAL (RcmDxeInitialize (NULL, NULL), EFI_NOT_FOUND);

  return AssertPcdsNotWritten ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeFailsForBadBlobMagic (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitRcmPlatformResource ();
  InitRcmBlob (0);
  CopyMem (mRcmBlob.Header.BlobMagic, "bad!", sizeof (mRcmBlob.Header.BlobMagic));
  MockPlatformResourceHob ();

  UT_ASSERT_STATUS_EQUAL (RcmDxeInitialize (NULL, NULL), EFI_NOT_FOUND);

  return AssertPcdsNotWritten ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeFailsWhenKernelEntryMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitRcmPlatformResource ();
  InitRcmBlob (0);
  mRcmBlob.Header.BlobInfo[0].ImgType = IMAGE_TYPE_KERNEL + 1;
  MockPlatformResourceHob ();

  UT_ASSERT_STATUS_EQUAL (RcmDxeInitialize (NULL, NULL), EFI_NOT_FOUND);

  return AssertPcdsNotWritten ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSetsKernelPcdsAndCopiesToCarveout (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  ExpectedKernelBase;

  InitRcmPlatformResource ();
  InitRcmBlob (1);
  MockPlatformResourceHob ();

  ExpectedKernelBase =
    (UINTN)&mRcmBlob.Header + mRcmBlob.Header.BlobInfo[1].Offset;

  UT_ASSERT_NOT_EFI_ERROR (RcmDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mPcdSet64CallCount, 2);
  UT_ASSERT_EQUAL (mPcdSet64Ids[0], UNIT_TEST_PCD_RCM_KERNEL_BASE);
  UT_ASSERT_EQUAL (mPcdSet64Values[0], ExpectedKernelBase);
  UT_ASSERT_EQUAL (mPcdSet64Ids[1], UNIT_TEST_PCD_RCM_KERNEL_SIZE);
  UT_ASSERT_EQUAL (mPcdSet64Values[1], UNIT_TEST_KERNEL_SIZE);
  UT_ASSERT_EQUAL (mPcdGet64CallCount, 3);
  UT_ASSERT_MEM_EQUAL (
    mOsCarveout,
    (VOID *)ExpectedKernelBase,
    UNIT_TEST_KERNEL_SIZE
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSkipsCopyWhenCarveoutMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitRcmPlatformResource ();
  InitRcmBlob (0);
  mPlatformResourceHob.Data.RamdiskOSInfo.Base = 0;
  MockPlatformResourceHob ();

  UT_ASSERT_NOT_EFI_ERROR (RcmDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mPcdSet64CallCount, 2);
  UT_ASSERT_MEM_EQUAL (
    mOsCarveout,
    "\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5",
    UNIT_TEST_KERNEL_SIZE
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSkipsCopyWhenCarveoutTooSmall (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  InitRcmPlatformResource ();
  InitRcmBlob (0);
  mPlatformResourceHob.Data.RamdiskOSInfo.Size = UNIT_TEST_KERNEL_SIZE - 1;
  MockPlatformResourceHob ();

  UT_ASSERT_NOT_EFI_ERROR (RcmDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mPcdSet64CallCount, 2);
  UT_ASSERT_MEM_EQUAL (
    mOsCarveout,
    "\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5\xA5",
    UNIT_TEST_KERNEL_SIZE
    );

  return UNIT_TEST_PASSED;
}

STATIC
VOID
AddRcmDxeTests (
  IN UNIT_TEST_SUITE_HANDLE  Suite
  )
{
  AddTestCase (Suite, "Reject missing platform-resource HOB", "NoPlatformResourceHob", TestInitializeFailsWithoutPlatformResourceHob, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reject wrong platform-resource HOB size", "WrongPlatformResourceHobSize", TestInitializeFailsWithWrongPlatformResourceHobSize, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Skip non-RCM boot", "NonRcmBoot", TestInitializeIgnoresNonRcmBoot, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reject missing RCM blob base", "MissingBlobBase", TestInitializeFailsWhenRcmBlobBaseMissing, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reject missing RCM blob size", "MissingBlobSize", TestInitializeFailsWhenRcmBlobSizeMissing, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reject bad RCM blob magic", "BadBlobMagic", TestInitializeFailsForBadBlobMagic, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reject RCM blob without kernel", "MissingKernel", TestInitializeFailsWhenKernelEntryMissing, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Set kernel PCDs and copy to OS carveout", "SuccessCopiesKernel", TestInitializeSetsKernelPcdsAndCopiesToCarveout, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Skip copy when OS carveout base is zero", "MissingCarveout", TestInitializeSkipsCopyWhenCarveoutMissing, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Skip copy when OS carveout is too small", "SmallCarveout", TestInitializeSkipsCopyWhenCarveoutTooSmall, TestSetup, NULL, NULL);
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

  DEBUG ((DEBUG_INFO, "%a v%a\n", UNIT_TEST_NAME, UNIT_TEST_VERSION));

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
             "RCM DXE",
             "RcmDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddRcmDxeTests (Suite);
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
