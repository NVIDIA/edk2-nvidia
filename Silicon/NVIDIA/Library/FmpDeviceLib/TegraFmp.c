/** @file

  Tegra Firmware Management Protocol support

  SPDX-FileCopyrightText: Copyright (c) 2021-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <LastAttemptStatus.h>
#include <Guid/SystemResourceTable.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/BootChainInfoLib.h>
#include <Library/CapsuleAttemptRecordLib.h>
#include <Library/DebugLib.h>
#include <Library/HobLib.h>
#include <Library/DisplayUpdateProgressLib.h>
#include <Library/FwImageLib.h>
#include <Library/FwPackageLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/EFuse.h>
#include <Protocol/FirmwareManagementProgress.h>
#include <Protocol/FwImageProtocol.h>
#include <Protocol/FwPartitionProtocol.h>
#include <Protocol/BrBctUpdateProtocol.h>
#include <Protocol/BootChainProtocol.h>
#include "TegraFmp.h"

#define FMP_CAPSULE_SINGLE_PARTITION_CHAIN_VARIABLE  L"FmpCapsuleSinglePartitionChain"
#define FMP_PLATFORM_SPEC_VARIABLE_NAME              L"TegraPlatformSpec"
#define FMP_PLATFORM_COMPAT_SPEC_VARIABLE_NAME       L"TegraPlatformCompatSpec"
#define FMP_PLATFORM_SPEC_DEFAULT                    "-------"

#define FMP_DATA_BUFFER_SIZE  (4 * 1024)
#define FMP_WRITE_LOOP_SIZE   (32 * 1024)

// progress percentages (total=100)
#define FMP_PROGRESS_CHECK_IMAGE    5
#define FMP_PROGRESS_WRITE_IMAGES   (90 - FMP_PROGRESS_VERIFY_IMAGES)
#define FMP_PROGRESS_VERIFY_IMAGES  ((mPcdFmpWriteVerifyImage) ? 30 : 0)
#define FMP_PROGRESS_UPDATE_BCT     5

// last attempt status error codes
enum {
  LAS_ERROR_BAD_IMAGE_POINTER = LAST_ATTEMPT_STATUS_DEVICE_LIBRARY_MIN_ERROR_CODE_VALUE,
  LAS_ERROR_INVALID_PACKAGE_HEADER,
  LAS_ERROR_UNSUPPORTED_PACKAGE_TYPE,
  LAS_ERROR_INVALID_PACKAGE_IMAGE_INFO_ARRAY,
  LAS_ERROR_IMAGE_TOO_BIG,
  LAS_ERROR_PACKAGE_SIZE_ERROR,
  LAS_ERROR_NOT_UPDATABLE,
  LAS_ERROR_IMAGE_NOT_IN_PACKAGE,
  LAS_ERROR_MB1_INVALIDATE_ERROR,
  LAS_ERROR_SINGLE_IMAGE_NOT_SUPPORTED,
  LAS_ERROR_IMAGE_INDEX_MISSING,                        // deprecated
  LAS_ERROR_NO_PROTOCOL_FOR_IMAGE,
  LAS_ERROR_IMAGE_ATTRIBUTES_ERROR,
  LAS_ERROR_BCT_UPDATE_FAILED,
  LAS_ERROR_WRITE_IMAGES_FAILED,
  LAS_ERROR_MB1_WRITE_ERROR,
  LAS_ERROR_VERIFY_IMAGES_FAILED,
  LAS_ERROR_SET_SINGLE_IMAGE_FAILED,
  LAS_ERROR_FMP_LIB_UNINITIALIZED,
  LAS_ERROR_BOOT_CHAIN_UPDATE_CANCELED,
  LAS_ERROR_GPT_METADATA_UPDATE_FAILED,
  LAS_ERROR_GPT_VERIFY_FAILED,
  LAS_ERROR_GPT_INVALIDATE_FAILED,
  LAS_ERROR_GPT_WRITE_FAILED,
  LAS_ERROR_SET_INACTIVE_BOOT_CHAIN_BAD_FAILED,
  LAS_ERROR_SET_INACTIVE_BOOT_CHAIN_GOOD_FAILED,
  LAS_ERROR_UPDATE_BCT_BACKUP_PARTITION_FAILED,
  LAS_ERROR_IMAGE_UPDATE_MODE_MISMATCH,
  LAS_ERROR_IMAGE_TNSPEC_MISMATCH,
  LAS_ERROR_IMAGE_TNSPEC_INVALID,
};

// special images that are not processed in the main loop
STATIC CONST CHAR16  *SpecialImageNames[] = {
  L"GPT",
  L"mb1",
  FW_PARTITION_UPDATE_INACTIVE_PARTITIONS,
  BR_BCT_BACKUP_PARTITION_NAME,
  NULL
};

// partitions not verified in main loop
STATIC CONST CHAR16  *NoVerifyPartitionNames[] = {
  L"BCT",
  FW_PARTITION_UPDATE_INACTIVE_PARTITIONS,
  BR_BCT_BACKUP_PARTITION_NAME,
  NULL
};

// image names not supported on minimal (single- or multi-image) capsule update
STATIC CONST CHAR16  *MinimalUnsupportedImageNames[] = {
  L"GPT",
  FW_PARTITION_UPDATE_INACTIVE_PARTITIONS,
  BR_BCT_BACKUP_PARTITION_NAME,
  NULL
};

// progress tracking variables
STATIC UINTN   mTotalBytesToFlash       = 0;
STATIC UINTN   mTotalBytesFlashed       = 0;
STATIC UINTN   mTotalBytesToVerify      = 0;
STATIC UINTN   mTotalBytesVerified      = 0;
STATIC UINTN   mCurrentCompletion       = 0;
STATIC UINT32  mLastDisplayedCompletion = 0;

// module variables
STATIC EFI_EVENT     mAddressChangeEvent      = NULL;
STATIC BOOLEAN       mPcdFmpWriteVerifyImage  = FALSE;
STATIC BOOLEAN       mPcdFmpSingleImageUpdate = FALSE;
STATIC VOID          *mFmpDataBuffer          = NULL;
STATIC UINTN         mFmpDataBufferSize       = 0;
STATIC BOOLEAN       mFmpLibInitialized       = FALSE;
STATIC BOOLEAN       mFmpLibInitializeFailed  = FALSE;
STATIC CHAR8         *mPlatformCompatSpec     = NULL;
STATIC CHAR8         *mPlatformSpec           = NULL;
STATIC BOOLEAN       mIsProductionFused       = FALSE;
STATIC UINT32        mActiveBootChain         = MAX_UINT32;
STATIC CONST CHAR16  **mFwImagesRequired      = NULL;
STATIC UINTN         mFwImagesRequiredCount   = 0;
STATIC CONST CHAR16  *mDiagnosticImageName    = NULL;

STATIC NVIDIA_BOOT_CHAIN_PROTOCOL                     *mBootChainProtocol   = NULL;
STATIC NVIDIA_BR_BCT_UPDATE_PROTOCOL                  *mBrBctUpdateProtocol = NULL;
STATIC EFI_FIRMWARE_MANAGEMENT_UPDATE_IMAGE_PROGRESS  mProgress             = NULL;
STATIC EFI_HANDLE                                     mImageHandle          = NULL;

STATIC
VOID
RecordFmpDiagnostic (
  IN BOOLEAN                            CheckImage,
  IN CONST CHAR16                       *FailedImage OPTIONAL,
  IN EFI_STATUS                         RawStatus,
  IN UINT32                             NvidiaStatus,
  IN CONST FW_PACKAGE_IMAGE_MATCH_INFO  *PackageMatchInfo OPTIONAL,
  IN CONST VOID                         *FmpImage OPTIONAL,
  IN UINTN                              FmpImageSize,
  IN CONST UINT32                       *TargetBootChain OPTIONAL
  )
{
  EFI_STATUS                                       Status;
  UINT8                                            FmpImageDigest[CAPSULE_ATTEMPT_RECORD_SHA256_DIGEST_SIZE];
  CONST UINT8                                      *FmpImageDigestPointer;
  CONST UINT32                                     *CompletionPointer;
  CAPSULE_ATTEMPT_RECORD_PACKAGE_MATCH_INFO        RecordMatchInfo;
  CONST CAPSULE_ATTEMPT_RECORD_PACKAGE_MATCH_INFO  *RecordMatchInfoPointer;
  UINT32                                           Index;

  FmpImageDigestPointer  = NULL;
  CompletionPointer      = CheckImage ? NULL : &mLastDisplayedCompletion;
  RecordMatchInfoPointer = NULL;
  if (PackageMatchInfo != NULL) {
    ZeroMem (&RecordMatchInfo, sizeof (RecordMatchInfo));
    switch (PackageMatchInfo->Result) {
      case FwPackageImageMatchNameNotFound:
        RecordMatchInfo.Result = CapsuleAttemptRecordPackageMatchNameNotFound;
        break;
      case FwPackageImageMatchUpdateModeMismatch:
        RecordMatchInfo.Result = CapsuleAttemptRecordPackageMatchUpdateModeMismatch;
        break;
      case FwPackageImageMatchTnSpecMismatch:
        RecordMatchInfo.Result = CapsuleAttemptRecordPackageMatchTnSpecMismatch;
        break;
      case FwPackageImageMatchTnSpecInvalid:
        RecordMatchInfo.Result = CapsuleAttemptRecordPackageMatchTnSpecInvalid;
        break;
      default:
        ASSERT (FALSE);
        return;
    }

    RecordMatchInfo.NameMatchCount       = PackageMatchInfo->NameMatchCount;
    RecordMatchInfo.ModeMatchCount       = PackageMatchInfo->ModeMatchCount;
    RecordMatchInfo.TnSpecCandidateCount = PackageMatchInfo->TnSpecCandidateCount;
    RecordMatchInfo.StoredTnSpecCount    = PackageMatchInfo->StoredTnSpecCount;
    RecordMatchInfo.TnSpecsTruncated     = PackageMatchInfo->TnSpecsTruncated;
    for (Index = 0; Index < PackageMatchInfo->StoredTnSpecCount; Index++) {
      AsciiStrCpyS (
        RecordMatchInfo.TnSpecs[Index],
        sizeof (RecordMatchInfo.TnSpecs[Index]),
        PackageMatchInfo->TnSpecs[Index]
        );
    }

    RecordMatchInfoPointer = &RecordMatchInfo;
  }

  if (CheckImage &&
      CapsuleAttemptRecordCalculateFmpImageDigest (
        FmpImage,
        FmpImageSize,
        FmpImageDigest
        ))
  {
    FmpImageDigestPointer = FmpImageDigest;
  }

  Status = CapsuleAttemptRecordUpdateFmpDiagnostics (
             CheckImage,
             FailedImage,
             RawStatus,
             NvidiaStatus,
             mPlatformSpec,
             mPlatformCompatSpec,
             RecordMatchInfoPointer,
             FmpImageDigestPointer,
             CompletionPointer,
             TargetBootChain
             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: attempt record diagnostic update failed: %r\n", __FUNCTION__, Status));
  }
}

FMP_DEVICE_LIB_REGISTER_FMP_INSTALLER  mInstaller = NULL;

CONST CHAR16 **
EFIAPI
FwImageGetRequiredList (
  IN  UINTN  ChipId,
  OUT UINTN  *ImageCount
  );

/**
  Get production fuse setting from 5th field in TnSpec.  The field must contain
  exactly -0- for non-production fused, otherwise it is treated as
  production fused.

  TnSpec fields:
  ${BOARDID}-${FAB}-${BOARDSKU}-${BOARDREV}-${fuselevel_s}-${hwchiprev}-${ext_target_board}-

  @retval EFI_SUCCESS                   Operation completed successfully
  @retval Others                        An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
GetFuseSettings (
  VOID
  )
{
  UINTN       Dash;
  CHAR8       *Ptr;
  EFI_STATUS  Status;
  UINTN       Size;

  mIsProductionFused = TRUE;

  Size   = 0;
  Status = gRT->GetVariable (
                  FMP_PLATFORM_SPEC_VARIABLE_NAME,
                  &gNVIDIAPublicVariableGuid,
                  NULL,
                  &Size,
                  NULL
                  );
  if (Status != EFI_BUFFER_TOO_SMALL) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Error getting %s size: %r\n",
      __FUNCTION__,
      FMP_PLATFORM_SPEC_VARIABLE_NAME,
      Status
      ));
    return EFI_SUCCESS;
  }

  // ensure null termination
  mPlatformSpec = (CHAR8 *)AllocateRuntimeZeroPool (Size + 1);
  if (mPlatformSpec == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Spec alloc failed\n", __FUNCTION__));
    return EFI_OUT_OF_RESOURCES;
  }

  Status = gRT->GetVariable (
                  FMP_PLATFORM_SPEC_VARIABLE_NAME,
                  &gNVIDIAPublicVariableGuid,
                  NULL,
                  &Size,
                  mPlatformSpec
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Error getting %s: %r\n",
      __FUNCTION__,
      FMP_PLATFORM_SPEC_VARIABLE_NAME,
      Status
      ));
    FreePool (mPlatformSpec);
    mPlatformSpec = NULL;
    return Status;
  }

  Ptr = mPlatformSpec;
  for (Dash = 0; Dash < 4; Dash++) {
    while (TRUE) {
      if (*Ptr == '\0') {
        break;
      }

      if (*Ptr == '-') {
        Ptr++;
        break;
      }

      Ptr++;
    }
  }

  if ((*Ptr == '0') && (*(Ptr + 1) == '-')) {
    mIsProductionFused = FALSE;
  }

  DEBUG ((
    DEBUG_INFO,
    "%a: fuse=%u, offset=%u\n",
    __FUNCTION__,
    mIsProductionFused,
    Ptr - mPlatformSpec
    ));

  return EFI_SUCCESS;
}

/**
  Get the system's TnSpec string.

  @retval EFI_SUCCESS                   Operation completed successfully
  @retval Others                        An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
GetTnSpec (
  VOID
  )
{
  EFI_STATUS  Status;
  UINTN       Size;

  Size   = 0;
  Status = gRT->GetVariable (
                  FMP_PLATFORM_COMPAT_SPEC_VARIABLE_NAME,
                  &gNVIDIAPublicVariableGuid,
                  NULL,
                  &Size,
                  NULL
                  );
  if (Status != EFI_BUFFER_TOO_SMALL) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Error getting %s size: %r\n",
      __FUNCTION__,
      FMP_PLATFORM_COMPAT_SPEC_VARIABLE_NAME,
      Status
      ));
    goto UseDefault;
  }

  // ensure null termination
  mPlatformCompatSpec = (CHAR8 *)AllocateRuntimeZeroPool (Size + 1);
  if (mPlatformCompatSpec == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: CompatSpec alloc failed\n", __FUNCTION__));
    return EFI_OUT_OF_RESOURCES;
  }

  Status = gRT->GetVariable (
                  FMP_PLATFORM_COMPAT_SPEC_VARIABLE_NAME,
                  &gNVIDIAPublicVariableGuid,
                  NULL,
                  &Size,
                  mPlatformCompatSpec
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Error getting %s: %r\n",
      __FUNCTION__,
      FMP_PLATFORM_COMPAT_SPEC_VARIABLE_NAME,
      Status
      ));
    FreePool (mPlatformCompatSpec);
    mPlatformCompatSpec = NULL;
    return Status;
  }

  goto Done;

UseDefault:
  mPlatformCompatSpec = (CHAR8 *)AllocateRuntimeCopyPool (
                                   AsciiStrSize (FMP_PLATFORM_SPEC_DEFAULT),
                                   FMP_PLATFORM_SPEC_DEFAULT
                                   );
  if (mPlatformCompatSpec == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: CompatSpec alloc failed\n", __FUNCTION__));
    return EFI_OUT_OF_RESOURCES;
  }

Done:
  DEBUG ((
    DEBUG_INFO,
    "%a: %s=%a\n",
    __FUNCTION__,
    FMP_PLATFORM_COMPAT_SPEC_VARIABLE_NAME,
    mPlatformCompatSpec
    ));

  return EFI_SUCCESS;
}

/**
  Increment image verify bytes complete and update FW update progress bar.

  @param[in]  Bytes                     Byte count to add to verify progress

  @retval None

**/
STATIC
VOID
EFIAPI
ImageVerifyProgress (
  IN  UINTN  Bytes
  )
{
  UINTN  VerifyCompletion;

  mTotalBytesVerified += Bytes;
  VerifyCompletion     = (mTotalBytesVerified * FMP_PROGRESS_VERIFY_IMAGES) /
                         mTotalBytesToVerify;

  mProgress (mCurrentCompletion + VerifyCompletion);
}

