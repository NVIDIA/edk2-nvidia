/** @file
*
*  Cxl Memory Region definition.
*
*  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#ifndef __CXL_MEMORY_REGION_H__
#define __CXL_MEMORY_REGION_H__

#include <IndustryStandard/Cxl.h>

#include <Uefi/UefiBaseType.h>

#include <Library/NumaInfoLib.h>

//
// Define for forward reference.
//
typedef struct _CXL_MEMORY_REGION CXL_MEMORY_REGION;

// CXL_MEMORY_REGION protocol structure.
struct _CXL_MEMORY_REGION {
  EFI_HANDLE           SelfHandle;
  EFI_HANDLE           AssociatedCxlEntityHandle;

  UINT32               SupportedInterleaveWaysMask; // Bitmask of supported interleave ways. Bit 0 isn't used. Bit 1 is 1-way interleave, bit 2 is 2-way, etc.
  BOOLEAN              A11To8Capable;               // True if all devices below support 256B to 2KB interleave granularity
  BOOLEAN              A14To12Capable;              // True if alldevices below support 4KB to 16KB interleave granularity

  // Hierarchy Info
  CXL_MEMORY_REGION    *ParentRegion;          // NULL if top level region
  UINT8                ParentTargetPortNumber; // The parent's TargetPortNumber for this region
  // If this is a leaf region (ie. a device entity), then ChildRegions should be NULL and ChildRegionCount should be 0
  // Otherwise, if InterleaveWays is 1, then the child regions can be separate concatenated regions in the same child entity in the hierarchy
  // Otherwise, if InterleaveWays is > 1, then the child regions are in order of interleave targets and must all be in different child entities in the hierarchy
  UINT32               ChildRegionCount;
  CXL_MEMORY_REGION    **ChildRegions;

  // Memory Info
  UINT64               HostPhysicalAddress;
  UINT64               Size;
  UINT32               InterleaveGranule;
  UINT32               InterleaveWays;
  UINT32               UpstreamInterleaveWays;
  UINT32               UpstreamInterleavePosition;

  // Attributes
  union {
    struct {
      UINT16    DeviceCoherent           : 1;
      UINT16    HostOnlyCoherent         : 1;
      UINT16    Volatile                 : 1;
      UINT16    Persistent               : 1;
      UINT16    FixedDeviceConfiguration : 1;
      UINT16    BI                       : 1;
      UINT16    Reserved                 : 8;
      UINT16    HasType2Memory           : 1;
      UINT16    ReadOnly                 : 1;
    } Bits;
    UINT16    Uint16;
  } Attributes;
  UINT64                 EfiMemoryAttributes;
  UINT64                 EfiMemoryType;

  // NUMA Info - performance for the hops from this CXL entity down to the leaf regions
  NUMA_DISTANCE_BASES    NumaDistanceBases;
  NUMA_DISTANCES         NumaDistances;

  // Proximity Info
  BOOLEAN                ProximityDomainValid;
  UINT32                 ProximityDomain;

  // Device Info - only valid for leaf regions
  UINT64                 DpaOffset;
};

#endif /* __CXL_MEMORY_REGION_H__ */
