/** @file
  Host tests for FwPackageLib image-selection diagnostics.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Library/GoogleTestLib.h>

extern "C" {
  #include <Library/BaseLib.h>
  #include <Library/BaseMemoryLib.h>
  #include <Library/FwPackageLib.h>
}

STATIC CONST CHAR16  mMb1[]     = { 'm', 'b', '1', 0 };
STATIC CONST CHAR16  mUnknown[] = { 'x', 0 };

typedef struct {
  FW_PACKAGE_HEADER        Header;
  FW_PACKAGE_IMAGE_INFO    Images[10];
} TEST_FW_PACKAGE;

STATIC
VOID
SetImage (
  IN OUT TEST_FW_PACKAGE  *Package,
  IN     UINT32           Index,
  IN     CONST CHAR8      *Name,
  IN     UINT32           UpdateMode,
  IN     CONST CHAR8      *TnSpec
  )
{
  FW_PACKAGE_IMAGE_INFO  *Image;

  Image = &Package->Images[Index];
  AsciiStrCpyS (Image->Name, sizeof (Image->Name), Name);
  Image->UpdateMode = UpdateMode;
  AsciiStrCpyS (Image->TnSpec, sizeof (Image->TnSpec), TnSpec);
}

STATIC
TEST_FW_PACKAGE
MakePackage (
  IN UINT32  ImageCount
  )
{
  TEST_FW_PACKAGE  Package;

  ZeroMem (&Package, sizeof (Package));
  Package.Header.HeaderSize = sizeof (Package.Header);
  Package.Header.ImageCount = ImageCount;
  return Package;
}

TEST (FwPackageLibTest, DistinguishesNameAndUpdateModeFailures) {
  TEST_FW_PACKAGE              Package;
  FW_PACKAGE_IMAGE_MATCH_INFO  MatchInfo;
  UINTN                        ImageIndex;

  Package = MakePackage (1);
  SetImage (&Package, 0, "mb1", FW_PACKAGE_UPDATE_MODE_NON_PRODUCTION, "");

  EXPECT_EQ (
    EFI_NOT_FOUND,
    FwPackageGetImageIndex (&Package.Header, mUnknown, TRUE, NULL, NULL, &ImageIndex, &MatchInfo)
    );
  EXPECT_EQ (FwPackageImageMatchNameNotFound, MatchInfo.Result);
  EXPECT_EQ (0U, MatchInfo.NameMatchCount);

  EXPECT_EQ (
    EFI_NOT_FOUND,
    FwPackageGetImageIndex (&Package.Header, mMb1, TRUE, NULL, NULL, &ImageIndex, &MatchInfo)
    );
  EXPECT_EQ (FwPackageImageMatchUpdateModeMismatch, MatchInfo.Result);
  EXPECT_EQ (1U, MatchInfo.NameMatchCount);
  EXPECT_EQ (0U, MatchInfo.ModeMatchCount);
}

TEST (FwPackageLibTest, CapturesRejectedPackageTnSpecs) {
  TEST_FW_PACKAGE              Package;
  FW_PACKAGE_IMAGE_MATCH_INFO  MatchInfo;
  UINTN                        ImageIndex;

  Package = MakePackage (4);
  SetImage (&Package, 0, "mb1", FW_PACKAGE_UPDATE_MODE_ALWAYS, "3767-0000-0-0-android");
  SetImage (&Package, 1, "cpu", FW_PACKAGE_UPDATE_MODE_ALWAYS, "unrelated");
  SetImage (&Package, 2, "mb1", FW_PACKAGE_UPDATE_MODE_NON_PRODUCTION, "fuse-rejected");
  SetImage (&Package, 3, "mb1", FW_PACKAGE_UPDATE_MODE_ALWAYS, "3767-0000-0-1-android");

  EXPECT_EQ (
    EFI_NOT_FOUND,
    FwPackageGetImageIndex (
      &Package.Header,
      mMb1,
      TRUE,
      "3801-TS1-0-1-android",
      "3801-TS1-0-1-android",
      &ImageIndex,
      &MatchInfo
      )
    );
  EXPECT_EQ (FwPackageImageMatchTnSpecMismatch, MatchInfo.Result);
  EXPECT_EQ (3U, MatchInfo.NameMatchCount);
  EXPECT_EQ (2U, MatchInfo.ModeMatchCount);
  EXPECT_EQ (2U, MatchInfo.TnSpecCandidateCount);
  EXPECT_EQ (2U, MatchInfo.StoredTnSpecCount);
  EXPECT_FALSE (MatchInfo.TnSpecsTruncated);
  EXPECT_STREQ ("3767-0000-0-0-android", MatchInfo.TnSpecs[0]);
  EXPECT_STREQ ("3767-0000-0-1-android", MatchInfo.TnSpecs[1]);
}

TEST (FwPackageLibTest, PreservesTnSpecMismatchAcrossPackageOrder) {
  TEST_FW_PACKAGE              Package;
  FW_PACKAGE_IMAGE_MATCH_INFO  MatchInfo;
  UINTN                        ImageIndex;
  UINT32                       CandidateIndex;

  for (CandidateIndex = 0; CandidateIndex < 2; CandidateIndex++) {
    Package = MakePackage (2);
    SetImage (
      &Package,
      CandidateIndex,
      "mb1",
      FW_PACKAGE_UPDATE_MODE_ALWAYS,
      "3767-0000-0-0-android"
      );
    SetImage (
      &Package,
      1 - CandidateIndex,
      "mb1",
      FW_PACKAGE_UPDATE_MODE_NON_PRODUCTION,
      "fuse-rejected"
      );

    EXPECT_EQ (
      EFI_NOT_FOUND,
      FwPackageGetImageIndex (
        &Package.Header,
        mMb1,
        TRUE,
        "3801-TS1-0-1-android",
        "3801-TS1-0-1-android",
        &ImageIndex,
        &MatchInfo
        )
      );
    EXPECT_EQ (FwPackageImageMatchTnSpecMismatch, MatchInfo.Result);
    EXPECT_EQ (2U, MatchInfo.NameMatchCount);
    EXPECT_EQ (1U, MatchInfo.ModeMatchCount);
    EXPECT_EQ (1U, MatchInfo.TnSpecCandidateCount);
  }
}

TEST (FwPackageLibTest, PreservesInvalidTnSpecAcrossPackageOrder) {
  TEST_FW_PACKAGE              Package;
  FW_PACKAGE_IMAGE_MATCH_INFO  MatchInfo;
  UINTN                        ImageIndex;
  UINT32                       CandidateIndex;

  for (CandidateIndex = 0; CandidateIndex < 2; CandidateIndex++) {
    Package = MakePackage (2);
    SetImage (
      &Package,
      CandidateIndex,
      "mb1",
      FW_PACKAGE_UPDATE_MODE_ALWAYS,
      "invalid-token-count"
      );
    SetImage (
      &Package,
      1 - CandidateIndex,
      "mb1",
      FW_PACKAGE_UPDATE_MODE_NON_PRODUCTION,
      "fuse-rejected"
      );

    EXPECT_EQ (
      EFI_NOT_FOUND,
      FwPackageGetImageIndex (
        &Package.Header,
        mMb1,
        TRUE,
        "3801-TS1-0-1-android",
        "3801-TS1-0-1-android",
        &ImageIndex,
        &MatchInfo
        )
      );
    EXPECT_EQ (FwPackageImageMatchTnSpecInvalid, MatchInfo.Result);
    EXPECT_EQ (2U, MatchInfo.NameMatchCount);
    EXPECT_EQ (1U, MatchInfo.ModeMatchCount);
    EXPECT_EQ (1U, MatchInfo.TnSpecCandidateCount);
  }
}

TEST (FwPackageLibTest, BoundsRejectedPackageTnSpecs) {
  TEST_FW_PACKAGE              Package;
  FW_PACKAGE_IMAGE_MATCH_INFO  MatchInfo;
  UINTN                        ImageIndex;
  UINT32                       Index;

  Package = MakePackage (ARRAY_SIZE (Package.Images));
  for (Index = 0; Index < Package.Header.ImageCount; Index++) {
    SetImage (&Package, Index, "mb1", FW_PACKAGE_UPDATE_MODE_ALWAYS, "3767-0000-0-0-android");
  }

  EXPECT_EQ (
    EFI_NOT_FOUND,
    FwPackageGetImageIndex (
      &Package.Header,
      mMb1,
      TRUE,
      "3801-TS1-0-1-android",
      "3801-TS1-0-1-android",
      &ImageIndex,
      &MatchInfo
      )
    );
  EXPECT_EQ ((UINT32)ARRAY_SIZE (Package.Images), MatchInfo.TnSpecCandidateCount);
  EXPECT_EQ ((UINT32)FW_PACKAGE_MAX_DIAGNOSTIC_TNSPECS, MatchInfo.StoredTnSpecCount);
  EXPECT_TRUE (MatchInfo.TnSpecsTruncated);
}

TEST (FwPackageLibTest, ReportsInvalidTnSpecAndSuccessfulSelection) {
  TEST_FW_PACKAGE              Package;
  FW_PACKAGE_IMAGE_MATCH_INFO  MatchInfo;
  UINTN                        ImageIndex;

  Package = MakePackage (1);
  SetImage (&Package, 0, "mb1", FW_PACKAGE_UPDATE_MODE_ALWAYS, "invalid-token-count");
  EXPECT_EQ (
    EFI_NOT_FOUND,
    FwPackageGetImageIndex (
      &Package.Header,
      mMb1,
      TRUE,
      "3801-TS1-0-1-android",
      "3801-TS1-0-1-android",
      &ImageIndex,
      &MatchInfo
      )
    );
  EXPECT_EQ (FwPackageImageMatchTnSpecInvalid, MatchInfo.Result);

  SetImage (&Package, 0, "mb1", FW_PACKAGE_UPDATE_MODE_ALWAYS, "3801-TS1-0-1-android");
  EXPECT_EQ (
    EFI_SUCCESS,
    FwPackageGetImageIndex (
      &Package.Header,
      mMb1,
      TRUE,
      "3801-TS1-0-1-android",
      "3801-TS1-0-1-android",
      &ImageIndex,
      &MatchInfo
      )
    );
  EXPECT_EQ (FwPackageImageMatchSuccess, MatchInfo.Result);
  EXPECT_EQ (0U, ImageIndex);
}

int
main (
  int   argc,
  char  *argv[]
  )
{
  testing::InitGoogleTest (&argc, argv);
  return RUN_ALL_TESTS ();
}
