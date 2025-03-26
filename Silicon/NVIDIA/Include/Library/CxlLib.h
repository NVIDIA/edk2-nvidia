/** @file

  CXL Library header

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __CXL_LIB_H__
#define __CXL_LIB_H__

#include <Uefi.h>
#include <IndustryStandard/Cxl.h>
#include <Protocol/PciIo.h>

// TODO: These class codes should be upstreamed to Pci23.h in edk2 repository
///
/// PCI_CLASS_MEMORY_CONTROLLER, Base Class 05h.
///
///@{
#define PCI_CLASS_MEMORY_CXL  0x02 // CXL MEMORY DEVICE
#define   PCI_IF_MEMORY_CXL   0x10 // CXL PROGRAMMING INTERFACE
///@}

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.1.3.8.2 DVSEC CXL Range 1 Size Low (Offset 1Ch)
typedef enum {
  CXL_INTERLEAVE_NONE  = 0x0,
  CXL_INTERLEAVE_256   = 0x1,
  CXL_INTERLEAVE_4096  = 0x2, // No this is not a mistake
  CXL_INTERLEAVE_512   = 0x3,
  CXL_INTERLEAVE_1024  = 0x4,
  CXL_INTERLEAVE_2048  = 0x5,
  CXL_INTERLEAVE_8192  = 0x6,
  CXL_INTERLEAVE_16384 = 0x7
} CXL_RANGE_DESIRED_INTERLEAVE;

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.4.20.7 CXL HDM Decoder n Control Register (Offset 20h*n+20h)
typedef enum {
  CXL_HDM_DECODER_INTERLEAVE_256   = 0x0,
  CXL_HDM_DECODER_INTERLEAVE_512   = 0x1,
  CXL_HDM_DECODER_INTERLEAVE_1024  = 0x2,
  CXL_HDM_DECODER_INTERLEAVE_2048  = 0x3,
  CXL_HDM_DECODER_INTERLEAVE_4096  = 0x4,
  CXL_HDM_DECODER_INTERLEAVE_8192  = 0x5,
  CXL_HDM_DECODER_INTERLEAVE_16384 = 0x6
} CXL_HDM_DECODER_INTERLEAVE_GRANULARITY;

// TODO: figure out how to incorporate this into the IndustryStandard headers
// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.1.3.3 DVSEC Flex Bus Port Status (Offset 0Eh)
typedef union {
  struct {
    UINT16    CacheEnabled                           : 1;            // bit 0
    UINT16    IoEnabled                              : 1;            // bit 1
    UINT16    MemEnabled                             : 1;            // bit 2
    UINT16    CxlSyncHdrBypassEnabled                : 1;            // bit 3
    UINT16    DriftBufferEnabled                     : 1;            // bit 4
    UINT16    Cxl68bFlitAndVhEnabled                 : 1;            // bit 5 //Rev 1
    UINT16    CxlMultiLogicalDeviceEnabled           : 1;            // bit 6 //Rev 1
    UINT16    EvenHalfFailed                         : 1;            // bit 7 //Rev 2
    UINT16    CxlCorrectableProtocolIdFramingError   : 1;            // bit 8
    UINT16    CxlUncorrectableProtocolIdFramingError : 1;            // bit 9
    UINT16    CxlUnexpectedProtocolIdDropped         : 1;            // bit 10
    UINT16    CxlRetimersPresentMismatched           : 1;            // bit 11
    UINT16    FlexBusEnableBitsPhase2Mismatch        : 1;            // bit 12
    UINT16    CxlLatencyOptimized256bFlitEnabled     : 1;            // bit 13 //Rev 2
    UINT16    CxlPbrFlitEnabled                      : 1;            // bit 14 //Rev 2
    UINT16    CxlIoThrottleRequiredAt64Gtps          : 1;            // bit 15 //Rev 2
  } Bits;
  UINT16    Uint16;
} CXL_3_2_DVSEC_FLEX_BUS_PORT_STATUS;

//
// Register Block ID
// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.1.9.1 Register Offset Low (Offset: Varies)
//
#define CXL_REGISTER_BLOCK_ID_CPMU                        0x04
#define CXL_REGISTER_BLOCK_ID_CHMU                        0x05
#define CXL_REGISTER_BLOCK_ID_DESIGNATED_VENDOR_SPECIFIC  0xFF

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.1.3.8 DVSEC CXL Range Registers
#define CXL_MEMORY_SIZE_SHIFT_HIGH  32
#define CXL_MEMORY_SIZE_SHIFT_LOW   28
#define CXL_MEMORY_BASE_SHIFT_HIGH  32
#define CXL_MEMORY_BASE_SHIFT_LOW   28

typedef enum {
  CXL_MEMORY_MEDIA_TYPE_VOLATILE_MEMORY     = 0b000,
  CXL_MEMORY_MEDIA_TYPE_NON_VOLATILE_MEMORY = 0b001,
  CXL_MEMORY_MEDIA_TYPE_USE_CDAT            = 0b010
} CXL_MEMORY_MEDIA_TYPE;

typedef enum {
  CXL_MEMORY_CLASS_MEMORY   = 0b000,
  CXL_MEMORY_CLASS_STORAGE  = 0b001,
  CXL_MEMORY_CLASS_USE_CDAT = 0b010
} CXL_MEMORY_CLASS;

//
// CXL CXL HDM Decoder n Control
// Compute Express Link Specification Revision 3.0 - 8.2.4.19.7
//
//
// Bit4..7: Interleave Ways (IW)
//
#define CXL_HDM_1_WAY_INTERLEAVING  0x0
#define CXL_HDM_2_WAY_INTERLEAVING  0x1
#define CXL_HDM_4_WAY_INTERLEAVING  0x2
#define CXL_HDM_8_WAY_INTERLEAVING  0x3

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.4.20 CXL HDM Decoder Capability Structure
#define CXL_HDM_DECODER_CAPABILITY_OFFSET      0x0
#define CXL_HDM_DECODER_GLOBAL_CONTROL_OFFSET  0x4
#define CXL_HDM_DECODER_N_REGS_OFFSET(N)  (0x10 + ((N) * sizeof (CXL_HDM_DECODER)))

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.4.20.12 Committing Decoder Programming
#define CXL_HDM_DECODER_COMMIT_TIMEOUT_MS  10

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.9.5.1.1 Memory Device Status Register (Memory Device Status Registers Capability Offset + 00h)
#define CXL_MEM_DEVICE_RESET_NEEDED_NONE  0x0
#define CXL_MEM_DEVICE_RESET_NEEDED_COLD  0x1
#define CXL_MEM_DEVICE_RESET_NEEDED_WARM  0x2
#define CXL_MEM_DEVICE_RESET_NEEDED_HOT   0x3
#define CXL_MEM_DEVICE_RESET_NEEDED_CXL   0x4

extern CONST UINT8  mCxlType3ClassCode[3];

/**
  Get the offset of the next DVSEC capability matching the CXL Vendor ID.

  When searching for multiple capabilities, pass in the NextCap
  offset from the previous call as the starting offset to continue the search.

  @param[in] PciIo      Pci Io Protocol.
  @param[inout] Offset  Starting offset on entry, found offset on success.
  @param[out] NextCap   Offset to the next capability.

  @retval EFI_SUCCESS            Successfully located a CXL DVSEC register block.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND          CXL DVSEC register block not found.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlDvsec (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN OUT UINT32           *Offset,
  OUT UINT32              *NextCap OPTIONAL
  );

/**
  Read the DVSEC ID from the CXL DVSEC capability that starts at the
  given offset.

  @param[in] PciIo        Pci Io Protocol.
  @param[in] Offset       Offset to the CXL DVSEC capability.
  @param[out] CxlDvsecId  The CXL DVSEC ID.

  @retval EFI_SUCCESS            Successfully read the CXL DVSEC ID.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or CxlDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibGetCxlDvsecId (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               CxlDvsecOffset,
  OUT UINT16              *CxlDvsecId
  );

/**
  Read the DVSEC Revision from the CXL DVSEC capability that starts at the
  given offset.

  @param[in] PciIo              Pci Io Protocol.
  @param[in] Offset             Offset to the CXL DVSEC capability.
  @param[out] CxlDvsecRevision  The CXL DVSEC Revision.

  @retval EFI_SUCCESS            Successfully read the CXL DVSEC Revision.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or CxlDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibGetCxlDvsecRevision (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               CxlDvsecOffset,
  OUT INT8                *CxlDvsecRevision
  );

/**
  Search for a CXL DVSEC capability with the given CXL DVSEC ID starting at
  the given capability offset.

  When searching for multiple capabilities, pass in the NextCap
  offset from the previous call as the starting offset to continue the search.

  @param[in] PciIo       Pci Io Protocol.
  @param[in] CxlDvsecId  The CXL DVSEC ID to locate.
  @param[inout] Offset   Starting offset on entry, found offset on success.
  @param[out] NextCap    Offset to the next capability.

  @retval EFI_SUCCESS            Successfully read the CXL DVSEC ID.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND          CXL DVSEC ID not found.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlDvsecId (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT16               CxlDvsecId,
  IN OUT UINT32           *Offset,
  OUT UINT32              *NextCap OPTIONAL
  );

/**
  Search for CXL DVSEC capabilities with the given CXL DVSEC IDs starting at
  the given capability offset.

  Note: if multiple capabilities with the same CXL DVSEC ID are found, only
  the last one will be returned.

  Note: if a CXL DVSEC ID is specified multiple times in the list, only the
  first one will be used.

  Note: if an ID is not found, the offset for that ID will be unmodified.

  @param[in] PciIo       Pci Io Protocol.
  @param[in] Count       The number of different CXL DVSEC IDs to locate.
  @param[in] CxlDvsecId  The list of CXL DVSEC IDs to locate.
  @param[out] Offsets    The list of CXL DVSEC IDs offsets found.
  @param[out] Revisions  The list of CXL DVSEC ID Revisions found. Set to -1
                         if there was an error getting the revision.

  @retval EFI_SUCCESS            Successfully found at least one requested CXL DVSEC ID.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL, CxlDvsecIds is NULL or Count is 0.
  @retval EFI_NOT_FOUND          None of the requested CXL DVSEC IDs was found.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibFindCxlDvsecIds (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               Count,
  IN UINT16               *CxlDvsecIds,
  OUT UINT32              *Offsets OPTIONAL,
  OUT INT8                *Revisions OPTIONAL
  );

/**
  Read the Port Status for the Flex Bus Port capability at the given offset.

  @param[in] PciIo                   Pci Io Protocol.
  @param[in] FlexBusPortDvsecOffset  Offset to the Flex Bus Port capability.
  @param[out] PortStatus             The Flex Bus Port Status.

  @retval EFI_SUCCESS            Successfully read the Flex Bus Port Status.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or FlexBusPortDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibGetPortStatus (
  IN EFI_PCI_IO_PROTOCOL                  *PciIo,
  IN UINT32                               FlexBusPortDvsecOffset,
  OUT CXL_3_2_DVSEC_FLEX_BUS_PORT_STATUS  *PortStatus
  );

/**
  Read the Device Control for the CXL Device capability at the given offset.

  @param[in] PciIo                   Pci Io Protocol.
  @param[in] DeviceDvsecOffset       Offset to the CXL Device capability.
  @param[out] DeviceControl          The CXL Device Control.

  @retval EFI_SUCCESS            Successfully read the CXL Device Control.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or DeviceDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibGetDeviceControl (
  IN EFI_PCI_IO_PROTOCOL                 *PciIo,
  IN UINT32                              DeviceDvsecOffset,
  OUT CXL_DVSEC_FLEX_BUS_DEVICE_CONTROL  *DeviceControl
  );

/**
  Write the Device Control for the CXL Device capability at the given offset.

  @param[in] PciIo                   Pci Io Protocol.
  @param[in] DeviceDvsecOffset       Offset to the CXL Device capability.
  @param[in] DeviceControl           The CXL Device Control.

  @retval EFI_SUCCESS            Successfully wrote the CXL Device Control.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or DeviceDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibWriteDeviceControl (
  IN EFI_PCI_IO_PROTOCOL                *PciIo,
  IN UINT32                             DeviceDvsecOffset,
  IN CXL_DVSEC_FLEX_BUS_DEVICE_CONTROL  *DeviceControl
  );

/**
  Read the Register locator capability at the given offset.

  @param[in] PciIo                       Pci Io Protocol.
  @param[in] RegisterLocatorDvsecOffset  Offset to the Register locator capability.
  @param[inout] BlockCount               Pointer to the number of blocks. On exit, populated
                                         with the number of blocks in the Register locator.
  @param[out] Blocks                     Pointer to the memory to populate with the blocks.
                                         Set to NULL to retrieve the block count only.

  @retval EFI_SUCCESS            Successfully read the Register locator blocks.
  @retval EFI_INVALID_PARAMETER  PciIo or BlockCount is NULL or RegisterLocatorDvsecOffset is 0.
  @retval EFI_BUFFER_TOO_SMALL   The buffer is too small to hold the blocks.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibReadRegisterLocator (
  IN EFI_PCI_IO_PROTOCOL                         *PciIo,
  IN UINT32                                      RegisterLocatorDvsecOffset,
  IN OUT UINT32                                  *BlockCount,
  OUT CXL_DVSEC_REGISTER_LOCATOR_REGISTER_BLOCK  *Blocks OPTIONAL
  );

/**
  Search for a CXL Cachemem capability with the given CXL Capability ID
  within the specified 4KB region of Component Register space.

  @param[in] RegionBase          Base address of the 4KB component register space.
  @param[in] CxlCapabilityId     The CXL Capability ID to locate.
  @param[out] CapabilityAddress  Address of the capability's registers.
  @param[out] Version            Version of the capability.

  @retval EFI_SUCCESS            Successfully located CXL Cachemem capability.
  @retval EFI_INVALID_PARAMETER  RegionBase is 0.
  @retval EFI_NOT_FOUND          CXL Capability ID not found.
  @retval EFI_DEVICE_ERROR       Unable to locate CXL Cachemem capabilities for the region.
  @retval EFI_UNSUPPORTED        CXL Capability or Cachemem version not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlCachememCapabilityInRegion (
  IN UINT64   RegionBase,
  IN UINT16   CxlCapabilityId,
  OUT UINT64  *CapabilityAddress OPTIONAL,
  OUT INT8    *Version OPTIONAL
  );

/**
  Search for a CXL Cachemem capability with the given CXL Capability ID.

  @param[in] ComponentBase       Base address of the component registers.
  @param[in] CxlCapabilityId     The CXL Capability ID to locate.
  @param[out] CapabilityAddress  Address of the capability's registers.
  @param[out] Version            Version of the capability.

  @retval EFI_SUCCESS            Successfully located CXL Cachemem capability.
  @retval EFI_INVALID_PARAMETER  ComponentBase is 0.
  @retval EFI_NOT_FOUND          CXL Capability ID not found.
  @retval EFI_DEVICE_ERROR       Unable to locate CXL Cachemem capabilities.
  @retval EFI_UNSUPPORTED        CXL Capability or Cachemem version not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlCachememCapability (
  IN UINT64   ComponentBase,
  IN UINT16   CxlCapabilityId,
  OUT UINT64  *CapabilityAddress OPTIONAL,
  OUT INT8    *Version OPTIONAL
  );

/**
  Search for a CXL Device capability header with the given CXL Capability ID.

  @param[in] DeviceBase                Base address of the Device Registers.
  @param[in] McapId                    The Mcap ID to locate.
  @param[in] McapType                  The Mcap Type to locate.
  @param[out] CapabilityHeaderAddress  Address of the capability's header.
  @param[out] Version                  Version of the capability.

  @retval EFI_SUCCESS            Successfully located CXL Device capability header.
  @retval EFI_INVALID_PARAMETER  DeviceBase is 0.
  @retval EFI_NOT_FOUND          Mcap ID not found.
  @retval EFI_DEVICE_ERROR       Unable to locate Mcap header.
  @retval EFI_UNSUPPORTED        Mcap Type or Device version not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlDeviceCapabilityHeader (
  IN UINT64   DeviceBase,
  IN UINT16   McapId,
  IN UINT8    McapType,
  OUT UINT64  *CapabilityHeaderAddress OPTIONAL,
  OUT INT8    *Version OPTIONAL
  );

/**
  Read HDM decoder count from the HDM capability registers.

  @param[in] HdmCapabilityBase   Base address of the HDM capability registers.
  @param[out] HdmDecoderCount    Number of HDM decoders.

  @retval EFI_SUCCESS            Successfully read HDM decoder count.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0.
  @retval EFI_UNSUPPORTED        HDM decoder count is not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibReadHdmDecoderCount (
  IN UINT64  HdmCapabilityBase,
  OUT UINT8  *HdmDecoderCount
  );

/**
  Read CXL HDM Decoder Capability Register.

  @param[in] HdmCapabilityBase      Base address of the HDM capability registers.
  @param[out] HdmDecoderCapability  Contents of the capability register.

  @retval EFI_SUCCESS            Successfully read HDM decoder capability register.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderCapability is NULL.

**/
EFI_STATUS
EFIAPI
CxlLibReadHdmDecoderCapability (
  IN UINT64                                HdmCapabilityBase,
  OUT CXL_HDM_DECODER_CAPABILITY_REGISTER  *HdmDecoderCapability
  );

