/** @file

  Host-based unit tests for NvidiaCapsuleRuntimeDxe.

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
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/SavedCapsuleProtocol.h>

#define UNIT_TEST_NAME     "NvidiaCapsuleRuntimeDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"
#define TEST_READY_EVENT   ((EFI_EVENT)0xCA500001)
#define TEST_END_EVENT     ((EFI_EVENT)0xCA500002)
#define TEST_VA_EVENT      ((EFI_EVENT)0xCA500003)
#define TEST_HANDLE        ((EFI_HANDLE)0xCA500004)
#define MAX_CLOSED_EVENTS  4
#define TEST_CAPSULE_SIZE  64

STATIC EFI_STATUS        mCreateEventStatus;
STATIC EFI_STATUS        mLocateCapsuleArchStatus;
STATIC EFI_STATUS        mInstallProtocolStatus;
STATIC EFI_STATUS        mSupportCapsuleStatus;
STATIC EFI_STATUS        mCapsuleStoreStatus;
STATIC EFI_STATUS        mCapsuleLoadStatus;
STATIC EFI_STATUS        mSavedCapsuleInitStatus;
STATIC UINTN             mCreateEventCallCount;
STATIC UINTN             mLocateProtocolCallCount;
STATIC UINTN             mInstallProtocolCallCount;
STATIC UINTN             mSupportCapsuleCallCount;
STATIC UINTN             mCapsuleStoreCallCount;
STATIC UINTN             mCapsuleLoadCallCount;
STATIC UINTN             mSavedCapsuleInitCallCount;
STATIC UINTN             mCalculateCrc32CallCount;
STATIC UINTN             mCloseEventCallCount;
STATIC EFI_EVENT         mClosedEvents[MAX_CLOSED_EVENTS];
STATIC EFI_EVENT_NOTIFY  mReadyToBootNotifyFunction;
STATIC EFI_EVENT_NOTIFY  mEndOfDxeNotifyFunction;
STATIC EFI_EVENT_NOTIFY  mAddressChangeNotifyFunction;
STATIC VOID              *mInstalledProtocolInterface;
STATIC UINT8             mStoredCapsule[TEST_CAPSULE_SIZE];
STATIC UINTN             mStoredCapsuleSize;
STATIC UINT8             mLoadedCapsule[TEST_CAPSULE_SIZE];

#undef STATIC
#define STATIC
#include "../NvidiaCapsuleRuntimeDxe.c"
#undef STATIC
#define STATIC  static

EFI_STATUS
EFIAPI
SupportCapsuleImage (
  IN EFI_CAPSULE_HEADER  *CapsuleHeader
  )
{
  mSupportCapsuleCallCount++;
  assert_non_null (CapsuleHeader);

  return mSupportCapsuleStatus;
}

EFI_STATUS
EFIAPI
CapsuleStore (
  IN VOID   *CapsuleData,
  IN UINTN  Size
  )
{
  mCapsuleStoreCallCount++;
  assert_non_null (CapsuleData);
  assert_true (Size <= sizeof (mStoredCapsule));

  if (EFI_ERROR (mCapsuleStoreStatus)) {
    return mCapsuleStoreStatus;
  }

  CopyMem (mStoredCapsule, CapsuleData, Size);
  mStoredCapsuleSize = Size;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
CapsuleLoad (
  IN VOID   *Buffer,
  IN UINTN  Size
  )
{
  mCapsuleLoadCallCount++;
  assert_non_null (Buffer);
  assert_true (Size <= sizeof (mLoadedCapsule));

  if (EFI_ERROR (mCapsuleLoadStatus)) {
    return mCapsuleLoadStatus;
  }

  CopyMem (Buffer, mLoadedCapsule, Size);
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
SavedCapsuleLibInitialize (
  VOID
  )
{
  mSavedCapsuleInitCallCount++;
  return mSavedCapsuleInitStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCreateEventEx (
  IN UINT32            Type,
  IN EFI_TPL           NotifyTpl,
  IN EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN CONST VOID        *NotifyContext OPTIONAL,
  IN CONST EFI_GUID    *EventGroup OPTIONAL,
  OUT EFI_EVENT        *Event
  )
{
  mCreateEventCallCount++;
  assert_int_equal (Type, EVT_NOTIFY_SIGNAL);
  assert_null (NotifyContext);
  assert_non_null (EventGroup);
  assert_non_null (Event);

  if (EFI_ERROR (mCreateEventStatus)) {
    return mCreateEventStatus;
  }

  if (CompareGuid (EventGroup, &gEfiEventReadyToBootGuid)) {
    assert_int_equal (NotifyTpl, TPL_CALLBACK);
    assert_ptr_equal (NotifyFunction, ReadyToBootNotify);
    mReadyToBootNotifyFunction = NotifyFunction;
    *Event                     = TEST_READY_EVENT;
  } else if (CompareGuid (EventGroup, &gEfiEndOfDxeEventGroupGuid)) {
    assert_int_equal (NotifyTpl, TPL_CALLBACK);
    assert_ptr_equal (NotifyFunction, EndOfDxeNotify);
    mEndOfDxeNotifyFunction = NotifyFunction;
    *Event                  = TEST_END_EVENT;
  } else {
    assert_true (CompareGuid (EventGroup, &gEfiEventVirtualAddressChangeGuid));
    assert_int_equal (NotifyTpl, TPL_NOTIFY);
    assert_ptr_equal (NotifyFunction, AddressChangeNotify);
    mAddressChangeNotifyFunction = NotifyFunction;
    *Event                       = TEST_VA_EVENT;
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  assert_true (mCloseEventCallCount < MAX_CLOSED_EVENTS);
  mClosedEvents[mCloseEventCallCount++] = Event;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateProtocol (
  IN EFI_GUID  *Protocol,
  IN VOID      *Registration OPTIONAL,
  OUT VOID     **Interface
  )
{
  mLocateProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gEfiCapsuleArchProtocolGuid));
  assert_null (Registration);
  assert_non_null (Interface);

  if (EFI_ERROR (mLocateCapsuleArchStatus)) {
    return mLocateCapsuleArchStatus;
  }

  *Interface = (VOID *)0xCA510000;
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

  mInstallProtocolCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  ProtocolGuid = VA_ARG (Args, EFI_GUID *);
  Interface    = VA_ARG (Args, VOID *);
  assert_true (CompareGuid (ProtocolGuid, &gNVIDIASavedCapsuleProtocolGuid));
  assert_null (VA_ARG (Args, VOID *));
  VA_END (Args);

  if (!EFI_ERROR (mInstallProtocolStatus)) {
    *Handle                     = TEST_HANDLE;
    mInstalledProtocolInterface = Interface;
  }

  return mInstallProtocolStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCalculateCrc32 (
  IN  VOID    *Data,
  IN  UINTN   DataSize,
  OUT UINT32  *Crc32
  )
{
  mCalculateCrc32CallCount++;
  assert_non_null (Data);
  assert_non_null (Crc32);

  *Crc32 = CalculateCrc32 (Data, DataSize);
  return EFI_SUCCESS;
}

STATIC
VOID
InitCapsule (
  OUT UINT8               *CapsuleBuffer,
  IN  UINTN               CapsuleSize,
  IN  CONST EFI_GUID      *CapsuleGuid,
  IN  UINT32              Flags,
  OUT EFI_CAPSULE_HEADER  **CapsuleHeader
  )
{
  UINTN               Index;
  EFI_CAPSULE_HEADER  *Header;

  for (Index = 0; Index < CapsuleSize; Index++) {
    CapsuleBuffer[Index] = (UINT8)(Index + 1);
  }

  Header                   = (EFI_CAPSULE_HEADER *)CapsuleBuffer;
  Header->CapsuleGuid      = *CapsuleGuid;
  Header->HeaderSize       = sizeof (*Header);
  Header->Flags            = Flags;
  Header->CapsuleImageSize = CapsuleSize;
  *CapsuleHeader           = Header;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);

  mReadyToBootEvent   = NULL;
  mAddressChangeEvent = NULL;
  mEndOfDxeEvent      = NULL;
  ZeroMem (&mSavedCapsuleInfo, sizeof (mSavedCapsuleInfo));
  ZeroMem (&mProtocol, sizeof (mProtocol));

  mCreateEventStatus           = EFI_SUCCESS;
  mLocateCapsuleArchStatus     = EFI_SUCCESS;
  mInstallProtocolStatus       = EFI_SUCCESS;
  mSupportCapsuleStatus        = EFI_SUCCESS;
  mCapsuleStoreStatus          = EFI_SUCCESS;
  mCapsuleLoadStatus           = EFI_SUCCESS;
  mSavedCapsuleInitStatus      = EFI_SUCCESS;
  mCreateEventCallCount        = 0;
  mLocateProtocolCallCount     = 0;
  mInstallProtocolCallCount    = 0;
  mSupportCapsuleCallCount     = 0;
  mCapsuleStoreCallCount       = 0;
  mCapsuleLoadCallCount        = 0;
  mSavedCapsuleInitCallCount   = 0;
  mCalculateCrc32CallCount     = 0;
  mCloseEventCallCount         = 0;
  mReadyToBootNotifyFunction   = NULL;
  mEndOfDxeNotifyFunction      = NULL;
  mAddressChangeNotifyFunction = NULL;
  mInstalledProtocolInterface  = NULL;
  mStoredCapsuleSize           = 0;
  ZeroMem (mClosedEvents, sizeof (mClosedEvents));
  ZeroMem (mStoredCapsule, sizeof (mStoredCapsule));
  ZeroMem (mLoadedCapsule, sizeof (mLoadedCapsule));

  gBS->CreateEventEx                     = UnitTestCreateEventEx;
  gBS->CloseEvent                        = UnitTestCloseEvent;
  gBS->LocateProtocol                    = UnitTestLocateProtocol;
  gBS->InstallMultipleProtocolInterfaces =
    UnitTestInstallMultipleProtocolInterfaces;
  gBS->CalculateCrc32 = UnitTestCalculateCrc32;
  gRT->Hdr.HeaderSize = sizeof (*gRT);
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
  UefiRuntimeServicesTableDeinit (FALSE);
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUpdateCapsuleRejectsInvalidRequests (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8               CapsuleBuffer[TEST_CAPSULE_SIZE];
  EFI_CAPSULE_HEADER  *Header;
  EFI_CAPSULE_HEADER  *Headers[2];

  InitCapsule (
    CapsuleBuffer,
    sizeof (CapsuleBuffer),
    &gNVIDIAPublicVariableGuid,
    0,
    &Header
    );
  Headers[0] = Header;
  Headers[1] = Header;

  UT_ASSERT_EQUAL (NvidiaUpdateCapsule (Headers, 0, 0), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (NvidiaUpdateCapsule (Headers, 2, 0), EFI_UNSUPPORTED);

  Header->Flags = CAPSULE_FLAGS_POPULATE_SYSTEM_TABLE;
  UT_ASSERT_EQUAL (NvidiaUpdateCapsule (Headers, 1, 0), EFI_INVALID_PARAMETER);

  Header->Flags = CAPSULE_FLAGS_INITIATE_RESET;
  UT_ASSERT_EQUAL (NvidiaUpdateCapsule (Headers, 1, 0), EFI_INVALID_PARAMETER);

  Header->Flags = CAPSULE_FLAGS_PERSIST_ACROSS_RESET;
  UT_ASSERT_EQUAL (NvidiaUpdateCapsule (Headers, 1, 0), EFI_INVALID_PARAMETER);

  Header->CapsuleGuid = gEfiFmpCapsuleGuid;
  Header->Flags       = CAPSULE_FLAGS_PERSIST_ACROSS_RESET |
                        CAPSULE_FLAGS_POPULATE_SYSTEM_TABLE;
  UT_ASSERT_EQUAL (
    NvidiaUpdateCapsule (Headers, 1, (EFI_PHYSICAL_ADDRESS)0x1000),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUpdateCapsuleStoresSupportedCapsule (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8               CapsuleBuffer[TEST_CAPSULE_SIZE];
  EFI_CAPSULE_HEADER  *Header;
  EFI_CAPSULE_HEADER  *Headers[1];
  SAVED_CAPSULE_INFO  SavedInfo;
  UINTN               Size;
  UINT32              Attributes;
  UINT32              ExpectedChecksum;

  InitCapsule (
    CapsuleBuffer,
    sizeof (CapsuleBuffer),
    &gNVIDIAPublicVariableGuid,
    0,
    &Header
    );
  Headers[0]       = Header;
  ExpectedChecksum = CalculateCrc32 (Header, Header->CapsuleImageSize);
  Size             = sizeof (SavedInfo);
  Attributes       = 0;

  UT_ASSERT_NOT_EFI_ERROR (NvidiaUpdateCapsule (Headers, 1, 0));
  UT_ASSERT_EQUAL (mSupportCapsuleCallCount, 1);
  UT_ASSERT_EQUAL (mCapsuleStoreCallCount, 1);
  UT_ASSERT_EQUAL (mStoredCapsuleSize, sizeof (CapsuleBuffer));
  UT_ASSERT_MEM_EQUAL (mStoredCapsule, CapsuleBuffer, sizeof (CapsuleBuffer));

  UT_ASSERT_NOT_EFI_ERROR (
    gRT->GetVariable (
           SAVED_CAPSULE_VARIABLE_NAME,
           &gNVIDIAPublicVariableGuid,
           &Attributes,
           &Size,
           &SavedInfo
           )
    );
  UT_ASSERT_EQUAL (Size, sizeof (SavedInfo));
  UT_ASSERT_EQUAL (SavedInfo.Header.CapsuleImageSize, sizeof (CapsuleBuffer));
  UT_ASSERT_EQUAL (SavedInfo.Checksum, ExpectedChecksum);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUpdateCapsulePropagatesSupportAndStoreFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8               CapsuleBuffer[TEST_CAPSULE_SIZE];
  EFI_CAPSULE_HEADER  *Header;
  EFI_CAPSULE_HEADER  *Headers[1];

  InitCapsule (
    CapsuleBuffer,
    sizeof (CapsuleBuffer),
    &gNVIDIAPublicVariableGuid,
    0,
    &Header
    );
  Headers[0] = Header;

  mSupportCapsuleStatus = EFI_UNSUPPORTED;
  UT_ASSERT_EQUAL (NvidiaUpdateCapsule (Headers, 1, 0), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mCapsuleStoreCallCount, 0);

  mSupportCapsuleStatus = EFI_SUCCESS;
  mCapsuleStoreStatus   = EFI_DEVICE_ERROR;
  UT_ASSERT_EQUAL (NvidiaUpdateCapsule (Headers, 1, 0), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mCapsuleStoreCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyToBootInstallsRuntimeUpdateCapsule (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ReadyToBootNotify (TEST_READY_EVENT, NULL);

  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mClosedEvents[0], (UINTN)TEST_READY_EVENT);
  UT_ASSERT_EQUAL ((UINTN)gRT->UpdateCapsule, (UINTN)NvidiaUpdateCapsule);
  UT_ASSERT_EQUAL (mCalculateCrc32CallCount, 1);
  UT_ASSERT_EQUAL (mLocateProtocolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyToBootSkipsWithoutCapsuleArchProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocateCapsuleArchStatus = EFI_NOT_FOUND;

  ReadyToBootNotify (TEST_READY_EVENT, NULL);

  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)gRT->UpdateCapsule, (UINTN)NULL);
  UT_ASSERT_EQUAL (mCalculateCrc32CallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEndOfDxeInitializesSavedCapsuleLib (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mReadyToBootEvent = TEST_READY_EVENT;

  EndOfDxeNotify (TEST_END_EVENT, NULL);

  UT_ASSERT_EQUAL (mSavedCapsuleInitCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mClosedEvents[0], (UINTN)TEST_END_EVENT);
  UT_ASSERT_EQUAL ((UINTN)mReadyToBootEvent, (UINTN)TEST_READY_EVENT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEndOfDxeClosesReadyToBootOnInitializeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mReadyToBootEvent       = TEST_READY_EVENT;
  mSavedCapsuleInitStatus = EFI_OUT_OF_RESOURCES;

  EndOfDxeNotify (TEST_END_EVENT, NULL);

  UT_ASSERT_EQUAL (mSavedCapsuleInitCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 2);
  UT_ASSERT_EQUAL ((UINTN)mClosedEvents[0], (UINTN)TEST_END_EVENT);
  UT_ASSERT_EQUAL ((UINTN)mClosedEvents[1], (UINTN)TEST_READY_EVENT);
  UT_ASSERT_EQUAL ((UINTN)mReadyToBootEvent, (UINTN)NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallsSavedCapsuleProtocolWhenVariableExists (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  SAVED_CAPSULE_INFO  SavedInfo;

  ZeroMem (&SavedInfo, sizeof (SavedInfo));
  SavedInfo.Header.CapsuleImageSize = TEST_CAPSULE_SIZE;
  SavedInfo.Checksum                = 0x12345678;
  UT_ASSERT_NOT_EFI_ERROR (
    gRT->SetVariable (
           SAVED_CAPSULE_VARIABLE_NAME,
           &gNVIDIAPublicVariableGuid,
           EFI_VARIABLE_BOOTSERVICE_ACCESS |
           EFI_VARIABLE_RUNTIME_ACCESS |
           EFI_VARIABLE_NON_VOLATILE,
           sizeof (SavedInfo),
           &SavedInfo
           )
    );

  UT_ASSERT_NOT_EFI_ERROR (NvidiaCapsuleRuntimeDxeInitialize (NULL, NULL));

  UT_ASSERT_EQUAL (mCreateEventCallCount, 3);
  UT_ASSERT_EQUAL ((UINTN)mReadyToBootEvent, (UINTN)TEST_READY_EVENT);
  UT_ASSERT_EQUAL ((UINTN)mEndOfDxeEvent, (UINTN)TEST_END_EVENT);
  UT_ASSERT_EQUAL ((UINTN)mAddressChangeEvent, (UINTN)TEST_VA_EVENT);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL ((UINTN)mInstalledProtocolInterface, (UINTN)&mProtocol);
  UT_ASSERT_EQUAL ((UINTN)mProtocol.GetCapsule, (UINTN)GetCapsule);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSucceedsWithoutSavedCapsuleVariable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (NvidiaCapsuleRuntimeDxeInitialize (NULL, NULL));

  UT_ASSERT_EQUAL (mCreateEventCallCount, 3);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);
  UT_ASSERT_EQUAL ((UINTN)mProtocol.GetCapsule, (UINTN)NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeCleansEventsOnFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mCreateEventStatus = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_EQUAL (
    NvidiaCapsuleRuntimeDxeInitialize (NULL, NULL),
    EFI_OUT_OF_RESOURCES
    );

  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetCapsuleLoadsSavedCapsule (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_CAPSULE_HEADER  *LoadedHeader;
  EFI_CAPSULE_HEADER  *ExpectedHeader;

  InitCapsule (
    mLoadedCapsule,
    sizeof (mLoadedCapsule),
    &gNVIDIAPublicVariableGuid,
    0,
    &ExpectedHeader
    );
  mSavedCapsuleInfo.Header   = *ExpectedHeader;
  mSavedCapsuleInfo.Checksum = CalculateCrc32 (
                                 mLoadedCapsule,
                                 sizeof (mLoadedCapsule)
                                 );
  mProtocol.GetCapsule = GetCapsule;
  LoadedHeader         = NULL;

  UT_ASSERT_NOT_EFI_ERROR (GetCapsule (&mProtocol, &LoadedHeader));
  UT_ASSERT_NOT_NULL (LoadedHeader);
  UT_ASSERT_EQUAL (mCapsuleLoadCallCount, 1);
  UT_ASSERT_MEM_EQUAL (LoadedHeader, mLoadedCapsule, sizeof (mLoadedCapsule));

  FreePool (LoadedHeader);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetCapsuleRejectsInvalidParametersAndLoadFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_CAPSULE_HEADER  *LoadedHeader;
  EFI_CAPSULE_HEADER  *ExpectedHeader;

  LoadedHeader = NULL;
  UT_ASSERT_EQUAL (GetCapsule (NULL, &LoadedHeader), EFI_INVALID_PARAMETER);
  UT_ASSERT_EQUAL (GetCapsule (&mProtocol, NULL), EFI_INVALID_PARAMETER);

  InitCapsule (
    mLoadedCapsule,
    sizeof (mLoadedCapsule),
    &gNVIDIAPublicVariableGuid,
    0,
    &ExpectedHeader
    );
  mSavedCapsuleInfo.Header   = *ExpectedHeader;
  mSavedCapsuleInfo.Checksum = CalculateCrc32 (
                                 mLoadedCapsule,
                                 sizeof (mLoadedCapsule)
                                 );
  mCapsuleLoadStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_EQUAL (GetCapsule (&mProtocol, &LoadedHeader), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL ((UINTN)LoadedHeader, (UINTN)NULL);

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
             "NVIDIA Capsule Runtime",
             "NvidiaCapsuleRuntime",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Reject invalid UpdateCapsule requests",
    "UpdateCapsuleInvalid",
    TestUpdateCapsuleRejectsInvalidRequests,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Store supported capsule and metadata variable",
    "UpdateCapsuleStore",
    TestUpdateCapsuleStoresSupportedCapsule,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Propagate capsule support and store failures",
    "UpdateCapsuleFailures",
    TestUpdateCapsulePropagatesSupportAndStoreFailures,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install runtime UpdateCapsule at ReadyToBoot",
    "ReadyToBootInstall",
    TestReadyToBootInstallsRuntimeUpdateCapsule,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip runtime hook without capsule arch protocol",
    "ReadyToBootNoArch",
    TestReadyToBootSkipsWithoutCapsuleArchProtocol,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Initialize saved capsule library at EndOfDxe",
    "EndOfDxeInit",
    TestEndOfDxeInitializesSavedCapsuleLib,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Close ReadyToBoot event when saved capsule init fails",
    "EndOfDxeInitFailure",
    TestEndOfDxeClosesReadyToBootOnInitializeFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install saved capsule protocol when metadata exists",
    "InitializeWithVariable",
    TestInitializeInstallsSavedCapsuleProtocolWhenVariableExists,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Succeed without saved capsule metadata",
    "InitializeNoVariable",
    TestInitializeSucceedsWithoutSavedCapsuleVariable,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return event creation failures",
    "InitializeCreateEventFailure",
    TestInitializeCleansEventsOnFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Load saved capsule data",
    "GetCapsuleLoad",
    TestGetCapsuleLoadsSavedCapsule,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid GetCapsule parameters and load failures",
    "GetCapsuleInvalid",
    TestGetCapsuleRejectsInvalidParametersAndLoadFailures,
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
