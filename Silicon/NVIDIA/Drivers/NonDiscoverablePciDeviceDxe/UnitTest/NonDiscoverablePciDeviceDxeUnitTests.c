/** @file

  Host-based unit tests for NonDiscoverablePciDeviceDxe.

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
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/DriverHealth.h>
#include <Protocol/NonDiscoverableDevice.h>
#include <Protocol/PciIo.h>
#include <Protocol/PlatformToDriverConfiguration.h>
#include <IndustryStandard/Acpi.h>
#include <IndustryStandard/Pci22.h>
#include <PlatformToDriverStructures.h>

#define UNIT_TEST_NAME     "NonDiscoverablePciDeviceDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_CONTROLLER_HANDLE      ((EFI_HANDLE)(UINTN)0xC010)
#define TEST_DRIVER_BINDING_HANDLE  ((EFI_HANDLE)(UINTN)0xC020)
#define TEST_MMIO_BYTES             16
#define TEST_VENDOR_ID              0x10DE
#define TEST_DEVICE_ID              0x22FA

typedef struct {
  EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR    Memory;
  EFI_ACPI_END_TAG_DESCRIPTOR          End;
} TEST_RESOURCE_LIST;

STATIC EFI_DXE_SERVICES                               mDxeServices;
EFI_DXE_SERVICES                                      *gDS = &mDxeServices;
STATIC EFI_PLATFORM_TO_DRIVER_CONFIGURATION_PROTOCOL  mConfigurationProtocol;
STATIC GOP_PARAMETER_INFO                             mGopParameterInfo;
STATIC UINT8                                          mDcbImage[128];
STATIC UINT8                                          mMmio[TEST_MMIO_BYTES];
STATIC TEST_RESOURCE_LIST                             mResources;
STATIC NON_DISCOVERABLE_DEVICE                        mDevice;
STATIC EFI_PCI_IO_PROTOCOL                            *mInstalledPciIo;
STATIC EFI_PCI_IO_PROTOCOL                            *mStopPciIo;
STATIC EFI_STATUS                                     mOpenProtocolStatus;
STATIC EFI_STATUS                                     mCloseProtocolStatus;
STATIC EFI_STATUS                                     mInstallProtocolStatus;
STATIC EFI_STATUS                                     mUninstallProtocolStatus;
STATIC EFI_STATUS                                     mLocateProtocolStatus;
STATIC EFI_STATUS                                     mQueryStatus;
STATIC EFI_STATUS                                     mResponseStatus;
STATIC UINTN                                          mOpenProtocolCallCount;
STATIC UINTN                                          mCloseProtocolCallCount;
STATIC UINTN                                          mInstallProtocolCallCount;
STATIC UINTN                                          mUninstallProtocolCallCount;
STATIC UINTN                                          mLocateProtocolCallCount;
STATIC UINTN                                          mQueryCallCount;
STATIC UINTN                                          mResponseCallCount;
STATIC UINTN                                          mAllocateZeroPoolCallCount;
STATIC UINTN                                          mAllocateZeroPoolFailOnCall;
STATIC UINTN                                          mSetHealthStatusCallCount;
STATIC UINTN                                          mSetHealthFromEfiStatusCallCount;
STATIC EFI_STATUS                                     mLastHealthEfiStatus;
STATIC EFI_DRIVER_HEALTH_STATUS                       mDriverHealthStatus;
STATIC EFI_DRIVER_HEALTH_STATUS                       mLastSetHealthStatus;

STATIC
VOID
InitializeResourceList (
  IN UINT8                 ResourceType,
  IN EFI_PHYSICAL_ADDRESS  Base,
  IN UINT64                Size
  )
{
  ZeroMem (&mResources, sizeof (mResources));

  mResources.Memory.Desc                 = ACPI_ADDRESS_SPACE_DESCRIPTOR;
  mResources.Memory.Len                  = sizeof (mResources.Memory) - 3;
  mResources.Memory.ResType              = ResourceType;
  mResources.Memory.AddrSpaceGranularity = Base + Size > SIZE_4GB ? 64 : 32;
  mResources.Memory.AddrRangeMin         = Base;
  mResources.Memory.AddrRangeMax         = Base + Size - 1;
  mResources.Memory.AddrLen              = Size;
  mResources.End.Desc                    = ACPI_END_TAG_DESCRIPTOR;
}

STATIC
VOID
InitializeDcbImage (
  VOID
  )
{
  PCI_EXPANSION_ROM_HEADER  *RomHdr;
  PCI_DATA_STRUCTURE        *Pcir;

  ZeroMem (mDcbImage, sizeof (mDcbImage));

  RomHdr             = (PCI_EXPANSION_ROM_HEADER *)mDcbImage;
  RomHdr->PcirOffset = sizeof (*RomHdr);

  Pcir               = (PCI_DATA_STRUCTURE *)(mDcbImage + RomHdr->PcirOffset);
  Pcir->VendorId     = TEST_VENDOR_ID;
  Pcir->DeviceId     = TEST_DEVICE_ID;
  Pcir->ClassCode[0] = PCI_CLASS_DISPLAY_VGA;
  Pcir->ClassCode[1] = PCI_CLASS_DISPLAY;
  Pcir->ClassCode[2] = PCI_CLASS_OLD;

  mGopParameterInfo.DcbImage    = mDcbImage;
  mGopParameterInfo.DcbImageLen = sizeof (mDcbImage);
}

STATIC
VOID *
EFIAPI
UnitTestAllocateZeroPool (
  IN UINTN  AllocationSize
  )
{
  mAllocateZeroPoolCallCount++;
  if (mAllocateZeroPoolFailOnCall == mAllocateZeroPoolCallCount) {
    return NULL;
  }

  return AllocateZeroPool (AllocationSize);
}

#undef STATIC
#define STATIC
#include "../ComponentName.c"
#include "../NonDiscoverablePciDeviceIo.c"
#define AllocateZeroPool  UnitTestAllocateZeroPool
#include "../NonDiscoverablePciDeviceDxe.c"
#undef AllocateZeroPool
#undef STATIC
#define STATIC  static

EFI_STATUS
EFIAPI
NvidiaInstallDriverHealthProtocol (
  IN EFI_HANDLE                   DriverHealthHandle,
  IN EFI_DRIVER_BINDING_PROTOCOL  *DriverBinding OPTIONAL,
  IN EFI_GUID                     *ControllerProtocolGuid OPTIONAL
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvidiaSetDriverHealthStatus (
  IN EFI_DRIVER_HEALTH_STATUS  HealthStatus
  )
{
  mSetHealthStatusCallCount++;
  mLastSetHealthStatus = HealthStatus;
  mDriverHealthStatus  = HealthStatus;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvidiaSetDriverHealthStatusFromEfiStatus (
  IN EFI_STATUS  Status
  )
{
  mSetHealthFromEfiStatusCallCount++;
  mLastHealthEfiStatus = Status;
  mDriverHealthStatus  = EFI_ERROR (Status) ?
                         EfiDriverHealthStatusFailed :
                         EfiDriverHealthStatusHealthy;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestOpenProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface OPTIONAL,
  IN  EFI_HANDLE  AgentHandle,
  IN  EFI_HANDLE  ControllerHandle,
  IN  UINT32      Attributes
  )
{
  mOpenProtocolCallCount++;
  UT_ASSERT_EQUAL ((UINTN)Handle, (UINTN)TEST_CONTROLLER_HANDLE);
  UT_ASSERT_EQUAL ((UINTN)ControllerHandle, (UINTN)TEST_CONTROLLER_HANDLE);
  UT_ASSERT_EQUAL ((UINTN)AgentHandle, (UINTN)TEST_DRIVER_BINDING_HANDLE);

  if (EFI_ERROR (mOpenProtocolStatus)) {
    return mOpenProtocolStatus;
  }

  if (CompareGuid (Protocol, &gEdkiiNonDiscoverableDeviceProtocolGuid)) {
    UT_ASSERT_NOT_NULL (Interface);
    *Interface = &mDevice;
  } else if (CompareGuid (Protocol, &gEfiPciIoProtocolGuid)) {
    UT_ASSERT_NOT_NULL (Interface);
    *Interface = mStopPciIo;
  } else {
    return EFI_UNSUPPORTED;
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseProtocol (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *Protocol,
  IN EFI_HANDLE  AgentHandle,
  IN EFI_HANDLE  ControllerHandle
  )
{
  mCloseProtocolCallCount++;
  UT_ASSERT_EQUAL ((UINTN)Handle, (UINTN)TEST_CONTROLLER_HANDLE);
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gEdkiiNonDiscoverableDeviceProtocolGuid));
  UT_ASSERT_EQUAL ((UINTN)AgentHandle, (UINTN)TEST_DRIVER_BINDING_HANDLE);
  UT_ASSERT_EQUAL ((UINTN)ControllerHandle, (UINTN)TEST_CONTROLLER_HANDLE);

  return mCloseProtocolStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallProtocolInterface (
  IN OUT EFI_HANDLE      *Handle,
  IN EFI_GUID            *Protocol,
  IN EFI_INTERFACE_TYPE  InterfaceType,
  IN VOID                *Interface
  )
{
  mInstallProtocolCallCount++;
  UT_ASSERT_NOT_NULL (Handle);
  UT_ASSERT_EQUAL ((UINTN)*Handle, (UINTN)TEST_CONTROLLER_HANDLE);
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gEfiPciIoProtocolGuid));
  UT_ASSERT_EQUAL (InterfaceType, EFI_NATIVE_INTERFACE);

  if (!EFI_ERROR (mInstallProtocolStatus)) {
    mInstalledPciIo = (EFI_PCI_IO_PROTOCOL *)Interface;
    mStopPciIo      = mInstalledPciIo;
  }

  return mInstallProtocolStatus;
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
  UT_ASSERT_EQUAL ((UINTN)Handle, (UINTN)TEST_CONTROLLER_HANDLE);
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gEfiPciIoProtocolGuid));
  UT_ASSERT_EQUAL ((UINTN)Interface, (UINTN)mStopPciIo);

  return mUninstallProtocolStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestLocateProtocol (
  IN  EFI_GUID  *Protocol,
  IN  VOID      *Registration OPTIONAL,
  OUT VOID      **Interface
  )
{
  mLocateProtocolCallCount++;
  UT_ASSERT_NOT_NULL (Interface);
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gEfiPlatformToDriverConfigurationProtocolGuid));

  if (EFI_ERROR (mLocateProtocolStatus)) {
    return mLocateProtocolStatus;
  }

  *Interface = &mConfigurationProtocol;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestConfigurationQuery (
  IN CONST EFI_PLATFORM_TO_DRIVER_CONFIGURATION_PROTOCOL  *This,
  IN CONST EFI_HANDLE                                     ControllerHandle,
  IN CONST EFI_HANDLE                                     ChildHandle OPTIONAL,
  IN CONST UINTN                                          *Instance,
  OUT EFI_GUID                                            **ParameterTypeGuid,
  OUT VOID                                                **ParameterBlock,
  OUT UINTN                                               *ParameterBlockSize
  )
{
  mQueryCallCount++;
  UT_ASSERT_EQUAL ((UINTN)ControllerHandle, (UINTN)TEST_CONTROLLER_HANDLE);
  UT_ASSERT_EQUAL ((UINTN)ChildHandle, 0);
  UT_ASSERT_TRUE (Instance != NULL);
  UT_ASSERT_EQUAL (*Instance, 0);
  UT_ASSERT_NOT_NULL (ParameterTypeGuid);
  UT_ASSERT_NOT_NULL (ParameterBlock);
  UT_ASSERT_NOT_NULL (ParameterBlockSize);

  if (EFI_ERROR (mQueryStatus)) {
    return mQueryStatus;
  }

  *ParameterTypeGuid  = (EFI_GUID *)mDevice.Type;
  *ParameterBlock     = &mGopParameterInfo;
  *ParameterBlockSize = sizeof (mGopParameterInfo);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestConfigurationResponse (
  IN CONST EFI_PLATFORM_TO_DRIVER_CONFIGURATION_PROTOCOL  *This,
  IN CONST EFI_HANDLE                                     ControllerHandle,
  IN CONST EFI_HANDLE                                     ChildHandle OPTIONAL,
  IN CONST UINTN                                          *Instance,
  IN CONST EFI_GUID                                       *ParameterTypeGuid,
  IN CONST VOID                                           *ParameterBlock,
  IN CONST UINTN                                          ParameterBlockSize,
  IN CONST EFI_PLATFORM_CONFIGURATION_ACTION              ConfigurationAction
  )
{
  mResponseCallCount++;
  UT_ASSERT_EQUAL ((UINTN)ControllerHandle, (UINTN)TEST_CONTROLLER_HANDLE);
  UT_ASSERT_EQUAL ((UINTN)ChildHandle, 0);
  UT_ASSERT_TRUE (Instance != NULL);
  UT_ASSERT_EQUAL (*Instance, 0);
  UT_ASSERT_TRUE (CompareGuid (ParameterTypeGuid, mDevice.Type));
  UT_ASSERT_EQUAL ((UINTN)ParameterBlock, (UINTN)&mGopParameterInfo);
  UT_ASSERT_EQUAL (ParameterBlockSize, sizeof (mGopParameterInfo));
  UT_ASSERT_EQUAL (ConfigurationAction, EfiPlatformConfigurationActionNone);

  return mResponseStatus;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mDxeServices, sizeof (mDxeServices));
  ZeroMem (&mConfigurationProtocol, sizeof (mConfigurationProtocol));
  ZeroMem (&mMmio, sizeof (mMmio));
  ZeroMem (&mDevice, sizeof (mDevice));

  InitializeResourceList (
    ACPI_ADDRESS_SPACE_TYPE_MEM,
    (EFI_PHYSICAL_ADDRESS)(UINTN)mMmio,
    sizeof (mMmio)
    );
  InitializeDcbImage ();

  mDevice.Type       = &gNVIDIANonDiscoverableT234DisplayDeviceGuid;
  mDevice.DmaType    = NonDiscoverableDeviceDmaTypeCoherent;
  mDevice.Initialize = NULL;
  mDevice.Resources  = &mResources.Memory;

  mConfigurationProtocol.Query    = UnitTestConfigurationQuery;
  mConfigurationProtocol.Response = UnitTestConfigurationResponse;

  mInstalledPciIo                    = NULL;
  mStopPciIo                         = NULL;
  mOpenProtocolStatus                = EFI_SUCCESS;
  mCloseProtocolStatus               = EFI_SUCCESS;
  mInstallProtocolStatus             = EFI_SUCCESS;
  mUninstallProtocolStatus           = EFI_SUCCESS;
  mLocateProtocolStatus              = EFI_SUCCESS;
  mQueryStatus                       = EFI_SUCCESS;
  mResponseStatus                    = EFI_SUCCESS;
  mOpenProtocolCallCount             = 0;
  mCloseProtocolCallCount            = 0;
  mInstallProtocolCallCount          = 0;
  mUninstallProtocolCallCount        = 0;
  mLocateProtocolCallCount           = 0;
  mQueryCallCount                    = 0;
  mResponseCallCount                 = 0;
  mAllocateZeroPoolCallCount         = 0;
  mAllocateZeroPoolFailOnCall        = 0;
  mSetHealthStatusCallCount          = 0;
  mSetHealthFromEfiStatusCallCount   = 0;
  mLastHealthEfiStatus               = EFI_SUCCESS;
  mDriverHealthStatus                = EfiDriverHealthStatusHealthy;
  mLastSetHealthStatus               = EfiDriverHealthStatusHealthy;
  mUniqueIdCounter                   = 0;
  gDriverBinding.DriverBindingHandle = TEST_DRIVER_BINDING_HANDLE;
}

STATIC
VOID
EFIAPI
NonDiscoverablePciDeviceUnitTestSetup (
  VOID
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->OpenProtocol               = UnitTestOpenProtocol;
  gBS->CloseProtocol              = UnitTestCloseProtocol;
  gBS->InstallProtocolInterface   = UnitTestInstallProtocolInterface;
  gBS->UninstallProtocolInterface = UnitTestUninstallProtocolInterface;
  gBS->LocateProtocol             = UnitTestLocateProtocol;
}

STATIC
VOID
EFIAPI
NonDiscoverablePciDeviceUnitTestTeardown (
  VOID
  )
{
  UefiBootServicesTableDeinit ();
  ResetTestState ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedAcceptsDisplayMmioDevice (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  UT_ASSERT_STATUS_EQUAL (
    NonDiscoverablePciDeviceSupported (&gDriverBinding, TEST_CONTROLLER_HANDLE, NULL),
    EFI_SUCCESS
    );
  UT_ASSERT_EQUAL (mOpenProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mCloseProtocolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedRejectsUnsupportedGuid (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_GUID  UnsupportedGuid = {
    0x2ab26048, 0xdb9f, 0x4ac8, { 0x8a, 0xfe, 0xd1, 0xbd, 0x19, 0x9b, 0x1b, 0x1f }
  };

  ResetTestState ();

  mDevice.Type = &UnsupportedGuid;

  UT_ASSERT_STATUS_EQUAL (
    NonDiscoverablePciDeviceSupported (&gDriverBinding, TEST_CONTROLLER_HANDLE, NULL),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mOpenProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mCloseProtocolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedRejectsNonMmioResources (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  InitializeResourceList (
    ACPI_ADDRESS_SPACE_TYPE_IO,
    (EFI_PHYSICAL_ADDRESS)(UINTN)mMmio,
    sizeof (mMmio)
    );

  UT_ASSERT_STATUS_EQUAL (
    NonDiscoverablePciDeviceSupported (&gDriverBinding, TEST_CONTROLLER_HANDLE, NULL),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mOpenProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mCloseProtocolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartInstallsPciIoAndReportsHealthy (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      VendorId;
  UINT16      DeviceId;
  UINT32      MmioValue;
  UINT32      ReadValue;
  UINTN       Segment;
  UINTN       Bus;
  UINTN       Device;
  UINTN       Function;

  ResetTestState ();

  MmioValue = 0xA5A55A5A;
  CopyMem (mMmio, &MmioValue, sizeof (MmioValue));

  Status = NonDiscoverablePciDeviceStart (&gDriverBinding, TEST_CONTROLLER_HANDLE, NULL);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (mInstalledPciIo);
  UT_ASSERT_EQUAL (mOpenProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mQueryCallCount, 1);
  UT_ASSERT_EQUAL (mResponseCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mSetHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  VendorId = 0;
  Status   = mInstalledPciIo->Pci.Read (
                                    mInstalledPciIo,
                                    EfiPciIoWidthUint16,
                                    OFFSET_OF (PCI_TYPE00, Hdr.VendorId),
                                    1,
                                    &VendorId
                                    );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (VendorId, TEST_VENDOR_ID);

  DeviceId = 0;
  Status   = mInstalledPciIo->Pci.Read (
                                    mInstalledPciIo,
                                    EfiPciIoWidthUint16,
                                    OFFSET_OF (PCI_TYPE00, Hdr.DeviceId),
                                    1,
                                    &DeviceId
                                    );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (DeviceId, TEST_DEVICE_ID);

  ReadValue = 0;
  Status    = mInstalledPciIo->Mem.Read (
                                     mInstalledPciIo,
                                     EfiPciIoWidthUint32,
                                     0,
                                     0,
                                     1,
                                     &ReadValue
                                     );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (ReadValue, MmioValue);

  Status = mInstalledPciIo->GetLocation (
                              mInstalledPciIo,
                              &Segment,
                              &Bus,
                              &Device,
                              &Function
                              );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (Segment, 0xff);
  UT_ASSERT_EQUAL (Bus, 0);
  UT_ASSERT_EQUAL (Device, 0);
  UT_ASSERT_EQUAL (Function, 0);

  Status = NonDiscoverablePciDeviceStop (
             &gDriverBinding,
             TEST_CONTROLLER_HANDLE,
             0,
             NULL
             );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartReportsFailedWhenDcbIsMissing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  mGopParameterInfo.DcbImage    = NULL;
  mGopParameterInfo.DcbImageLen = 0;

  UT_ASSERT_STATUS_EQUAL (
    NonDiscoverablePciDeviceStart (&gDriverBinding, TEST_CONTROLLER_HANDLE, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mOpenProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mCloseProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mSetHealthFromEfiStatusCallCount, 1);
  UT_ASSERT_EQUAL (mLastHealthEfiStatus, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartReportsFailedWhenAllocationFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  mAllocateZeroPoolFailOnCall = 1;

  UT_ASSERT_STATUS_EQUAL (
    NonDiscoverablePciDeviceStart (&gDriverBinding, TEST_CONTROLLER_HANDLE, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mOpenProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mSetHealthStatusCallCount, 1);
  UT_ASSERT_EQUAL (mLastSetHealthStatus, EfiDriverHealthStatusFailed);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopReturnsOpenFailureWithoutHealthChange (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  mOpenProtocolStatus  = EFI_NOT_FOUND;
  mDriverHealthStatus  = EfiDriverHealthStatusHealthy;
  mLastSetHealthStatus = EfiDriverHealthStatusHealthy;

  UT_ASSERT_STATUS_EQUAL (
    NonDiscoverablePciDeviceStop (&gDriverBinding, TEST_CONTROLLER_HANDLE, 0, NULL),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mOpenProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallProtocolCallCount, 0);
  UT_ASSERT_EQUAL (mSetHealthStatusCallCount, 0);
  UT_ASSERT_EQUAL (mSetHealthFromEfiStatusCallCount, 0);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusHealthy);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStopReportsUninstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  ResetTestState ();

  Status = NonDiscoverablePciDeviceStart (&gDriverBinding, TEST_CONTROLLER_HANDLE, NULL);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  mOpenProtocolCallCount           = 0;
  mUninstallProtocolCallCount      = 0;
  mSetHealthFromEfiStatusCallCount = 0;
  mUninstallProtocolStatus         = EFI_ACCESS_DENIED;

  Status = NonDiscoverablePciDeviceStop (
             &gDriverBinding,
             TEST_CONTROLLER_HANDLE,
             0,
             NULL
             );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mOpenProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mSetHealthFromEfiStatusCallCount, 1);
  UT_ASSERT_EQUAL (mLastHealthEfiStatus, EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mDriverHealthStatus, EfiDriverHealthStatusFailed);

  mUninstallProtocolStatus = EFI_SUCCESS;
  Status                   = NonDiscoverablePciDeviceStop (
                               &gDriverBinding,
                               TEST_CONTROLLER_HANDLE,
                               0,
                               NULL
                               );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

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
    return Status;
  }

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "NonDiscoverablePciDeviceDxe",
             "NonDiscoverablePciDeviceDxe",
             NonDiscoverablePciDeviceUnitTestSetup,
             NonDiscoverablePciDeviceUnitTestTeardown
             );
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddTestCase (
    Suite,
    "Supported accepts display MMIO devices",
    "SupportedAcceptsDisplayMmioDevice",
    TestSupportedAcceptsDisplayMmioDevice,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Supported rejects unsupported GUIDs",
    "SupportedRejectsUnsupportedGuid",
    TestSupportedRejectsUnsupportedGuid,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Supported rejects non-MMIO resources",
    "SupportedRejectsNonMmioResources",
    TestSupportedRejectsNonMmioResources,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Start installs PCI I/O and reports healthy",
    "StartInstallsPciIoAndReportsHealthy",
    TestStartInstallsPciIoAndReportsHealthy,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Start reports failed when DCB is missing",
    "StartReportsFailedWhenDcbIsMissing",
    TestStartReportsFailedWhenDcbIsMissing,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Start reports failed when allocation fails",
    "StartReportsFailedWhenAllocationFails",
    TestStartReportsFailedWhenAllocationFails,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Stop returns open failure without health change",
    "StopReturnsOpenFailureWithoutHealthChange",
    TestStopReturnsOpenFailureWithoutHealthChange,
    NULL,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "Stop reports uninstall failure",
    "StopReportsUninstallFailure",
    TestStopReportsUninstallFailure,
    NULL,
    NULL,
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
