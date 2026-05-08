/** @file

  Host-based unit tests for StandaloneMmGetBuffers.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiMm.h>
#ifndef MDE_CPU_AARCH64
#define UNIT_TEST_DEFINED_MDE_CPU_AARCH64
#define MDE_CPU_AARCH64
#endif
#include <Library/ArmFfaLib.h>
#ifdef UNIT_TEST_DEFINED_MDE_CPU_AARCH64
  #undef MDE_CPU_AARCH64
  #undef UNIT_TEST_DEFINED_MDE_CPU_AARCH64
#endif
#include <Library/ArmStandaloneMmCoreEntryPoint.h>
#include <Library/BaseMemoryLib.h>
#include <Library/HobLib.h>
#include <Library/StandaloneMmOpteeDeviceMem.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Guid/MmramMemoryReserve.h>

#define UNIT_TEST_NAME         "StandaloneMmGetBuffers Unit Tests"
#define UNIT_TEST_VERSION      "1.0"
#define UNIT_TEST_HOB_SIZE     2048
#define UNIT_TEST_MM_NS_BASE   0x10000000ULL
#define UNIT_TEST_MM_NS_SIZE   0x00002000ULL
#define UNIT_TEST_MM_S_BASE    0x20000000ULL
#define UNIT_TEST_MM_S_SIZE    0x00004000ULL
#define UNIT_TEST_MM_PRM_BASE  0x30000000ULL
#define UNIT_TEST_MM_PRM_SIZE  0x00008000ULL

typedef struct {
  EFI_MMRAM_HOB_DESCRIPTOR_BLOCK    Header;
  EFI_MMRAM_DESCRIPTOR              ExtraDescriptor[2];
} TEST_MMRAM_HOB_DESCRIPTOR_BLOCK;

STATIC UINT8                       mHobBuffer[UNIT_TEST_HOB_SIZE];
STATIC UINTN                       mMmiRegisterCallCount;
STATIC EFI_STATUS                  mMmiRegisterStatus;
STATIC EFI_HANDLE                  mRegisteredHandle;
STATIC EFI_MM_HANDLER_ENTRY_POINT  mRegisteredHandler;
STATIC CONST EFI_GUID              *mRegisteredHandlerGuid;
STATIC EFI_MM_SYSTEM_TABLE         mMmSystemTable;

#undef STATIC
#define STATIC
#include "../../../Library/StandaloneMmT410CoreHobLib/Arm/StandaloneMmCoreHobLib.c"
#include "../../../Library/StandaloneMmT410CoreHobLib/Arm/StandaloneMmCoreHobLibInternal.c"
#include "../../../Library/StandaloneMmT410CoreHobLib/Common.c"
#include "../StandaloneMmGetBuffers.c"
#undef STATIC
#define STATIC  static

EFI_STATUS
EFIAPI
MockMmiHandlerRegister (
  IN  EFI_MM_HANDLER_ENTRY_POINT  Handler,
  IN  CONST EFI_GUID              *HandlerType OPTIONAL,
  OUT EFI_HANDLE                  *DispatchHandle
  )
{
  mMmiRegisterCallCount++;
  mRegisteredHandler     = Handler;
  mRegisteredHandlerGuid = HandlerType;

  if (EFI_ERROR (mMmiRegisterStatus)) {
    return mMmiRegisterStatus;
  }

  mRegisteredHandle = (EFI_HANDLE)&mRegisteredHandle;
  *DispatchHandle   = mRegisteredHandle;
  return EFI_SUCCESS;
}

STATIC
VOID
BuildBufferDescriptorHob (
  IN CONST EFI_GUID  *Guid,
  IN UINT64          Base,
  IN UINT64          Size
  )
{
  EFI_MMRAM_DESCRIPTOR  Descriptor;

  ZeroMem (&Descriptor, sizeof (Descriptor));
  Descriptor.PhysicalStart = Base;
  Descriptor.CpuStart      = Base;
  Descriptor.PhysicalSize  = Size;
  Descriptor.RegionState   = EFI_CACHEABLE | EFI_ALLOCATED;

  BuildGuidDataHob (Guid, &Descriptor, sizeof (Descriptor));
}

STATIC
VOID
BuildMmramReserveHob (
  IN UINT64  SecureBase,
  IN UINT64  SecureSize
  )
{
  TEST_MMRAM_HOB_DESCRIPTOR_BLOCK  Block;

  ZeroMem (&Block, sizeof (Block));
  Block.Header.NumberOfMmReservedRegions                                     = 3;
  Block.Header.Descriptor[MMRAM_DESC_IDX_IMAGE].PhysicalStart                = 0x50000000;
  Block.Header.Descriptor[MMRAM_DESC_IDX_IMAGE].PhysicalSize                 = 0x1000;
  Block.Header.Descriptor[MMRAM_DESC_IDX_SECURE_SHARED_BUFFER].PhysicalStart = SecureBase;
  Block.Header.Descriptor[MMRAM_DESC_IDX_SECURE_SHARED_BUFFER].CpuStart      = SecureBase;
  Block.Header.Descriptor[MMRAM_DESC_IDX_SECURE_SHARED_BUFFER].PhysicalSize  = SecureSize;
  Block.Header.Descriptor[MMRAM_DESC_IDX_SECURE_SHARED_BUFFER].RegionState   = EFI_CACHEABLE | EFI_ALLOCATED;

  BuildGuidDataHob (
    &gEfiMmPeiMmramMemoryReserveGuid,
    &Block,
    sizeof (Block)
    );
}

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

  mMmiRegisterCallCount  = 0;
  mMmiRegisterStatus     = EFI_SUCCESS;
  mRegisteredHandle      = NULL;
  mRegisteredHandler     = NULL;
  mRegisteredHandlerGuid = NULL;
  ZeroMem (&mMmSystemTable, sizeof (mMmSystemTable));
  mMmSystemTable.MmiHandlerRegister = MockMmiHandlerRegister;
  gMmst                             = &mMmSystemTable;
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
TestMsgHandlerRejectsMissingOrSmallBuffer (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  DIRECT_MSG_ARGS  Args;
  UINTN            Size;

  Size = sizeof (Args);
  UT_ASSERT_NOT_EFI_ERROR (StandaloneMmGetBuffersMsgHandler (NULL, NULL, NULL, &Size));
  UT_ASSERT_NOT_EFI_ERROR (StandaloneMmGetBuffersMsgHandler (NULL, NULL, &Args, NULL));

  Size = sizeof (Args) - 1;
  UT_ASSERT_STATUS_EQUAL (
    StandaloneMmGetBuffersMsgHandler (NULL, NULL, &Args, &Size),
    EFI_BUFFER_TOO_SMALL
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMsgHandlerReturnsNsBufferFromGuidHob (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  DIRECT_MSG_ARGS  Args;
  UINTN            Size;

  BuildBufferDescriptorHob (
    &gEfiStandaloneMmNonSecureBufferGuid,
    UNIT_TEST_MM_NS_BASE,
    UNIT_TEST_MM_NS_SIZE
    );

  ZeroMem (&Args, sizeof (Args));
  Args.Arg0 = GET_MM_NS_BUFFER_FID;
  Size      = sizeof (Args);

  UT_ASSERT_NOT_EFI_ERROR (StandaloneMmGetBuffersMsgHandler (NULL, NULL, &Args, &Size));
  UT_ASSERT_EQUAL (Args.Arg0, EFI_SUCCESS);
  UT_ASSERT_EQUAL (Args.Arg1, UNIT_TEST_MM_NS_BASE);
  UT_ASSERT_EQUAL (Args.Arg2, UNIT_TEST_MM_NS_SIZE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMsgHandlerReturnsPrmBufferFromGuidHob (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  DIRECT_MSG_ARGS  Args;
  UINTN            Size;

  BuildBufferDescriptorHob (
    &gNVIDIAPrmBufferGuid,
    UNIT_TEST_MM_PRM_BASE,
    UNIT_TEST_MM_PRM_SIZE
    );

  ZeroMem (&Args, sizeof (Args));
  Args.Arg0 = GET_MM_PRM_BUFFER_FID;
  Size      = sizeof (Args);

  UT_ASSERT_NOT_EFI_ERROR (StandaloneMmGetBuffersMsgHandler (NULL, NULL, &Args, &Size));
  UT_ASSERT_EQUAL (Args.Arg0, EFI_SUCCESS);
  UT_ASSERT_EQUAL (Args.Arg1, UNIT_TEST_MM_PRM_BASE);
  UT_ASSERT_EQUAL (Args.Arg2, UNIT_TEST_MM_PRM_SIZE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMsgHandlerReturnsSecureBufferFromMmramHob (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  DIRECT_MSG_ARGS  Args;
  UINTN            Size;

  BuildMmramReserveHob (UNIT_TEST_MM_S_BASE, UNIT_TEST_MM_S_SIZE);

  ZeroMem (&Args, sizeof (Args));
  Args.Arg0 = GET_MM_S_BUFFER_FID;
  Size      = sizeof (Args);

  UT_ASSERT_NOT_EFI_ERROR (StandaloneMmGetBuffersMsgHandler (NULL, NULL, &Args, &Size));
  UT_ASSERT_EQUAL (Args.Arg0, EFI_SUCCESS);
  UT_ASSERT_EQUAL (Args.Arg1, UNIT_TEST_MM_S_BASE);
  UT_ASSERT_EQUAL (Args.Arg2, UNIT_TEST_MM_S_SIZE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMsgHandlerReportsUnsupportedForMissingOrZeroHobs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  DIRECT_MSG_ARGS  Args;
  UINTN            Size;

  ZeroMem (&Args, sizeof (Args));
  Args.Arg0 = GET_MM_NS_BUFFER_FID;
  Size      = sizeof (Args);
  UT_ASSERT_STATUS_EQUAL (
    StandaloneMmGetBuffersMsgHandler (NULL, NULL, &Args, &Size),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (Args.Arg0, EFI_UNSUPPORTED);

  ResetTestState ();
  BuildBufferDescriptorHob (&gEfiStandaloneMmNonSecureBufferGuid, 0, UNIT_TEST_MM_NS_SIZE);
  Args.Arg0 = GET_MM_NS_BUFFER_FID;
  UT_ASSERT_STATUS_EQUAL (
    StandaloneMmGetBuffersMsgHandler (NULL, NULL, &Args, &Size),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (Args.Arg0, EFI_UNSUPPORTED);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMsgHandlerRejectsUnknownFid (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  DIRECT_MSG_ARGS  Args;
  UINTN            Size;

  ZeroMem (&Args, sizeof (Args));
  Args.Arg0 = 0xDEADBEEF;
  Size      = sizeof (Args);

  UT_ASSERT_STATUS_EQUAL (
    StandaloneMmGetBuffersMsgHandler (NULL, NULL, &Args, &Size),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (Args.Arg0, EFI_UNSUPPORTED);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointRegistersHandler (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (StandaloneMmGetBuffersEntryPoint (NULL, &mMmSystemTable));
  UT_ASSERT_EQUAL (mMmiRegisterCallCount, 1);
  UT_ASSERT_EQUAL (mRegisteredHandler, StandaloneMmGetBuffersMsgHandler);
  UT_ASSERT_TRUE (CompareGuid (mRegisteredHandlerGuid, &gNVIDIAStandaloneMmBuffersGuid));

  ResetTestState ();
  mMmiRegisterStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    StandaloneMmGetBuffersEntryPoint (NULL, &mMmSystemTable),
    EFI_ACCESS_DENIED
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

  Status = InitUnitTestFramework (&Framework, UNIT_TEST_NAME, gEfiCallerBaseName, UNIT_TEST_VERSION);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (&Suite, Framework, "Standalone MM Buffer Discovery", "StandaloneMmGetBuffers", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (Suite, "Rejects missing or undersized communication buffers", "InvalidBuffer", TestMsgHandlerRejectsMissingOrSmallBuffer, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Returns non-secure buffer from GUID HOB", "NsBuffer", TestMsgHandlerReturnsNsBufferFromGuidHob, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Returns PRM buffer from GUID HOB", "PrmBuffer", TestMsgHandlerReturnsPrmBufferFromGuidHob, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Returns secure buffer from MMRAM HOB", "SecureBuffer", TestMsgHandlerReturnsSecureBufferFromMmramHob, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reports unsupported for missing or invalid HOBs", "MissingHobs", TestMsgHandlerReportsUnsupportedForMissingOrZeroHobs, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Rejects unknown FID", "UnknownFid", TestMsgHandlerRejectsUnknownFid, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Registers MMI handler at entry point", "EntryPoint", TestEntryPointRegistersHandler, TestSetup, NULL, NULL);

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
