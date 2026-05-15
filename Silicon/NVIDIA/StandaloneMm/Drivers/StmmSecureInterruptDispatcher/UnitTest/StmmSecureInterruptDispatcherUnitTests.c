/** @file
  Host-based unit tests for StmmSecureInterruptDispatcherMm.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Uefi.h>
#include <PiMm.h>

#include <HostBasedTestStubLib/MmServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UnitTestLib.h>
#include <Protocol/StmmSecureInterrupt.h>

#define UNIT_TEST_NAME     "StmmSecureInterruptDispatcher Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_INT_ID0  0x51
#define TEST_INT_ID1  0x52
#define TEST_HANDLE   ((EFI_HANDLE)(UINTN)0x1000)

STATIC EFI_STATUS                      mInstallStatus;
STATIC UINTN                           mInstallCallCount;
STATIC EFI_HANDLE                      *mInstalledHandle;
STATIC EFI_GUID                        *mInstalledProtocol;
STATIC EFI_INTERFACE_TYPE              mInstalledInterfaceType;
STATIC STMM_SECURE_INTERRUPT_PROTOCOL  *mInstalledInterface;
STATIC UINTN                           mHandlerCallCount;
STATIC UINTN                           mLastHandlerIntId;
STATIC VOID                            *mLastHandlerContext;

#undef STATIC
#define STATIC
#include "../StmmSecureInterruptDispatcherMm.c"
#undef STATIC
#define STATIC  static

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
  mInstallCallCount++;
  mInstalledHandle        = UserHandle;
  mInstalledProtocol      = Protocol;
  mInstalledInterfaceType = InterfaceType;
  mInstalledInterface     = Interface;

  if (EFI_ERROR (mInstallStatus)) {
    return mInstallStatus;
  }

  if (*UserHandle == NULL) {
    *UserHandle = TEST_HANDLE;
  }

  return EFI_SUCCESS;
}

STATIC
VOID
EFIAPI
TestInterruptHandler (
  IN UINTN  IntId,
  IN VOID   *Context
  )
{
  mHandlerCallCount++;
  mLastHandlerIntId   = IntId;
  mLastHandlerContext = Context;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mInstallStatus          = EFI_SUCCESS;
  mInstallCallCount       = 0;
  mInstalledHandle        = NULL;
  mInstalledProtocol      = NULL;
  mInstalledInterfaceType = 0;
  mInstalledInterface     = NULL;
  mHandlerCallCount       = 0;
  mLastHandlerIntId       = 0;
  mLastHandlerContext     = NULL;

  ZeroMem (mRegistry, sizeof (mRegistry));
  ZeroMem (&mProto, sizeof (mProto));
  mProtoHandle = NULL;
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
  gMmst->MmInstallProtocolInterface = TestMmInstallProtocolInterface;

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
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = StmmSecureInterruptDispatcherMmInitialize (NULL, gMmst);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_NOT_NULL (mInstalledHandle);
  UT_ASSERT_EQUAL (*mInstalledHandle, TEST_HANDLE);
  UT_ASSERT_TRUE (CompareGuid (mInstalledProtocol, &gStmmSecureInterruptProtocolGuid));
  UT_ASSERT_EQUAL (mInstalledInterfaceType, EFI_NATIVE_INTERFACE);
  UT_ASSERT_NOT_NULL (mInstalledInterface);
  UT_ASSERT_NOT_NULL (mInstalledInterface->Register);
  UT_ASSERT_NOT_NULL (mInstalledInterface->Unregister);
  UT_ASSERT_NOT_NULL (mInstalledInterface->Dispatch);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializePropagatesInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    StmmSecureInterruptDispatcherMmInitialize (NULL, gMmst),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRegisterRejectsNullHandler (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (StmmSecureInterruptDispatcherMmInitialize (NULL, gMmst));

  UT_ASSERT_STATUS_EQUAL (
    mInstalledInterface->Register (mInstalledInterface, TEST_INT_ID0, NULL, NULL),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRegisterDispatchesMatchingHandler (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  VOID  *HandlerContext;

  HandlerContext = (VOID *)(UINTN)0x1234;
  UT_ASSERT_NOT_EFI_ERROR (StmmSecureInterruptDispatcherMmInitialize (NULL, gMmst));
  UT_ASSERT_NOT_EFI_ERROR (
    mInstalledInterface->Register (
                           mInstalledInterface,
                           TEST_INT_ID0,
                           TestInterruptHandler,
                           HandlerContext
                           )
    );

  mInstalledInterface->Dispatch (mInstalledInterface, TEST_INT_ID1);
  UT_ASSERT_EQUAL (mHandlerCallCount, 0);

  mInstalledInterface->Dispatch (mInstalledInterface, TEST_INT_ID0);
  UT_ASSERT_EQUAL (mHandlerCallCount, 1);
  UT_ASSERT_EQUAL (mLastHandlerIntId, TEST_INT_ID0);
  UT_ASSERT_EQUAL (mLastHandlerContext, HandlerContext);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRegisterRejectsDuplicateIntId (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (StmmSecureInterruptDispatcherMmInitialize (NULL, gMmst));
  UT_ASSERT_NOT_EFI_ERROR (
    mInstalledInterface->Register (
                           mInstalledInterface,
                           TEST_INT_ID0,
                           TestInterruptHandler,
                           NULL
                           )
    );
  UT_ASSERT_STATUS_EQUAL (
    mInstalledInterface->Register (
                           mInstalledInterface,
                           TEST_INT_ID0,
                           TestInterruptHandler,
                           NULL
                           ),
    EFI_ALREADY_STARTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnregisterRemovesHandler (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (StmmSecureInterruptDispatcherMmInitialize (NULL, gMmst));
  UT_ASSERT_NOT_EFI_ERROR (
    mInstalledInterface->Register (
                           mInstalledInterface,
                           TEST_INT_ID0,
                           TestInterruptHandler,
                           NULL
                           )
    );

  UT_ASSERT_STATUS_EQUAL (
    mInstalledInterface->Unregister (mInstalledInterface, TEST_INT_ID1),
    EFI_NOT_FOUND
    );
  UT_ASSERT_NOT_EFI_ERROR (
    mInstalledInterface->Unregister (mInstalledInterface, TEST_INT_ID0)
    );

  mInstalledInterface->Dispatch (mInstalledInterface, TEST_INT_ID0);
  UT_ASSERT_EQUAL (mHandlerCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRegistryFullRejectsAdditionalHandler (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Index;

  UT_ASSERT_NOT_EFI_ERROR (StmmSecureInterruptDispatcherMmInitialize (NULL, gMmst));

  for (Index = 0; Index < STMM_INTR_REGISTRY_SIZE; Index++) {
    UT_ASSERT_NOT_EFI_ERROR (
      mInstalledInterface->Register (
                             mInstalledInterface,
                             TEST_INT_ID0 + Index,
                             TestInterruptHandler,
                             NULL
                             )
      );
  }

  UT_ASSERT_STATUS_EQUAL (
    mInstalledInterface->Register (
                           mInstalledInterface,
                           TEST_INT_ID0 + STMM_INTR_REGISTRY_SIZE,
                           TestInterruptHandler,
                           NULL
                           ),
    EFI_OUT_OF_RESOURCES
    );

  UT_ASSERT_NOT_EFI_ERROR (
    mInstalledInterface->Unregister (mInstalledInterface, TEST_INT_ID0)
    );
  UT_ASSERT_NOT_EFI_ERROR (
    mInstalledInterface->Register (
                           mInstalledInterface,
                           TEST_INT_ID0 + STMM_INTR_REGISTRY_SIZE,
                           TestInterruptHandler,
                           NULL
                           )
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

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "StandaloneMM secure interrupt dispatcher",
             "StandaloneMm.StmmSecureInterrupt",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Cleanup;
  }

  AddTestCase (Suite, "Initialize installs protocol", "Init.Install", TestInitializeInstallsProtocol, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Initialize propagates install failure", "Init.InstallFailure", TestInitializePropagatesInstallFailure, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Register rejects NULL handler", "Register.NullHandler", TestRegisterRejectsNullHandler, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Dispatch invokes matching handler", "Dispatch.MatchingHandler", TestRegisterDispatchesMatchingHandler, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Register rejects duplicate INTID", "Register.Duplicate", TestRegisterRejectsDuplicateIntId, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Unregister removes handler", "Unregister.RemovesHandler", TestUnregisterRemovesHandler, TestSetup, TestCleanup, NULL);
  AddTestCase (Suite, "Full registry rejects additional handler", "Register.Full", TestRegistryFullRejectsAdditionalHandler, TestSetup, TestCleanup, NULL);

  Status = RunAllTestSuites (Framework);

Cleanup:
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
