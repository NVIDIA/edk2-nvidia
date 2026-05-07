/** @file

  Host-based unit tests for RegulatorDxe.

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

#include "../RegulatorDxePrivate.h"

#define UNIT_TEST_NAME     "RegulatorDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_IMAGE_HANDLE       ((EFI_HANDLE)0xDEAD0001)
#define TEST_EVENT_HANDLE       ((EFI_EVENT)0xDEAD0002)
#define TEST_GPIO_EVENT_HANDLE  ((EFI_EVENT)0xDEAD0003)
#define TEST_I2C_EVENT_HANDLE   ((EFI_EVENT)0xDEAD0004)
#define TEST_DTB_BASE           ((VOID *)0xDEAD1000)
#define TEST_FIXED_NODE         0x10
#define TEST_PMIC_NODE          0x20
#define TEST_PMIC_REGS_NODE     0x21
#define TEST_PMIC_SUBNODE       0x22
#define TEST_FIXED_PHANDLE      0x101
#define TEST_PMIC_PHANDLE       0x201
#define TEST_PMIC_NODE_HANDLE   0x301

#define MAX_QUEUE_CALLS      24
#define MAX_LOCATE_RESULTS   4
#define MAX_INSTALL_CALLS    8
#define MAX_NOTIFY_EVENTS    8
#define TEST_MICROVOLT_MIN   1000
#define TEST_MICROVOLT_MAX   2000
#define TEST_MICROVOLT_STEP  100

typedef struct {
  UINTN         OperationCount;
  BOOLEAN       IsRead;
  UINT8         Address;
  UINT8         Data;
  EFI_STATUS    Status;
} UNIT_TEST_QUEUE_CALL;

STATIC REGULATOR_DXE_PRIVATE  mPrivate;
STATIC REGULATOR_LIST_ENTRY   mFixedEntry;
STATIC REGULATOR_LIST_ENTRY   mGpioEntry;
STATIC REGULATOR_LIST_ENTRY   mPmicEntry;
STATIC REGULATOR_LIST_ENTRY   mPlainEntry;
STATIC REGULATOR_LIST_ENTRY   mUnavailableEntry;
STATIC EMBEDDED_GPIO          mGpioProtocol;
STATIC EFI_I2C_IO_PROTOCOL    mPmicI2cIo;
STATIC EFI_I2C_IO_PROTOCOL    mUnsupportedI2cIo;

STATIC PMIC_REGULATOR_SETTING  mPmicSetting = {
  "test-pmic",
  0x10,
  0xFF,
  0,
  TEST_MICROVOLT_MIN,
  TEST_MICROVOLT_MAX,
  TEST_MICROVOLT_STEP,
  0,
  0x20,
  0x30,
  4,
  0x3,
  0x0
};

STATIC EFI_GUID  mUnsupportedI2cGuid = {
  0x1f4c4b99, 0x804d, 0x43a3, { 0x97, 0x5e, 0xb7, 0x98, 0xd7, 0xa4, 0xd1, 0x4d }
};

STATIC UNIT_TEST_QUEUE_CALL  mQueueCalls[MAX_QUEUE_CALLS];
STATIC EFI_STATUS            mQueueStatuses[MAX_QUEUE_CALLS];
STATIC UINT8                 mQueueReadValues[MAX_QUEUE_CALLS];
STATIC UINTN                 mQueueStatusCount;
STATIC UINTN                 mQueueReadValueCount;
STATIC UINTN                 mQueueCallCount;
STATIC EFI_STATUS            mDefaultQueueStatus;

STATIC EFI_STATUS          mGpioSetStatus;
STATIC EFI_STATUS          mGpioGetModeStatus;
STATIC EMBEDDED_GPIO_MODE  mGpioMode;
STATIC EMBEDDED_GPIO_PIN   mLastGpioSetPin;
STATIC EMBEDDED_GPIO_MODE  mLastGpioSetMode;
STATIC EMBEDDED_GPIO_PIN   mLastGpioGetModePin;
STATIC UINTN               mGpioSetCallCount;
STATIC UINTN               mGpioGetModeCallCount;

STATIC EFI_STATUS                 mHandleProtocolStatus;
STATIC EFI_STATUS                 mInstallStatus;
STATIC EFI_STATUS                 mLocateGpioStatus;
STATIC EFI_STATUS                 mLocateI2cTerminalStatus;
STATIC EFI_I2C_IO_PROTOCOL        *mLocateI2cProtocols[MAX_LOCATE_RESULTS];
STATIC UINTN                      mLocateI2cProtocolCount;
STATIC UINTN                      mLocateI2cProtocolIndex;
STATIC UINTN                      mLocateProtocolCallCount;
STATIC UINTN                      mCloseEventCallCount;
STATIC UINTN                      mSignalEventCallCount;
STATIC EFI_EVENT                  mSignaledEvents[MAX_NOTIFY_EVENTS];
STATIC UINTN                      mInstallCallCount;
STATIC EFI_GUID                   *mInstallGuids[MAX_INSTALL_CALLS];
STATIC NVIDIA_REGULATOR_PROTOCOL  *mInstalledRegulatorProtocol;

STATIC BOOLEAN           mProtocolNotifyShouldFail;
STATIC UINTN             mProtocolNotifyFailCall;
STATIC UINTN             mCreateNotifyCallCount;
STATIC EFI_GUID          *mLastNotifyProtocolGuid;
STATIC EFI_EVENT_NOTIFY  mLastNotifyFunction;
STATIC VOID              *mLastNotifyContext;
STATIC VOID              *mLastNotifyRegistration;

STATIC EFI_STATUS  mDtLoadStatus;
STATIC BOOLEAN     mFixedNodePresent;
STATIC BOOLEAN     mFixedAlwaysOn;
STATIC BOOLEAN     mFixedActiveHigh;
STATIC BOOLEAN     mFixedGpioPresent;
STATIC BOOLEAN     mFixedMinPresent;
STATIC UINT32      mFixedGpioProperty[3];
STATIC UINT32      mFixedMinMicrovolts;
STATIC BOOLEAN     mPmicNodePresent;
STATIC BOOLEAN     mPmicRegulatorsSubnodePresent;
STATIC BOOLEAN     mPmicSubnodePresent;
STATIC BOOLEAN     mPmicAlwaysOn;
STATIC BOOLEAN     mPmicMinPresent;
STATIC BOOLEAN     mPmicMaxPresent;
STATIC UINT32      mPmicMinMicrovolts;
STATIC UINT32      mPmicMaxMicrovolts;

#undef STATIC
#define STATIC
#include "../RegulatorDxe.c"
#undef STATIC
#define STATIC  static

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
    mQueueStatuses[mQueueStatusCount++] = EFI_SUCCESS;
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
    mQueueReadValues[mQueueReadValueCount++] = 0;
  }

  mQueueReadValues[CallIndex] = Value;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestQueueRequest (
  IN CONST EFI_I2C_IO_PROTOCOL  *This,
  IN UINTN                      SlaveAddressIndex,
  IN EFI_EVENT                  Event OPTIONAL,
  IN EFI_I2C_REQUEST_PACKET     *RequestPacket,
  OUT EFI_STATUS                *I2cStatus OPTIONAL
  )
{
  EFI_STATUS            Status;
  UINTN                 CallIndex;
  UINTN                 Index;
  UNIT_TEST_QUEUE_CALL  *QueueCall;

  assert_non_null (This);
  assert_int_equal (SlaveAddressIndex, 0);
  assert_null (Event);
  assert_non_null (RequestPacket);
  assert_true (RequestPacket->OperationCount > 0);
  assert_true (RequestPacket->OperationCount <= 2);
  assert_true (mQueueCallCount < MAX_QUEUE_CALLS);

  CallIndex = mQueueCallCount++;
  Status    = (CallIndex < mQueueStatusCount) ?
              mQueueStatuses[CallIndex] :
              mDefaultQueueStatus;

  QueueCall                 = &mQueueCalls[CallIndex];
  QueueCall->OperationCount = RequestPacket->OperationCount;
  QueueCall->Status         = Status;
  QueueCall->Address        = *((UINT8 *)RequestPacket->Operation[0].Buffer);

  for (Index = 0; Index < RequestPacket->OperationCount; Index++) {
    if ((RequestPacket->Operation[Index].Flags & I2C_FLAG_READ) != 0) {
      QueueCall->IsRead = TRUE;
      if (!EFI_ERROR (Status)) {
        *((UINT8 *)RequestPacket->Operation[Index].Buffer) =
          (CallIndex < mQueueReadValueCount) ? mQueueReadValues[CallIndex] : 0;
      }
    }
  }

  if (!QueueCall->IsRead &&
      (RequestPacket->Operation[0].LengthInBytes > 1))
  {
    QueueCall->Data = ((UINT8 *)RequestPacket->Operation[0].Buffer)[1];
  }

  if (I2cStatus != NULL) {
    *I2cStatus = Status;
  }

  return Status;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestGpioSet (
  IN EMBEDDED_GPIO       *This,
  IN EMBEDDED_GPIO_PIN   Gpio,
  IN EMBEDDED_GPIO_MODE  Mode
  )
{
  assert_ptr_equal (This, &mGpioProtocol);

  mGpioSetCallCount++;
  mLastGpioSetPin  = Gpio;
  mLastGpioSetMode = Mode;

  return mGpioSetStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestGpioGetMode (
  IN  EMBEDDED_GPIO       *This,
  IN  EMBEDDED_GPIO_PIN   Gpio,
  OUT EMBEDDED_GPIO_MODE  *Mode
  )
{
  assert_ptr_equal (This, &mGpioProtocol);
  assert_non_null (Mode);

  mGpioGetModeCallCount++;
  mLastGpioGetModePin = Gpio;

  if (!EFI_ERROR (mGpioGetModeStatus)) {
    *Mode = mGpioMode;
  }

  return mGpioGetModeStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  assert_int_equal (Handle, TEST_IMAGE_HANDLE);
  assert_true (CompareGuid (Protocol, &gNVIDIAAllRegulatorsPresentProtocolGuid));

  if (!EFI_ERROR (mHandleProtocolStatus) && (Interface != NULL)) {
    *Interface = (VOID *)0xABCD1234;
  }

  return mHandleProtocolStatus;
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

  assert_non_null (Handle);

  VA_START (Args, Handle);
  while (TRUE) {
    ProtocolGuid = VA_ARG (Args, EFI_GUID *);
    if (ProtocolGuid == NULL) {
      break;
    }

    Interface = VA_ARG (Args, VOID *);
    assert_true (mInstallCallCount < MAX_INSTALL_CALLS);

    mInstallGuids[mInstallCallCount++] = ProtocolGuid;
    if (CompareGuid (ProtocolGuid, &gNVIDIARegulatorProtocolGuid)) {
      mInstalledRegulatorProtocol = (NVIDIA_REGULATOR_PROTOCOL *)Interface;
    }
  }

  VA_END (Args);

  return mInstallStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateProtocol (
  IN  EFI_GUID *Protocol,
  IN  VOID *Registration, OPTIONAL
  OUT VOID      **Interface
  )
{
  mLocateProtocolCallCount++;
  assert_non_null (Protocol);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gEmbeddedGpioProtocolGuid)) {
    if (!EFI_ERROR (mLocateGpioStatus)) {
      *Interface = &mGpioProtocol;
    }

    return mLocateGpioStatus;
  }

  assert_true (CompareGuid (Protocol, &gEfiI2cIoProtocolGuid));

  if (mLocateI2cProtocolIndex < mLocateI2cProtocolCount) {
    *Interface = mLocateI2cProtocols[mLocateI2cProtocolIndex++];
    return EFI_SUCCESS;
  }

  return mLocateI2cTerminalStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  assert_non_null (Event);

  mCloseEventCallCount++;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSignalEvent (
  IN EFI_EVENT  Event
  )
{
  assert_true (mSignalEventCallCount < MAX_NOTIFY_EVENTS);

  mSignaledEvents[mSignalEventCallCount++] = Event;
  return EFI_SUCCESS;
}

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
  mLastNotifyProtocolGuid = ProtocolGuid;
  mLastNotifyFunction     = NotifyFunction;
  mLastNotifyContext      = NotifyContext;

  assert_int_equal (NotifyTpl, TPL_CALLBACK);
  assert_non_null (ProtocolGuid);
  assert_non_null (NotifyFunction);
  assert_non_null (NotifyContext);
  assert_non_null (Registration);

  if (mProtocolNotifyShouldFail ||
      (mProtocolNotifyFailCall == mCreateNotifyCallCount))
  {
    return NULL;
  }

  mLastNotifyRegistration = (VOID *)(UINTN)(0x88880000 + mCreateNotifyCallCount);
  *Registration           = mLastNotifyRegistration;

  if (CompareGuid (ProtocolGuid, &gEmbeddedGpioProtocolGuid)) {
    return TEST_GPIO_EVENT_HANDLE;
  }

  assert_true (CompareGuid (ProtocolGuid, &gEfiI2cIoProtocolGuid));
  return TEST_I2C_EVENT_HANDLE;
}

EFI_STATUS
EFIAPI
DtPlatformLoadDtb (
  OUT VOID   **Dtb,
  OUT UINTN  *DtbSize
  )
{
  assert_non_null (Dtb);
  assert_non_null (DtbSize);

  if (EFI_ERROR (mDtLoadStatus)) {
    return mDtLoadStatus;
  }

  *Dtb     = TEST_DTB_BASE;
  *DtbSize = 0x1000;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNextCompatibleNode (
  IN      CONST CHAR8  **CompatibleInfo,
  IN OUT        INT32  *NodeOffset
  )
{
  assert_non_null (CompatibleInfo);
  assert_non_null (NodeOffset);

  if (mFixedNodePresent && (*NodeOffset < TEST_FIXED_NODE)) {
    assert_string_equal (CompatibleInfo[0], "regulator-fixed");
    *NodeOffset = TEST_FIXED_NODE;
    return EFI_SUCCESS;
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
GetMatchingEnabledDeviceTreeNodes (
  IN CONST CHAR8  *CompatibleString,
  OUT UINT32      *NodeHandleArray OPTIONAL,
  IN OUT UINT32   *NumberOfNodes
  )
{
  assert_non_null (CompatibleString);
  assert_non_null (NumberOfNodes);

  if ((AsciiStrCmp (CompatibleString, "maxim,max77620") != 0) ||
      !mPmicNodePresent)
  {
    *NumberOfNodes = 0;
    return EFI_NOT_FOUND;
  }

  if (NodeHandleArray == NULL) {
    *NumberOfNodes = 1;
    return EFI_BUFFER_TOO_SMALL;
  }

  assert_true (*NumberOfNodes >= 1);
  NodeHandleArray[0] = TEST_PMIC_NODE_HANDLE;
  *NumberOfNodes     = 1;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
GetDeviceTreeNode (
  IN UINT32  Handle,
  OUT VOID   **DeviceTreeBase,
  OUT INT32  *NodeOffset
  )
{
  assert_int_equal (Handle, TEST_PMIC_NODE_HANDLE);
  assert_non_null (DeviceTreeBase);
  assert_non_null (NodeOffset);

  *DeviceTreeBase = TEST_DTB_BASE;
  *NodeOffset     = TEST_PMIC_NODE;

  return EFI_SUCCESS;
}

INT32
EFIAPI
FdtSubnodeOffset (
  IN CONST VOID   *Fdt,
  IN INT32        ParentOffset,
  IN CONST CHAR8  *Name
  )
{
  assert_ptr_equal (Fdt, TEST_DTB_BASE);

  if ((ParentOffset == TEST_PMIC_NODE) &&
      mPmicRegulatorsSubnodePresent &&
      (AsciiStrCmp (Name, "regulators") == 0))
  {
    return TEST_PMIC_REGS_NODE;
  }

  return -1;
}

INT32
EFIAPI
FdtFirstSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       Offset
  )
{
  assert_ptr_equal (Fdt, TEST_DTB_BASE);

  if ((Offset == TEST_PMIC_REGS_NODE) && mPmicSubnodePresent) {
    return TEST_PMIC_SUBNODE;
  }

  return -1;
}

INT32
EFIAPI
FdtNextSubnode (
  IN CONST VOID  *Fdt,
  IN INT32       Offset
  )
{
  assert_ptr_equal (Fdt, TEST_DTB_BASE);
  assert_int_equal (Offset, TEST_PMIC_SUBNODE);

  return -1;
}

CONST VOID *
EFIAPI
FdtGetProp (
  IN CONST VOID   *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN INT32        *Length
  )
{
  assert_ptr_equal (Fdt, TEST_DTB_BASE);
  assert_non_null (Name);

  if (Length != NULL) {
    *Length = -1;
  }

  if (NodeOffset == TEST_FIXED_NODE) {
    if ((AsciiStrCmp (Name, "regulator-always-on") == 0) && mFixedAlwaysOn) {
      return "";
    }

    if ((AsciiStrCmp (Name, "enable-active-high") == 0) && mFixedActiveHigh) {
      return "";
    }

    if ((AsciiStrCmp (Name, "gpio") == 0) && mFixedGpioPresent) {
      if (Length != NULL) {
        *Length = sizeof (mFixedGpioProperty);
      }

      return mFixedGpioProperty;
    }

    if ((AsciiStrCmp (Name, "regulator-min-microvolt") == 0) &&
        mFixedMinPresent)
    {
      if (Length != NULL) {
        *Length = sizeof (mFixedMinMicrovolts);
      }

      return &mFixedMinMicrovolts;
    }

    if (AsciiStrCmp (Name, "regulator-name") == 0) {
      return "fixed-vdd";
    }
  }

  if (NodeOffset == TEST_PMIC_SUBNODE) {
    if ((AsciiStrCmp (Name, "regulator-always-on") == 0) && mPmicAlwaysOn) {
      return "";
    }

    if ((AsciiStrCmp (Name, "regulator-min-microvolt") == 0) &&
        mPmicMinPresent)
    {
      if (Length != NULL) {
        *Length = sizeof (mPmicMinMicrovolts);
      }

      return &mPmicMinMicrovolts;
    }

    if ((AsciiStrCmp (Name, "regulator-max-microvolt") == 0) &&
        mPmicMaxPresent)
    {
      if (Length != NULL) {
        *Length = sizeof (mPmicMaxMicrovolts);
      }

      return &mPmicMaxMicrovolts;
    }

    if (AsciiStrCmp (Name, "regulator-name") == 0) {
      return "pmic-sd0";
    }
  }

  return NULL;
}

CONST CHAR8 *
EFIAPI
FdtGetName (
  IN VOID   *Fdt,
  IN INT32  NodeOffset,
  IN INT32  *Length
  )
{
  assert_ptr_equal (Fdt, TEST_DTB_BASE);

  if (Length != NULL) {
    *Length = 3;
  }

  if (NodeOffset == TEST_PMIC_SUBNODE) {
    return "sd0";
  }

  if (NodeOffset == TEST_PMIC_NODE) {
    return "pmic@0";
  }

  return "unknown";
}

UINT32
EFIAPI
FdtGetPhandle (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  assert_ptr_equal (Fdt, TEST_DTB_BASE);

  if (NodeOffset == TEST_FIXED_NODE) {
    return TEST_FIXED_PHANDLE;
  }

  if (NodeOffset == TEST_PMIC_SUBNODE) {
    return TEST_PMIC_PHANDLE;
  }

  return 0;
}

STATIC
VOID
InitPrivate (
  VOID
  )
{
  ZeroMem (&mPrivate, sizeof (mPrivate));
  mPrivate.Signature                           = REGULATOR_SIGNATURE;
  mPrivate.RegulatorProtocol.GetInfo           = RegulatorGetInfo;
  mPrivate.RegulatorProtocol.GetIdFromName     = RegulatorGetIdFromName;
  mPrivate.RegulatorProtocol.GetRegulators     = RegulatorGetRegulators;
  mPrivate.RegulatorProtocol.NotifyStateChange = RegulatorNotifyStateChange;
  mPrivate.RegulatorProtocol.Enable            = RegulatorEnable;
  mPrivate.RegulatorProtocol.SetVoltage        = RegulatorSetVoltage;
  mPrivate.ImageHandle                         = TEST_IMAGE_HANDLE;
  mPrivate.DeviceTreeBase                      = TEST_DTB_BASE;
  mPrivate.GpioProtocol                        = &mGpioProtocol;
  InitializeListHead (&mPrivate.RegulatorList);
}

STATIC
VOID
InitEntry (
  IN OUT REGULATOR_LIST_ENTRY  *Entry,
  IN     UINT32                RegulatorId,
  IN     CONST CHAR8           *Name
  )
{
  ZeroMem (Entry, sizeof (*Entry));
  Entry->Signature     = REGULATOR_LIST_SIGNATURE;
  Entry->RegulatorId   = RegulatorId;
  Entry->Name          = Name;
  Entry->IsAvailable   = TRUE;
  Entry->MinMicrovolts = TEST_MICROVOLT_MIN;
  Entry->MaxMicrovolts = TEST_MICROVOLT_MAX;
  Entry->MicrovoltStep = TEST_MICROVOLT_STEP;
  InitializeListHead (&Entry->NotifyList);
  InsertTailList (&mPrivate.RegulatorList, &Entry->Link);
  mPrivate.Regulators++;
}

STATIC
VOID
FreeRegulatorList (
  IN OUT REGULATOR_DXE_PRIVATE  *Private
  )
{
  LIST_ENTRY  *Node;

  while (!IsListEmpty (&Private->RegulatorList)) {
    REGULATOR_LIST_ENTRY  *Entry;

    Node = GetFirstNode (&Private->RegulatorList);
    RemoveEntryList (Node);
    Entry = REGULATOR_LIST_FROM_LINK (Node);

    while (!IsListEmpty (&Entry->NotifyList)) {
      LIST_ENTRY  *NotifyNode;

      NotifyNode = GetFirstNode (&Entry->NotifyList);
      RemoveEntryList (NotifyNode);
      FreePool (REGULATOR_NOTIFY_LIST_FROM_LINK (NotifyNode));
    }

    if ((Entry != &mFixedEntry) &&
        (Entry != &mGpioEntry) &&
        (Entry != &mPmicEntry) &&
        (Entry != &mPlainEntry) &&
        (Entry != &mUnavailableEntry))
    {
      FreePool (Entry);
    }
  }

  Private->Regulators = 0;
}

STATIC
VOID
ResetDeviceTreeState (
  VOID
  )
{
  mDtLoadStatus                 = EFI_SUCCESS;
  mFixedNodePresent             = FALSE;
  mFixedAlwaysOn                = FALSE;
  mFixedActiveHigh              = FALSE;
  mFixedGpioPresent             = FALSE;
  mFixedMinPresent              = FALSE;
  mFixedGpioProperty[0]         = SwapBytes32 (0xA);
  mFixedGpioProperty[1]         = SwapBytes32 (0xB);
  mFixedGpioProperty[2]         = 0;
  mFixedMinMicrovolts           = SwapBytes32 (1200);
  mPmicNodePresent              = FALSE;
  mPmicRegulatorsSubnodePresent = FALSE;
  mPmicSubnodePresent           = FALSE;
  mPmicAlwaysOn                 = FALSE;
  mPmicMinPresent               = FALSE;
  mPmicMaxPresent               = FALSE;
  mPmicMinMicrovolts            = SwapBytes32 (500000);
  mPmicMaxMicrovolts            = SwapBytes32 (1200000);
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  InitPrivate ();
  ZeroMem (&mFixedEntry, sizeof (mFixedEntry));
  ZeroMem (&mGpioEntry, sizeof (mGpioEntry));
  ZeroMem (&mPmicEntry, sizeof (mPmicEntry));
  ZeroMem (&mPlainEntry, sizeof (mPlainEntry));
  ZeroMem (&mUnavailableEntry, sizeof (mUnavailableEntry));
  ZeroMem (&mGpioProtocol, sizeof (mGpioProtocol));
  ZeroMem (&mPmicI2cIo, sizeof (mPmicI2cIo));
  ZeroMem (&mUnsupportedI2cIo, sizeof (mUnsupportedI2cIo));
  ZeroMem (mSignaledEvents, sizeof (mSignaledEvents));
  ZeroMem (mInstallGuids, sizeof (mInstallGuids));
  ZeroMem (mLocateI2cProtocols, sizeof (mLocateI2cProtocols));

  ResetQueueState ();
  ResetDeviceTreeState ();

  mGpioSetStatus              = EFI_SUCCESS;
  mGpioGetModeStatus          = EFI_SUCCESS;
  mGpioMode                   = GPIO_MODE_OUTPUT_1;
  mLastGpioSetPin             = 0;
  mLastGpioSetMode            = GPIO_MODE_INPUT;
  mLastGpioGetModePin         = 0;
  mGpioSetCallCount           = 0;
  mGpioGetModeCallCount       = 0;
  mHandleProtocolStatus       = EFI_NOT_FOUND;
  mInstallStatus              = EFI_SUCCESS;
  mLocateGpioStatus           = EFI_SUCCESS;
  mLocateI2cTerminalStatus    = EFI_NOT_FOUND;
  mLocateI2cProtocolCount     = 0;
  mLocateI2cProtocolIndex     = 0;
  mLocateProtocolCallCount    = 0;
  mCloseEventCallCount        = 0;
  mSignalEventCallCount       = 0;
  mInstallCallCount           = 0;
  mInstalledRegulatorProtocol = NULL;
  mProtocolNotifyShouldFail   = FALSE;
  mProtocolNotifyFailCall     = 0;
  mCreateNotifyCallCount      = 0;
  mLastNotifyProtocolGuid     = NULL;
  mLastNotifyFunction         = NULL;
  mLastNotifyContext          = NULL;
  mLastNotifyRegistration     = NULL;

  mGpioProtocol.Set     = UnitTestGpioSet;
  mGpioProtocol.GetMode = UnitTestGpioGetMode;

  mPmicI2cIo.QueueRequest        = UnitTestQueueRequest;
  mPmicI2cIo.DeviceGuid          = &gNVIDIAI2cMaxim77620;
  mUnsupportedI2cIo.QueueRequest = UnitTestQueueRequest;
  mUnsupportedI2cIo.DeviceGuid   = &mUnsupportedI2cGuid;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
RegulatorUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();

  gBS->HandleProtocol                    = UnitTestHandleProtocol;
  gBS->InstallMultipleProtocolInterfaces = UnitTestInstallMultipleProtocolInterfaces;
  gBS->LocateProtocol                    = UnitTestLocateProtocol;
  gBS->CloseEvent                        = UnitTestCloseEvent;
  gBS->SignalEvent                       = UnitTestSignalEvent;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
RegulatorUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (!IsListEmpty (&mPrivate.RegulatorList)) {
    FreeRegulatorList (&mPrivate);
  }

  UefiBootServicesTableDeinit ();
}

STATIC
VOID
AddFixedEntry (
  VOID
  )
{
  InitEntry (&mFixedEntry, 1, "fixed");
  mFixedEntry.MicrovoltStep = 0;
  mFixedEntry.AlwaysEnabled = TRUE;
}

STATIC
VOID
AddGpioEntry (
  VOID
  )
{
  InitEntry (&mGpioEntry, 2, "gpio");
  mGpioEntry.Gpio      = GPIO (3, 7);
  mGpioEntry.ActiveLow = FALSE;
}

STATIC
VOID
AddPmicEntry (
  VOID
  )
{
  InitEntry (&mPmicEntry, 3, "pmic");
  mPmicEntry.PmicSetting   = &mPmicSetting;
  mPmicEntry.I2cDeviceGuid = &gNVIDIAI2cMaxim77620;
  mPmicEntry.I2cIoProtocol = &mPmicI2cIo;
}

STATIC
VOID
AddUnavailableEntry (
  VOID
  )
{
  InitEntry (&mUnavailableEntry, 4, "unavailable");
  mUnavailableEntry.IsAvailable = FALSE;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestProtocolValidationAndLookup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REGULATOR_INFO  Info;
  UINT32          RegulatorId;
  UINTN           BufferSize;
  UINT32          RegulatorIds[2];

  AddFixedEntry ();

  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetInfo (NULL, 1, &Info),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetInfo (&mPrivate.RegulatorProtocol, 1, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetInfo (&mPrivate.RegulatorProtocol, 0xBAD, &Info),
    EFI_NOT_FOUND
    );
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorGetInfo (&mPrivate.RegulatorProtocol, 1, &Info)
    );
  UT_ASSERT_TRUE (Info.AlwaysEnabled);
  UT_ASSERT_TRUE (Info.IsAvailable);
  UT_ASSERT_TRUE (Info.IsEnabled);
  UT_ASSERT_EQUAL (Info.CurrentMicrovolts, TEST_MICROVOLT_MIN);
  assert_string_equal (Info.Name, "fixed");

  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetIdFromName (NULL, "fixed", &RegulatorId),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetIdFromName (&mPrivate.RegulatorProtocol, NULL, &RegulatorId),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetIdFromName (&mPrivate.RegulatorProtocol, "fixed", NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetIdFromName (&mPrivate.RegulatorProtocol, "missing", &RegulatorId),
    EFI_NOT_FOUND
    );
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorGetIdFromName (&mPrivate.RegulatorProtocol, "fixed", &RegulatorId)
    );
  UT_ASSERT_EQUAL (RegulatorId, 1);

  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetRegulators (NULL, &BufferSize, RegulatorIds),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetRegulators (&mPrivate.RegulatorProtocol, NULL, RegulatorIds),
    EFI_INVALID_PARAMETER
    );

  BufferSize = 0;
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetRegulators (&mPrivate.RegulatorProtocol, &BufferSize, NULL),
    EFI_BUFFER_TOO_SMALL
    );
  UT_ASSERT_EQUAL (BufferSize, sizeof (UINT32));

  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetRegulators (&mPrivate.RegulatorProtocol, &BufferSize, NULL),
    EFI_INVALID_PARAMETER
    );

  BufferSize = sizeof (RegulatorIds);
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorGetRegulators (
      &mPrivate.RegulatorProtocol,
      &BufferSize,
      RegulatorIds
      )
    );
  UT_ASSERT_EQUAL (RegulatorIds[0], 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGpioInfoEnableAndNotifications (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REGULATOR_INFO  Info;

  AddGpioEntry ();
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorNotifyStateChange (
      &mPrivate.RegulatorProtocol,
      2,
      TEST_EVENT_HANDLE
      )
    );

  mGpioMode = GPIO_MODE_OUTPUT_1;
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorGetInfo (&mPrivate.RegulatorProtocol, 2, &Info)
    );
  UT_ASSERT_TRUE (Info.IsEnabled);
  UT_ASSERT_EQUAL (Info.CurrentMicrovolts, TEST_MICROVOLT_MIN);
  UT_ASSERT_EQUAL (mGpioGetModeCallCount, 1);
  UT_ASSERT_EQUAL (mLastGpioGetModePin, GPIO (3, 7));

  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 2, FALSE)
    );
  UT_ASSERT_EQUAL (mGpioSetCallCount, 1);
  UT_ASSERT_EQUAL (mLastGpioSetPin, GPIO (3, 7));
  UT_ASSERT_EQUAL (mLastGpioSetMode, GPIO_MODE_OUTPUT_0);
  UT_ASSERT_EQUAL (mSignalEventCallCount, 1);
  UT_ASSERT_EQUAL (mSignaledEvents[0], TEST_EVENT_HANDLE);

  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 2, TRUE)
    );
  UT_ASSERT_EQUAL (mGpioSetCallCount, 2);
  UT_ASSERT_EQUAL (mLastGpioSetMode, GPIO_MODE_OUTPUT_1);
  UT_ASSERT_EQUAL (mSignalEventCallCount, 2);

  mGpioSetStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 2, TRUE),
    EFI_DEVICE_ERROR
    );

  mGpioGetModeStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorGetInfo (&mPrivate.RegulatorProtocol, 2, &Info)
    );
  UT_ASSERT_FALSE (Info.IsAvailable);
  UT_ASSERT_FALSE (mGpioEntry.IsAvailable);
  UT_ASSERT_FALSE (Info.IsEnabled);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPmicInfoEnableAndVoltage (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REGULATOR_INFO  Info;

  AddPmicEntry ();
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorNotifyStateChange (
      &mPrivate.RegulatorProtocol,
      3,
      TEST_EVENT_HANDLE
      )
    );

  SetQueueReadValue (0, 0x30);
  SetQueueReadValue (1, 0x05);
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorGetInfo (&mPrivate.RegulatorProtocol, 3, &Info)
    );
  UT_ASSERT_TRUE (Info.IsEnabled);
  UT_ASSERT_EQUAL (Info.CurrentMicrovolts, 1500);
  UT_ASSERT_EQUAL (mQueueCallCount, 2);
  UT_ASSERT_TRUE (mQueueCalls[0].IsRead);
  UT_ASSERT_EQUAL (mQueueCalls[0].Address, mPmicSetting.ConfigRegister);
  UT_ASSERT_TRUE (mQueueCalls[1].IsRead);
  UT_ASSERT_EQUAL (mQueueCalls[1].Address, mPmicSetting.VoltageRegister);

  ResetQueueState ();
  SetQueueReadValue (0, 0x30);
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 3, FALSE)
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 2);
  UT_ASSERT_TRUE (mQueueCalls[0].IsRead);
  UT_ASSERT_FALSE (mQueueCalls[1].IsRead);
  UT_ASSERT_EQUAL (mQueueCalls[1].Address, mPmicSetting.ConfigRegister);
  UT_ASSERT_EQUAL (mQueueCalls[1].Data, 0x00);
  UT_ASSERT_EQUAL (mSignalEventCallCount, 1);

  ResetQueueState ();
  SetQueueReadValue (0, 0x20);
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 3, TRUE)
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 2);
  UT_ASSERT_EQUAL (mQueueCalls[1].Data, 0x30);

  ResetQueueState ();
  SetQueueReadValue (0, 0x05);
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorSetVoltage (&mPrivate.RegulatorProtocol, 3, 1700)
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 2);
  UT_ASSERT_TRUE (mQueueCalls[0].IsRead);
  UT_ASSERT_FALSE (mQueueCalls[1].IsRead);
  UT_ASSERT_EQUAL (mQueueCalls[1].Address, mPmicSetting.VoltageRegister);
  UT_ASSERT_EQUAL (mQueueCalls[1].Data, 0x07);

  ResetQueueState ();
  SetQueueReadValue (0, 0x07);
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorSetVoltage (&mPrivate.RegulatorProtocol, 3, 1700)
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPmicValidationAndFailurePaths (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Value;

  AddPmicEntry ();

  UT_ASSERT_STATUS_EQUAL (
    ReadPmicRegister (NULL, 0x10, &Value, &gNVIDIAI2cMaxim77620),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    ReadPmicRegister (&mPmicI2cIo, 0x10, NULL, &gNVIDIAI2cMaxim77620),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    WritePmicRegister (NULL, 0x10, 0x55, &gNVIDIAI2cMaxim77620),
    EFI_INVALID_PARAMETER
    );

  SetQueueStatus (0, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetInfo (
      &mPrivate.RegulatorProtocol,
      3,
      &(REGULATOR_INFO) { 0 }
      ),
    EFI_DEVICE_ERROR
    );

  ResetQueueState ();
  SetQueueReadValue (0, 0x30);
  SetQueueStatus (1, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetInfo (
      &mPrivate.RegulatorProtocol,
      3,
      &(REGULATOR_INFO) { 0 }
      ),
    EFI_DEVICE_ERROR
    );

  ResetQueueState ();
  SetQueueStatus (0, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 3, TRUE),
    EFI_DEVICE_ERROR
    );

  ResetQueueState ();
  SetQueueReadValue (0, 0x30);
  SetQueueStatus (1, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 3, FALSE),
    EFI_DEVICE_ERROR
    );

  ResetQueueState ();
  SetQueueStatus (0, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    RegulatorSetVoltage (&mPrivate.RegulatorProtocol, 3, 1700),
    EFI_DEVICE_ERROR
    );

  ResetQueueState ();
  SetQueueReadValue (0, 0x05);
  SetQueueStatus (1, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    RegulatorSetVoltage (&mPrivate.RegulatorProtocol, 3, 1700),
    EFI_DEVICE_ERROR
    );

  ResetQueueState ();
  SetQueueStatus (0, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    ReadPmicRegister (&mPmicI2cIo, 0x10, &Value, &gNVIDIAI2cNcp81599),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 1);

  ResetQueueState ();
  SetQueueStatus (1, EFI_DEVICE_ERROR);
  UT_ASSERT_STATUS_EQUAL (
    ReadPmicRegister (&mPmicI2cIo, 0x10, &Value, &gNVIDIAI2cNcp81599),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQueueCallCount, 2);

  ResetQueueState ();
  SetQueueReadValue (1, 0x5A);
  UT_ASSERT_NOT_EFI_ERROR (
    ReadPmicRegister (&mPmicI2cIo, 0x10, &Value, &gNVIDIAI2cNcp81599)
    );
  UT_ASSERT_EQUAL (Value, 0x5A);
  UT_ASSERT_EQUAL (mQueueCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestProtocolEdgePaths (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PMIC_REGULATOR_SETTING  FixedPmicSetting;
  REGULATOR_LIST_ENTRY    TempEntry;
  REGULATOR_INFO          Info;
  UINTN                   BufferSize;
  UINT32                  RegulatorIds[1];

  assert_null (FindRegulatorEntry (NULL, 0, NULL));
  UT_ASSERT_STATUS_EQUAL (
    RegulatorNotifyStateChange (NULL, 1, TEST_EVENT_HANDLE),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorEnable (NULL, 1, TRUE),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorSetVoltage (NULL, 1, TEST_MICROVOLT_MIN),
    EFI_INVALID_PARAMETER
    );

  AddFixedEntry ();
  UT_ASSERT_STATUS_EQUAL (
    RegulatorNotifyStateChange (
      &mPrivate.RegulatorProtocol,
      0xBAD,
      TEST_EVENT_HANDLE
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 0xBAD, TRUE),
    EFI_NOT_FOUND
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorSetVoltage (
      &mPrivate.RegulatorProtocol,
      0xBAD,
      TEST_MICROVOLT_MIN
      ),
    EFI_NOT_FOUND
    );

  BufferSize          = sizeof (RegulatorIds);
  mPrivate.Regulators = 0;
  UT_ASSERT_STATUS_EQUAL (
    RegulatorGetRegulators (
      &mPrivate.RegulatorProtocol,
      &BufferSize,
      RegulatorIds
      ),
    EFI_DEVICE_ERROR
    );
  mPrivate.Regulators = 1;

  InitEntry (&mPlainEntry, 5, "plain");
  mPlainEntry.MicrovoltStep = 0;
  UT_ASSERT_STATUS_EQUAL (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 5, TRUE),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorSetVoltage (&mPrivate.RegulatorProtocol, 5, TEST_MICROVOLT_MIN)
    );

  FixedPmicSetting               = mPmicSetting;
  FixedPmicSetting.MicrovoltStep = 0;
  FixedPmicSetting.MinMicrovolts = 1200;
  AddPmicEntry ();
  mPmicEntry.PmicSetting   = &FixedPmicSetting;
  mPmicEntry.MicrovoltStep = 0;
  SetQueueReadValue (0, 0x00);
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorGetInfo (&mPrivate.RegulatorProtocol, 3, &Info)
    );
  UT_ASSERT_FALSE (Info.IsEnabled);
  UT_ASSERT_EQUAL (Info.CurrentMicrovolts, 1200);
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorSetVoltage (&mPrivate.RegulatorProtocol, 3, 1200)
    );

  ZeroMem (&TempEntry, sizeof (TempEntry));
  TempEntry.MinMicrovolts = 9999999;
  TempEntry.MaxMicrovolts = 0;
  UT_ASSERT_NOT_EFI_ERROR (
    SetupPmicInfo (&mPrivate, &TempEntry, "sd0", &PmicSupported[0])
    );
  UT_ASSERT_EQUAL (
    TempEntry.MinMicrovolts,
    Maxim77620Regulators[0].MaxMicrovolts
    );
  UT_ASSERT_EQUAL (
    TempEntry.MaxMicrovolts,
    Maxim77620Regulators[0].MaxMicrovolts
    );

  ZeroMem (&TempEntry, sizeof (TempEntry));
  TempEntry.MinMicrovolts = 0;
  TempEntry.MaxMicrovolts = 1;
  UT_ASSERT_NOT_EFI_ERROR (
    SetupPmicInfo (&mPrivate, &TempEntry, "sd0", &PmicSupported[0])
    );
  UT_ASSERT_EQUAL (
    TempEntry.MinMicrovolts,
    Maxim77620Regulators[0].MinMicrovolts
    );
  UT_ASSERT_EQUAL (
    TempEntry.MaxMicrovolts,
    Maxim77620Regulators[0].MinMicrovolts
    );

  ZeroMem (&TempEntry, sizeof (TempEntry));
  UT_ASSERT_STATUS_EQUAL (
    SetupPmicInfo (&mPrivate, &TempEntry, "missing", &PmicSupported[0]),
    EFI_NOT_FOUND
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUnavailableAndAlwaysOnPaths (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REGULATOR_INFO  Info;

  AddUnavailableEntry ();
  AddFixedEntry ();

  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorGetInfo (&mPrivate.RegulatorProtocol, 4, &Info)
    );
  UT_ASSERT_FALSE (Info.IsAvailable);
  UT_ASSERT_FALSE (Info.IsEnabled);
  UT_ASSERT_EQUAL (Info.CurrentMicrovolts, 0);
  UT_ASSERT_STATUS_EQUAL (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 4, TRUE),
    EFI_NOT_READY
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorSetVoltage (&mPrivate.RegulatorProtocol, 4, TEST_MICROVOLT_MIN),
    EFI_NOT_READY
    );

  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 1, TRUE)
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorEnable (&mPrivate.RegulatorProtocol, 1, FALSE),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_STATUS_EQUAL (
    RegulatorSetVoltage (&mPrivate.RegulatorProtocol, 1, TEST_MICROVOLT_MAX + 1),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorSetVoltage (&mPrivate.RegulatorProtocol, 1, TEST_MICROVOLT_MIN)
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyCallbacksMarkRegulatorsAvailable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  AddGpioEntry ();
  AddPmicEntry ();
  mGpioEntry.IsAvailable = FALSE;
  mPmicEntry.IsAvailable = FALSE;

  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorNotifyStateChange (
      &mPrivate.RegulatorProtocol,
      2,
      TEST_GPIO_EVENT_HANDLE
      )
    );
  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorNotifyStateChange (
      &mPrivate.RegulatorProtocol,
      3,
      TEST_I2C_EVENT_HANDLE
      )
    );

  GpioProtocolReady (TEST_GPIO_EVENT_HANDLE, &mPrivate);
  UT_ASSERT_TRUE (mGpioEntry.IsAvailable);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_TRUE (
    CompareGuid (mInstallGuids[0], &gNVIDIAFixedRegulatorsPresentProtocolGuid)
    );
  UT_ASSERT_EQUAL (mSignalEventCallCount, 1);
  UT_ASSERT_EQUAL (mSignaledEvents[0], TEST_GPIO_EVENT_HANDLE);

  mLocateI2cProtocols[0]  = &mUnsupportedI2cIo;
  mLocateI2cProtocols[1]  = &mPmicI2cIo;
  mLocateI2cProtocolCount = 2;

  I2cIoProtocolReady (TEST_I2C_EVENT_HANDLE, &mPrivate);
  UT_ASSERT_TRUE (mPmicEntry.IsAvailable);
  assert_ptr_equal (mPmicEntry.I2cIoProtocol, &mPmicI2cIo);
  UT_ASSERT_EQUAL (mLocateI2cProtocolIndex, 2);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 2);
  UT_ASSERT_EQUAL (mInstallCallCount, 3);
  UT_ASSERT_TRUE (
    CompareGuid (mInstallGuids[1], &gNVIDIAPmicRegulatorsPresentProtocolGuid)
    );
  UT_ASSERT_TRUE (
    CompareGuid (mInstallGuids[2], &gNVIDIAAllRegulatorsPresentProtocolGuid)
    );
  UT_ASSERT_EQUAL (mSignalEventCallCount, 2);
  UT_ASSERT_EQUAL (mSignaledEvents[1], TEST_I2C_EVENT_HANDLE);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyCallbacksHandleAlwaysOnFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  AddGpioEntry ();
  mGpioEntry.AlwaysEnabled = TRUE;
  mGpioSetStatus           = EFI_DEVICE_ERROR;

  GpioProtocolReady (TEST_GPIO_EVENT_HANDLE, &mPrivate);
  UT_ASSERT_TRUE (mGpioEntry.IsAvailable);
  UT_ASSERT_EQUAL (mGpioSetCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);

  ResetTestState ();
  AddPmicEntry ();
  mPmicEntry.AlwaysEnabled = TRUE;
  mPmicEntry.IsAvailable   = FALSE;
  mLocateI2cProtocols[0]   = &mPmicI2cIo;
  mLocateI2cProtocolCount  = 1;
  SetQueueStatus (0, EFI_DEVICE_ERROR);

  I2cIoProtocolReady (TEST_I2C_EVENT_HANDLE, &mPrivate);
  UT_ASSERT_TRUE (mPmicEntry.IsAvailable);
  UT_ASSERT_EQUAL (mQueueCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestReadyCallbacksIgnoreMissingProtocols (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  AddGpioEntry ();
  AddPmicEntry ();
  mGpioEntry.IsAvailable = FALSE;
  mPmicEntry.IsAvailable = FALSE;

  mLocateGpioStatus = EFI_NOT_FOUND;
  GpioProtocolReady (TEST_GPIO_EVENT_HANDLE, &mPrivate);
  UT_ASSERT_FALSE (mGpioEntry.IsAvailable);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 0);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  mLocateI2cTerminalStatus = EFI_NOT_FOUND;
  I2cIoProtocolReady (TEST_I2C_EVENT_HANDLE, &mPrivate);
  UT_ASSERT_FALSE (mPmicEntry.IsAvailable);
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  GpioProtocolReady (TEST_GPIO_EVENT_HANDLE, NULL);
  I2cIoProtocolReady (TEST_I2C_EVENT_HANDLE, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildRegulatorNodesFromDeviceTree (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REGULATOR_LIST_ENTRY  *Entry;

  mFixedNodePresent             = TRUE;
  mFixedAlwaysOn                = TRUE;
  mFixedActiveHigh              = TRUE;
  mFixedGpioPresent             = TRUE;
  mFixedMinPresent              = TRUE;
  mPmicNodePresent              = TRUE;
  mPmicRegulatorsSubnodePresent = TRUE;
  mPmicSubnodePresent           = TRUE;
  mPmicAlwaysOn                 = TRUE;
  mPmicMinPresent               = TRUE;
  mPmicMaxPresent               = TRUE;

  UT_ASSERT_NOT_EFI_ERROR (BuildRegulatorNodes (&mPrivate));
  UT_ASSERT_EQUAL (mPrivate.Regulators, 2);

  Entry = FindRegulatorEntry (&mPrivate.RegulatorList, TEST_FIXED_PHANDLE, NULL);
  UT_ASSERT_NOT_NULL (Entry);
  assert_string_equal (Entry->Name, "fixed-vdd");
  UT_ASSERT_TRUE (Entry->AlwaysEnabled);
  UT_ASSERT_FALSE (Entry->ActiveLow);
  UT_ASSERT_EQUAL (Entry->Gpio, GPIO (0xA, 0xB));
  UT_ASSERT_EQUAL (Entry->MinMicrovolts, 1200);

  Entry = FindRegulatorEntry (&mPrivate.RegulatorList, TEST_PMIC_PHANDLE, NULL);
  UT_ASSERT_NOT_NULL (Entry);
  assert_string_equal (Entry->Name, "pmic-sd0");
  UT_ASSERT_TRUE (Entry->AlwaysEnabled);
  assert_ptr_equal (Entry->PmicSetting, &Maxim77620Regulators[0]);
  UT_ASSERT_EQUAL (Entry->MinMicrovolts, 625000);
  UT_ASSERT_EQUAL (Entry->MaxMicrovolts, 1200000);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildFixedRegulatorWithoutGpio (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REGULATOR_LIST_ENTRY  *Entry;

  mFixedNodePresent = TRUE;
  mFixedGpioPresent = FALSE;
  mFixedMinPresent  = TRUE;

  UT_ASSERT_NOT_EFI_ERROR (AddFixedRegulators (&mPrivate));
  UT_ASSERT_EQUAL (mPrivate.Regulators, 1);

  Entry = FindRegulatorEntry (&mPrivate.RegulatorList, TEST_FIXED_PHANDLE, NULL);
  UT_ASSERT_NOT_NULL (Entry);
  UT_ASSERT_EQUAL (Entry->Gpio, 0);
  UT_ASSERT_TRUE (Entry->IsAvailable);
  UT_ASSERT_EQUAL (Entry->MinMicrovolts, 1200);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBuildRegulatorNodesErrorPaths (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (BuildRegulatorNodes (NULL), EFI_INVALID_PARAMETER);

  mDtLoadStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    BuildRegulatorNodes (&mPrivate),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_TRUE (IsListEmpty (&mPrivate.RegulatorList));
  UT_ASSERT_EQUAL (mPrivate.Regulators, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeInstallsProtocolAndNotifications (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REGULATOR_DXE_PRIVATE  *InstalledPrivate;

  UT_ASSERT_NOT_EFI_ERROR (
    RegulatorDxeInitialize (TEST_IMAGE_HANDLE, NULL)
    );
  UT_ASSERT_EQUAL (mCreateNotifyCallCount, 2);
  UT_ASSERT_EQUAL (mInstallCallCount, 2);
  UT_ASSERT_NOT_NULL (mInstalledRegulatorProtocol);
  UT_ASSERT_TRUE (
    CompareGuid (mInstallGuids[0], &gNVIDIARegulatorProtocolGuid)
    );
  UT_ASSERT_TRUE (
    CompareGuid (mInstallGuids[1], &gNVIDIAAllRegulatorsPresentProtocolGuid)
    );
  UT_ASSERT_TRUE (
    CompareGuid (mLastNotifyProtocolGuid, &gEfiI2cIoProtocolGuid)
    );
  assert_ptr_equal (mLastNotifyFunction, I2cIoProtocolReady);
  UT_ASSERT_NOT_NULL (mLastNotifyContext);

  InstalledPrivate =
    REGULATOR_PRIVATE_DATA_FROM_THIS (mInstalledRegulatorProtocol);
  UT_ASSERT_EQUAL (InstalledPrivate->Regulators, 0);
  FreePool (InstalledPrivate);
  mInstalledRegulatorProtocol = NULL;

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeFailurePaths (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtLoadStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    RegulatorDxeInitialize (TEST_IMAGE_HANDLE, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mCreateNotifyCallCount, 0);

  mDtLoadStatus             = EFI_SUCCESS;
  mProtocolNotifyShouldFail = TRUE;
  UT_ASSERT_STATUS_EQUAL (
    RegulatorDxeInitialize (TEST_IMAGE_HANDLE, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mCreateNotifyCallCount, 1);

  ResetTestState ();
  mProtocolNotifyFailCall = 2;
  UT_ASSERT_STATUS_EQUAL (
    RegulatorDxeInitialize (TEST_IMAGE_HANDLE, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mCreateNotifyCallCount, 2);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);

  ResetTestState ();
  mInstallStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    RegulatorDxeInitialize (TEST_IMAGE_HANDLE, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mCreateNotifyCallCount, 2);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 2);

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

  Status = InitUnitTestFramework (
             &Framework,
             UNIT_TEST_NAME,
             gEfiCallerBaseName,
             UNIT_TEST_VERSION
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "RegulatorDxe protocol and discovery tests",
             "RegulatorDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Validate lookup and enumeration protocol paths",
    "ValidationAndLookup",
    TestProtocolValidationAndLookup,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Get and change GPIO regulator state",
    "GpioInfoEnable",
    TestGpioInfoEnableAndNotifications,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Get and change PMIC regulator state and voltage",
    "PmicInfoEnableVoltage",
    TestPmicInfoEnableAndVoltage,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return PMIC validation and I2C failures",
    "PmicFailures",
    TestPmicValidationAndFailurePaths,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Cover protocol edge branches",
    "ProtocolEdges",
    TestProtocolEdgePaths,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Handle unavailable and always-on regulators",
    "UnavailableAlwaysOn",
    TestUnavailableAndAlwaysOnPaths,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Mark regulators available from GPIO and I2C callbacks",
    "ReadyCallbacks",
    TestReadyCallbacksMarkRegulatorsAvailable,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Handle always-on readiness failures",
    "ReadyCallbackFailures",
    TestReadyCallbacksHandleAlwaysOnFailures,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Ignore missing protocols from readiness callbacks",
    "MissingProtocols",
    TestReadyCallbacksIgnoreMissingProtocols,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Build fixed and PMIC regulators from device tree data",
    "BuildNodes",
    TestBuildRegulatorNodesFromDeviceTree,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Build fixed regulator without GPIO data",
    "BuildFixedNoGpio",
    TestBuildFixedRegulatorWithoutGpio,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return regulator node build errors",
    "BuildErrors",
    TestBuildRegulatorNodesErrorPaths,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install regulator protocol and notification events",
    "Initialize",
    TestInitializeInstallsProtocolAndNotifications,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return initialization failures",
    "InitializeFailures",
    TestInitializeFailurePaths,
    RegulatorUnitTestSetup,
    RegulatorUnitTestTeardown,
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
