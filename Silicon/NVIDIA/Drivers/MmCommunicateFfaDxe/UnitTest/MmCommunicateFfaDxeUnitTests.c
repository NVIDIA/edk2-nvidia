/** @file

  Host-based unit tests for MmCommunicateFfaDxe.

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
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#include <Library/ArmSmcLib.h>
#include <Library/BaseMemoryLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/MmCommunication2.h>

#define UNIT_TEST_NAME               "MmCommunicateFfaDxe Unit Tests"
#define UNIT_TEST_VERSION            "1.0"
#define UNIT_TEST_MM_BUFFER_SIZE     256
#define UNIT_TEST_COMM_BUFFER_SIZE   256
#define UNIT_TEST_PCD_SET_HISTORY    4
#define UNIT_TEST_FREE_PAGE_HISTORY  2
#define UNIT_TEST_VA_DELTA           0x1000

STATIC UINT8                 mMmBuffer[UNIT_TEST_MM_BUFFER_SIZE];
STATIC UINT8                 mPrmBuffer[UNIT_TEST_MM_BUFFER_SIZE];
STATIC UINT8                 mCommBuffer[UNIT_TEST_COMM_BUFFER_SIZE];
STATIC ARM_SMC_ARGS          mLastFfaArgs;
STATIC ARM_SMC_ARGS          mLastArmSmcArgs;
STATIC UINTN                 mFfaSmcCallCount;
STATIC UINTN                 mDelayCallCount;
STATIC UINTN                 mArmSmcCallCount;
STATIC UINTN                 mArmSmcResponseArg2;
STATIC UINTN                 mPcdSet64CallCount;
STATIC UINTN                 mPcdSet64LastToken;
STATIC UINT64                mPcdSet64LastValue;
STATIC UINTN                 mPcdSet64Tokens[UNIT_TEST_PCD_SET_HISTORY];
STATIC UINT64                mPcdSet64Values[UNIT_TEST_PCD_SET_HISTORY];
STATIC UINTN                 mPcdGet8Token;
STATIC UINT8                 mPcdMaxRetries;
STATIC UINT64                mPcdRetryBackOffUs;
STATIC UINTN                 mFfaResponseArg0;
STATIC UINTN                 mFfaResponseArg2;
STATIC UINTN                 mFfaResponseArg5;
STATIC UINTN                 mFfaResponseArg6;
STATIC EFI_STATUS            mConvertPointerStatus;
STATIC UINTN                 mConvertPointerFailureCall;
STATIC UINTN                 mConvertPointerCallCount;
STATIC VOID                  **mConvertPointerAddresses[2];
STATIC UINTN                 mFreePagesCallCount;
STATIC EFI_PHYSICAL_ADDRESS  mFreePagesMemory[UNIT_TEST_FREE_PAGE_HISTORY];
STATIC UINTN                 mFreePagesPages[UNIT_TEST_FREE_PAGE_HISTORY];
EFI_DXE_SERVICES             *gDS = NULL;

RETURN_STATUS
EFIAPI
UnitTestPcdSet64S (
  IN UINTN   TokenNumber,
  IN UINT64  Value
  )
{
  if (mPcdSet64CallCount < ARRAY_SIZE (mPcdSet64Tokens)) {
    mPcdSet64Tokens[mPcdSet64CallCount] = TokenNumber;
    mPcdSet64Values[mPcdSet64CallCount] = Value;
  }

  mPcdSet64CallCount++;
  mPcdSet64LastToken = TokenNumber;
  mPcdSet64LastValue = Value;
  return RETURN_SUCCESS;
}

STATIC
UINT8
UnitTestPcdGet8 (
  IN UINTN  TokenNumber
  )
{
  mPcdGet8Token = TokenNumber;
  return mPcdMaxRetries;
}

STATIC
UINT64
UnitTestPcdGet64 (
  IN UINTN  TokenNumber
  )
{
  if (TokenNumber == _PCD_TOKEN_PcdMmCommRetryBackOffUs) {
    return mPcdRetryBackOffUs;
  }

  return 0;
}

STATIC
BOOLEAN
UnitTestPcdGetBool (
  IN UINTN  TokenNumber
  )
{
  return TRUE;
}

STATIC
UINT32
UnitTestPcdGet32 (
  IN UINTN  TokenNumber
  )
{
  return 0;
}

#undef PcdSet64S
#define PcdSet64S(TokenName, Value)  UnitTestPcdSet64S (_PCD_TOKEN_##TokenName, Value)

#undef PcdGet8
#define PcdGet8(TokenName)  UnitTestPcdGet8 (_PCD_TOKEN_##TokenName)

#undef PcdGet64
#define PcdGet64(TokenName)  UnitTestPcdGet64 (_PCD_TOKEN_##TokenName)

#undef PcdGetBool
#define PcdGetBool(TokenName)  UnitTestPcdGetBool (_PCD_TOKEN_##TokenName)

#undef PcdGet32
#define PcdGet32(TokenName)  UnitTestPcdGet32 (_PCD_TOKEN_##TokenName)

#ifndef MDE_CPU_AARCH64
#define UNIT_TEST_DEFINED_MDE_CPU_AARCH64
#define MDE_CPU_AARCH64
#endif

#undef STATIC
#define STATIC
#include "../MmCommunication.c"
#undef STATIC
#define STATIC  static
#undef PcdGet32
#undef PcdGetBool
#undef PcdGet64
#undef PcdGet8
#undef PcdSet64S

#ifdef UNIT_TEST_DEFINED_MDE_CPU_AARCH64
  #undef MDE_CPU_AARCH64
  #undef UNIT_TEST_DEFINED_MDE_CPU_AARCH64
#endif

VOID
ArmCallSmc (
  IN OUT ARM_SMC_ARGS  *Args
  )
{
  mArmSmcCallCount++;
  CopyMem (&mLastArmSmcArgs, Args, sizeof (mLastArmSmcArgs));
  Args->Arg2 = mArmSmcResponseArg2;
}

VOID
StmmFfaSmc (
  IN OUT ARM_SMC_ARGS  *Args
  )
{
  mFfaSmcCallCount++;
  CopyMem (&mLastFfaArgs, Args, sizeof (mLastFfaArgs));

  Args->Arg0 = mFfaResponseArg0;
  Args->Arg2 = mFfaResponseArg2;
  Args->Arg5 = mFfaResponseArg5;
  Args->Arg6 = mFfaResponseArg6;
}

UINTN
EFIAPI
MicroSecondDelay (
  IN UINTN  MicroSeconds
  )
{
  mDelayCallCount++;
  assert_int_equal (MicroSeconds, mPcdRetryBackOffUs);
  return MicroSeconds;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestConvertPointer (
  IN UINTN  DebugDisposition,
  IN VOID   **Address
  )
{
  EFI_STATUS  Status;

  mConvertPointerCallCount++;
  if (mConvertPointerCallCount <= ARRAY_SIZE (mConvertPointerAddresses)) {
    mConvertPointerAddresses[mConvertPointerCallCount - 1] = Address;
  }

  assert_int_equal (DebugDisposition, EFI_OPTIONAL_PTR);

  if (mConvertPointerCallCount == mConvertPointerFailureCall) {
    return EFI_DEVICE_ERROR;
  }

  Status = mConvertPointerStatus;
  if (!EFI_ERROR (Status) && (Address != NULL) && (*Address != NULL)) {
    *Address = (VOID *)((UINTN)*Address + UNIT_TEST_VA_DELTA);
  }

  return Status;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestFreePages (
  IN EFI_PHYSICAL_ADDRESS  Memory,
  IN UINTN                 Pages
  )
{
  if (mFreePagesCallCount < ARRAY_SIZE (mFreePagesMemory)) {
    mFreePagesMemory[mFreePagesCallCount] = Memory;
    mFreePagesPages[mFreePagesCallCount]  = Pages;
  }

  mFreePagesCallCount++;
  return EFI_SUCCESS;
}

STATIC
UINTN
MmCommunicateHeaderSize (
  VOID
  )
{
  return sizeof (((EFI_MM_COMMUNICATE_HEADER *)0)->HeaderGuid) +
         sizeof (((EFI_MM_COMMUNICATE_HEADER *)0)->MessageLength);
}

STATIC
EFI_MM_COMMUNICATE_HEADER *
InitCommBuffer (
  IN UINTN  MessageLength
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;
  UINTN                      Index;

  ZeroMem (mCommBuffer, sizeof (mCommBuffer));
  Header                = (EFI_MM_COMMUNICATE_HEADER *)mCommBuffer;
  Header->MessageLength = MessageLength;
  for (Index = 0; Index < MessageLength; Index++) {
    Header->Data[Index] = (UINT8)(0xA0 + Index);
  }

  return Header;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mMmBuffer, sizeof (mMmBuffer));
  ZeroMem (mPrmBuffer, sizeof (mPrmBuffer));
  ZeroMem (mCommBuffer, sizeof (mCommBuffer));
  ZeroMem (&mLastFfaArgs, sizeof (mLastFfaArgs));
  ZeroMem (&mLastArmSmcArgs, sizeof (mLastArmSmcArgs));
  ZeroMem (mPcdSet64Tokens, sizeof (mPcdSet64Tokens));
  ZeroMem (mPcdSet64Values, sizeof (mPcdSet64Values));
  ZeroMem (mConvertPointerAddresses, sizeof (mConvertPointerAddresses));
  ZeroMem (mFreePagesMemory, sizeof (mFreePagesMemory));
  ZeroMem (mFreePagesPages, sizeof (mFreePagesPages));

  mNsCommBuffMemRegion.PhysicalBase  = (EFI_PHYSICAL_ADDRESS)(UINTN)mMmBuffer;
  mNsCommBuffMemRegion.VirtualBase   = (EFI_PHYSICAL_ADDRESS)(UINTN)mMmBuffer;
  mNsCommBuffMemRegion.Length        = sizeof (mMmBuffer);
  mPrmCommBuffMemRegion.PhysicalBase = (EFI_PHYSICAL_ADDRESS)(UINTN)mPrmBuffer;
  mPrmCommBuffMemRegion.VirtualBase  = (EFI_PHYSICAL_ADDRESS)(UINTN)mPrmBuffer;
  mPrmCommBuffMemRegion.Length       = sizeof (mPrmBuffer);
  StmmVmId                           = 0x8002;

  mFfaSmcCallCount           = 0;
  mDelayCallCount            = 0;
  mArmSmcCallCount           = 0;
  mArmSmcResponseArg2        = ARM_FFA_RET_SUCCESS;
  mPcdSet64CallCount         = 0;
  mPcdSet64LastToken         = 0;
  mPcdSet64LastValue         = 0;
  mPcdGet8Token              = 0;
  mPcdMaxRetries             = 2;
  mPcdRetryBackOffUs         = 7;
  mFfaResponseArg0           = ARM_FID_FFA_MSG_SEND_DIRECT_RESP;
  mFfaResponseArg2           = ARM_SMC_MM_RET_SUCCESS;
  mFfaResponseArg5           = 0;
  mFfaResponseArg6           = 0;
  mConvertPointerStatus      = EFI_SUCCESS;
  mConvertPointerFailureCall = 0;
  mConvertPointerCallCount   = 0;
  mFreePagesCallCount        = 0;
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
TestRuntimeSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  if (gRT != NULL) {
    UefiRuntimeServicesTableDeinit (FALSE);
  }

  UefiRuntimeServicesTableInit (FALSE);
  gRT->ConvertPointer = UnitTestConvertPointer;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestRuntimeTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gRT != NULL) {
    UefiRuntimeServicesTableDeinit (FALSE);
  }
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBootServicesSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->FreePages = UnitTestFreePages;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestBootServicesTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateRejectsNullBuffers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Size;

  Size = sizeof (EFI_MM_COMMUNICATE_HEADER);
  UT_ASSERT_STATUS_EQUAL (
    MmCommunication2Communicate (
      &mMmCommunication2,
      &mNsCommBuffMemRegion,
      NULL,
      mCommBuffer,
      &Size
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    MmCommunication2Communicate (
      &mMmCommunication2,
      &mNsCommBuffMemRegion,
      mCommBuffer,
      NULL,
      &Size
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mFfaSmcCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateRejectsSmallCommSize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;
  UINTN                      Size;

  Header = InitCommBuffer (8);
  Size   = MmCommunicateHeaderSize () + Header->MessageLength - 1;

  UT_ASSERT_STATUS_EQUAL (
    MmCommunication2Communicate (
      &mMmCommunication2,
      &mNsCommBuffMemRegion,
      mCommBuffer,
      mCommBuffer,
      &Size
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mFfaSmcCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateReportsMaxBufferForZeroOrOversize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;
  UINTN                      Size;

  Header = InitCommBuffer (8);
  Size   = 0;
  UT_ASSERT_STATUS_EQUAL (
    MmCommunication2Communicate (
      &mMmCommunication2,
      &mNsCommBuffMemRegion,
      mCommBuffer,
      mCommBuffer,
      &Size
      ),
    EFI_BAD_BUFFER_SIZE
    );
  UT_ASSERT_EQUAL (Size, mNsCommBuffMemRegion.Length);
  UT_ASSERT_EQUAL (mFfaSmcCallCount, 0);

  Header->MessageLength = sizeof (mMmBuffer);
  Size                  = mNsCommBuffMemRegion.Length;
  UT_ASSERT_STATUS_EQUAL (
    MmCommunication2Communicate (
      &mMmCommunication2,
      &mNsCommBuffMemRegion,
      mCommBuffer,
      mCommBuffer,
      &Size
      ),
    EFI_BAD_BUFFER_SIZE
    );
  UT_ASSERT_EQUAL (Header->MessageLength, mNsCommBuffMemRegion.Length - MmCommunicateHeaderSize ());
  UT_ASSERT_EQUAL (mFfaSmcCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateCopiesPayloadAndSuccessResponse (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;
  EFI_MM_COMMUNICATE_HEADER  *MmHeader;
  UINTN                      Size;

  Header = InitCommBuffer (4);
  Size   = MmCommunicateHeaderSize () + Header->MessageLength;

  UT_ASSERT_NOT_EFI_ERROR (
    MmCommunication2Communicate (
      &mMmCommunication2,
      &mNsCommBuffMemRegion,
      mCommBuffer,
      mCommBuffer,
      &Size
      )
    );

  UT_ASSERT_EQUAL (mFfaSmcCallCount, 1);
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg0, ARM_FID_FFA_MSG_SEND_DIRECT_REQ);
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg1, StmmVmId);
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg3, ARM_SMC_ID_MM_COMMUNICATE_AARCH64);
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg5, mNsCommBuffMemRegion.PhysicalBase);

  MmHeader = (EFI_MM_COMMUNICATE_HEADER *)mMmBuffer;
  UT_ASSERT_EQUAL (MmHeader->MessageLength, Header->MessageLength);
  UT_ASSERT_MEM_EQUAL (MmHeader->Data, Header->Data, Header->MessageLength);
  UT_ASSERT_MEM_EQUAL (((EFI_MM_COMMUNICATE_HEADER *)mCommBuffer)->Data, Header->Data, Header->MessageLength);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateWrappersUseExpectedBuffers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;
  UINTN                      Size;

  Header = InitCommBuffer (4);
  Size   = MmCommunicateHeaderSize () + Header->MessageLength;

  UT_ASSERT_NOT_EFI_ERROR (
    NsMmCommunicate (
      &mMmCommunication2,
      mCommBuffer,
      mCommBuffer,
      &Size
      )
    );
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg5, mNsCommBuffMemRegion.PhysicalBase);
  UT_ASSERT_EQUAL (mFfaSmcCallCount, 1);

  Header = InitCommBuffer (3);
  Size   = MmCommunicateHeaderSize () + Header->MessageLength;

  UT_ASSERT_NOT_EFI_ERROR (
    PrmMmCommunicate (
      &mMmPrmCommunication2,
      mCommBuffer,
      mCommBuffer,
      &Size
      )
    );
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg5, mPrmCommBuffMemRegion.PhysicalBase);
  UT_ASSERT_EQUAL (mFfaSmcCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateTranslatesMmReturnCodes (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Size;

  InitCommBuffer (4);
  Size             = MmCommunicateHeaderSize () + 4;
  mFfaResponseArg2 = ARM_SMC_MM_RET_INVALID_PARAMS;
  UT_ASSERT_STATUS_EQUAL (
    MmCommunication2Communicate (&mMmCommunication2, &mNsCommBuffMemRegion, mCommBuffer, mCommBuffer, &Size),
    EFI_INVALID_PARAMETER
    );

  ResetTestState ();
  InitCommBuffer (4);
  Size             = MmCommunicateHeaderSize () + 4;
  mFfaResponseArg2 = ARM_SMC_MM_RET_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    MmCommunication2Communicate (&mMmCommunication2, &mNsCommBuffMemRegion, mCommBuffer, mCommBuffer, &Size),
    EFI_ACCESS_DENIED
    );

  ResetTestState ();
  InitCommBuffer (4);
  Size             = MmCommunicateHeaderSize () + 4;
  mFfaResponseArg2 = ARM_SMC_MM_RET_NO_MEMORY;
  UT_EXPECT_ASSERT_FAILURE (
    MmCommunication2Communicate (&mMmCommunication2, &mNsCommBuffMemRegion, mCommBuffer, mCommBuffer, &Size),
    NULL
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDirectRequestRetriesInvalidFfaResponse (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ARM_SMC_ARGS  Args;

  ZeroMem (&Args, sizeof (Args));
  Args.Arg3          = STMM_GET_NS_BUFFER;
  mFfaResponseArg0   = ARM_FID_FFA_ERROR;
  mPcdMaxRetries     = 2;
  mPcdRetryBackOffUs = 11;

  UT_ASSERT_STATUS_EQUAL (SendFfaDirectReqStMm (&Args), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mFfaSmcCallCount, 3);
  UT_ASSERT_EQUAL (mDelayCallCount, 2);
  UT_ASSERT_EQUAL (mPcdGet8Token, _PCD_TOKEN_PcdMmCommMaxRetries);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetBufferAddrRequiresVmIdAndReturnsValues (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT64  BufferBase;
  UINT64  BufferSize;

  StmmVmId = 0xFFFF;
  UT_ASSERT_STATUS_EQUAL (GetBufferAddr (STMM_GET_NS_BUFFER, &BufferBase, &BufferSize), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (mFfaSmcCallCount, 0);

  StmmVmId         = 0x8002;
  mFfaResponseArg5 = 0x12345000;
  mFfaResponseArg6 = 0x2000;
  UT_ASSERT_NOT_EFI_ERROR (GetBufferAddr (STMM_GET_NS_BUFFER, &BufferBase, &BufferSize));
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg3, STMM_GET_NS_BUFFER);
  UT_ASSERT_EQUAL (BufferBase, 0x12345000);
  UT_ASSERT_EQUAL (BufferSize, 0x2000);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetNsBufferSetsPcdValues (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mFfaResponseArg5 = 0x87654000;
  mFfaResponseArg6 = 0x4000;

  UT_ASSERT_NOT_EFI_ERROR (GetNsBufferAddr ());
  UT_ASSERT_EQUAL (mPcdSet64CallCount, 2);
  UT_ASSERT_EQUAL (mPcdSet64LastToken, _PCD_TOKEN_PcdMmBufferSize);
  UT_ASSERT_EQUAL (mPcdSet64LastValue, 0x4000);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetErstBufferSetsPcdValues (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mFfaResponseArg5 = 0x10000000;
  mFfaResponseArg6 = 0x8000;

  UT_ASSERT_NOT_EFI_ERROR (GetErstBufferAddr ());
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg3, STMM_GET_ERST_UNCACHED_BUFFER);
  UT_ASSERT_EQUAL (mPcdSet64CallCount, 2);
  UT_ASSERT_EQUAL (mPcdSet64Tokens[0], _PCD_TOKEN_PcdErstBufferBase);
  UT_ASSERT_EQUAL (mPcdSet64Values[0], 0x10000000);
  UT_ASSERT_EQUAL (mPcdSet64Tokens[1], _PCD_TOKEN_PcdErstBufferSize);
  UT_ASSERT_EQUAL (mPcdSet64Values[1], 0x8000);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetErstBufferPropagatesFfaFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mFfaResponseArg0 = ARM_FID_FFA_ERROR;
  mPcdMaxRetries   = 0;

  UT_ASSERT_STATUS_EQUAL (GetErstBufferAddr (), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg3, STMM_GET_ERST_UNCACHED_BUFFER);
  UT_ASSERT_EQUAL (mPcdSet64CallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetPrmBufferStoresRegion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPrmCommBuffMemRegion.PhysicalBase = 0;
  mPrmCommBuffMemRegion.VirtualBase  = 0;
  mPrmCommBuffMemRegion.Length       = 0;
  mFfaResponseArg5                   = 0x20000000;
  mFfaResponseArg6                   = 0x9000;

  UT_ASSERT_NOT_EFI_ERROR (GetPrmBufferAddr ());
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg3, STMM_GET_PRM0_BUFFER);
  UT_ASSERT_EQUAL (mPrmCommBuffMemRegion.PhysicalBase, 0x20000000);
  UT_ASSERT_EQUAL (mPrmCommBuffMemRegion.VirtualBase, 0x20000000);
  UT_ASSERT_EQUAL (mPrmCommBuffMemRegion.Length, 0x9000);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetPrmBufferClearsRegionOnFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mFfaResponseArg0 = ARM_FID_FFA_ERROR;
  mPcdMaxRetries   = 0;

  UT_ASSERT_STATUS_EQUAL (GetPrmBufferAddr (), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mLastFfaArgs.Arg3, STMM_GET_PRM0_BUFFER);
  UT_ASSERT_EQUAL (mPrmCommBuffMemRegion.PhysicalBase, 0);
  UT_ASSERT_EQUAL (mPrmCommBuffMemRegion.VirtualBase, 0);
  UT_ASSERT_EQUAL (mPrmCommBuffMemRegion.Length, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNotifySetVirtualAddressMapConvertsNsAndPrm (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NsBase;
  UINTN  PrmBase;

  NsBase  = (UINTN)mNsCommBuffMemRegion.VirtualBase;
  PrmBase = (UINTN)mPrmCommBuffMemRegion.VirtualBase;

  NotifySetVirtualAddressMap (NULL, NULL);
  UT_ASSERT_EQUAL (mConvertPointerCallCount, 2);
  UT_ASSERT_EQUAL (mConvertPointerAddresses[0], &mNsCommBuffMemRegion.VirtualBase);
  UT_ASSERT_EQUAL (mConvertPointerAddresses[1], &mPrmCommBuffMemRegion.VirtualBase);
  UT_ASSERT_EQUAL (mNsCommBuffMemRegion.VirtualBase, NsBase + UNIT_TEST_VA_DELTA);
  UT_ASSERT_EQUAL (mPrmCommBuffMemRegion.VirtualBase, PrmBase + UNIT_TEST_VA_DELTA);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestNotifySetVirtualAddressMapSkipsMissingPrm (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  NsBase;

  NsBase                            = (UINTN)mNsCommBuffMemRegion.VirtualBase;
  mPrmCommBuffMemRegion.VirtualBase = 0;
  mConvertPointerFailureCall        = 1;

  NotifySetVirtualAddressMap (NULL, NULL);
  UT_ASSERT_EQUAL (mConvertPointerCallCount, 1);
  UT_ASSERT_EQUAL (mConvertPointerAddresses[0], &mNsCommBuffMemRegion.VirtualBase);
  UT_ASSERT_EQUAL (mNsCommBuffMemRegion.VirtualBase, NsBase);
  UT_ASSERT_EQUAL (mPrmCommBuffMemRegion.VirtualBase, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFfaReleaseRxBufferReportsSmcStatus (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (FfaReleaseRxBuffer ());
  UT_ASSERT_EQUAL (mArmSmcCallCount, 1);
  UT_ASSERT_EQUAL (mLastArmSmcArgs.Arg0, ARM_SVC_ID_FFA_RX_RELEASE);
  UT_ASSERT_EQUAL (mLastArmSmcArgs.Arg1, 0);

  ResetTestState ();
  mArmSmcResponseArg2 = 1;

  UT_ASSERT_STATUS_EQUAL (FfaReleaseRxBuffer (), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mArmSmcCallCount, 1);
  UT_ASSERT_EQUAL (mLastArmSmcArgs.Arg0, ARM_SVC_ID_FFA_RX_RELEASE);
  UT_ASSERT_EQUAL (mLastArmSmcArgs.Arg1, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFfaFreeRxTxBuffersUnmapsAndFreesPages (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PHYSICAL_ADDRESS  Rx;
  PHYSICAL_ADDRESS  Tx;

  Rx = 0x30000000;
  Tx = 0x30001000;

  UT_ASSERT_NOT_EFI_ERROR (FfaFreeRxTxBuffers (2, Rx, Tx));
  UT_ASSERT_EQUAL (mArmSmcCallCount, 1);
  UT_ASSERT_EQUAL (mLastArmSmcArgs.Arg0, ARM_SVC_ID_FFA_RXTX_UNMAP);
  UT_ASSERT_EQUAL (mLastArmSmcArgs.Arg1, 0);
  UT_ASSERT_EQUAL (mFreePagesCallCount, 2);
  UT_ASSERT_EQUAL (mFreePagesMemory[0], Tx);
  UT_ASSERT_EQUAL (mFreePagesMemory[1], Rx);
  UT_ASSERT_EQUAL (mFreePagesPages[0], 2);
  UT_ASSERT_EQUAL (mFreePagesPages[1], 2);

  ResetTestState ();
  gBS->FreePages      = UnitTestFreePages;
  mArmSmcResponseArg2 = 1;

  UT_ASSERT_STATUS_EQUAL (FfaFreeRxTxBuffers (1, Rx, Tx), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mArmSmcCallCount, 1);
  UT_ASSERT_EQUAL (mLastArmSmcArgs.Arg0, ARM_SVC_ID_FFA_RXTX_UNMAP);
  UT_ASSERT_EQUAL (mFreePagesCallCount, 2);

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

  Status = CreateUnitTestSuite (&Suite, Framework, "MM FF-A Communication", "MmCommunicateFfaDxe", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (Suite, "Rejects null communication buffers", "NullBuffers", TestCommunicateRejectsNullBuffers, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Rejects CommSize smaller than header payload", "SmallCommSize", TestCommunicateRejectsSmallCommSize, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reports max buffer for zero or oversize", "BadBufferSize", TestCommunicateReportsMaxBufferForZeroOrOversize, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Copies request payload and successful response", "SuccessCopy", TestCommunicateCopiesPayloadAndSuccessResponse, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Wrappers use NS and PRM communication buffers", "WrapperBuffers", TestCommunicateWrappersUseExpectedBuffers, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Translates MM return codes", "ReturnCodes", TestCommunicateTranslatesMmReturnCodes, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Retries invalid FF-A response", "RetryInvalidFfa", TestDirectRequestRetriesInvalidFfaResponse, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Validates VM id and returns buffer values", "GetBufferAddr", TestGetBufferAddrRequiresVmIdAndReturnsValues, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Stores NS buffer discovery in PCDs", "GetNsBufferPcd", TestGetNsBufferSetsPcdValues, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Stores ERST buffer discovery in PCDs", "GetErstBufferPcd", TestGetErstBufferSetsPcdValues, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Propagates ERST buffer discovery failure", "GetErstBufferFailure", TestGetErstBufferPropagatesFfaFailure, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Stores PRM communication buffer discovery", "GetPrmBuffer", TestGetPrmBufferStoresRegion, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Clears PRM communication buffer on failure", "GetPrmBufferFailure", TestGetPrmBufferClearsRegionOnFailure, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Converts NS and PRM runtime pointers", "NotifyConvertPointers", TestNotifySetVirtualAddressMapConvertsNsAndPrm, TestRuntimeSetup, TestRuntimeTeardown, NULL);
  AddTestCase (Suite, "Skips absent PRM runtime pointer", "NotifySkipPrm", TestNotifySetVirtualAddressMapSkipsMissingPrm, TestRuntimeSetup, TestRuntimeTeardown, NULL);
  AddTestCase (Suite, "Reports FF-A RX release status", "FfaReleaseRx", TestFfaReleaseRxBufferReportsSmcStatus, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Unmaps and frees FF-A RX/TX buffers", "FfaFreeRxTx", TestFfaFreeRxTxBuffersUnmapsAndFreesPages, TestBootServicesSetup, TestBootServicesTeardown, NULL);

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
