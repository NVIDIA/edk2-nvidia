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

///
/// PCI_CLASS_SERIAL, Base Class 0Ch.
///
#define PCI_CLASS_SERIAL_CXL  0x0B // CXL SWITCH
#define   PCI_IF_CXL_SWITCH   0x00 // CXL SWITCH PROGRAMMING INTERFACE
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

typedef enum {
  CXL_MEMORY_ACTIVE_TIMEOUT_1   = 0x0,
  CXL_MEMORY_ACTIVE_TIMEOUT_4   = 0x1,
  CXL_MEMORY_ACTIVE_TIMEOUT_16  = 0x2,
  CXL_MEMORY_ACTIVE_TIMEOUT_64  = 0x3,
  CXL_MEMORY_ACTIVE_TIMEOUT_256 = 0x4,
} CXL_MEMORY_ACTIVE_TIMEOUT;

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.4.20.7 CXL HDM Decoder n Control Register (Offset 20h*n+20h)
typedef enum {
  CXL_HDM_DECODER_INTERLEAVE_GRANULE_256   = 0x0,
  CXL_HDM_DECODER_INTERLEAVE_GRANULE_512   = 0x1,
  CXL_HDM_DECODER_INTERLEAVE_GRANULE_1024  = 0x2,
  CXL_HDM_DECODER_INTERLEAVE_GRANULE_2048  = 0x3,
  CXL_HDM_DECODER_INTERLEAVE_GRANULE_4096  = 0x4,
  CXL_HDM_DECODER_INTERLEAVE_GRANULE_8192  = 0x5,
  CXL_HDM_DECODER_INTERLEAVE_GRANULE_16384 = 0x6
} CXL_HDM_DECODER_INTERLEAVE_GRANULARITY;

typedef enum {
  CXL_HDM_DECODER_INTERLEAVE_WAYS_1  = 0x0,
  CXL_HDM_DECODER_INTERLEAVE_WAYS_2  = 0x1,
  CXL_HDM_DECODER_INTERLEAVE_WAYS_4  = 0x2,
  CXL_HDM_DECODER_INTERLEAVE_WAYS_8  = 0x3,
  CXL_HDM_DECODER_INTERLEAVE_WAYS_16 = 0x4,  // Added in Version 2
  CXL_HDM_DECODER_INTERLEAVE_WAYS_3  = 0x8,  // Added in Version 2
  CXL_HDM_DECODER_INTERLEAVE_WAYS_6  = 0x9,  // Added in Version 2
  CXL_HDM_DECODER_INTERLEAVE_WAYS_12 = 0xA,  // Added in Version 2
} CXL_HDM_DECODER_INTERLEAVE_WAYS;

#define HDM_DECODER_BASE_LOW_FROM_BASE(Base)   (((UINT32)(Base)) >> 28)
#define HDM_DECODER_BASE_HIGH_FROM_BASE(Base)  ((UINT32)((Base) >> 32))
#define HDM_DECODER_SIZE_LOW_FROM_SIZE(Size)   (((UINT32)(Size)) >> 28)
#define HDM_DECODER_SIZE_HIGH_FROM_SIZE(Size)  ((UINT32)((Size) >> 32))

#define HDM_DECODER_BASE_FROM_BASE_HIGH_AND_BASE_LOW(BaseHigh, BaseLow)  (((UINT64)(BaseHigh) << 32) | ((UINT64)BaseLow << 28))
#define HDM_DECODER_SIZE_FROM_SIZE_HIGH_AND_SIZE_LOW(SizeHigh, SizeLow)  (((UINT64)(SizeHigh) << 32) | ((UINT64)SizeLow << 28))

