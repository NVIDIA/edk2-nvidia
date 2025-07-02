/** @file
*
*  Cxl Entity Protocol definition.
*
*  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#ifndef __CXL_ENTITY_PROTOCOL_H__
#define __CXL_ENTITY_PROTOCOL_H__

#include <Uefi/UefiBaseType.h>

#include <Library/Cdat_1_04.h>
#include <IndustryStandard/Cxl.h>

typedef enum {
  CXL_HOST_BRIDGE = 0,
  CXL_ROOT_PORT,
  CXL_UPSTREAM_PORT,
  CXL_DOWNSTREAM_PORT,
  CXL_TYPE1_DEVICE,
  CXL_TYPE2_DEVICE,
  CXL_TYPE3_DEVICE,

  CXL_ENTITY_TYPE_MAX
} CXL_ENTITY_TYPE;

typedef struct {
  UINT32    Devices;             // DVSEC ID 0x0000
  UINT32    NonCxlFunctions;     // DVSEC ID 0x0002
  UINT32    ExtensionsForPorts;  // DVSEC ID 0x0003
  UINT32    GpfForPorts;         // DVSEC ID 0x0004
  UINT32    GpfForDevices;       // DVSEC ID 0x0005
  UINT32    FlexBus;             // DVSEC ID 0x0007
  UINT32    RegisterLocator;     // DVSEC ID 0x0008
  UINT32    MLD;                 // DVSEC ID 0x0009
  UINT32    TestCapability;      // DVSEC ID 0x000A
} DVSEC_OFFSETS;

typedef struct {
  UINT64    ComponentRegisters;               // CXL_REGISTER_BLOCK_ID_COMPONENT
  UINT64    VirtualizationAclRegisters;       // CXL_REGISTER_BLOCK_ID_BAR_VIRTUALIZATION_ACL
  UINT64    DeviceRegisters;                  // CXL_REGISTER_BLOCK_ID_DEVICE
  UINT32    CpmuRegistersCount;
  UINT64    *CpmuRegisters;                   // CXL_REGISTER_BLOCK_ID_CPMU
  UINT32    ChmuRegistersCount;
  UINT64    *ChmuRegisters;                   // CXL_REGISTER_BLOCK_ID_CHMU
  UINT32    DesignatedVendorSpecificRegistersCount;
  UINT64    *DesignatedVendorSpecificRegisters; // CXL_REGISTER_BLOCK_ID_DESIGNATED_VENDOR_SPECIFIC
} CXL_REGISTER_OFFSETS;

// Understanding of how range registers and CDAT interplay:
// - HDM_Count is the number of ranges registers
// - DSMAS ranges fall under one of the range registers
// - If we have 2 range registers, then the 2nd is for NonVolatile memory
// - If we have 1 range register, that is for everything (hopefully only one volatility)
// - Range size should report the max requested size for all the DSMAS in the range
// - Range reports the desired interleave granularity
// - I should gather the volatile & non-volatile DSMAS separately, and calculate min DPA and max DPA for each
// - I should compare those DPA ranges to the Range register sizes

typedef struct {
  UINT32    EfiMemoryType;
  UINT64    EfiMemoryAttributes;
  UINT64    DpaOffsetFromDsmas;
  UINT64    MemorySize;
} CXL_DSEMTS_INFO;

typedef struct {
  DSMAS_STRUCTURE    *Dsmas;

  // Memory ranges
  UINT32             DsemtsCount;
  CXL_DSEMTS_INFO    *Dsemts;
} CXL_MEMORY_DSMAS_INFO;

typedef struct {
  CXL_DVSEC_CXL_DEVICE_RANGE_SIZE_LOW    Attributes;

  // Decoded fields
  UINT64                                 DesiredSize;
  UINT32                                 DesiredInterleaveGranularity;

  // CDAT info
  UINT32                                 DsmasCount;
  CXL_MEMORY_DSMAS_INFO                  *DsmasInfo;

  // Programming info
  UINT64                                 HostPhysicalAddress;
} CXL_MEMORY_RANGE_INFO;

//
// Define for forward reference.
//
typedef struct _CXL_ENTITY_PROTOCOL CXL_ENTITY_PROTOCOL;

// CXL_ENTITY_PROTOCOL protocol structure.
struct _CXL_ENTITY_PROTOCOL {
  EFI_HANDLE               Handle;
  CXL_ENTITY_TYPE          Type;

  // Hierarchy Info
  UINTN                    Socket;
  UINTN                    Segment;
  UINTN                    Bus;
  UINTN                    Device;
  UINTN                    Function;
  CHAR16                   Name[17]; // S:SE:BU:DE:FU TY\0

  CXL_ENTITY_PROTOCOL      *Parent;
  UINT8                    ParentPortNumber;
  UINT32                   ChildCount;
  CXL_ENTITY_PROTOCOL      **Children;

  // Offset Info
  DVSEC_OFFSETS            DvsecOffsets;
  CXL_REGISTER_OFFSETS     RegisterOffsets;

  // Proximity Info
  BOOLEAN                  ProximityDomainValid;
  UINT32                   ProximityDomain;

  // Memory Info
  CDAT_HEADER              *Cdat;
  UINT8                    HdmDecoderCount;
  UINT32                   RangeCount;
  CXL_MEMORY_RANGE_INFO    *RangeInfo; // Maps to Range registers in devices, and stores Range info for HDM programming in other types

  // Memory Region Info
  UINT32                   MemoryRegionCount;
  EFI_HANDLE               *MemoryRegionHandles;
};

#endif /* __CXL_ENTITY_PROTOCOL_H__ */