/**
  Increment image write bytes complete and update FW update progress bar.

  @param[in]  Bytes                     Byte count to add to write progress

  @retval None

**/
STATIC
VOID
EFIAPI
ImageWriteProgress (
  IN  UINTN  Bytes
  )
{
  UINTN  WriteCompletion;

  if (mProgress != NULL) {
    mTotalBytesFlashed += Bytes;
    WriteCompletion     = (mTotalBytesFlashed * FMP_PROGRESS_WRITE_IMAGES) /
                          mTotalBytesToFlash;

    mProgress (mCurrentCompletion + WriteCompletion);
  }
}

/**
  Increment SetImage progress percentage and update FW update progress bar.

  @param[in]  CompletionIncrement   Increment to add to current completion

  @retval None

**/
STATIC
VOID
EFIAPI
SetImageProgress (
  IN  UINTN  CompletionIncrement
  )
{
  mCurrentCompletion += CompletionIncrement;
  ASSERT (mCurrentCompletion <= 100);

  mProgress (mCurrentCompletion);
}

/**
  Update FW update progress bar to new completion percentage.

  @param[in]  Completion                Current percentage complete (0-100)

  @retval EFI_SUCCESS                   Progress updated successfully
  @retval Others                        An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
UpdateProgress (
  IN  UINTN  Completion
  )
{
  EFI_STATUS  Status;

  EFI_STATUS EFIAPI
  UpdateImageProgress (
    IN  UINTN  Completion
    );

  Status = UpdateImageProgress (Completion);
  if (!EFI_ERROR (Status)) {
    mLastDisplayedCompletion = (UINT32)Completion;
  }

  return Status;
}

/**
  Check if given Name is in List.

  @param[in]  Name                      Name to look for
  @param[in]  List                      Null-terminated list to search

  @retval BOOLEAN                       TRUE if Name is in List

**/
STATIC
BOOLEAN
EFIAPI
NameIsInList (
  CONST CHAR16  *Name,
  CONST CHAR16  **List
  )
{
  while (*List != NULL) {
    if (StrCmp (Name, *List) == 0) {
      return TRUE;
    }

    List++;
  }

  return FALSE;
}

