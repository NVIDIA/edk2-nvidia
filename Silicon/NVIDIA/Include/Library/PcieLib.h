/** @file

  Pcie Library header

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __PCIE_LIB_H__
#define __PCIE_LIB_H__

#include <Uefi.h>

#include <Protocol/PciIo.h>

#define PCIE_UNUSED_BAR  MAX_UINT64

#define PCI_EXPRESS_EXTENDED_CAPABILITY_DESIGNATED_VENDOR_SPECIFIC_VER1  0x1

// PCI Express Base Specification Revision 6.0
// 7.5.1.2.1 Base Address Registers (Offset 10h - 24h)
#define PCIE_MAX_TYPE0_BARS  6
#define PCIE_MAX_TYPE1_BARS  2

#define PCIE_BAR_MEMORY_SPACE_INDICATOR_MEM  0x0
#define PCIE_BAR_MEMORY_SPACE_INDICATOR_IO   0x1

#define PCIE_BAR_MEMORY_TYPE_32BIT  0x0
#define PCIE_BAR_MEMORY_TYPE_64BIT  0x2

typedef union {
  struct {
    UINT32    MemorySpaceIndicator : 1;
    UINT32    MemoryType           : 2;
    UINT32    Prefetchable         : 1;
    UINT32    Addr31_4             : 28;
  } MemBits;
  struct {
    UINT32    MemorySpaceIndicator : 1;
    UINT32    Reserved_0           : 1;
    UINT32    Addr31_2             : 30;
  } IoBits;
  UINT32    Uint32;
} PCIE_BAR_REGISTER;

//
// Functions that deal with PCI
//

/**
  Read the PCI header type field.

  @param[in] PciIo        Pci Io Protocol.
  @param[out] HeaderType  The header type.

  @retval EFI_SUCCESS            The header type was read successfully.
  @retval EFI_INVALID_PARAMETER  PciIo or HeaderType is NULL.
  @retval Other                  The header type could not be read.

**/
EFI_STATUS
EFIAPI
PcieLibGetHeaderType (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT UINT8               *HeaderType
  );

/**
  Check if the PCI header type matches the given type.

  @param[in] PciIo       Pci Io Protocol.
  @param[in] HeaderType  The header type to check for.

  @retval TRUE   Header is of the given type.
  @retval FALSE  Header is not of the given type, or could not be read.

**/
BOOLEAN
PcieLibIsHeaderType (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT8                HeaderType
  );

/**
  Read the PCI header BARs.

  Pass in an array of UINT64s to hold the BARs.
  Indexes into the array correspond to the BAR at 0x10, 0x14, 0x18, etc.
  Each index will be populated with one of:
  - PCIE_UNUSED_BAR
  - The 32-bit BAR at that offset
  - The 64-bit BAR at that offset, with the next index populated with PCIE_UNUSED_BAR
    because that offset was used for the upper bits of the previous BAR.

  Note: If bit 0 is set in the output, it indicates the BAR is in IO space.

  @param[in] PciIo     Pci Io Protocol.
  @param[in] MaxBars   On input, pointer to the number of BARs to read. On output,
                       the number of BARs read.
  @param[out] Bars     The Buffer to hold the BARs.

  @retval EFI_SUCCESS            The bars were read successfully.
  @retval EFI_INVALID_PARAMETER  PciIo or Bars is NULL.
  @retval Other                  The bars could not be read.

**/
EFI_STATUS
EFIAPI
PcieLibReadBars (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               *MaxBars,
  OUT UINT64              *Bars
  );

/**
  Read the PCI class code field into the supplied array.

  @param[in] PciIo   Pci Io Protocol.
  @param[out] Class  Pointer to the class code array to populate.

  @retval EFI_SUCCESS  The header type was read successfully.
  @retval Other        The header type could not be read.

**/
EFI_STATUS
EFIAPI
PcieLibGetClassCode (
  IN  EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT UINT8 (*Class)[3]
  );

/**
  Check if the PCI class code matches the given class code.

  @param[in] PciIo  Pci Io Protocol.
  @param[in] Class  Pointer to the class code array to check against.

  @retval TRUE   Class code matches.
  @retval FALSE  Class code does not match, could not be read, or an input is NULL.

**/
BOOLEAN
PcieLibIsClassCode (
  IN  EFI_PCI_IO_PROTOCOL  *PciIo,
  IN  CONST UINT8 (*Class)[3]
  );

