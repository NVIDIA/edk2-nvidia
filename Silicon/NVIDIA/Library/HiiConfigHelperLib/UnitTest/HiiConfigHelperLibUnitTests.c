/** @file

  Host-based unit tests for HiiConfigHelperLib.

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
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/HiiConfigRouting.h>

#define UNIT_TEST_NAME     "HiiConfigHelperLib Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

EFI_HII_CONFIG_ROUTING_PROTOCOL  *gHiiConfigRouting;

//
// Controls the HiiIsConfigHdrMatch stub below. Declared here, before STATIC is
// blanked, and with the real `static` keyword so it keeps internal linkage.
// Set FALSE to make the library see a request for somebody else's varstore.
//
static BOOLEAN  mHiiIsConfigHdrMatchResult = TRUE;

#undef STATIC
#define STATIC

/**
  Stub for HiiLib's HiiConstructConfigHdr. The unit test includes the library
  source directly, so HiiLib symbols must be satisfied locally.
**/
EFI_STRING
EFIAPI
HiiConstructConfigHdr (
  IN CONST EFI_GUID  *Guid   OPTIONAL,
  IN CONST CHAR16    *Name   OPTIONAL,
  IN EFI_HANDLE      DriverHandle
  )
{
  return AllocateCopyPool (sizeof (L"Hdr"), L"Hdr");
}

/**
  Stub for HiiLib's HiiIsConfigHdrMatch.
**/
BOOLEAN
EFIAPI
HiiIsConfigHdrMatch (
  IN CONST EFI_STRING  ConfigHdr,
  IN CONST EFI_GUID    *Guid      OPTIONAL,
  IN CONST CHAR16      *Name      OPTIONAL
  )
{
  return mHiiIsConfigHdrMatchResult;
}

#include "../HiiConfigHelperLib.c"
#undef STATIC
#define STATIC  static

STATIC UINTN           mHiiRemovePackagesCount;
STATIC EFI_HII_HANDLE  mHiiRemoveHandle;
STATIC UINTN           mUninstallProtocolCount;
STATIC EFI_HANDLE      mUninstallHandle;
STATIC EFI_STATUS      mUninstallProtocolStatus;
STATIC UINTN           mUninstallDevicePathCount;
STATIC UINTN           mUninstallConfigAccessCount;

//
// Monotonic tick stamped by each teardown step as it runs. Comparing the two
// stamps pins the ordering as an actual sequence: without this, an
// implementation that removed the packages first and uninstalled second on
// the SUCCESS path would satisfy every other assertion in this suite, because
// the ordering is otherwise only observable on the failure path.
//
STATIC UINTN  mCallSequence;
STATIC UINTN  mUninstallOrder;
STATIC UINTN  mRemovePackagesOrder;

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mHiiRemovePackagesCount     = 0;
  mHiiRemoveHandle            = NULL;
  mUninstallProtocolCount     = 0;
  mUninstallHandle            = NULL;
  mUninstallProtocolStatus    = EFI_SUCCESS;
  mUninstallDevicePathCount   = 0;
  mUninstallConfigAccessCount = 0;
  mHiiIsConfigHdrMatchResult  = TRUE;
  mCallSequence               = 0;
  mUninstallOrder             = 0;
  mRemovePackagesOrder        = 0;
}

VOID
EFIAPI
HiiRemovePackages (
  IN EFI_HII_HANDLE  HiiHandle
  )
{
  mHiiRemovePackagesCount++;
  mHiiRemoveHandle     = HiiHandle;
  mRemovePackagesOrder = ++mCallSequence;
}

EFI_STATUS
EFIAPI
TestUninstallMultipleProtocolInterfaces (
  IN EFI_HANDLE  Handle,
  ...
  )
{
  VA_LIST   Args;
  EFI_GUID  *ProtocolGuid;
  VOID      *Interface;

  mUninstallProtocolCount++;
  mUninstallHandle = Handle;
  mUninstallOrder  = ++mCallSequence;

  VA_START (Args, Handle);
  while (TRUE) {
    ProtocolGuid = VA_ARG (Args, EFI_GUID *);
    if (ProtocolGuid == NULL) {
      break;
    }

    Interface = VA_ARG (Args, VOID *);
    assert_non_null (Interface);

    if (CompareGuid (ProtocolGuid, &gEfiDevicePathProtocolGuid)) {
      mUninstallDevicePathCount++;
    } else if (CompareGuid (ProtocolGuid, &gEfiHiiConfigAccessProtocolGuid)) {
      mUninstallConfigAccessCount++;
    } else {
      assert_true (FALSE);
    }
  }

  VA_END (Args);

  return mUninstallProtocolStatus;
}