/**
  Check if given ImageName is a special image name.

  @param[in]  ImageName             ImageName to check

  @retval BOOLEAN                   TRUE if ImageName is a special image name

**/
STATIC
BOOLEAN
EFIAPI
IsSpecialImageName (
  IN  CONST CHAR16  *ImageName
  )
{
  return NameIsInList (ImageName, SpecialImageNames);
}

/**
  Get package image name for FwImage name.

  @param[in]  Name                  Name of the FwImage
  @param[in]  Header                Pointer to the FW package header

  @retval CONST CHAR16 *            Package image name to use

**/
STATIC
CONST CHAR16 *
EFIAPI
GetPackageImageName (
  IN  CONST CHAR16             *Name,
  IN  CONST FW_PACKAGE_HEADER  *Header
  )
{
  CONST CHAR16  *PkgImageName;

  PkgImageName = Name;

  if ((StrCmp (Name, L"GPT") == 0) ||
      (StrCmp (Name, FW_PARTITION_UPDATE_INACTIVE_PARTITIONS) == 0))
  {
    switch (OTHER_BOOT_CHAIN (mActiveBootChain)) {
      case BOOT_CHAIN_A:
        PkgImageName = L"secondary_gpt";
        break;
      case BOOT_CHAIN_B:
        PkgImageName = L"secondary_gpt_backup";
        break;
    }
  }

  return PkgImageName;
}

/**
  Get package image index for FwImage name.

  @param[in]  Name                  Name of the FwImage
  @param[in]  Header                Pointer to the FW package header
  @param[out] ImageIndex            Pointer to return image index

  @retval EFI_SUCCESS               The operation completed successfully
  @retval Others                    An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
GetPackageImageIndexWithMatchInfo (
  IN  CONST FW_PACKAGE_HEADER      *Header,
  IN  CONST CHAR16                 *Name,
  OUT UINTN                        *ImageIndex,
  OUT FW_PACKAGE_IMAGE_MATCH_INFO  *MatchInfo OPTIONAL
  )
{
  EFI_STATUS    Status;
  CONST CHAR16  *PkgImageName;

  PkgImageName = GetPackageImageName (Name, Header);
  Status       = FwPackageGetImageIndex (
                   Header,
                   PkgImageName,
                   mIsProductionFused,
                   mPlatformCompatSpec,
                   mPlatformSpec,
                   ImageIndex,
                   MatchInfo
                   );

  return Status;
}

STATIC
EFI_STATUS
EFIAPI
GetPackageImageIndex (
  IN  CONST FW_PACKAGE_HEADER  *Header,
  IN  CONST CHAR16             *Name,
  OUT UINTN                    *ImageIndex
  )
{
  return GetPackageImageIndexWithMatchInfo (Header, Name, ImageIndex, NULL);
}

STATIC
BOOLEAN
EFIAPI
BufferIsAllFf (
  IN  CONST VOID  *Buffer,
  IN  UINTN       Bytes
  )
{
  CONST UINT8  *Ptr;
  UINTN        Index;

  Ptr = (CONST UINT8 *)Buffer;
  for (Index = 0; Index < Bytes; Index++) {
    if (Ptr[Index] != 0xFF) {
      return FALSE;
    }
  }

  return TRUE;
}

/**
  Check if the padding in the last erase block that the FW image occupies is all 0xFF.

  The image may not end on a erase block boundary. This function checks only the bytes
  from ImageBytes to the end of that last erase block ([ImageBytes, ALIGN_VALUE(ImageBytes, Attributes.EraseBlockSize)))
  are 0xFF. The rest of the partition is not checked.

  @param[in]  FwImageProtocol       FwImage protocol structure pointer
  @param[in]  ImageBytes            Image size (bytes) from FW package
  @param[in]  ReadFlags             FwImage flags for the read. See
                                    NVIDIA_FW_IMAGE_PROTOCOL.Read()
  @param[out] TailIsAllFf           TRUE if bytes [ImageBytes, end of last erase block) are all 0xFF

  @retval EFI_SUCCESS               Tail check completed
  @retval Others                    Error occurred (caller should fall back to write)

**/
STATIC
EFI_STATUS
EFIAPI
CheckLastBlockTailAllFf (
  IN  NVIDIA_FW_IMAGE_PROTOCOL  *FwImageProtocol,
  IN  UINTN                     ImageBytes,
  IN  UINTN                     ReadFlags,
  OUT BOOLEAN                   *TailIsAllFf
  )
{
  EFI_STATUS           Status;
  FW_IMAGE_ATTRIBUTES  Attributes;
  UINTN                EndOfLastBlock;
  UINTN                TailInLastBlockBytes;
  UINTN                Remaining;
  UINTN                ReadOffset;

  if ((FwImageProtocol == NULL) || (TailIsAllFf == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = FwImageProtocol->GetAttributes (FwImageProtocol, &Attributes);
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: %s GetAttributes failed: %r\n",
      __FUNCTION__,
      FwImageProtocol->ImageName,
      Status
      ));
    return Status;
  }

  if (Attributes.EraseBlockSize == 0) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: %s Attributes.EraseBlockSize is 0\n",
      __FUNCTION__,
      FwImageProtocol->ImageName
      ));
    return EFI_UNSUPPORTED;
  }

  if (ImageBytes > MAX_UINTN - Attributes.EraseBlockSize + 1) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: %s ImageBytes=%u > MAX_UINTN - Attributes.EraseBlockSize + 1\n",
      __FUNCTION__,
      FwImageProtocol->ImageName,
      ImageBytes
      ));
    return EFI_INVALID_PARAMETER;
  }

  *TailIsAllFf         = FALSE;
  EndOfLastBlock       = ALIGN_VALUE (ImageBytes, Attributes.EraseBlockSize);
  TailInLastBlockBytes = EndOfLastBlock - ImageBytes;

  //
  // Image ends on a erase block boundary; no padding in the last erase block to check.
  //
  if (TailInLastBlockBytes == 0) {
    *TailIsAllFf = TRUE;
    return EFI_SUCCESS;
  }

  Remaining  = TailInLastBlockBytes;
  ReadOffset = ImageBytes;
  while (Remaining > 0) {
    UINTN  CompareSize;
    UINTN  ReadSize;

    CompareSize = (Remaining > mFmpDataBufferSize) ? mFmpDataBufferSize : Remaining;
    ReadSize    = ALIGN_VALUE (CompareSize, Attributes.BlockSize);

    //
    // If the block size is larger than our scratch buffer, we cannot perform
    // the comparison safely. Let caller fall back to write.
    //
    if (ReadSize > mFmpDataBufferSize) {
      DEBUG ((
        DEBUG_ERROR,
        "%a: %s tail check failed: readSize=%u > bufSize=%u\n",
        __FUNCTION__,
        FwImageProtocol->ImageName,
        ReadSize,
        mFmpDataBufferSize
        ));
      return EFI_UNSUPPORTED;
    }

    //
    // If the read size is larger than the end of the last block or the read offset is larger than
    // the end of the last block - read size, we cannot perform the comparison safely. Let caller
    // fall back to write.
    //
    if ((ReadSize > EndOfLastBlock) || (ReadOffset > EndOfLastBlock - ReadSize)) {
      DEBUG ((
        DEBUG_ERROR,
        "%a: %s tail check failed: readSize=%u + ReadOffset=%u > EndOfLastBlock=%u\n",
        __FUNCTION__,
        FwImageProtocol->ImageName,
        ReadSize,
        ReadOffset,
        EndOfLastBlock
        ));
      return EFI_UNSUPPORTED;
    }

    Status = FwImageProtocol->Read (
                                FwImageProtocol,
                                ReadOffset,
                                ReadSize,
                                mFmpDataBuffer,
                                ReadFlags
                                );
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_ERROR,
        "%a: %s tail Read failed at offset=%u size=%u flags=0x%x: %r\n",
        __FUNCTION__,
        FwImageProtocol->ImageName,
        ReadOffset,
        ReadSize,
        ReadFlags,
        Status
        ));
      return Status;
    }

    if (!BufferIsAllFf ((CONST UINT8 *)mFmpDataBuffer, CompareSize)) {
      *TailIsAllFf = FALSE;
      return EFI_SUCCESS;
    }

    ReadOffset += CompareSize;
    Remaining  -= CompareSize;
  }

  *TailIsAllFf = TRUE;
  return EFI_SUCCESS;
}

