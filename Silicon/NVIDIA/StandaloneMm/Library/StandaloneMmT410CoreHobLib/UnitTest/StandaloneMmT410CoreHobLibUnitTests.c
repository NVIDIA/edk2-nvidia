/** @file

  Host-based unit tests for StandaloneMmT410CoreHobLib.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiMm.h>
#include <Library/BaseMemoryLib.h>
#include <Library/HobLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Guid/MemoryAllocationHob.h>

#define UNIT_TEST_NAME      "StandaloneMmT410CoreHobLib Unit Tests"
#define UNIT_TEST_VERSION   "1.0"
#define UNIT_TEST_HOB_SIZE  2048

STATIC UINT8  mHobBuffer[UNIT_TEST_HOB_SIZE];

STATIC EFI_GUID  mTestGuid1 = {
  0x3fa12ab8, 0x9f51, 0x49e3, { 0x8d, 0x2f, 0x28, 0x8e, 0x15, 0x6b, 0x79, 0x41 }
};

STATIC EFI_GUID  mTestGuid2 = {
  0xc75f24f1, 0x6d0e, 0x4c02, { 0xa1, 0xb8, 0x2c, 0x4c, 0x31, 0x6e, 0x30, 0xb5 }
};

STATIC EFI_GUID  mZeroGuid = { 0 };

#undef STATIC
#define STATIC
#include "../Arm/StandaloneMmCoreHobLib.c"
#include "../Arm/StandaloneMmCoreHobLibInternal.c"
#include "../Common.c"
#undef STATIC
#define STATIC  static

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mHobBuffer, sizeof (mHobBuffer));
  HobConstructor (
    mHobBuffer,
    sizeof (mHobBuffer),
    mHobBuffer,
    mHobBuffer + sizeof (mHobBuffer)
    );
}

STATIC
BOOLEAN
IsBufferZero (
  IN CONST VOID  *Buffer,
  IN UINTN       Size
  )
{
  CONST UINT8  *Bytes;
  UINTN        Index;

  Bytes = Buffer;
  for (Index = 0; Index < Size; Index++) {
    if (Bytes[Index] != 0) {
      return FALSE;
    }
  }

  return TRUE;
}

STATIC
VOID
FillNextHobStorage (
  IN UINTN  Size
  )
{
  EFI_HOB_HANDOFF_INFO_TABLE  *HandoffHob;

  HandoffHob = (EFI_HOB_HANDOFF_INFO_TABLE *)GetHobList ();
  SetMem ((VOID *)(UINTN)HandoffHob->EfiEndOfHobList, Size, 0xA5);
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
UNIT_TEST_STATUS
EFIAPI
TestConstructorInitializesHobList (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HOB_HANDOFF_INFO_TABLE  *HandoffHob;
  EFI_HOB_GENERIC_HEADER      *EndHob;

  HandoffHob = (EFI_HOB_HANDOFF_INFO_TABLE *)GetHobList ();
  EndHob     = (EFI_HOB_GENERIC_HEADER *)(UINTN)HandoffHob->EfiEndOfHobList;

  UT_ASSERT_EQUAL (HandoffHob->Header.HobType, EFI_HOB_TYPE_HANDOFF);
  UT_ASSERT_EQUAL (HandoffHob->BootMode, BOOT_WITH_FULL_CONFIGURATION);
  UT_ASSERT_EQUAL (EndHob->HobType, EFI_HOB_TYPE_END_OF_HOB_LIST);
  UT_ASSERT_EQUAL (GetBootModeHob (), BOOT_WITH_FULL_CONFIGURATION);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCreateHobRoundsLengthAndMovesEnd (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HOB_HANDOFF_INFO_TABLE  *HandoffHob;
  EFI_HOB_GENERIC_HEADER      *NewHob;
  EFI_PHYSICAL_ADDRESS        OldEnd;

  HandoffHob = (EFI_HOB_HANDOFF_INFO_TABLE *)GetHobList ();
  OldEnd     = HandoffHob->EfiEndOfHobList;
  NewHob     = CreateHob (EFI_HOB_TYPE_GUID_EXTENSION, sizeof (EFI_HOB_GUID_TYPE) + 3);

  UT_ASSERT_NOT_NULL (NewHob);
  UT_ASSERT_EQUAL ((UINTN)NewHob, OldEnd);
  UT_ASSERT_EQUAL (NewHob->HobType, EFI_HOB_TYPE_GUID_EXTENSION);
  UT_ASSERT_EQUAL (NewHob->HobLength, ALIGN_VALUE (sizeof (EFI_HOB_GUID_TYPE) + 3, 8));
  UT_ASSERT_EQUAL (
    ((EFI_HOB_GENERIC_HEADER *)(UINTN)HandoffHob->EfiEndOfHobList)->HobType,
    EFI_HOB_TYPE_END_OF_HOB_LIST
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCreateHobRejectsOverflowAndExhaustion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  VOID  *Hob;

  UT_ASSERT_EQUAL (CreateHob (EFI_HOB_TYPE_GUID_EXTENSION, MAX_UINT16), NULL);

  Hob = CreateHob (EFI_HOB_TYPE_GUID_EXTENSION, sizeof (mHobBuffer));
  UT_ASSERT_EQUAL (Hob, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGuidHobBuildAndSearch (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32             Payload1;
  UINT32             Payload2;
  EFI_HOB_GUID_TYPE  *FirstGuidHob;
  EFI_HOB_GUID_TYPE  *SecondGuidHob;

  Payload1 = 0x11223344;
  Payload2 = 0x55667788;

  UT_ASSERT_NOT_NULL (BuildGuidDataHob (&mTestGuid1, &Payload1, sizeof (Payload1)));
  UT_ASSERT_NOT_NULL (BuildGuidDataHob (&mTestGuid2, &Payload2, sizeof (Payload2)));

  FirstGuidHob = GetFirstGuidHob (&mTestGuid1);
  UT_ASSERT_NOT_NULL (FirstGuidHob);
  UT_ASSERT_TRUE (CompareGuid (&FirstGuidHob->Name, &mTestGuid1));
  UT_ASSERT_EQUAL (*(UINT32 *)GET_GUID_HOB_DATA (FirstGuidHob), Payload1);
  UT_ASSERT_EQUAL (GET_GUID_HOB_DATA_SIZE (FirstGuidHob), ALIGN_VALUE (sizeof (Payload1), 8));

  SecondGuidHob = GetNextGuidHob (&mTestGuid2, GET_NEXT_HOB (FirstGuidHob));
  UT_ASSERT_NOT_NULL (SecondGuidHob);
  UT_ASSERT_TRUE (CompareGuid (&SecondGuidHob->Name, &mTestGuid2));
  UT_ASSERT_EQUAL (*(UINT32 *)GET_GUID_HOB_DATA (SecondGuidHob), Payload2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetNextGuidHobIteratesPastMismatches (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32             Payload1;
  UINT32             Payload2;
  UINT32             Payload3;
  EFI_HOB_GUID_TYPE  *FirstGuidHob;
  EFI_HOB_GUID_TYPE  *SecondGuidHob;
  EFI_HOB_GUID_TYPE  *ThirdGuidHob;

  Payload1 = 0x11111111;
  Payload2 = 0x22222222;
  Payload3 = 0x33333333;

  UT_ASSERT_NOT_NULL (BuildGuidDataHob (&mTestGuid1, &Payload1, sizeof (Payload1)));
  UT_ASSERT_NOT_NULL (BuildGuidDataHob (&mTestGuid2, &Payload2, sizeof (Payload2)));
  UT_ASSERT_NOT_NULL (BuildGuidDataHob (&mTestGuid1, &Payload3, sizeof (Payload3)));

  FirstGuidHob = GetFirstGuidHob (&mTestGuid1);
  UT_ASSERT_NOT_NULL (FirstGuidHob);
  UT_ASSERT_EQUAL (GetNextGuidHob (&mTestGuid1, FirstGuidHob), FirstGuidHob);

  SecondGuidHob = GetNextGuidHob (&mTestGuid2, FirstGuidHob);
  UT_ASSERT_NOT_NULL (SecondGuidHob);
  UT_ASSERT_TRUE (CompareGuid (&SecondGuidHob->Name, &mTestGuid2));
  UT_ASSERT_EQUAL (*(UINT32 *)GET_GUID_HOB_DATA (SecondGuidHob), Payload2);

  ThirdGuidHob = GetNextGuidHob (&mTestGuid1, GET_NEXT_HOB (FirstGuidHob));
  UT_ASSERT_NOT_NULL (ThirdGuidHob);
  UT_ASSERT_TRUE (CompareGuid (&ThirdGuidHob->Name, &mTestGuid1));
  UT_ASSERT_EQUAL (*(UINT32 *)GET_GUID_HOB_DATA (ThirdGuidHob), Payload3);

  UT_ASSERT_EQUAL (GetNextGuidHob (&mTestGuid2, GET_NEXT_HOB (SecondGuidHob)), NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInvalidHobSearchReturnsNull (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HOB_GUID_TYPE  *GuidHob;
  VOID               *NextHob;
  UINT32             Payload;

  Payload = 0xA5A5A5A5;
  BuildGuidDataHob (&mTestGuid1, &Payload, sizeof (Payload));
  GuidHob = GetFirstGuidHob (&mTestGuid1);
  NextHob = GET_NEXT_HOB (GuidHob);

  UT_ASSERT_EQUAL (GetFirstHob (EFI_HOB_TYPE_MEMORY_ALLOCATION), NULL);
  UT_ASSERT_EQUAL (GetFirstGuidHob (&mTestGuid2), NULL);
  UT_ASSERT_EQUAL (GetNextHob (EFI_HOB_TYPE_GUID_EXTENSION, NextHob), NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildFirmwareVolumeHobs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HOB_FIRMWARE_VOLUME   *FvHob;
  EFI_HOB_FIRMWARE_VOLUME2  *Fv2Hob;

  BuildFvHob (0x120000, 0x34000);
  FvHob = GetFirstHob (EFI_HOB_TYPE_FV);
  UT_ASSERT_NOT_NULL (FvHob);
  UT_ASSERT_EQUAL (FvHob->Header.HobType, EFI_HOB_TYPE_FV);
  UT_ASSERT_EQUAL (FvHob->Header.HobLength, sizeof (EFI_HOB_FIRMWARE_VOLUME));
  UT_ASSERT_EQUAL (FvHob->BaseAddress, 0x120000);
  UT_ASSERT_EQUAL (FvHob->Length, 0x34000);

  BuildFv2Hob (0x560000, 0x78000, &mTestGuid1, &mTestGuid2);
  Fv2Hob = GetFirstHob (EFI_HOB_TYPE_FV2);
  UT_ASSERT_NOT_NULL (Fv2Hob);
  UT_ASSERT_EQUAL (Fv2Hob->Header.HobType, EFI_HOB_TYPE_FV2);
  UT_ASSERT_EQUAL (Fv2Hob->Header.HobLength, sizeof (EFI_HOB_FIRMWARE_VOLUME2));
  UT_ASSERT_EQUAL (Fv2Hob->BaseAddress, 0x560000);
  UT_ASSERT_EQUAL (Fv2Hob->Length, 0x78000);
  UT_ASSERT_TRUE (CompareGuid (&Fv2Hob->FvName, &mTestGuid1));
  UT_ASSERT_TRUE (CompareGuid (&Fv2Hob->FileName, &mTestGuid2));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildCpuHob (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HOB_CPU  *CpuHob;

  FillNextHobStorage (sizeof (EFI_HOB_CPU));

  BuildCpuHob (48, 16);
  CpuHob = GetFirstHob (EFI_HOB_TYPE_CPU);
  UT_ASSERT_NOT_NULL (CpuHob);
  UT_ASSERT_EQUAL (CpuHob->Header.HobType, EFI_HOB_TYPE_CPU);
  UT_ASSERT_EQUAL (CpuHob->Header.HobLength, sizeof (EFI_HOB_CPU));
  UT_ASSERT_EQUAL (CpuHob->SizeOfMemorySpace, 48);
  UT_ASSERT_EQUAL (CpuHob->SizeOfIoSpace, 16);
  UT_ASSERT_TRUE (IsBufferZero (CpuHob->Reserved, sizeof (CpuHob->Reserved)));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildMemoryAllocationHob (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HOB_MEMORY_ALLOCATION  *MemoryHob;

  FillNextHobStorage (sizeof (EFI_HOB_MEMORY_ALLOCATION));

  BuildMemoryAllocationHob (0x900000, 2 * EFI_PAGE_SIZE, EfiRuntimeServicesData);
  MemoryHob = GetFirstHob (EFI_HOB_TYPE_MEMORY_ALLOCATION);
  UT_ASSERT_NOT_NULL (MemoryHob);
  UT_ASSERT_EQUAL (MemoryHob->Header.HobType, EFI_HOB_TYPE_MEMORY_ALLOCATION);
  UT_ASSERT_EQUAL (MemoryHob->Header.HobLength, sizeof (EFI_HOB_MEMORY_ALLOCATION));
  UT_ASSERT_TRUE (CompareGuid (&MemoryHob->AllocDescriptor.Name, &mZeroGuid));
  UT_ASSERT_EQUAL (MemoryHob->AllocDescriptor.MemoryBaseAddress, 0x900000);
  UT_ASSERT_EQUAL (MemoryHob->AllocDescriptor.MemoryLength, 2 * EFI_PAGE_SIZE);
  UT_ASSERT_EQUAL (MemoryHob->AllocDescriptor.MemoryType, EfiRuntimeServicesData);
  UT_ASSERT_TRUE (IsBufferZero (MemoryHob->AllocDescriptor.Reserved, sizeof (MemoryHob->AllocDescriptor.Reserved)));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnsupportedHobBuildersAssert (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_EXPECT_ASSERT_FAILURE (
    BuildResourceDescriptorWithOwnerHob (
      EFI_RESOURCE_SYSTEM_MEMORY,
      EFI_RESOURCE_ATTRIBUTE_PRESENT,
      0x100000,
      EFI_PAGE_SIZE,
      &mTestGuid1
      ),
    NULL
    );
  UT_EXPECT_ASSERT_FAILURE (BuildCvHob (0x200000, EFI_PAGE_SIZE), NULL);
  UT_EXPECT_ASSERT_FAILURE (BuildBspStoreHob (0x300000, EFI_PAGE_SIZE, EfiBootServicesData), NULL);
  UT_EXPECT_ASSERT_FAILURE (BuildStackHob (0x400000, EFI_PAGE_SIZE), NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildModuleAndResourceHobs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HOB_MEMORY_ALLOCATION_MODULE  *ModuleHob;
  EFI_HOB_RESOURCE_DESCRIPTOR       *ResourceHob;

  BuildModuleHob (&mTestGuid1, 0x400000, EFI_PAGE_SIZE, 0x401000);
  ModuleHob = GetFirstHob (EFI_HOB_TYPE_MEMORY_ALLOCATION);
  UT_ASSERT_NOT_NULL (ModuleHob);
  UT_ASSERT_TRUE (CompareGuid (&ModuleHob->MemoryAllocationHeader.Name, &gEfiHobMemoryAllocModuleGuid));
  UT_ASSERT_TRUE (CompareGuid (&ModuleHob->ModuleName, &mTestGuid1));
  UT_ASSERT_EQUAL (ModuleHob->MemoryAllocationHeader.MemoryBaseAddress, 0x400000);
  UT_ASSERT_EQUAL (ModuleHob->MemoryAllocationHeader.MemoryLength, EFI_PAGE_SIZE);
  UT_ASSERT_EQUAL (ModuleHob->EntryPoint, 0x401000);

  BuildResourceDescriptorHob (
    EFI_RESOURCE_SYSTEM_MEMORY,
    EFI_RESOURCE_ATTRIBUTE_PRESENT | EFI_RESOURCE_ATTRIBUTE_INITIALIZED,
    0x800000,
    0x200000
    );
  ResourceHob = GetFirstHob (EFI_HOB_TYPE_RESOURCE_DESCRIPTOR);
  UT_ASSERT_NOT_NULL (ResourceHob);
  UT_ASSERT_EQUAL (ResourceHob->ResourceType, EFI_RESOURCE_SYSTEM_MEMORY);
  UT_ASSERT_EQUAL (ResourceHob->PhysicalStart, 0x800000);
  UT_ASSERT_EQUAL (ResourceHob->ResourceLength, 0x200000);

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

  Status = InitUnitTestFramework (&Framework, UNIT_TEST_NAME, gEfiCallerBaseName, UNIT_TEST_VERSION);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (&Suite, Framework, "T410 Standalone MM HOB Library", "StandaloneMmT410CoreHobLib", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (Suite, "Constructor initializes HOB list", "Constructor", TestConstructorInitializesHobList, TestSetup, NULL, NULL);
  AddTestCase (Suite, "CreateHob rounds length and updates end marker", "CreateHob", TestCreateHobRoundsLengthAndMovesEnd, TestSetup, NULL, NULL);
  AddTestCase (Suite, "CreateHob rejects overflow and exhausted space", "CreateHobInvalid", TestCreateHobRejectsOverflowAndExhaustion, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Builds and finds GUID HOBs", "GuidHob", TestGuidHobBuildAndSearch, TestSetup, NULL, NULL);
  AddTestCase (Suite, "GetNextGuidHob iterates past mismatches", "GuidHobIteration", TestGetNextGuidHobIteratesPastMismatches, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Invalid HOB searches return NULL", "InvalidSearch", TestInvalidHobSearchReturnsNull, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Builds firmware volume HOBs", "FvHobs", TestBuildFirmwareVolumeHobs, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Builds CPU HOB", "CpuHob", TestBuildCpuHob, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Builds memory allocation HOB", "MemoryAllocationHob", TestBuildMemoryAllocationHob, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Unsupported HOB builders assert", "UnsupportedHobs", TestUnsupportedHobBuildersAssert, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Builds module and resource HOBs", "TypedHobs", TestBuildModuleAndResourceHobs, TestSetup, NULL, NULL);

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
