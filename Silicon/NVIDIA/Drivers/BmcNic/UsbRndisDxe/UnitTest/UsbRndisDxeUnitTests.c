/** @file

  Host-based unit tests for UsbRndisDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/MemoryAllocationStubLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/NvidiaDriverModelProtocolLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/ComponentName.h>
#include <Protocol/ComponentName2.h>
#include <Protocol/DriverBinding.h>
#include <Protocol/DriverHealth.h>

#include "../Rndis.h"
#include "../Snp.h"

#define UNIT_TEST_NAME     "UsbRndisDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_PAYLOAD_LENGTH  32
#define TEST_DRIVER_HANDLE   ((EFI_HANDLE)(UINTN)0x1000)
#define TEST_CONTROLLER      ((EFI_HANDLE)(UINTN)0x2000)

STATIC EFI_STATUS                   mInstallDriverBindingStatus;
STATIC UINTN                        mInstallDriverBindingCallCount;
STATIC EFI_STATUS                   mInstallDriverHealthStatus;
STATIC UINTN                        mInstallDriverHealthCallCount;
STATIC EFI_HANDLE                   mDriverHealthHandle;
STATIC EFI_DRIVER_BINDING_PROTOCOL  *mDriverHealthBinding;
STATIC EFI_GUID                     *mDriverHealthControllerProtocolGuid;
STATIC EFI_DRIVER_HEALTH_STATUS     mDriverHealthStatus;
STATIC UINTN                        mSetDriverHealthStatusCallCount;
STATIC UINTN                        mSetDriverHealthStatusFromEfiStatusCallCount;
STATIC EFI_STATUS                   mLastDriverHealthEfiStatus;
STATIC EFI_STATUS                   mOpenProtocolStatus;
STATIC UINTN                        mOpenProtocolCallCount;
STATIC EFI_STATUS                   mInitialSnpStatus;
STATIC UINTN                        mCloseProtocolCallCount;
STATIC UINTN                        mSetTimerCallCount;
STATIC UINTN                        mCloseEventCallCount;
STATIC EFI_USB_IO_PROTOCOL          mUsbIo;

#undef STATIC
#define STATIC
#include "../UsbRndisDxe.c"
#undef STATIC
#define STATIC  static

EFI_COMPONENT_NAME_PROTOCOL  gComponentName = {
  NULL,
  NULL,
  NULL
};

EFI_COMPONENT_NAME2_PROTOCOL  gComponentName2 = {
  NULL,
  NULL,
  NULL
};

EFI_STATUS
EFIAPI
EfiLibInstallDriverBindingComponentName2 (
  IN CONST EFI_HANDLE                    ImageHandle,
  IN CONST EFI_SYSTEM_TABLE              *SystemTable,
  IN EFI_DRIVER_BINDING_PROTOCOL         *DriverBinding,
  IN EFI_HANDLE                          DriverBindingHandle,
  IN CONST EFI_COMPONENT_NAME_PROTOCOL   *ComponentName        OPTIONAL,
  IN CONST EFI_COMPONENT_NAME2_PROTOCOL  *ComponentName2       OPTIONAL
  )
{
  mInstallDriverBindingCallCount++;
  UT_ASSERT_EQUAL (ImageHandle, TEST_DRIVER_HANDLE);
  UT_ASSERT_EQUAL (DriverBinding, &gDriverBinding);
  UT_ASSERT_EQUAL (DriverBindingHandle, TEST_DRIVER_HANDLE);
  UT_ASSERT_EQUAL (ComponentName, &gComponentName);
  UT_ASSERT_EQUAL (ComponentName2, &gComponentName2);

  if (EFI_ERROR (mInstallDriverBindingStatus)) {
    return mInstallDriverBindingStatus;
  }

  DriverBinding->DriverBindingHandle = DriverBindingHandle;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvidiaInstallDriverHealthProtocol (
  IN EFI_HANDLE                   DriverHandle,
  IN EFI_DRIVER_BINDING_PROTOCOL  *DriverBinding OPTIONAL,
  IN EFI_GUID                     *ControllerProtocolGuid OPTIONAL
  )
{
  mInstallDriverHealthCallCount++;
  mDriverHealthHandle                 = DriverHandle;
  mDriverHealthBinding                = DriverBinding;
  mDriverHealthControllerProtocolGuid = ControllerProtocolGuid;

  return mInstallDriverHealthStatus;
}

EFI_STATUS
EFIAPI
NvidiaSetDriverHealthStatus (
  IN EFI_DRIVER_HEALTH_STATUS  HealthStatus
  )
{
  mSetDriverHealthStatusCallCount++;
  mDriverHealthStatus = HealthStatus;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvidiaSetDriverHealthStatusFromEfiStatus (
  IN EFI_STATUS  Status
  )
{
  mSetDriverHealthStatusFromEfiStatusCallCount++;
  mLastDriverHealthEfiStatus = Status;
  mDriverHealthStatus        = EFI_ERROR (Status) ?
                               EfiDriverHealthStatusFailed :
                               EfiDriverHealthStatusHealthy;

  return EFI_SUCCESS;
}

BOOLEAN
IsRndisInterface (
  IN EFI_USB_IO_PROTOCOL  *UsbIo
  )
{
  return FALSE;
}

BOOLEAN
IsRndisDataInterface (
  IN EFI_USB_IO_PROTOCOL  *UsbIo
  )
{
  return FALSE;
}

EFI_STATUS
RndisConfigureUsbDevice (
  IN  EFI_USB_IO_PROTOCOL  *UsbIo,
  OUT USB_ENDPOINT_DATA    *UsbEndpoint
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
UsbRndisInitialSnpService (
  IN  USB_RNDIS_PRIVATE_DATA  *Private
  )
{
  return mInitialSnpStatus;
}

EFI_STATUS
UsbRndisInitialUsbNicInfo (
  IN  USB_RNDIS_PRIVATE_DATA  *Private
  )
{
  return EFI_SUCCESS;
}

VOID
EFIAPI
RndisReceiveControlTimer (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
}

EFI_STATUS
EFIAPI
NetLibDefaultUnload (
  IN EFI_HANDLE  ImageHandle
  )
{
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestOpenProtocol (
  IN  EFI_HANDLE  UserHandle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface OPTIONAL,
  IN  EFI_HANDLE  AgentHandle,
  IN  EFI_HANDLE  ControllerHandle,
  IN  UINT32      Attributes
  )
{
  mOpenProtocolCallCount++;
  UT_ASSERT_EQUAL (UserHandle, TEST_CONTROLLER);
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gEfiUsbIoProtocolGuid));
  UT_ASSERT_EQUAL (AgentHandle, gDriverBinding.DriverBindingHandle);
  UT_ASSERT_EQUAL (ControllerHandle, TEST_CONTROLLER);
  UT_ASSERT_EQUAL (Attributes, EFI_OPEN_PROTOCOL_BY_DRIVER);

  if (EFI_ERROR (mOpenProtocolStatus)) {
    return mOpenProtocolStatus;
  }

  UT_ASSERT_NOT_NULL (Interface);
  *Interface = &mUsbIo;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestCreateEvent (
  IN  UINT32            Type,
  IN  EFI_TPL           NotifyTpl,
  IN  EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN  VOID              *NotifyContext OPTIONAL,
  OUT EFI_EVENT         *Event
  )
{
  UT_ASSERT_EQUAL (Type, (EVT_NOTIFY_SIGNAL | EVT_TIMER));
  UT_ASSERT_EQUAL (NotifyTpl, TPL_NOTIFY);
  UT_ASSERT_EQUAL (NotifyFunction, RndisReceiveControlTimer);
  UT_ASSERT_NOT_NULL (NotifyContext);
  UT_ASSERT_NOT_NULL (Event);

  *Event = (EFI_EVENT)(UINTN)0x3000;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestCloseProtocol (
  IN EFI_HANDLE  UserHandle,
  IN EFI_GUID    *Protocol,
  IN EFI_HANDLE  AgentHandle,
  IN EFI_HANDLE  ControllerHandle
  )
{
  mCloseProtocolCallCount++;
  UT_ASSERT_EQUAL (UserHandle, TEST_CONTROLLER);
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gEfiUsbIoProtocolGuid));
  UT_ASSERT_EQUAL (AgentHandle, gDriverBinding.DriverBindingHandle);
  UT_ASSERT_EQUAL (ControllerHandle, TEST_CONTROLLER);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestSetTimer (
  IN EFI_EVENT        Event,
  IN EFI_TIMER_DELAY  Type,
  IN UINT64           TriggerTime
  )
{
  mSetTimerCallCount++;
  UT_ASSERT_EQUAL (Event, (EFI_EVENT)(UINTN)0x3000);
  UT_ASSERT_EQUAL (Type, TimerCancel);
  UT_ASSERT_EQUAL (TriggerTime, 0);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
TestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  mCloseEventCallCount++;
  UT_ASSERT_EQUAL (Event, (EFI_EVENT)(UINTN)0x3000);

  return EFI_SUCCESS;
}

STATIC
VOID
ResetDriverHealthTestState (
  VOID
  )
{
  MemoryAllocationStubLibInit ();
  UefiBootServicesTableInit ();
  gBS->OpenProtocol  = TestOpenProtocol;
  gBS->CreateEvent   = TestCreateEvent;
  gBS->CloseProtocol = TestCloseProtocol;
  gBS->SetTimer      = TestSetTimer;
  gBS->CloseEvent    = TestCloseEvent;

  mInstallDriverBindingStatus                  = EFI_SUCCESS;
  mInstallDriverBindingCallCount               = 0;
  mInstallDriverHealthStatus                   = EFI_SUCCESS;
  mInstallDriverHealthCallCount                = 0;
  mDriverHealthHandle                          = NULL;
  mDriverHealthBinding                         = NULL;
  mDriverHealthControllerProtocolGuid          = NULL;
  mDriverHealthStatus                          = EfiDriverHealthStatusHealthy;
  mSetDriverHealthStatusCallCount              = 0;
  mSetDriverHealthStatusFromEfiStatusCallCount = 0;
  mLastDriverHealthEfiStatus                   = EFI_SUCCESS;
  mOpenProtocolStatus                          = EFI_SUCCESS;
  mOpenProtocolCallCount                       = 0;
  mInitialSnpStatus                            = EFI_SUCCESS;
  mCloseProtocolCallCount                      = 0;
  mSetTimerCallCount                           = 0;
  mCloseEventCallCount                         = 0;
  ZeroMem (&mUsbIo, sizeof (mUsbIo));

  gDriverBinding.DriverBindingHandle = TEST_DRIVER_HANDLE;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
DriverHealthTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetDriverHealthTestState ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
DriverHealthTestCleanup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  MemoryAllocationStubLibInit ();
}

STATIC
RNDIS_PACKET_MSG_DATA *
BuildPacketMessage (
  IN OUT UINT8  *Buffer,
  IN UINTN      BufferSize,
  IN UINT32     DataLength
  )
{
  RNDIS_PACKET_MSG_DATA  *Packet;

  ZeroMem (Buffer, BufferSize);
  Packet                = (RNDIS_PACKET_MSG_DATA *)Buffer;
  Packet->MessageType   = RNDIS_PACKET_MSG;
  Packet->MessageLength = (UINT32)(sizeof (RNDIS_PACKET_MSG_DATA) + DataLength);
  Packet->DataOffset    = sizeof (RNDIS_PACKET_MSG_DATA) - 8;
  Packet->DataLength    = DataLength;

  return Packet;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidatePacketMessageAcceptsValidPayload (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS             Status;
  UINT8                  Buffer[sizeof (RNDIS_PACKET_MSG_DATA) + TEST_PAYLOAD_LENGTH];
  RNDIS_PACKET_MSG_DATA  *Packet;

  //
  // Requirement: RNDIS packet payload range shall fit inside the actual USB
  // transfer before the packet is queued or copied to an SNP caller.
  //
  Packet = BuildPacketMessage (Buffer, sizeof (Buffer), TEST_PAYLOAD_LENGTH);

  Status = RndisValidatePacketMessage (Packet, sizeof (Buffer));

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidatePacketMessageRejectsNullBuffer (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  //
  // Requirement: RNDIS packet validation shall reject missing packet buffers.
  //
  Status = RndisValidatePacketMessage (NULL, sizeof (RNDIS_PACKET_MSG_DATA));

  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidatePacketMessageRejectsShortHeader (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       Buffer[sizeof (RNDIS_PACKET_MSG_DATA)];

  //
  // Requirement: RNDIS packet validation shall reject transfers that cannot
  // contain a complete RNDIS packet header.
  //
  BuildPacketMessage (Buffer, sizeof (Buffer), 0);

  Status = RndisValidatePacketMessage (Buffer, sizeof (RNDIS_PACKET_MSG_DATA) - 1);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidatePacketMessageRejectsWrongMessageType (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS             Status;
  UINT8                  Buffer[sizeof (RNDIS_PACKET_MSG_DATA)];
  RNDIS_PACKET_MSG_DATA  *Packet;

  //
  // Requirement: RNDIS receive shall only accept RNDIS_PACKET_MSG messages.
  //
  Packet              = BuildPacketMessage (Buffer, sizeof (Buffer), 0);
  Packet->MessageType = RNDIS_QUERY_MSG;

  Status = RndisValidatePacketMessage (Buffer, sizeof (Buffer));

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidatePacketMessageRejectsUnexpectedDataOffset (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS             Status;
  UINT8                  Buffer[sizeof (RNDIS_PACKET_MSG_DATA)];
  RNDIS_PACKET_MSG_DATA  *Packet;

  //
  // Requirement: RNDIS packet payload offset shall match the packet format
  // consumed by the SNP receive path.
  //
  Packet             = BuildPacketMessage (Buffer, sizeof (Buffer), 0);
  Packet->DataOffset = sizeof (RNDIS_PACKET_MSG_DATA);

  Status = RndisValidatePacketMessage (Buffer, sizeof (Buffer));

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidatePacketMessageRejectsShortMessageLength (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS             Status;
  UINT8                  Buffer[sizeof (RNDIS_PACKET_MSG_DATA)];
  RNDIS_PACKET_MSG_DATA  *Packet;

  //
  // Requirement: RNDIS message length shall include the payload start offset.
  //
  Packet                = BuildPacketMessage (Buffer, sizeof (Buffer), 0);
  Packet->MessageLength = sizeof (RNDIS_PACKET_MSG_DATA) - 1;

  Status = RndisValidatePacketMessage (Buffer, sizeof (Buffer));

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidatePacketMessageRejectsTruncatedTransfer (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS             Status;
  UINT8                  Buffer[sizeof (RNDIS_PACKET_MSG_DATA) + TEST_PAYLOAD_LENGTH];
  RNDIS_PACKET_MSG_DATA  *Packet;

  //
  // Requirement: RNDIS message length shall not exceed the actual USB transfer
  // length returned by the device.
  //
  Packet = BuildPacketMessage (Buffer, sizeof (Buffer), TEST_PAYLOAD_LENGTH);

  Status = RndisValidatePacketMessage (Packet, sizeof (Buffer) - 1);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestValidatePacketMessageRejectsOversizedDataLength (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS             Status;
  UINT8                  Buffer[sizeof (RNDIS_PACKET_MSG_DATA) + TEST_PAYLOAD_LENGTH];
  RNDIS_PACKET_MSG_DATA  *Packet;

  //
  // Requirement: RNDIS payload length shall not extend beyond the packet
  // message length, even when the caller's SNP buffer is large enough.
  //
  Packet             = BuildPacketMessage (Buffer, sizeof (Buffer), TEST_PAYLOAD_LENGTH);
  Packet->DataLength = TEST_PAYLOAD_LENGTH + 1;

  Status = RndisValidatePacketMessage (Packet, sizeof (Buffer));

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointInstallsDriverHealth (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = UsbRndisEntryPoint (TEST_DRIVER_HANDLE, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (mInstallDriverBindingCallCount, 1);
  UT_ASSERT_EQUAL (mInstallDriverHealthCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthHandle, TEST_DRIVER_HANDLE);
  UT_ASSERT_EQUAL (mDriverHealthBinding, &gDriverBinding);
  UT_ASSERT_TRUE (
    CompareGuid (
      mDriverHealthControllerProtocolGuid,
      &gEfiUsbIoProtocolGuid
      )
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointSkipsHealthWhenDriverBindingFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallDriverBindingStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    UsbRndisEntryPoint (TEST_DRIVER_HANDLE, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mInstallDriverBindingCallCount, 1);
  UT_ASSERT_EQUAL (mInstallDriverHealthCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointPropagatesDriverHealthInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallDriverHealthStatus = EFI_ACCESS_DENIED;

  UT_ASSERT_STATUS_EQUAL (
    UsbRndisEntryPoint (TEST_DRIVER_HANDLE, NULL),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mInstallDriverBindingCallCount, 1);
  UT_ASSERT_EQUAL (mInstallDriverHealthCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDriverStartMarksHealthFailedOnInitializationFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInitialSnpStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    UsbRndisDriverStart (&gDriverBinding, TEST_CONTROLLER, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mOpenProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mCloseProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mSetTimerCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusCallCount, 0);
  UT_ASSERT_EQUAL (mSetDriverHealthStatusFromEfiStatusCallCount, 1);
  UT_ASSERT_EQUAL (mLastDriverHealthEfiStatus, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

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
  UNIT_TEST_SUITE_HANDLE      DriverHealthSuite;

  Framework         = NULL;
  Suite             = NULL;
  DriverHealthSuite = NULL;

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
             "UsbRndisDxe RNDIS Packet Validation",
             "UsbRndisDxe.RndisPacket",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  Status = CreateUnitTestSuite (
             &DriverHealthSuite,
             Framework,
             "UsbRndisDxe Driver Health",
             "UsbRndisDxe.DriverHealth",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (
    Suite,
    "Accept valid packet payload ranges",
    "ValidatePacketMessageAcceptsValidPayload",
    TestValidatePacketMessageAcceptsValidPayload,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject NULL packet buffers",
    "ValidatePacketMessageRejectsNullBuffer",
    TestValidatePacketMessageRejectsNullBuffer,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject transfers shorter than the packet header",
    "ValidatePacketMessageRejectsShortHeader",
    TestValidatePacketMessageRejectsShortHeader,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject non-packet RNDIS message types",
    "ValidatePacketMessageRejectsWrongMessageType",
    TestValidatePacketMessageRejectsWrongMessageType,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject unexpected packet data offsets",
    "ValidatePacketMessageRejectsUnexpectedDataOffset",
    TestValidatePacketMessageRejectsUnexpectedDataOffset,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject message lengths shorter than the payload offset",
    "ValidatePacketMessageRejectsShortMessageLength",
    TestValidatePacketMessageRejectsShortMessageLength,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject packet messages truncated by the transfer length",
    "ValidatePacketMessageRejectsTruncatedTransfer",
    TestValidatePacketMessageRejectsTruncatedTransfer,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject payload lengths beyond the packet message",
    "ValidatePacketMessageRejectsOversizedDataLength",
    TestValidatePacketMessageRejectsOversizedDataLength,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    DriverHealthSuite,
    "EntryPoint installs Driver Health protocol",
    "EntryPointInstallsDriverHealth",
    TestEntryPointInstallsDriverHealth,
    DriverHealthTestSetup,
    DriverHealthTestCleanup,
    NULL
    );
  AddTestCase (
    DriverHealthSuite,
    "EntryPoint skips Driver Health when binding install fails",
    "EntryPointSkipsHealthOnBindingFailure",
    TestEntryPointSkipsHealthWhenDriverBindingFails,
    DriverHealthTestSetup,
    DriverHealthTestCleanup,
    NULL
    );
  AddTestCase (
    DriverHealthSuite,
    "EntryPoint propagates Driver Health install failure",
    "EntryPointDriverHealthFailure",
    TestEntryPointPropagatesDriverHealthInstallFailure,
    DriverHealthTestSetup,
    DriverHealthTestCleanup,
    NULL
    );
  AddTestCase (
    DriverHealthSuite,
    "DriverStart reports failed health on init failure",
    "DriverStartInitializationFailureHealth",
    TestDriverStartMarksHealthFailedOnInitializationFailure,
    DriverHealthTestSetup,
    DriverHealthTestCleanup,
    NULL
    );

  Status = RunAllTestSuites (Framework);

Exit:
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