/**
  Compare an image's existing contents against the FW package data buffer.

  @param[in]  FwImageProtocol       FwImage protocol structure pointer
  @param[in]  Bytes                 Number of bytes to compare
  @param[in]  DataBuffer            Pointer to FW package image data buffer
  @param[in]  ReadFlags             FwImage flags for the read. See
                                    NVIDIA_FW_IMAGE_PROTOCOL.Read()
  @param[out] Match                 TRUE if image contents match DataBuffer

  @retval EFI_SUCCESS               Comparison completed successfully
  @retval Others                    An error occurred (caller may fall back to write)

**/
STATIC
EFI_STATUS
EFIAPI
CompareImageToBuffer (
  IN  NVIDIA_FW_IMAGE_PROTOCOL  *FwImageProtocol,
  IN  UINTN                     Bytes,
  IN  CONST UINT8               *DataBuffer,
  IN  UINTN                     ReadFlags,
  OUT BOOLEAN                   *Match
  )
{
  EFI_STATUS           Status;
  FW_IMAGE_ATTRIBUTES  Attributes;
  UINTN                CompareOffset;
  UINTN                Remaining;

  if ((FwImageProtocol == NULL) || (DataBuffer == NULL) || (Match == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *Match = FALSE;

  Status = FwImageProtocol->GetAttributes (FwImageProtocol, &Attributes);
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: %s GetAttributes failed: %r\n",
      __FUNCTION__,
      FwImageProtocol->ImageName,
      Status
      ));
    return Status;
  }

  CompareOffset = 0;
  Remaining     = Bytes;
  while (Remaining > 0) {
    UINTN  CompareSize;
    UINTN  ReadSize;

    CompareSize = (Remaining > mFmpDataBufferSize) ? mFmpDataBufferSize : Remaining;
    ReadSize    = ALIGN_VALUE (CompareSize, Attributes.BlockSize);

    //
    // If the block size is larger than our scratch buffer, we cannot perform
    // the comparison safely. Let caller fall back to write.
    //
    if (ReadSize > mFmpDataBufferSize) {
      DEBUG ((
        DEBUG_ERROR,
        "%a: %s compare unsupported: readSize=%u > bufSize=%u (blockSize=%u)\n",
        __FUNCTION__,
        FwImageProtocol->ImageName,
        ReadSize,
        mFmpDataBufferSize,
        Attributes.BlockSize
        ));
      return EFI_UNSUPPORTED;
    }

    Status = FwImageProtocol->Read (
                                FwImageProtocol,
                                CompareOffset,
                                ReadSize,
                                mFmpDataBuffer,
                                ReadFlags
                                );
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_ERROR,
        "%a: %s Read failed at offset=%u size=%u flags=0x%x: %r\n",
        __FUNCTION__,
        FwImageProtocol->ImageName,
        CompareOffset,
        ReadSize,
        ReadFlags,
        Status
        ));
      return Status;
    }

    if (CompareMem (mFmpDataBuffer, DataBuffer + CompareOffset, CompareSize) != 0) {
      DEBUG ((
        DEBUG_INFO,
        "%a: %s compare mismatch near offset=%u\n",
        __FUNCTION__,
        FwImageProtocol->ImageName,
        CompareOffset
        ));
      *Match = FALSE;
      return EFI_SUCCESS;
    }

    CompareOffset += CompareSize;
    Remaining     -= CompareSize;
  }

  DEBUG ((
    DEBUG_INFO,
    "%a: %s compare match\n",
    __FUNCTION__,
    FwImageProtocol->ImageName
    ));
  *Match = TRUE;
  return EFI_SUCCESS;
}

