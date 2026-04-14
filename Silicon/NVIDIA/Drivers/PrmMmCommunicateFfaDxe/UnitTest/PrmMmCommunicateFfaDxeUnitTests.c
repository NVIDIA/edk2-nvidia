/** @file

  Host-based unit tests for PrmMmCommunicateFfaDxe.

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

#ifndef MDE_CPU_AARCH64
#define UNIT_TEST_DEFINED_MDE_CPU_AARCH64
#define MDE_CPU_AARCH64
#endif
#include <Library/ArmFfaLib.h>
#ifdef UNIT_TEST_DEFINED_MDE_CPU_AARCH64
  #undef MDE_CPU_AARCH64
  #undef UNIT_TEST_DEFINED_MDE_CPU_AARCH64
#endif

#include <Library/BaseMemoryLib.h>
#include <Library/StMmDxeGetBuffersLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/MmCommunication2.h>

#define UNIT_TEST_NAME              "PrmMmCommunicateFfaDxe Unit Tests"
#define UNIT_TEST_VERSION           "1.0"
#define UNIT_TEST_NS_BUFFER_SIZE    256
#define UNIT_TEST_COMM_BUFFER_SIZE  256

STATIC UINT8                 mNsBuffer[UNIT_TEST_NS_BUFFER_SIZE];
STATIC UINT8                 mCommBuffer[UNIT_TEST_COMM_BUFFER_SIZE];
STATIC UINT8                 mExpectedPayload[16];
STATIC UINT8                 mResponsePayload[16];
STATIC UINTN                 mExpectedPayloadSize;
STATIC UINTN                 mResponsePayloadSize;
STATIC BOOLEAN               mExpectFfaPayload;
STATIC EFI_STATUS            mFfaSendStatus;
STATIC EFI_STATUS            mPrmServiceStatus;
STATIC UINTN                 mFfaSendCallCount;
STATIC EFI_STATUS            mGetBufferStatus;
STATIC UINT64                mGetBufferBase;
STATIC UINT32                mGetBufferSize;
STATIC UINT32                mLastBufferFid;
STATIC UINTN                 mGetBufferCallCount;
STATIC EFI_STATUS            mGetPartIdStatus;
STATIC UINT16                mGetPartIdValue;
STATIC UINTN                 mGetPartIdCallCount;
STATIC EFI_STATUS            mInstallProtocolStatus;
STATIC EFI_STATUS            mUninstallProtocolStatus;
STATIC UINTN                 mInstallProtocolCallCount;
STATIC UINTN                 mUninstallProtocolCallCount;
STATIC VOID                  *mInstalledProtocol;
STATIC EFI_HANDLE            mInstalledHandle;
STATIC EFI_STATUS            mCreateEventStatus;
STATIC UINTN                 mCreateEventCallCount;
STATIC EFI_EVENT             mCreatedEvent;
STATIC EFI_EVENT             mVirtualAddressEvent;
STATIC EFI_STATUS            mConvertPointerStatus;
STATIC UINTN                 mConvertPointerCallCount;
STATIC EFI_DXE_SERVICES      mDxeServices;
STATIC EFI_STATUS            mSetMemorySpaceAttributesStatus;
STATIC UINTN                 mSetMemorySpaceAttributesCallCount;
STATIC EFI_PHYSICAL_ADDRESS  mSetMemorySpaceAttributesBase;
STATIC UINT64                mSetMemorySpaceAttributesLength;
STATIC UINT64                mSetMemorySpaceAttributesAttributes;
EFI_DXE_SERVICES             *gDS = &mDxeServices;

#include "../PrmMmCommunicateFfaDxe.c"

STATIC
UINTN
MmCommunicateHeaderSize (
  VOID
  )
{
  return sizeof (((EFI_MM_COMMUNICATE_HEADER *)0)->HeaderGuid) +
         sizeof (((EFI_MM_COMMUNICATE_HEADER *)0)->MessageLength);
}

EFI_STATUS
EFIAPI
StMmDxeGetBuffer (
  IN UINT32   Fid,
  OUT UINT64  *BufferBase,
  OUT UINT32  *BufferSize
  )
{
  mGetBufferCallCount++;
  mLastBufferFid = Fid;

  if (EFI_ERROR (mGetBufferStatus)) {
    return mGetBufferStatus;
  }

  *BufferBase = mGetBufferBase;
  *BufferSize = mGetBufferSize;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
GetStmmPartId (
  UINT16  *PartId
  )
{
  mGetPartIdCallCount++;

  if (EFI_ERROR (mGetPartIdStatus)) {
    return mGetPartIdStatus;
  }

  *PartId = mGetPartIdValue;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
ArmFfaLibMsgSendDirectReq2 (
  IN     UINT16           DestPartId,
  IN     EFI_GUID         *ServiceGuid,
  IN OUT DIRECT_MSG_ARGS  *ImpDefArgs
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;

  mFfaSendCallCount++;
  assert_int_equal (DestPartId, mGetPartIdValue);
  assert_true (CompareGuid (ServiceGuid, &gNVIDIAPrmFfaServiceGuid));
  assert_non_null (ImpDefArgs);

  if (mExpectFfaPayload) {
    Header = (EFI_MM_COMMUNICATE_HEADER *)(UINTN)PrmNsBufBase;
    assert_int_equal (Header->MessageLength, mExpectedPayloadSize);
    assert_memory_equal (
      Header->Data,
      mExpectedPayload,
      mExpectedPayloadSize
      );
  }

  if (EFI_ERROR (mFfaSendStatus)) {
    return mFfaSendStatus;
  }

  ImpDefArgs->Arg0 = (UINTN)mPrmServiceStatus;
  if (!EFI_ERROR (mPrmServiceStatus)) {
    Header                = (EFI_MM_COMMUNICATE_HEADER *)(UINTN)PrmNsBufBase;
    Header->MessageLength = mResponsePayloadSize;
    CopyMem (Header->Data, mResponsePayload, mResponsePayloadSize);
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallProtocolInterface (
  IN OUT EFI_HANDLE          *Handle,
  IN     EFI_GUID            *Protocol,
  IN     EFI_INTERFACE_TYPE  InterfaceType,
  IN     VOID                *Interface
  )
{
  mInstallProtocolCallCount++;
  assert_non_null (Handle);
  assert_true (CompareGuid (Protocol, &gNVIDIAMmPrmCommunication2ProtocolGuid));
  assert_int_equal (InterfaceType, EFI_NATIVE_INTERFACE);
  assert_ptr_equal (Interface, &mMmPrmCommunication2);

  if (EFI_ERROR (mInstallProtocolStatus)) {
    return mInstallProtocolStatus;
  }

  mInstalledHandle   = (EFI_HANDLE)&mInstalledHandle;
  *Handle            = mInstalledHandle;
  mInstalledProtocol = Interface;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestUninstallProtocolInterface (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *Protocol,
  IN VOID        *Interface
  )
{
  mUninstallProtocolCallCount++;
  assert_ptr_equal (Handle, mInstalledHandle);
  assert_true (CompareGuid (Protocol, &gNVIDIAMmPrmCommunication2ProtocolGuid));
  assert_ptr_equal (Interface, &mMmPrmCommunication2);

  if (!EFI_ERROR (mUninstallProtocolStatus)) {
    mInstalledProtocol = NULL;
  }

  return mUninstallProtocolStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCreateEvent (
  IN  UINT32            Type,
  IN  EFI_TPL           NotifyTpl,
  IN  EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN  VOID              *NotifyContext OPTIONAL,
  OUT EFI_EVENT         *Event
  )
{
  mCreateEventCallCount++;
  assert_int_equal (Type, EVT_SIGNAL_VIRTUAL_ADDRESS_CHANGE);
  assert_int_equal (NotifyTpl, TPL_NOTIFY);
  assert_ptr_equal (NotifyFunction, NotifyChangeVirtualAddress);
  assert_null (NotifyContext);
  assert_non_null (Event);

  if (EFI_ERROR (mCreateEventStatus)) {
    return mCreateEventStatus;
  }

  *Event        = mVirtualAddressEvent;
  mCreatedEvent = *Event;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestConvertPointer (
  IN UINTN  DebugDisposition,
  IN VOID   **Address
  )
{
  mConvertPointerCallCount++;
  assert_int_equal (DebugDisposition, EFI_OPTIONAL_PTR);
  assert_ptr_equal (Address, &PrmNsBufBase);

  return mConvertPointerStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSetMemorySpaceAttributes (
  IN EFI_PHYSICAL_ADDRESS  BaseAddress,
  IN UINT64                Length,
  IN UINT64                Attributes
  )
{
  mSetMemorySpaceAttributesCallCount++;
  mSetMemorySpaceAttributesBase       = BaseAddress;
  mSetMemorySpaceAttributesLength     = Length;
  mSetMemorySpaceAttributesAttributes = Attributes;

  return mSetMemorySpaceAttributesStatus;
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
    Header->Data[Index] = (UINT8)(Index + 1);
  }

  return Header;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mNsBuffer, sizeof (mNsBuffer));
  ZeroMem (mCommBuffer, sizeof (mCommBuffer));
  ZeroMem (mExpectedPayload, sizeof (mExpectedPayload));
  ZeroMem (mResponsePayload, sizeof (mResponsePayload));

  mExpectedPayloadSize        = 0;
  mResponsePayloadSize        = 0;
  mExpectFfaPayload           = FALSE;
  mFfaSendStatus              = EFI_SUCCESS;
  mPrmServiceStatus           = EFI_SUCCESS;
  mFfaSendCallCount           = 0;
  mGetBufferStatus            = EFI_SUCCESS;
  mGetBufferBase              = (UINTN)mNsBuffer;
  mGetBufferSize              = sizeof (mNsBuffer);
  mLastBufferFid              = 0;
  mGetBufferCallCount         = 0;
  mGetPartIdStatus            = EFI_SUCCESS;
  mGetPartIdValue             = 0x1234;
  mGetPartIdCallCount         = 0;
  mInstallProtocolStatus      = EFI_SUCCESS;
  mUninstallProtocolStatus    = EFI_SUCCESS;
  mInstallProtocolCallCount   = 0;
  mUninstallProtocolCallCount = 0;
  mInstalledProtocol          = NULL;
  mInstalledHandle            = NULL;
  mCreateEventStatus          = EFI_SUCCESS;
  mCreateEventCallCount       = 0;
  mCreatedEvent               = NULL;
  mVirtualAddressEvent        = (EFI_EVENT)(UINTN)0xDEADBEEF;
  mConvertPointerStatus       = EFI_SUCCESS;
  mConvertPointerCallCount    = 0;
  ZeroMem (&mDxeServices, sizeof (mDxeServices));
  mDxeServices.SetMemorySpaceAttributes = UnitTestSetMemorySpaceAttributes;
  gDS                                   = &mDxeServices;
  mSetMemorySpaceAttributesStatus       = EFI_SUCCESS;
  mSetMemorySpaceAttributesCallCount    = 0;
  mSetMemorySpaceAttributesBase         = 0;
  mSetMemorySpaceAttributesLength       = 0;
  mSetMemorySpaceAttributesAttributes   = 0;

  PrmNsBufBase               = (UINTN)mNsBuffer;
  PrmNsBufSize               = sizeof (mNsBuffer);
  StmmPartId                 = mGetPartIdValue;
  mMmPrmCommunicateHandle    = NULL;
  mVirtualAddressChangeEvent = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);

  gBS->InstallProtocolInterface   = UnitTestInstallProtocolInterface;
  gBS->UninstallProtocolInterface = UnitTestUninstallProtocolInterface;
  gBS->CreateEvent                = UnitTestCreateEvent;
  gRT->ConvertPointer             = UnitTestConvertPointer;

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
TestCommunicateRejectsNullBuffers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  CommSize;

  CommSize = sizeof (mCommBuffer);
  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicate (&mMmPrmCommunication2, NULL, mCommBuffer, &CommSize),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicate (&mMmPrmCommunication2, mCommBuffer, NULL, &CommSize),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mFfaSendCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateRejectsEmptySize (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;
  UINTN                      CommSize;

  Header   = InitCommBuffer (4);
  CommSize = 0;

  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicate (&mMmPrmCommunication2, mCommBuffer, mCommBuffer, &CommSize),
    EFI_BAD_BUFFER_SIZE
    );
  UT_ASSERT_EQUAL (CommSize, PrmNsBufSize);
  UT_ASSERT_EQUAL (Header->MessageLength, 4);
  UT_ASSERT_EQUAL (mFfaSendCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateCopiesResponse (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;
  UINTN                      CommSize;

  Header = InitCommBuffer (4);

  mExpectedPayloadSize = 4;
  CopyMem (mExpectedPayload, Header->Data, mExpectedPayloadSize);
  mExpectFfaPayload = TRUE;

  mResponsePayloadSize = 3;
  mResponsePayload[0]  = 0xA1;
  mResponsePayload[1]  = 0xB2;
  mResponsePayload[2]  = 0xC3;

  CommSize = MmCommunicateHeaderSize () + Header->MessageLength;

  UT_ASSERT_NOT_EFI_ERROR (
    PrmMmCommunicate (&mMmPrmCommunication2, mCommBuffer, mCommBuffer, &CommSize)
    );
  UT_ASSERT_EQUAL (mFfaSendCallCount, 1);
  UT_ASSERT_EQUAL (CommSize, MmCommunicateHeaderSize () + mResponsePayloadSize);
  UT_ASSERT_EQUAL (Header->MessageLength, mResponsePayloadSize);
  UT_ASSERT_MEM_EQUAL (Header->Data, mResponsePayload, mResponsePayloadSize);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateReturnsFfaFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;
  UINTN                      CommSize;

  Header         = InitCommBuffer (2);
  CommSize       = MmCommunicateHeaderSize () + Header->MessageLength;
  mFfaSendStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicate (&mMmPrmCommunication2, mCommBuffer, mCommBuffer, &CommSize),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mFfaSendCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestCommunicateReturnsPrmServiceFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_MM_COMMUNICATE_HEADER  *Header;
  UINTN                      CommSize;

  Header            = InitCommBuffer (2);
  CommSize          = MmCommunicateHeaderSize () + Header->MessageLength;
  mPrmServiceStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicate (&mMmPrmCommunication2, mCommBuffer, mCommBuffer, &CommSize),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mFfaSendCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallsProtocolAndEvent (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (PrmMmCommunicateFfaDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mGetBufferCallCount, 1);
  UT_ASSERT_EQUAL (mLastBufferFid, GET_MM_PRM_BUFFER_FID);
  UT_ASSERT_EQUAL (mGetPartIdCallCount, 1);
  UT_ASSERT_EQUAL (mSetMemorySpaceAttributesCallCount, 1);
  UT_ASSERT_EQUAL (mSetMemorySpaceAttributesBase, mGetBufferBase);
  UT_ASSERT_EQUAL (mSetMemorySpaceAttributesLength, mGetBufferSize);
  UT_ASSERT_EQUAL (
    mSetMemorySpaceAttributesAttributes,
    EFI_MEMORY_UC | EFI_MEMORY_RUNTIME
    );
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledProtocol, &mMmPrmCommunication2);
  UT_ASSERT_EQUAL (mCreatedEvent, mVirtualAddressEvent);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeSkipsUnsupportedBuffer (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetBufferStatus = EFI_UNSUPPORTED;

  UT_ASSERT_NOT_EFI_ERROR (PrmMmCommunicateFfaDxeInitialize (NULL, NULL));
  UT_ASSERT_EQUAL (mGetBufferCallCount, 1);
  UT_ASSERT_EQUAL (mGetPartIdCallCount, 0);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsBufferFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetBufferStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicateFfaDxeInitialize (NULL, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mGetBufferCallCount, 1);
  UT_ASSERT_EQUAL (mGetPartIdCallCount, 0);
  UT_ASSERT_EQUAL (mSetMemorySpaceAttributesCallCount, 0);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsPartIdFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGetPartIdStatus = EFI_NOT_READY;

  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicateFfaDxeInitialize (NULL, NULL),
    EFI_NOT_READY
    );
  UT_ASSERT_EQUAL (mGetBufferCallCount, 1);
  UT_ASSERT_EQUAL (mGetPartIdCallCount, 1);
  UT_ASSERT_EQUAL (mSetMemorySpaceAttributesCallCount, 0);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsMemoryAttributeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mSetMemorySpaceAttributesStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicateFfaDxeInitialize (NULL, NULL),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mGetBufferCallCount, 1);
  UT_ASSERT_EQUAL (mGetPartIdCallCount, 1);
  UT_ASSERT_EQUAL (mSetMemorySpaceAttributesCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallProtocolStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicateFfaDxeInitialize (NULL, NULL),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mGetBufferCallCount, 1);
  UT_ASSERT_EQUAL (mGetPartIdCallCount, 1);
  UT_ASSERT_EQUAL (mSetMemorySpaceAttributesCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 0);
  UT_ASSERT_EQUAL (mInstalledProtocol, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeUninstallsOnEventFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mCreateEventStatus = EFI_OUT_OF_RESOURCES;

  UT_ASSERT_STATUS_EQUAL (
    PrmMmCommunicateFfaDxeInitialize (NULL, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mSetMemorySpaceAttributesCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledProtocol, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestVirtualAddressFailureClearsBuffer (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mConvertPointerStatus = EFI_DEVICE_ERROR;
  PrmNsBufBase          = (UINTN)mNsBuffer;
  PrmNsBufSize          = sizeof (mNsBuffer);

  NotifyChangeVirtualAddress (NULL, NULL);
  UT_ASSERT_EQUAL (mConvertPointerCallCount, 1);
  UT_ASSERT_EQUAL (PrmNsBufBase, 0);
  UT_ASSERT_EQUAL (PrmNsBufSize, 0);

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
             "PRM MM communication",
             "PrmMmCommunicateFfaDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Reject NULL communication buffers",
    "NullBuffers",
    TestCommunicateRejectsNullBuffers,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject zero caller buffer size",
    "EmptySize",
    TestCommunicateRejectsEmptySize,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Copy MM response back to the caller",
    "CopyResponse",
    TestCommunicateCopiesResponse,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return FFA transport failure",
    "FfaFailure",
    TestCommunicateReturnsFfaFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return PRM service failure",
    "PrmServiceFailure",
    TestCommunicateReturnsPrmServiceFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install protocol and VA-change event",
    "InitializeInstalls",
    TestInitializeInstallsProtocolAndEvent,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Skip install when PRM buffer is unsupported",
    "InitializeUnsupportedBuffer",
    TestInitializeSkipsUnsupportedBuffer,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return PRM buffer discovery failure",
    "InitializeBufferFailure",
    TestInitializeReturnsBufferFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return StMM partition ID failure",
    "InitializePartIdFailure",
    TestInitializeReturnsPartIdFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return memory attribute failure before protocol install",
    "InitializeMemoryAttributesFailure",
    TestInitializeReturnsMemoryAttributeFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return protocol install failure before event creation",
    "InitializeInstallFailure",
    TestInitializeReturnsInstallFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Uninstall protocol when event creation fails",
    "InitializeEventFailure",
    TestInitializeUninstallsOnEventFailure,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Clear PRM buffer on VA conversion failure",
    "VirtualAddressFailure",
    TestVirtualAddressFailureClearsBuffer,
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
