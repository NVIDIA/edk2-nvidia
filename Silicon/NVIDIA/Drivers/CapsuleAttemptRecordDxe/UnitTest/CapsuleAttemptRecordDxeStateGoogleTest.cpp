/** @file
  Host tests for CapsuleAttemptRecordDxe protocol state.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Library/GoogleTestLib.h>

extern "C" {
  #include <Uefi.h>
  #include <Library/BaseLib.h>
  #include <Library/BaseMemoryLib.h>
  #include <Library/BootChainInfoLib.h>
  #include "../CapsuleAttemptRecordDxeState.h"
}

STATIC CONST CHAR16  mFirstFailedImage[]  = { 'A', '_', 'c', 'p', 'u', 0 };
STATIC CONST CHAR16  mSecondFailedImage[] = { 'B', '_', 'c', 'p', 'u', 0 };

TEST (CapsuleAttemptRecordDxeStateTest, BeginStoresAttempt) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE  State     = { };
  EFI_TIME                               Timestamp = { };
  UINT32                                 ActiveBootChain;

  Timestamp.Year  = 2026;
  Timestamp.Month = 8;
  Timestamp.Day   = 24;
  ActiveBootChain = 1;

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    &Timestamp,
    &ActiveBootChain,
    100
    );

  EXPECT_TRUE (State.AttemptActive);
  EXPECT_EQ (42U, State.AttemptId);
  EXPECT_EQ (CapsuleAttemptRecordSourceAndroidFastboot, State.AttemptSource);
  EXPECT_TRUE (State.ActiveBootChainValid);
  EXPECT_EQ (ActiveBootChain, State.ActiveBootChain);
  EXPECT_TRUE (State.AttemptTimestampValid);
  EXPECT_EQ (Timestamp.Year, State.AttemptTimestamp.Year);
  EXPECT_EQ (Timestamp.Month, State.AttemptTimestamp.Month);
  EXPECT_EQ (Timestamp.Day, State.AttemptTimestamp.Day);
  EXPECT_TRUE (State.AttemptStartCounterValid);
  EXPECT_EQ (100U, State.AttemptStartCounter);
}

TEST (CapsuleAttemptRecordDxeStateTest, MatchReturnsOnlyMatchingAttempt) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE  State = { };
  UINT64                                 AttemptId;

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    nullptr,
    nullptr,
    100
    );

  EXPECT_FALSE (
    CapsuleAttemptRecordStateMatch (
      &State,
      CapsuleAttemptRecordSourceCapsuleOnDisk,
      &AttemptId
      )
    );
  EXPECT_EQ (0U, AttemptId);
  EXPECT_TRUE (
    CapsuleAttemptRecordStateMatch (
      &State,
      CapsuleAttemptRecordSourceAndroidFastboot,
      &AttemptId
      )
    );
  EXPECT_EQ (42U, AttemptId);
}

TEST (CapsuleAttemptRecordDxeStateTest, ConsumeClearsAttempt) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE  State = { };
  UINT64                                 AttemptId;
  UINT32                                 ActiveBootChain;

  ActiveBootChain = 1;

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    nullptr,
    &ActiveBootChain,
    100
    );
  CapsuleAttemptRecordStateConsume (&State);

  EXPECT_FALSE (State.AttemptActive);
  EXPECT_EQ (0U, State.AttemptId);
  EXPECT_EQ (CapsuleAttemptRecordSourceUnknown, State.AttemptSource);
  EXPECT_FALSE (State.ActiveBootChainValid);
  EXPECT_EQ (0U, State.ActiveBootChain);
  EXPECT_FALSE (State.AttemptTimestampValid);
  EXPECT_EQ (0U, State.AttemptTimestamp.Year);
  EXPECT_FALSE (State.AttemptStartCounterValid);
  EXPECT_EQ (0U, State.AttemptStartCounter);
  EXPECT_FALSE (
    CapsuleAttemptRecordStateMatch (
      &State,
      CapsuleAttemptRecordSourceAndroidFastboot,
      &AttemptId
      )
    );
}

TEST (CapsuleAttemptRecordDxeStateTest, UpdateWithoutAttemptIsRejected) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE  State = { };

  EXPECT_EQ (
    EFI_NOT_READY,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      TRUE,
      mFirstFailedImage,
      EFI_ABORTED,
      1,
      "platform",
      "tnspec",
      nullptr,
      nullptr,
      nullptr,
      nullptr
      )
    );
  EXPECT_EQ (nullptr, CapsuleAttemptRecordStateGetDiagnostics (&State));
}

TEST (CapsuleAttemptRecordDxeStateTest, UpdateReplacesCachedDiagnostics) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE     State = { };
  CONST CAPSULE_ATTEMPT_RECORD_DIAGNOSTICS  *Diagnostics;
  UINT32                                    Completion;
  UINT32                                    TargetBootChain;

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    nullptr,
    nullptr,
    100
    );

  Completion = 25;
  ASSERT_EQ (
    EFI_SUCCESS,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      TRUE,
      mFirstFailedImage,
      EFI_ABORTED,
      1,
      "platform-1",
      "tnspec-1",
      nullptr,
      nullptr,
      &Completion,
      nullptr
      )
    );
  Completion      = 75;
  TargetBootChain = 1;
  ASSERT_EQ (
    EFI_SUCCESS,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      FALSE,
      mSecondFailedImage,
      EFI_DEVICE_ERROR,
      2,
      "platform-2",
      "tnspec-2",
      nullptr,
      nullptr,
      &Completion,
      &TargetBootChain
      )
    );

  Diagnostics = CapsuleAttemptRecordStateGetDiagnostics (&State);
  ASSERT_NE (nullptr, Diagnostics);
  EXPECT_EQ (CapsuleAttemptRecordProducerSetImage, Diagnostics->Producer);
  EXPECT_STREQ ("B_cpu", Diagnostics->FailedImage);
  EXPECT_EQ (EFI_DEVICE_ERROR, Diagnostics->RawStatus);
  EXPECT_EQ (2U, Diagnostics->NvidiaStatus);
  EXPECT_STREQ ("platform-2", Diagnostics->PlatformSpec);
  EXPECT_STREQ ("tnspec-2", Diagnostics->PlatformCompatTnSpec);
  EXPECT_EQ (75U, Diagnostics->Completion);
  EXPECT_TRUE (Diagnostics->CompletionValid);
  EXPECT_EQ (TargetBootChain, Diagnostics->TargetBootChain);
  EXPECT_TRUE (Diagnostics->TargetBootChainValid);
}

TEST (CapsuleAttemptRecordDxeStateTest, RejectsInvalidTargetBootChain) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE  State = { };
  UINT32                                 TargetBootChain;

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    nullptr,
    nullptr,
    100
    );

  TargetBootChain = 0;
  EXPECT_EQ (
    EFI_INVALID_PARAMETER,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      TRUE,
      nullptr,
      EFI_SUCCESS,
      0,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      &TargetBootChain
      )
    );

  TargetBootChain = BOOT_CHAIN_COUNT;
  EXPECT_EQ (
    EFI_INVALID_PARAMETER,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      FALSE,
      nullptr,
      EFI_SUCCESS,
      0,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      &TargetBootChain
      )
    );
  EXPECT_EQ (nullptr, CapsuleAttemptRecordStateGetDiagnostics (&State));
}

TEST (CapsuleAttemptRecordDxeStateTest, CopiesPackageMatchDiagnostics) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE      State     = { };
  CAPSULE_ATTEMPT_RECORD_PACKAGE_MATCH_INFO  MatchInfo = { };
  CONST CAPSULE_ATTEMPT_RECORD_DIAGNOSTICS   *Diagnostics;

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    nullptr,
    nullptr,
    100
    );
  MatchInfo.Result               = CapsuleAttemptRecordPackageMatchTnSpecMismatch;
  MatchInfo.NameMatchCount       = 2;
  MatchInfo.ModeMatchCount       = 2;
  MatchInfo.TnSpecCandidateCount = 1;
  MatchInfo.StoredTnSpecCount    = 1;
  AsciiStrCpyS (MatchInfo.TnSpecs[0], sizeof (MatchInfo.TnSpecs[0]), "3767-0-0");

  ASSERT_EQ (
    EFI_SUCCESS,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      TRUE,
      mFirstFailedImage,
      EFI_NOT_FOUND,
      1,
      "platform",
      "platform-compatible",
      &MatchInfo,
      nullptr,
      nullptr,
      nullptr
      )
    );

  ZeroMem (&MatchInfo, sizeof (MatchInfo));
  Diagnostics = CapsuleAttemptRecordStateGetDiagnostics (&State);
  ASSERT_NE (nullptr, Diagnostics);
  ASSERT_NE (nullptr, Diagnostics->PackageMatchInfo);
  EXPECT_EQ (
    CapsuleAttemptRecordPackageMatchTnSpecMismatch,
    Diagnostics->PackageMatchInfo->Result
    );
  EXPECT_EQ (2U, Diagnostics->PackageMatchInfo->NameMatchCount);
  EXPECT_STREQ ("3767-0-0", Diagnostics->PackageMatchInfo->TnSpecs[0]);
}

TEST (CapsuleAttemptRecordDxeStateTest, InvalidUpdatePreservesCachedDiagnostics) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE     State = { };
  CONST CAPSULE_ATTEMPT_RECORD_DIAGNOSTICS  *Diagnostics;
  UINT32                                    InvalidCompletion;

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    nullptr,
    nullptr,
    100
    );
  ASSERT_EQ (
    EFI_SUCCESS,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      TRUE,
      mFirstFailedImage,
      EFI_ABORTED,
      1,
      "platform",
      "tnspec",
      nullptr,
      nullptr,
      nullptr,
      nullptr
      )
    );

  InvalidCompletion = 101;
  EXPECT_EQ (
    EFI_INVALID_PARAMETER,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      FALSE,
      mSecondFailedImage,
      EFI_DEVICE_ERROR,
      2,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      &InvalidCompletion,
      nullptr
      )
    );

  Diagnostics = CapsuleAttemptRecordStateGetDiagnostics (&State);
  ASSERT_NE (nullptr, Diagnostics);
  EXPECT_EQ (CapsuleAttemptRecordProducerCheckImage, Diagnostics->Producer);
  EXPECT_STREQ ("A_cpu", Diagnostics->FailedImage);
  EXPECT_EQ (EFI_ABORTED, Diagnostics->RawStatus);
  EXPECT_EQ (1U, Diagnostics->NvidiaStatus);
}

TEST (CapsuleAttemptRecordDxeStateTest, BeginClearsCachedDiagnostics) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE  State = { };

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    nullptr,
    nullptr,
    100
    );
  ASSERT_EQ (
    EFI_SUCCESS,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      TRUE,
      nullptr,
      EFI_ABORTED,
      1,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr
      )
    );
  ASSERT_NE (nullptr, CapsuleAttemptRecordStateGetDiagnostics (&State));

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceCapsuleOnDisk,
    43,
    nullptr,
    nullptr,
    200
    );

  EXPECT_EQ (nullptr, CapsuleAttemptRecordStateGetDiagnostics (&State));
}

TEST (CapsuleAttemptRecordDxeStateTest, ConsumeClearsCachedDiagnostics) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE  State = { };

  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    nullptr,
    nullptr,
    100
    );
  ASSERT_EQ (
    EFI_SUCCESS,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      TRUE,
      nullptr,
      EFI_ABORTED,
      1,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr,
      nullptr
      )
    );

  CapsuleAttemptRecordStateConsume (&State);

  EXPECT_EQ (nullptr, CapsuleAttemptRecordStateGetDiagnostics (&State));
}

TEST (CapsuleAttemptRecordDxeStateTest, RetainsFirstFmpImageDigest) {
  CAPSULE_ATTEMPT_RECORD_PROTOCOL_STATE     State = { };
  CONST CAPSULE_ATTEMPT_RECORD_DIAGNOSTICS  *Diagnostics;
  UINT8                                     FirstDigest[CAPSULE_ATTEMPT_RECORD_SHA256_DIGEST_SIZE];
  UINT8                                     SecondDigest[CAPSULE_ATTEMPT_RECORD_SHA256_DIGEST_SIZE];

  SetMem (FirstDigest, sizeof (FirstDigest), 0x11);
  SetMem (SecondDigest, sizeof (SecondDigest), 0x22);
  CapsuleAttemptRecordStateBegin (
    &State,
    CapsuleAttemptRecordSourceAndroidFastboot,
    42,
    nullptr,
    nullptr,
    100
    );

  ASSERT_EQ (
    EFI_SUCCESS,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      TRUE,
      nullptr,
      EFI_SUCCESS,
      0,
      nullptr,
      nullptr,
      nullptr,
      FirstDigest,
      nullptr,
      nullptr
      )
    );
  ASSERT_EQ (
    EFI_SUCCESS,
    CapsuleAttemptRecordStateUpdateDiagnostics (
      &State,
      FALSE,
      nullptr,
      EFI_SUCCESS,
      0,
      nullptr,
      nullptr,
      nullptr,
      SecondDigest,
      nullptr,
      nullptr
      )
    );

  Diagnostics = CapsuleAttemptRecordStateGetDiagnostics (&State);
  ASSERT_NE (nullptr, Diagnostics);
  ASSERT_NE (nullptr, Diagnostics->FmpImageDigest);
  EXPECT_EQ (
    0,
    CompareMem (
      FirstDigest,
      Diagnostics->FmpImageDigest,
      sizeof (FirstDigest)
      )
    );
}
