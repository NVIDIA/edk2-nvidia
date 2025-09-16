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

// 6.3-1.0-PUB — PCI Express® Base Specification Revision 6.3
// 6.35.1.3 MMIO Mailbox Capability (MMB) (Offset: Varies)
// AND
// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.9.4 Mailbox Registers (Offset: Varies)

#define MMB_COMMAND_TIMEOUT_SECONDS  2
#define MMB_ATTENTION_TIMEOUT_MS     50

typedef union {
  struct {
    UINT32    PayloadRegisterSize                       : 5; // bit 0..4  AKA PayloadSize
    UINT32    CommandReadyInterruptCapable              : 1; // bit 5 AKA MbDoorbellInterruptCapable
    UINT32    BackgroundCommandCompleteInterruptCapable : 1; // bit 6
    UINT32    InterruptMessageNumber                    : 4; // bit 7..10
    UINT32    ReadyTime                                 : 8; // bit 11..18 AKA MailboxReadyTime
    UINT32    Type                                      : 4; // bit 19..22
    UINT32    AttentionMechanismCapable                 : 1; // bit 23
    UINT32    Reserved                                  : 8; // bit 24..31
  } Bits;
  UINT32    Uint32;
} MMB_CAPABILITIES_REGISTER;

// Pass in the Encoded PayloardRegisterSize value to get the size of the payload registers in bytes
#define MMB_PAYLOAD_REGISTERS_SIZE_IN_BYTES(N)  (2u << (N))

typedef union {
  struct {
    UINT32    Doorbell                           : 1;  // bit 0
    UINT32    CommandReadyInterruptEnable        : 1;  // bit 1 AKA MbDoorbellInterrupt
    UINT32    BackgroundCommandCompleteInterrupt : 1;  // bit 2
    UINT32    AttentionNotNeeded                 : 1;  // bit 3
    UINT32    Reserved                           : 28; // bit 4..31
  } Bits;
  UINT32    Uint32;
} MMB_CONTROL_REGISTER;

typedef union {
  struct {
    UINT64    CommandOpcode         : 16; // bit 0..15
    UINT64    PayloadLength         : 21; // bit 16..36
    UINT64    Reserved              : 11; // bit 37..47
    UINT64    CommandOpcodeVendorId : 16; // bit 48..63
  } Bits;
  UINT64    Uint64;
} MMB_COMMAND_REGISTER;

typedef union {
  struct {
    UINT64    BackgroundOperation          : 1;  // bit 0
    UINT64    Ready                        : 1;  // bit 1
    UINT64    AtAttention                  : 1;  // bit 2
    UINT64    Reserved                     : 29; // bit 3..31
    UINT64    ReturnCode                   : 16; // bit 32..47
    UINT64    VendorSpecificExtendedStatus : 16; // bit 48..63
  } Bits;
  UINT64    Uint64;
} MMB_STATUS_REGISTER;

// Vendor ID 0x0001 Return Codes
#define MMB_RETURN_CODE_SUCCESS                         0x0000
#define MMB_RETURN_CODE_RESERVED                        0x0001
#define MMB_RETURN_CODE_INVALID_INPUT                   0x0002
#define MMB_RETURN_CODE_UNSUPPORTED                     0x0003
#define MMB_RETURN_CODE_INTERNAL_ERROR                  0x0004
#define MMB_RETURN_CODE_RETRY_REQUIRED                  0x0005
#define MMB_RETURN_CODE_INVALID_PAYLOAD_LENGTH          0x8000
#define MMB_RETURN_CODE_UNSUPPORTED_MANAGEMENT_MESSAGE  0x8001
#define MMB_RETURN_CODE_TRANSFER_IN_PROGRESS            0x8002
#define MMB_RETURN_CODE_TRANSFER_OUT_OF_ORDER           0x8003
#define MMB_RETURN_CODE_TRANSFER_ABORTED                0x8004

typedef union {
  struct {
    UINT64    CommandOpcode                : 16; // bit 0..15
    UINT64    PercentageComplete           : 7;  // bit 16..22
    UINT64    Reserved                     : 9;  // bit 23..31
    UINT64    ReturnCode                   : 16; // bit 32..47
    UINT64    VendorSpecificExtendedStatus : 16; // bit 48..63
  } Bits;
  UINT64    Uint64;
} MMB_CXL_BACKGROUND_COMMAND_STATUS_REGISTER;

typedef struct {
  MMB_CAPABILITIES_REGISTER                     Capabilities;
  MMB_CONTROL_REGISTER                          Control;
  MMB_COMMAND_REGISTER                          Command;
  MMB_STATUS_REGISTER                           Status;
  MMB_CXL_BACKGROUND_COMMAND_STATUS_REGISTER    BackgroundCommandStatus;
  UINT8                                         PayloadRegisters[0];
} MMB_MAILBOX_REGISTERS;

// Pass in the number of payload bytes to get the full size of the mailbox registers
#define MMB_MAILBOX_REGISTERS_SIZE(N)  (sizeof (MMB_MAILBOX_REGISTERS) + (N))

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
  Get the offset of the next PCI Express Extended Capability matching the given capability ID,
  using Cfg space MMIO rather than PciIo protocol.

  This function follows the same pattern as PcieLibLocatePciExpressCapability
  but works directly with config base address instead of PciIo protocol.

  @param[in] CfgBase    Config space base address.
  @param[in] CapId      Extended capability ID to locate.
  @param[inout] Offset  Starting offset on entry, found offset on success.

  @retval EFI_SUCCESS            Successfully located capability register block.
  @retval EFI_INVALID_PARAMETER  CfgBase is 0 or Offset is NULL.
  @retval EFI_NOT_FOUND          Capability not found.

