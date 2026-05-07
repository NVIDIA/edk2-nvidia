/** @file

  Host-based unit tests for RedfishFirmwareInfoDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#include "../RedfishFmp.c"

#define UNIT_TEST_NAME     "RedfishFirmwareInfoDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC REDFISH_FMP_PRIVATE_DATA       mFmpPrivate;
STATIC EFI_FIRMWARE_IMAGE_DESCRIPTOR  mImageDescriptors[2];

STATIC
UNIT_TEST_STATUS
EFIAPI
RedfishFirmwareInfoUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ZeroMem (&mFmpPrivate, sizeof (mFmpPrivate));
  ZeroMem (mImageDescriptors, sizeof (mImageDescriptors));

  mImageDescriptors[0].ImageIndex  = 1;
  mImageDescriptors[0].ImageId     = 0xA1;
  mImageDescriptors[0].Version     = 0x10;
  mImageDescriptors[0].VersionName = L"BPMP";
  mImageDescriptors[0].Size        = 0x1000;

  mImageDescriptors[1].ImageIndex  = 2;
  mImageDescriptors[1].ImageId     = 0xA2;
  mImageDescriptors[1].Version     = 0x20;
  mImageDescriptors[1].VersionName = L"PSC";
  mImageDescriptors[1].Size        = 0x2000;

  mFmpPrivate.Signature          = REDFISH_FMP_PRIVATE_DATA_SIGNATURE;
  mFmpPrivate.DescriptorCount    = ARRAY_SIZE (mImageDescriptors);
  mFmpPrivate.ImageDescriptor    = mImageDescriptors;
  mFmpPrivate.PackageVersion     = 0x12345678;
  mFmpPrivate.PackageVersionName = L"fw-package";

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFmpGetImageInfoReportsRequiredSize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  ImageInfoSize;

  ImageInfoSize = sizeof (EFI_FIRMWARE_IMAGE_DESCRIPTOR);

  UT_ASSERT_STATUS_EQUAL (
    FmpGetImageInfo (
      &mFmpPrivate.Fmp,
      &ImageInfoSize,
      NULL,
      NULL,
      NULL,
      NULL,
      NULL,
      NULL
      ),
    EFI_BUFFER_TOO_SMALL
    );
  UT_ASSERT_EQUAL (
    ImageInfoSize,
    sizeof (EFI_FIRMWARE_IMAGE_DESCRIPTOR) * ARRAY_SIZE (mImageDescriptors)
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFmpGetImageInfoRejectsInvalidParameters (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN                          ImageInfoSize;
  EFI_FIRMWARE_IMAGE_DESCRIPTOR  ImageInfo[2];
  UINT32                         DescriptorVersion;
  UINT8                          DescriptorCount;
  UINTN                          DescriptorSize;
  UINT32                         PackageVersion;
  CHAR16                         *PackageVersionName;

  ImageInfoSize = sizeof (ImageInfo);

  UT_ASSERT_STATUS_EQUAL (
    FmpGetImageInfo (
      &mFmpPrivate.Fmp,
      NULL,
      ImageInfo,
      &DescriptorVersion,
      &DescriptorCount,
      &DescriptorSize,
      &PackageVersion,
      &PackageVersionName
      ),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_STATUS_EQUAL (
    FmpGetImageInfo (
      &mFmpPrivate.Fmp,
      &ImageInfoSize,
      NULL,
      &DescriptorVersion,
      &DescriptorCount,
      &DescriptorSize,
      &PackageVersion,
      &PackageVersionName
      ),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_STATUS_EQUAL (
    FmpGetImageInfo (
      &mFmpPrivate.Fmp,
      &ImageInfoSize,
      ImageInfo,
      NULL,
      &DescriptorCount,
      &DescriptorSize,
      &PackageVersion,
      &PackageVersionName
      ),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFmpGetImageInfoCopiesDescriptors (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN                          ImageInfoSize;
  EFI_FIRMWARE_IMAGE_DESCRIPTOR  ImageInfo[2];
  UINT32                         DescriptorVersion;
  UINT8                          DescriptorCount;
  UINTN                          DescriptorSize;
  UINT32                         PackageVersion;
  CHAR16                         *PackageVersionName;

  ZeroMem (ImageInfo, sizeof (ImageInfo));
  ImageInfoSize      = sizeof (ImageInfo);
  PackageVersionName = NULL;

  UT_ASSERT_NOT_EFI_ERROR (
    FmpGetImageInfo (
      &mFmpPrivate.Fmp,
      &ImageInfoSize,
      ImageInfo,
      &DescriptorVersion,
      &DescriptorCount,
      &DescriptorSize,
      &PackageVersion,
      &PackageVersionName
      )
    );

  UT_ASSERT_EQUAL (
    ImageInfoSize,
    sizeof (EFI_FIRMWARE_IMAGE_DESCRIPTOR) * ARRAY_SIZE (mImageDescriptors)
    );
  UT_ASSERT_EQUAL (
    DescriptorVersion,
    EFI_FIRMWARE_IMAGE_DESCRIPTOR_VERSION
    );
  UT_ASSERT_EQUAL (DescriptorCount, ARRAY_SIZE (mImageDescriptors));
  UT_ASSERT_EQUAL (DescriptorSize, sizeof (EFI_FIRMWARE_IMAGE_DESCRIPTOR));
  UT_ASSERT_EQUAL (PackageVersion, mFmpPrivate.PackageVersion);
  UT_ASSERT_NOT_NULL (PackageVersionName);
  UT_ASSERT_EQUAL (StrCmp (PackageVersionName, L"fw-package"), 0);
  UT_ASSERT_MEM_EQUAL (ImageInfo, mImageDescriptors, sizeof (ImageInfo));

  FreePool (PackageVersionName);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnsupportedFmpOperations (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN   ImageSize;
  UINT32  ImageUpdatable;
  UINT32  PackageVersion;
  CHAR16  *PackageVersionName;
  UINT32  PackageVersionNameMaxLen;
  UINT64  AttributesSupported;
  UINT64  AttributesSetting;

  ImageSize = 0;

  UT_ASSERT_STATUS_EQUAL (
    FmpGetImage (&mFmpPrivate.Fmp, 1, NULL, &ImageSize),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    FmpSetImage (&mFmpPrivate.Fmp, 1, NULL, 0, NULL, NULL, NULL),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    FmpCheckImage (&mFmpPrivate.Fmp, 1, NULL, 0, &ImageUpdatable),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    FmpGetPackageInfo (
      &mFmpPrivate.Fmp,
      &PackageVersion,
      &PackageVersionName,
      &PackageVersionNameMaxLen,
      &AttributesSupported,
      &AttributesSetting
      ),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    FmpSetPackageInfo (
      &mFmpPrivate.Fmp,
      NULL,
      0,
      NULL,
      0,
      NULL
      ),
    EFI_UNSUPPORTED
    );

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
             "Redfish Firmware Info Tests",
             "RedfishFirmwareInfoDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "FMP reports descriptor buffer size",
    "GetImageInfoBufferTooSmall",
    TestFmpGetImageInfoReportsRequiredSize,
    RedfishFirmwareInfoUnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "FMP rejects invalid image info parameters",
    "GetImageInfoInvalidParameters",
    TestFmpGetImageInfoRejectsInvalidParameters,
    RedfishFirmwareInfoUnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "FMP copies descriptors and package data",
    "GetImageInfoSuccess",
    TestFmpGetImageInfoCopiesDescriptors,
    RedfishFirmwareInfoUnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "FMP update operations are unsupported",
    "UnsupportedFmpOperations",
    TestUnsupportedFmpOperations,
    RedfishFirmwareInfoUnitTestSetup,
    NULL,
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