#define HDM_DECODER_DPA_SKIP_LOW_FROM_DPA_SKIP(DpaSkip)   (((UINT32)(DpaSkip)) >> 28)
#define HDM_DECODER_DPA_SKIP_HIGH_FROM_DPA_SKIP(DpaSkip)  ((UINT32)((DpaSkip) >> 32))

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
    UINT16    Cxl68bFlitAndVhEnabled                 : 1;            // bit 5 // Added Rev 1
    UINT16    CxlMultiLogicalDeviceEnabled           : 1;            // bit 6 // Added Rev 1
    UINT16    EvenHalfFailed                         : 1;            // bit 7 // Added Rev 2
    UINT16    CxlCorrectableProtocolIdFramingError   : 1;            // bit 8
    UINT16    CxlUncorrectableProtocolIdFramingError : 1;            // bit 9
    UINT16    CxlUnexpectedProtocolIdDropped         : 1;            // bit 10
    UINT16    CxlRetimersPresentMismatched           : 1;            // bit 11
    UINT16    FlexBusEnableBitsPhase2Mismatch        : 1;            // bit 12
    UINT16    CxlLatencyOptimized256bFlitEnabled     : 1;            // bit 13 // Added Rev 2
    UINT16    CxlPbrFlitEnabled                      : 1;            // bit 14 // Added Rev 2
    UINT16    CxlIoThrottleRequiredAt64Gtps          : 1;            // bit 15 // Added Rev 2
  } Bits;
  UINT16    Uint16;
} CXL_3_2_DVSEC_FLEX_BUS_PORT_STATUS;

#define CXL_DVSEC_FLEX_BUS_PORT_REVISION_1  0x1
#define CXL_DVSEC_FLEX_BUS_PORT_REVISION_2  0x2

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

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.4.20 CXL HDM Decoder Capability Structure
#define CXL_HDM_DECODER_CAPABILITY_OFFSET      0x0
#define CXL_HDM_DECODER_GLOBAL_CONTROL_OFFSET  0x4
#define CXL_HDM_DECODER_N_REGS_OFFSET(N)  (0x10 + ((N) * sizeof (CXL_HDM_DECODER)))

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.4.20.12 Committing Decoder Programming
#define CXL_HDM_DECODER_COMMIT_TIMEOUT_MS  10

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.4.5 CXL HDM Decoder Capability Header
#define CXL_HDM_DECODER_CAPABILITY_HEADER_VERSION_3  0x3

typedef enum {
  CXL_HDM_DECODER_COHERENCY_MODEL_UNKNOWN                 = 0b00,
  CXL_HDM_DECODER_COHERENCY_MODEL_DEVICE_COHERENT         = 0b01,
  CXL_HDM_DECODER_COHERENCY_MODEL_HOST_ONLY_COHERENT      = 0b10,
  CXL_HDM_DECODER_COHERENCY_MODEL_HOST_OR_DEVICE_COHERENT = 0b11
} CXL_HDM_DECODER_COHERENCY_MODEL;

typedef union {
  struct {
    UINT32    DecoderCount                  : 4;        // bit 0..3
    UINT32    TargetCount                   : 4;        // bit 4..7
    UINT32    InterleaveCapableA11to8       : 1;        // bit 8
    UINT32    InterleaveCapableA14to12      : 1;        // bit 9
    UINT32    PoisonOnDecodeErrorCapability : 1;        // bit 10
    UINT32    InterleaveWays3_6_12_Capable  : 1;        // bit 11
    UINT32    InterleaveWays16_Capable      : 1;        // bit 12
    UINT32    UioCapable                    : 1;        // bit 13
    UINT32    Reserved1                     : 2;        // bit 14..15
    UINT32    UioCapableDecoderCount        : 4;        // bit 16..19
    UINT32    MemDataNxmCapable             : 1;        // bit 20
    UINT32    SupportedCoherencyModels      : 2;        // bit 21..22
    UINT32    Reserved2                     : 9;        // bit 23..31
  } Bits;
  UINT32    Uint32;
} CXL_HDM_DECODER_CAPABILITY_REGISTER_V3;

typedef union {
  struct {
    UINT32    InterleaveGranularity         : 4; // bit 0..3
    UINT32    InterleaveWays                : 4; // bit 4..7
    UINT32    LockOnCommit                  : 1; // bit 8
    UINT32    Commit                        : 1; // bit 9
    UINT32    Committed                     : 1; // bit 10
    UINT32    ErrorNotCommitted             : 1; // bit 11
    UINT32    TargetRangeType               : 1; // bit 12
    UINT32    BI                            : 1; // bit 13
    UINT32    UIO                           : 1; // bit 14
    UINT32    Reserved1                     : 1; // bit 15
    UINT32    UpstreamInterleaveGranularity : 4; // bit 16..19
    UINT32    UpstreamInterleaveWays        : 4; // bit 20..23
    UINT32    InterleaveSetPosition         : 4; // bit 24..27
    UINT32    Reserved2                     : 4; // bit 28..31
  } Bits;
  UINT32    Uint32;
} CXL_HDM_DECODER_CONTROL_REGISTER_V3;

