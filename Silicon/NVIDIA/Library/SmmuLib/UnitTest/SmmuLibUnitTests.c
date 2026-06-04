/** @file

  Host-based unit tests for SmmuLib.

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
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/FdtLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/TegraPlatformInfoLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/DevicePath.h>
#include <Protocol/PciIo.h>
#include <Protocol/PciRootBridgeConfigurationIo.h>

#define UNIT_TEST_NAME     "SmmuLib Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_UEFI_NODE        0x10
#define TEST_DEVICE_HANDLE    ((EFI_HANDLE)(UINTN)0x1000)
#define TEST_PCI_HANDLE       ((EFI_HANDLE)(UINTN)0x1001)
#define TEST_ROOT_HANDLE      ((EFI_HANDLE)(UINTN)0x1002)
#define TEST_VENDOR_ID        0x10DE
#define TEST_ALT_VENDOR_ID    0x1AF4
#define TEST_SEGMENT          7
#define TEST_BUS              0x22
#define TEST_DEVICE           0x3
#define TEST_FUNCTION         0x1
#define TEST_RID              ((UINT32)((TEST_BUS << 8) | (TEST_DEVICE << 3) | TEST_FUNCTION))
#define TEST_STREAM_BASE      0x1000
#define TEST_SMMU_HANDLE      0x200
#define MAX_TEST_BYPASS_VIDS  4

typedef struct {
  PCI_DEVICE_PATH             Pci;
  EFI_DEVICE_PATH_PROTOCOL    End;
} TEST_PCI_DEVICE_PATH;

EFI_BOOT_SERVICES  *gBS;

STATIC EFI_BOOT_SERVICES                                 mBootServices;
STATIC TEST_PCI_DEVICE_PATH                              mDevicePath;
STATIC EFI_PCI_IO_PROTOCOL                               mPciIo;
STATIC NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  mRootBridgeConfig;
STATIC UINT16                                            mMockPciVendorId;
STATIC UINTN                                             mHandleProtocolCount;
STATIC UINTN                                             mLocateDevicePathCount;
STATIC UINTN                                             mLocateHandleBufferCount;
STATIC UINTN                                             mFreePoolCount;
STATIC UINT32                                            mBypassVendorIdCells[MAX_TEST_BYPASS_VIDS];
STATIC UINT32                                            mBypassVendorIdPropertySize;
STATIC BOOLEAN                                           mBypassVendorIdPropertyPresent;
STATIC EFI_STATUS                                        mBypassVendorIdNodeStatus;
STATIC EFI_STATUS                                        mBypassVendorIdPropertyStatus;
STATIC BOOLEAN                                           mFailNextAllocateZeroPool;

STATIC
VOID
BuildTestDevicePath (
  VOID
  )
{
  ZeroMem (&mDevicePath, sizeof (mDevicePath));

  mDevicePath.Pci.Header.Type    = HARDWARE_DEVICE_PATH;
  mDevicePath.Pci.Header.SubType = HW_PCI_DP;
  SetDevicePathNodeLength (&mDevicePath.Pci.Header, sizeof (mDevicePath.Pci));
  mDevicePath.Pci.Device   = 0;
  mDevicePath.Pci.Function = 0;

  SetDevicePathEndNode (&mDevicePath.End);
}

STATIC
EFI_STATUS
EFIAPI
MockPciConfigRead (
  IN     EFI_PCI_IO_PROTOCOL        *This,
  IN     EFI_PCI_IO_PROTOCOL_WIDTH  Width,
  IN     UINT32                     Offset,
  IN     UINTN                      Count,
  IN OUT VOID                       *Buffer
  )
{
  UT_ASSERT_EQUAL (This, &mPciIo);
  UT_ASSERT_EQUAL (Width, EfiPciIoWidthUint16);
  UT_ASSERT_EQUAL (Offset, 0);
  UT_ASSERT_EQUAL (Count, 1);
  UT_ASSERT_NOT_NULL (Buffer);

  *(UINT16 *)Buffer = mMockPciVendorId;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockPciGetLocation (
  IN  EFI_PCI_IO_PROTOCOL  *This,
  OUT UINTN                *SegmentNumber,
  OUT UINTN                *BusNumber,
  OUT UINTN                *DeviceNumber,
  OUT UINTN                *FunctionNumber
  )
{
  UT_ASSERT_EQUAL (This, &mPciIo);
  UT_ASSERT_NOT_NULL (SegmentNumber);
  UT_ASSERT_NOT_NULL (BusNumber);
  UT_ASSERT_NOT_NULL (DeviceNumber);
  UT_ASSERT_NOT_NULL (FunctionNumber);

  *SegmentNumber  = TEST_SEGMENT;
  *BusNumber      = TEST_BUS;
  *DeviceNumber   = TEST_DEVICE;
  *FunctionNumber = TEST_FUNCTION;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  mHandleProtocolCount++;

  UT_ASSERT_NOT_NULL (Protocol);
  UT_ASSERT_NOT_NULL (Interface);

  if (CompareGuid (Protocol, &gEfiDevicePathProtocolGuid)) {
    if (Handle == TEST_DEVICE_HANDLE) {
      *Interface = &mDevicePath;
      return EFI_SUCCESS;
    }

    return EFI_NOT_FOUND;
  }

  if (CompareGuid (Protocol, &gEfiPciIoProtocolGuid)) {
    if ((Handle == TEST_PCI_HANDLE) || (Handle == TEST_DEVICE_HANDLE)) {
      *Interface = &mPciIo;
      return EFI_SUCCESS;
    }

    return EFI_NOT_FOUND;
  }

  if (CompareGuid (Protocol, &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid)) {
    if (Handle == TEST_ROOT_HANDLE) {
      *Interface = &mRootBridgeConfig;
      return EFI_SUCCESS;
    }

    return EFI_NOT_FOUND;
  }

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
EFIAPI
MockLocateDevicePath (
  IN     EFI_GUID                  *Protocol,
  IN OUT EFI_DEVICE_PATH_PROTOCOL  **DevicePath,
  OUT    EFI_HANDLE                *Device
  )
{
  mLocateDevicePathCount++;

  UT_ASSERT_NOT_NULL (Protocol);
  UT_ASSERT_NOT_NULL (DevicePath);
  UT_ASSERT_NOT_NULL (Device);
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gEfiPciIoProtocolGuid));

  *Device = TEST_PCI_HANDLE;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodeByPath (
  IN  CONST CHAR8  *NodePath,
  OUT INT32        *NodeOffset
  )
{
  if ((NodePath == NULL) || (NodeOffset == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (AsciiStrCmp (NodePath, "/firmware/uefi") != 0) {
    return EFI_NOT_FOUND;
  }

  if (mBypassVendorIdNodeStatus != EFI_SUCCESS) {
    return mBypassVendorIdNodeStatus;
  }

  *NodeOffset = TEST_UEFI_NODE;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodeProperty (
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Property,
  OUT CONST VOID   **PropertyData OPTIONAL,
  OUT UINT32       *PropertySize OPTIONAL
  )
{
  if (Property == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if ((NodeOffset != TEST_UEFI_NODE) ||
      (AsciiStrCmp (Property, "skip-smmu-vid") != 0))
  {
    return EFI_NOT_FOUND;
  }

  if (!mBypassVendorIdPropertyPresent) {
    return EFI_NOT_FOUND;
  }

  if (mBypassVendorIdPropertyStatus != EFI_SUCCESS) {
    return mBypassVendorIdPropertyStatus;
  }

  if (PropertyData != NULL) {
    *PropertyData = mBypassVendorIdCells;
  }

  if (PropertySize != NULL) {
    *PropertySize = mBypassVendorIdPropertySize;
  }

  return EFI_SUCCESS;
}

TEGRA_PLATFORM_TYPE
TegraGetPlatform (
  VOID
  )
{
  return TEGRA_PLATFORM_SILICON;
}

STATIC
EFI_STATUS
EFIAPI
MockLocateHandleBuffer (
  IN     EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN     EFI_GUID                *Protocol OPTIONAL,
  IN     VOID                    *SearchKey OPTIONAL,
  IN OUT UINTN                   *NoHandles,
  OUT    EFI_HANDLE              **Buffer
  )
{
  EFI_HANDLE  *Handles;

  mLocateHandleBufferCount++;

  UT_ASSERT_EQUAL (SearchType, ByProtocol);
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid));
  UT_ASSERT_EQUAL (SearchKey, NULL);
  UT_ASSERT_NOT_NULL (NoHandles);
  UT_ASSERT_NOT_NULL (Buffer);

  Handles = AllocatePool (sizeof (*Handles));
  if (Handles == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Handles[0] = TEST_ROOT_HANDLE;
  *NoHandles = 1;
  *Buffer    = Handles;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
MockFreePool (
  IN VOID  *Buffer
  )
{
  mFreePoolCount++;
  FreePool (Buffer);
  return EFI_SUCCESS;
}

STATIC
VOID *
TestAllocateZeroPool (
  IN UINTN  AllocationSize
  )
{
  if (mFailNextAllocateZeroPool) {
    mFailNextAllocateZeroPool = FALSE;
    return NULL;
  }

  return AllocateZeroPool (AllocationSize);
}

#define MDEPKG_NDEBUG
#undef STATIC
#define STATIC
#define AllocateZeroPool  TestAllocateZeroPool
#include "../SmmuLib.c"
#undef AllocateZeroPool
#undef STATIC
#define STATIC  static

STATIC
VOID
ResetProductionState (
  VOID
  )
{
  if (mBypassVendorIds != NULL) {
    FreePool (mBypassVendorIds);
  }

  mBypassVendorIds                    = NULL;
  mBypassVendorIdCount                = 0;
  mBypassVendorIdsInitialized         = FALSE;
  mBypassVendorIdsAllocFailureLogged  = FALSE;
  mBypassVendorIdsDtbErrorLogged      = FALSE;
  mBypassVendorIdsPropertyErrorLogged = FALSE;
  mBypassInfoCount                    = 0;
  mBypassInfoCacheFullLogged          = FALSE;
  mBypassVendorIdCells[0]             = CpuToFdt32 (TEST_VENDOR_ID);
  mBypassVendorIdPropertySize         = sizeof (mBypassVendorIdCells[0]);
  mBypassVendorIdPropertyPresent      = TRUE;
  mBypassVendorIdNodeStatus           = EFI_SUCCESS;
  mBypassVendorIdPropertyStatus       = EFI_SUCCESS;
  mFailNextAllocateZeroPool           = FALSE;
  mHandleProtocolCount                = 0;
  mLocateDevicePathCount              = 0;
  mMockPciVendorId                    = TEST_VENDOR_ID;

  ZeroMem (&mBootServices, sizeof (mBootServices));
  ZeroMem (&mPciIo, sizeof (mPciIo));
  ZeroMem (&mRootBridgeConfig, sizeof (mRootBridgeConfig));
  ZeroMem (mBypassInfo, sizeof (mBypassInfo));
  BuildTestDevicePath ();

  mLocateHandleBufferCount = 0;
  mFreePoolCount           = 0;

  mRootBridgeConfig.SegmentNumber = TEST_SEGMENT;
  mRootBridgeConfig.SmmuV3pHandle = TEST_SMMU_HANDLE;
  mRootBridgeConfig.StreamIdBase  = TEST_STREAM_BASE;

  mBootServices.HandleProtocol     = MockHandleProtocol;
  mBootServices.LocateDevicePath   = MockLocateDevicePath;
  mBootServices.LocateHandleBuffer = MockLocateHandleBuffer;
  mBootServices.FreePool           = MockFreePool;
  mPciIo.Pci.Read                  = MockPciConfigRead;
  mPciIo.GetLocation               = MockPciGetLocation;
  gBS                              = &mBootServices;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  (VOID)Context;

  ResetProductionState ();
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
TestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  (VOID)Context;

  ResetProductionState ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMultipleBypassVendorIdsMatchSecondCell (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  (VOID)Context;

  mBypassVendorIdCells[0]     = CpuToFdt32 (TEST_ALT_VENDOR_ID);
  mBypassVendorIdCells[1]     = CpuToFdt32 (TEST_VENDOR_ID);
  mBypassVendorIdPropertySize = 2 * sizeof (mBypassVendorIdCells[0]);

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_TRUE (mBypassVendorIdsInitialized);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 2);
  UT_ASSERT_TRUE (IsBypassVendorId (TEST_ALT_VENDOR_ID));
  UT_ASSERT_TRUE (IsBypassVendorId (TEST_VENDOR_ID));
  UT_ASSERT_FALSE (IsBypassVendorId (0x1B36));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMissingBypassVendorIdPropertyFailsClosed (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  (VOID)Context;

  mBypassVendorIdPropertyPresent = FALSE;

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_TRUE (mBypassVendorIdsInitialized);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 0);
  UT_ASSERT_FALSE (IsBypassVendorId (TEST_VENDOR_ID));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestMalformedBypassVendorIdPropertyFailsClosed (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  (VOID)Context;

  mBypassVendorIdPropertySize = sizeof (UINT16);

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_TRUE (mBypassVendorIdsInitialized);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 0);
  UT_ASSERT_FALSE (IsBypassVendorId (TEST_VENDOR_ID));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInvalidBypassVendorIdsIgnored (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  (VOID)Context;

  mBypassVendorIdCells[0]     = CpuToFdt32 (0);
  mBypassVendorIdCells[1]     = CpuToFdt32 (0x10000);
  mBypassVendorIdCells[2]     = CpuToFdt32 (TEST_VENDOR_ID);
  mBypassVendorIdPropertySize = 3 * sizeof (mBypassVendorIdCells[0]);

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_TRUE (mBypassVendorIdsInitialized);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 1);
  UT_ASSERT_TRUE (IsBypassVendorId (TEST_VENDOR_ID));
  UT_ASSERT_FALSE (IsBypassVendorId (TEST_ALT_VENDOR_ID));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBypassVendorIdAllocationFailureRetries (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  (VOID)Context;

  mFailNextAllocateZeroPool = TRUE;

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_STATUS_EQUAL (Status, EFI_OUT_OF_RESOURCES);
  UT_ASSERT_FALSE (mBypassVendorIdsInitialized);
  UT_ASSERT_TRUE (mBypassVendorIdsAllocFailureLogged);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 0);
  UT_ASSERT_FALSE (IsBypassVendorId (TEST_VENDOR_ID));

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_TRUE (mBypassVendorIdsInitialized);
  UT_ASSERT_FALSE (mBypassVendorIdsAllocFailureLogged);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 1);
  UT_ASSERT_TRUE (IsBypassVendorId (TEST_VENDOR_ID));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBypassVendorIdNodeErrorFailsClosed (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  (VOID)Context;

  mBypassVendorIdNodeStatus = EFI_DEVICE_ERROR;

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_FALSE (mBypassVendorIdsInitialized);
  UT_ASSERT_TRUE (mBypassVendorIdsDtbErrorLogged);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 0);
  UT_ASSERT_FALSE (IsBypassVendorId (TEST_VENDOR_ID));

  mBypassVendorIdNodeStatus = EFI_SUCCESS;

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_TRUE (mBypassVendorIdsInitialized);
  UT_ASSERT_FALSE (mBypassVendorIdsDtbErrorLogged);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 1);
  UT_ASSERT_TRUE (IsBypassVendorId (TEST_VENDOR_ID));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBypassVendorIdPropertyErrorFailsClosed (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  (VOID)Context;

  mBypassVendorIdPropertyStatus = EFI_DEVICE_ERROR;

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_FALSE (mBypassVendorIdsInitialized);
  UT_ASSERT_TRUE (mBypassVendorIdsPropertyErrorLogged);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 0);
  UT_ASSERT_FALSE (IsBypassVendorId (TEST_VENDOR_ID));

  mBypassVendorIdPropertyStatus = EFI_SUCCESS;

  Status = InitBypassVendorIdFromDtb ();

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_TRUE (mBypassVendorIdsInitialized);
  UT_ASSERT_FALSE (mBypassVendorIdsPropertyErrorLogged);
  UT_ASSERT_EQUAL (mBypassVendorIdCount, 1);
  UT_ASSERT_TRUE (IsBypassVendorId (TEST_VENDOR_ID));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetSourceIdAllocationFailureFallsBackTranslate (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                Status;
  SOURCE_ID                 SourceId;
  SMMU_V3_TRANSLATION_MODE  TranslationMode;

  (VOID)Context;

  ZeroMem (&SourceId, sizeof (SourceId));
  TranslationMode           = SMMU_V3_BYPASS;
  mFailNextAllocateZeroPool = TRUE;

  Status = GetSourceIdFromPciHandle (TEST_DEVICE_HANDLE, &SourceId, &TranslationMode);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (SourceId.StreamId, TEST_STREAM_BASE + TEST_RID);
  UT_ASSERT_EQUAL (SourceId.SmmuV3pHandle, TEST_SMMU_HANDLE);
  UT_ASSERT_EQUAL (TranslationMode, SMMU_V3_TRANSLATE);
  UT_ASSERT_FALSE (mBypassVendorIdsInitialized);
  UT_ASSERT_TRUE (mBypassVendorIdsAllocFailureLogged);
  UT_ASSERT_EQUAL (mLocateHandleBufferCount, 1);
  UT_ASSERT_EQUAL (mFreePoolCount, 1);

  Status = GetSourceIdFromPciHandle (TEST_DEVICE_HANDLE, &SourceId, &TranslationMode);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_TRUE (mBypassVendorIdsInitialized);
  UT_ASSERT_FALSE (mBypassVendorIdsAllocFailureLogged);
  UT_ASSERT_EQUAL (TranslationMode, SMMU_V3_BYPASS);
  UT_ASSERT_EQUAL (SourceId.StreamId, TEST_STREAM_BASE + TEST_RID);
  UT_ASSERT_EQUAL (SourceId.SmmuV3pHandle, TEST_SMMU_HANDLE);
  UT_ASSERT_EQUAL (mLocateHandleBufferCount, 2);
  UT_ASSERT_EQUAL (mFreePoolCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBypassInfoCacheFullReturnsUncachedResult (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN       Index;
  BOOLEAN     BypassNeeded;
  EFI_STATUS  Status;

  (VOID)Context;

  Status = InitBypassVendorIdFromDtb ();
  UT_ASSERT_NOT_EFI_ERROR (Status);

  for (Index = 0; Index < ARRAY_SIZE (mBypassInfo); Index++) {
    mBypassInfo[Index].Handle       = (EFI_HANDLE)(UINTN)(0x2000 + Index);
    mBypassInfo[Index].BypassNeeded = FALSE;
  }

  mBypassInfoCount = ARRAY_SIZE (mBypassInfo);
  BypassNeeded     = CheckForBypassVendorId (TEST_DEVICE_HANDLE);

  UT_ASSERT_TRUE (BypassNeeded);
  UT_ASSERT_EQUAL (mBypassInfoCount, ARRAY_SIZE (mBypassInfo));
  UT_ASSERT_TRUE (mBypassInfoCacheFullLogged);
  UT_ASSERT_EQUAL (mHandleProtocolCount, 2);
  UT_ASSERT_EQUAL (mLocateDevicePathCount, 1);

  BypassNeeded = CheckForBypassVendorId (TEST_DEVICE_HANDLE);

  UT_ASSERT_TRUE (BypassNeeded);
  UT_ASSERT_EQUAL (mBypassInfoCount, ARRAY_SIZE (mBypassInfo));
  UT_ASSERT_TRUE (mBypassInfoCacheFullLogged);
  UT_ASSERT_EQUAL (mHandleProtocolCount, 4);
  UT_ASSERT_EQUAL (mLocateDevicePathCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
VOID
AddSmmuLibTests (
  IN UNIT_TEST_SUITE_HANDLE  Suite
  )
{
  AddTestCase (
    Suite,
    "Multiple bypass vendor IDs match second cell",
    "MultipleBypassVendorIds",
    TestMultipleBypassVendorIdsMatchSecondCell,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Missing bypass vendor ID property fails closed",
    "MissingBypassVendorIdProperty",
    TestMissingBypassVendorIdPropertyFailsClosed,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Malformed bypass vendor ID property fails closed",
    "MalformedBypassVendorIdProperty",
    TestMalformedBypassVendorIdPropertyFailsClosed,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Invalid bypass vendor IDs are ignored",
    "InvalidBypassVendorIdsIgnored",
    TestInvalidBypassVendorIdsIgnored,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Bypass vendor ID allocation failure retries",
    "BypassVendorIdAllocationFailureRetries",
    TestBypassVendorIdAllocationFailureRetries,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Bypass vendor ID node error retries",
    "BypassVendorIdNodeErrorRetries",
    TestBypassVendorIdNodeErrorFailsClosed,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Bypass vendor ID property error retries",
    "BypassVendorIdPropertyErrorRetries",
    TestBypassVendorIdPropertyErrorFailsClosed,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Source ID init allocation failure falls back to translate",
    "GetSourceIdAllocationFailureFallsBackTranslate",
    TestGetSourceIdAllocationFailureFallsBackTranslate,
    TestSetup,
    TestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Full bypass info cache returns uncached result",
    "BypassInfoCacheFull",
    TestBypassInfoCacheFullReturnsUncachedResult,
    TestSetup,
    TestTeardown,
    NULL
    );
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

  Status = CreateUnitTestSuite (&Suite, Framework, "DTB bypass vendor IDs", "SmmuLib.DtbBypassVendorIds", NULL, NULL);
  if (EFI_ERROR (Status)) {
    goto Exit;
  }

  AddSmmuLibTests (Suite);

Exit:
  if (!EFI_ERROR (Status)) {
    Status = RunAllTestSuites (Framework);
  }

  if (Framework != NULL) {
    FreeUnitTestFramework (Framework);
  }

  return Status;
}

int
main (
  void
  )
{
  return (int)UefiTestMain ();
}