STATIC
VOID
InitBootServicesForHiiConfigHelper (
  VOID
  )
{
  UefiBootServicesTableInit ();
  gBS->UninstallMultipleProtocolInterfaces =
    TestUninstallMultipleProtocolInterfaces;
}

UNIT_TEST_STATUS
EFIAPI
HiiConfigHelperUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetTestState ();

  //
  // Initialise here rather than in each test body. A test that forgot the call
  // would not fail cleanly -- it would fault dereferencing a NULL gBS inside
  // the code under test.
  //
  InitBootServicesForHiiConfigHelper ();
  if (gBS == NULL) {
    return UNIT_TEST_ERROR_TEST_FAILED;
  }

  return UNIT_TEST_PASSED;
}

VOID
EFIAPI
HiiConfigHelperUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }
}

UNIT_TEST_STATUS
EFIAPI
TestCleanupHiiInstall_RemovesPackagesAndProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HII_HANDLE                  HiiHandle;
  EFI_HANDLE                      DriverHandle;
  EFI_HII_CONFIG_ACCESS_PROTOCOL  ConfigAccess;
  UINT8                           DevicePath;

  HiiHandle    = (EFI_HII_HANDLE)0x1234;
  DriverHandle = (EFI_HANDLE)0x5678;
  ZeroMem (&ConfigAccess, sizeof (ConfigAccess));
  DevicePath = 0;

  HiiConfigCleanupHiiInstall (
    &HiiHandle,
    &DriverHandle,
    &DevicePath,
    &ConfigAccess
    );

  UT_ASSERT_EQUAL (mHiiRemovePackagesCount, 1);
  UT_ASSERT_EQUAL (mHiiRemoveHandle, (EFI_HII_HANDLE)0x1234);
  UT_ASSERT_EQUAL (mUninstallProtocolCount, 1);
  UT_ASSERT_EQUAL (mUninstallHandle, (EFI_HANDLE)0x5678);
  UT_ASSERT_EQUAL (mUninstallDevicePathCount, 1);
  UT_ASSERT_EQUAL (mUninstallConfigAccessCount, 1);
  UT_ASSERT_EQUAL (HiiHandle, NULL);
  UT_ASSERT_EQUAL (DriverHandle, NULL);

  //
  // The ordering guarantee, pinned as a sequence rather than inferred. Every
  // other assertion in this suite holds equally well if the two steps are
  // swapped on the success path; only this one does not.
  //
  UT_ASSERT_TRUE (mUninstallOrder < mRemovePackagesOrder);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestCleanupHiiInstall_KeepsHandleOnUninstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HII_HANDLE                  HiiHandle;
  EFI_HANDLE                      DriverHandle;
  EFI_HII_CONFIG_ACCESS_PROTOCOL  ConfigAccess;
  UINT8                           DevicePath;

  HiiHandle                = NULL;
  DriverHandle             = (EFI_HANDLE)0x5678;
  mUninstallProtocolStatus = EFI_ACCESS_DENIED;
  //
  // NOTE: HiiHandle is deliberately NULL here; the assertions below observe
  // that the package-removal step is skipped, not merely that it was ordered
  // after the uninstall.
  //
  ZeroMem (&ConfigAccess, sizeof (ConfigAccess));
  DevicePath = 0;

  HiiConfigCleanupHiiInstall (
    &HiiHandle,
    &DriverHandle,
    &DevicePath,
    &ConfigAccess
    );

  UT_ASSERT_EQUAL (mUninstallProtocolCount, 1);
  UT_ASSERT_EQUAL (mUninstallHandle, (EFI_HANDLE)0x5678);
  UT_ASSERT_EQUAL (mUninstallDevicePathCount, 1);
  UT_ASSERT_EQUAL (mUninstallConfigAccessCount, 1);
  UT_ASSERT_EQUAL (DriverHandle, (EFI_HANDLE)0x5678);
  UT_ASSERT_EQUAL (mHiiRemovePackagesCount, 0);
  UT_ASSERT_EQUAL (HiiHandle, NULL);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestCleanupHiiInstall_KeepsBothHandlesOnUninstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HII_HANDLE                  HiiHandle;
  EFI_HANDLE                      DriverHandle;
  EFI_HII_CONFIG_ACCESS_PROTOCOL  ConfigAccess;
  UINT8                           DevicePath;

  HiiHandle                = (EFI_HII_HANDLE)0x1234;
  DriverHandle             = (EFI_HANDLE)0x5678;
  mUninstallProtocolStatus = EFI_ACCESS_DENIED;
  ZeroMem (&ConfigAccess, sizeof (ConfigAccess));
  DevicePath = 0;

  HiiConfigCleanupHiiInstall (
    &HiiHandle,
    &DriverHandle,
    &DevicePath,
    &ConfigAccess
    );

  //
  // Protocols are uninstalled first; when that fails the HII packages must be
  // left in place so the still-published ConfigAccess keeps its backing
  // packages, and both handles must survive so the caller can tell.
  //
  UT_ASSERT_EQUAL (mHiiRemovePackagesCount, 0);
  UT_ASSERT_EQUAL (HiiHandle, (EFI_HII_HANDLE)0x1234);
  UT_ASSERT_EQUAL (mUninstallProtocolCount, 1);
  UT_ASSERT_EQUAL (mUninstallHandle, (EFI_HANDLE)0x5678);
  UT_ASSERT_EQUAL (mUninstallDevicePathCount, 1);
  UT_ASSERT_EQUAL (mUninstallConfigAccessCount, 1);
  UT_ASSERT_EQUAL (DriverHandle, (EFI_HANDLE)0x5678);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestCleanupHiiInstall_RemovesPartialProtocolInput (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HII_HANDLE                  HiiHandle;
  EFI_HANDLE                      DriverHandle;
  EFI_HII_CONFIG_ACCESS_PROTOCOL  ConfigAccess;

  //
  // A live HII handle, so package removal is actually reachable. With
  // HiiHandle NULL the removal branch cannot run at all, and asserting the
  // count is zero would hold no matter what the implementation did.
  //
  HiiHandle    = (EFI_HII_HANDLE)(UINTN)0x1234;
  DriverHandle = (EFI_HANDLE)0x5678;
  ZeroMem (&ConfigAccess, sizeof (ConfigAccess));

  HiiConfigCleanupHiiInstall (
    &HiiHandle,
    &DriverHandle,
    NULL,
    &ConfigAccess
    );

  UT_ASSERT_EQUAL (mUninstallProtocolCount, 1);
  UT_ASSERT_EQUAL (mUninstallHandle, (EFI_HANDLE)0x5678);
  UT_ASSERT_EQUAL (mUninstallDevicePathCount, 0);
  UT_ASSERT_EQUAL (mUninstallConfigAccessCount, 1);
  UT_ASSERT_EQUAL (DriverHandle, NULL);

  //
  // ConfigAccess-only still tears down the packages, and still does so after
  // the uninstall.
  //
  UT_ASSERT_EQUAL (mHiiRemovePackagesCount, 1);
  UT_ASSERT_EQUAL (HiiHandle, NULL);
  UT_ASSERT_TRUE (mUninstallOrder < mRemovePackagesOrder);

  return UNIT_TEST_PASSED;
}

