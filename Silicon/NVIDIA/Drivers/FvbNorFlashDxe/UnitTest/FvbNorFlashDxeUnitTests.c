/** @file

  Host-based unit tests for FvbNorFlashDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <PiDxe.h>
#include <Uefi.h>
#include <Guid/EventGroup.h>
#include <Guid/NvVarStoreFormatted.h>
#include <Guid/RtPropertiesTable.h>
#include <Guid/SystemNvDataGuid.h>
#include <Guid/VariableFormat.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/BootChainInfoLib.h>
#include <Library/DebugLib.h>
#include <Library/GptLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/UnitTestLib.h>
#include <Protocol/FirmwareVolumeBlock.h>
#include <Protocol/NorFlash.h>

#include "../FvbPrivate.h"

#define UNIT_TEST_NAME               "FvbNorFlashDxe Unit Tests"
#define UNIT_TEST_VERSION            "1.0"
#define TEST_BLOCK_SIZE              0x100
#define TEST_BLOCK_COUNT             4
#define TEST_PARTITION_OFFSET        TEST_BLOCK_SIZE
#define TEST_PARTITION_SIZE          (TEST_BLOCK_SIZE * TEST_BLOCK_COUNT)
#define TEST_FLASH_SIZE              (TEST_PARTITION_OFFSET + TEST_PARTITION_SIZE + TEST_BLOCK_SIZE)
#define TEST_HEADER_ATTRIBUTES       0x7BU
#define TEST_DEFAULT_FVB_ATTRIBUTES  ( \
          EFI_FVB2_READ_ENABLED_CAP | \
          EFI_FVB2_READ_STATUS | \
          EFI_FVB2_STICKY_WRITE | \
          EFI_FVB2_ERASE_POLARITY | \
          EFI_FVB2_WRITE_STATUS | \
          EFI_FVB2_WRITE_ENABLED_CAP \
          )

STATIC NVIDIA_FVB_PRIVATE_DATA    mPrivate;
STATIC NVIDIA_NOR_FLASH_PROTOCOL  mNorFlash;
STATIC UINT8                      mFlash[TEST_FLASH_SIZE];
STATIC UINT8                      mPartition[TEST_PARTITION_SIZE];
STATIC UINT8                      mBuffer[TEST_BLOCK_SIZE * 2];
STATIC UINTN                      mReadCallCount;
STATIC UINTN                      mWriteCallCount;
STATIC UINTN                      mEraseCallCount;
STATIC UINT32                     mLastReadOffset;
STATIC UINT32                     mLastReadSize;
STATIC UINT32                     mLastWriteOffset;
STATIC UINT32                     mLastWriteSize;
STATIC UINT32                     mLastEraseLba;
STATIC UINT32                     mLastEraseCount;
STATIC EFI_STATUS                 mReadStatus;
STATIC EFI_STATUS                 mWriteStatus;
STATIC EFI_STATUS                 mEraseStatus;

STATIC
UINT32
UnitTestPcdGet32_PcdFlashNvStorageVariableSize (
  VOID
  )
{
  return TEST_PARTITION_SIZE;
}

STATIC
UINT32
UnitTestPcdGet32_PcdFlashNvStorageFtwSpareSize (
  VOID
  )
{
  return TEST_PARTITION_SIZE;
}

STATIC
UINT32
UnitTestPcdGet32_PcdVariableRtProperties (
  VOID
  )
{
  return 0;
}

STATIC
BOOLEAN
UnitTestPcdGetBool_PcdEmuVariableNvModeEnable (
  VOID
  )
{
  return FALSE;
}

STATIC
RETURN_STATUS
UnitTestPcdSet32S (
  IN UINT32  Value
  )
{
  return RETURN_SUCCESS;
}

STATIC
RETURN_STATUS
UnitTestPcdSet64S (
  IN UINT64  Value
  )
{
  return RETURN_SUCCESS;
}

#undef PcdGet32
#define PcdGet32(TokenName)  UnitTestPcdGet32_##TokenName ()

#undef PcdGetBool
#define PcdGetBool(TokenName)  UnitTestPcdGetBool_##TokenName ()

#undef PcdSet32S
#define PcdSet32S(TokenName, Value)  UnitTestPcdSet32S (Value)

#undef PcdSet64S
#define PcdSet64S(TokenName, Value)  UnitTestPcdSet64S (Value)

#undef STATIC
#define STATIC
#include "../FvbDxe.c"
#undef STATIC
#define STATIC  static

STATIC
VOID
SetBufferPattern (
  IN OUT UINT8  *Buffer,
  IN     UINTN  Size,
  IN     UINT8  Seed
  )
{
  UINTN  Index;

  for (Index = 0; Index < Size; Index++) {
    Buffer[Index] = (UINT8)(Seed + Index);
  }
}

STATIC
EFI_STATUS
EFIAPI
UnitTestNorFlashGetAttributes (
  IN  NVIDIA_NOR_FLASH_PROTOCOL  *This,
  OUT NOR_FLASH_ATTRIBUTES       *Attributes
  )
{
  if ((This == NULL) || (Attributes == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Attributes->MemoryDensity               = TEST_FLASH_SIZE;
  Attributes->BlockSize                   = TEST_BLOCK_SIZE;
  Attributes->ProgramFirstByteTimeUs      = 0;
  Attributes->ProgramAdditionalByteTimeUs = 0;
  Attributes->ProgramPageTimeUs           = 0;
  Attributes->ProgramPageSize             = TEST_BLOCK_SIZE;
  Attributes->ProgramMaxTimeMultiplier    = 0;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestNorFlashRead (
  IN  NVIDIA_NOR_FLASH_PROTOCOL  *This,
  IN  UINT32                     Offset,
  IN  UINT32                     Size,
  OUT VOID                       *Buffer
  )
{
  mReadCallCount++;
  mLastReadOffset = Offset;
  mLastReadSize   = Size;

  if ((This == NULL) || (Buffer == NULL) || (Offset > TEST_FLASH_SIZE) || (Size > (TEST_FLASH_SIZE - Offset))) {
    return EFI_INVALID_PARAMETER;
  }

  if (EFI_ERROR (mReadStatus)) {
    return mReadStatus;
  }

  CopyMem (Buffer, mFlash + Offset, Size);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestNorFlashWrite (
  IN NVIDIA_NOR_FLASH_PROTOCOL  *This,
  IN UINT32                     Offset,
  IN UINT32                     Size,
  IN VOID                       *Buffer
  )
{
  mWriteCallCount++;
  mLastWriteOffset = Offset;
  mLastWriteSize   = Size;

  if ((This == NULL) || (Buffer == NULL) || (Offset > TEST_FLASH_SIZE) || (Size > (TEST_FLASH_SIZE - Offset))) {
    return EFI_INVALID_PARAMETER;
  }

  if (EFI_ERROR (mWriteStatus)) {
    return mWriteStatus;
  }

  CopyMem (mFlash + Offset, Buffer, Size);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestNorFlashErase (
  IN NVIDIA_NOR_FLASH_PROTOCOL  *This,
  IN UINT32                     Lba,
  IN UINT32                     NumLba
  )
{
  UINT32  Offset;
  UINT32  Size;

  mEraseCallCount++;
  mLastEraseLba   = Lba;
  mLastEraseCount = NumLba;

  Offset = Lba * TEST_BLOCK_SIZE;
  Size   = NumLba * TEST_BLOCK_SIZE;
  if ((This == NULL) || (Offset > TEST_FLASH_SIZE) || (Size > (TEST_FLASH_SIZE - Offset))) {
    return EFI_INVALID_PARAMETER;
  }

  if (EFI_ERROR (mEraseStatus)) {
    return mEraseStatus;
  }

  SetMem (mFlash + Offset, Size, FVB_ERASED_BYTE);
  return EFI_SUCCESS;
}

STATIC
VOID
ResetTestState (
  IN BOOLEAN  MemoryMapped
  )
{
  NOR_FLASH_ATTRIBUTES  Attributes;

  ZeroMem (&mPrivate, sizeof (mPrivate));
  ZeroMem (&mNorFlash, sizeof (mNorFlash));
  ZeroMem (mFlash, sizeof (mFlash));
  ZeroMem (mPartition, sizeof (mPartition));
  ZeroMem (mBuffer, sizeof (mBuffer));

  mReadCallCount   = 0;
  mWriteCallCount  = 0;
  mEraseCallCount  = 0;
  mLastReadOffset  = 0;
  mLastReadSize    = 0;
  mLastWriteOffset = 0;
  mLastWriteSize   = 0;
  mLastEraseLba    = 0;
  mLastEraseCount  = 0;
  mReadStatus      = EFI_SUCCESS;
  mWriteStatus     = EFI_SUCCESS;
  mEraseStatus     = EFI_SUCCESS;

  mNorFlash.GetAttributes = UnitTestNorFlashGetAttributes;
  mNorFlash.Read          = UnitTestNorFlashRead;
  mNorFlash.Write         = UnitTestNorFlashWrite;
  mNorFlash.Erase         = UnitTestNorFlashErase;
  UnitTestNorFlashGetAttributes (&mNorFlash, &Attributes);

  mPrivate.Signature        = NVIDIA_FVB_SIGNATURE;
  mPrivate.NorFlashProtocol = &mNorFlash;
  CopyMem (&mPrivate.FlashAttributes, &Attributes, sizeof (Attributes));
  mPrivate.PartitionData    = MemoryMapped ? mPartition : NULL;
  mPrivate.PartitionOffset  = TEST_PARTITION_OFFSET;
  mPrivate.PartitionSize    = TEST_PARTITION_SIZE;
  mPrivate.PartitionAddress = (EFI_PHYSICAL_ADDRESS)(UINTN)(
                                                            MemoryMapped ? mPartition : (mFlash + TEST_PARTITION_OFFSET)
                                                            );

  mPrivate.FvbProtocol.GetAttributes      = FvbGetAttributes;
  mPrivate.FvbProtocol.SetAttributes      = FvbSetAttributes;
  mPrivate.FvbProtocol.GetPhysicalAddress = FvbGetPhysicalAddress;
  mPrivate.FvbProtocol.GetBlockSize       = FvbGetBlockSize;
  mPrivate.FvbProtocol.Read               = FvbRead;
  mPrivate.FvbProtocol.Write              = FvbWrite;
  mPrivate.FvbProtocol.EraseBlocks        = FvbEraseBlocks;
}

STATIC
BOOLEAN
BufferIsValue (
  IN CONST UINT8  *Buffer,
  IN UINTN        Size,
  IN UINT8        Value
  )
{
  UINTN  Index;

  for (Index = 0; Index < Size; Index++) {
    if (Buffer[Index] != Value) {
      return FALSE;
    }
  }

  return TRUE;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbGetAttributesNullTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_FVB_ATTRIBUTES_2  Attributes;

  ResetTestState (TRUE);

  UT_ASSERT_STATUS_EQUAL (FvbGetAttributes (NULL, &Attributes), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.GetAttributes (&mPrivate.FvbProtocol, NULL), EFI_INVALID_PARAMETER);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbGetAttributesDefaultTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_FVB_ATTRIBUTES_2  Attributes;

  ResetTestState (FALSE);

  Attributes = 0;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.GetAttributes (&mPrivate.FvbProtocol, &Attributes), EFI_SUCCESS);
  UT_ASSERT_EQUAL (Attributes, TEST_DEFAULT_FVB_ATTRIBUTES);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbGetAttributesHeaderTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_FVB_ATTRIBUTES_2        Attributes;
  EFI_FIRMWARE_VOLUME_HEADER  *Header;

  ResetTestState (TRUE);

  Header             = (EFI_FIRMWARE_VOLUME_HEADER *)mPartition;
  Header->Attributes = TEST_HEADER_ATTRIBUTES;

  Attributes = 0;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.GetAttributes (&mPrivate.FvbProtocol, &Attributes), EFI_SUCCESS);
  UT_ASSERT_EQUAL (Attributes, TEST_HEADER_ATTRIBUTES);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbSetAttributesUnsupportedTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_FVB_ATTRIBUTES_2  Attributes;

  ResetTestState (TRUE);

  Attributes = TEST_HEADER_ATTRIBUTES;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.SetAttributes (&mPrivate.FvbProtocol, &Attributes), EFI_UNSUPPORTED);
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.SetAttributes (NULL, NULL), EFI_UNSUPPORTED);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbGetPhysicalAddressTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_PHYSICAL_ADDRESS  Address;

  ResetTestState (TRUE);

  UT_ASSERT_STATUS_EQUAL (FvbGetPhysicalAddress (NULL, &Address), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.GetPhysicalAddress (&mPrivate.FvbProtocol, NULL), EFI_INVALID_PARAMETER);

  Address = 0;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.GetPhysicalAddress (&mPrivate.FvbProtocol, &Address), EFI_SUCCESS);
  UT_ASSERT_EQUAL (Address, (EFI_PHYSICAL_ADDRESS)(UINTN)mPartition);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbGetBlockSizeTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  BlockSize;
  UINTN  NumberOfBlocks;

  ResetTestState (TRUE);

  UT_ASSERT_STATUS_EQUAL (FvbGetBlockSize (NULL, 0, &BlockSize, &NumberOfBlocks), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    mPrivate.FvbProtocol.GetBlockSize (&mPrivate.FvbProtocol, 0, NULL, &NumberOfBlocks),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    mPrivate.FvbProtocol.GetBlockSize (&mPrivate.FvbProtocol, 0, &BlockSize, NULL),
    EFI_INVALID_PARAMETER
    );

  BlockSize      = 0;
  NumberOfBlocks = 0;
  UT_ASSERT_STATUS_EQUAL (
    mPrivate.FvbProtocol.GetBlockSize (&mPrivate.FvbProtocol, 0, &BlockSize, &NumberOfBlocks),
    EFI_SUCCESS
    );
  UT_ASSERT_EQUAL (BlockSize, TEST_BLOCK_SIZE);
  UT_ASSERT_EQUAL (NumberOfBlocks, TEST_BLOCK_COUNT);

  // Current implementation does not reject out-of-range LBA.
  BlockSize      = 0;
  NumberOfBlocks = 0;
  UT_ASSERT_STATUS_EQUAL (
    mPrivate.FvbProtocol.GetBlockSize (&mPrivate.FvbProtocol, TEST_BLOCK_COUNT, &BlockSize, &NumberOfBlocks),
    EFI_SUCCESS
    );
  UT_ASSERT_EQUAL (BlockSize, TEST_BLOCK_SIZE);
  UT_ASSERT_EQUAL (NumberOfBlocks, TEST_BLOCK_COUNT);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbReadValidationTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NumBytes;

  ResetTestState (TRUE);

  NumBytes = 1;
  UT_ASSERT_STATUS_EQUAL (FvbRead (NULL, 0, 0, &NumBytes, mBuffer), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, 0, 0, NULL, mBuffer), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, 0, 0, &NumBytes, NULL), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, 0, MAX_UINT64, &NumBytes, mBuffer), EFI_INVALID_PARAMETER);

  NumBytes = MAX_UINT64;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, 0, 1, &NumBytes, mBuffer), EFI_INVALID_PARAMETER);

  NumBytes = 0;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, 0, 0, &NumBytes, mBuffer), EFI_BAD_BUFFER_SIZE);

  NumBytes = 1;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, TEST_BLOCK_COUNT, 0, &NumBytes, mBuffer), EFI_BAD_BUFFER_SIZE);
  UT_ASSERT_EQUAL (NumBytes, 0);

  NumBytes = 1;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, 0, TEST_BLOCK_SIZE, &NumBytes, mBuffer), EFI_BAD_BUFFER_SIZE);
  UT_ASSERT_EQUAL (NumBytes, 0);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbReadCrossBlockTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NumBytes;

  ResetTestState (TRUE);

  SetBufferPattern (mPartition + TEST_BLOCK_SIZE + TEST_BLOCK_SIZE - 4, 4, 0x30);
  NumBytes = TEST_BLOCK_SIZE;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, 1, TEST_BLOCK_SIZE - 4, &NumBytes, mBuffer), EFI_BAD_BUFFER_SIZE);
  UT_ASSERT_EQUAL (NumBytes, 4);
  UT_ASSERT_MEM_EQUAL (mBuffer, mPartition + TEST_BLOCK_SIZE + TEST_BLOCK_SIZE - 4, 4);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbReadMappedPathTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NumBytes;

  ResetTestState (TRUE);

  SetMem (mFlash, sizeof (mFlash), 0xA5);
  SetBufferPattern (mPartition + TEST_BLOCK_SIZE + 8, 16, 0x40);

  NumBytes = 16;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, 1, 8, &NumBytes, mBuffer), EFI_SUCCESS);
  UT_ASSERT_EQUAL (NumBytes, 16);
  UT_ASSERT_MEM_EQUAL (mBuffer, mPartition + TEST_BLOCK_SIZE + 8, 16);
  UT_ASSERT_EQUAL (mReadCallCount, 0);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbReadDirectNorPathTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NumBytes;

  ResetTestState (FALSE);

  SetBufferPattern (mFlash + TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8, 16, 0x50);
  NumBytes = 16;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Read (&mPrivate.FvbProtocol, 1, 8, &NumBytes, mBuffer), EFI_SUCCESS);
  UT_ASSERT_EQUAL (NumBytes, 16);
  UT_ASSERT_MEM_EQUAL (mBuffer, mFlash + TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8, 16);
  UT_ASSERT_EQUAL (mReadCallCount, 1);
  UT_ASSERT_EQUAL (mLastReadOffset, TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8);
  UT_ASSERT_EQUAL (mLastReadSize, 16);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbWriteValidationTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NumBytes;

  ResetTestState (TRUE);

  NumBytes = 1;
  UT_ASSERT_STATUS_EQUAL (FvbWrite (NULL, 0, 0, &NumBytes, mBuffer), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 0, 0, NULL, mBuffer), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 0, 0, &NumBytes, NULL), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 0, MAX_UINT64, &NumBytes, mBuffer), EFI_INVALID_PARAMETER);

  NumBytes = MAX_UINT64;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 0, 1, &NumBytes, mBuffer), EFI_INVALID_PARAMETER);

  NumBytes = 0;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 0, 0, &NumBytes, mBuffer), EFI_BAD_BUFFER_SIZE);

  NumBytes = 1;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, TEST_BLOCK_COUNT, 0, &NumBytes, mBuffer), EFI_BAD_BUFFER_SIZE);
  UT_ASSERT_EQUAL (NumBytes, 0);

  NumBytes = 1;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 0, TEST_BLOCK_SIZE, &NumBytes, mBuffer), EFI_BAD_BUFFER_SIZE);
  UT_ASSERT_EQUAL (NumBytes, 0);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbWriteCrossBlockTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NumBytes;

  ResetTestState (TRUE);

  SetBufferPattern (mBuffer, TEST_BLOCK_SIZE, 0x60);
  NumBytes = TEST_BLOCK_SIZE;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 1, TEST_BLOCK_SIZE - 4, &NumBytes, mBuffer), EFI_BAD_BUFFER_SIZE);
  UT_ASSERT_EQUAL (NumBytes, 4);
  UT_ASSERT_MEM_EQUAL (mPartition + TEST_BLOCK_SIZE + TEST_BLOCK_SIZE - 4, mBuffer, 4);
  UT_ASSERT_MEM_EQUAL (mFlash + TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + TEST_BLOCK_SIZE - 4, mBuffer, 4);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbWriteMappedPathTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NumBytes;

  ResetTestState (TRUE);

  SetBufferPattern (mBuffer, 16, 0x70);
  NumBytes = 16;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 1, 8, &NumBytes, mBuffer), EFI_SUCCESS);
  UT_ASSERT_EQUAL (NumBytes, 16);
  UT_ASSERT_MEM_EQUAL (mPartition + TEST_BLOCK_SIZE + 8, mBuffer, 16);
  UT_ASSERT_MEM_EQUAL (mFlash + TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8, mBuffer, 16);
  UT_ASSERT_EQUAL (mWriteCallCount, 1);
  UT_ASSERT_EQUAL (mLastWriteOffset, TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8);
  UT_ASSERT_EQUAL (mLastWriteSize, 16);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbWriteDirectNorPathTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NumBytes;

  ResetTestState (FALSE);

  SetBufferPattern (mBuffer, 16, 0x80);
  NumBytes = 16;
  UT_ASSERT_STATUS_EQUAL (mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 1, 8, &NumBytes, mBuffer), EFI_SUCCESS);
  UT_ASSERT_EQUAL (NumBytes, 16);
  UT_ASSERT_MEM_EQUAL (mFlash + TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8, mBuffer, 16);
  UT_ASSERT_EQUAL (mWriteCallCount, 1);
  UT_ASSERT_EQUAL (mLastWriteOffset, TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8);
  UT_ASSERT_EQUAL (mLastWriteSize, 16);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbWriteMappedNorFailureRestoresPartitionTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN       NumBytes;
  EFI_STATUS  Status;

  ResetTestState (TRUE);

  SetBufferPattern (mFlash + TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8, 16, 0x90);
  SetBufferPattern (mPartition + TEST_BLOCK_SIZE + 8, 16, 0x20);
  SetBufferPattern (mBuffer, 16, 0xA0);
  mWriteStatus = EFI_DEVICE_ERROR;

  NumBytes = 16;
  Status   = mPrivate.FvbProtocol.Write (&mPrivate.FvbProtocol, 1, 8, &NumBytes, mBuffer);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (NumBytes, 16);
  UT_ASSERT_EQUAL (mWriteCallCount, 1);
  UT_ASSERT_EQUAL (mReadCallCount, 1);
  UT_ASSERT_EQUAL (mLastWriteOffset, TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8);
  UT_ASSERT_EQUAL (mLastReadOffset, TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8);
  UT_ASSERT_MEM_EQUAL (
    mPartition + TEST_BLOCK_SIZE + 8,
    mFlash + TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE + 8,
    16
    );
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbEraseBlocksValidationTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  ResetTestState (TRUE);

  Status = FvbEraseBlocks (NULL, EFI_LBA_LIST_TERMINATOR);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);

  Status = mPrivate.FvbProtocol.EraseBlocks (&mPrivate.FvbProtocol, EFI_LBA_LIST_TERMINATOR);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);
  UT_ASSERT_TRUE (BufferIsValue (mPartition, sizeof (mPartition), 0));
  UT_ASSERT_TRUE (BufferIsValue (mFlash, sizeof (mFlash), 0));

  Status = mPrivate.FvbProtocol.EraseBlocks (&mPrivate.FvbProtocol, (EFI_LBA)0, (UINTN)0, EFI_LBA_LIST_TERMINATOR);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);
  UT_ASSERT_TRUE (BufferIsValue (mPartition, sizeof (mPartition), 0));
  UT_ASSERT_TRUE (BufferIsValue (mFlash, sizeof (mFlash), 0));

  Status = mPrivate.FvbProtocol.EraseBlocks (&mPrivate.FvbProtocol, (EFI_LBA)TEST_BLOCK_COUNT, (UINTN)1, EFI_LBA_LIST_TERMINATOR);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);
  UT_ASSERT_TRUE (BufferIsValue (mPartition, sizeof (mPartition), 0));
  UT_ASSERT_TRUE (BufferIsValue (mFlash, sizeof (mFlash), 0));
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbEraseBlocksPrevalidationTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  ResetTestState (TRUE);

  Status = mPrivate.FvbProtocol.EraseBlocks (
                                  &mPrivate.FvbProtocol,
                                  (EFI_LBA)0,
                                  (UINTN)1,
                                  (EFI_LBA)(TEST_BLOCK_COUNT - 1),
                                  (UINTN)2,
                                  EFI_LBA_LIST_TERMINATOR
                                  );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (mEraseCallCount, 0);
  UT_ASSERT_TRUE (BufferIsValue (mPartition, sizeof (mPartition), 0));
  UT_ASSERT_TRUE (BufferIsValue (mFlash, sizeof (mFlash), 0));
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbEraseBlocksMultiRangeSuccessTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  ResetTestState (TRUE);

  Status = mPrivate.FvbProtocol.EraseBlocks (
                                  &mPrivate.FvbProtocol,
                                  (EFI_LBA)0,
                                  (UINTN)1,
                                  (EFI_LBA)2,
                                  (UINTN)2,
                                  EFI_LBA_LIST_TERMINATOR
                                  );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mEraseCallCount, 2);
  UT_ASSERT_TRUE (BufferIsValue (mPartition, TEST_BLOCK_SIZE, FVB_ERASED_BYTE));
  UT_ASSERT_TRUE (BufferIsValue (mPartition + TEST_BLOCK_SIZE, TEST_BLOCK_SIZE, 0));
  UT_ASSERT_TRUE (BufferIsValue (mPartition + (2 * TEST_BLOCK_SIZE), 2 * TEST_BLOCK_SIZE, FVB_ERASED_BYTE));
  UT_ASSERT_TRUE (BufferIsValue (mFlash + TEST_PARTITION_OFFSET, TEST_BLOCK_SIZE, FVB_ERASED_BYTE));
  UT_ASSERT_TRUE (BufferIsValue (mFlash + TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE, TEST_BLOCK_SIZE, 0));
  UT_ASSERT_TRUE (BufferIsValue (mFlash + TEST_PARTITION_OFFSET + (2 * TEST_BLOCK_SIZE), 2 * TEST_BLOCK_SIZE, FVB_ERASED_BYTE));
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbEraseBlocksDirectNorPathTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  ResetTestState (FALSE);

  Status = mPrivate.FvbProtocol.EraseBlocks (&mPrivate.FvbProtocol, (EFI_LBA)1, (UINTN)1, EFI_LBA_LIST_TERMINATOR);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mEraseCallCount, 1);
  UT_ASSERT_EQUAL (mLastEraseLba, (TEST_PARTITION_OFFSET / TEST_BLOCK_SIZE) + 1);
  UT_ASSERT_EQUAL (mLastEraseCount, 1);
  UT_ASSERT_TRUE (BufferIsValue (mFlash + TEST_PARTITION_OFFSET + TEST_BLOCK_SIZE, TEST_BLOCK_SIZE, FVB_ERASED_BYTE));
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbEraseBlocksNorFailureTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  ResetTestState (TRUE);

  SetMem (mFlash + TEST_PARTITION_OFFSET, TEST_BLOCK_SIZE, 0x5A);
  SetMem (mPartition, TEST_BLOCK_SIZE, 0xA5);
  mEraseStatus = EFI_DEVICE_ERROR;

  Status = mPrivate.FvbProtocol.EraseBlocks (&mPrivate.FvbProtocol, (EFI_LBA)0, (UINTN)1, EFI_LBA_LIST_TERMINATOR);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mEraseCallCount, 1);
  UT_ASSERT_EQUAL (mReadCallCount, 1);
  UT_ASSERT_TRUE (BufferIsValue (mPartition, TEST_BLOCK_SIZE, 0x5A));
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
FvbValidatePartitionInfoTest (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NOR_FLASH_ATTRIBUTES  Attributes;

  ResetTestState (TRUE);
  CopyMem (&Attributes, &mPrivate.FlashAttributes, sizeof (Attributes));

  UT_ASSERT_STATUS_EQUAL (
    ValidatePartitionInfo (
      &Attributes,
      TEST_BLOCK_SIZE,
      TEST_BLOCK_SIZE * 2,
      TEST_BLOCK_SIZE * 4,
      TEST_BLOCK_SIZE * 3
      ),
    EFI_SUCCESS
    );

  UT_ASSERT_STATUS_EQUAL (
    ValidatePartitionInfo (&Attributes, TEST_BLOCK_SIZE, 0, TEST_BLOCK_SIZE * 4, TEST_BLOCK_SIZE * 3),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_STATUS_EQUAL (
    ValidatePartitionInfo (&Attributes, TEST_BLOCK_SIZE, TEST_BLOCK_SIZE + 1, TEST_BLOCK_SIZE * 4, TEST_BLOCK_SIZE * 3),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_STATUS_EQUAL (
    ValidatePartitionInfo (&Attributes, 0, TEST_BLOCK_SIZE * 2, 0, TEST_BLOCK_SIZE * 3),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_STATUS_EQUAL (
    ValidatePartitionInfo (&Attributes, TEST_BLOCK_SIZE, TEST_BLOCK_SIZE * 2, TEST_BLOCK_SIZE * 4, TEST_BLOCK_SIZE * 2),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

EFI_STATUS
EFIAPI
EfiConvertPointer (
  IN UINTN  DebugDisposition,
  IN VOID   **Address
  )
{
  return EFI_SUCCESS;
}

UINT32
EFIAPI
GetBootChainForGpt (
  VOID
  )
{
  return BOOT_CHAIN_A;
}

EFI_STATUS
EFIAPI
GetPartitionInfo (
  IN  UINT32  PartitionIndex,
  OUT UINT16  *DeviceInstance,
  OUT UINT64  *PartitionStartByte,
  OUT UINT64  *PartitionSizeBytes
  )
{
  return EFI_NOT_FOUND;
}

UINTN
EFIAPI
GptGetHeaderOffset (
  UINT32  BootChain,
  UINTN   DeviceSize,
  UINT32  DeviceBlockSize
  )
{
  return 0;
}

EFI_STATUS
EFIAPI
GptValidateHeader (
  IN EFI_PARTITION_TABLE_HEADER  *Header
  )
{
  return EFI_DEVICE_ERROR;
}

UINTN
EFIAPI
GptPartitionTableSizeInBytes (
  IN CONST EFI_PARTITION_TABLE_HEADER  *Header
  )
{
  return 0;
}

EFI_LBA
EFIAPI
GptPartitionTableLba (
  IN EFI_PARTITION_TABLE_HEADER  *Header,
  IN UINT64                      DeviceBytes
  )
{
  return Header->PartitionEntryLBA;
}

EFI_STATUS
EFIAPI
GptValidatePartitionTable (
  IN CONST EFI_PARTITION_TABLE_HEADER  *Header,
  IN VOID                              *PartitionTable
  )
{
  return EFI_DEVICE_ERROR;
}

CONST EFI_PARTITION_ENTRY *
EFIAPI
GptFindPartitionByName (
  IN CONST EFI_PARTITION_TABLE_HEADER  *Header,
  IN CONST VOID                        *PartitionTable,
  IN CONST CHAR16                      *Name
  )
{
  return NULL;
}

UINT64
EFIAPI
GptPartitionSizeInBlocks (
  CONST EFI_PARTITION_ENTRY  *Partition
  )
{
  return 0;
}

STATIC
VOID
AddFvbTestCase (
  IN UNIT_TEST_SUITE_HANDLE  Suite,
  IN CHAR8                   *Description,
  IN CHAR8                   *Name,
  IN UNIT_TEST_FUNCTION      Function
  )
{
  AddTestCase (Suite, Description, Name, Function, NULL, NULL, NULL);
}

STATIC
EFI_STATUS
EFIAPI
UnitTestingEntry (
  VOID
  )
{
  EFI_STATUS                  Status;
  UNIT_TEST_FRAMEWORK_HANDLE  Framework;
  UNIT_TEST_SUITE_HANDLE      AttributeSuite;
  UNIT_TEST_SUITE_HANDLE      GeometrySuite;
  UNIT_TEST_SUITE_HANDLE      ReadWriteSuite;
  UNIT_TEST_SUITE_HANDLE      EraseSuite;
  UNIT_TEST_SUITE_HANDLE      InitSuite;

  Framework = NULL;
  DEBUG ((DEBUG_INFO, "%a v%a\n", UNIT_TEST_NAME, UNIT_TEST_VERSION));

  Status = InitUnitTestFramework (&Framework, UNIT_TEST_NAME, gEfiCallerBaseName, UNIT_TEST_VERSION);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (&AttributeSuite, Framework, "Attributes", "FvbNorFlashDxe.Attributes", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddFvbTestCase (AttributeSuite, "GetAttributes rejects NULL parameters", "FvbGetAttributesNull", FvbGetAttributesNullTest);
  AddFvbTestCase (AttributeSuite, "GetAttributes returns default attributes without a memory buffer", "FvbGetAttributesDefault", FvbGetAttributesDefaultTest);
  AddFvbTestCase (AttributeSuite, "GetAttributes returns firmware volume header attributes", "FvbGetAttributesHeader", FvbGetAttributesHeaderTest);
  AddFvbTestCase (AttributeSuite, "SetAttributes is unsupported", "FvbSetAttributesUnsupported", FvbSetAttributesUnsupportedTest);
  AddFvbTestCase (AttributeSuite, "GetPhysicalAddress rejects NULL and returns partition address", "FvbGetPhysicalAddress", FvbGetPhysicalAddressTest);

  Status = CreateUnitTestSuite (&GeometrySuite, Framework, "Geometry", "FvbNorFlashDxe.Geometry", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddFvbTestCase (GeometrySuite, "GetBlockSize validates pointers and returns current geometry", "FvbGetBlockSize", FvbGetBlockSizeTest);

  Status = CreateUnitTestSuite (&ReadWriteSuite, Framework, "ReadWrite", "FvbNorFlashDxe.ReadWrite", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddFvbTestCase (ReadWriteSuite, "Read validates parameters, zero length, bad LBA, and bad offset", "FvbReadValidation", FvbReadValidationTest);
  AddFvbTestCase (ReadWriteSuite, "Read truncates cross-block requests", "FvbReadCrossBlock", FvbReadCrossBlockTest);
  AddFvbTestCase (ReadWriteSuite, "Read uses memory-mapped partition data", "FvbReadMappedPath", FvbReadMappedPathTest);
  AddFvbTestCase (ReadWriteSuite, "Read uses direct NOR path without partition data", "FvbReadDirectNorPath", FvbReadDirectNorPathTest);
  AddFvbTestCase (ReadWriteSuite, "Write validates parameters, zero length, bad LBA, and bad offset", "FvbWriteValidation", FvbWriteValidationTest);
  AddFvbTestCase (ReadWriteSuite, "Write truncates cross-block requests", "FvbWriteCrossBlock", FvbWriteCrossBlockTest);
  AddFvbTestCase (ReadWriteSuite, "Write updates memory-mapped partition data and NOR", "FvbWriteMappedPath", FvbWriteMappedPathTest);
  AddFvbTestCase (ReadWriteSuite, "Write uses direct NOR path without partition data", "FvbWriteDirectNorPath", FvbWriteDirectNorPathTest);
  AddFvbTestCase (ReadWriteSuite, "Write restores memory-mapped partition data after NOR failure", "FvbWriteMappedNorFailureRestore", FvbWriteMappedNorFailureRestoresPartitionTest);

  Status = CreateUnitTestSuite (&EraseSuite, Framework, "EraseBlocks", "FvbNorFlashDxe.EraseBlocks", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddFvbTestCase (EraseSuite, "EraseBlocks validates no args, zero count, and bad LBA", "FvbEraseBlocksValidation", FvbEraseBlocksValidationTest);
  AddFvbTestCase (EraseSuite, "EraseBlocks prevalidates all ranges before erasing", "FvbEraseBlocksPrevalidation", FvbEraseBlocksPrevalidationTest);
  AddFvbTestCase (EraseSuite, "EraseBlocks erases multiple ranges", "FvbEraseBlocksMultiRangeSuccess", FvbEraseBlocksMultiRangeSuccessTest);
  AddFvbTestCase (EraseSuite, "EraseBlocks uses direct NOR path without partition data", "FvbEraseBlocksDirectNorPath", FvbEraseBlocksDirectNorPathTest);
  AddFvbTestCase (EraseSuite, "EraseBlocks maps NOR erase failures to device error and restores memory", "FvbEraseBlocksNorFailure", FvbEraseBlocksNorFailureTest);

  Status = CreateUnitTestSuite (&InitSuite, Framework, "Initialization", "FvbNorFlashDxe.Initialization", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddFvbTestCase (InitSuite, "ValidatePartitionInfo accepts aligned partitions and rejects invalid geometry", "FvbValidatePartitionInfo", FvbValidatePartitionInfoTest);

  Status = RunAllTestSuites (Framework);

Exit:
  if (Framework != NULL) {
    FreeUnitTestFramework (Framework);
  }

  return Status;
}

EFI_STATUS
EFIAPI
BaseLibUnitTestAppEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  return UnitTestingEntry ();
}

int
main (
  int   argc,
  char  *argv[]
  )
{
  return UnitTestingEntry ();
}