// Compute Express Link Specification Revision 2.0, Version 1.0
// 8.2.5.5 CXL HDM Decoder Capability Header
#define CXL_HDM_DECODER_CAPABILITY_HEADER_VERSION_1  0x1

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.9.5.1.1 Memory Device Status Register (Memory Device Status Registers Capability Offset + 00h)
#define CXL_MEM_DEVICE_RESET_NEEDED_NONE  0x0
#define CXL_MEM_DEVICE_RESET_NEEDED_COLD  0x1
#define CXL_MEM_DEVICE_RESET_NEEDED_WARM  0x2
#define CXL_MEM_DEVICE_RESET_NEEDED_HOT   0x3
#define CXL_MEM_DEVICE_RESET_NEEDED_CXL   0x4

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.9.4 Mailbox Registers (Offset: Varies)

// Vendor ID 0x0000/0x1E98 Return Codes
#define MMB_CXL_RETURN_CODE_SUCCESS                                              0x0000
#define MMB_CXL_RETURN_CODE_BACKGROUND_COMMAND_STARTED                           0x0001
#define MMB_CXL_RETURN_CODE_INVALID_INPUT                                        0x0002
#define MMB_CXL_RETURN_CODE_UNSUPPORTED                                          0x0003
#define MMB_CXL_RETURN_CODE_INTERNAL_ERROR                                       0x0004
#define MMB_CXL_RETURN_CODE_RETRY_REQUIRED                                       0x0005
#define MMB_CXL_RETURN_CODE_BUSY                                                 0x0006
#define MMB_CXL_RETURN_CODE_MEDIA_DISABLED                                       0x0007
#define MMB_CXL_RETURN_CODE_FW_TRANSFER_IN_PROGRESS                              0x0008
#define MMB_CXL_RETURN_CODE_FW_TRANSFER_OUT_OF_ORDER                             0x0009
#define MMB_CXL_RETURN_CODE_FW_VERIFICATION_FAILED                               0x000A
#define MMB_CXL_RETURN_CODE_INVALID_SLOT                                         0x000B
#define MMB_CXL_RETURN_CODE_ACTIVATION_FAILED_FW_ROLLED_BACK                     0x000C
#define MMB_CXL_RETURN_CODE_ACTIVATION_FAILED_COLD_RESET_REQUIRED                0x000D
#define MMB_CXL_RETURN_CODE_INVALID_HANDLE                                       0x000E
#define MMB_CXL_RETURN_CODE_INVALID_PHYSICAL_ADDRESS                             0x000F
#define MMB_CXL_RETURN_CODE_INJECT_POISON_LIMIT_REACHED                          0x0010
#define MMB_CXL_RETURN_CODE_PERMANENT_MEDIA_FAILURE                              0x0011
#define MMB_CXL_RETURN_CODE_ABORTED                                              0x0012
#define MMB_CXL_RETURN_CODE_INVALID_SECURITY_STATE                               0x0013
#define MMB_CXL_RETURN_CODE_INCORRECT_PASSPHRASE                                 0x0014
#define MMB_CXL_RETURN_CODE_UNSUPPORTED_MAILBOX_OR_CCI                           0x0015
#define MMB_CXL_RETURN_CODE_INVALID_PAYLOAD_LENGTH                               0x0016
#define MMB_CXL_RETURN_CODE_INVALID_LOG                                          0x0017
#define MMB_CXL_RETURN_CODE_INTERRUPTED                                          0x0018
#define MMB_CXL_RETURN_CODE_UNSUPPORTED_FEATURE_VERSION                          0x0019
#define MMB_CXL_RETURN_CODE_UNSUPPORTED_FEATURE_SELECTION_VALUE                  0x001A
#define MMB_CXL_RETURN_CODE_FEATURE_TRANSFER_IN_PROGRESS                         0x001B
#define MMB_CXL_RETURN_CODE_FEATURE_TRANSFER_OUT_OF_ORDER                        0x001C
#define MMB_CXL_RETURN_CODE_RESOURCES_EXHAUSTED                                  0x001D
#define MMB_CXL_RETURN_CODE_INVALID_EXTENT_LIST                                  0x001E
#define MMB_CXL_RETURN_CODE_TRANSFER_OUT_OF_ORDER                                0x001F
#define MMB_CXL_RETURN_CODE_REQUEST_ABORT_NOT_SUPPORTED_BY_BACKGROUND_OPERATION  0x0020