/**
  The DevicePath-only branch, which no test reached before. Mirrors the
  ConfigAccess-only case: one uninstall naming only the device path, then the
  packages, in that order.
**/
UNIT_TEST_STATUS
EFIAPI
TestCleanupHiiInstall_RemovesDevicePathOnlyInput (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HII_HANDLE            HiiHandle;
  EFI_HANDLE                DriverHandle;
  EFI_DEVICE_PATH_PROTOCOL  DevicePath;

  HiiHandle    = (EFI_HII_HANDLE)(UINTN)0x1234;
  DriverHandle = (EFI_HANDLE)0x5678;
  ZeroMem (&DevicePath, sizeof (DevicePath));

  HiiConfigCleanupHiiInstall (
    &HiiHandle,
    &DriverHandle,
    &DevicePath,
    NULL
    );

  UT_ASSERT_EQUAL (mUninstallProtocolCount, 1);
  UT_ASSERT_EQUAL (mUninstallHandle, (EFI_HANDLE)0x5678);
  UT_ASSERT_EQUAL (mUninstallDevicePathCount, 1);
  UT_ASSERT_EQUAL (mUninstallConfigAccessCount, 0);
  UT_ASSERT_EQUAL (DriverHandle, NULL);
  UT_ASSERT_EQUAL (mHiiRemovePackagesCount, 1);
  UT_ASSERT_EQUAL (HiiHandle, NULL);
  UT_ASSERT_TRUE (mUninstallOrder < mRemovePackagesOrder);

  return UNIT_TEST_PASSED;
}