/**
 * Adapted from PciCommand.c
  Check if capability is supported.

  @param[in] PciIo  Pci Io Protocol

  @retval TRUE   Capability supported.
  @retval FALSE  Capability not supported or could not be read.

**/
BOOLEAN
PcieLibCapabilitySupport (
  IN EFI_PCI_IO_PROTOCOL  *PciIo
  );

/**
  Get the offset of the next PCI capability matching the given capability ID.

  When searching for multiple capabilities of the same ID, pass in the NextCap
  offset from the previous call as the starting offset.

  @param[in] PciIo      Pci Io Protocol.
  @param[in] CapId      The capability ID to locate.
  @param[inout] Offset  Starting offset on entry, found offset on success.
  @param[out] NextCap   Offset to the next capability.

  @retval EFI_SUCCESS            Successfully located capability register block.
  @retval EFI_UNSUPPORTED        Pci device does not support capability.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or Offset is NULL
  @retval EFI_NOT_FOUND          Pci device support but can not find capability register block.

**/
EFI_STATUS
PcieLibLocatePciCapability (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT8                CapId,
  IN OUT UINT8            *Offset,
  OUT UINT8               *NextCap OPTIONAL
  );

/**
  Get the offset of the next PCI capability matching the given capability ID,
  using Cfg space MMIO rather than PciIo protocol.

  When searching for multiple capabilities of the same ID, pass in the NextCap
  offset from the previous call as the starting offset.

  @param[in] CfgBase    Config space base address.
  @param[in] CapId      The capability ID to locate.
  @param[inout] Offset  Starting offset on entry, found offset on success.
  @param[out] NextCap   Offset to the next capability.

  @retval EFI_SUCCESS            Successfully located capability register block.
  @retval EFI_UNSUPPORTED        Pci device does not support capability.
  @retval EFI_INVALID_PARAMETER  CfgBase is 0 or Offset is NULL
  @retval EFI_NOT_FOUND          Pci device support but can not find capability register block.

**/
EFI_STATUS
PcieLibLocatePciCapabilityViaConfig (
  IN UINT64     CfgBase,
  IN UINT8      CapId,
  IN OUT UINT8  *Offset,
  OUT UINT8     *NextCap OPTIONAL
  );

/**
  Get the Device Port Type of the Pcie device.

  @param[in] PciIo            Pci Io Protocol.
  @param[out] DevicePortType  The Device Port Type.

  @retval EFI_SUCCESS            Successfully read Device Port Type.
  @retval EFI_UNSUPPORTED        Pci device does not support capability.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or DevicePortType is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
PcieLibGetDevicePortType (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT UINT8               *DevicePortType
  );

/**
  Get the Link Port Number of the Pcie device.

  @param[in] PciIo            Pci Io Protocol.
  @param[out] LinkPortNumber  The Link Port Number.

  @retval EFI_SUCCESS            Successfully read Link Port Number.
  @retval EFI_UNSUPPORTED        Pci device does not support capability.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or LinkPortNumber is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
PcieLibGetLinkPortNumber (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT UINT8               *LinkPortNumber
  );

//
// Functions that deal with PCIE
//

/**
  Get the offset of the next PCIE capability matching the given capability ID.

  When searching for multiple capabilities of the same ID, pass in the NextCap
  offset from the previous call as the starting offset.

  @param[in] PciIo      Pci Io Protocol.
  @param[in] CapId      The capability ID to locate.
  @param[inout] Offset  Starting offset on entry, found offset on success.
  @param[out] Version   Version of the capability.
  @param[out] NextCap   Offset to the next capability.

  @retval EFI_SUCCESS            Successfully located capability register block.
  @retval EFI_UNSUPPORTED        Pcie device does not support capability.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND          Pcie device support but can not find register block.

**/
EFI_STATUS
EFIAPI
PcieLibLocatePciExpressCapability (
  IN     EFI_PCI_IO_PROTOCOL  *PciIo,
  IN     UINT16               CapId,
  IN OUT UINT32               *Offset,
  OUT UINT8                   *Version OPTIONAL,
  OUT UINT32                  *NextCap OPTIONAL
  );

#endif // __PCIE_LIB_H__
