/** @file

  Host-based unit tests for PscMailboxStmm.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <PiMm.h>
#include <HostBasedTestStubLib/MmServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/StandaloneMmOpteeDeviceMem.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/PscMailbox.h>

#define UNIT_TEST_NAME     "PscMailboxStmm Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_REGION_BASE  ((EFI_PHYSICAL_ADDRESS)(UINTN)mMmio)
#define TEST_HANDLE0      ((EFI_HANDLE)(UINTN)0x1000)
#define TEST_HANDLE1      ((EFI_HANDLE)(UINTN)0x2000)

STATIC UINT32                mMmio[0x1200 / sizeof (UINT32)];
STATIC UINT32                mResponseWords[2];
STATIC BOOLEAN               mCompleteCommand;
STATIC EFI_MM_DEVICE_REGION  mDeviceRegions[2];
STATIC EFI_STATUS            mGetRegionsStatus;
STATIC UINT32                mNumRegions;
STATIC UINT32                mSocketNums[2];
STATIC EFI_STATUS            mInstallStatuses[4];
STATIC UINTN                 mInstallCallCount;
STATIC UINTN                 mUninstallCallCount;

extern EFI_GUID  gNVIDIASocketIdProtocolGuid;

#undef STATIC
#define STATIC
#include "../PscMailboxStmm.c"
#undef STATIC
#define STATIC  static

UINTN
EFIAPI
MicroSecondDelay (
  IN UINTN  MicroSeconds
  )
{
  return MicroSeconds;
}

STATIC
UINT32 *
MmioPtr (
  IN UINTN  Address
  )
{
  UINTN  Offset;

  Offset = Address - (UINTN)mMmio;
  assert_true (Offset < sizeof (mMmio));
  assert_int_equal (Offset % sizeof (UINT32), 0);

  return &mMmio[Offset / sizeof (UINT32)];
}

UINT32
EFIAPI
MmioRead32 (
  IN UINTN  Address
  )
{
  return *MmioPtr (Address);
}

UINT32
EFIAPI
MmioWrite32 (
  IN UINTN   Address,
  IN UINT32  Value
  )
{
  *MmioPtr (Address) = Value;

  if ((Address == (UINTN)mMmio + PSC_MAILBOX_OFFSET_EXT_CONTROL) &&
      ((Value & (1U << PSC_MAILBOX_EXT_CONTROL_MBOX_IN_VALID_BIT)) != 0) &&
      mCompleteCommand)
  {
    *MmioPtr ((UINTN)mMmio + PSC_MAILBOX_OFFSET_EXT_CONTROL) &= ~(1U << PSC_MAILBOX_EXT_CONTROL_MBOX_IN_VALID_BIT);
    *MmioPtr ((UINTN)mMmio + PSC_MAILBOX_OFFSET_PSC_CONTROL) |= (1U << PSC_MAILBOX_PSC_CONTROL_MBOX_OUT_VALID_BIT);
    *MmioPtr ((UINTN)mMmio + PSC_MAILBOX_OFFSET_OUT_0)        = mResponseWords[0];
    *MmioPtr ((UINTN)mMmio + PSC_MAILBOX_OFFSET_OUT_0 + 4)    = mResponseWords[1];
  }

  return Value;
}

UINT32
EFIAPI
MmioBitFieldRead32 (
  IN UINTN  Address,
  IN UINTN  StartBit,
  IN UINTN  EndBit
  )
{
  UINT32  Mask;

  Mask = (UINT32)(((UINT64)1 << (EndBit - StartBit + 1)) - 1);
  return (MmioRead32 (Address) >> StartBit) & Mask;
}

UINT32
EFIAPI
MmioBitFieldWrite32 (
  IN UINTN   Address,
  IN UINTN   StartBit,
  IN UINTN   EndBit,
  IN UINT32  Value
  )
{
  UINT32  Mask;
  UINT32  Register;

  if ((Address == (UINTN)mMmio + PSC_MAILBOX_OFFSET_MUTEX) &&
      (StartBit == PSC_MAILBOX_MUTEX_ACQUIRE_BIT))
  {
    *MmioPtr (Address) = (PSC_MAILBOX_MUTEX_STATE_ACQUIRED << PSC_MAILBOX_MUTEX_STATE_BIT) |
                         (PSC_MAILBOX_MUTEX_MY_OWNER << PSC_MAILBOX_MUTEX_OWNER_START_BIT);
    return Value;
  }

  if ((Address == (UINTN)mMmio + PSC_MAILBOX_OFFSET_MUTEX) &&
      (StartBit == PSC_MAILBOX_MUTEX_RELEASE_BIT))
  {
    *MmioPtr (Address) = 0;
    return Value;
  }

  Mask     = (UINT32)((((UINT64)1 << (EndBit - StartBit + 1)) - 1) << StartBit);
  Register = MmioRead32 (Address);
  Register = (Register & ~Mask) | ((Value << StartBit) & Mask);

  return MmioWrite32 (Address, Register);
}

EFI_STATUS
EFIAPI
GetDeviceTypeRegions (
  CONST CHAR8           *DeviceType,
  EFI_MM_DEVICE_REGION  **DeviceRegions,
  UINT32                *NumRegions
  )
{
  UINTN  Size;

  assert_string_equal (DeviceType, "psc-mbox15");
  if (EFI_ERROR (mGetRegionsStatus)) {
    return mGetRegionsStatus;
  }

  Size           = mNumRegions * sizeof (EFI_MM_DEVICE_REGION);
  Size           = (Size == 0) ? sizeof (EFI_MM_DEVICE_REGION) : Size;
  *DeviceRegions = AllocateCopyPool (Size, mDeviceRegions);
  assert_non_null (*DeviceRegions);
  *NumRegions = mNumRegions;

  return EFI_SUCCESS;
}

UINT32
EFIAPI
GetDeviceSocketNum (
  CONST CHAR8  *DeviceRegionName
  )
{
  if (AsciiStrCmp (DeviceRegionName, "psc-mbox15@0") == 0) {
    return mSocketNums[0];
  }

  if (AsciiStrCmp (DeviceRegionName, "psc-mbox15@1") == 0) {
    return mSocketNums[1];
  }

  return MAX_UINT32;
}

STATIC
EFI_STATUS
EFIAPI
TestMmInstallProtocolInterface (
  IN OUT EFI_HANDLE      *UserHandle,
  IN EFI_GUID            *Protocol,
  IN EFI_INTERFACE_TYPE  InterfaceType,
  IN VOID                *Interface
  )
{
  EFI_STATUS  Status;

  assert_non_null (UserHandle);
  assert_true (
    CompareGuid (Protocol, &gNVIDIAPscMailboxProtocolGuid) ||
    CompareGuid (Protocol, &gNVIDIASocketIdProtocolGuid)
    );
  assert_int_equal (InterfaceType, EFI_NATIVE_INTERFACE);
  assert_non_null (Interface);

  Status = mInstallStatuses[mInstallCallCount++];
  if (!EFI_ERROR (Status) && (*UserHandle == NULL)) {
    *UserHandle = (mInstallCallCount <= 2) ? TEST_HANDLE0 : TEST_HANDLE1;
  }

  return Status;
}

STATIC
EFI_STATUS
EFIAPI
TestMmUninstallProtocolInterface (
  IN EFI_HANDLE  UserHandle,
  IN EFI_GUID    *Protocol,
  IN VOID        *Interface
  )
{
  assert_non_null (UserHandle);
  assert_true (
    CompareGuid (Protocol, &gNVIDIAPscMailboxProtocolGuid) ||
    CompareGuid (Protocol, &gNVIDIASocketIdProtocolGuid)
    );
  assert_non_null (Interface);
  mUninstallCallCount++;

  return EFI_SUCCESS;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mMmio, sizeof (mMmio));
  ZeroMem (mDeviceRegions, sizeof (mDeviceRegions));
  ZeroMem (mInstallStatuses, sizeof (mInstallStatuses));
  mResponseWords[0]                   = PSC_MAILBOX_RESPONSE_OK;
  mResponseWords[1]                   = 0;
  mCompleteCommand                    = TRUE;
  mGetRegionsStatus                   = EFI_SUCCESS;
  mNumRegions                         = 1;
  mSocketNums[0]                      = 0;
  mSocketNums[1]                      = 1;
  mInstallCallCount                   = 0;
  mUninstallCallCount                 = 0;
  mDeviceRegions[0].DeviceRegionStart = TEST_REGION_BASE;
  mDeviceRegions[0].DeviceRegionSize  = 0x2000;
  AsciiStrCpyS (mDeviceRegions[0].DeviceRegionName, sizeof (mDeviceRegions[0].DeviceRegionName), "psc-mbox15@0");
  mDeviceRegions[1].DeviceRegionStart = TEST_REGION_BASE;
  mDeviceRegions[1].DeviceRegionSize  = 0x2000;
  AsciiStrCpyS (mDeviceRegions[1].DeviceRegionName, sizeof (mDeviceRegions[1].DeviceRegionName), "psc-mbox15@1");
  mMmio[PSC_MAILBOX_OFFSET_CHANNEL_ID / sizeof (UINT32)] = PSC_MAILBOX_CHANNEL_ID_GP2;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  if (gMmst != NULL) {
    MmServicesTableDeinit ();
  }

  MmServicesTableInit ();
  gMmst->MmInstallProtocolInterface   = TestMmInstallProtocolInterface;
  gMmst->MmUninstallProtocolInterface = TestMmUninstallProtocolInterface;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestCleanup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gMmst != NULL) {
    MmServicesTableDeinit ();
  }
}

STATIC
VOID
InitPrivate (
  OUT PSC_MAILBOX_PRIVATE_DATA  *Private
  )
{
  ZeroMem (Private, sizeof (*Private));
  Private->Signature          = PSC_MAILBOX_SIGNATURE;
  Private->Protocol.DoCommand = PscMailboxDoCommand;
  Private->BaseAddress        = TEST_REGION_BASE;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDoCommandRejectsBadArguments (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_MAILBOX_PRIVATE_DATA  Private;
  PSC_MAILBOX_COMMAND       Command;
  PSC_MAILBOX_RESPONSE      Response;

  InitPrivate (&Private);
  ZeroMem (&Command, sizeof (Command));
  ZeroMem (&Response, sizeof (Response));

  UT_ASSERT_EQUAL (PscMailboxDoCommand (NULL, 1, &Command, sizeof (Command.BootComplete), &Response, sizeof (Response.BootComplete)), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (PscMailboxDoCommand (&Private.Protocol, 0, &Command, sizeof (Command.BootComplete), &Response, sizeof (Response.BootComplete)), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (PscMailboxDoCommand (&Private.Protocol, 1, NULL, sizeof (Command.BootComplete), &Response, sizeof (Response.BootComplete)), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (PscMailboxDoCommand (&Private.Protocol, 1, &Command, 3, &Response, sizeof (Response.BootComplete)), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (PscMailboxDoCommand (&Private.Protocol, 1, &Command, sizeof (Command.BootComplete), NULL, sizeof (Response.BootComplete)), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (PscMailboxDoCommand (&Private.Protocol, 1, &Command, sizeof (Command.BootComplete), &Response, 3), EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDoCommandSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_MAILBOX_PRIVATE_DATA  Private;
  PSC_MAILBOX_COMMAND       Command;
  PSC_MAILBOX_RESPONSE      Response;

  InitPrivate (&Private);
  ZeroMem (&Command, sizeof (Command));
  ZeroMem (&Response, sizeof (Response));
  Command.BootComplete.Command = PSC_MAILBOX_COMMAND_CODE_BOOT_COMPLETE;

  UT_ASSERT_NOT_EFI_ERROR (PscMailboxDoCommand (&Private.Protocol, 5, &Command, sizeof (Command.BootComplete), &Response, sizeof (Response.BootComplete)));
  UT_ASSERT_FALSE (Private.MutexAcquired);
  UT_ASSERT_EQUAL (Response.BootComplete.Status, PSC_MAILBOX_RESPONSE_OK);
  UT_ASSERT_EQUAL (mMmio[PSC_MAILBOX_OFFSET_IN_0 / sizeof (UINT32)], PSC_MAILBOX_COMMAND_CODE_BOOT_COMPLETE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDoCommandTimeoutAndInvalidChannelReleaseMutex (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_MAILBOX_PRIVATE_DATA  Private;
  PSC_MAILBOX_COMMAND       Command;
  PSC_MAILBOX_RESPONSE      Response;

  InitPrivate (&Private);
  ZeroMem (&Command, sizeof (Command));
  ZeroMem (&Response, sizeof (Response));
  Command.BootComplete.Command = PSC_MAILBOX_COMMAND_CODE_BOOT_COMPLETE;

  mCompleteCommand = FALSE;
  UT_EXPECT_ASSERT_FAILURE (
    PscMailboxDoCommand (&Private.Protocol, 1, &Command, sizeof (Command.BootComplete), &Response, sizeof (Response.BootComplete)),
    NULL
    );

  InitPrivate (&Private);
  mCompleteCommand                                       = TRUE;
  mMmio[PSC_MAILBOX_OFFSET_CHANNEL_ID / sizeof (UINT32)] = 0;
  UT_EXPECT_ASSERT_FAILURE (
    PscMailboxDoCommand (&Private.Protocol, 1, &Command, sizeof (Command.BootComplete), &Response, sizeof (Response.BootComplete)),
    NULL
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMutexAcquireRejectsAlreadyHeld (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PSC_MAILBOX_PRIVATE_DATA  Private;

  InitPrivate (&Private);
  Private.MutexAcquired = TRUE;
  UT_EXPECT_ASSERT_FAILURE (PscMailboxMutexAcquire (&Private), NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallsProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNumRegions = 2;

  UT_ASSERT_NOT_EFI_ERROR (PscMailboxStMmInitialize (NULL, gMmst));
  UT_ASSERT_EQUAL (mInstallCallCount, 4);
  UT_ASSERT_EQUAL (mUninstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRejectsBadRegions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetRegionsStatus = EFI_NOT_FOUND;
  UT_ASSERT_EQUAL (PscMailboxStMmInitialize (NULL, gMmst), EFI_NOT_FOUND);

  ResetTestState ();
  mNumRegions = 0;
  UT_ASSERT_EQUAL (PscMailboxStMmInitialize (NULL, gMmst), EFI_INVALID_PARAMETER);

  ResetTestState ();
  mSocketNums[0] = T410_MAX_SOCKETS;
  UT_ASSERT_EQUAL (PscMailboxStMmInitialize (NULL, gMmst), EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeRollsBackInstallFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallStatuses[0] = EFI_DEVICE_ERROR;
  UT_ASSERT_EQUAL (PscMailboxStMmInitialize (NULL, gMmst), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallCallCount, 0);

  ResetTestState ();
  mInstallStatuses[1] = EFI_ACCESS_DENIED;
  UT_ASSERT_EQUAL (PscMailboxStMmInitialize (NULL, gMmst), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);
  UT_ASSERT_EQUAL (mUninstallCallCount, 2);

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
  Status    = InitUnitTestFramework (&Framework, UNIT_TEST_NAME, gEfiCallerBaseName, UNIT_TEST_VERSION);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (&Suite, Framework, "PSC mailbox STMM", "PscMailboxStmm", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Reject invalid command arguments", "DoCommandInvalidArgs", TestDoCommandRejectsBadArguments, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Send command and read response", "DoCommandSuccess", TestDoCommandSuccess, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Timeout and invalid channel release mutex", "DoCommandFailures", TestDoCommandTimeoutAndInvalidChannelReleaseMutex, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Reject already held mutex", "MutexAlreadyHeld", TestMutexAcquireRejectsAlreadyHeld, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Install mailbox and socket protocols", "InitializeSuccess", TestInitializeInstallsProtocols, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Reject invalid region discovery", "InitializeBadRegions", TestInitializeRejectsBadRegions, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Rollback install failures", "InitializeRollback", TestInitializeRollsBackInstallFailures, TestSetup, TestCleanup, NULL);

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