/**
  Protocols named with no usable driver handle. The helper must refuse both
  steps: uninstalling is impossible, and removing the packages anyway would
  leave a reachable ConfigAccess with nothing behind it -- the exact state
  this helper exists to prevent.
**/
UNIT_TEST_STATUS
EFIAPI
TestCleanupHiiInstall_KeepsPackagesWhenHandleMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HII_HANDLE                  HiiHandle;
  EFI_HANDLE                      DriverHandle;
  EFI_HII_CONFIG_ACCESS_PROTOCOL  ConfigAccess;

  HiiHandle    = (EFI_HII_HANDLE)(UINTN)0x1234;
  DriverHandle = NULL;
  ZeroMem (&ConfigAccess, sizeof (ConfigAccess));

  HiiConfigCleanupHiiInstall (
    &HiiHandle,
    &DriverHandle,
    NULL,
    &ConfigAccess
    );

  UT_ASSERT_EQUAL (mUninstallProtocolCount, 0);
  UT_ASSERT_EQUAL (mHiiRemovePackagesCount, 0);
  UT_ASSERT_EQUAL (HiiHandle, (EFI_HII_HANDLE)(UINTN)0x1234);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigAccess_ForeignVarStoreReturnsNotFound (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  HII_CONFIG_CONTEXT  HiiContext;
  EFI_GUID            FormsetGuid;
  CHAR16              VarStoreName[] = L"TestVarStore";
  UINT8               ConfigData[4];
  UINT8               SavedConfigData[4];
  EFI_STRING          Progress;
  EFI_STRING          Results;
  EFI_STRING          Request;

  //
  // Hold the request in a local and pass that same pointer to both calls. The
  // contract is that Progress points into the request the caller supplied, so
  // the assertion has to compare against that exact pointer -- comparing
  // against a second L"Foreign" expression would only work where the compiler
  // happens to pool identical literals.
  //
  Request = (EFI_STRING)L"Foreign";

  ZeroMem (&FormsetGuid, sizeof (FormsetGuid));

  //
  // Seed a non-zero sentinel rather than zeroing. With a zeroed buffer an
  // implementation that wrote zeros back on the decline path would still
  // compare equal, so the assertion below could not fail.
  //
  SetMem (ConfigData, sizeof (ConfigData), 0xA5);
  CopyMem (SavedConfigData, ConfigData, sizeof (ConfigData));

  HiiContext.FormsetGuid    = &FormsetGuid;
  HiiContext.VarStoreName   = VarStoreName;
  HiiContext.DriverHandle   = (EFI_HANDLE)(UINTN)0x1234;
  HiiContext.ConfigData     = ConfigData;
  HiiContext.ConfigDataSize = sizeof (ConfigData);

  Progress = NULL;
  //
  // A sentinel rather than NULL: the decline path must leave Results alone,
  // and asserting it is still NULL after seeding it NULL would pass even if
  // the code wrote NULL over it.
  //
  Results = (EFI_STRING)(UINTN)0xDEAD;

  //
  // Make the header match fail, i.e. the browser is routing somebody else's
  // varstore to us. Both entry points must decline with EFI_NOT_FOUND rather
  // than touching the caller's buffer.
  //
  // This is not a failure condition: the browser offers a routed string to
  // every driver and expects all but one to decline. Callers rely on being
  // able to tell that apart from a real error -- asserting on it is what broke
  // CpuConfigurationT410Dxe previously -- so the contract is worth pinning
  // down here.
  //
  mHiiIsConfigHdrMatchResult = FALSE;

  UT_ASSERT_STATUS_EQUAL (
    HiiConfigExtractConfig (&HiiContext, Request, &Progress, &Results),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (Results, (EFI_STRING)(UINTN)0xDEAD);
  UT_ASSERT_EQUAL (
    CompareMem (ConfigData, SavedConfigData, sizeof (ConfigData)),
    0
    );
  //
  // Progress is set to the request before the varstore check, so on a decline
  // it points at the start of the string -- nothing was parsed.
  //
  UT_ASSERT_EQUAL (Progress, Request);

  UT_ASSERT_STATUS_EQUAL (
    HiiConfigRouteConfig (&HiiContext, Request, &Progress),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (
    CompareMem (ConfigData, SavedConfigData, sizeof (ConfigData)),
    0
    );

  //
  // Flipping the stub back proves the decline above came from the varstore
  // check and not from a check that is simply always false.
  //
  // This deliberately calls HiiConfigIsOurVarStore rather than re-issuing
  // ExtractConfig/RouteConfig: a matching header would carry them on into
  // gHiiConfigRouting, which this host binary does not provide, so the call
  // would dereference NULL. Proving the whole success path needs a config
  // routing protocol stub, which this suite does not have -- see the coverage
  // note in HiiConfigHelperLib.md.
  //
  mHiiIsConfigHdrMatchResult = TRUE;
  UT_ASSERT_TRUE (
    HiiConfigIsOurVarStore (&FormsetGuid, VarStoreName, (EFI_STRING)L"Ours")
    );

  return UNIT_TEST_PASSED;
}

/**
  When neither DevicePath nor ConfigAccess is supplied there is nothing to
  uninstall, so the driver handle must be left intact -- nulling it would
  silently discard the caller's only reference to a live handle.
**/
UNIT_TEST_STATUS
EFIAPI
TestCleanupHiiInstall_KeepsHandleWhenNoProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HII_HANDLE  HiiHandle;
  EFI_HANDLE      DriverHandle;

  HiiHandle    = NULL;
  DriverHandle = (EFI_HANDLE)0x5678;

  HiiConfigCleanupHiiInstall (
    &HiiHandle,
    &DriverHandle,
    NULL,
    NULL
    );

  UT_ASSERT_EQUAL (mUninstallProtocolCount, 0);
  UT_ASSERT_EQUAL (DriverHandle, (EFI_HANDLE)0x5678);

  return UNIT_TEST_PASSED;
}

/**
  UEFI 2.10 s33.4.3 requires Progress to report where parsing stopped. With no
  configuration string there is nothing to point into, so it must be NULL --
  and it must be written before any other rejection, or the caller is left
  reading the value it passed in.
**/
UNIT_TEST_STATUS
EFIAPI
TestRouteConfig_NullConfigurationReportsNullProgress (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  HII_CONFIG_CONTEXT  HiiContext;
  EFI_GUID            FormsetGuid;
  CHAR16              VarStoreName[] = L"TestVarStore";
  UINT8               ConfigData[4];
  EFI_STRING          Progress;

  ZeroMem (&FormsetGuid, sizeof (FormsetGuid));
  ZeroMem (ConfigData, sizeof (ConfigData));
  HiiContext.FormsetGuid    = &FormsetGuid;
  HiiContext.VarStoreName   = VarStoreName;
  HiiContext.DriverHandle   = (EFI_HANDLE)0x1234;
  HiiContext.ConfigData     = ConfigData;
  HiiContext.ConfigDataSize = sizeof (ConfigData);

  //
  // Seeded non-NULL so "left as the caller passed it" and "set to NULL" are
  // distinguishable outcomes.
  //
  Progress = (EFI_STRING)(UINTN)0xDEAD;

  UT_ASSERT_STATUS_EQUAL (
    HiiConfigRouteConfig (&HiiContext, NULL, &Progress),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (Progress, NULL);

  return UNIT_TEST_PASSED;
}

/**
  A NULL Progress pointer is the one failure that cannot be reported through
  Progress, so it is simply rejected.
**/
UNIT_TEST_STATUS
EFIAPI
TestRouteConfig_NullProgressRejected (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  HII_CONFIG_CONTEXT  HiiContext;
  EFI_GUID            FormsetGuid;
  CHAR16              VarStoreName[] = L"TestVarStore";
  UINT8               ConfigData[4];

  ZeroMem (&FormsetGuid, sizeof (FormsetGuid));
  ZeroMem (ConfigData, sizeof (ConfigData));
  HiiContext.FormsetGuid    = &FormsetGuid;
  HiiContext.VarStoreName   = VarStoreName;
  HiiContext.DriverHandle   = (EFI_HANDLE)0x1234;
  HiiContext.ConfigData     = ConfigData;
  HiiContext.ConfigDataSize = sizeof (ConfigData);

  UT_ASSERT_STATUS_EQUAL (
    HiiConfigRouteConfig (&HiiContext, (EFI_STRING)L"GUID=0", NULL),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

/**
  ExtractConfig anchors Progress at the caller's Request before validating
  anything else, so a rejected Context still leaves a usable Progress.
**/
UNIT_TEST_STATUS
EFIAPI
TestExtractConfig_NullContextAnchorsProgress (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;
  EFI_STRING  Request;

  Request  = (EFI_STRING)L"GUID=0&NAME=0&PATH=0";
  Progress = (EFI_STRING)(UINTN)0xDEAD;
  Results  = NULL;

  UT_ASSERT_STATUS_EQUAL (
    HiiConfigExtractConfig (NULL, Request, &Progress, &Results),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (Progress, Request);

  return UNIT_TEST_PASSED;
}

/**
  Null output pointers cannot be reported through those same pointers.
**/
UNIT_TEST_STATUS
EFIAPI
TestExtractConfig_NullOutputsRejected (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Progress;
  EFI_STRING  Results;

  Progress = NULL;
  Results  = NULL;

  UT_ASSERT_STATUS_EQUAL (
    HiiConfigExtractConfig (NULL, NULL, NULL, &Results),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    HiiConfigExtractConfig (NULL, NULL, &Progress, NULL),
    EFI_INVALID_PARAMETER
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
             "HiiConfigHelperLib cleanup tests",
             "HiiConfigHelperLib.Cleanup",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    FreeUnitTestFramework (Framework);
    return Status;
  }

  AddTestCase (
    Suite,
    "RouteConfig reports NULL progress for NULL configuration",
    "RouteNullConfigNullProgress",
    TestRouteConfig_NullConfigurationReportsNullProgress,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "RouteConfig rejects NULL progress pointer",
    "RouteNullProgress",
    TestRouteConfig_NullProgressRejected,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "ExtractConfig anchors progress before rejecting context",
    "ExtractNullContextProgress",
    TestExtractConfig_NullContextAnchorsProgress,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "ExtractConfig rejects NULL output pointers",
    "ExtractNullOutputs",
    TestExtractConfig_NullOutputsRejected,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Cleanup removes HII packages and protocols",
    "CleanupRemovesAll",
    TestCleanupHiiInstall_RemovesPackagesAndProtocols,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Cleanup keeps driver handle when protocol uninstall fails",
    "CleanupKeepsHandleOnUninstallFailure",
    TestCleanupHiiInstall_KeepsHandleOnUninstallFailure,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Cleanup keeps packages and both handles when protocol uninstall fails",
    "CleanupKeepsPackagesAndHandlesOnUninstallFailure",
    TestCleanupHiiInstall_KeepsBothHandlesOnUninstallFailure,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Cleanup removes partial protocol inputs",
    "CleanupRemovesPartial",
    TestCleanupHiiInstall_RemovesPartialProtocolInput,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );

  AddTestCase (
    Suite,
    "Cleanup removes device path only input",
    "CleanupRemovesDevicePathOnly",
    TestCleanupHiiInstall_RemovesDevicePathOnlyInput,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );

  AddTestCase (
    Suite,
    "Cleanup keeps packages when the driver handle is missing",
    "CleanupKeepsPackagesNoHandle",
    TestCleanupHiiInstall_KeepsPackagesWhenHandleMissing,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );

  AddTestCase (
    Suite,
    "Cleanup keeps handle when no protocols supplied",
    "CleanupKeepsHandleNoProtocols",
    TestCleanupHiiInstall_KeepsHandleWhenNoProtocols,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Config access declines a foreign varstore",
    "ConfigAccessForeignVarStore",
    TestConfigAccess_ForeignVarStoreReturnsNotFound,
    HiiConfigHelperUnitTestSetup,
    HiiConfigHelperUnitTestTeardown,
    NULL
    );

  Status = RunAllTestSuites (Framework);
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
