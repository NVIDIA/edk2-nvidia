/** @file

  CDAT 1.04 definitions

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef _CDAT_1_04_H_
#define _CDAT_1_04_H_

#include <Uefi.h>

// All structures and defines are based on the following specification, unless otherwise noted.
// Coherent Device Attribute Table (CDAT) Specification
// Revision 1.04
// November 2023

#define CDAT_HEADER_REVISION          0x03
#define CDAT_HEADER_REVISION_MINIMUM  0x01

typedef struct {
  UINT32    Length;
  UINT8     Revision;
  UINT8     Checksum;
  UINT8     Reserved[6];
  UINT32    Sequence;
} CDAT_HEADER;

#define CDAT_STRUCTURE_OFFSET  0x10

#define CDAT_STRUCTURE_TYPE_DSMAS    0x00
#define CDAT_STRUCTURE_TYPE_DSLBIS   0x01
#define CDAT_STRUCTURE_TYPE_DSMSCIS  0x02
#define CDAT_STRUCTURE_TYPE_DSIS     0x03
#define CDAT_STRUCTURE_TYPE_DSEMTS   0x04
#define CDAT_STRUCTURE_TYPE_SSLBIS   0x05

typedef struct {
  UINT8     Type;
  UINT8     Reserved[1];
  UINT16    Length;
} CDAT_STRUCTURE_HEADER;

typedef union {
  struct {
    UINT8    Reserved                                      : 2;
    UINT8    NonVolatile                                   : 1;
    UINT8    Sharable                                      : 1; // Added in rev 2
    UINT8    HardwareManagedCoherency                      : 1; // Added in rev 2
    UINT8    InterconnectSpecificDynamicCapacityManagement : 1; // Added in rev 2
    UINT8    ReadOnly                                      : 1; // Added in rev 3
    UINT8    Reserved2                                     : 1;
  } Bits;
  UINT8    Uint8;
} DSMAS_FLAGS;

typedef struct {
  CDAT_STRUCTURE_HEADER    Header;
  UINT8                    DsmadHandle;
  DSMAS_FLAGS              Flags;
  UINT8                    Reserved[2];
  UINT64                   DpaBase;
  UINT64                   DpaLength;
} DSMAS_STRUCTURE;

// DSLBIS_FLAGS based on
// Advanced Configuration and Power Interface (ACPI) Specification
// Release 6.5
// Aug 29, 2022
// Table 5.148: System Locality Latency and Bandwidth Information Structure

#define DSLBIS_FLAGS_MEMORY_HIERARCHY_MEMORY                       0x00
#define DSLBIS_FLAGS_MEMORY_HIERARCHY_1ST_LEVEL_MEMORY_SIDE_CACHE  0x01
#define DSLBIS_FLAGS_MEMORY_HIERARCHY_2ND_LEVEL_MEMORY_SIDE_CACHE  0x02
#define DSLBIS_FLAGS_MEMORY_HIERARCHY_3RD_LEVEL_MEMORY_SIDE_CACHE  0x03

#define DSLBIS_FLAGS_ACCESS_ATTRIBUTES_MINIMUM_TRANSFER_SIZE     0x01
#define DSLBIS_FLAGS_ACCESS_ATTRIBUTES_NON_SEQUENTIAL_TRANSFERS  0x02

typedef union {
  struct {
    UINT8    MemoryHierarchy  : 4;
    UINT8    AccessAttributes : 2;
    UINT8    Reserved         : 2;
  } Bits;
  UINT8    Uint8;
} DSLBIS_FLAGS;

// DSLBIS_DATA_TYPE based on
// Advanced Configuration and Power Interface (ACPI) Specification
// Release 6.5
// Aug 29, 2022
// Table 5.148: System Locality Latency and Bandwidth Information Structure

typedef enum {
  // With DSLBIS_FLAGS_MEMORY_HIERARCHY_MEMORY
  LBIS_DATA_TYPE_ACCESS_LATENCY   = 0,
  LBIS_DATA_TYPE_READ_LATENCY     = 1,
  LBIS_DATA_TYPE_WRITE_LATENCY    = 2,
  LBIS_DATA_TYPE_ACCESS_BANDWIDTH = 3,
  LBIS_DATA_TYPE_READ_BANDWIDTH   = 4,
  LBIS_DATA_TYPE_WRITE_BANDWIDTH  = 5,

  // With DSLBIS_FLAGS_MEMORY_HIERARCHY_1ST/2ND/3RD_LEVEL_MEMORY_SIDE_CACHE
  LBIS_DATA_TYPE_ACCESS_HIT_LATENCY   = 0,
  LBIS_DATA_TYPE_READ_HIT_LATENCY     = 1,
  LBIS_DATA_TYPE_WRITE_HIT_LATENCY    = 2,
  LBIS_DATA_TYPE_ACCESS_HIT_BANDWIDTH = 3,
  LBIS_DATA_TYPE_READ_HIT_BANDWIDTH   = 4,
  LBIS_DATA_TYPE_WRITE_HIT_BANDWIDTH  = 5
} LBIS_DATA_TYPE;

typedef union {
  struct {
    UINT16    IngressToInitiator;
    UINT16    Reserved[2];
  } Type1;
  struct {
    UINT16    IngressToMemory;
    UINT16    EgressToInitiator;
    UINT16    InitiatorToMemory;
  } Type2;
  struct {
    UINT16    IngressToMemory;
    UINT16    Reserved[2];
  } Type3;
  struct {
    UINT16    IngressToMemorySideCache;
    UINT16    Reserved[2];
  } Cache;
  UINT16    Uint16[3];
} DSLBIS_ENTRY;

typedef struct {
  CDAT_STRUCTURE_HEADER    Header;
  UINT8                    Handle;
  DSLBIS_FLAGS             Flags;
  UINT8                    DataType; // LBIS_DATA_TYPE
  UINT8                    Reserved[1];
  UINT64                   EntryBaseUnit;
  DSLBIS_ENTRY             Entry;
  UINT8                    Reserved2[2];
} DSLBIS_STRUCTURE;

// DSMSCIS_CACHE_ATTRIBUTES based on
// Advanced Configuration and Power Interface (ACPI) Specification
// Release 6.5
// Aug 29, 2022
// Table 5.149: Memory Side Cache Information Structure

#define DSMSCIS_CACHE_ATTRIBUTES_CACHE_ASSOCIATIVITY_NONE                    0
#define DSMSCIS_CACHE_ATTRIBUTES_CACHE_ASSOCIATIVITY_DIRECT_MAPPED           1
#define DSMSCIS_CACHE_ATTRIBUTES_CACHE_ASSOCIATIVITY_COMPLEX_CACHE_INDEXING  2

#define DSMSCIS_CACHE_ATTRIBUTES_WRITE_POLICY_NONE           0
#define DSMSCIS_CACHE_ATTRIBUTES_WRITE_POLICY_WRITE_BACK     1
#define DSMSCIS_CACHE_ATTRIBUTES_WRITE_POLICY_WRITE_THROUGH  2

typedef union {
  struct {
    UINT32    TotalCacheLevels   : 4;
    UINT32    CacheLevel         : 4;
    UINT32    CacheAssociativity : 4;
    UINT32    WritePolicy        : 4;
    UINT32    CacheLineSize      : 16;
  } Bits;
  UINT32    Uint32;
} DSMSCIS_CACHE_ATTRIBUTES;

typedef struct {
  CDAT_STRUCTURE_HEADER       Header;
  UINT8                       DsmasHandle;
  UINT8                       Reserved[3];
  UINT64                      MemorySideCacheSize;
  DSMSCIS_CACHE_ATTRIBUTES    CacheAttributes;
} DSMSCIS_STRUCTURE;

typedef union {
  struct {
    UINT8    InitiatorWithMemoryAttached : 1;
    UINT8    Reserved                    : 7;
  } Bits;
  UINT8    Uint8;
} DSIS_FLAGS;

typedef struct {
  CDAT_STRUCTURE_HEADER    Header;
  DSIS_FLAGS               Flags;
  UINT8                    Handle;
  UINT8                    Reserved[2];
} DSIS_STRUCTURE;

typedef enum {
  DSEMTS_EFI_CONVENTIONAL_MEMORY                   = 0,
  DSEMTS_EFI_CONVENTIONAL_MEMORY_WITH_SP_ATTRIBUTE = 1,
  DSEMTS_EFI_RESERVED_MEMORY                       = 2,
  DSEMTS_EFI_UNUSABLE_MEMORY                       = 3    // Added in rev 3
} DSEMTS_EFI_MEMORY_TYPE;

typedef struct {
  CDAT_STRUCTURE_HEADER    Header;
  UINT8                    DsmasHandle;
  UINT8                    EfiMemoryType;
  UINT8                    Reserved[2];
  UINT64                   DpaOffset;
  UINT64                   DpaLength;
} DSEMTS_STRUCTURE;

#define SSLB_ENTRY_PORT_ANY       0xFFFF
#define SSLB_ENTRY_PORT_UPSTREAM  0x0100

typedef struct {
  UINT16    PortXId;
  UINT16    PortYId;
  UINT16    LatencyOrBandwidth;
  UINT8     Reserved[2];
} SSLB_ENTRY;

typedef struct {
  CDAT_STRUCTURE_HEADER    Header;
  UINT8                    DataType; // LBIS_DATA_TYPE
  UINT8                    Reserved[3];
  UINT64                   EntryBaseUnit;
  SSLB_ENTRY               Entry[0];
} SSLBIS_STRUCTURE;

#endif // _CDAT_1_04_H_