// Vendor ID 0x0000/0x1E98 Command Opcodes
#define MMB_CXL_COMMAND_OPCODE_IDENTIFY                                0x0001
#define MMB_CXL_COMMAND_OPCODE_BACKGROUND_OPERATION_STATUS             0x0002
#define MMB_CXL_COMMAND_OPCODE_GET_RESPONSE_MESSAGE_LIMIT              0x0003
#define MMB_CXL_COMMAND_OPCODE_SET_RESPONSE_MESSAGE_LIMIT              0x0004
#define MMB_CXL_COMMAND_OPCODE_REQUEST_ABORT_BACKGROUND_OPERATION      0x0005
#define MMB_CXL_COMMAND_OPCODE_GET_EVENT_RECORDS                       0x0100
#define MMB_CXL_COMMAND_OPCODE_CLEAR_EVENT_RECORDS                     0x0101
#define MMB_CXL_COMMAND_OPCODE_GET_EVENT_INTERRUPT_POLICY              0x0102
#define MMB_CXL_COMMAND_OPCODE_SET_EVENT_INTERRUPT_POLICY              0x0103
#define MMB_CXL_COMMAND_OPCODE_GET_MCTP_EVENT_INTERRUPT_POLICY         0x0104
#define MMB_CXL_COMMAND_OPCODE_SET_MCTP_EVENT_INTERRUPT_POLICY         0x0105
#define MMB_CXL_COMMAND_OPCODE_EVENT_NOTIFICATION                      0x0106
#define MMB_CXL_COMMAND_OPCODE_GFD_ENHANCED_EVENT_NOTIFICATION         0x0107
#define MMB_CXL_COMMAND_OPCODE_GFD_TO_GAE_ENHANCED_EVENT_NOTIFICATION  0x0108
#define MMB_CXL_COMMAND_OPCODE_GET_GAM_BUFFER                          0x0109
#define MMB_CXL_COMMAND_OPCODE_SET_GAM_BUFFER                          0x010A
#define MMB_CXL_COMMAND_OPCODE_GET_FW_INFO                             0x0200
#define MMB_CXL_COMMAND_OPCODE_TRANSFER_FW                             0x0201
#define MMB_CXL_COMMAND_OPCODE_ACTIVATE_FW                             0x0202
#define MMB_CXL_COMMAND_OPCODE_GET_TIMESTAMP                           0x0300
#define MMB_CXL_COMMAND_OPCODE_SET_TIMESTAMP                           0x0301
#define MMB_CXL_COMMAND_OPCODE_GET_SUPPORTED_LOGS                      0x0400
#define MMB_CXL_COMMAND_OPCODE_GET_LOG                                 0x0401
#define MMB_CXL_COMMAND_OPCODE_GET_LOG_CAPABILITIES                    0x0402
#define MMB_CXL_COMMAND_OPCODE_CLEAR_LOG                               0x0403
#define MMB_CXL_COMMAND_OPCODE_POPULATE_LOG                            0x0404
#define MMB_CXL_COMMAND_OPCODE_GET_SUPPORTED_LOGS_SUBLIST              0x0405
#define MMB_CXL_COMMAND_OPCODE_GET_SUPPORTED_FEATURES                  0x0500
#define MMB_CXL_COMMAND_OPCODE_GET_FEATURE                             0x0501
#define MMB_CXL_COMMAND_OPCODE_SET_FEATURE                             0x0502
#define MMB_CXL_COMMAND_OPCODE_PERFORM_MAINTENANCE                     0x0600
#define MMB_CXL_COMMAND_OPCODE_IDENTIFY_PBR_COMPONENT                  0x0700
#define MMB_CXL_COMMAND_OPCODE_CLAIM_OWNERSHIP                         0x0701
#define MMB_CXL_COMMAND_OPCODE_READ_CDAT                               0x0702

