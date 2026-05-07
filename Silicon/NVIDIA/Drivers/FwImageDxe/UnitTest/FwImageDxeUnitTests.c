/** @file

  Host-based unit tests for FwImageDxe.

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
#include <Library/BootChainInfoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/FwImageProtocol.h>
#include <Protocol/FwPartitionProtocol.h>

#define UNIT_TEST_NAME      "FwImageDxe Unit Tests"
#define UNIT_TEST_VERSION   "1.0"
#define TEST_EVENT_HANDLE   ((EFI_EVENT)0xF1000001)
#define TEST_REGISTRATION   ((VOID *)0xF1000002)
#define TEST_IMAGE_HANDLE   ((EFI_HANDLE)0xF1000003)
#define MAX_TEST_HANDLES    4
#define TEST_PARTITION_LEN  0x1000

typedef struct {
  NVIDIA_FW_PARTITION_PROTOCOL    Protocol;
  FW_PARTITION_ATTRIBUTES         Attributes;
  EFI_STATUS                      GetAttributesStatus;
  EFI_STATUS                      ReadStatus;
  EFI_STATUS                      WriteStatus;
  UINTN                           GetAttributesCallCount;
  UINTN                           ReadCallCount;
  UINTN                           WriteCallCount;
  UINT64                          LastOffset;
  UINTN                           LastBytes;
  CONST VOID                      *LastWriteBuffer;
  VOID                            *LastReadBuffer;
} TEST_FW_PARTITION;

STATIC BOOLEAN                   mPcdFwImageEnableBPartitions;
STATIC TEST_FW_PARTITION         mPartitionA;
STATIC TEST_FW_PARTITION         mPartitionB;
STATIC TEST_FW_PARTITION         mPartitionC;
STATIC EFI_HANDLE                mHandleQueue[MAX_TEST_HANDLES];
STATIC UINTN                     mHandleQueueCount;
STATIC UINTN                     mHandleQueueIndex;
STATIC UINTN                     mLocateHandleCallCount;
STATIC UINTN                     mHandleProtocolCallCount;
STATIC UINTN                     mInstallCallCount;
STATIC UINTN                     mConvertPointerCallCount;
STATIC EFI_STATUS                mLocateHandleDoneStatus;
STATIC EFI_STATUS                mHandleProtocolStatus;
STATIC EFI_STATUS                mInstallStatus;
STATIC NVIDIA_FW_IMAGE_PROTOCOL  *mInstalledImageProtocol;
STATIC EFI_EVENT_NOTIFY          mProtocolNotifyFunction;
STATIC VOID                      **mRegistrationSavePtr;

STATIC
BOOLEAN
UnitTestPcdGetBool_PcdFwImageEnableBPartitions (
  VOID
  )
{
  return mPcdFwImageEnableBPartitions;
}

#undef PcdGetBool
#define PcdGetBool(TokenName)  UnitTestPcdGetBool_##TokenName ()

#undef STATIC
#define STATIC
#include "../FwImageDxe.c"
#undef STATIC
#define STATIC  static

STATIC
EFI_STATUS
EFIAPI
UnitTestPartitionGetAttributes (
  IN  NVIDIA_FW_PARTITION_PROTOCOL  *This,
  OUT FW_PARTITION_ATTRIBUTES       *Attributes
  )
{
  TEST_FW_PARTITION  *Partition;

  assert_non_null (This);
  assert_non_null (Attributes);

  Partition = BASE_CR (This, TEST_FW_PARTITION, Protocol);
  Partition->GetAttributesCallCount++;

  if (EFI_ERROR (Partition->GetAttributesStatus)) {
    return Partition->GetAttributesStatus;
  }

  *Attributes = Partition->Attributes;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestPartitionRead (
  IN  NVIDIA_FW_PARTITION_PROTOCOL  *This,
  IN  UINT64                        Offset,
  IN  UINTN                         Bytes,
  OUT VOID                          *Buffer
  )
{
  TEST_FW_PARTITION  *Partition;

  assert_non_null (This);
  assert_non_null (Buffer);

  Partition = BASE_CR (This, TEST_FW_PARTITION, Protocol);
  Partition->ReadCallCount++;
  Partition->LastOffset     = Offset;
  Partition->LastBytes      = Bytes;
  Partition->LastReadBuffer = Buffer;

  return Partition->ReadStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestPartitionWrite (
  IN  NVIDIA_FW_PARTITION_PROTOCOL  *This,
  IN  UINT64                        Offset,
  IN  UINTN                         Bytes,
  IN  CONST VOID                    *Buffer
  )
{
  TEST_FW_PARTITION  *Partition;

  assert_non_null (This);
  assert_non_null (Buffer);

  Partition = BASE_CR (This, TEST_FW_PARTITION, Protocol);
  Partition->WriteCallCount++;
  Partition->LastOffset      = Offset;
  Partition->LastBytes       = Bytes;
  Partition->LastWriteBuffer = Buffer;

  return Partition->WriteStatus;
}

STATIC
VOID
InitPartition (
  IN OUT TEST_FW_PARTITION  *Partition,
  IN     CONST CHAR16       *Name,
  IN     UINTN              Bytes,
  IN     UINT32             BlockSize,
  IN     UINT32             EraseBlockSize
  )
{
  ZeroMem (Partition, sizeof (*Partition));

  Partition->Protocol.PartitionName    = Name;
  Partition->Protocol.GetAttributes    = UnitTestPartitionGetAttributes;
  Partition->Protocol.Read             = UnitTestPartitionRead;
  Partition->Protocol.Write            = UnitTestPartitionWrite;
  Partition->Attributes.Bytes          = Bytes;
  Partition->Attributes.BlockSize      = BlockSize;
  Partition->Attributes.EraseBlockSize = EraseBlockSize;
}

STATIC
VOID
InitImagePrivate (
  OUT FW_IMAGE_PRIVATE_DATA  *Private,
  IN  CONST CHAR16           *Name,
  IN  TEST_FW_PARTITION      *PartitionA,
  IN  TEST_FW_PARTITION      *PartitionB
  )
{
  ZeroMem (Private, sizeof (*Private));

  Private->Signature              = FW_IMAGE_PRIVATE_DATA_SIGNATURE;
  Private->FwPartitionA           = (PartitionA == NULL) ? NULL : &PartitionA->Protocol;
  Private->FwPartitionB           = (PartitionB == NULL) ? NULL : &PartitionB->Protocol;
  Private->Protocol.ImageName     = Private->Name;
  Private->Protocol.Read          = FwImageRead;
  Private->Protocol.Write         = FwImageWrite;
  Private->Protocol.GetAttributes = FwImageGetAttributes;
  StrCpyS (Private->Name, FW_IMAGE_NAME_LENGTH, Name);
}

STATIC
VOID
QueuePartitionHandle (
  IN TEST_FW_PARTITION  *Partition
  )
{
  assert_true (mHandleQueueCount < MAX_TEST_HANDLES);
  mHandleQueue[mHandleQueueCount++] = (EFI_HANDLE)Partition;
}

EFI_STATUS
EFIAPI
GetPartitionBaseNameAndBootChainAny (
  IN  CONST CHAR16  *PartitionName,
  OUT CHAR16        *BaseName,
  OUT UINTN         *BootChain
  )
{
  UINTN  Length;

  if ((PartitionName == NULL) || (BaseName == NULL) || (BootChain == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Length = StrLen (PartitionName);
  if ((Length > 2) &&
      (PartitionName[Length - 2] == L'_') &&
      (PartitionName[Length - 1] == L'b'))
  {
    CopyMem (BaseName, PartitionName, (Length - 2) * sizeof (CHAR16));
    BaseName[Length - 2] = L'\0';
    *BootChain           = BOOT_CHAIN_B;
    return EFI_SUCCESS;
  }

  if ((Length > 2) &&
      (PartitionName[Length - 2] == L'_') &&
      (PartitionName[Length - 1] == L'a'))
  {
    CopyMem (BaseName, PartitionName, (Length - 2) * sizeof (CHAR16));
    BaseName[Length - 2] = L'\0';
    *BootChain           = BOOT_CHAIN_A;
    return EFI_SUCCESS;
  }

  StrCpyS (BaseName, MAX_PARTITION_NAME_LEN, PartitionName);
  *BootChain = BOOT_CHAIN_A;
  return EFI_SUCCESS;
}

VOID *
EFIAPI
GetFirstGuidHob (
  IN CONST EFI_GUID  *NameGuid
  )
{
  return NULL;
}

EFI_EVENT
EFIAPI
EfiCreateProtocolNotifyEvent (
  IN  EFI_GUID          *ProtocolGuid,
  IN  EFI_TPL           NotifyTpl,
  IN  EFI_EVENT_NOTIFY  NotifyFunction,
  IN  VOID              *NotifyContext OPTIONAL,
  OUT VOID              **Registration
  )
{
  assert_true (CompareGuid (ProtocolGuid, &gNVIDIAFwPartitionProtocolGuid));
  assert_int_equal (NotifyTpl, TPL_CALLBACK);
  assert_ptr_equal (NotifyFunction, FwImageProtocolCallback);
  assert_null (NotifyContext);
  assert_non_null (Registration);

  mProtocolNotifyFunction = NotifyFunction;
  mRegistrationSavePtr    = Registration;
  *Registration           = TEST_REGISTRATION;

  return TEST_EVENT_HANDLE;
}

EFI_STATUS
EFIAPI
EfiConvertPointer (
  IN UINTN  DebugDisposition,
  IN VOID   **Address
  )
{
  mConvertPointerCallCount++;
  assert_int_equal (DebugDisposition, 0);
  assert_non_null (Address);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateHandle (
  IN EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN EFI_GUID                *Protocol OPTIONAL,
  IN VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN               *BufferSize,
  OUT EFI_HANDLE             *Buffer
  )
{
  mLocateHandleCallCount++;
  assert_int_equal (SearchType, ByRegisterNotify);
  assert_true (CompareGuid (Protocol, &gNVIDIAFwPartitionProtocolGuid));
  assert_ptr_equal (SearchKey, mNewImageRegistration);
  assert_non_null (BufferSize);
  assert_non_null (Buffer);
  assert_int_equal (*BufferSize, sizeof (EFI_HANDLE));

  if (mHandleQueueIndex >= mHandleQueueCount) {
    return mLocateHandleDoneStatus;
  }

  *Buffer = mHandleQueue[mHandleQueueIndex++];
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  TEST_FW_PARTITION  *Partition;

  mHandleProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gNVIDIAFwPartitionProtocolGuid));
  assert_non_null (Interface);

  if (EFI_ERROR (mHandleProtocolStatus)) {
    return mHandleProtocolStatus;
  }

  Partition  = (TEST_FW_PARTITION *)Handle;
  *Interface = &Partition->Protocol;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  EFI_GUID  *ProtocolGuid;
  VOID      *Interface;
  VA_LIST   Args;

  mInstallCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  Interface    = VA_ARG (Args, VOID *);
  assert_true (CompareGuid (ProtocolGuid, &gNVIDIAFwImageProtocolGuid));
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  if (!EFI_ERROR (mInstallStatus)) {
    *Handle                 = TEST_IMAGE_HANDLE;
    mInstalledImageProtocol = Interface;
  }

  return mInstallStatus;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  UefiBootServicesTableInit ();

  mPcdFwImageEnableBPartitions = TRUE;
  mPrivate                     = NULL;
  mNumFwImages                 = 0;
  mBootChain                   = BOOT_CHAIN_A;
  mAddressChangeEvent          = NULL;
  mNewImageEvent               = NULL;
  mNewImageRegistration        = TEST_REGISTRATION;
  mHandleQueueCount            = 0;
  mHandleQueueIndex            = 0;
  mLocateHandleCallCount       = 0;
  mHandleProtocolCallCount     = 0;
  mInstallCallCount            = 0;
  mConvertPointerCallCount     = 0;
  mLocateHandleDoneStatus      = EFI_NOT_FOUND;
  mHandleProtocolStatus        = EFI_SUCCESS;
  mInstallStatus               = EFI_SUCCESS;
  mInstalledImageProtocol      = NULL;
  mProtocolNotifyFunction      = NULL;
  mRegistrationSavePtr         = NULL;

  InitPartition (&mPartitionA, L"uefi_a", TEST_PARTITION_LEN, 0x100, 0x200);
  InitPartition (&mPartitionB, L"uefi_b", TEST_PARTITION_LEN, 0x200, 0x400);
  InitPartition (&mPartitionC, L"uefi_c", TEST_PARTITION_LEN, 0x400, 0x800);

  gBS->LocateHandle                      = UnitTestLocateHandle;
  gBS->HandleProtocol                    = UnitTestHandleProtocol;
  gBS->InstallMultipleProtocolInterfaces =
    UnitTestInstallMultipleProtocolInterfaces;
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
EFIAPI
TestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (mPrivate != NULL) {
    FreePool (mPrivate);
    mPrivate = NULL;
  }

  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadSelectsActiveInactiveAndForcedPartitions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_IMAGE_PRIVATE_DATA  Private;
  UINT8                  Buffer[16];

  InitImagePrivate (&Private, L"uefi", &mPartitionA, &mPartitionB);
  mBootChain = BOOT_CHAIN_B;

  UT_ASSERT_NOT_EFI_ERROR (
    Private.Protocol.Read (
                       &Private.Protocol,
                       0x20,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_NONE
                       )
    );
  UT_ASSERT_EQUAL (mPartitionB.ReadCallCount, 1);
  UT_ASSERT_EQUAL (mPartitionA.ReadCallCount, 0);
  UT_ASSERT_EQUAL (mPartitionB.LastOffset, 0x20);

  UT_ASSERT_NOT_EFI_ERROR (
    Private.Protocol.Read (
                       &Private.Protocol,
                       0x30,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_READ_INACTIVE_IMAGE
                       )
    );
  UT_ASSERT_EQUAL (mPartitionA.ReadCallCount, 1);
  UT_ASSERT_EQUAL (mPartitionA.LastOffset, 0x30);

  UT_ASSERT_NOT_EFI_ERROR (
    Private.Protocol.Read (
                       &Private.Protocol,
                       0x40,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_FORCE_PARTITION_A
                       )
    );
  UT_ASSERT_EQUAL (mPartitionA.ReadCallCount, 2);

  UT_ASSERT_NOT_EFI_ERROR (
    Private.Protocol.Read (
                       &Private.Protocol,
                       0x50,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_FORCE_PARTITION_B
                       )
    );
  UT_ASSERT_EQUAL (mPartitionB.ReadCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestWriteSelectsInactiveAndForcedPartitions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_IMAGE_PRIVATE_DATA  Private;
  UINT8                  Buffer[16];

  InitImagePrivate (&Private, L"uefi", &mPartitionA, &mPartitionB);
  mBootChain = BOOT_CHAIN_A;

  UT_ASSERT_NOT_EFI_ERROR (
    Private.Protocol.Write (
                       &Private.Protocol,
                       0x10,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_NONE
                       )
    );
  UT_ASSERT_EQUAL (mPartitionB.WriteCallCount, 1);
  UT_ASSERT_EQUAL (mPartitionA.WriteCallCount, 0);

  UT_ASSERT_NOT_EFI_ERROR (
    Private.Protocol.Write (
                       &Private.Protocol,
                       0x20,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_FORCE_PARTITION_A
                       )
    );
  UT_ASSERT_EQUAL (mPartitionA.WriteCallCount, 1);

  UT_ASSERT_NOT_EFI_ERROR (
    Private.Protocol.Write (
                       &Private.Protocol,
                       0x30,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_FORCE_PARTITION_B
                       )
    );
  UT_ASSERT_EQUAL (mPartitionB.WriteCallCount, 2);

  Private.FwPartitionB = NULL;
  UT_ASSERT_EQUAL (
    Private.Protocol.Write (
                       &Private.Protocol,
                       0,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_FORCE_PARTITION_B
                       ),
    EFI_NOT_FOUND
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestProtocolRejectsInvalidParametersAndBounds (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_IMAGE_PRIVATE_DATA  Private;
  FW_IMAGE_ATTRIBUTES    Attributes;
  UINT8                  Buffer[16];

  InitImagePrivate (&Private, L"uefi", &mPartitionA, NULL);

  UT_ASSERT_EQUAL (
    Private.Protocol.Read (
                       NULL,
                       0,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_NONE
                       ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    Private.Protocol.Read (
                       &Private.Protocol,
                       0,
                       sizeof (Buffer),
                       NULL,
                       FW_IMAGE_RW_FLAG_NONE
                       ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    Private.Protocol.Write (
                       &Private.Protocol,
                       0,
                       sizeof (Buffer),
                       NULL,
                       FW_IMAGE_RW_FLAG_NONE
                       ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (
    Private.Protocol.GetAttributes (&Private.Protocol, NULL),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_EQUAL (
    Private.Protocol.Read (
                       &Private.Protocol,
                       TEST_PARTITION_LEN - 4,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_NONE
                       ),
    EFI_INVALID_PARAMETER
    );

  mPartitionA.GetAttributesStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_EQUAL (
    Private.Protocol.Write (
                       &Private.Protocol,
                       0,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_NONE
                       ),
    EFI_DEVICE_ERROR
    );

  mPartitionA.GetAttributesStatus = EFI_SUCCESS;
  mPartitionA.WriteStatus         = EFI_ACCESS_DENIED;
  UT_ASSERT_EQUAL (
    Private.Protocol.Write (
                       &Private.Protocol,
                       0,
                       sizeof (Buffer),
                       Buffer,
                       FW_IMAGE_RW_FLAG_NONE
                       ),
    EFI_ACCESS_DENIED
    );

  Private.ReadBytes      = 1;
  Private.WriteBytes     = 2;
  Private.BlockSize      = 3;
  Private.EraseBlockSize = 4;
  UT_ASSERT_NOT_EFI_ERROR (
    Private.Protocol.GetAttributes (&Private.Protocol, &Attributes)
    );
  UT_ASSERT_EQUAL (Attributes.ReadBytes, 1);
  UT_ASSERT_EQUAL (Attributes.WriteBytes, 2);
  UT_ASSERT_EQUAL (Attributes.BlockSize, 3);
  UT_ASSERT_EQUAL (Attributes.EraseBlockSize, 4);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPartitionAttributesUseActiveAndInactiveSizes (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FW_IMAGE_PRIVATE_DATA  Private;

  InitImagePrivate (&Private, L"uefi", &mPartitionA, &mPartitionB);
  mPartitionA.Attributes.Bytes          = 0x2000;
  mPartitionA.Attributes.BlockSize      = 0x80;
  mPartitionA.Attributes.EraseBlockSize = 0x100;
  mPartitionB.Attributes.Bytes          = 0x4000;
  mPartitionB.Attributes.BlockSize      = 0x200;
  mPartitionB.Attributes.EraseBlockSize = 0x400;
  mBootChain                            = BOOT_CHAIN_B;

  UT_ASSERT_NOT_EFI_ERROR (FwImageGetPartitionAttributes (&Private));
  UT_ASSERT_EQUAL (Private.ReadBytes, 0x4000);
  UT_ASSERT_EQUAL (Private.WriteBytes, 0x2000);
  UT_ASSERT_EQUAL (Private.BlockSize, 0x200);
  UT_ASSERT_EQUAL (Private.EraseBlockSize, 0x400);

  InitImagePrivate (&Private, L"single", &mPartitionA, NULL);
  UT_ASSERT_NOT_EFI_ERROR (FwImageGetPartitionAttributes (&Private));
  UT_ASSERT_EQUAL (Private.ReadBytes, mPartitionA.Attributes.Bytes);
  UT_ASSERT_EQUAL (Private.WriteBytes, mPartitionA.Attributes.Bytes);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCallbackInstallsImageAfterAAndBArrive (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPrivate = AllocateZeroPool (FW_IMAGE_MAX_IMAGES * sizeof (*mPrivate));
  UT_ASSERT_NOT_NULL (mPrivate);

  QueuePartitionHandle (&mPartitionA);
  QueuePartitionHandle (&mPartitionB);

  FwImageProtocolCallback (NULL, NULL);

  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 2);
  UT_ASSERT_EQUAL (mNumFwImages, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_NOT_NULL (mInstalledImageProtocol);
  UT_ASSERT_MEM_EQUAL (mInstalledImageProtocol->ImageName, L"uefi", StrSize (L"uefi"));
  UT_ASSERT_EQUAL ((UINTN)mPrivate[0].FwPartitionA, (UINTN)&mPartitionA.Protocol);
  UT_ASSERT_EQUAL ((UINTN)mPrivate[0].FwPartitionB, (UINTN)&mPartitionB.Protocol);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCallbackInstallsAOnlyWhenBPartitionsDisabled (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPrivate = AllocateZeroPool (FW_IMAGE_MAX_IMAGES * sizeof (*mPrivate));
  UT_ASSERT_NOT_NULL (mPrivate);

  mPcdFwImageEnableBPartitions = FALSE;
  QueuePartitionHandle (&mPartitionA);
  QueuePartitionHandle (&mPartitionB);

  FwImageProtocolCallback (NULL, NULL);

  UT_ASSERT_EQUAL (mNumFwImages, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);
  UT_ASSERT_EQUAL ((UINTN)mPrivate[0].FwPartitionA, (UINTN)&mPartitionA.Protocol);
  UT_ASSERT_EQUAL ((UINTN)mPrivate[0].FwPartitionB, (UINTN)NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCallbackSkipsBctAndProtocolErrors (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPrivate = AllocateZeroPool (FW_IMAGE_MAX_IMAGES * sizeof (*mPrivate));
  UT_ASSERT_NOT_NULL (mPrivate);

  mPartitionA.Protocol.PartitionName = L"BCT";
  QueuePartitionHandle (&mPartitionA);

  FwImageProtocolCallback (NULL, NULL);
  UT_ASSERT_EQUAL (mNumFwImages, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  FreePool (mPrivate);
  mPrivate = NULL;
  ResetTestState ();
  mPrivate = AllocateZeroPool (FW_IMAGE_MAX_IMAGES * sizeof (*mPrivate));
  UT_ASSERT_NOT_NULL (mPrivate);
  mHandleProtocolStatus = EFI_DEVICE_ERROR;
  QueuePartitionHandle (&mPartitionA);

  FwImageProtocolCallback (NULL, NULL);
  UT_ASSERT_EQUAL (mNumFwImages, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAddressChangeConvertsRegisteredPointers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPrivate = AllocateZeroPool (sizeof (*mPrivate));
  UT_ASSERT_NOT_NULL (mPrivate);

  InitImagePrivate (&mPrivate[0], L"uefi", &mPartitionA, &mPartitionB);
  mNumFwImages = 1;

  FwImageDxeAddressChangeNotify (NULL, NULL);

  UT_ASSERT_EQUAL (mConvertPointerCallCount, 7);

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
             "Firmware Image Protocol",
             "FwImage",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Read active, inactive, and forced partitions",
    "ReadPartitionSelection",
    TestReadSelectsActiveInactiveAndForcedPartitions,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Write inactive and forced partitions",
    "WritePartitionSelection",
    TestWriteSelectsInactiveAndForcedPartitions,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid parameters and out-of-range requests",
    "InvalidParameters",
    TestProtocolRejectsInvalidParametersAndBounds,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Merge active and inactive partition attributes",
    "PartitionAttributes",
    TestPartitionAttributesUseActiveAndInactiveSizes,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install image after A and B partitions arrive",
    "CallbackInstallAB",
    TestCallbackInstallsImageAfterAAndBArrive,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install A-only image when B partitions are disabled",
    "CallbackInstallAOnly",
    TestCallbackInstallsAOnlyWhenBPartitionsDisabled,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip BCT and protocol-error callbacks",
    "CallbackSkip",
    TestCallbackSkipsBctAndProtocolErrors,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Convert runtime pointers on address change",
    "AddressChange",
    TestAddressChangeConvertsRegisteredPointers,
    TestSetup,
    TestTeardown,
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