/**
  Write a buffer to a FwImage.

  @param[in]  FwImageProtocol       FwImage protocol structure pointer
  @param[in]  Bytes                 Number of bytes to write
  @param[in]  DataBuffer            Pointer to data to write
  @param[in]  Flags                 FwImage flags for the write.  See
                                    NVIDIA_FW_IMAGE_PROTOCOL.Write()

  @retval EFI_SUCCESS               The operation completed successfully
  @retval Others                    An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
WriteImageFromBuffer (
  IN  NVIDIA_FW_IMAGE_PROTOCOL  *FwImageProtocol,
  IN  UINTN                     Bytes,
  IN  CONST UINT8               *DataBuffer,
  IN  UINTN                     Flags
  )
{
  EFI_STATUS  Status;
  UINTN       WriteOffset;
  UINTN       BytesPerLoop;

  Status = EFI_SUCCESS;

  DEBUG ((
    DEBUG_VERBOSE,
    "Writing %s, bytes=%u\n",
    FwImageProtocol->ImageName,
    Bytes
    ));

  BytesPerLoop = FMP_WRITE_LOOP_SIZE;
  WriteOffset  = 0;
  while (Bytes > 0) {
    UINTN  WriteSize;

    WriteSize = (Bytes > BytesPerLoop) ? BytesPerLoop : Bytes;
    Status    = FwImageProtocol->Write (
                                   FwImageProtocol,
                                   WriteOffset,
                                   WriteSize,
                                   DataBuffer + WriteOffset,
                                   Flags
                                   );
    if (EFI_ERROR (Status)) {
      return Status;
    }

    WriteOffset += WriteSize;
    Bytes       -= WriteSize;
    ImageWriteProgress (WriteSize);
  }

  return Status;
}

/**
  Write FW package data to a FwImage.

  @param[in]  Header                Pointer to the FW package header
  @param[in]  Name                  Name of the FwImage to write
  @param[in]  Flags                 FwImage flags for the write.  See
                                    NVIDIA_FW_IMAGE_PROTOCOL.Write()

  @retval EFI_SUCCESS               The operation completed successfully
  @retval Others                    An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
WriteImage (
  IN  CONST FW_PACKAGE_HEADER  *Header,
  IN  CONST CHAR16             *Name,
  IN  UINTN                    Flags
  )
{
  CONST FW_PACKAGE_IMAGE_INFO  *PkgImageInfo;
  EFI_STATUS                   Status;
  UINTN                        ImageIndex;
  CONST UINT8                  *DataBuffer;
  NVIDIA_FW_IMAGE_PROTOCOL     *FwImageProtocol;
  UINTN                        ReadFlags;
  BOOLEAN                      Match;
  BOOLEAN                      TailAllFf;

  mDiagnosticImageName = Name;
  FwImageProtocol      = FwImageFindProtocol (Name);
  if (FwImageProtocol == NULL) {
    DEBUG ((
      DEBUG_INFO,
      "%a: couldn't find image protocol for %s\n",
      __FUNCTION__,
      Name
      ));
    return EFI_NOT_FOUND;
  }

  Status = GetPackageImageIndex (
             Header,
             Name,
             &ImageIndex
             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%s not found in package: %r\n", Name, Status));
    return Status;
  }

  PkgImageInfo = FwPackageImageInfoPtr (Header, ImageIndex);
  DataBuffer   = (CONST UINT8 *)FwPackageImageDataPtr (Header, ImageIndex);

  // Apply read-before-write optimization to regular images only (exclude GPT/mb1/pseudo)
  if (  (StrCmp (FwImageProtocol->ImageName, FW_PARTITION_UPDATE_INACTIVE_PARTITIONS) != 0)
     && (StrCmp (FwImageProtocol->ImageName, L"GPT") != 0)
     && (StrCmp (FwImageProtocol->ImageName, L"mb1") != 0))
  {
    //
    // Read-before-write optimization:
    // If the destination already matches the FW package image data, skip the write.
    //
    if (Flags & (FW_IMAGE_RW_FLAG_FORCE_PARTITION_A | FW_IMAGE_RW_FLAG_FORCE_PARTITION_B)) {
      ReadFlags = Flags & (FW_IMAGE_RW_FLAG_FORCE_PARTITION_A | FW_IMAGE_RW_FLAG_FORCE_PARTITION_B);
    } else {
      //
      // Writes default to inactive partition; compare against the same.
      //
      ReadFlags = FW_IMAGE_RW_FLAG_READ_INACTIVE_IMAGE;
    }

    Match  = FALSE;
    Status = CompareImageToBuffer (FwImageProtocol, PkgImageInfo->Bytes, DataBuffer, ReadFlags, &Match);
    if (!EFI_ERROR (Status) && Match) {
      TailAllFf = FALSE;
      Status    = CheckLastBlockTailAllFf (FwImageProtocol, PkgImageInfo->Bytes, ReadFlags, &TailAllFf);
      if (!EFI_ERROR (Status) && TailAllFf) {
        DEBUG ((
          DEBUG_INFO,
          "%a: %s image match and tail all 0xFF, skipping write\n",
          __FUNCTION__,
          Name
          ));
        //
        // Treat skipped write as completed for progress accounting.
        //
        ImageWriteProgress (PkgImageInfo->Bytes);
        return EFI_SUCCESS;
      }

      DEBUG ((
        DEBUG_INFO,
        "%a: %s image match but tail not all 0xFF (or tail check error), will write\n",
        __FUNCTION__,
        Name
        ));
      //
      // We intentionally fall back to write in this case. Ensure Status does not
      // carry a tail-check error into the generic "compare failed" message below.
      //
      Status = EFI_SUCCESS;
    }
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_INFO,
      "%a: %s compare failed (%r), falling back to write\n",
      __FUNCTION__,
      Name,
      Status
      ));
  }

  Status = WriteImageFromBuffer (
             FwImageProtocol,
             PkgImageInfo->Bytes,
             DataBuffer,
             Flags
             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to write image=%s: %r\n", Name, Status));
  }

  return Status;
}

/**
  Write FW package data to all FwImages except for special images.

  @param[in]  Header                Pointer to the FW package header
  @param[in]  MinimalUpdate         Whether to write minimal update images
  @param[in]  Flags                 FwImage flags for the write.  See
                                    NVIDIA_FW_IMAGE_PROTOCOL.Write()

  @retval EFI_SUCCESS               The operation completed successfully
  @retval Others                    An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
WriteRegularImages (
  IN  CONST FW_PACKAGE_HEADER  *Header,
  IN  BOOLEAN                  MinimalUpdate,
  IN  UINTN                    Flags
  )
{
  EFI_STATUS                Status;
  UINTN                     Index;
  UINTN                     PkgImageIndex;
  UINTN                     ImageCount;
  NVIDIA_FW_IMAGE_PROTOCOL  **FwImageProtocolArray;

  ImageCount           = FwImageGetCount ();
  FwImageProtocolArray = FwImageGetProtocolArray ();

  // Write all images except special ones that are done later
  for (Index = 0; Index < ImageCount; Index++) {
    CONST CHAR16              *ImageName;
    NVIDIA_FW_IMAGE_PROTOCOL  *FwImageProtocol;

    FwImageProtocol      = FwImageProtocolArray[Index];
    ImageName            = FwImageProtocol->ImageName;
    mDiagnosticImageName = ImageName;
    if ((!MinimalUpdate && IsSpecialImageName (ImageName)) ||
        (MinimalUpdate && NameIsInList (ImageName, MinimalUnsupportedImageNames)))
    {
      DEBUG ((DEBUG_INFO, "%a: Skipping write for partition %s\n", __FUNCTION__, ImageName));
      continue;
    }

    Status = GetPackageImageIndex (
               Header,
               ImageName,
               &PkgImageIndex
               );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_INFO, "%a: No image for partition %s: %r\n", __FUNCTION__, ImageName, Status));

      if (!MinimalUpdate && NameIsInList (ImageName, mFwImagesRequired)) {
        DEBUG ((DEBUG_ERROR, "%a: Missing required image for partition %s: %r\n", __FUNCTION__, ImageName, Status));
        return Status;
      }

      continue;
    }

    Status = WriteImage (
               Header,
               ImageName,
               Flags
               );
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  return EFI_SUCCESS;
}

/**
  Verify that a FwImage matches its FW package data.  If PcdFmpWriteVerifyImage
  is FALSE, no verification is done and EFI_SUCCESS is returned.

  @param[in]  Header                Pointer to the FW package header
  @param[in]  Name                  Name of the FwImage to verify
  @param[in]  Flags                 FwImage flags for the read.  See
                                    NVIDIA_FW_IMAGE_PROTOCOL.Read()
  @param[in]  CompareDebugLevel     Debug level for compare error message.

  @retval EFI_SUCCESS               The operation completed successfully
  @retval Others                    An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
VerifyImage (
  IN  CONST FW_PACKAGE_HEADER  *Header,
  IN  CONST CHAR16             *Name,
  IN  UINTN                    Flags,
  IN  UINTN                    CompareDebugLevel
  )
{
  NVIDIA_FW_IMAGE_PROTOCOL     *FwImageProtocol;
  CONST UINT8                  *DataBuffer;
  UINTN                        Bytes;
  UINTN                        VerifyOffset;
  EFI_STATUS                   Status;
  CONST FW_PACKAGE_IMAGE_INFO  *PkgImageInfo;
  UINTN                        ImageIndex;
  FW_IMAGE_ATTRIBUTES          ImageAttributes;

  mDiagnosticImageName = Name;
  if (!mPcdFmpWriteVerifyImage) {
    return EFI_SUCCESS;
  }

  FwImageProtocol = FwImageFindProtocol (Name);
  if (FwImageProtocol == NULL) {
    DEBUG ((
      DEBUG_INFO,
      "%a: couldn't find image protocol for %s\n",
      __FUNCTION__,
      Name
      ));
    return EFI_NOT_FOUND;
  }

  Status = FwImageProtocol->GetAttributes (FwImageProtocol, &ImageAttributes);
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "Failed to get image=%s attributes: %r\n",
      Name,
      Status
      ));
    return Status;
  }

  Status = GetPackageImageIndex (
             Header,
             Name,
             &ImageIndex
             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%s not found in package: %r\n", Name, Status));
    return Status;
  }

  PkgImageInfo = FwPackageImageInfoPtr (Header, ImageIndex);
  DataBuffer   = (CONST UINT8 *)FwPackageImageDataPtr (Header, ImageIndex);

  DEBUG ((
    DEBUG_VERBOSE,
    "Verifying %s: PkgOffset=%d, Bytes=%d\n",
    Name,
    PkgImageInfo->Offset,
    PkgImageInfo->Bytes
    ));

  VerifyOffset = 0;
  Bytes        = PkgImageInfo->Bytes;
  while (Bytes > 0) {
    UINTN  VerifySize;
    UINTN  VerifyBufferSize;

    VerifySize       = (Bytes > mFmpDataBufferSize) ? mFmpDataBufferSize : Bytes;
    VerifyBufferSize = ALIGN_VALUE (VerifySize, ImageAttributes.BlockSize);
    ASSERT (VerifyBufferSize <= mFmpDataBufferSize);

    Status = FwImageProtocol->Read (
                                FwImageProtocol,
                                VerifyOffset,
                                VerifyBufferSize,
                                mFmpDataBuffer,
                                Flags
                                );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "Failed to read image=%s: %r\n", Name, Status));
      return Status;
    }

    if (CompareMem (mFmpDataBuffer, DataBuffer + VerifyOffset, VerifySize) != 0) {
      DEBUG ((
        CompareDebugLevel,
        "Image=%s failed verify near offset=%u\n",
        Name,
        VerifyOffset
        ));
      return EFI_VOLUME_CORRUPTED;
    }

    VerifyOffset += VerifySize;
    Bytes        -= VerifySize;
    ImageVerifyProgress (VerifySize);
  }

  return Status;
}

/**
  Verify that all FwImages (except BCT) match their FW package data. If
  PcdFmpWriteVerifyImage is FALSE, no verification is done and EFI_SUCCESS
  is returned.

  @param[in]  Header                Pointer to the FW package header
  @param[in]  MinimalUpdate         Whether to verify minimal update images
  @param[in]  Flags                 FwImage flags for the verify.  See
                                    NVIDIA_FW_IMAGE_PROTOCOL.Read()

  @retval EFI_SUCCESS               The operation completed successfully
  @retval Others                    An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
VerifyAllImages (
  IN  CONST FW_PACKAGE_HEADER  *Header,
  IN  BOOLEAN                  MinimalUpdate,
  IN  UINTN                    Flags
  )
{
  EFI_STATUS                Status;
  UINTN                     Index;
  UINTN                     PkgImageIndex;
  UINTN                     ImageCount;
  NVIDIA_FW_IMAGE_PROTOCOL  **FwImageProtocolArray;

  if (!mPcdFmpWriteVerifyImage) {
    return EFI_SUCCESS;
  }

  ImageCount           = FwImageGetCount ();
  FwImageProtocolArray = FwImageGetProtocolArray ();

  for (Index = 0; Index < ImageCount; Index++) {
    CONST CHAR16              *ImageName;
    NVIDIA_FW_IMAGE_PROTOCOL  *FwImageProtocol;

    FwImageProtocol      = FwImageProtocolArray[Index];
    ImageName            = FwImageProtocol->ImageName;
    mDiagnosticImageName = ImageName;
    if (NameIsInList (ImageName, NoVerifyPartitionNames) ||
        (MinimalUpdate && NameIsInList (ImageName, MinimalUnsupportedImageNames)))
    {
      DEBUG ((DEBUG_INFO, "%a: Skipping verify for partition %s\n", __FUNCTION__, ImageName));
      continue;
    }

    Status = GetPackageImageIndex (
               Header,
               ImageName,
               &PkgImageIndex
               );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_INFO, "%a: No image for partition %s: %r\n", __FUNCTION__, ImageName, Status));

      if (!MinimalUpdate && NameIsInList (ImageName, mFwImagesRequired)) {
        DEBUG ((DEBUG_ERROR, "%a: Missing required image for partition %s: %r\n", __FUNCTION__, ImageName, Status));
        return Status;
      }

      continue;
    }

    Status = VerifyImage (
               Header,
               ImageName,
               Flags,
               DEBUG_ERROR
               );
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  return EFI_SUCCESS;
}

/**
  Invalidate the contents of an FwImage by writing the first
  FMP_DATA_BUFFER_SIZE bytes to 0xff.

  @param[in]  Name                  Name of the FwImage to verify
  @param[in]  Flags                 FwImage flags for the write.  See
                                    NVIDIA_FW_IMAGE_PROTOCOL.Write()

  @retval EFI_SUCCESS               The operation completed successfully
  @retval Others                    An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
InvalidateImage (
  IN  CONST CHAR16  *Name,
  IN  UINTN         Flags
  )
{
  NVIDIA_FW_IMAGE_PROTOCOL  *FwImageProtocol;
  FW_IMAGE_ATTRIBUTES       Attributes;
  EFI_STATUS                Status;
  UINTN                     Bytes;

  mDiagnosticImageName = Name;
  FwImageProtocol      = FwImageFindProtocol (Name);
  if (FwImageProtocol == NULL) {
    DEBUG ((
      DEBUG_INFO,
      "%a: couldn't find image protocol for %s\n",
      __FUNCTION__,
      Name
      ));
    return EFI_NOT_FOUND;
  }

  Status = FwImageProtocol->GetAttributes (FwImageProtocol, &Attributes);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Bytes = MIN (Attributes.WriteBytes, mFmpDataBufferSize);
  SetMem (mFmpDataBuffer, Bytes, 0xff);

  mTotalBytesToFlash += Bytes;
  return WriteImageFromBuffer (
           FwImageProtocol,
           Bytes,
           (UINT8 *)mFmpDataBuffer,
           Flags
           );
}

/**
  Update the BR-BCT backup partition if package has data

  @param[in]  Header                Pointer to the FW package header

  @retval EFI_SUCCESS               The operation completed successfully
  @retval Others                    An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
UpdateBctBackupPartition (
  IN  CONST FW_PACKAGE_HEADER  *Header
  )
{
  EFI_STATUS                   Status;
  UINTN                        ImageIndex;
  CONST VOID                   *DataBuffer;
  CONST FW_PACKAGE_IMAGE_INFO  *PkgImageInfo;

  Status = GetPackageImageIndex (Header, BR_BCT_BACKUP_PARTITION_NAME, &ImageIndex);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "%s not found in package: %r\n", BR_BCT_BACKUP_PARTITION_NAME, Status));
    return EFI_SUCCESS;
  }

  PkgImageInfo = FwPackageImageInfoPtr (Header, ImageIndex);
  DataBuffer   = FwPackageImageDataPtr (Header, ImageIndex);

  Status = mBrBctUpdateProtocol->UpdateBackupPartition (
                                   mBrBctUpdateProtocol,
                                   DataBuffer
                                   );
  return Status;
}

/**
  Write and verify FwImage(s) from a minimal FW package/capsule for advanced developers.

  Requires FMP_CAPSULE_SINGLE_PARTITION_CHAIN_VARIABLE (0=A, 1=B).
  For single image capsule, PcdFmpSingleImageUpdate must be TRUE.
  For more than one image, PcdFmpMultiImageMinimalUpdate must be TRUE.
  Image names allowed on the minimal path are enforced in FmpTegraCheckImage.

  @param[in]  Header                Pointer to the FW package header

  @retval EFI_SUCCESS               The operation completed successfully
  @retval Others                    An error occurred

**/
STATIC
EFI_STATUS
EFIAPI
FmpTegraSetMinimalImages (
  IN  CONST FW_PACKAGE_HEADER  *Header,
  OUT UINT32                   *TargetBootChain
  )
{
  EFI_STATUS  Status;
  UINT8       BootChain;
  UINTN       WriteFlag;
  UINTN       VariableSize;

  if (TargetBootChain == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  VariableSize = sizeof (BootChain);
  Status       = gRT->GetVariable (
                        FMP_CAPSULE_SINGLE_PARTITION_CHAIN_VARIABLE,
                        &gNVIDIAPublicVariableGuid,
                        NULL,
                        &VariableSize,
                        &BootChain
                        );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Error getting single partition chain: %r\n",
      __FUNCTION__,
      Status
      ));
    return Status;
  }

  // Determine A/B write flag
  switch (BootChain) {
    case BOOT_CHAIN_A:
      WriteFlag = FW_IMAGE_RW_FLAG_FORCE_PARTITION_A;
      break;
    case BOOT_CHAIN_B:
      WriteFlag = FW_IMAGE_RW_FLAG_FORCE_PARTITION_B;
      break;
    default:
      DEBUG ((
        DEBUG_ERROR,
        "%a: Invalid Boot Chain=%u\n",
        __FUNCTION__,
        BootChain
        ));
      return EFI_UNSUPPORTED;
  }

  *TargetBootChain = BootChain;

  DEBUG ((
    DEBUG_INFO,
    "%a: minimal update images=%u\n",
    __FUNCTION__,
    Header->ImageCount
    ));

  Status = WriteRegularImages (Header, TRUE, WriteFlag);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  SetImageProgress (FMP_PROGRESS_WRITE_IMAGES);

  Status = VerifyAllImages (Header, TRUE, WriteFlag);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  SetImageProgress (FMP_PROGRESS_VERIFY_IMAGES);

  // delete the single partition chain variable
  Status = gRT->SetVariable (
                  FMP_CAPSULE_SINGLE_PARTITION_CHAIN_VARIABLE,
                  &gNVIDIAPublicVariableGuid,
                  EFI_VARIABLE_BOOTSERVICE_ACCESS |
                  EFI_VARIABLE_RUNTIME_ACCESS |
                  EFI_VARIABLE_NON_VOLATILE,
                  0,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Error deleting single partition chain: %r\n",
      __FUNCTION__,
      Status
      ));
  }

  return EFI_SUCCESS;
}

