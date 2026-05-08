/** @file

  Host-based unit tests for ErotQspiStmm.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiMm.h>
#include <HostBasedTestStubLib/MmServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/ErotQspiLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/StandaloneMmOpteeDeviceMem.h>
#include <Library/TegraPlatformInfoLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/EmbeddedGpio.h>
#include <Protocol/QspiController.h>

#define UNIT_TEST_NAME      "ErotQspiStmm Unit Tests"
#define UNIT_TEST_VERSION   "1.0"
#define TEST_QSPI_HANDLE0   ((EFI_HANDLE)(UINTN)0x11110000)
#define TEST_QSPI_HANDLE1   ((EFI_HANDLE)(UINTN)0x11110001)
#define TEST_EROT_HANDLE0   ((EFI_HANDLE)(UINTN)0x22220000)
#define TEST_EROT_HANDLE1   ((EFI_HANDLE)(UINTN)0x22220001)
#define TEST_SOCKET0        2
#define TEST_SOCKET1        3
#define TEST_CHIP_SELECT    EROT_QSPI_CHIP_SELECT_DEFAULT
#define TEST_EROT_GPIO_PIN  68
#define TEST_MAX_EROTS      4

STATIC NVIDIA_QSPI_CONTROLLER_PROTOCOL  mQspi0;
STATIC NVIDIA_QSPI_CONTROLLER_PROTOCOL  mQspi1;
STATIC EMBEDDED_GPIO                    mGpio;
STATIC EFI_HANDLE                       mLocatedHandles[TEST_MAX_EROTS];
STATIC EROT_QSPI_PRIVATE_DATA           mPrivateStorage[TEST_MAX_EROTS];
STATIC UINT32                           mSocketIds[TEST_MAX_EROTS];
STATIC TEGRA_PLATFORM_TYPE              mPlatformType;
STATIC EFI_STATUS                       mMmLocateHandleStatus;
STATIC EFI_STATUS                       mMmLocateProtocolStatus;
STATIC EFI_STATUS                       mQspiHandleProtocolStatus;
STATIC EFI_STATUS                       mSocketHandleProtocolStatus;
STATIC EFI_STATUS                       mErotQspiLibInitStatus;
STATIC EFI_STATUS                       mErotQspiAddErotStatus;
STATIC EFI_STATUS                       mInstallStatus[TEST_MAX_EROTS];
STATIC UINTN                            mLocatedHandleCount;
STATIC UINTN                            mMmLocateHandleCallCount;
STATIC UINTN                            mMmLocateProtocolCallCount;
STATIC UINTN                            mMmHandleProtocolCallCount;
STATIC UINTN                            mQspiHandleProtocolCallCount;
STATIC UINTN                            mSocketHandleProtocolCallCount;
STATIC UINTN                            mErotQspiLibInitCallCount;
STATIC UINTN                            mErotQspiAddErotCallCount;
STATIC UINTN                            mErotQspiLibDeinitCallCount;
STATIC UINTN                            mInstallCallCount;
STATIC UINTN                            mLastLibInitNumDevices;
STATIC NVIDIA_QSPI_CONTROLLER_PROTOCOL  *mLastAddErotQspi;
STATIC UINT8                            mLastAddErotChipSelect;
STATIC UINT8                            mLastAddErotSocket;
STATIC EROT_QSPI_GPIO                   mLastAddErotGpio;
STATIC EFI_HANDLE                       mLastInstallHandle;
STATIC BOOLEAN                          mReturnNullQspi;

#undef STATIC
#define STATIC
#include "../ErotQspiStmm.c"
#undef STATIC
#define STATIC  static

EROT_QSPI_PRIVATE_DATA  *mPrivate;
UINTN                   mNumErotQspis;

TEGRA_PLATFORM_TYPE
EFIAPI
GetPlatformTypeMm (
  VOID
  )
{
  return mPlatformType;
}

EFI_STATUS
EFIAPI
ErotQspiLibInit (
  IN UINTN  NumDevices
  )
{
  mErotQspiLibInitCallCount++;
  mLastLibInitNumDevices = NumDevices;

  if (EFI_ERROR (mErotQspiLibInitStatus)) {
    return mErotQspiLibInitStatus;
  }

  mPrivate = mPrivateStorage;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
ErotQspiAddErot (
  IN NVIDIA_QSPI_CONTROLLER_PROTOCOL  *Qspi,
  IN UINT8                            ChipSelect,
  IN UINT8                            Socket,
  IN CONST EROT_QSPI_GPIO             *Gpio
  )
{
  mErotQspiAddErotCallCount++;
  mLastAddErotQspi       = Qspi;
  mLastAddErotChipSelect = ChipSelect;
  mLastAddErotSocket     = Socket;
  ZeroMem (&mLastAddErotGpio, sizeof (mLastAddErotGpio));
  if (Gpio != NULL) {
    mLastAddErotGpio = *Gpio;
  }

  if (EFI_ERROR (mErotQspiAddErotStatus)) {
    return mErotQspiAddErotStatus;
  }

  mPrivate[mNumErotQspis].Handle = (mNumErotQspis == 0) ? TEST_EROT_HANDLE0 : TEST_EROT_HANDLE1;
  mNumErotQspis++;
  return EFI_SUCCESS;
}

VOID
EFIAPI
ErotQspiLibDeinit (
  VOID
  )
{
  mErotQspiLibDeinitCallCount++;
  mPrivate      = NULL;
  mNumErotQspis = 0;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmLocateHandle (
  IN     EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN     EFI_GUID                *Protocol OPTIONAL,
  IN     VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN                   *BufferSize,
  OUT    EFI_HANDLE              *Buffer
  )
{
  UINTN  RequiredSize;
  UINTN  Index;

  mMmLocateHandleCallCount++;
  assert_int_equal (SearchType, ByProtocol);
  assert_true (CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid));
  assert_null (SearchKey);
  assert_non_null (BufferSize);

  if (EFI_ERROR (mMmLocateHandleStatus)) {
    return mMmLocateHandleStatus;
  }

  RequiredSize = mLocatedHandleCount * sizeof (EFI_HANDLE);
  if (*BufferSize < RequiredSize) {
    *BufferSize = RequiredSize;
    return EFI_BUFFER_TOO_SMALL;
  }

  assert_non_null (Buffer);
  for (Index = 0; Index < mLocatedHandleCount; Index++) {
    Buffer[Index] = mLocatedHandles[Index];
  }

  *BufferSize = RequiredSize;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmLocateProtocol (
  IN  EFI_GUID  *Protocol,
  IN  VOID      *Registration OPTIONAL,
  OUT VOID      **Interface
  )
{
  mMmLocateProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gEmbeddedGpioProtocolGuid));
  assert_null (Registration);
  assert_non_null (Interface);

  if (EFI_ERROR (mMmLocateProtocolStatus)) {
    return mMmLocateProtocolStatus;
  }

  *Interface = &mGpio;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  UINTN  Index;

  mMmHandleProtocolCallCount++;
  assert_non_null (Protocol);
  assert_non_null (Interface);

  for (Index = 0; Index < mLocatedHandleCount; Index++) {
    if (Handle == mLocatedHandles[Index]) {
      break;
    }
  }

  assert_true (Index < mLocatedHandleCount);

  if (CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid)) {
    mQspiHandleProtocolCallCount++;
    if (EFI_ERROR (mQspiHandleProtocolStatus)) {
      return mQspiHandleProtocolStatus;
    }

    *Interface = mReturnNullQspi ? NULL : (VOID *)((Index == 0) ? &mQspi0 : &mQspi1);
    return EFI_SUCCESS;
  }

  assert_true (CompareGuid (Protocol, &gNVIDIASocketIdProtocolGuid));
  mSocketHandleProtocolCallCount++;
  if (EFI_ERROR (mSocketHandleProtocolStatus)) {
    return mSocketHandleProtocolStatus;
  }

  *Interface = &mSocketIds[Index];
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmInstallProtocolInterface (
  IN OUT EFI_HANDLE      *UserHandle,
  IN EFI_GUID            *Protocol,
  IN EFI_INTERFACE_TYPE  InterfaceType,
  IN VOID                *Interface
  )
{
  UINTN  InstallIndex;

  mInstallCallCount++;
  assert_non_null (UserHandle);
  assert_true (CompareGuid (Protocol, &gNVIDIAMctpProtocolGuid));
  assert_int_equal (InterfaceType, EFI_NATIVE_INTERFACE);
  assert_non_null (Interface);

  for (InstallIndex = 0; InstallIndex < mNumErotQspis; InstallIndex++) {
    if (*UserHandle == mPrivateStorage[InstallIndex].Handle) {
      break;
    }
  }

  assert_true (InstallIndex < mNumErotQspis);
  assert_ptr_equal (Interface, &mPrivateStorage[InstallIndex].Protocol);

  mLastInstallHandle = *UserHandle;
  return mInstallStatus[InstallIndex];
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mQspi0, sizeof (mQspi0));
  ZeroMem (&mQspi1, sizeof (mQspi1));
  ZeroMem (&mGpio, sizeof (mGpio));
  ZeroMem (&mPrivateStorage, sizeof (mPrivateStorage));
  ZeroMem (&mLastAddErotGpio, sizeof (mLastAddErotGpio));

  mLocatedHandles[0] = TEST_QSPI_HANDLE0;
  mLocatedHandles[1] = TEST_QSPI_HANDLE1;
  mSocketIds[0]      = TEST_SOCKET0;
  mSocketIds[1]      = TEST_SOCKET1;
  mPlatformType      = TEGRA_PLATFORM_SILICON;
  mPrivate           = NULL;
  mNumErotQspis      = 0;

  mMmLocateHandleStatus       = EFI_SUCCESS;
  mMmLocateProtocolStatus     = EFI_SUCCESS;
  mQspiHandleProtocolStatus   = EFI_SUCCESS;
  mSocketHandleProtocolStatus = EFI_SUCCESS;
  mErotQspiLibInitStatus      = EFI_SUCCESS;
  mErotQspiAddErotStatus      = EFI_SUCCESS;
  SetMem (mInstallStatus, sizeof (mInstallStatus), EFI_SUCCESS);
  mLocatedHandleCount = 1;
  mReturnNullQspi     = FALSE;

  mMmLocateHandleCallCount       = 0;
  mMmLocateProtocolCallCount     = 0;
  mMmHandleProtocolCallCount     = 0;
  mQspiHandleProtocolCallCount   = 0;
  mSocketHandleProtocolCallCount = 0;
  mErotQspiLibInitCallCount      = 0;
  mErotQspiAddErotCallCount      = 0;
  mErotQspiLibDeinitCallCount    = 0;
  mInstallCallCount              = 0;
  mLastLibInitNumDevices         = 0;
  mLastAddErotQspi               = NULL;
  mLastAddErotChipSelect         = 0;
  mLastAddErotSocket             = 0;
  mLastInstallHandle             = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
ErotQspiStmmUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  MmServicesTableInit ();

  gMmst->MmLocateHandle             = UnitTestMmLocateHandle;
  gMmst->MmLocateProtocol           = UnitTestMmLocateProtocol;
  gMmst->MmHandleProtocol           = UnitTestMmHandleProtocol;
  gMmst->MmInstallProtocolInterface = UnitTestMmInstallProtocolInterface;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
ErotQspiStmmUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MmServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeUnsupportedOnVdk (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPlatformType = TEGRA_PLATFORM_VDK;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mMmLocateHandleCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiLibInitCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeLocateHandleFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMmLocateHandleStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mMmLocateHandleCallCount, 1);
  UT_ASSERT_EQUAL (mMmLocateProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiLibInitCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeGpioLocateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mMmLocateProtocolStatus = EFI_NOT_FOUND;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mMmLocateHandleCallCount, 1);
  UT_ASSERT_EQUAL (mMmLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mErotQspiLibInitCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeLibInitFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mErotQspiLibInitStatus = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mErotQspiLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mLastLibInitNumDevices, mLocatedHandleCount);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeQspiProtocolFailureSkipped (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mQspiHandleProtocolStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mQspiHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mSocketHandleProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeNullQspiSkipped (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mReturnNullQspi = TRUE;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mQspiHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mSocketHandleProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSocketProtocolFailureSkipped (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSocketHandleProtocolStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mQspiHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mSocketHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeAddErotFailureSkipped (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mErotQspiAddErotStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mLastAddErotQspi, (UINTN)&mQspi0);
  UT_ASSERT_EQUAL (mLastAddErotChipSelect, TEST_CHIP_SELECT);
  UT_ASSERT_EQUAL (mLastAddErotSocket, TEST_SOCKET0);
  UT_ASSERT_EQUAL (mLastAddErotGpio.Protocol, &mGpio);
  UT_ASSERT_EQUAL (mLastAddErotGpio.Pin, GPIO (TEST_SOCKET0, TEST_EROT_GPIO_PIN));
  UT_ASSERT_EQUAL (mInstallCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeNoHandlesFound (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocatedHandleCount = 0;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mErotQspiLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mLastLibInitNumDevices, 0);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallFailurePropagates (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallStatus[0] = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (ErotQspiStmmInitialize (NULL, NULL), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mLastInstallHandle, TEST_EROT_HANDLE0);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeContinuesAfterPartialInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocatedHandleCount = 2;
  mInstallStatus[0]   = EFI_ACCESS_DENIED;

  UT_ASSERT_NOT_EFI_ERROR (ErotQspiStmmInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 2);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);
  UT_ASSERT_EQUAL (mLastInstallHandle, TEST_EROT_HANDLE1);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSuccessOneErot (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (ErotQspiStmmInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mMmLocateHandleCallCount, 1);
  UT_ASSERT_EQUAL (mMmLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mQspiHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mSocketHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mErotQspiLibInitCallCount, 1);
  UT_ASSERT_EQUAL (mLastLibInitNumDevices, 1);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mLastAddErotQspi, (UINTN)&mQspi0);
  UT_ASSERT_EQUAL (mLastAddErotChipSelect, TEST_CHIP_SELECT);
  UT_ASSERT_EQUAL (mLastAddErotSocket, TEST_SOCKET0);
  UT_ASSERT_EQUAL (mLastAddErotGpio.Protocol, &mGpio);
  UT_ASSERT_EQUAL (mLastAddErotGpio.Pin, GPIO (TEST_SOCKET0, TEST_EROT_GPIO_PIN));
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mLastInstallHandle, TEST_EROT_HANDLE0);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSuccessTwoErots (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocatedHandleCount = 2;

  UT_ASSERT_NOT_EFI_ERROR (ErotQspiStmmInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mQspiHandleProtocolCallCount, 2);
  UT_ASSERT_EQUAL (mSocketHandleProtocolCallCount, 2);
  UT_ASSERT_EQUAL (mErotQspiAddErotCallCount, 2);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);
  UT_ASSERT_EQUAL (mNumErotQspis, 2);
  UT_ASSERT_EQUAL (mErotQspiLibDeinitCallCount, 0);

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
  UNIT_TEST_SUITE_HANDLE      InitSuite;

  Framework = NULL;
  Status    = InitUnitTestFramework (
                &Framework,
                UNIT_TEST_NAME,
                gEfiCallerBaseName,
                UNIT_TEST_VERSION
                );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (&InitSuite, Framework, "Standalone MM initialize", "ErotQspiStmmInitialize", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (InitSuite, "VDK is unsupported", "VdkUnsupported", TestInitializeUnsupportedOnVdk, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "MmLocateHandle failure", "LocateHandleFailure", TestInitializeLocateHandleFailure, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "GPIO locate failure", "GpioLocateFailure", TestInitializeGpioLocateFailure, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "ErotQspiLibInit failure", "LibInitFailure", TestInitializeLibInitFailure, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "QSPI protocol failure is skipped", "QspiProtocolFailure", TestInitializeQspiProtocolFailureSkipped, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "NULL QSPI protocol is skipped", "NullQspi", TestInitializeNullQspiSkipped, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "Socket protocol failure is skipped", "SocketProtocolFailure", TestInitializeSocketProtocolFailureSkipped, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "ErotQspiAddErot failure is skipped", "AddErotFailure", TestInitializeAddErotFailureSkipped, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "No handles found", "NoHandles", TestInitializeNoHandlesFound, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "Install failure propagates", "InstallFailure", TestInitializeInstallFailurePropagates, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "Partial install failure still succeeds", "PartialInstallFailure", TestInitializeContinuesAfterPartialInstallFailure, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "Success with one ERoT", "SuccessOneErot", TestInitializeSuccessOneErot, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);
  AddTestCase (InitSuite, "Success with two ERoTs", "SuccessTwoErots", TestInitializeSuccessTwoErots, ErotQspiStmmUnitTestSetup, ErotQspiStmmUnitTestTeardown, NULL);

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
