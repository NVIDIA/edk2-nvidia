/** @file

  Host-based unit tests for IpmiNullDxe.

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
#include <Library/DeviceTreeHelperLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/IpmiTransportProtocol.h>

#define UNIT_TEST_NAME     "IpmiNullDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

STATIC EFI_STATUS      mDeviceTreeStatus;
STATIC EFI_STATUS      mInstallProtocolStatus;
STATIC UINTN           mDeviceTreeCallCount;
STATIC UINTN           mInstallProtocolCallCount;
STATIC EFI_HANDLE      mInstalledHandle;
STATIC IPMI_TRANSPORT  *mInstalledTransport;

#include "../IpmiNullDxe.c"

EFI_STATUS
EFIAPI
GetMatchingEnabledDeviceTreeNodes (
  IN CONST CHAR8  *CompatibleString,
  OUT UINT32      *NodeHandleArray OPTIONAL,
  IN OUT UINT32   *NumberOfNodes
  )
{
  mDeviceTreeCallCount++;
  assert_string_equal (CompatibleString, "ssif-bmc");
  assert_null (NodeHandleArray);
  assert_non_null (NumberOfNodes);

  if (!EFI_ERROR (mDeviceTreeStatus)) {
    *NumberOfNodes = 1;
  }

  return mDeviceTreeStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  VA_LIST   Args;
  EFI_GUID  *Protocol;
  VOID      *Interface;

  mInstallProtocolCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  Protocol  = VA_ARG (Args, EFI_GUID *);
  Interface = VA_ARG (Args, VOID *);
  VA_END (Args);

  assert_true (CompareGuid (Protocol, &gIpmiTransportProtocolGuid));
  assert_ptr_equal (Interface, &mIpmiTransportNull);

  mInstalledHandle    = *Handle;
  mInstalledTransport = Interface;

  return mInstallProtocolStatus;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mDeviceTreeStatus         = EFI_NOT_FOUND;
  mInstallProtocolStatus    = EFI_SUCCESS;
  mDeviceTreeCallCount      = 0;
  mInstallProtocolCallCount = 0;
  mInstalledHandle          = NULL;
  mInstalledTransport       = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
IpmiNullUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  gBS->InstallMultipleProtocolInterfaces = UnitTestInstallMultipleProtocolInterfaces;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
IpmiNullUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestTransportCallbacksReturnUnsupported (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  BMC_STATUS      BmcStatus;
  SM_COM_ADDRESS  Address;
  UINT8           Response[2];
  UINT32          ResponseSize;

  ResponseSize = sizeof (Response);

  UT_ASSERT_STATUS_EQUAL (
    IpmiSubmitCommandNull (
      &mIpmiTransportNull,
      IPMI_NETFN_APP,
      0,
      IPMI_APP_GET_DEVICE_ID,
      NULL,
      0,
      Response,
      &ResponseSize
      ),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    GetBmcStatusNull (&mIpmiTransportNull, &BmcStatus, &Address),
    EFI_UNSUPPORTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryReturnsUnsupportedWhenSsifExists (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  ImageHandle;

  ImageHandle       = (EFI_HANDLE)0x1234;
  mDeviceTreeStatus = EFI_SUCCESS;

  UT_ASSERT_STATUS_EQUAL (
    IpmiNullDxeEntryPoint (ImageHandle, NULL),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mDeviceTreeCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryInstallsNullTransportWhenSsifMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  ImageHandle;

  ImageHandle = (EFI_HANDLE)0x1234;

  UT_ASSERT_NOT_EFI_ERROR (IpmiNullDxeEntryPoint (ImageHandle, NULL));
  UT_ASSERT_EQUAL (mDeviceTreeCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledHandle, ImageHandle);
  UT_ASSERT_EQUAL (mInstalledTransport, &mIpmiTransportNull);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryAssertsOnInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallProtocolStatus = EFI_DEVICE_ERROR;

  UT_EXPECT_ASSERT_FAILURE (
    IpmiNullDxeEntryPoint ((EFI_HANDLE)0x1234, NULL),
    NULL
    );
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);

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
  Status    = InitUnitTestFramework (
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
             "IPMI Null DXE",
             "IpmiNullDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Return unsupported from null callbacks",
    "CallbacksUnsupported",
    TestTransportCallbacksReturnUnsupported,
    IpmiNullUnitTestSetup,
    IpmiNullUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Do not install null transport when SSIF exists",
    "SsifExists",
    TestEntryReturnsUnsupportedWhenSsifExists,
    IpmiNullUnitTestSetup,
    IpmiNullUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install null transport when SSIF is missing",
    "SsifMissing",
    TestEntryInstallsNullTransportWhenSsifMissing,
    IpmiNullUnitTestSetup,
    IpmiNullUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Assert on install failure",
    "InstallFailure",
    TestEntryAssertsOnInstallFailure,
    IpmiNullUnitTestSetup,
    IpmiNullUnitTestTeardown,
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