/**
  Read CXL HDM Decoder Global Control Register.

  @param[in] HdmCapabilityBase         Base address of the HDM capability registers.
  @param[out] HdmDecoderGlobalControl  Contents of the Global Control register.

  @retval EFI_SUCCESS            Successfully read HDM decoder global control register.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderGlobalControl is NULL.

**/
EFI_STATUS
EFIAPI
CxlLibReadHdmDecoderGlobalControl (
  IN UINT64                                    HdmCapabilityBase,
  OUT CXL_HDM_DECODER_GLOBAL_CONTROL_REGISTER  *HdmDecoderGlobalControl
  );

/**
  Write CXL HDM Decoder Global Control Register.

  @param[in] HdmCapabilityBase        Base address of the HDM capability registers.
  @param[in] HdmDecoderGlobalControl  Contents of the Global Control register.

  @retval EFI_SUCCESS            Successfully wrote HDM decoder global control register.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderGlobalControl is NULL.

**/
EFI_STATUS
EFIAPI
CxlLibWriteHdmDecoderGlobalControl (
  IN UINT64                                   HdmCapabilityBase,
  IN CXL_HDM_DECODER_GLOBAL_CONTROL_REGISTER  *HdmDecoderGlobalControl
  );

/**
  Read CXL HDM Decoder N registers.

  @param[in] HdmCapabilityBase     Base address of the HDM capability registers.
  @param[in] HdmDecoderIndex       Which decoder registers to read.
  @param[out] HdmDecoderRegisters  Contents of the Decoder N registers.

  @retval EFI_SUCCESS            Successfully read HDM decoder N registers.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderRegisters is NULL or HdmDecoderIndex is invalid.

**/
EFI_STATUS
EFIAPI
CxlLibReadHdmDecoderRegisters (
  IN UINT64            HdmCapabilityBase,
  IN UINT8             HdmDecoderIndex,
  OUT CXL_HDM_DECODER  *HdmDecoderRegisters
  );

/**
  Write CXL HDM Decoder N registers.

  Note: if the Commit bit is set, this bit will be set last and an error will be return if the commit failed.

  @param[in] HdmCapabilityBase    Base address of the HDM capability registers.
  @param[in] HdmDecoderIndex      Which decoder registers to write.
  @param[in] HdmDecoderRegisters  Contents of the Decoder N registers.

  @retval EFI_SUCCESS            Successfully wrote HDM decoder N registers (and possibly committed them).
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderRegisters is NULL or HdmDecoderIndex is invalid.
  @retval EFI_DEVICE_ERROR       Failed to commit HDM decoder N registers.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibWriteHdmDecoderRegisters (
  IN UINT64           HdmCapabilityBase,
  IN UINT8            HdmDecoderIndex,
  IN CXL_HDM_DECODER  *HdmDecoderRegisters
  );

#endif // __CXL_LIB_H__