**/
EFI_STATUS
PcieLibLocatePciExpressCapabilityViaConfig (
  IN     UINT64  CfgBase,
  IN     UINT16  CapId,
  IN OUT UINT32  *Offset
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

/**
  Wait for the MMB to be read

  Also requests attention if supported

  @param[in]    MmbBaseAddress    Base address of the MMB.
  @param[in]    SupportsReadyBit  Whether the MMB supports the Ready bit.
  @param[inout] MailboxRegisters  Pointer to the mailbox registers contents to preserve.

  @retval EFI_SUCCESS            Successfully waited until the MMB is ready.
  @retval EFI_TIMEOUT            The MMB timed out.
  @retval EFI_INVALID_PARAMETER  MmbBaseAddress is 0 or MailboxRegisters is NULL.
  @retval Others                 Other errors.
*/
EFI_STATUS
EFIAPI
PcieLibWaitUntilMmbReady (
  IN UINT64                     MmbBaseAddress,
  IN BOOLEAN                    SupportsReadyBit,
  IN OUT MMB_MAILBOX_REGISTERS  *MailboxRegisters
  );

/**
  Get the MMB results

  @param[in]  MmbBaseAddress                   Base address of the MMB.
  @param[out] MmbReturnCode                    Pointer to the MMB return code.
  @param[out] MmbVendorSpecificExtendedStatus  Pointer to the MMB vendor specific extended status.
  @param[out] MmbPayloadOutPtr                 Pointer to the MMB payload output pointer. Will be allocated if needed.
  @param[out] MmbPayloadOutSize                Pointer to the size of the MMB payload output, in bytes.

  @retval EFI_SUCCESS            Successfully got the MMB results.
  @retval EFI_INVALID_PARAMETER  MmbBaseAddress is 0
  @retval EFI_BUFFER_TOO_SMALL   MMB payload output size is less than the payload length.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate pool for MMB payload output.
  @retval Others                 Other errors.
**/
EFI_STATUS
EFIAPI
PcieLibGetMmbResults (
  IN UINT64   MmbBaseAddress,
  OUT UINT16  *MmbReturnCode OPTIONAL,
  OUT UINT16  *MmbVendorSpecificExtendedStatus OPTIONAL,
  OUT UINT8   **MmbPayloadOutPtr OPTIONAL,
  OUT UINTN   *MmbPayloadOutSize OPTIONAL
  );

/**
  Do an MMB Operation

  NOTE: This function does not check if the MMB operation is supported by the device.
  It is the responsibility of the caller to check if the MMB operation is supported by the device.

  @param[in]  MmbBaseAddress                   Base address of the MMB.
  @param[in]  MmbCommandOpcode                 Command Opcode.
  @param[in]  MmbCommandOpcodeVendorId         Vendor ID of the Command Opcode.
  @param[in]  MmbPayloadIn                     Pointer to the MMB payload input.
  @param[in]  MmbPayloadInSize                 Size of the MMB payload input, in bytes.
  @param[in]  SupportsReadyBit                 Whether the MMB supports the Ready bit.
  @param[in]  WaitForResponse                  Whether to wait for the response.
  @param[out] MmbReturnCode                    Pointer to the MMB return code.
  @param[out] MmbVendorSpecificExtendedStatus  Pointer to the MMB vendor specific extended status.
  @param[out] MmbPayloadOutPtr                 Pointer to the MMB payload output pointer. Will be allocated if needed.
  @param[out] MmbPayloadOutSize                Pointer to the size of the MMB payload output, in bytes.

  @retval EFI_SUCCESS            Successfully did the MMB Operation.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or MmbAddress is 0 or MmbCommandOpcode is invalid or MmbPayloadIn is NULL or MmbPayloadInSize is 0 or MmbPayloadOut is NULL or MmbPayloadOutSize is 0 or MmbReturnCode is NULL.
  @retval EFI_UNSUPPORTED        MMB operation requires split payloads which isn't supported by this driver.
  @retval EFI_BUFFER_TOO_SMALL   MMB payload output size is less than the payload length.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate pool for MMB payload output.
  @retval Others                 Other errors.
**/
EFI_STATUS
EFIAPI
PcieLibDoMmbOperation (
  IN UINT64   MmbBaseAddress,
  IN UINT16   MmbCommandOpcode,
  IN UINT16   MmbCommandOpcodeVendorId,
  IN UINT8    *MmbPayloadIn OPTIONAL,
  IN UINTN    MmbPayloadInSize,
  IN BOOLEAN  SupportsReadyBit,
  IN BOOLEAN  WaitForResponse,
  OUT UINT16  *MmbReturnCode OPTIONAL,
  OUT UINT16  *MmbVendorSpecificExtendedStatus OPTIONAL,
  OUT UINT8   **MmbPayloadOutPtr OPTIONAL,
  OUT UINTN   *MmbPayloadOutSize OPTIONAL
  );

#endif // __PCIE_LIB_H__