typedef enum {
  CXL_EVENT_LOG_INTERRUPT_MODE_NONE         = 0x0,
  CXL_EVENT_LOG_INTERRUPT_MODE_MSI_MSIX     = 0x1,
  CXL_EVENT_LOG_INTERRUPT_MODE_FW_INTERRUPT = 0x2, // Reserved for Dynamic Capacity Events
  CXL_EVENT_LOG_INTERRUPT_MODE_RESERVED     = 0x3
} CXL_EVENT_LOG_INTERRUPT_MODE;

typedef union {
  struct {
    UINT8    InterruptMode            : 2; // CXL_EVENT_LOG_INTERRUPT_MODE
    UINT8    Reserved                 : 2;
    UINT8    FwInterruptMessageNumber : 4; // Reserved in Dynamic Capacity input payload
  } Bits;
  UINT8    Uint8;
} CXL_EVENT_LOG_INTERRUPT_SETTINGS;

typedef struct {
  CXL_EVENT_LOG_INTERRUPT_SETTINGS    InformationalEventLogInterruptSettings;
  CXL_EVENT_LOG_INTERRUPT_SETTINGS    WarningEventLogInterruptSettings;
  CXL_EVENT_LOG_INTERRUPT_SETTINGS    FailureEventLogInterruptSettings;
  CXL_EVENT_LOG_INTERRUPT_SETTINGS    FatalEventLogInterruptSettings;
  CXL_EVENT_LOG_INTERRUPT_SETTINGS    DynamicCapacityEventLogInterruptSettings; // Added in "Device Status Registers" version 2 (NOT Primary/Secondary Mailbox version 2)
} CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD;

#define CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD_SIZE_VERSION_1  (OFFSET_OF (CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD, DynamicCapacityEventLogInterruptSettings))
#define CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD_SIZE_VERSION_2  (sizeof (CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD))

#define CXL_LIB_DEVICE_STATUS_REGISTERS_SUPPORTED_VERSION  0x2

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.4.21 CXL Extended Security Capability Header
#define CXL_EXTENDED_SECURITY_CAPABILITY_HEADER_VERSION_2  0x2

// Compute Express Link Specification Revision 2.0, Version 1.0
// 8.2.4.21 CXL Extended Security Capability Header
#define CXL_EXTENDED_SECURITY_CAPABILITY_HEADER_VERSION_1  0x1

// Compute Express Link Specification Revision 3.2, Version 1.0
// 8.2.4.21 CXL Extended Security Capability Structure
// Note: This structure is the same for both version 1 and 2
typedef union {
  struct {
    UINT32    RootPortCount : 8;
    UINT32    Reserved      : 24;
  } Bits;
  UINT32    Uint32;
} CXL_EXTENDED_SECURITY_ENTRY_COUNT;

typedef enum {
  CXL_SECURITY_DEVICE_TRUST_LEVEL_TRUSTED_CXL_DEVICE      = 0x0,
  CXL_SECURITY_DEVICE_TRUST_LEVEL_TRUSTED_CXL_MEMORY_ONLY = 0x1,
  CXL_SECURITY_DEVICE_TRUST_LEVEL_UNTRUSTED_CXL_DEVICE    = 0x2
} CXL_SECURITY_DEVICE_TRUST_LEVEL;

typedef union {
  struct {
    UINT32    TrustLevel : 2; // CXL_SECURITY_DEVICE_TRUST_LEVEL
    UINT32    Reserved   : 30;
  } Bits;
  UINT32    Uint32;
} CXL_EXTENDED_SECURITY_ROOT_PORT_SECURITY_POLICY;

typedef union {
  struct {
    UINT32    PortIdentifier : 8;
    UINT32    Reserved       : 24;
  } Bits;
  UINT32    Uint32;
} CXL_EXTENDED_SECURITY_ROOT_PORT_ID;

typedef struct {
  CXL_EXTENDED_SECURITY_ROOT_PORT_SECURITY_POLICY    SecurityPolicyRegister;
  CXL_EXTENDED_SECURITY_ROOT_PORT_ID                 PortIdRegister;
} CXL_EXTENDED_SECURITY_ROOT_PORT_ENTRY;

