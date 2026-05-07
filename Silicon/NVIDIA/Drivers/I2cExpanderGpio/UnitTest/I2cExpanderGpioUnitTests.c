/** @file

  Host-based unit tests for I2cExpanderGpio.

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
#include <Protocol/EmbeddedGpio.h>
#include <Protocol/I2cIo.h>

#define UNIT_TEST_NAME     "I2cExpanderGpio Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define MAX_QUEUE_CALLS           16
#define MAX_READY_LOCATE_RESULTS  4

typedef struct {
  UINTN         OperationCount;
  BOOLEAN       IsRead;
  UINT8         Address;
  UINT8         Data;
  EFI_STATUS    Status;
} I2C_QUEUE_CALL;

STATIC EFI_I2C_IO_PROTOCOL  mI2cIoProtocols[3];
STATIC EFI_I2C_IO_PROTOCOL  *mStaticI2cIoArray[3];
STATIC GPIO_CONTROLLER      mStaticGpioControllers[3];
STATIC I2C_QUEUE_CALL       mQueueCalls[MAX_QUEUE_CALLS];
STATIC EFI_STATUS           mQueueStatuses[MAX_QUEUE_CALLS];
STATIC UINT8                mQueueReadValues[MAX_QUEUE_CALLS];
STATIC UINTN                mQueueStatusCount;
STATIC UINTN                mQueueReadValueCount;
STATIC UINTN                mQueueCallCount;
STATIC EFI_STATUS           mDefaultQueueStatus;

STATIC EFI_STATUS        mTcaMatchStatus;
STATIC EFI_STATUS        mPcaMatchStatus;
STATIC UINT32            mTcaNodeCount;
STATIC UINT32            mPcaNodeCount;
STATIC UINTN             mGetMatchingCallCount;
STATIC BOOLEAN           mCreateNotifyShouldFail;
STATIC UINTN             mCreateNotifyCallCount;
STATIC EFI_EVENT         mNotifyEvent;
STATIC VOID              *mNotifyRegistration;
STATIC EFI_EVENT_NOTIFY  mRegisteredNotify;
STATIC VOID              *mRegisteredContext;
STATIC BOOLEAN           mFreeDynamicI2cData;

STATIC EFI_I2C_IO_PROTOCOL  *mReadyLocateProtocols[MAX_READY_LOCATE_RESULTS];
STATIC UINTN                mReadyLocateProtocolCount;
STATIC UINTN                mReadyLocateProtocolIndex;
STATIC EFI_STATUS           mReadyLocateTerminalStatus;
STATIC UINTN                mReadyLocateCallCount;
STATIC UINTN                mCloseEventCallCount;
STATIC EFI_EVENT            mClosedEvent;

STATIC EFI_GUID  mUnsupportedI2cDeviceGuid = {
  0x55df75ec, 0x52e4, 0x42d8, { 0x86, 0x53, 0x6d, 0x21, 0xf3, 0xce, 0xd2, 0xf1 }
};

#undef STATIC
#define STATIC
#include "../I2cExpanderGpio.c"
#undef STATIC
#define STATIC  static

EFI_EVENT
EFIAPI
EfiCreateProtocolNotifyEvent (
  IN  EFI_GUID          *ProtocolGuid,
  IN  EFI_TPL           NotifyTpl,
  IN  EFI_EVENT_NOTIFY  NotifyFunction,
  IN  VOID              *NotifyContext OPTIONAL,
  OUT VOID              **Registration
  )
{
  mCreateNotifyCallCount++;
  assert_true (CompareGuid (ProtocolGuid, &gEfiI2cIoProtocolGuid));
  assert_int_equal (NotifyTpl, TPL_CALLBACK);
  assert_ptr_equal (NotifyFunction, I2cIoProtocolReady);
  assert_null (NotifyContext);
  assert_non_null (Registration);

  if (mCreateNotifyShouldFail) {
    return NULL;
  }

  mRegisteredNotify  = NotifyFunction;
  mRegisteredContext = NotifyContext;
  *Registration      = mNotifyRegistration;

  return mNotifyEvent;
}

EFI_STATUS
EFIAPI
GetMatchingEnabledDeviceTreeNodes (
  IN CONST CHAR8  *CompatibleString,
  OUT UINT32      *NodeHandleArray OPTIONAL,
  IN OUT UINT32   *NumberOfNodes
  )
{
  EFI_STATUS  Status;
  UINT32      NodeCount;

  mGetMatchingCallCount++;
  assert_non_null (CompatibleString);
  assert_null (NodeHandleArray);
  assert_non_null (NumberOfNodes);

  if (AsciiStrCmp (CompatibleString, "ti,tca9539") == 0) {
    Status    = mTcaMatchStatus;
    NodeCount = mTcaNodeCount;
  } else {
    assert_string_equal (CompatibleString, "nxp,pca9535");
    Status    = mPcaMatchStatus;
    NodeCount = mPcaNodeCount;
  }

  *NumberOfNodes = NodeCount;
  return Status;
}

STATIC
VOID
FreeDynamicI2cExpanderData (
  VOID
  )
{
  if (!mFreeDynamicI2cData) {
    return;
  }

  if (mI2cExpanderData.I2cIoArray != NULL) {
    FreePool (mI2cExpanderData.I2cIoArray);
  }

  if (mI2cExpanderData.PlatformGpioController.GpioController != NULL) {
    FreePool (mI2cExpanderData.PlatformGpioController.GpioController);
  }

  mFreeDynamicI2cData = FALSE;
}

STATIC
VOID
ResetQueueState (
  VOID
  )
{
  ZeroMem (mQueueCalls, sizeof (mQueueCalls));
  ZeroMem (mQueueStatuses, sizeof (mQueueStatuses));
  ZeroMem (mQueueReadValues, sizeof (mQueueReadValues));

  mQueueStatusCount    = 0;
  mQueueReadValueCount = 0;
  mQueueCallCount      = 0;
  mDefaultQueueStatus  = EFI_SUCCESS;
}

STATIC
VOID
SetQueueStatus (
  IN UINTN       CallIndex,
  IN EFI_STATUS  Status
  )
{
  assert_true (CallIndex < MAX_QUEUE_CALLS);
  while (mQueueStatusCount <= CallIndex) {
    mQueueStatuses[mQueueStatusCount] = EFI_SUCCESS;
    mQueueStatusCount++;
  }

  mQueueStatuses[CallIndex] = Status;
}

STATIC
VOID
SetQueueReadValue (
  IN UINTN  CallIndex,
  IN UINT8  Value
  )
{
  assert_true (CallIndex < MAX_QUEUE_CALLS);
  while (mQueueReadValueCount <= CallIndex) {
    mQueueReadValues[mQueueReadValueCount] = 0;
    mQueueReadValueCount++;
  }

  mQueueReadValues[CallIndex] = Value;
}

STATIC
EFI_STATUS
EFIAPI
MockQueueRequest (
  IN CONST EFI_I2C_IO_PROTOCOL  *This,
  IN UINTN                      SlaveAddressIndex,
  IN EFI_EVENT                  Event OPTIONAL,
  IN EFI_I2C_REQUEST_PACKET     *RequestPacket,
  OUT EFI_STATUS                *I2cStatus OPTIONAL
  )
{
  EFI_I2C_OPERATION  *Operation;
  EFI_STATUS         Status;
  UINTN              CallIndex;
  UINT8              *Buffer;

  CallIndex = mQueueCallCount++;
  assert_true (CallIndex < MAX_QUEUE_CALLS);
  assert_non_null (This);
  assert_int_equal (SlaveAddressIndex, 0);
  assert_null (Event);
  assert_non_null (RequestPacket);
  assert_null (I2cStatus);

  Status = (CallIndex < mQueueStatusCount) ? mQueueStatuses[CallIndex] : mDefaultQueueStatus;

  mQueueCalls[CallIndex].OperationCount = RequestPacket->OperationCount;
  mQueueCalls[CallIndex].Status         = Status;

  if (RequestPacket->OperationCount == 2) {
    Operation = &RequestPacket->Operation[0];
    assert_int_equal (Operation->LengthInBytes, sizeof (UINT8));
    assert_int_equal (Operation->Flags, 0);

    Buffer                         = (UINT8 *)Operation->Buffer;
    mQueueCalls[CallIndex].IsRead  = TRUE;
    mQueueCalls[CallIndex].Address = Buffer[0];

    Operation = &RequestPacket->Operation[1];
    assert_int_equal (Operation->LengthInBytes, sizeof (UINT8));
    assert_int_equal (Operation->Flags, I2C_FLAG_READ);

    if (!EFI_ERROR (Status)) {
      Buffer                      = (UINT8 *)Operation->Buffer;
      Buffer[0]                   = (CallIndex < mQueueReadValueCount) ? mQueueReadValues[CallIndex] : 0;
      mQueueCalls[CallIndex].Data = Buffer[0];
    }
  } else {
    assert_int_equal (RequestPacket->OperationCount, 1);

    Operation = &RequestPacket->Operation[0];
    assert_int_equal (Operation->LengthInBytes, 2);
    assert_int_equal (Operation->Flags, 0);

    Buffer                         = (UINT8 *)Operation->Buffer;
    mQueueCalls[CallIndex].IsRead  = FALSE;
    mQueueCalls[CallIndex].Address = Buffer[0];
    mQueueCalls[CallIndex].Data    = Buffer[1];
  }

  return Status;
}

STATIC
EFI_STATUS
EFIAPI
MockReadyLocateProtocol (
  IN EFI_GUID  *Protocol,
  IN VOID      *Registration OPTIONAL,
  OUT VOID     **Interface
  )
{
  mReadyLocateCallCount++;
  assert_true (CompareGuid (Protocol, &gEfiI2cIoProtocolGuid));
  assert_ptr_equal (Registration, mNotifyRegistration);
  assert_non_null (Interface);

  if (mReadyLocateProtocolIndex >= mReadyLocateProtocolCount) {
    return mReadyLocateTerminalStatus;
  }

  *Interface = mReadyLocateProtocols[mReadyLocateProtocolIndex++];
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockCloseEvent (
  IN EFI_EVENT  Event
  )
{
  mCloseEventCallCount++;
  mClosedEvent = Event;
  return EFI_SUCCESS;
}

STATIC
VOID
ResetExpanderTestState (
  VOID
  )
{
  FreeDynamicI2cExpanderData ();

  ZeroMem (&mI2cExpanderData, sizeof (mI2cExpanderData));
  ZeroMem (mI2cIoProtocols, sizeof (mI2cIoProtocols));
  ZeroMem (mStaticI2cIoArray, sizeof (mStaticI2cIoArray));
  ZeroMem (mStaticGpioControllers, sizeof (mStaticGpioControllers));
  ZeroMem (mReadyLocateProtocols, sizeof (mReadyLocateProtocols));

  ResetQueueState ();

  mTcaMatchStatus            = EFI_NOT_FOUND;
  mPcaMatchStatus            = EFI_NOT_FOUND;
  mTcaNodeCount              = 0;
  mPcaNodeCount              = 0;
  mGetMatchingCallCount      = 0;
  mCreateNotifyShouldFail    = FALSE;
  mCreateNotifyCallCount     = 0;
  mNotifyEvent               = (EFI_EVENT)(UINTN)0xE1E1;
  mNotifyRegistration        = (VOID *)(UINTN)0x5151;
  mRegisteredNotify          = NULL;
  mRegisteredContext         = NULL;
  mReadyLocateProtocolCount  = 0;
  mReadyLocateProtocolIndex  = 0;
  mReadyLocateTerminalStatus = EFI_NOT_FOUND;
  mReadyLocateCallCount      = 0;
  mCloseEventCallCount       = 0;
  mClosedEvent               = NULL;
}

STATIC
VOID
UseSingleController (
  IN UINT32  DeviceIndex
  )
{
  mI2cIoProtocols[0].QueueRequest = MockQueueRequest;
  mI2cIoProtocols[0].DeviceGuid   = &gNVIDIAI2cTca9539;
  mI2cIoProtocols[0].DeviceIndex  = DeviceIndex;
  mStaticI2cIoArray[0]            = &mI2cIoProtocols[0];

  mI2cExpanderData.NumberOfControllers                   = 1;
  mI2cExpanderData.I2cIoArray                            = mStaticI2cIoArray;
  mI2cExpanderData.PlatformGpioController.GpioController = mStaticGpioControllers;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
I2cExpanderUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetExpanderTestState ();
  UefiBootServicesTableInit ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
I2cExpanderUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  ResetExpanderTestState ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetGpioControllerValidation (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_I2C_IO_PROTOCOL  *I2cIo;

  UseSingleController (3);

  UT_ASSERT_STATUS_EQUAL (GetGpioController (GPIO (3, 0), NULL), EFI_INVALID_PARAMETER);
  UT_ASSERT_NOT_EFI_ERROR (GetGpioController (GPIO (3, 15), &I2cIo));
  UT_ASSERT_EQUAL (I2cIo, &mI2cIoProtocols[0]);
  UT_ASSERT_STATUS_EQUAL (GetGpioController (GPIO (4, 0), &I2cIo), EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetGpioStateValidationAndRead (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Value;

  UseSingleController (3);

  Value = 0;
  UT_ASSERT_STATUS_EQUAL (GetGpioState (NULL, GPIO (3, 13), &Value), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (3, 13), NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (4, 0), &Value), EFI_NOT_FOUND);
  UT_ASSERT_STATUS_EQUAL (GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (3, 16), &Value), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mQueueCallCount, 0);

  SetQueueReadValue (0, 0x20);
  UT_ASSERT_NOT_EFI_ERROR (
    GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (3, 13), &Value)
    );
  UT_ASSERT_EQUAL (Value, 1);
  UT_ASSERT_EQUAL (mQueueCallCount, 1);
  UT_ASSERT_TRUE (mQueueCalls[0].IsRead);
  UT_ASSERT_EQUAL (mQueueCalls[0].Address, TCA9539_INPUT_BASE + 1);

  ResetQueueState ();
  SetQueueStatus (0, EFI_TIMEOUT);
  UT_ASSERT_STATUS_EQUAL (
    GetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (3, 1), &Value),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetGpioStateInputAndOutputs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UseSingleController (5);

  SetQueueReadValue (0, 0x00);
  SetQueueReadValue (1, 0xAA);
  UT_ASSERT_NOT_EFI_ERROR (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (5, 2), GPIO_MODE_INPUT)
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 3);
  UT_ASSERT_EQUAL (mQueueCalls[0].Address, TCA9539_CONFIG_BASE);
  UT_ASSERT_EQUAL (mQueueCalls[1].Address, TCA9539_OUTPUT_BASE);
  UT_ASSERT_EQUAL (mQueueCalls[2].Address, TCA9539_CONFIG_BASE);
  UT_ASSERT_EQUAL (mQueueCalls[2].Data, BIT2);

  ResetQueueState ();
  SetQueueReadValue (0, 0xFF);
  SetQueueReadValue (1, 0x00);
  UT_ASSERT_NOT_EFI_ERROR (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (5, 9), GPIO_MODE_OUTPUT_1)
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 4);
  UT_ASSERT_EQUAL (mQueueCalls[0].Address, TCA9539_CONFIG_BASE + 1);
  UT_ASSERT_EQUAL (mQueueCalls[1].Address, TCA9539_OUTPUT_BASE + 1);
  UT_ASSERT_EQUAL (mQueueCalls[2].Address, TCA9539_CONFIG_BASE + 1);
  UT_ASSERT_EQUAL (mQueueCalls[2].Data, 0xFD);
  UT_ASSERT_EQUAL (mQueueCalls[3].Address, TCA9539_OUTPUT_BASE + 1);
  UT_ASSERT_EQUAL (mQueueCalls[3].Data, BIT1);

  ResetQueueState ();
  SetQueueReadValue (0, 0xFF);
  SetQueueReadValue (1, 0xFF);
  UT_ASSERT_NOT_EFI_ERROR (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (5, 11), GPIO_MODE_OUTPUT_0)
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 4);
  UT_ASSERT_EQUAL (mQueueCalls[2].Data, (UINT8)(0xFF & ~BIT3));
  UT_ASSERT_EQUAL (mQueueCalls[3].Data, (UINT8)(0xFF & ~BIT3));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetGpioStateValidationAndFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UseSingleController (5);

  UT_ASSERT_STATUS_EQUAL (SetGpioState (NULL, GPIO (5, 0), GPIO_MODE_INPUT), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (6, 0), GPIO_MODE_INPUT),
    EFI_NOT_FOUND
    );
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (5, 16), GPIO_MODE_INPUT),
    EFI_NOT_FOUND
    );

  ResetQueueState ();
  SetQueueReadValue (0, 0xFF);
  SetQueueReadValue (1, 0xFF);
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (5, 0), GPIO_MODE_SPECIAL_FUNCTION_2),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 2);

  ResetQueueState ();
  SetQueueStatus (0, EFI_TIMEOUT);
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (5, 0), GPIO_MODE_INPUT),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 1);

  ResetQueueState ();
  SetQueueStatus (1, EFI_TIMEOUT);
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (5, 0), GPIO_MODE_INPUT),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 2);

  ResetQueueState ();
  SetQueueStatus (2, EFI_TIMEOUT);
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (5, 0), GPIO_MODE_INPUT),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 3);

  ResetQueueState ();
  SetQueueStatus (3, EFI_TIMEOUT);
  UT_ASSERT_STATUS_EQUAL (
    SetGpioState ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (5, 0), GPIO_MODE_OUTPUT_1),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 4);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetGpioModeReadsConfigAndOutput (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EMBEDDED_GPIO_MODE  Mode;

  UseSingleController (2);

  SetQueueReadValue (0, BIT7);
  SetQueueReadValue (1, 0);
  UT_ASSERT_NOT_EFI_ERROR (GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (2, 7), &Mode));
  UT_ASSERT_EQUAL (Mode, GPIO_MODE_INPUT);
  UT_ASSERT_EQUAL (mQueueCalls[0].Address, TCA9539_CONFIG_BASE);
  UT_ASSERT_EQUAL (mQueueCalls[1].Address, TCA9539_OUTPUT_BASE);

  ResetQueueState ();
  SetQueueReadValue (0, 0);
  SetQueueReadValue (1, BIT4);
  UT_ASSERT_NOT_EFI_ERROR (GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (2, 12), &Mode));
  UT_ASSERT_EQUAL (Mode, GPIO_MODE_OUTPUT_1);
  UT_ASSERT_EQUAL (mQueueCalls[0].Address, TCA9539_CONFIG_BASE + 1);
  UT_ASSERT_EQUAL (mQueueCalls[1].Address, TCA9539_OUTPUT_BASE + 1);

  ResetQueueState ();
  SetQueueReadValue (0, 0);
  SetQueueReadValue (1, 0);
  UT_ASSERT_NOT_EFI_ERROR (GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (2, 12), &Mode));
  UT_ASSERT_EQUAL (Mode, GPIO_MODE_OUTPUT_0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetGpioModeValidationAndFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EMBEDDED_GPIO_MODE  Mode;

  UseSingleController (2);

  UT_ASSERT_STATUS_EQUAL (GetGpioMode (NULL, GPIO (2, 0), &Mode), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (2, 0), NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (3, 0), &Mode), EFI_NOT_FOUND);
  UT_ASSERT_STATUS_EQUAL (GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (2, 16), &Mode), EFI_NOT_FOUND);

  ResetQueueState ();
  SetQueueStatus (0, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (2, 0), &Mode),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 1);

  ResetQueueState ();
  SetQueueStatus (1, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    GetGpioMode ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (2, 0), &Mode),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetPullUnsupported (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (
    SetGpioPull ((EMBEDDED_GPIO *)&mGpioEmbeddedProtocol, GPIO (1, 1), GPIO_PULL_UP),
    EFI_UNSUPPORTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInstallI2cExpanderProtocolsInstallsBothInterfaces (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  VOID  *InstalledGpio;
  VOID  *InstalledPlatform;

  InstalledGpio     = NULL;
  InstalledPlatform = NULL;
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAI2cExpanderGpioProtocolGuid,
    &InstalledGpio,
    &gNVIDIAI2cExpanderPlatformGpioProtocolGuid,
    &InstalledPlatform,
    NULL
    );

  InstallI2cExpanderProtocols ();
  UT_ASSERT_EQUAL (InstalledGpio, &mGpioEmbeddedProtocol);
  UT_ASSERT_EQUAL (InstalledPlatform, &mI2cExpanderData.PlatformGpioController);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestI2cIoProtocolReadyInstallsAfterMatchingDevice (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  VOID  *InstalledGpio;
  VOID  *InstalledPlatform;

  mI2cIoProtocols[0].DeviceGuid  = &gNVIDIAI2cTca9539;
  mI2cIoProtocols[0].DeviceIndex = 9;
  mReadyLocateProtocols[0]       = &mI2cIoProtocols[0];
  mReadyLocateProtocolCount      = 1;

  mI2cExpanderData.NumberOfControllers                   = 1;
  mI2cExpanderData.I2cIoSearchToken                      = mNotifyRegistration;
  mI2cExpanderData.I2cIoArray                            = mStaticI2cIoArray;
  mI2cExpanderData.PlatformGpioController.GpioController = mStaticGpioControllers;

  gBS->LocateProtocol = MockReadyLocateProtocol;
  gBS->CloseEvent     = MockCloseEvent;

  InstalledGpio     = NULL;
  InstalledPlatform = NULL;
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAI2cExpanderGpioProtocolGuid,
    &InstalledGpio,
    &gNVIDIAI2cExpanderPlatformGpioProtocolGuid,
    &InstalledPlatform,
    NULL
    );

  I2cIoProtocolReady (mNotifyEvent, NULL);

  UT_ASSERT_EQUAL (mReadyLocateCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mClosedEvent, mNotifyEvent);
  UT_ASSERT_EQUAL (mI2cExpanderData.PlatformGpioController.GpioControllerCount, 1);
  UT_ASSERT_EQUAL (mI2cExpanderData.PlatformGpioController.GpioController[0].GpioIndex, GPIO (9, 0));
  UT_ASSERT_EQUAL (mI2cExpanderData.PlatformGpioController.GpioController[0].RegisterBase, 0);
  UT_ASSERT_EQUAL (mI2cExpanderData.PlatformGpioController.GpioController[0].InternalGpioCount, GPIO_PER_CONTROLLER);
  UT_ASSERT_EQUAL (mI2cExpanderData.I2cIoArray[0], &mI2cIoProtocols[0]);
  UT_ASSERT_EQUAL (InstalledGpio, &mGpioEmbeddedProtocol);
  UT_ASSERT_EQUAL (InstalledPlatform, &mI2cExpanderData.PlatformGpioController);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestI2cIoProtocolReadyIgnoresUnsupportedDevice (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mI2cIoProtocols[0].DeviceGuid  = &mUnsupportedI2cDeviceGuid;
  mI2cIoProtocols[0].DeviceIndex = 4;
  mReadyLocateProtocols[0]       = &mI2cIoProtocols[0];
  mReadyLocateProtocolCount      = 1;

  mI2cExpanderData.NumberOfControllers                   = 1;
  mI2cExpanderData.I2cIoSearchToken                      = mNotifyRegistration;
  mI2cExpanderData.I2cIoArray                            = mStaticI2cIoArray;
  mI2cExpanderData.PlatformGpioController.GpioController = mStaticGpioControllers;

  gBS->LocateProtocol = MockReadyLocateProtocol;
  gBS->CloseEvent     = MockCloseEvent;

  I2cIoProtocolReady (mNotifyEvent, NULL);

  UT_ASSERT_EQUAL (mReadyLocateCallCount, 2);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 0);
  UT_ASSERT_EQUAL (mI2cExpanderData.PlatformGpioController.GpioControllerCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeNoControllersInstallsEmptyProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  VOID        *InstalledGpio;
  VOID        *InstalledPlatform;

  InstalledGpio     = NULL;
  InstalledPlatform = NULL;
  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAI2cExpanderGpioProtocolGuid,
    &InstalledGpio,
    &gNVIDIAI2cExpanderPlatformGpioProtocolGuid,
    &InstalledPlatform,
    NULL
    );

  Status = InitializeI2cExpanderGpio (NULL, NULL);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 2);
  UT_ASSERT_EQUAL (mCreateNotifyCallCount, 0);
  UT_ASSERT_EQUAL (mI2cExpanderData.NumberOfControllers, 0);
  UT_ASSERT_EQUAL (InstalledGpio, &mGpioEmbeddedProtocol);
  UT_ASSERT_EQUAL (InstalledPlatform, &mI2cExpanderData.PlatformGpioController);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeAllocatesAndRegistersNotifyForControllers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mTcaMatchStatus = EFI_BUFFER_TOO_SMALL;
  mTcaNodeCount   = 2;
  mPcaMatchStatus = EFI_BUFFER_TOO_SMALL;
  mPcaNodeCount   = 1;

  Status = InitializeI2cExpanderGpio (NULL, NULL);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 2);
  UT_ASSERT_EQUAL (mCreateNotifyCallCount, 1);
  UT_ASSERT_EQUAL (mI2cExpanderData.NumberOfControllers, 3);
  UT_ASSERT_NOT_EQUAL (mI2cExpanderData.PlatformGpioController.GpioController, NULL);
  UT_ASSERT_NOT_EQUAL (mI2cExpanderData.I2cIoArray, NULL);
  UT_ASSERT_EQUAL (mI2cExpanderData.I2cIoSearchToken, mNotifyRegistration);
  UT_ASSERT_EQUAL (mRegisteredNotify, I2cIoProtocolReady);
  UT_ASSERT_EQUAL (mRegisteredContext, NULL);

  mFreeDynamicI2cData = TRUE;
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsDeviceTreeErrors (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mTcaMatchStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (InitializeI2cExpanderGpio (NULL, NULL), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 1);
  UT_ASSERT_EQUAL (mCreateNotifyCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeReturnsNotifyAllocationFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mTcaMatchStatus         = EFI_BUFFER_TOO_SMALL;
  mTcaNodeCount           = 1;
  mCreateNotifyShouldFail = TRUE;

  UT_ASSERT_STATUS_EQUAL (InitializeI2cExpanderGpio (NULL, NULL), EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mGetMatchingCallCount, 2);
  UT_ASSERT_EQUAL (mCreateNotifyCallCount, 1);

  ZeroMem (&mI2cExpanderData, sizeof (mI2cExpanderData));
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
             "I2C Expander GPIO",
             "I2cExpanderGpio",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Validate GPIO controller lookup",
    "ControllerLookup",
    TestGetGpioControllerValidation,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Read GPIO state from input registers",
    "GetState",
    TestGetGpioStateValidationAndRead,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Set input and output GPIO states",
    "SetStateSuccess",
    TestSetGpioStateInputAndOutputs,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return Set GPIO validation and I2C failures",
    "SetStateFailures",
    TestSetGpioStateValidationAndFailures,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Read GPIO mode from config and output registers",
    "GetMode",
    TestGetGpioModeReadsConfigAndOutput,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return GetMode validation and I2C failures",
    "GetModeFailures",
    TestGetGpioModeValidationAndFailures,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return unsupported for pull configuration",
    "SetPull",
    TestSetPullUnsupported,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install I2C expander GPIO protocols",
    "InstallProtocols",
    TestInstallI2cExpanderProtocolsInstallsBothInterfaces,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install protocols after matching I2C device notification",
    "I2cIoReadyInstall",
    TestI2cIoProtocolReadyInstallsAfterMatchingDevice,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Ignore unsupported I2C device notifications",
    "I2cIoReadyIgnore",
    TestI2cIoProtocolReadyIgnoresUnsupportedDevice,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install empty protocols when no expanders exist",
    "InitializeEmpty",
    TestInitializeNoControllersInstallsEmptyProtocols,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Register notify event for discovered expanders",
    "InitializeNotify",
    TestInitializeAllocatesAndRegistersNotifyForControllers,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return device-tree helper errors",
    "InitializeDeviceTreeError",
    TestInitializeReturnsDeviceTreeErrors,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return notify event allocation failure",
    "InitializeNotifyFailure",
    TestInitializeReturnsNotifyAllocationFailure,
    I2cExpanderUnitTestSetup,
    I2cExpanderUnitTestTeardown,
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