STATIC
UINTN
EFIAPI
FmpTegraGetTotalBytesToFlash (
  IN  CONST FW_PACKAGE_HEADER  *Header
  )
{
  UINTN                        Index;
  UINTN                        TotalBytesToFlash;
  CONST FW_PACKAGE_IMAGE_INFO  *ImageInfo;

  TotalBytesToFlash = 0;
  for (Index = 0; Index < Header->ImageCount; Index++) {
    ImageInfo = FwPackageImageInfoPtr (Header, Index);
    if (!FwPackageUpdateModeIsOk (ImageInfo, mIsProductionFused)) {
      continue;
    }

    TotalBytesToFlash += ImageInfo->Bytes;
  }

  return TotalBytesToFlash;
}

EFI_STATUS
EFIAPI
FmpTegraCheckImage (
  IN  CONST VOID  *Image,
  IN  UINTN       ImageSize,
  OUT UINT32      *ImageUpdatable,
  OUT UINT32      *LastAttemptStatus
  )
{
  CONST FW_PACKAGE_HEADER            *Header;
  CONST CHAR16                       *ImageName;
  EFI_STATUS                         Status;
  EFI_STATUS                         ReturnStatus;
  UINTN                              Index;
  UINTN                              ImageCount;
  NVIDIA_FW_IMAGE_PROTOCOL           **FwImageProtocolArray;
  CONST FW_PACKAGE_IMAGE_INFO        *PkgImageInfo;
  FW_PACKAGE_IMAGE_MATCH_INFO        MatchInfo;
  CONST FW_PACKAGE_IMAGE_MATCH_INFO  *FailedMatchInfo;
  BOOLEAN                            Canceled;
  NVIDIA_FW_IMAGE_PROTOCOL           *FwImageProtocol;
  UINTN                              GptImageIndex;
  BOOLEAN                            MinimalUpdate;

  DEBUG ((
    DEBUG_INFO,
    "%a: Image=0x%p ImageSize=%u\n",
    __FUNCTION__,
    Image,
    ImageSize
    ));

  if ((ImageUpdatable == NULL) || (LastAttemptStatus == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *ImageUpdatable = IMAGE_UPDATABLE_INVALID;
  ImageName       = NULL;
  ReturnStatus    = EFI_ABORTED;
  FailedMatchInfo = NULL;

  if (Image == NULL) {
    *LastAttemptStatus = LAS_ERROR_BAD_IMAGE_POINTER;
    Status             = EFI_INVALID_PARAMETER;
    ReturnStatus       = Status;
    goto Error;
  }

  if (!mFmpLibInitialized) {
    *LastAttemptStatus = LAS_ERROR_FMP_LIB_UNINITIALIZED;
    Status             = EFI_NOT_READY;
    ReturnStatus       = Status;
    goto Error;
  }

  Status = mBootChainProtocol->CheckAndCancelUpdate (mBootChainProtocol, &Canceled);
  if (EFI_ERROR (Status) || Canceled) {
    *LastAttemptStatus = LAS_ERROR_BOOT_CHAIN_UPDATE_CANCELED;
    if (!EFI_ERROR (Status)) {
      Status = EFI_ABORTED;
    }

    goto Error;
  }

  Header = (CONST FW_PACKAGE_HEADER *)Image;

  Status = FwPackageValidateHeader (Header);
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "Update package header failed validation: %r\n",
      Status
      ));
    *LastAttemptStatus = LAS_ERROR_INVALID_PACKAGE_HEADER;
    goto Error;
  }

  if (Header->Type != FW_PACKAGE_TYPE_FW) {
    DEBUG ((DEBUG_ERROR, "Package type=%u not supported!\n", Header->Type));
    *LastAttemptStatus = LAS_ERROR_UNSUPPORTED_PACKAGE_TYPE;
    Status             = EFI_UNSUPPORTED;
    goto Error;
  }

  Status = FwPackageValidateImageInfoArray (Header);
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "Update package image info array invalid: %r\n",
      Status
      ));
    *LastAttemptStatus = LAS_ERROR_INVALID_PACKAGE_IMAGE_INFO_ARRAY;
    ReturnStatus       = Status;
    goto Error;
  }

  // Detect development minimal capsule: single-image or multi-image
  MinimalUpdate = FALSE;
  if (Header->ImageCount == 1) {
    if (!mPcdFmpSingleImageUpdate && !PcdGetBool (PcdFmpMultiImageMinimalUpdate)) {
      DEBUG ((DEBUG_ERROR, "%a: minimal update PCD not set\n", __FUNCTION__));
      *LastAttemptStatus = LAS_ERROR_SINGLE_IMAGE_NOT_SUPPORTED;
      Status             = EFI_UNSUPPORTED;
      ReturnStatus       = Status;
      goto Error;
    }

    MinimalUpdate = TRUE;
  } else if (PcdGetBool (PcdFmpMultiImageMinimalUpdate)) {
    MinimalUpdate = TRUE;
  }

  if (MinimalUpdate) {
    DEBUG ((DEBUG_INFO, "%a: handling minimal update for %u images\n", __FUNCTION__, Header->ImageCount));
  }

  // If supported, update inactive FwPartition meta-data by writing capsule
  // GPT data to pseudo-image if GPT image data is present in package.
  if (!MinimalUpdate &&
      (FwImageFindProtocol (FW_PARTITION_UPDATE_INACTIVE_PARTITIONS) != NULL) &&
      !EFI_ERROR (GetPackageImageIndex (Header, L"GPT", &GptImageIndex)))
  {
    ImageName = FW_PARTITION_UPDATE_INACTIVE_PARTITIONS;
    Status    = WriteImage (
                  Header,
                  ImageName,
                  FW_IMAGE_RW_FLAG_NONE
                  );
    if (EFI_ERROR (Status)) {
      *LastAttemptStatus = LAS_ERROR_GPT_METADATA_UPDATE_FAILED;
      goto Error;
    }
  }

  ImageCount           = FwImageGetCount ();
  FwImageProtocolArray = FwImageGetProtocolArray ();
  for (Index = 0; Index < ImageCount; Index++) {
    UINTN                PkgImageIndex;
    FW_IMAGE_ATTRIBUTES  ImageAttributes;

    FwImageProtocol = FwImageProtocolArray[Index];
    ImageName       = FwImageProtocol->ImageName;

    Status = GetPackageImageIndexWithMatchInfo (
               Header,
               ImageName,
               &PkgImageIndex,
               &MatchInfo
               );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_INFO, "%a: No image for partition %s: %r\n", __FUNCTION__, ImageName, Status));

      if (!MinimalUpdate && NameIsInList (ImageName, mFwImagesRequired)) {
        DEBUG ((DEBUG_ERROR, "%a: Missing required image for partition %s (%u): %r\n", __FUNCTION__, ImageName, MatchInfo.Result, Status));
        switch (MatchInfo.Result) {
          case FwPackageImageMatchUpdateModeMismatch:
            *LastAttemptStatus = LAS_ERROR_IMAGE_UPDATE_MODE_MISMATCH;
            break;
          case FwPackageImageMatchTnSpecMismatch:
            *LastAttemptStatus = LAS_ERROR_IMAGE_TNSPEC_MISMATCH;
            break;
          case FwPackageImageMatchTnSpecInvalid:
            *LastAttemptStatus = LAS_ERROR_IMAGE_TNSPEC_INVALID;
            break;
          case FwPackageImageMatchNameNotFound:
          default:
            *LastAttemptStatus = LAS_ERROR_IMAGE_NOT_IN_PACKAGE;
            break;
        }

        FailedMatchInfo = &MatchInfo;
        goto Error;
      }

      continue;
    }

    if (MinimalUpdate && NameIsInList (ImageName, MinimalUnsupportedImageNames)) {
      DEBUG ((DEBUG_INFO, "%a: minimal update not supported for image %s\n", __FUNCTION__, ImageName));
      continue;
    }

    PkgImageInfo = FwPackageImageInfoPtr (Header, PkgImageIndex);
    Status       = FwImageProtocol->GetAttributes (FwImageProtocol, &ImageAttributes);
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_ERROR,
        "Error getting attributes for image %s: %r\n",
        ImageName,
        Status
        ));
      *LastAttemptStatus = LAS_ERROR_IMAGE_ATTRIBUTES_ERROR;
      goto Error;
    }

    if (PkgImageInfo->Bytes > ImageAttributes.WriteBytes) {
      DEBUG ((
        DEBUG_ERROR,
        "Package image %s is bigger than partition: %u > %u\n",
        ImageName,
        PkgImageInfo->Bytes,
        ImageAttributes.WriteBytes
        ));
      *LastAttemptStatus = LAS_ERROR_IMAGE_TOO_BIG;
      Status             = EFI_BAD_BUFFER_SIZE;
      goto Error;
    }

    if (((CONST UINT8 *)FwPackageImageDataPtr (Header, PkgImageIndex) +
         PkgImageInfo->Bytes) > ((CONST UINT8 *)Image + ImageSize))
    {
      DEBUG ((
        DEBUG_ERROR,
        "Package image %s goes beyond end of capsule!\n",
        ImageName
        ));
      *LastAttemptStatus = LAS_ERROR_PACKAGE_SIZE_ERROR;
      Status             = EFI_BAD_BUFFER_SIZE;
      goto Error;
    }
  }

  // Check that every required image has a protocol
  if (!MinimalUpdate) {
    for (Index = 0; Index < mFwImagesRequiredCount; Index++) {
      ImageName       = mFwImagesRequired[Index];
      FwImageProtocol = FwImageFindProtocol (ImageName);
      if (FwImageProtocol == NULL) {
        DEBUG ((DEBUG_ERROR, "%a: no protocol for %s\n", __FUNCTION__, ImageName));
        *LastAttemptStatus = LAS_ERROR_NO_PROTOCOL_FOR_IMAGE;
        Status             = EFI_NOT_FOUND;
        goto Error;
      }
    }
  }

  *LastAttemptStatus = LAST_ATTEMPT_STATUS_SUCCESS;
  *ImageUpdatable    = IMAGE_UPDATABLE_VALID;
  RecordFmpDiagnostic (
    TRUE,
    NULL,
    EFI_SUCCESS,
    *LastAttemptStatus,
    NULL,
    Image,
    ImageSize,
    NULL
    );

  return EFI_SUCCESS;