typedef struct {
  CXL_EXTENDED_SECURITY_ENTRY_COUNT        EntryCountRegister;
  CXL_EXTENDED_SECURITY_ROOT_PORT_ENTRY    RootPortEntry[0];
} CXL_EXTENDED_SECURITY_CAPABILITY;

#define CXL_EXTENDED_SECURITY_CAPABILITY_SIZE(N)  (sizeof (CXL_EXTENDED_SECURITY_ENTRY_COUNT) + (sizeof (CXL_EXTENDED_SECURITY_ROOT_PORT_ENTRY) * (N)))

// A structure to hold all the information needed to program a HDM Decoder
// This is used by CxlLibProgramHdmDecoders
typedef struct {
  UINT64     Base;                  // The full Host Physical Address (HPA) of the space the decoder covers
  UINT64     Size;                  // The size of the space the decoder covers in bytes
  UINT16     InterleaveGranularity; // The interleave granularity of the space the decoder covers in bytes
  UINT8      InterleaveWays;        // The number of target ports that are inteleaved together by the decoder
  BOOLEAN    LockOnCommit;          // If TRUE, the decoder will be locked on commit
  BOOLEAN    HostOnlyCoherent;      // TRUE for HDM-H, FALSE for HDM-D and HDM-DB

  union {
    UINT64    DpaSkip;                     // The DPA Skip value for the decoder (only used for devices)
    UINT8     TargetList[sizeof (UINT64)]; // The list of target ports that are inteleaved together by the decoder (only used for HB/Switch)
  };

  // Version 3 bits
  BOOLEAN    BIPermitted;                   // If TRUE, the device is permitted to issue BISnp requests to this range
  BOOLEAN    UIO;                           // If TRUE, the device can use UIO
  UINT16     UpstreamInterleaveGranularity; // The aggregate interleave granularity applied to the HPA by the HDM decode stages that are upstream of this port
  UINT8      UpstreamInterleaveWays;        // The aggregate Interleave ways produced by HDM decode stages that are upstream of this port
  UINT8      InterleaveSetPosition;         // The position of this component in the interleave set formed when all HDM decode stages that are upstream of this port are considered. Expressed as a 0-based quantity.
} CXL_HDM_DECODER_INFO;

#define CXL_LIB_HDM_DECODER_CAPABILITY_SUPPORTED_VERSION  0x3

extern CONST UINT8  mCxlType3ClassCode[3];
extern CONST UINT8  mCxlFmSwitchClassCode[3];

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

  @param[in] PciIo                     Pci Io Protocol if McapType needs to be inferred.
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
  IN EFI_PCI_IO_PROTOCOL  *PciIo OPTIONAL,
  IN UINT64               DeviceBase,
  IN UINT16               McapId,
  IN UINT8                McapType,
  OUT UINT64              *CapabilityHeaderAddress OPTIONAL,
  OUT INT8                *Version OPTIONAL
  );

/** Decode Hdm Decoder Count

  @param[in] EncodedHdmDecoderCount  Encoded number of HDM decoders.
  @param[out] HdmDecoderCount        Decoded number of HDM decoders.

  @retval EFI_SUCCESS            Successfully decoded HDM decoder count.
  @retval EFI_INVALID_PARAMETER  HdmDecoderCount is 0.
  @retval EFI_UNSUPPORTED        HDM decoder count is not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibDecodeHdmDecoderCount (
  IN UINT8   EncodedHdmDecoderCount,
  OUT UINT8  *HdmDecoderCount
  );

/** Decode Hdm Decoder Count

  @param[in] EncodedHdmDecoderCount  Encoded number of HDM decoders.
  @param[out] HdmDecoderCount        Decoded number of HDM decoders.

  @retval EFI_SUCCESS            Successfully decoded HDM decoder count.
  @retval EFI_INVALID_PARAMETER  HdmDecoderCount is 0.
  @retval EFI_UNSUPPORTED        HDM decoder count is not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibDecodeHdmDecoderCount (
  IN UINT8   EncodedHdmDecoderCount,
  OUT UINT8  *HdmDecoderCount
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

/**
  Decode the interleave granularity from the CXL HDM Decoder Control register.

  @param[in] EncodedInterleaveGranularity The encoded interleave granularity.
  @param[out] InterleaveGranularity       The decoded interleave granularity.

  @retval EFI_SUCCESS            Successfully decoded the interleave granularity.
  @retval EFI_INVALID_PARAMETER  EncodedInterleaveGranularity is not supported.
**/
EFI_STATUS
EFIAPI
CxlLibDecodeHdmDecoderInterleaveGranularity (
  IN UINT8    EncodedInterleaveGranularity,
  OUT UINT16  *InterleaveGranularity
  );

