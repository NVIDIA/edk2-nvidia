/** @file

  Pcie Library header

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __PCIE_LIB_H__
#define __PCIE_LIB_H__

#include <Uefi.h>

#include <Protocol/PciIo.h>
#include <IndustryStandard/Pci.h>
#define PCIE_UNUSED_BAR  MAX_UINT64

#define PCI_EXPRESS_EXTENDED_CAPABILITY_DESIGNATED_VENDOR_SPECIFIC_VER1  0x1

// PCI Express Base Specification Revision 6.0
// 7.5.1.2.1 Base Address Registers (Offset 10h - 24h)
#define PCIE_MAX_TYPE0_BARS  6
#define PCIE_MAX_TYPE1_BARS  2

#define PCIE_BAR_SPACE_INDICATOR_MEM  0x0
#define PCIE_BAR_SPACE_INDICATOR_IO   0x1

#define PCIE_BAR_MEMORY_TYPE_32BIT  0x0
#define PCIE_BAR_MEMORY_TYPE_64BIT  0x2

#define PCIE_BAR_SPACE_MEMORY_SHIFT  4
#define PCIE_BAR_SPACE_IO_SHIFT      2

typedef union {
  struct {
    UINT32    MemorySpaceIndicator : 1;
    UINT32    MemoryType           : 2;
    UINT32    Prefetchable         : 1;
    UINT32    Addr31_4             : 28;
  } MemBits;
  struct {
    UINT32    IoSpaceIndicator : 1;
    UINT32    Reserved_0       : 1;
    UINT32    Addr31_2         : 30;
  } IoBits;
  UINT32    Uint32;
} PCIE_BAR_REGISTER;

// 6.3-1.0-PUB — PCI Express® Base Specification Revision 6.3
//   6.35.1.1 MCAP Array Register (Offset 00h)
// AND
// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.9.2 CXL Device Capability Header Register (Offset: Varies)

typedef union {
  struct {
    // Word 0
    UINT32    McapId           : 16;
    UINT32    McapArrayVersion : 8;
    UINT32    McapType         : 4;
    UINT32    Reserved         : 4;
    // Word 1
    UINT32    McapCount        : 16;
  } Bits;
  UINT32    Uint32[4];
} PCIE_MCAP_ARRAY_REGISTER;

#define PCIE_MCAP_ARRAY_REGISTER_ID         0x0000
#define PCIE_MCAP_ARRAY_REGISTER_VERSION_1  0x01

#define PCIE_MCAP_ARRAY_REGISTER_TYPE_INFERRED                   0x0
#define PCIE_MCAP_ARRAY_REGISTER_TYPE_MEMORY_DEVICE_CAPABILITY   0x1
#define PCIE_MCAP_ARRAY_REGISTER_TYPE_FM_MAILBOX_CCI_CAPABILITY  0x2

//
// 6.3-1.0-PUB — PCI Express® Base Specification Revision 6.3
//   6.35.1.1 MCAP Array Register (Offset 00h)
// AND
// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.9.2 CXL Device Capability Header Register (Offset: Varies)
typedef union {
  struct {
    // Word 0
    UINT32    McapId       : 16;                 // bit 0..15
    UINT32    McapVersion  : 8;                  // bit 16..23
    UINT32    Reserved     : 8;                  // bit 24..31
    // Word 1
    UINT32    McapOffset   : 32;                 // bit 32..63
    // Word 2
    UINT32    McapLength   : 32;                 // bit 64..95
    // Word 3
    UINT32    McapVendorId : 16;                 // bit 96..111
    UINT32    Reserved2    : 16;                 // bit 112..127
  } Bits;
  UINT32    Uint32[4];
} PCIE_MCAP_HEADER_REGISTER;

#define PCIE_CXL_VENDOR_ID         0x1E98
#define PCIE_CXL_LEGACY_VENDOR_ID  0x0000

#define IS_CXL_VENDOR_ID(VendorId)  ((VendorId == PCIE_CXL_VENDOR_ID) || (VendorId == PCIE_CXL_LEGACY_VENDOR_ID))

#define PCIE_MCAP_TYPED_ID_MIN  0x4000
#define PCIE_MCAP_TYPED_ID_MAX  0x7FFF

// With McapVendorId == 0x0001
#define PCIE_MCAP_MMIO_MAILBOX_ID                    0x0001
#define PCIE_MCAP_MANAGEMENT_MESSAGE_PASSTHROUGH_ID  0x0002

// With McapVendorId == 0x0000 or 0x1E98
//   With McapType == 0x0 (Inferred)
#define PCIE_MCAP_DEVICE_STATUS_REGISTERS_ID       0x0001
#define PCIE_MCAP_DEVICE_STATUS_REGISTERS_VERSION  0x02

#define PCIE_MCAP_PRIMARY_MAILBOX_REGISTERS_ID       0x0002
#define PCIE_MCAP_PRIMARY_MAILBOX_REGISTERS_VERSION  0x01

#define PCIE_MCAP_SECONDARY_MAILBOX_REGISTERS_ID       0x0003
#define PCIE_MCAP_SECONDARY_MAILBOX_REGISTERS_VERSION  0x01

// With McapVendorId == 0x0000 or 0x1E98
//   With McapType == 0x1 (Memory Device Capability)
#define PCIE_MCAP_MEMORY_DEVICE_STATUS_REGISTERS_ID         0x4000
#define PCIE_MCAP_MEMORY_DEVICE_STATUS_REGISTERS_VERSION_1  0x01

// With McapVendorId == 0x0000 or 0x1E98
//   With McapType == 0x2 (FM Mailbox CCI Capability)
#define PCIE_MCAP_FM_MAILBOX_CCI_STATUS_REGISTER_ID         0x4000
#define PCIE_MCAP_FM_MAILBOX_CCI_STATUS_REGISTER_VERSION_1  0x01

//
// 6.3-1.0-PUB — PCI Express® Base Specification Revision 6.3
//   7.9.30.1 MRBL Extended Capability Header (Offset 00h)
#define PCI_EXPRESS_EXTENDED_CAPABILITY_MRBL_ID       0x0036
#define PCI_EXPRESS_EXTENDED_CAPABILITY_MRBL_VERSION  0x01

#define PCIE_MBRL_REGISTER_BLOCK_INVALID_ID  0x00
#define PCIE_MBRL_REGISTER_BLOCK_MCAP_ID     0x01
#define PCIE_MBRL_REGISTER_BLOCK_MDVS_ID     0xFF

typedef union {
  struct {
    UINT32    MrblStructureLength : 12;
    UINT32    Reserved            : 20;
  } Bits;
  UINT32    Uint32;
} PCI_EXPRESS_MRBL_CAPABILITIES_REGISTER;

typedef union {
  struct {
    UINT64    RegisterBir             : 3;
    UINT64    Reserved                : 5;
    UINT64    RegisterBlockId         : 8;
    UINT64    RegisterBlockOffsetLow  : 16;
    UINT64    RegisterBlockOffsetHigh : 32;
  } Bits;
  UINT64    Uint64;
} PCI_EXPRESS_MRBL_LOCATOR_REGISTER;

#define PCI_EXPRESS_MRBL_LOCATOR_REGISTER_OFFSET_MASK  0xFFFFFFFFFFFF0000

typedef struct {
  PCI_EXPRESS_EXTENDED_CAPABILITIES_HEADER    Header;
  PCI_EXPRESS_MRBL_CAPABILITIES_REGISTER      Capabilities;
  PCI_EXPRESS_MRBL_LOCATOR_REGISTER           Locator[0];
} PCI_EXPRESS_EXTENDED_CAPABILITIES_MRBL;

#define PCI_EXPRESS_EXTENDED_CAPABILITY_DATA_OBJECT_EXCHANGE_ID  0x002E

typedef struct {
  union {
    struct {
      UINT32    InterruptSupport       : 1;
      UINT32    InterruptMessageNumber : 11;
      UINT32    Reserved               : 20;
    } Bits;
    UINT32    Uint32;
  };
} PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_CAPABILITY_REGISTER_V1;

typedef struct {
  union {
    struct {
      UINT32    Abort           : 1;
      UINT32    InterruptEnable : 1;
      UINT32    Reserved        : 29;
      UINT32    Go              : 1;
    } Bits;
    UINT32    Uint32;
  };
} PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_CONTROL_REGISTER_V1;

typedef struct {
  union {
    struct {
      UINT32    Busy            : 1;
      UINT32    InterruptStatus : 1;
      UINT32    Error           : 1;
      UINT32    Reserved        : 28;
      UINT32    DataObjectReady : 1;
    } Bits;
    UINT32    Uint32;
  };
} PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_STATUS_REGISTER_V1;

typedef struct {
  PCI_EXPRESS_EXTENDED_CAPABILITIES_HEADER                        Header;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_CAPABILITY_REGISTER_V1    Capability;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_CONTROL_REGISTER_V1       Control;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_STATUS_REGISTER_V1        Status;
  UINT32                                                          WriteDataMailbox;
  UINT32                                                          ReadDataMailbox;
} PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_V1;

#define PCI_EXPRESS_EXTENDED_CAPABILITY_DATA_OBJECT_EXCHANGE_VERSION  0x01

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

  The IsIoBar buffer will be populated with TRUE if the BAR at that index is in IO space, FALSE otherwise.

  @param[in] PciIo     Pci Io Protocol.
  @param[in] MaxBars   On input, pointer to the number of BARs to read. On output,
                       the number of BARs read.
  @param[out] Bars     The Buffer to hold the BARs.
  @param[out] IsIoBar  The Buffer to hold indicator for whether the BAR is in IO space.

  @retval EFI_SUCCESS            The bars were read successfully.
  @retval EFI_INVALID_PARAMETER  PciIo or (Bars and IsIoBar) are NULL.
  @retval Other                  The bars could not be read.

**/
EFI_STATUS
EFIAPI
PcieLibReadBars (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               *MaxBars,
  OUT UINT64              *Bars OPTIONAL,
  OUT BOOLEAN             *IsIoBar OPTIONAL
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

/**
  Set the enable bits in the command register.

  @param[in] PciIo        Pci Io Protocol.
  @param[in] EnableMask   The mask of the enable bits to set.

  @retval EFI_SUCCESS            The enable bits were set successfully.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or EnableMask is 0.
  @retval Other                  The enable bits could not be set.

**/
EFI_STATUS
EFIAPI
PcieLibSetCommandRegister (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT16               EnableMask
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

/**
  Search for an Mcap header. McapType and VendorId are
  only relevant for some Mcap IDs.

  @param[in] PciIo                     Pci Io Protocol if McapType needs to be inferred.
  @param[in] RegisterBlockAddress      Base address of the Register Block.
  @param[in] McapId                    The Mcap ID to locate.
  @param[in] McapType                  The Mcap Type to locate.
  @param[in] VendorId                  The Vendor ID to locate.
  @param[out] CapabilityHeaderAddress  Address of the capability's header.
  @param[out] CapabilityVersion        Version of the capability.

  @retval EFI_SUCCESS            Successfully located Mcap header.
  @retval EFI_INVALID_PARAMETER  RegisterBlockAddress is 0 or McapType is invalid.
  @retval EFI_NOT_FOUND          Mcap ID not found.
  @retval EFI_DEVICE_ERROR       Unable to locate Mcap header.
  @retval EFI_UNSUPPORTED        Mcap Type or Device version not supported.

**/
EFI_STATUS
EFIAPI
PcieLibLocateMcapHeader (
  IN EFI_PCI_IO_PROTOCOL  *PciIo OPTIONAL,
  IN UINT64               RegisterBlockAddress,
  IN UINT16               McapId,
  IN UINT8                McapType,
  IN UINT16               VendorId,
  OUT UINT64              *CapabilityHeaderAddress OPTIONAL,
  OUT INT8                *CapabilityVersion OPTIONAL
  );

/**
  Search for a MMIO Register Block.

  @param[in] PciIo                  Pci Io Protocol.
  @param[in] RegisterBlockId        The Register Block ID to locate.
  @param[out] RegisterBlockAddress  Address of the Register Block.

  @retval EFI_SUCCESS            Successfully located Register Block.
  @retval EFI_INVALID_PARAMETER  PciIo or RegisterBlockAddress is NULL or RegisterBlockId is invalid.
  @retval EFI_NOT_FOUND          Register Block not found.
  @retval EFI_DEVICE_ERROR       Register Block points to invalid BAR.
  @retval EFI_UNSUPPORTED        Register Block version not supported.

**/
EFI_STATUS
EFIAPI
PcieLibLocateMmioRegisterBlock (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT16               RegisterBlockId,
  OUT UINT64              *RegisterBlockAddress
  );

#endif // __PCIE_LIB_H__
