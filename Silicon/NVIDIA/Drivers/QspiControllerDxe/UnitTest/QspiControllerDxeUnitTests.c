/** @file

  Host-based unit tests for QspiControllerDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <PiDxe.h>
#include <Guid/EventGroup.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/TegraPlatformInfoLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/ArmScmiClock2Protocol.h>
#include <Protocol/ClockNodeProtocol.h>
#include <Protocol/DevicePath.h>
#include <Protocol/DeviceTreeNode.h>
#include <Protocol/NonDiscoverableDevice.h>
#include <Protocol/QspiController.h>

#define UNIT_TEST_NAME     "QspiControllerDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_QSPI_BASE         0x10000000ULL
#define TEST_QSPI_REGION_SIZE  0x1000
#define TEST_CONTROLLER        ((EFI_HANDLE)0x11110000)
#define TEST_DRIVER            ((EFI_HANDLE)0x22220000)
#define TEST_EVENT             ((EFI_EVENT)0x33330000)
#define TEST_FDT_BASE          ((VOID *)0x44440000)
#define TEST_QSPI_NODE         10
#define TEST_CLOCK_COUNT       2

typedef struct {
  VENDOR_DEVICE_PATH          Vendor;
  EFI_DEVICE_PATH_PROTOCOL    End;
} TEST_DEVICE_PATH;

typedef struct {
  NVIDIA_CLOCK_NODE_PROTOCOL    Protocol;
  NVIDIA_CLOCK_NODE_ENTRY       Entries[TEST_CLOCK_COUNT];
} TEST_CLOCK_NODE_PROTOCOL;

STATIC EFI_DXE_SERVICES                  mDxeServices;
EFI_DXE_SERVICES                         *gDS = &mDxeServices;
STATIC NVIDIA_DEVICE_TREE_NODE_PROTOCOL  mDeviceTreeNode;
STATIC NON_DISCOVERABLE_DEVICE           mNonDiscoverableDevice;
STATIC TEST_DEVICE_PATH                  mDevicePath;
STATIC EFI_DEVICE_PATH_PROTOCOL          mEndDevicePath;
STATIC TEST_CLOCK_NODE_PROTOCOL          mClockNodeProtocol;
STATIC SCMI_CLOCK2_PROTOCOL              mScmiClockProtocol;
STATIC VOID                              *mMmCommunicationInterface;
STATIC UINTN                             mDummyMmCommunicationInterface;

STATIC UINT32   mDtNumCsProperty;
STATIC UINT32   mDtSecureControllerProperty;
STATIC UINT32   mDtClocksProperty[2];
STATIC BOOLEAN  mDtNumCsPresent;
STATIC BOOLEAN  mDtSecureControllerPresent;
STATIC BOOLEAN  mDtClocksPresent;
STATIC INT32    mDtNumCsLength;
STATIC INT32    mDtClocksLength;

STATIC UINT32      mChipId;
STATIC BOOLEAN     mPcdNonSecureQspiAvailable;
STATIC BOOLEAN     mPcdEmuVariableNvModeEnable;
STATIC UINT32      mPcdSpiClockFrequency;
STATIC EFI_STATUS  mLocateScmiStatus;
STATIC EFI_STATUS  mLocateMmStatus;
STATIC EFI_STATUS  mHandleNonDiscoverableStatus;
STATIC EFI_STATUS  mHandleClockNodeStatus;
STATIC EFI_STATUS  mHandleDevicePathStatus;
STATIC EFI_STATUS  mHandleQspiProtocolStatus;
STATIC EFI_STATUS  mMmioRegionStatus;
STATIC EFI_STATUS  mGetMemoryDescriptorStatus;
STATIC EFI_STATUS  mSetMemoryAttributesStatus;
STATIC EFI_STATUS  mCreateEventExStatus;
STATIC EFI_STATUS  mInstallStatus;
STATIC EFI_STATUS  mUninstallStatus;
STATIC EFI_STATUS  mCloseEventStatus;
STATIC EFI_STATUS  mQspiInitializeStatus;
STATIC EFI_STATUS  mQspiPerformTransactionStatus;
STATIC EFI_STATUS  mQspiEnableWaitStateStatus;
STATIC EFI_STATUS  mRateGetStatus;
STATIC EFI_STATUS  mRateSetStatus;
STATIC UINT64      mRateGetValue;
STATIC BOOLEAN     mQspiControllerReset;

STATIC UINTN  mLocateProtocolCount;
STATIC UINTN  mLocateScmiCount;
STATIC UINTN  mLocateMmCount;
STATIC UINTN  mHandleProtocolCount;
STATIC UINTN  mHandleNonDiscoverableCount;
STATIC UINTN  mHandleClockNodeCount;
STATIC UINTN  mHandleDevicePathCount;
STATIC UINTN  mHandleQspiProtocolCount;
STATIC UINTN  mMmioRegionCount;
STATIC UINTN  mGetMemoryDescriptorCount;
STATIC UINTN  mSetMemoryAttributesCount;
STATIC UINTN  mCreateEventExCount;
STATIC UINTN  mInstallCount;
STATIC UINTN  mUninstallCount;
STATIC UINTN  mCloseEventCount;
STATIC UINTN  mQspiInitializeCount;
STATIC UINTN  mQspiPerformTransactionCount;
STATIC UINTN  mQspiEnableWaitStateCount;
STATIC UINTN  mIsControllerResetCount;
STATIC UINTN  mRateGetCount;
STATIC UINTN  mRateSetCount;
STATIC UINTN  mConvertPointerCount;

STATIC EFI_PHYSICAL_ADDRESS             mLastQspiInitializeBase;
STATIC EFI_PHYSICAL_ADDRESS             mLastQspiPerformTransactionBase;
STATIC EFI_PHYSICAL_ADDRESS             mLastQspiEnableWaitStateBase;
STATIC EFI_PHYSICAL_ADDRESS             mLastMmioRegionBase;
STATIC UINTN                            mLastMmioRegionSize;
STATIC UINT8                            mLastQspiInitializeNumChipSelects;
STATIC QSPI_TRANSACTION_PACKET          *mLastTransactionPacket;
STATIC BOOLEAN                          mLastWaitStateEnable;
STATIC UINT32                           mLastRateGetClockId;
STATIC UINT32                           mLastRateSetClockId;
STATIC UINT64                           mLastRateSetValue;
STATIC UINT64                           mLastMemoryAttributes;
STATIC EFI_EVENT                        mLastClosedEvent;
STATIC EFI_EVENT                        mCreatedEvent;
STATIC EFI_EVENT_NOTIFY                 mCreatedEventNotify;
STATIC CONST VOID                       *mCreatedEventContext;
STATIC CONST EFI_GUID                   *mCreatedEventGroup;
STATIC NVIDIA_QSPI_CONTROLLER_PROTOCOL  *mInstalledQspiProtocol;
STATIC EFI_HANDLE                       mInstalledHandle;
STATIC VOID                             **mLastConvertedPointer;

STATIC
EFI_STATUS
EFIAPI
UnitTestRateGet (
  IN  SCMI_CLOCK2_PROTOCOL  *This,
  IN  UINT32                ClockId,
  OUT UINT64                *Rate
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestRateSet (
  IN SCMI_CLOCK2_PROTOCOL  *This,
  IN UINT32                ClockId,
  IN UINT64                Rate
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestGetMemorySpaceDescriptor (
  IN  EFI_PHYSICAL_ADDRESS             BaseAddress,
  OUT EFI_GCD_MEMORY_SPACE_DESCRIPTOR  *Descriptor
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestSetMemorySpaceAttributes (
  IN EFI_PHYSICAL_ADDRESS  BaseAddress,
  IN UINT64                Length,
  IN UINT64                Attributes
  );

STATIC
BOOLEAN
UnitTestPcdGetBool_PcdNonSecureQspiAvailable (
  VOID
  )
{
  return mPcdNonSecureQspiAvailable;
}

STATIC
BOOLEAN
UnitTestPcdGetBool_PcdEmuVariableNvModeEnable (
  VOID
  )
{
  return mPcdEmuVariableNvModeEnable;
}

STATIC
UINT32
UnitTestPcdGet32_PcdSpiClockFrequency (
  VOID
  )
{
  return mPcdSpiClockFrequency;
}

#undef PcdGetBool
#define PcdGetBool(TokenName)  UnitTestPcdGetBool_##TokenName ()

#undef PcdGet32
#define PcdGet32(TokenName)  UnitTestPcdGet32_##TokenName ()

#undef STATIC
#define STATIC
#include "../QspiControllerDxe.c"
#undef STATIC
#define STATIC  static

STATIC
VOID
InitPrivate (
  OUT QSPI_CONTROLLER_PRIVATE_DATA  *Private,
  IN  QSPI_CONTROLLER_TYPE          ControllerType,
  IN  BOOLEAN                       WaitCyclesSupported,
  IN  UINT32                        ClockId,
  IN  UINT8                         NumChipSelects
  )
{
  ZeroMem (Private, sizeof (*Private));

  Private->Signature           = QSPI_CONTROLLER_SIGNATURE;
  Private->QspiBaseAddress     = TEST_QSPI_BASE;
  Private->WaitCyclesSupported = WaitCyclesSupported;
  Private->ControllerType      = ControllerType;
  Private->ClockId             = ClockId;
  Private->NumChipSelects      = NumChipSelects;

  Private->QspiControllerProtocol.PerformTransaction          = QspiControllerPerformTransaction;
  Private->QspiControllerProtocol.GetClockSpeed               = QspiControllerGetClockSpeed;
  Private->QspiControllerProtocol.SetClockSpeed               = QspiControllerSetClockSpeed;
  Private->QspiControllerProtocol.GetNumChipSelects           = QspiControllerGetNumChipSelects;
  Private->QspiControllerProtocol.ApplyDeviceSpecificSettings =
    QspiControllerApplyDeviceSpecificSettings;
}

STATIC
VOID
InitDevicePath (
  VOID
  )
{
  ZeroMem (&mDevicePath, sizeof (mDevicePath));
  mDevicePath.Vendor.Header.Type    = HARDWARE_DEVICE_PATH;
  mDevicePath.Vendor.Header.SubType = HW_VENDOR_DP;
  SetDevicePathNodeLength (&mDevicePath.Vendor.Header, sizeof (mDevicePath.Vendor));
  CopyGuid (&mDevicePath.Vendor.Guid, &gNVIDIAQspiControllerProtocolGuid);

  mDevicePath.End.Type    = END_DEVICE_PATH_TYPE;
  mDevicePath.End.SubType = END_ENTIRE_DEVICE_PATH_SUBTYPE;
  SetDevicePathNodeLength (&mDevicePath.End, sizeof (mDevicePath.End));

  mEndDevicePath.Type    = END_DEVICE_PATH_TYPE;
  mEndDevicePath.SubType = END_ENTIRE_DEVICE_PATH_SUBTYPE;
  SetDevicePathNodeLength (&mEndDevicePath, sizeof (mEndDevicePath));
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mDxeServices, sizeof (mDxeServices));
  ZeroMem (&mDeviceTreeNode, sizeof (mDeviceTreeNode));
  ZeroMem (&mNonDiscoverableDevice, sizeof (mNonDiscoverableDevice));
  ZeroMem (&mClockNodeProtocol, sizeof (mClockNodeProtocol));
  ZeroMem (&mScmiClockProtocol, sizeof (mScmiClockProtocol));
  ZeroMem (mDtClocksProperty, sizeof (mDtClocksProperty));

  gDS                            = &mDxeServices;
  mDeviceTreeNode.DeviceTreeBase = TEST_FDT_BASE;
  mDeviceTreeNode.NodeOffset     = TEST_QSPI_NODE;
  mNonDiscoverableDevice.Type    = &gNVIDIANonDiscoverableQspiDeviceGuid;
  InitDevicePath ();

  mClockNodeProtocol.Protocol.Clocks      = TEST_CLOCK_COUNT;
  mClockNodeProtocol.Entries[0].ClockName = "qspi";
  mClockNodeProtocol.Entries[0].ClockId   = 17;
  mClockNodeProtocol.Entries[1].ClockName = "spi";
  mClockNodeProtocol.Entries[1].ClockId   = 23;

  mScmiClockProtocol.RateGet = UnitTestRateGet;
  mScmiClockProtocol.RateSet = UnitTestRateSet;

  mDtNumCsProperty            = SwapBytes32 (2);
  mDtSecureControllerProperty = SwapBytes32 (1);
  mDtClocksProperty[0]        = SwapBytes32 (1);
  mDtClocksProperty[1]        = SwapBytes32 (2);
  mDtNumCsPresent             = FALSE;
  mDtSecureControllerPresent  = FALSE;
  mDtClocksPresent            = FALSE;
  mDtNumCsLength              = sizeof (mDtNumCsProperty);
  mDtClocksLength             = sizeof (mDtClocksProperty);
  mMmCommunicationInterface   = &mDummyMmCommunicationInterface;

  mChipId                       = T410_CHIP_ID;
  mPcdNonSecureQspiAvailable    = FALSE;
  mPcdEmuVariableNvModeEnable   = FALSE;
  mPcdSpiClockFrequency         = 0;
  mLocateScmiStatus             = EFI_SUCCESS;
  mLocateMmStatus               = EFI_NOT_FOUND;
  mHandleNonDiscoverableStatus  = EFI_SUCCESS;
  mHandleClockNodeStatus        = EFI_SUCCESS;
  mHandleDevicePathStatus       = EFI_SUCCESS;
  mHandleQspiProtocolStatus     = EFI_SUCCESS;
  mMmioRegionStatus             = EFI_SUCCESS;
  mGetMemoryDescriptorStatus    = EFI_SUCCESS;
  mSetMemoryAttributesStatus    = EFI_SUCCESS;
  mCreateEventExStatus          = EFI_SUCCESS;
  mInstallStatus                = EFI_SUCCESS;
  mUninstallStatus              = EFI_SUCCESS;
  mCloseEventStatus             = EFI_SUCCESS;
  mQspiInitializeStatus         = EFI_SUCCESS;
  mQspiPerformTransactionStatus = EFI_SUCCESS;
  mQspiEnableWaitStateStatus    = EFI_SUCCESS;
  mRateGetStatus                = EFI_SUCCESS;
  mRateSetStatus                = EFI_SUCCESS;
  mRateGetValue                 = 40000000;
  mQspiControllerReset          = FALSE;

  mLocateProtocolCount         = 0;
  mLocateScmiCount             = 0;
  mLocateMmCount               = 0;
  mHandleProtocolCount         = 0;
  mHandleNonDiscoverableCount  = 0;
  mHandleClockNodeCount        = 0;
  mHandleDevicePathCount       = 0;
  mHandleQspiProtocolCount     = 0;
  mMmioRegionCount             = 0;
  mGetMemoryDescriptorCount    = 0;
  mSetMemoryAttributesCount    = 0;
  mCreateEventExCount          = 0;
  mInstallCount                = 0;
  mUninstallCount              = 0;
  mCloseEventCount             = 0;
  mQspiInitializeCount         = 0;
  mQspiPerformTransactionCount = 0;
  mQspiEnableWaitStateCount    = 0;
  mIsControllerResetCount      = 0;
  mRateGetCount                = 0;
  mRateSetCount                = 0;
  mConvertPointerCount         = 0;

  mLastQspiInitializeBase           = 0;
  mLastQspiPerformTransactionBase   = 0;
  mLastQspiEnableWaitStateBase      = 0;
  mLastMmioRegionBase               = 0;
  mLastMmioRegionSize               = 0;
  mLastQspiInitializeNumChipSelects = 0;
  mLastTransactionPacket            = NULL;
  mLastWaitStateEnable              = FALSE;
  mLastRateGetClockId               = 0;
  mLastRateSetClockId               = 0;
  mLastRateSetValue                 = 0;
  mLastMemoryAttributes             = 0;
  mLastClosedEvent                  = NULL;
  mCreatedEvent                     = NULL;
  mCreatedEventNotify               = NULL;
  mCreatedEventContext              = NULL;
  mCreatedEventGroup                = NULL;
  mInstalledQspiProtocol            = NULL;
  mInstalledHandle                  = NULL;
  mLastConvertedPointer             = NULL;

  mDxeServices.GetMemorySpaceDescriptor = UnitTestGetMemorySpaceDescriptor;
  mDxeServices.SetMemorySpaceAttributes = UnitTestSetMemorySpaceAttributes;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestRateGet (
  IN  SCMI_CLOCK2_PROTOCOL  *This,
  IN  UINT32                ClockId,
  OUT UINT64                *Rate
  )
{
  mRateGetCount++;
  mLastRateGetClockId = ClockId;
  assert_ptr_equal (This, &mScmiClockProtocol);
  assert_non_null (Rate);

  if (EFI_ERROR (mRateGetStatus)) {
    return mRateGetStatus;
  }

  *Rate = mRateGetValue;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestRateSet (
  IN SCMI_CLOCK2_PROTOCOL  *This,
  IN UINT32                ClockId,
  IN UINT64                Rate
  )
{
  mRateSetCount++;
  mLastRateSetClockId = ClockId;
  mLastRateSetValue   = Rate;
  assert_ptr_equal (This, &mScmiClockProtocol);

  return mRateSetStatus;
}

EFI_STATUS
QspiInitialize (
  IN EFI_PHYSICAL_ADDRESS  QspiBaseAddress,
  IN UINT8                 NumChipSelects
  )
{
  mQspiInitializeCount++;
  mLastQspiInitializeBase           = QspiBaseAddress;
  mLastQspiInitializeNumChipSelects = NumChipSelects;

  return mQspiInitializeStatus;
}

EFI_STATUS
QspiPerformTransaction (
  IN EFI_PHYSICAL_ADDRESS     QspiBaseAddress,
  IN QSPI_TRANSACTION_PACKET  *Packet
  )
{
  mQspiPerformTransactionCount++;
  mLastQspiPerformTransactionBase = QspiBaseAddress;
  mLastTransactionPacket          = Packet;

  return mQspiPerformTransactionStatus;
}

EFI_STATUS
QspiEnableWaitState (
  IN EFI_PHYSICAL_ADDRESS  QspiBaseAddress,
  IN BOOLEAN               Enable
  )
{
  mQspiEnableWaitStateCount++;
  mLastQspiEnableWaitStateBase = QspiBaseAddress;
  mLastWaitStateEnable         = Enable;

  return mQspiEnableWaitStateStatus;
}

BOOLEAN
IsQspiControllerReset (
  IN EFI_PHYSICAL_ADDRESS  QspiBaseAddress
  )
{
  mIsControllerResetCount++;
  assert_int_equal (QspiBaseAddress, TEST_QSPI_BASE);

  return mQspiControllerReset;
}

UINT32
TegraGetChipID (
  VOID
  )
{
  return mChipId;
}

UINT32
EFIAPI
Fdt32ToCpu (
  IN UINT32  Value
  )
{
  return SwapBytes32 (Value);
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
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, TEST_QSPI_NODE);
  assert_non_null (Name);

  if (AsciiStrCmp (Name, "num-cs") == 0) {
    if (mDtNumCsPresent) {
      if (Length != NULL) {
        *Length = mDtNumCsLength;
      }

      return &mDtNumCsProperty;
    }
  } else if (AsciiStrCmp (Name, "nvidia,secure-qspi-controller") == 0) {
    if (mDtSecureControllerPresent) {
      if (Length != NULL) {
        *Length = sizeof (mDtSecureControllerProperty);
      }

      return &mDtSecureControllerProperty;
    }
  } else if (AsciiStrCmp (Name, "clocks") == 0) {
    if (mDtClocksPresent) {
      if (Length != NULL) {
        *Length = mDtClocksLength;
      }

      return mDtClocksProperty;
    }
  }

  if (Length != NULL) {
    *Length = -1;
  }

  return NULL;
}

EFI_STATUS
DeviceDiscoveryGetMmioRegion (
  IN  EFI_HANDLE            ControllerHandle,
  IN  UINTN                 Region,
  OUT EFI_PHYSICAL_ADDRESS  *RegionBase,
  OUT UINTN                 *RegionSize
  )
{
  mMmioRegionCount++;
  assert_ptr_equal (ControllerHandle, TEST_CONTROLLER);
  assert_int_equal (Region, 0);
  assert_non_null (RegionBase);
  assert_non_null (RegionSize);

  if (EFI_ERROR (mMmioRegionStatus)) {
    return mMmioRegionStatus;
  }

  *RegionBase = TEST_QSPI_BASE;
  *RegionSize = TEST_QSPI_REGION_SIZE;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
EfiConvertPointer (
  IN UINTN     DebugDisposition,
  IN OUT VOID  **Address
  )
{
  mConvertPointerCount++;
  mLastConvertedPointer = Address;
  assert_non_null (Address);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestGetMemorySpaceDescriptor (
  IN  EFI_PHYSICAL_ADDRESS             BaseAddress,
  OUT EFI_GCD_MEMORY_SPACE_DESCRIPTOR  *Descriptor
  )
{
  mGetMemoryDescriptorCount++;
  mLastMmioRegionBase = BaseAddress;
  assert_int_equal (BaseAddress, TEST_QSPI_BASE);
  assert_non_null (Descriptor);

  if (EFI_ERROR (mGetMemoryDescriptorStatus)) {
    return mGetMemoryDescriptorStatus;
  }

  ZeroMem (Descriptor, sizeof (*Descriptor));
  Descriptor->BaseAddress = TEST_QSPI_BASE;
  Descriptor->Length      = TEST_QSPI_REGION_SIZE;
  Descriptor->Attributes  = EFI_MEMORY_UC;
  return EFI_SUCCESS;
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
  mSetMemoryAttributesCount++;
  mLastMmioRegionBase   = BaseAddress;
  mLastMmioRegionSize   = Length;
  mLastMemoryAttributes = Attributes;
  assert_int_equal (BaseAddress, TEST_QSPI_BASE);
  assert_int_equal (Length, TEST_QSPI_REGION_SIZE);

  return mSetMemoryAttributesStatus;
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
  mLocateProtocolCount++;
  assert_non_null (Protocol);
  assert_null (Registration);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gArmScmiClock2ProtocolGuid)) {
    mLocateScmiCount++;
    if (EFI_ERROR (mLocateScmiStatus)) {
      return mLocateScmiStatus;
    }

    *Interface = &mScmiClockProtocol;
    return EFI_SUCCESS;
  }

  if (CompareGuid (Protocol, &gEfiMmCommunication2ProtocolGuid)) {
    mLocateMmCount++;
    if (EFI_ERROR (mLocateMmStatus)) {
      return mLocateMmStatus;
    }

    *Interface = mMmCommunicationInterface;
    return EFI_SUCCESS;
  }

  assert_true (FALSE);
  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestHandleProtocol (
  IN EFI_HANDLE  UserHandle,
  IN EFI_GUID    *Protocol,
  OUT VOID       **Interface
  )
{
  mHandleProtocolCount++;
  assert_ptr_equal (UserHandle, TEST_CONTROLLER);
  assert_non_null (Protocol);
  assert_non_null (Interface);

  if (CompareGuid (Protocol, &gNVIDIANonDiscoverableDeviceProtocolGuid)) {
    mHandleNonDiscoverableCount++;
    if (EFI_ERROR (mHandleNonDiscoverableStatus)) {
      return mHandleNonDiscoverableStatus;
    }

    *Interface = &mNonDiscoverableDevice;
    return EFI_SUCCESS;
  }

  if (CompareGuid (Protocol, &gNVIDIAClockNodeProtocolGuid)) {
    mHandleClockNodeCount++;
    if (EFI_ERROR (mHandleClockNodeStatus)) {
      return mHandleClockNodeStatus;
    }

    *Interface = &mClockNodeProtocol.Protocol;
    return EFI_SUCCESS;
  }

  if (CompareGuid (Protocol, &gEfiDevicePathProtocolGuid)) {
    mHandleDevicePathCount++;
    if (EFI_ERROR (mHandleDevicePathStatus)) {
      return mHandleDevicePathStatus;
    }

    *Interface = &mDevicePath.Vendor.Header;
    return EFI_SUCCESS;
  }

  if (CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid)) {
    mHandleQspiProtocolCount++;
    if (EFI_ERROR (mHandleQspiProtocolStatus)) {
      return mHandleQspiProtocolStatus;
    }

    *Interface = mInstalledQspiProtocol;
    return EFI_SUCCESS;
  }

  assert_true (FALSE);
  return EFI_NOT_FOUND;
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
  mCreateEventExCount++;
  assert_int_equal (Type, EVT_NOTIFY_SIGNAL);
  assert_int_equal (NotifyTpl, TPL_NOTIFY);
  assert_ptr_equal (NotifyFunction, VirtualNotifyEvent);
  assert_non_null (NotifyContext);
  assert_non_null (EventGroup);
  assert_non_null (Event);

  if (EFI_ERROR (mCreateEventExStatus)) {
    return mCreateEventExStatus;
  }

  mCreatedEventNotify  = NotifyFunction;
  mCreatedEventContext = NotifyContext;
  mCreatedEventGroup   = EventGroup;
  mCreatedEvent        = TEST_EVENT;
  *Event               = TEST_EVENT;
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
  VA_LIST   Args;
  EFI_GUID  *Protocol;
  VOID      *Interface;

  mInstallCount++;
  assert_non_null (Handle);

  if (EFI_ERROR (mInstallStatus)) {
    return mInstallStatus;
  }

  VA_START (Args, Handle);
  Protocol = VA_ARG (Args, EFI_GUID *);
  while (Protocol != NULL) {
    Interface = VA_ARG (Args, VOID *);
    if (CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid)) {
      mInstalledQspiProtocol = (NVIDIA_QSPI_CONTROLLER_PROTOCOL *)Interface;
      mInstalledHandle       = *Handle;
    }

    Protocol = VA_ARG (Args, EFI_GUID *);
  }

  VA_END (Args);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestUninstallMultipleProtocolInterfaces (
  IN EFI_HANDLE  Handle,
  ...
  )
{
  VA_LIST   Args;
  EFI_GUID  *Protocol;
  VOID      *Interface;

  mUninstallCount++;
  assert_ptr_equal (Handle, TEST_CONTROLLER);

  VA_START (Args, Handle);
  Protocol = VA_ARG (Args, EFI_GUID *);
  while (Protocol != NULL) {
    Interface = VA_ARG (Args, VOID *);
    if (CompareGuid (Protocol, &gNVIDIAQspiControllerProtocolGuid)) {
      assert_ptr_equal (Interface, mInstalledQspiProtocol);
    }

    Protocol = VA_ARG (Args, EFI_GUID *);
  }

  VA_END (Args);

  if (!EFI_ERROR (mUninstallStatus)) {
    mInstalledQspiProtocol = NULL;
  }

  return mUninstallStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  mCloseEventCount++;
  mLastClosedEvent = Event;

  return mCloseEventStatus;
}

STATIC
VOID
InstallBootServicesStubs (
  VOID
  )
{
  gBS->LocateProtocol                      = UnitTestLocateProtocol;
  gBS->HandleProtocol                      = UnitTestHandleProtocol;
  gBS->CreateEventEx                       = UnitTestCreateEventEx;
  gBS->InstallMultipleProtocolInterfaces   = UnitTestInstallMultipleProtocolInterfaces;
  gBS->UninstallMultipleProtocolInterfaces =
    UnitTestUninstallMultipleProtocolInterfaces;
  gBS->CloseEvent = UnitTestCloseEvent;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
QspiControllerUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  InstallBootServicesStubs ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
QspiControllerUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestTransactionRejectsUnsupportedWaitCycles (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  QSPI_CONTROLLER_PRIVATE_DATA  Private;
  QSPI_TRANSACTION_PACKET       Packet;

  InitPrivate (&Private, CONTROLLER_TYPE_SPI, FALSE, 5, 1);
  ZeroMem (&Packet, sizeof (Packet));
  Packet.WaitCycles = 1;

  UT_ASSERT_STATUS_EQUAL (
    QspiControllerPerformTransaction (&Private.QspiControllerProtocol, &Packet),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mIsControllerResetCount, 0);
  UT_ASSERT_EQUAL (mQspiInitializeCount, 0);
  UT_ASSERT_EQUAL (mQspiPerformTransactionCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestTransactionReinitializesResetController (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  QSPI_CONTROLLER_PRIVATE_DATA  Private;
  QSPI_TRANSACTION_PACKET       Packet;

  InitPrivate (&Private, CONTROLLER_TYPE_QSPI, TRUE, 5, 4);
  ZeroMem (&Packet, sizeof (Packet));
  mQspiControllerReset          = TRUE;
  mQspiPerformTransactionStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    QspiControllerPerformTransaction (&Private.QspiControllerProtocol, &Packet),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mIsControllerResetCount, 1);
  UT_ASSERT_EQUAL (mQspiInitializeCount, 1);
  UT_ASSERT_EQUAL (mLastQspiInitializeBase, TEST_QSPI_BASE);
  UT_ASSERT_EQUAL (mLastQspiInitializeNumChipSelects, 4);
  UT_ASSERT_EQUAL (mQspiPerformTransactionCount, 1);
  UT_ASSERT_EQUAL (mLastQspiPerformTransactionBase, TEST_QSPI_BASE);
  UT_ASSERT_EQUAL (mLastTransactionPacket, &Packet);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestTransactionReturnsInitializeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  QSPI_CONTROLLER_PRIVATE_DATA  Private;
  QSPI_TRANSACTION_PACKET       Packet;

  InitPrivate (&Private, CONTROLLER_TYPE_QSPI, TRUE, 5, 2);
  ZeroMem (&Packet, sizeof (Packet));
  mQspiControllerReset  = TRUE;
  mQspiInitializeStatus = EFI_TIMEOUT;

  UT_ASSERT_STATUS_EQUAL (
    QspiControllerPerformTransaction (&Private.QspiControllerProtocol, &Packet),
    EFI_TIMEOUT
    );
  UT_ASSERT_EQUAL (mQspiInitializeCount, 1);
  UT_ASSERT_EQUAL (mQspiPerformTransactionCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestClockGetSetAndUnsupportedPaths (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  QSPI_CONTROLLER_PRIVATE_DATA  Private;
  UINT64                        ClockSpeed;

  InitPrivate (&Private, CONTROLLER_TYPE_QSPI, TRUE, 55, 2);
  ClockSpeed = 0;

  UT_ASSERT_NOT_EFI_ERROR (
    QspiControllerGetClockSpeed (&Private.QspiControllerProtocol, &ClockSpeed)
    );
  UT_ASSERT_EQUAL (ClockSpeed, mRateGetValue);
  UT_ASSERT_EQUAL (mRateGetCount, 1);
  UT_ASSERT_EQUAL (mLastRateGetClockId, 55);

  UT_ASSERT_NOT_EFI_ERROR (
    QspiControllerSetClockSpeed (&Private.QspiControllerProtocol, 66000000)
    );
  UT_ASSERT_EQUAL (mRateSetCount, 1);
  UT_ASSERT_EQUAL (mLastRateSetClockId, 55);
  UT_ASSERT_EQUAL (mLastRateSetValue, 66000000);

  mLocateScmiStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    QspiControllerGetClockSpeed (&Private.QspiControllerProtocol, &ClockSpeed),
    EFI_NOT_FOUND
    );

  mLocateScmiStatus = EFI_SUCCESS;
  Private.ClockId   = MAX_UINT32;
  UT_ASSERT_STATUS_EQUAL (
    QspiControllerGetClockSpeed (&Private.QspiControllerProtocol, &ClockSpeed),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    QspiControllerSetClockSpeed (&Private.QspiControllerProtocol, 77000000),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mRateGetCount, 1);
  UT_ASSERT_EQUAL (mRateSetCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetSpiFrequencyPaths (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (SetSpiFrequency (88, 24000000));
  UT_ASSERT_EQUAL (mRateSetCount, 1);
  UT_ASSERT_EQUAL (mLastRateSetClockId, 88);
  UT_ASSERT_EQUAL (mLastRateSetValue, 24000000);

  UT_ASSERT_STATUS_EQUAL (SetSpiFrequency (MAX_UINT32, 24000000), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mRateSetCount, 1);

  mLocateScmiStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (SetSpiFrequency (88, 24000000), EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestChipSelectDetectionFromDtAndChipId (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtNumCsPresent  = TRUE;
  mDtNumCsProperty = SwapBytes32 (3);
  UT_ASSERT_EQUAL (DetectNumChipSelects (&mDeviceTreeNode), 3);

  mDtNumCsLength = sizeof (mDtNumCsProperty) - 1;
  mChipId        = TH500_CHIP_ID;
  UT_ASSERT_EQUAL (DetectNumChipSelects (&mDeviceTreeNode), 4);

  mDtNumCsPresent = FALSE;
  mChipId         = T234_CHIP_ID;
  UT_ASSERT_EQUAL (DetectNumChipSelects (&mDeviceTreeNode), 1);

  mChipId = T264_CHIP_ID;
  UT_ASSERT_EQUAL (DetectNumChipSelects (&mDeviceTreeNode), 1);

  mChipId = TH500_CHIP_ID;
  UT_ASSERT_EQUAL (DetectNumChipSelects (&mDeviceTreeNode), 4);

  mChipId = T410_CHIP_ID;
  UT_ASSERT_EQUAL (DetectNumChipSelects (&mDeviceTreeNode), 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDetectControllerType (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNonDiscoverableDevice.Type = &gNVIDIANonDiscoverableSpiDeviceGuid;
  UT_ASSERT_EQUAL (DetectControllerType (&mNonDiscoverableDevice), CONTROLLER_TYPE_SPI);

  mNonDiscoverableDevice.Type = &gNVIDIANonDiscoverableQspiDeviceGuid;
  UT_ASSERT_EQUAL (DetectControllerType (&mNonDiscoverableDevice), CONTROLLER_TYPE_QSPI);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedSecureAndMmPolicyBranches (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingSupported,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      )
    );

  mLocateMmStatus = EFI_SUCCESS;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingSupported,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_UNSUPPORTED
    );

  mPcdNonSecureQspiAvailable = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingSupported,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      )
    );

  mDtSecureControllerPresent  = TRUE;
  mLocateMmStatus             = EFI_NOT_FOUND;
  mPcdEmuVariableNvModeEnable = FALSE;
  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingSupported,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      )
    );

  mPcdEmuVariableNvModeEnable = TRUE;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingSupported,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_UNSUPPORTED
    );

  mLocateMmStatus = EFI_SUCCESS;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingSupported,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_UNSUPPORTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartInstallsQspiProtocolWithClockAndRuntimeMemory (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  QSPI_CONTROLLER_PRIVATE_DATA  *Private;
  UINT8                         NumChipSelects;

  mDtClocksPresent                        = TRUE;
  mDtNumCsPresent                         = TRUE;
  mDtNumCsProperty                        = SwapBytes32 (3);
  mClockNodeProtocol.Protocol.Clocks      = TEST_CLOCK_COUNT;
  mClockNodeProtocol.Entries[0].ClockName = "unused";
  mClockNodeProtocol.Entries[0].ClockId   = 11;
  mClockNodeProtocol.Entries[1].ClockName = "qspi";
  mClockNodeProtocol.Entries[1].ClockId   = 99;

  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      )
    );

  UT_ASSERT_NOT_NULL (mInstalledQspiProtocol);
  UT_ASSERT_EQUAL (mInstalledHandle, TEST_CONTROLLER);
  Private = QSPI_CONTROLLER_PRIVATE_DATA_FROM_PROTOCOL (mInstalledQspiProtocol);
  UT_ASSERT_EQUAL (Private->QspiBaseAddress, TEST_QSPI_BASE);
  UT_ASSERT_TRUE (Private->WaitCyclesSupported);
  UT_ASSERT_EQUAL (Private->ControllerType, CONTROLLER_TYPE_QSPI);
  UT_ASSERT_EQUAL (Private->ClockId, 99);
  UT_ASSERT_EQUAL (Private->NumChipSelects, 3);
  UT_ASSERT_EQUAL (Private->VirtualAddrChangeEvent, TEST_EVENT);
  UT_ASSERT_EQUAL (mCreatedEventContext, Private);
  UT_ASSERT_TRUE (CompareGuid ((EFI_GUID *)mCreatedEventGroup, &gEfiEventVirtualAddressChangeGuid));
  UT_ASSERT_EQUAL (mQspiInitializeCount, 1);
  UT_ASSERT_EQUAL (mLastQspiInitializeNumChipSelects, 3);
  UT_ASSERT_EQUAL (mGetMemoryDescriptorCount, 1);
  UT_ASSERT_EQUAL (mSetMemoryAttributesCount, 1);
  UT_ASSERT_TRUE ((mLastMemoryAttributes & EFI_MEMORY_RUNTIME) != 0);

  UT_ASSERT_NOT_NULL (mInstalledQspiProtocol->PerformTransaction);
  UT_ASSERT_NOT_NULL (mInstalledQspiProtocol->GetClockSpeed);
  UT_ASSERT_NOT_NULL (mInstalledQspiProtocol->SetClockSpeed);
  UT_ASSERT_NOT_NULL (mInstalledQspiProtocol->GetNumChipSelects);
  UT_ASSERT_NOT_NULL (mInstalledQspiProtocol->ApplyDeviceSpecificSettings);
  UT_ASSERT_NOT_EFI_ERROR (mInstalledQspiProtocol->GetNumChipSelects (mInstalledQspiProtocol, &NumChipSelects));
  UT_ASSERT_EQUAL (NumChipSelects, 3);

  FreePool (Private);
  mInstalledQspiProtocol = NULL;

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartOmitsClockMethodsWhenClockIdUnsupported (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  QSPI_CONTROLLER_PRIVATE_DATA  *Private;

  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      )
    );

  UT_ASSERT_NOT_NULL (mInstalledQspiProtocol);
  Private = QSPI_CONTROLLER_PRIVATE_DATA_FROM_PROTOCOL (mInstalledQspiProtocol);
  UT_ASSERT_EQUAL (Private->ClockId, MAX_UINT32);
  UT_ASSERT_TRUE (mInstalledQspiProtocol->GetClockSpeed == NULL);
  UT_ASSERT_TRUE (mInstalledQspiProtocol->SetClockSpeed == NULL);

  FreePool (Private);
  mInstalledQspiProtocol = NULL;

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartPropagatesSpiClockFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mNonDiscoverableDevice.Type = &gNVIDIANonDiscoverableSpiDeviceGuid;
  mDtClocksPresent            = TRUE;
  mPcdSpiClockFrequency       = 48000000;
  mRateSetStatus              = EFI_DEVICE_ERROR;

  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mRateSetCount, 1);
  UT_ASSERT_EQUAL (mLastRateSetClockId, 23);
  UT_ASSERT_EQUAL (mQspiInitializeCount, 0);
  UT_ASSERT_EQUAL (mInstallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartPropagatesDiscoveryAndSetupFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHandleNonDiscoverableStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_NOT_FOUND
    );

  ResetTestState ();
  mHandleDevicePathStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_DEVICE_ERROR
    );

  ResetTestState ();
  mMmioRegionStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_NOT_FOUND
    );

  ResetTestState ();
  mGetMemoryDescriptorStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_ACCESS_DENIED
    );

  ResetTestState ();
  mSetMemoryAttributesStatus = EFI_UNSUPPORTED;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_UNSUPPORTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartCleansUpAfterInitializationEventAndInstallFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mQspiInitializeStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mInstallCount, 0);

  ResetTestState ();
  mCreateEventExStatus = EFI_OUT_OF_RESOURCES;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mQspiInitializeCount, 1);
  UT_ASSERT_EQUAL (mInstallCount, 0);

  ResetTestState ();
  mInstallStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mQspiInitializeCount, 1);
  UT_ASSERT_EQUAL (mCreateEventExCount, 1);
  UT_ASSERT_EQUAL (mInstallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, TEST_EVENT);
  UT_ASSERT_TRUE (mInstalledQspiProtocol == NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopBranches (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  QSPI_CONTROLLER_PRIVATE_DATA  *Private;

  mHandleQspiProtocolStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStop,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mUninstallCount, 0);

  ResetTestState ();
  Private = AllocateRuntimeZeroPool (sizeof (*Private));
  UT_ASSERT_NOT_NULL (Private);
  InitPrivate (Private, CONTROLLER_TYPE_QSPI, TRUE, 7, 1);
  Private->VirtualAddrChangeEvent = TEST_EVENT;
  mInstalledQspiProtocol          = &Private->QspiControllerProtocol;
  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStop,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      )
    );
  UT_ASSERT_EQUAL (mUninstallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCount, 1);
  UT_ASSERT_EQUAL (mLastClosedEvent, TEST_EVENT);
  UT_ASSERT_TRUE (mInstalledQspiProtocol == NULL);

  ResetTestState ();
  Private = AllocateRuntimeZeroPool (sizeof (*Private));
  UT_ASSERT_NOT_NULL (Private);
  InitPrivate (Private, CONTROLLER_TYPE_QSPI, TRUE, 7, 1);
  Private->VirtualAddrChangeEvent = TEST_EVENT;
  mInstalledQspiProtocol          = &Private->QspiControllerProtocol;
  mUninstallStatus                = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStop,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mUninstallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCount, 0);
  mInstalledQspiProtocol = NULL;
  FreePool (Private);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestApplyDeviceSpecificSettingsWaitStateBranches (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  QSPI_CONTROLLER_PRIVATE_DATA  Private;

  InitPrivate (&Private, CONTROLLER_TYPE_QSPI, TRUE, 7, 1);
  UT_ASSERT_NOT_EFI_ERROR (
    QspiControllerApplyDeviceSpecificSettings (
      &Private.QspiControllerProtocol,
      QspiDevFeatWaitStateEn
      )
    );
  UT_ASSERT_EQUAL (mQspiEnableWaitStateCount, 1);
  UT_ASSERT_TRUE (mLastWaitStateEnable);

  mQspiEnableWaitStateStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    QspiControllerApplyDeviceSpecificSettings (
      &Private.QspiControllerProtocol,
      QspiDevFeatWaitStateDis
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mQspiEnableWaitStateCount, 2);
  UT_ASSERT_FALSE (mLastWaitStateEnable);

  mQspiEnableWaitStateStatus = EFI_SUCCESS;
  mQspiEnableWaitStateCount  = 0;
  InitPrivate (&Private, CONTROLLER_TYPE_SPI, FALSE, 7, 1);
  UT_ASSERT_NOT_EFI_ERROR (
    QspiControllerApplyDeviceSpecificSettings (
      &Private.QspiControllerProtocol,
      QspiDevFeatWaitStateEn
      )
    );
  UT_ASSERT_EQUAL (mQspiEnableWaitStateCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestVirtualNotifyConvertsBaseAddress (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  QSPI_CONTROLLER_PRIVATE_DATA  Private;

  InitPrivate (&Private, CONTROLLER_TYPE_QSPI, TRUE, 7, 1);
  VirtualNotifyEvent (TEST_EVENT, &Private);

  UT_ASSERT_EQUAL (mConvertPointerCount, 1);
  UT_ASSERT_EQUAL (mLastConvertedPointer, (VOID **)&Private.QspiBaseAddress);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDefaultPhaseReturnsSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryEnumerationCompleted,
      TEST_DRIVER,
      TEST_CONTROLLER,
      &mDeviceTreeNode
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
             "QSPI Controller",
             "QspiController",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Reject wait cycles on SPI controllers",
    "TransactionWaitCycles",
    TestTransactionRejectsUnsupportedWaitCycles,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reinitialize reset controller before transaction",
    "TransactionResetReinit",
    TestTransactionReinitializesResetController,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return QSPI initialize failure before transaction",
    "TransactionResetInitFailure",
    TestTransactionReturnsInitializeFailure,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Get and set clock speed through SCMI",
    "ClockGetSet",
    TestClockGetSetAndUnsupportedPaths,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Set SPI frequency handles unsupported and locate failures",
    "SetSpiFrequency",
    TestSetSpiFrequencyPaths,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Detect chip selects from DT and chip ID defaults",
    "ChipSelectDetection",
    TestChipSelectDetectionFromDtAndChipId,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Detect SPI and QSPI controller types",
    "ControllerType",
    TestDetectControllerType,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Supported phase honors secure controller and MM policy",
    "SupportedPolicy",
    TestSupportedSecureAndMmPolicyBranches,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Start installs QSPI protocol with clock and runtime memory",
    "StartSuccess",
    TestStartInstallsQspiProtocolWithClockAndRuntimeMemory,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Start omits clock methods when DT clock is absent",
    "StartClockIdUnsupported",
    TestStartOmitsClockMethodsWhenClockIdUnsupported,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Start propagates SPI clock setup failure",
    "StartSpiClockFailure",
    TestStartPropagatesSpiClockFailure,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Start propagates discovery and memory setup failures",
    "StartDiscoveryFailures",
    TestStartPropagatesDiscoveryAndSetupFailures,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Start cleans up initialization event and install failures",
    "StartCleanupFailures",
    TestStartCleansUpAfterInitializationEventAndInstallFailures,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Stop handles missing protocol and uninstall branches",
    "StopBranches",
    TestStopBranches,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Apply device settings toggles wait state for QSPI only",
    "ApplyDeviceSettings",
    TestApplyDeviceSpecificSettingsWaitStateBranches,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Virtual address change converts QSPI base address",
    "VirtualNotify",
    TestVirtualNotifyConvertsBaseAddress,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Unhandled discovery phase returns success",
    "DefaultPhase",
    TestDefaultPhaseReturnsSuccess,
    QspiControllerUnitTestSetup,
    QspiControllerUnitTestTeardown,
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