/**
  Encode the interleave granularity into the CXL HDM Decoder Control register.

  @param[in] InterleaveGranularity The interleave granularity.
  @param[out] EncodedInterleaveGranularity The encoded interleave granularity.

  @retval EFI_SUCCESS            Successfully encoded the interleave granularity.
  @retval EFI_INVALID_PARAMETER  InterleaveGranularity is not supported.
**/
EFI_STATUS
EFIAPI
CxlLibEncodeHdmDecoderInterleaveGranularity (
  IN UINT16  InterleaveGranularity,
  OUT UINT8  *EncodedInterleaveGranularity
  );

/**
  Decode the interleave ways from the CXL HDM Decoder Control register.

  @param[in] EncodedInterleaveWays The encoded interleave ways.
  @param[out] InterleaveWays       The decoded interleave ways.

  @retval EFI_SUCCESS            Successfully decoded the interleave ways.
  @retval EFI_INVALID_PARAMETER  EncodedInterleaveWays is not supported.

**/
EFI_STATUS
EFIAPI
CxlLibDecodeHdmDecoderInterleaveWays (
  IN UINT8   EncodedInterleaveWays,
  OUT UINT8  *InterleaveWays
  );

/**
  Encode the interleave ways into the CXL HDM Decoder Control register.

  @param[in] InterleaveWays         The number of interleave ways.
  @param[out] EncodedInterleaveWays The encoded interleave ways.

  @retval EFI_SUCCESS            Successfully encoded the interleave ways.
  @retval EFI_INVALID_PARAMETER  InterleaveWays is not supported.

**/
EFI_STATUS
EFIAPI
CxlLibEncodeHdmDecoderInterleaveWays (
  IN UINT8   InterleaveWays,
  OUT UINT8  *EncodedInterleaveWays
  );

/**
  Program the HDM decoders for a given component.

  @param[in] ComponentRegistersBase The base address of the component registers for the device or HB/Switch.
  @param[in] IsDevice               TRUE if the component is a device, FALSE if it is a HB/Switch.
  @param[in] PoisonOnDecodeError    TRUE to enable poison on decode errors, FALSE to disable.
  @param[in] SwVersion              The HDM Decoder Capability version of the software that is calling this API.
  @param[in] HdmDecoderInfoCount    The number of HDM decoder information structures.
  @param[in] HdmDecoderInfo         An array of HDM decoder information structures. The array must be sorted by Base address.

  @retval EFI_SUCCESS            Successfully programmed the HDM decoders.
  @retval EFI_INVALID_PARAMETER  HdmDecoderInfoCount is greater than the number of decoders supported by the component.
  @retval EFI_UNSUPPORTED        The HDM decoder capability is not supported by the component.

**/
EFI_STATUS
EFIAPI
CxlLibProgramHdmDecoders (
  IN UINT64                ComponentRegistersBase,
  IN BOOLEAN               IsDevice,
  IN BOOLEAN               PoisonOnDecodeError,
  IN UINT8                 SwVersion,
  IN UINT8                 HdmDecoderInfoCount,
  IN CXL_HDM_DECODER_INFO  *HdmDecoderInfo
  );