Error:
  RecordFmpDiagnostic (
    TRUE,
    ImageName,
    Status,
    *LastAttemptStatus,
    FailedMatchInfo,
    Image,
    ImageSize,
    NULL
    );
  return ReturnStatus;
}

EFI_STATUS
EFIAPI
FmpTegraSetImage (
  IN  CONST VOID *Image,
  IN  UINTN ImageSize,
  IN  CONST VOID *VendorCode, OPTIONAL
  IN  EFI_FIRMWARE_MANAGEMENT_UPDATE_IMAGE_PROGRESS  Progress, OPTIONAL
  IN  UINT32                                         CapsuleFwVersion,
  OUT CHAR16                                         **AbortReason,
  OUT UINT32                                         *LastAttemptStatus
  )
{
  CONST FW_PACKAGE_HEADER  *Header;
  CONST CHAR16             *FailedImage;
  EFI_STATUS               Status;
  EFI_STATUS               ReturnStatus;
  BOOLEAN                  GptUpdate;
  UINTN                    GptImageIndex;
  UINT32                   TargetBootChain;
  BOOLEAN                  TargetBootChainValid;

  DEBUG ((
    DEBUG_INFO,
    "%a: Image=0x%p, ImageSize=%u Version=0x%x\n",
    __FUNCTION__,
    Image,
    ImageSize,
    CapsuleFwVersion
    ));

  if (LastAttemptStatus == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  mLastDisplayedCompletion = 0;

  FailedImage          = NULL;
  ReturnStatus         = EFI_ABORTED;
  TargetBootChain      = MAX_UINT32;
  TargetBootChainValid = FALSE;

  if (Image == NULL) {
    *LastAttemptStatus = LAS_ERROR_BAD_IMAGE_POINTER;
    Status             = EFI_INVALID_PARAMETER;
    ReturnStatus       = Status;
    goto Error;
  }

  if (!mFmpLibInitialized) {
    *LastAttemptStatus = LAS_ERROR_FMP_LIB_UNINITIALIZED;
    Status             = EFI_NOT_READY;
    ReturnStatus       = Status;
    goto Error;
  }

  Header               = (CONST FW_PACKAGE_HEADER *)Image;
  mDiagnosticImageName = NULL;
  mTotalBytesFlashed   = 0;
  mTotalBytesVerified  = 0;
  mCurrentCompletion   = 0;

  // Ignore Progress function parameter since it is a null implementation
  // when UpdateCapsule() is the caller.  Use our UpdateProgress() instead.
  mProgress = UpdateProgress;

  SetImageProgress (FMP_PROGRESS_CHECK_IMAGE);

  mTotalBytesToFlash  = FmpTegraGetTotalBytesToFlash (Header);
  mTotalBytesToVerify = (mPcdFmpWriteVerifyImage) ? mTotalBytesToFlash : 0;

  // Development minimal capsule: single-image, or multi-image when PcdFmpMultiImageMinimalUpdate is TRUE
  if (((Header->ImageCount == 1) && mPcdFmpSingleImageUpdate) ||
      PcdGetBool (PcdFmpMultiImageMinimalUpdate))
  {
    mDiagnosticImageName = NULL;
    Status               = FmpTegraSetMinimalImages (Header, &TargetBootChain);
    TargetBootChainValid = (TargetBootChain < BOOT_CHAIN_COUNT);
    if (EFI_ERROR (Status)) {
      *LastAttemptStatus = LAS_ERROR_SET_SINGLE_IMAGE_FAILED;
      FailedImage        = mDiagnosticImageName;
      goto Error;
    }

    goto Done;
  }

  // Perform full FW update sequence
  DEBUG ((
    DEBUG_INFO,
    "%a: Starting FW update sequence, images=%u, bytes=%u\n",
    __FUNCTION__,
    FwImageGetCount (),
    mTotalBytesToFlash
    ));

  TargetBootChain      = OTHER_BOOT_CHAIN (mActiveBootChain);
  TargetBootChainValid = TRUE;

  Status = SetInactiveBootChainStatus (FALSE);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Set inactive chain bad failed: %r\n", __FUNCTION__, Status));
    *LastAttemptStatus = LAS_ERROR_SET_INACTIVE_BOOT_CHAIN_BAD_FAILED;
    goto Error;
  }

  // detect optional GPT update
  GptUpdate = FALSE;
  if ((FwImageFindProtocol (FW_PARTITION_UPDATE_INACTIVE_PARTITIONS) != NULL) &&
      !EFI_ERROR (GetPackageImageIndex (Header, L"GPT", &GptImageIndex)))
  {
    Status = VerifyImage (
               Header,
               L"GPT",
               FW_IMAGE_RW_FLAG_READ_INACTIVE_IMAGE,
               DEBUG_INFO
               );
    if ((Status != EFI_VOLUME_CORRUPTED) && (Status != EFI_SUCCESS)) {
      DEBUG ((DEBUG_ERROR, "%a: error verifying GPT: %r\n", __FUNCTION__, Status));
      *LastAttemptStatus = LAS_ERROR_GPT_VERIFY_FAILED;
      FailedImage        = L"GPT";
      goto Error;
    }

    GptUpdate = (Status != EFI_SUCCESS);
  }

  if (GptUpdate) {
    Status = InvalidateImage (L"GPT", FW_IMAGE_RW_FLAG_NONE);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "Invalidate GPT failed: %r\n", Status));
      *LastAttemptStatus = LAS_ERROR_GPT_INVALIDATE_FAILED;
      FailedImage        = L"GPT";
      goto Error;
    }
  }

  Status = InvalidateImage (L"mb1", FW_IMAGE_RW_FLAG_NONE);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Invalidate mb1 failed: %r\n", Status));
    *LastAttemptStatus = LAS_ERROR_MB1_INVALIDATE_ERROR;
    FailedImage        = L"mb1";
    goto Error;
  }

  mDiagnosticImageName = NULL;
  Status               = WriteRegularImages (Header, FALSE, FW_IMAGE_RW_FLAG_NONE);
  if (EFI_ERROR (Status)) {
    *LastAttemptStatus = LAS_ERROR_WRITE_IMAGES_FAILED;
    FailedImage        = mDiagnosticImageName;
    goto Error;
  }

  Status = WriteImage (Header, L"mb1", FW_IMAGE_RW_FLAG_NONE);
  if (EFI_ERROR (Status)) {
    *LastAttemptStatus = LAS_ERROR_MB1_WRITE_ERROR;
    FailedImage        = L"mb1";
    goto Error;
  }

  if (GptUpdate) {
    Status = WriteImage (Header, L"GPT", FW_IMAGE_RW_FLAG_NONE);
    if (EFI_ERROR (Status)) {
      *LastAttemptStatus = LAS_ERROR_GPT_WRITE_FAILED;
      FailedImage        = L"GPT";
      goto Error;
    }

    DEBUG ((DEBUG_INFO, "\n%a: Chain %u GPT updated\n", __FUNCTION__, OTHER_BOOT_CHAIN (mActiveBootChain)));
  }

  SetImageProgress (FMP_PROGRESS_WRITE_IMAGES);

  mDiagnosticImageName = NULL;
  Status               = VerifyAllImages (Header, FALSE, FW_IMAGE_RW_FLAG_READ_INACTIVE_IMAGE);
  if (EFI_ERROR (Status)) {
    *LastAttemptStatus = LAS_ERROR_VERIFY_IMAGES_FAILED;
    FailedImage        = mDiagnosticImageName;
    goto Error;
  }

  SetImageProgress (FMP_PROGRESS_VERIFY_IMAGES);

  Status = UpdateBctBackupPartition (Header);
  if (EFI_ERROR (Status)) {
    *LastAttemptStatus = LAS_ERROR_UPDATE_BCT_BACKUP_PARTITION_FAILED;
    FailedImage        = BR_BCT_BACKUP_PARTITION_NAME;
    goto Error;
  }

  Status = mBrBctUpdateProtocol->UpdateFwChain (
                                   mBrBctUpdateProtocol,
                                   OTHER_BOOT_CHAIN (mActiveBootChain)
                                   );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Update BCT failed: %r\n", Status));
    *LastAttemptStatus = LAS_ERROR_BCT_UPDATE_FAILED;
    FailedImage        = L"BCT";
    goto Error;
  }

  Status = SetInactiveBootChainStatus (TRUE);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Set inactive chain good failed: %r\n", __FUNCTION__, Status));
    *LastAttemptStatus = LAS_ERROR_SET_INACTIVE_BOOT_CHAIN_GOOD_FAILED;
    goto Error;
  }

