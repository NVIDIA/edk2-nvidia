/** @file

  Host-based unit tests for PcieGenericControllerDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdlib.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <IndustryStandard/Pci.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DevicePathLib.h>
#include <Library/FdtLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PciHostBridgeLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/ConfigurationManagerTokenProtocol.h>
#include <Protocol/DeviceTreeNode.h>
#include <Protocol/PciRootBridgeIo.h>

#define UNIT_TEST_NAME      "PcieGenericControllerDxe Unit Tests"
#define UNIT_TEST_VERSION   "1.0"
#define TEST_DRIVER_HANDLE  ((EFI_HANDLE)(UINTN)0x11110000)
#define TEST_CONTROLLER     ((EFI_HANDLE)(UINTN)0x22220000)
#define TEST_FDT_BASE       ((VOID *)(UINTN)0x33330000)
#define TEST_NODE_OFFSET    0x44
#define TEST_PARENT_OFFSET  0x22
#define TEST_ECAM_BASE      0x80000000ULL
#define TEST_ECAM_SIZE      SIZE_1MB
#define TEST_SEGMENT        7

VOID *
EFIAPI
UnitTestAllocateZeroPool (
  IN UINTN  AllocationSize
  );

VOID
EFIAPI
UnitTestFreePool (
  IN VOID  *Buffer
  );

#define MDEPKG_NDEBUG
#define AllocateZeroPool  UnitTestAllocateZeroPool
#define FreePool          UnitTestFreePool
#undef STATIC
#define STATIC
#include "../PcieGenericControllerDxe.c"
#undef STATIC
#define STATIC  static
#undef FreePool
#undef AllocateZeroPool

STATIC NVIDIA_DEVICE_TREE_NODE_PROTOCOL                  mDeviceTreeNode;
STATIC NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL       mTokenProtocol;
STATIC EFI_STATUS                                        mLocateProtocolStatus;
STATIC EFI_STATUS                                        mRegisterStatus;
STATIC EFI_STATUS                                        mSegmentStatus;
STATIC EFI_STATUS                                        mBusRangeStatus;
STATIC EFI_STATUS                                        mRangesStatus;
STATIC EFI_STATUS                                        mInterruptMapStatus;
STATIC EFI_STATUS                                        mHandleProtocolStatus;
STATIC EFI_STATUS                                        mInstallStatus;
STATIC UINT32                                            mSegmentNumber;
STATIC NVIDIA_DEVICE_TREE_REGISTER_DATA                  mRegisterData[1];
STATIC UINT32                                            mBusRangeProperty[2];
STATIC UINT32                                            mRangesProperty[7 * 3];
STATIC UINT32                                            mRangesPropertySize;
STATIC INT32                                             mAddressCells;
STATIC INT32                                             mPciAddressCells;
STATIC INT32                                             mSizeCells;
STATIC UINTN                                             mLocateProtocolCallCount;
STATIC UINTN                                             mRegisterCallCount;
STATIC UINTN                                             mSegmentCallCount;
STATIC UINTN                                             mBusRangeCallCount;
STATIC UINTN                                             mRangesCallCount;
STATIC UINTN                                             mInterruptMapCallCount;
STATIC UINTN                                             mHandleProtocolCallCount;
STATIC UINTN                                             mInstallCallCount;
STATIC UINTN                                             mAppendDevicePathCallCount;
STATIC EFI_DEVICE_PATH_PROTOCOL                          mParentDevicePath;
STATIC EFI_DEVICE_PATH_PROTOCOL                          mAppendedDevicePath;
STATIC PCI_ROOT_BRIDGE                                   *mInstalledRootBridge;
STATIC NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  *mInstalledConfigIo;
STATIC LEGACY_CM_PROTOCOL_OBJECT                         *mInstalledRepoInfo;
STATIC CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO              *mInstalledConfigSpaceInfo;
STATIC UINTN                                             mAllocateZeroPoolCallCount;
STATIC UINTN                                             mFreePoolCallCount;
STATIC UINTN                                             mAllocationLimit;
STATIC VOID                                              *mAllocatedBuffers[32];
STATIC UINTN                                             mAllocatedBufferCount;
STATIC CM_OBJECT_TOKEN                                   mNextToken;
STATIC UINTN                                             mAllocateTokensCallCount;
STATIC UINTN                                             mMmioRead8Count;
STATIC UINTN                                             mMmioRead16Count;
STATIC UINTN                                             mMmioRead32Count;
STATIC UINTN                                             mMmioWrite32Count;
STATIC UINTN                                             mLastMmioAddress;
STATIC UINT32                                            mLastMmioWrite32;
STATIC UINT8                                             mMmioRead8Value;
STATIC UINT16                                            mMmioRead16Value;
STATIC UINT32                                            mMmioRead32Value;

VOID *
EFIAPI
UnitTestAllocateZeroPool (
  IN UINTN  AllocationSize
  )
{
  VOID  *Buffer;

  mAllocateZeroPoolCallCount++;
  if (mAllocationLimit == 0) {
    return NULL;
  }

  mAllocationLimit--;
  Buffer = calloc (1, AllocationSize);
  assert_non_null (Buffer);

  assert_true (mAllocatedBufferCount < ARRAY_SIZE (mAllocatedBuffers));
  mAllocatedBuffers[mAllocatedBufferCount++] = Buffer;

  return Buffer;
}

VOID
EFIAPI
UnitTestFreePool (
  IN VOID  *Buffer
  )
{
  UINTN  Index;

  mFreePoolCallCount++;
  for (Index = 0; Index < mAllocatedBufferCount; Index++) {
    if (mAllocatedBuffers[Index] == Buffer) {
      free (Buffer);
      mAllocatedBuffers[Index] = NULL;
      return;
    }
  }
}

STATIC
VOID
SetRangeEntry (
  IN UINTN   Index,
  IN UINT32  Flags,
  IN UINT64  DeviceAddress,
  IN UINT64  HostAddress,
  IN UINT64  Size
  )
{
  UINT32  *Entry;

  Entry    = &mRangesProperty[Index * 7];
  Entry[0] = SwapBytes32 (Flags);
  Entry[1] = SwapBytes32 ((UINT32)(DeviceAddress >> 32));
  Entry[2] = SwapBytes32 ((UINT32)DeviceAddress);
  Entry[3] = SwapBytes32 ((UINT32)(HostAddress >> 32));
  Entry[4] = SwapBytes32 ((UINT32)HostAddress);
  Entry[5] = SwapBytes32 ((UINT32)(Size >> 32));
  Entry[6] = SwapBytes32 ((UINT32)Size);
}

STATIC
UINT64
BuildPciAddress (
  IN UINT8   Bus,
  IN UINT8   Device,
  IN UINT8   Function,
  IN UINT16  Register
  )
{
  EFI_PCI_ROOT_BRIDGE_IO_PROTOCOL_PCI_ADDRESS  PciAddress;
  UINT64                                       Address;

  ZeroMem (&PciAddress, sizeof (PciAddress));
  PciAddress.Bus      = Bus;
  PciAddress.Device   = Device;
  PciAddress.Function = Function;
  if (Register < 256) {
    PciAddress.Register = (UINT8)Register;
  } else {
    PciAddress.ExtendedRegister = Register;
  }

  CopyMem (&Address, &PciAddress, sizeof (Address));

  return Address;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  UINTN  Index;

  for (Index = 0; Index < mAllocatedBufferCount; Index++) {
    if (mAllocatedBuffers[Index] != NULL) {
      free (mAllocatedBuffers[Index]);
      mAllocatedBuffers[Index] = NULL;
    }
  }

  ZeroMem (&mDeviceTreeNode, sizeof (mDeviceTreeNode));
  ZeroMem (&mTokenProtocol, sizeof (mTokenProtocol));
  ZeroMem (&mRegisterData, sizeof (mRegisterData));
  ZeroMem (&mBusRangeProperty, sizeof (mBusRangeProperty));
  ZeroMem (&mRangesProperty, sizeof (mRangesProperty));
  ZeroMem (&mParentDevicePath, sizeof (mParentDevicePath));
  ZeroMem (&mAppendedDevicePath, sizeof (mAppendedDevicePath));
  ZeroMem (mAllocatedBuffers, sizeof (mAllocatedBuffers));

  mDeviceTreeNode.DeviceTreeBase = TEST_FDT_BASE;
  mDeviceTreeNode.NodeOffset     = TEST_NODE_OFFSET;
  mRegisterData[0].BaseAddress   = TEST_ECAM_BASE;
  mRegisterData[0].Size          = TEST_ECAM_SIZE;
  mBusRangeProperty[0]           = SwapBytes32 (1);
  mBusRangeProperty[1]           = SwapBytes32 (8);
  mLocateProtocolStatus          = EFI_SUCCESS;
  mRegisterStatus                = EFI_SUCCESS;
  mSegmentStatus                 = EFI_SUCCESS;
  mBusRangeStatus                = EFI_SUCCESS;
  mRangesStatus                  = EFI_SUCCESS;
  mInterruptMapStatus            = EFI_SUCCESS;
  mHandleProtocolStatus          = EFI_SUCCESS;
  mInstallStatus                 = EFI_SUCCESS;
  mSegmentNumber                 = TEST_SEGMENT;
  mRangesPropertySize            = 0;
  mAddressCells                  = 2;
  mPciAddressCells               = 3;
  mSizeCells                     = 2;
  mLocateProtocolCallCount       = 0;
  mRegisterCallCount             = 0;
  mSegmentCallCount              = 0;
  mBusRangeCallCount             = 0;
  mRangesCallCount               = 0;
  mInterruptMapCallCount         = 0;
  mHandleProtocolCallCount       = 0;
  mInstallCallCount              = 0;
  mAppendDevicePathCallCount     = 0;
  mInstalledRootBridge           = NULL;
  mInstalledConfigIo             = NULL;
  mInstalledRepoInfo             = NULL;
  mInstalledConfigSpaceInfo      = NULL;
  mAllocateZeroPoolCallCount     = 0;
  mFreePoolCallCount             = 0;
  mAllocationLimit               = MAX_UINTN;
  mAllocatedBufferCount          = 0;
  mNextToken                     = 0x100;
  mAllocateTokensCallCount       = 0;
  mMmioRead8Count                = 0;
  mMmioRead16Count               = 0;
  mMmioRead32Count               = 0;
  mMmioWrite32Count              = 0;
  mLastMmioAddress               = 0;
  mLastMmioWrite32               = 0;
  mMmioRead8Value                = 0x5A;
  mMmioRead16Value               = 0xA55A;
  mMmioRead32Value               = 0xA5A55A5A;

  SetRangeEntry (
    0,
    PCIE_DEVICETREE_SPACE_MEM32,
    0x40000000ULL,
    0x80000000ULL,
    0x100000ULL
    );
  mRangesPropertySize = 7 * sizeof (UINT32);
}

STATIC
EFI_STATUS
EFIAPI
UnitTestAllocateTokens (
  NVIDIA_CONFIGURATION_MANAGER_TOKEN_PROTOCOL  *This,
  UINT32                                       TokenCount,
  CM_OBJECT_TOKEN                              **TokenMap
  )
{
  UINT32           Index;
  CM_OBJECT_TOKEN  *Tokens;

  mAllocateTokensCallCount++;
  assert_non_null (TokenMap);

  Tokens = UnitTestAllocateZeroPool (TokenCount * sizeof (*Tokens));
  if (Tokens == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  for (Index = 0; Index < TokenCount; Index++) {
    Tokens[Index] = mNextToken++;
  }

  *TokenMap = Tokens;

  return EFI_SUCCESS;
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
  assert_true (CompareGuid (Protocol, &gNVIDIAConfigurationManagerTokenProtocolGuid));
  assert_non_null (Interface);

  if (EFI_ERROR (mLocateProtocolStatus)) {
    return mLocateProtocolStatus;
  }

  mTokenProtocol.AllocateTokens = UnitTestAllocateTokens;
  *Interface                    = &mTokenProtocol;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
DeviceTreeGetRegisters (
  IN INT32                              NodeOffset,
  OUT NVIDIA_DEVICE_TREE_REGISTER_DATA  *RegisterArray OPTIONAL,
  IN OUT UINT32                         *NumberOfRegisters
  )
{
  mRegisterCallCount++;
  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);
  assert_non_null (NumberOfRegisters);

  if (EFI_ERROR (mRegisterStatus)) {
    return mRegisterStatus;
  }

  assert_non_null (RegisterArray);
  assert_true (*NumberOfRegisters >= ARRAY_SIZE (mRegisterData));
  CopyMem (RegisterArray, mRegisterData, sizeof (mRegisterData));
  *NumberOfRegisters = ARRAY_SIZE (mRegisterData);

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodePropertyValue32 (
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Property,
  OUT UINT32       *PropertyValue
  )
{
  mSegmentCallCount++;
  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);
  assert_string_equal (Property, "linux,pci-domain");
  assert_non_null (PropertyValue);

  if (EFI_ERROR (mSegmentStatus)) {
    return mSegmentStatus;
  }

  *PropertyValue = mSegmentNumber;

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
  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);

  if (AsciiStrCmp (Property, "bus-range") == 0) {
    mBusRangeCallCount++;
    if (EFI_ERROR (mBusRangeStatus)) {
      return mBusRangeStatus;
    }

    if (PropertyData != NULL) {
      *PropertyData = mBusRangeProperty;
    }

    if (PropertySize != NULL) {
      *PropertySize = sizeof (mBusRangeProperty);
    }

    return EFI_SUCCESS;
  }

  assert_string_equal (Property, "ranges");
  mRangesCallCount++;
  if (EFI_ERROR (mRangesStatus)) {
    return mRangesStatus;
  }

  if (PropertyData != NULL) {
    *PropertyData = mRangesProperty;
  }

  if (PropertySize != NULL) {
    *PropertySize = mRangesPropertySize;
  }

  return EFI_SUCCESS;
}

INT32
EFIAPI
FdtParentOffset (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);

  return TEST_PARENT_OFFSET;
}

INT32
EFIAPI
FdtAddressCells (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  assert_ptr_equal (Fdt, TEST_FDT_BASE);

  if (NodeOffset == TEST_PARENT_OFFSET) {
    return mAddressCells;
  }

  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);
  return mPciAddressCells;
}

INT32
EFIAPI
FdtSizeCells (
  IN CONST VOID  *Fdt,
  IN INT32       NodeOffset
  )
{
  assert_ptr_equal (Fdt, TEST_FDT_BASE);
  assert_int_equal (NodeOffset, TEST_PARENT_OFFSET);

  return mSizeCells;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestHandleProtocol (
  IN  EFI_HANDLE  UserHandle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  mHandleProtocolCallCount++;
  assert_ptr_equal (UserHandle, TEST_CONTROLLER);
  assert_true (CompareGuid (Protocol, &gEfiDevicePathProtocolGuid));
  assert_non_null (Interface);

  if (EFI_ERROR (mHandleProtocolStatus)) {
    return mHandleProtocolStatus;
  }

  *Interface = &mParentDevicePath;

  return EFI_SUCCESS;
}

EFI_DEVICE_PATH_PROTOCOL *
EFIAPI
AppendDevicePathNode (
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *DevicePath OPTIONAL,
  IN CONST EFI_DEVICE_PATH_PROTOCOL  *DevicePathNode OPTIONAL
  )
{
  mAppendDevicePathCallCount++;
  assert_ptr_equal (DevicePath, &mParentDevicePath);
  assert_non_null (DevicePathNode);

  return &mAppendedDevicePath;
}

EFI_STATUS
EFIAPI
DeviceTreeGetInterruptMap (
  IN INT32                                   NodeOffset,
  OUT NVIDIA_DEVICE_TREE_INTERRUPT_MAP_DATA  *InterruptMapArray OPTIONAL,
  IN OUT UINT32                              *NumberOfMaps
  )
{
  UINT32  Index;

  mInterruptMapCallCount++;
  assert_int_equal (NodeOffset, TEST_NODE_OFFSET);
  assert_non_null (InterruptMapArray);
  assert_non_null (NumberOfMaps);

  if (EFI_ERROR (mInterruptMapStatus)) {
    return mInterruptMapStatus;
  }

  assert_true (*NumberOfMaps >= PCIE_NUMBER_OF_INTERRUPT_MAP);
  for (Index = 0; Index < PCIE_NUMBER_OF_INTERRUPT_MAP; Index++) {
    InterruptMapArray[Index].ChildInterrupt.Interrupt  = Index + 1;
    InterruptMapArray[Index].ParentInterrupt.Type      = INTERRUPT_SPI_TYPE;
    InterruptMapArray[Index].ParentInterrupt.Interrupt = 40 + Index;
    InterruptMapArray[Index].ParentInterrupt.Flag      = INTERRUPT_HI_LEVEL;
  }

  *NumberOfMaps = PCIE_NUMBER_OF_INTERRUPT_MAP;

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

  mInstallCallCount++;
  assert_non_null (Handle);

  VA_START (Args, Handle);
  while ((Protocol = VA_ARG (Args, EFI_GUID *)) != NULL) {
    Interface = VA_ARG (Args, VOID *);
    if (CompareGuid (Protocol, &gNVIDIAPciHostBridgeProtocolGuid)) {
      mInstalledRootBridge = (PCI_ROOT_BRIDGE *)Interface;
    } else if (CompareGuid (Protocol, &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid)) {
      mInstalledConfigIo = (NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL *)Interface;
    } else if (CompareGuid (Protocol, &gNVIDIAConfigurationManagerDataObjectGuid)) {
      mInstalledRepoInfo = (LEGACY_CM_PROTOCOL_OBJECT *)Interface;
    } else if (CompareGuid (Protocol, &gNVIDIAPciConfigurationDataProtocolGuid)) {
      mInstalledConfigSpaceInfo = (CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO *)Interface;
    } else {
      assert_true (CompareGuid (Protocol, &gNVIDIAPcieGenericControllerInitCompleteProtocolGuid));
      assert_null (Interface);
    }
  }

  VA_END (Args);

  return mInstallStatus;
}

UINT8
EFIAPI
MmioRead8 (
  IN UINTN  Address
  )
{
  mMmioRead8Count++;
  mLastMmioAddress = Address;

  return mMmioRead8Value;
}

UINT16
EFIAPI
MmioRead16 (
  IN UINTN  Address
  )
{
  mMmioRead16Count++;
  mLastMmioAddress = Address;

  return mMmioRead16Value;
}

UINT32
EFIAPI
MmioRead32 (
  IN UINTN  Address
  )
{
  mMmioRead32Count++;
  mLastMmioAddress = Address;

  return mMmioRead32Value;
}

UINT32
EFIAPI
MmioWrite32 (
  IN UINTN   Address,
  IN UINT32  Value
  )
{
  mMmioWrite32Count++;
  mLastMmioAddress = Address;
  mLastMmioWrite32 = Value;

  return Value;
}

STATIC
VOID
InitTestBootServices (
  VOID
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  UefiBootServicesTableInit ();
  gBS->LocateProtocol                    = UnitTestLocateProtocol;
  gBS->HandleProtocol                    = UnitTestHandleProtocol;
  gBS->InstallMultipleProtocolInterfaces = UnitTestInstallMultipleProtocolInterfaces;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
PcieGenericControllerUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  InitTestBootServices ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
PcieGenericControllerUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Index;

  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  for (Index = 0; Index < mAllocatedBufferCount; Index++) {
    if (mAllocatedBuffers[Index] != NULL) {
      free (mAllocatedBuffers[Index]);
      mAllocatedBuffers[Index] = NULL;
    }
  }
}

STATIC
VOID
InitPrivate (
  OUT PCIE_CONTROLLER_PRIVATE  *Private
  )
{
  ZeroMem (Private, sizeof (*Private));
  Private->Signature                                  = PCIE_CONTROLLER_SIGNATURE;
  Private->EcamBase                                   = TEST_ECAM_BASE;
  Private->PcieRootBridgeConfigurationIo.Read         = PcieConfigurationRead;
  Private->PcieRootBridgeConfigurationIo.Write        = PcieConfigurationWrite;
  Private->PcieRootBridgeConfigurationIo.MinBusNumber = 1;
  Private->PcieRootBridgeConfigurationIo.MaxBusNumber = 8;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigAccessRejectsInvalidParameters (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PCIE_CONTROLLER_PRIVATE  Private;
  UINT32                   Buffer;
  UINT64                   Address;

  InitPrivate (&Private);
  Address = BuildPciAddress (2, 0, 0, 0);

  UT_ASSERT_STATUS_EQUAL (
    Private.PcieRootBridgeConfigurationIo.Read (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint32,
                                            Address,
                                            NULL
                                            ),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_STATUS_EQUAL (
    Private.PcieRootBridgeConfigurationIo.Read (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthMaximum,
                                            Address,
                                            &Buffer
                                            ),
    EFI_INVALID_PARAMETER
    );

  Address = BuildPciAddress (2, 0, 0, SIZE_4KB);
  UT_ASSERT_STATUS_EQUAL (
    Private.PcieRootBridgeConfigurationIo.Read (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint32,
                                            Address,
                                            &Buffer
                                            ),
    EFI_INVALID_PARAMETER
    );

  Address = BuildPciAddress (2, 0, 0, SIZE_4KB - 1);
  UT_ASSERT_STATUS_EQUAL (
    Private.PcieRootBridgeConfigurationIo.Read (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint32,
                                            Address,
                                            &Buffer
                                            ),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_EQUAL (mMmioRead32Count, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigAccessFiltersRootPortDeviceNumbers (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PCIE_CONTROLLER_PRIVATE  Private;
  UINT32                   Buffer;
  UINT64                   Address;

  InitPrivate (&Private);
  Address = BuildPciAddress (1, 1, 0, 0);
  Buffer  = 0;
  UT_ASSERT_NOT_EFI_ERROR (
    Private.PcieRootBridgeConfigurationIo.Read (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint32,
                                            Address,
                                            &Buffer
                                            )
    );
  UT_ASSERT_EQUAL (Buffer, MAX_UINT32);
  UT_ASSERT_EQUAL (mMmioRead32Count, 0);

  Address = BuildPciAddress (2, 1, 0, 0);
  Buffer  = 0x12345678;
  UT_ASSERT_NOT_EFI_ERROR (
    Private.PcieRootBridgeConfigurationIo.Write (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint32,
                                            Address,
                                            &Buffer
                                            )
    );
  UT_ASSERT_EQUAL (mMmioWrite32Count, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigAccessUsesEcamForReadsAndWrites (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PCIE_CONTROLLER_PRIVATE  Private;
  UINT8                    Buffer8;
  UINT16                   Buffer16;
  UINT32                   Buffer32;
  UINT64                   Address;
  UINTN                    ConfigAddress;

  InitPrivate (&Private);
  Address       = BuildPciAddress (3, 2, 1, 4);
  ConfigAddress = TEST_ECAM_BASE + (3 << 20) + (2 << 15) + (1 << 12) + 4;

  UT_ASSERT_NOT_EFI_ERROR (
    Private.PcieRootBridgeConfigurationIo.Read (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint8,
                                            Address,
                                            &Buffer8
                                            )
    );
  UT_ASSERT_EQUAL (Buffer8, mMmioRead8Value);
  UT_ASSERT_EQUAL (mLastMmioAddress, ConfigAddress);

  UT_ASSERT_NOT_EFI_ERROR (
    Private.PcieRootBridgeConfigurationIo.Read (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint16,
                                            Address,
                                            &Buffer16
                                            )
    );
  UT_ASSERT_EQUAL (Buffer16, mMmioRead16Value);

  UT_ASSERT_NOT_EFI_ERROR (
    Private.PcieRootBridgeConfigurationIo.Read (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint32,
                                            Address,
                                            &Buffer32
                                            )
    );
  UT_ASSERT_EQUAL (Buffer32, mMmioRead32Value);

  Address          = BuildPciAddress (3, 2, 1, 5);
  ConfigAddress    = TEST_ECAM_BASE + (3 << 20) + (2 << 15) + (1 << 12) + 4;
  mMmioRead32Value = 0x11223344;
  Buffer8          = 0xAA;
  UT_ASSERT_NOT_EFI_ERROR (
    Private.PcieRootBridgeConfigurationIo.Write (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint8,
                                            Address,
                                            &Buffer8
                                            )
    );
  UT_ASSERT_EQUAL (mLastMmioAddress, ConfigAddress);
  UT_ASSERT_EQUAL (mLastMmioWrite32, 0x1122AA44);

  Address          = BuildPciAddress (3, 2, 1, 6);
  mMmioRead32Value = 0x11223344;
  Buffer16         = 0xBEEF;
  UT_ASSERT_NOT_EFI_ERROR (
    Private.PcieRootBridgeConfigurationIo.Write (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint16,
                                            Address,
                                            &Buffer16
                                            )
    );
  UT_ASSERT_EQUAL (mLastMmioWrite32, 0xBEEF3344);

  Address  = BuildPciAddress (3, 2, 1, 8);
  Buffer32 = 0xDEADBEEF;
  UT_ASSERT_NOT_EFI_ERROR (
    Private.PcieRootBridgeConfigurationIo.Write (
                                            &Private.PcieRootBridgeConfigurationIo,
                                            NvidiaPciWidthUint32,
                                            Address,
                                            &Buffer32
                                            )
    );
  UT_ASSERT_EQUAL (mLastMmioWrite32, Buffer32);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDriverBindingStartInstallsRootBridgeData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = DeviceDiscoveryNotify (
             DeviceDiscoveryDriverBindingStart,
             TEST_DRIVER_HANDLE,
             TEST_CONTROLLER,
             &mDeviceTreeNode
             );

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mRegisterCallCount, 1);
  UT_ASSERT_EQUAL (mSegmentCallCount, 1);
  UT_ASSERT_EQUAL (mBusRangeCallCount, 1);
  UT_ASSERT_EQUAL (mRangesCallCount, 1);
  UT_ASSERT_EQUAL (mHandleProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInterruptMapCallCount, 1);
  UT_ASSERT_EQUAL (mInstallCallCount, 1);
  UT_ASSERT_EQUAL (mAppendDevicePathCallCount, 1);
  UT_ASSERT_NOT_NULL (mInstalledRootBridge);
  UT_ASSERT_NOT_NULL (mInstalledConfigIo);
  UT_ASSERT_NOT_NULL (mInstalledRepoInfo);
  UT_ASSERT_NOT_NULL (mInstalledConfigSpaceInfo);
  UT_ASSERT_EQUAL (mInstalledRootBridge->Segment, TEST_SEGMENT);
  UT_ASSERT_EQUAL (mInstalledRootBridge->Bus.Base, 1);
  UT_ASSERT_EQUAL (mInstalledRootBridge->Bus.Limit, 8);
  UT_ASSERT_EQUAL (mInstalledRootBridge->Mem.Base, 0x40000000ULL);
  UT_ASSERT_EQUAL (mInstalledRootBridge->Mem.Limit, 0x400FFFFFULL);
  UT_ASSERT_EQUAL (mInstalledRootBridge->Mem.Translation, (UINT64)(0x40000000ULL - 0x80000000ULL));
  UT_ASSERT_EQUAL (mInstalledConfigIo->SegmentNumber, TEST_SEGMENT);
  UT_ASSERT_EQUAL (mInstalledConfigIo->MinBusNumber, 1);
  UT_ASSERT_EQUAL (mInstalledConfigIo->MaxBusNumber, 8);
  UT_ASSERT_EQUAL (mInstalledConfigIo->EcamBase, TEST_ECAM_BASE);
  UT_ASSERT_EQUAL (mInstalledConfigSpaceInfo->BaseAddress, TEST_ECAM_BASE);
  UT_ASSERT_EQUAL (mInstalledConfigSpaceInfo->PciSegmentGroupNumber, TEST_SEGMENT);
  UT_ASSERT_EQUAL (mInstalledConfigSpaceInfo->StartBusNumber, 1);
  UT_ASSERT_EQUAL (mInstalledConfigSpaceInfo->EndBusNumber, 8);
  UT_ASSERT_EQUAL (mAllocateTokensCallCount, 3);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDriverBindingStartUsesDefaultBusRange (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mBusRangeStatus = EFI_NOT_FOUND;
  Status          = DeviceDiscoveryNotify (
                      DeviceDiscoveryDriverBindingStart,
                      TEST_DRIVER_HANDLE,
                      TEST_CONTROLLER,
                      &mDeviceTreeNode
                      );

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mInstalledRootBridge->Bus.Base, 0);
  UT_ASSERT_EQUAL (mInstalledRootBridge->Bus.Limit, 0xFF);
  UT_ASSERT_EQUAL (mInstalledConfigIo->MinBusNumber, 0);
  UT_ASSERT_EQUAL (mInstalledConfigIo->MaxBusNumber, 0xFF);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDriverBindingStartRejectsMalformedDeviceTree (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mLocateProtocolStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER_HANDLE,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);

  ResetTestState ();
  InitTestBootServices ();
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER_HANDLE,
      TEST_CONTROLLER,
      NULL
      ),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mRegisterCallCount, 0);

  ResetTestState ();
  InitTestBootServices ();
  mPciAddressCells = 2;
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER_HANDLE,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  ResetTestState ();
  InitTestBootServices ();
  mRangesPropertySize = sizeof (UINT32);
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER_HANDLE,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  ResetTestState ();
  InitTestBootServices ();
  SetRangeEntry (
    0,
    PCIE_DEVICETREE_SPACE_MEM64 | PCIE_DEVICETREE_PREFETCHABLE,
    0x40000000ULL,
    0x80000000ULL,
    0x100000ULL
    );
  UT_ASSERT_STATUS_EQUAL (
    DeviceDiscoveryNotify (
      DeviceDiscoveryDriverBindingStart,
      TEST_DRIVER_HANDLE,
      TEST_CONTROLLER,
      &mDeviceTreeNode
      ),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEnumerationCompletedInstallsCompletionProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryEnumerationCompleted,
      TEST_DRIVER_HANDLE,
      TEST_CONTROLLER,
      NULL
      )
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 1);

  mInstallStatus = EFI_OUT_OF_RESOURCES;
  UT_ASSERT_NOT_EFI_ERROR (
    DeviceDiscoveryNotify (
      DeviceDiscoveryEnumerationCompleted,
      TEST_DRIVER_HANDLE,
      TEST_CONTROLLER,
      NULL
      )
    );
  UT_ASSERT_EQUAL (mInstallCallCount, 2);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStaticDriverConfiguration (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_TRUE (gDeviceDiscoverDriverConfig.AutoEnableClocks);
  UT_ASSERT_TRUE (gDeviceDiscoverDriverConfig.AutoDeassertReset);
  UT_ASSERT_TRUE (gDeviceDiscoverDriverConfig.AutoDeassertPg);
  UT_ASSERT_TRUE (gDeviceDiscoverDriverConfig.SkipEdkiiNondiscoverableInstall);
  UT_ASSERT_FALSE (gDeviceDiscoverDriverConfig.ThreadedDeviceStart);
  UT_ASSERT_EQUAL (AsciiStrCmp (gDeviceCompatibilityMap[0].Compatibility, "pci-host-ecam-generic"), 0);
  UT_ASSERT_EQUAL ((UINTN)gDeviceCompatibilityMap[0].DeviceType, (UINTN)&gNVIDIANonDiscoverableGenericPcieDeviceGuid);
  UT_ASSERT_EQUAL (
    (UINTN)gDeviceCompatibilityMap[1].Compatibility,
    (UINTN)NULL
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
             "PCIe generic controller",
             "PcieGenericControllerDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Config access rejects invalid parameters", "ConfigInvalid", TestConfigAccessRejectsInvalidParameters, PcieGenericControllerUnitTestSetup, PcieGenericControllerUnitTestTeardown, NULL);
  AddTestCase (Suite, "Config access filters root-port device numbers", "ConfigFilter", TestConfigAccessFiltersRootPortDeviceNumbers, PcieGenericControllerUnitTestSetup, PcieGenericControllerUnitTestTeardown, NULL);
  AddTestCase (Suite, "Config access reads and writes ECAM", "ConfigEcam", TestConfigAccessUsesEcamForReadsAndWrites, PcieGenericControllerUnitTestSetup, PcieGenericControllerUnitTestTeardown, NULL);
  AddTestCase (Suite, "Driver binding start installs root bridge data", "StartSuccess", TestDriverBindingStartInstallsRootBridgeData, PcieGenericControllerUnitTestSetup, PcieGenericControllerUnitTestTeardown, NULL);
  AddTestCase (Suite, "Driver binding start defaults absent bus-range", "StartDefaultBus", TestDriverBindingStartUsesDefaultBusRange, PcieGenericControllerUnitTestSetup, PcieGenericControllerUnitTestTeardown, NULL);
  AddTestCase (Suite, "Driver binding start rejects malformed device tree", "StartMalformedDt", TestDriverBindingStartRejectsMalformedDeviceTree, PcieGenericControllerUnitTestSetup, PcieGenericControllerUnitTestTeardown, NULL);
  AddTestCase (Suite, "Enumeration completion installs completion protocol", "EnumerationComplete", TestEnumerationCompletedInstallsCompletionProtocol, PcieGenericControllerUnitTestSetup, PcieGenericControllerUnitTestTeardown, NULL);
  AddTestCase (Suite, "Static discovery configuration is covered", "StaticConfig", TestStaticDriverConfiguration, PcieGenericControllerUnitTestSetup, PcieGenericControllerUnitTestTeardown, NULL);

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