/**
  Read CXL Extended Security Capability.

  If the ExtendedSecurityCapability pointer points to NULL, then a buffer will be allocated and the Extended Security Capability will be read into the buffer.
  Otherwise, the Extended Security Capability will be read into the buffer pointed to by the ExtendedSecurityCapability pointer using the RootPortCount field in the
  existing buffer's EntryCountRegister field to determine the size of the passed in buffer.

  @param[in] ExtendedSecurityCapabilityBase     Base address of the Extended Security Capability.
  @param[out] ExtendedSecurityCapabilityBuffer  Buffer to store the Extended Security Capability.

  @retval EFI_SUCCESS            Successfully read Extended Security Capability.
  @retval EFI_OUT_OF_RESOURCES   Not enough memory to allocate the buffer.
  @retval EFI_INVALID_PARAMETER  ExtendedSecurityCapabilityBase is 0 or ExtendedSecurityCapabilityBuffer is NULL.

**/
EFI_STATUS
EFIAPI
CxlLibReadExtendedSecurityCapability (
  IN UINT64                             ExtendedSecurityCapabilityBase,
  OUT CXL_EXTENDED_SECURITY_CAPABILITY  **ExtendedSecurityCapabilityBuffer
  );

/**
  Write CXL Extended Security Capability Trust Level.

  @param[in] ExtendedSecurityCapabilityBase     Base address of the Extended Security Capability.
  @param[in] RootPortId                         Id of the Root Port to write the Trust Level for.
  @param[in] TrustLevel                         Trust Level to write.
  @param[in] ExtendedSecurityCapabilityBuffer   Pointer to the Extended Security Capability buffer.
                                                If it points to NULL, then a buffer will be allocated and the Extended Security Capability will be read into the buffer.
                                                Otherwise, it will be assumed that the buffer is correct.

  @retval EFI_SUCCESS            Successfully wrote Extended Security Capability Trust Level.
  @retval EFI_INVALID_PARAMETER  ExtendedSecurityCapabilityBase is 0 or RootPortId is invalid.
  @retval EFI_OUT_OF_RESOURCES   Not enough memory to allocate the buffer.

**/
EFI_STATUS
EFIAPI
CxlLibWriteExtendedSecurityCapabilityTrustLevel (
  IN UINT64                            ExtendedSecurityCapabilityBase,
  IN UINT8                             RootPortId,
  IN CXL_SECURITY_DEVICE_TRUST_LEVEL   TrustLevel,
  IN CXL_EXTENDED_SECURITY_CAPABILITY  **ExtendedSecurityCapabilityBuffer OPTIONAL
  );

/**
  Set the Event Log Interrupt Policy.

  Note: Payload size is calculated based on the DeviceStatusRegistersVersion parameter.

  @param[in] MailboxRegistersBase             Base address of the Mailbox registers to use.
  @param[in] DeviceStatusRegistersVersion     Version of the Device Status Registers.
                                              This is used to calculate the payload size of the Event Interrupt Policy.
  @param[in] EventInterruptPolicy             The Event Interrupt Policy to set.

  @retval EFI_SUCCESS            Successfully set the Event Log Interrupt Policy.
  @retval EFI_UNSUPPORTED        DeviceStatusRegistersVersion is greater than what this code supports.
  @retval EFI_INVALID_PARAMETER  MailboxRegistersBase is 0 or EventInterruptPolicy is NULL.
  @retval Others                 Other error.
**/
EFI_STATUS
EFIAPI
CxlLibSetEventLogInterruptPolicy (
  IN UINT64                                    MailboxRegistersBase,
  IN INT8                                      DeviceStatusRegistersVersion,
  IN CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD  *EventInterruptPolicy
  );

/**
  Get the Event Log Interrupt Policy.

  Note: Payload size is calculated based on the DeviceStatusRegistersVersion parameter.

  @param[in] MailboxRegistersBase             Base address of the Mailbox registers to use.
  @param[in] DeviceStatusRegistersVersion     Version of the Device Status Registers.
                                              This is used to calculate the payload size of the Event Interrupt Policy.
  @param[out] EventInterruptPolicy            The Event Interrupt Policy to populate.

  @retval EFI_SUCCESS            Successfully got the Event Log Interrupt Policy.
  @retval EFI_UNSUPPORTED        DeviceStatusRegistersVersion is greater than what this code supports.
  @retval EFI_INVALID_PARAMETER  MailboxRegistersBase is 0 or EventInterruptPolicy is NULL.
  @retval Others                 Other error.
**/
EFI_STATUS
EFIAPI
CxlLibGetEventLogInterruptPolicy (
  IN UINT64                                     MailboxRegistersBase,
  IN INT8                                       DeviceStatusRegistersVersion,
  OUT CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD  *EventInterruptPolicy
  );

#endif // __CXL_LIB_H__