Done:
  SetImageProgress (FMP_PROGRESS_UPDATE_BCT);
  *LastAttemptStatus = LAST_ATTEMPT_STATUS_SUCCESS;
  RecordFmpDiagnostic (
    FALSE,
    NULL,
    EFI_SUCCESS,
    *LastAttemptStatus,
    NULL,
    Image,
    ImageSize,
    TargetBootChainValid ? &TargetBootChain : NULL
    );

  DEBUG ((DEBUG_INFO, "%a: exit success\n", __FUNCTION__));
  return EFI_SUCCESS;

Error:
  RecordFmpDiagnostic (
    FALSE,
    FailedImage,
    Status,
    *LastAttemptStatus,
    NULL,
    Image,
    ImageSize,
    TargetBootChainValid ? &TargetBootChain : NULL
    );
  return ReturnStatus;
}

/**
  Install FMP by calling installer function.

  @return None

**/
VOID
EFIAPI
FmpDeviceInstallFmp (
  VOID
  )
{
  EFI_STATUS  Status;

  if (mInstaller == NULL) {
    DEBUG ((DEBUG_INFO, "%a: no installer\n", __FUNCTION__));
    return;
  }

  DEBUG ((DEBUG_INFO, "%a: installing FMP\n", __FUNCTION__));

  Status = mInstaller (mImageHandle);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: FMP installer failed: %r\n", __FUNCTION__, Status));
  }

  mInstaller = NULL;
}

/**
  Callback when FMP version is ready.

  @param[in]  Status  Status of FMP version

  @return None

**/
VOID
EFIAPI
FmpDeviceVersionCallback (
  EFI_STATUS  Status
  )
{
  if (EFI_ERROR (Status)) {
    mFmpLibInitializeFailed = TRUE;
  } else {
    mFmpLibInitialized = TRUE;
  }

  FmpDeviceInstallFmp ();
}

EFI_STATUS
EFIAPI
FmpTegraRegisterInstaller (
  IN FMP_DEVICE_LIB_REGISTER_FMP_INSTALLER  Function
  )
{
  if (mFmpLibInitializeFailed || mFmpLibInitialized) {
    DEBUG ((DEBUG_INFO, "%a: init fail=%u complete=%u\n", __FUNCTION__, mFmpLibInitializeFailed, mFmpLibInitialized));
    return EFI_UNSUPPORTED;
  }

  DEBUG ((DEBUG_INFO, "%a: uninitialized, waiting\n", __FUNCTION__));
  mInstaller = Function;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
FmpTegraRegisterUninstaller (
  IN FMP_DEVICE_LIB_REGISTER_FMP_UNINSTALLER  Function
  )
{
  if (mFmpLibInitializeFailed || mFmpLibInitialized) {
    return EFI_UNSUPPORTED;
  }

  return EFI_SUCCESS;
}

/**
  FmpDeviceLib constructor.

  @param[in]  ImageHandle       Image handle
  @param[in]  SystemTable       Pointer to system table

  @retval EFI_SUCCESS           Initialization successful
  @retval others                Error occurred

**/
EFI_STATUS
EFIAPI
FmpDeviceLibConstructor (
  IN  EFI_HANDLE        ImageHandle,
  IN  EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  VOID        *Hob;

  mImageHandle = ImageHandle;

  FmpParamLibInit ();

  mPcdFmpWriteVerifyImage  = PcdGetBool (PcdFmpWriteVerifyImage);
  mPcdFmpSingleImageUpdate = PcdGetBool (PcdFmpSingleImageUpdate);

  mFmpDataBufferSize = FMP_DATA_BUFFER_SIZE;
  mFmpDataBuffer     = AllocateRuntimeZeroPool (mFmpDataBufferSize);
  if (mFmpDataBuffer == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: data buffer alloc failed\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto Done;
  }

  Hob = GetFirstGuidHob (&gNVIDIAPlatformResourceDataGuid);
  if ((Hob != NULL) &&
      (GET_GUID_HOB_DATA_SIZE (Hob) == sizeof (TEGRA_PLATFORM_RESOURCE_INFO)))
  {
    mActiveBootChain = ((TEGRA_PLATFORM_RESOURCE_INFO *)GET_GUID_HOB_DATA (Hob))->ActiveBootChain;
  } else {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Error getting active boot chain\n",
      __FUNCTION__
      ));
    Status = EFI_NOT_FOUND;
    goto Done;
  }

  Status = gBS->LocateProtocol (
                  &gNVIDIABrBctUpdateProtocolGuid,
                  NULL,
                  (VOID **)&mBrBctUpdateProtocol
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "BrBctUpdate Protocol Guid=%g not found: %r\n",
      &gNVIDIABrBctUpdateProtocolGuid,
      Status
      ));
    goto Done;
  }

  Status = gBS->LocateProtocol (
                  &gNVIDIABootChainProtocolGuid,
                  NULL,
                  (VOID **)&mBootChainProtocol
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "BootChain Protocol Guid=%g not found: %r\n",
      &gNVIDIABootChainProtocolGuid,
      Status
      ));
    goto Done;
  }

  Status = GetFuseSettings ();
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Error getting fuse settings: %r\n",
      __FUNCTION__,
      Status
      ));
    goto Done;
  }

  Status = GetTnSpec ();
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Error getting TnSpec: %r\n",
      __FUNCTION__,
      Status
      ));
    goto Done;
  }

  mFwImagesRequired = FwImageGetRequiredList (TegraGetChipID (), &mFwImagesRequiredCount);
  Status            = FmpVersionLibInit (mActiveBootChain, FmpDeviceVersionCallback);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: FMP version lib init failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

  Status = EFI_SUCCESS;

Done:
  if (EFI_ERROR (Status)) {
    if (mFmpDataBuffer != NULL) {
      FreePool (mFmpDataBuffer);
      mFmpDataBuffer = NULL;
    }

    if (mAddressChangeEvent != NULL) {
      gBS->CloseEvent (mAddressChangeEvent);
      mAddressChangeEvent = NULL;
    }

    if (mPlatformCompatSpec != NULL) {
      FreePool (mPlatformCompatSpec);
      mPlatformCompatSpec = NULL;
    }

    if (mPlatformSpec != NULL) {
      FreePool (mPlatformSpec);
      mPlatformSpec = NULL;
    }

    mFmpDataBufferSize      = 0;
    mBrBctUpdateProtocol    = NULL;
    mBootChainProtocol      = NULL;
    mActiveBootChain        = MAX_UINT32;
    mFmpLibInitializeFailed = TRUE;
  }

  // mFmpLibInitialized flag inibits API if there was an error
  return EFI_SUCCESS;
}
