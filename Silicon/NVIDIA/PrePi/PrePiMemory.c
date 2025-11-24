/** @file
*
*  SPDX-FileCopyrightText: Copyright (c) 2018-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*  Copyright (c) 2013-2015, ARM Limited. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#include <Library/ArmPlatformLib.h>
#include <Library/NVIDIADebugLib.h>
#include <Pi/PiHob.h>
#include <Uefi/UefiSpec.h>
#include <Library/ArmMmuLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/HobLib.h>
#include <Library/PcdLib.h>
#include <Library/PrePiHobListPointerLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/SystemResourceLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/PlatformResourceLib.h>
#include <Guid/MemoryTypeInformation.h>

// Initial memory needed for GCD
#define MINIMUM_INITIAL_MEMORY_SIZE  SIZE_64KB

STATIC
BOOLEAN
ResourceNeedsWriteBackMapping (
  IN EFI_HOB_RESOURCE_DESCRIPTOR  *Resource
  )
{
  if (Resource->ResourceType == EFI_RESOURCE_SYSTEM_MEMORY) {
    return TRUE;
  }

  // Usable carveouts are reserved from the OS, but firmware can still access
  // them as normal DRAM before ExitBootServices().
  return (Resource->ResourceType == EFI_RESOURCE_MEMORY_RESERVED) &&
         ((Resource->ResourceAttribute &
           EFI_RESOURCE_ATTRIBUTE_WRITE_BACK_CACHEABLE) != 0);
}

/**
  Calculate total memory bin size neeeded.

  @return The total memory bin size neeeded.

**/
UINT64
CalculateTotalMemoryBinSizeNeeded (
  VOID
  )
{
  UINTN                        Index;
  UINT64                       TotalSize;
  EFI_HOB_GUID_TYPE            *GuidHob;
  EFI_MEMORY_TYPE_INFORMATION  *EfiMemoryTypeInformation;
  UINTN                        DataSize;

  TotalSize = 0;
  //
  // Loop through each memory type in the order specified by the gMemoryTypeInformation[] array
  //

  GuidHob = GetFirstGuidHob (&gEfiMemoryTypeInformationGuid);
  if (GuidHob != NULL) {
    EfiMemoryTypeInformation = GET_GUID_HOB_DATA (GuidHob);
    DataSize                 = GET_GUID_HOB_DATA_SIZE (GuidHob);
    if ((EfiMemoryTypeInformation != NULL) && (DataSize > 0) && (DataSize <= (EfiMaxMemoryType + 1) * sizeof (EFI_MEMORY_TYPE_INFORMATION))) {
      TotalSize = 0;
      for (Index = 0; EfiMemoryTypeInformation[Index].Type != EfiMaxMemoryType; Index++) {
        TotalSize += EFI_PAGES_TO_SIZE (EfiMemoryTypeInformation[Index].NumberOfPages);
      }
    }
  }

  return TotalSize;
}

/**
  Finds a memory hob that contains the specified address

  @param[in] MemoryAddress      Address to look for in a HOB.

  @return Hob that contains the address, NULL if not found
**/
STATIC
EFI_HOB_RESOURCE_DESCRIPTOR *
FindMemoryHob (
  IN EFI_PHYSICAL_ADDRESS  MemoryAddress
  )
{
  EFI_PEI_HOB_POINTERS  HobPtr;

  HobPtr.Raw = GetHobList ();
  while ((HobPtr.Raw = GetNextHob (EFI_HOB_TYPE_RESOURCE_DESCRIPTOR, HobPtr.Raw)) != NULL) {
    if ((HobPtr.ResourceDescriptor->ResourceType == EFI_RESOURCE_SYSTEM_MEMORY) &&
        (MemoryAddress >= HobPtr.ResourceDescriptor->PhysicalStart) &&
        (MemoryAddress <= (HobPtr.ResourceDescriptor->PhysicalStart + HobPtr.ResourceDescriptor->ResourceLength - 1)))
    {
      return HobPtr.ResourceDescriptor;
    }

    HobPtr.Raw = GET_NEXT_HOB (HobPtr);
  }

  return NULL;
}

/**
  Migrate Hob list to the new region.

  @param[in] RegionStart              The region to migrate the HOB list to.
  @param[in] RegionSize               Region size of the new region.

  @retval EFI_SUCCESS                 Hob list moved.
  @return others                      Other error.
**/
STATIC
EFI_STATUS
MigrateHobList (
  IN EFI_PHYSICAL_ADDRESS  RegionStart,
  IN UINTN                 RegionSize
  )
{
  EFI_HOB_HANDOFF_INFO_TABLE   *OldHob;
  EFI_PHYSICAL_ADDRESS         OldHobAddress;
  EFI_HOB_HANDOFF_INFO_TABLE   *NewHob;
  EFI_HOB_RESOURCE_DESCRIPTOR  *ResourceHob;
  UINTN                        MemorySizeNeeded;

  OldHob        = (EFI_HOB_HANDOFF_INFO_TABLE *)PrePeiGetHobList ();
  OldHobAddress = (EFI_PHYSICAL_ADDRESS)OldHob;

  // These are corrupt checks if these fail boot can't happen
  ASSERT (OldHob->EfiFreeMemoryBottom > OldHobAddress);
  ASSERT (OldHob->EfiFreeMemoryTop >= OldHob->EfiFreeMemoryBottom);
  ASSERT (OldHob->EfiEndOfHobList > OldHobAddress);

  MemorySizeNeeded = PcdGet64 (PcdExpectedPeiMemoryUsage);
  if (MemorySizeNeeded != 0) {
    MemorySizeNeeded += CalculateTotalMemoryBinSizeNeeded () + MINIMUM_INITIAL_MEMORY_SIZE;
    MemorySizeNeeded  = EFI_PAGES_TO_SIZE (EFI_SIZE_TO_PAGES (MemorySizeNeeded));

    if ((OldHob->EfiMemoryTop - OldHob->EfiMemoryBottom) >= MemorySizeNeeded) {
      return EFI_SUCCESS;
    }

    // Split the region so only specified size is marked as tested
    ResourceHob = FindMemoryHob (RegionStart);
    // This should never happen as we create this hob in same module
    ASSERT ((ResourceHob != NULL) && (ResourceHob->PhysicalStart == RegionStart));

    if (RegionSize > MemorySizeNeeded) {
      ResourceHob->ResourceLength = MemorySizeNeeded;
      BuildResourceDescriptorHob (
        EFI_RESOURCE_SYSTEM_MEMORY,
        ResourceHob->ResourceAttribute,
        RegionStart + MemorySizeNeeded,
        RegionSize - MemorySizeNeeded
        );
      RegionSize = MemorySizeNeeded;
    } else if (RegionSize > MemorySizeNeeded) {
      DEBUG ((DEBUG_WARN, "Memory needed 0x%llx is more than region size 0x%llx\r\n", MemorySizeNeeded, RegionSize));
    }

    ResourceHob->ResourceAttribute |= EFI_RESOURCE_ATTRIBUTE_TESTED;
  }

  if (RegionSize <= (OldHob->EfiFreeMemoryTop - OldHobAddress)) {
    // Free area is not larger then current, do not move Hob list.
    return EFI_SUCCESS;
  }

  // Move Hob list to take full region
  NewHob = (VOID *)RegionStart;
  CopyMem (NewHob, OldHob, OldHob->EfiFreeMemoryBottom - OldHobAddress);
  NewHob->EfiEndOfHobList     = RegionStart + OldHob->EfiEndOfHobList - OldHobAddress;
  NewHob->EfiFreeMemoryBottom = RegionStart + OldHob->EfiFreeMemoryBottom - OldHobAddress;
  NewHob->EfiFreeMemoryTop    = RegionStart + RegionSize;
  NewHob->EfiMemoryBottom     = RegionStart;
  NewHob->EfiMemoryTop        = RegionStart + RegionSize;

  PrePeiSetHobList ((VOID *)NewHob);

  // Mark old HOB list as allocated to protect existing AllocatePool entries
  BuildMemoryAllocationHob (
    OldHob->EfiMemoryBottom,
    ALIGN_VALUE ((OldHob->EfiEndOfHobList - OldHobAddress), EFI_PAGE_SIZE),
    EfiBootServicesData
    );

  return EFI_SUCCESS;
}

/**
  Adds DTB and BLParams to MMU

**/
EFI_STATUS
EFIAPI
MapCorePlatformMemory (
  VOID
  )
{
  UINTN                 ChipID;
  NVDA_MEMORY_REGION    *DramPageBlacklistInfo;
  EFI_STATUS            Status;
  EFI_PHYSICAL_ADDRESS  Addr;
  UINTN                 Size;

  ChipID = TegraGetChipID ();

  ArmSetMemoryAttributes (FixedPcdGet64 (PcdSipMiscRegBaseAddress), SIZE_4KB, EFI_MEMORY_UC, 0);
  ArmSetMemoryAttributes ((TegraGetBLInfoLocationAddress (ChipID) & ~EFI_PAGE_MASK), ChipID == T410_CHIP_ID ? SIZE_8KB : SIZE_4KB, EFI_MEMORY_UC, 0);
 #if FixedPcdGet64 (PcdSerialRegisterBase) != 0
  ArmSetMemoryAttributes (FixedPcdGet64 (PcdSerialRegisterBase), SIZE_4KB, EFI_MEMORY_UC, 0);
 #endif
 #if FixedPcdGet64 (PcdTegraCombinedUartRxMailbox) != 0
  ArmSetMemoryAttributes (FixedPcdGet64 (PcdTegraCombinedUartRxMailbox), SIZE_4KB, EFI_MEMORY_UC, 0);
 #endif
 #if FixedPcdGet64 (PcdTegraCombinedUartTxMailbox) != 0
  ArmSetMemoryAttributes (FixedPcdGet64 (PcdTegraCombinedUartTxMailbox), SIZE_4KB, EFI_MEMORY_UC, 0);
 #endif
 #if FixedPcdGet64 (PcdTegraUtcUartAddress) != 0
  ArmSetMemoryAttributes (FixedPcdGet64 (PcdTegraUtcUartAddress), SIZE_64KB, EFI_MEMORY_UC, 0);
 #endif

  /* If we're booting with an FDT Blob instead of the CPUBL data then map the entire ccplex_interworld carveout,
   * as this will contain the memory regions that the FDT points to for certain subnodes such as retired-pages-list
   * or early-boot-variables.
   */
  if (PcdGet64 (PcdNvFdtBlobBase) != 0) {
    Status = GetCcplexInterworldCarveoutInfo (&Addr, &Size);
    ASSERT_EFI_ERROR (Status);
    Status = ArmSetMemoryAttributes (Addr, Size, EFI_MEMORY_WB, 0);
    ASSERT_EFI_ERROR (Status);
  } else {
    ArmSetMemoryAttributes (GetCPUBLBaseAddress (), SIZE_64KB, EFI_MEMORY_WB, 0);
    ArmSetMemoryAttributes (GetDTBBaseAddress (), SIZE_64KB, EFI_MEMORY_WB, 0);
    DramPageBlacklistInfo = GetDramPageBlacklistInfoAddress ();
    if (DramPageBlacklistInfo != NULL) {
      while (DramPageBlacklistInfo->MemoryBaseAddress != 0 &&
             DramPageBlacklistInfo->MemoryLength != 0)
      {
        ArmSetMemoryAttributes (DramPageBlacklistInfo->MemoryBaseAddress, DramPageBlacklistInfo->MemoryLength, EFI_MEMORY_WB, 0);
        DramPageBlacklistInfo++;
      }
    }
  }

  return EFI_SUCCESS;
}

/**
  Handle special purpose memory region setup.

  This function splits the max region into system memory and special purpose
  device memory, creates the appropriate HOBs, and updates platform resource info.

  @param[in]     Resource                  Pointer to the resource descriptor HOB.
  @param[in]     MaxRegionStart            Base address of the max region.
  @param[in,out] MaxRegionSize             Pointer to size of max region (updated on success).
  @param[in]     SpecialPurposeMemorySize   Size of special purpose memory to reserve.

  @retval TRUE   Special purpose memory was successfully processed.
  @retval FALSE  Special purpose memory was not processed (not applicable or error).

**/
STATIC
BOOLEAN
HandleSpecialPurposeMemory (
  IN     EFI_HOB_RESOURCE_DESCRIPTOR  *Resource,
  IN     EFI_PHYSICAL_ADDRESS         MaxRegionStart,
  IN OUT UINTN                        *MaxRegionSize,
  IN     UINT64                       SpecialPurposeMemorySize
  )
{
  EFI_PHYSICAL_ADDRESS          SpecialPurposeMemoryStart;
  EFI_HOB_GUID_TYPE             *PlatformResourceHob;
  TEGRA_PLATFORM_RESOURCE_INFO  *PlatformResourceInfo;

  // Check if this resource matches the max region
  if ((Resource->ResourceType != EFI_RESOURCE_SYSTEM_MEMORY) ||
      (Resource->PhysicalStart != MaxRegionStart) ||
      (Resource->ResourceLength != *MaxRegionSize))
  {
    return FALSE;
  }

  // Validate size
  if (Resource->ResourceLength <= SpecialPurposeMemorySize) {
    DEBUG ((
      DEBUG_WARN,
      "Special Purpose Memory Size (0x%016llx) is larger than max region size (0x%016lx)\n",
      SpecialPurposeMemorySize,
      Resource->ResourceLength
      ));
    return FALSE;
  }

  // Calculate special purpose memory start address (at the end of the region)
  SpecialPurposeMemoryStart = MaxRegionStart + (*MaxRegionSize - SpecialPurposeMemorySize);

  // Reduce the system memory HOB size
  Resource->ResourceLength -= SpecialPurposeMemorySize;
  *MaxRegionSize           -= SpecialPurposeMemorySize;

  // Create a firmware device memory HOB for special purpose memory
  BuildResourceDescriptorHob (
    EFI_RESOURCE_FIRMWARE_DEVICE,
    EFI_RESOURCE_ATTRIBUTE_PRESENT |
    EFI_RESOURCE_ATTRIBUTE_INITIALIZED |
    EFI_RESOURCE_ATTRIBUTE_TESTED |
    EFI_RESOURCE_ATTRIBUTE_UNCACHEABLE,
    SpecialPurposeMemoryStart,
    SpecialPurposeMemorySize
    );

  // Update platform resource info HOB with special purpose memory info
  PlatformResourceHob = GetFirstGuidHob (&gNVIDIAPlatformResourceDataGuid);
  if ((PlatformResourceHob != NULL) &&
      (GET_GUID_HOB_DATA_SIZE (PlatformResourceHob) == sizeof (TEGRA_PLATFORM_RESOURCE_INFO)))
  {
    PlatformResourceInfo                                = (TEGRA_PLATFORM_RESOURCE_INFO *)GET_GUID_HOB_DATA (PlatformResourceHob);
    PlatformResourceInfo->SpecialPurposeMemoryInfo.Base = SpecialPurposeMemoryStart;
    PlatformResourceInfo->SpecialPurposeMemoryInfo.Size = SpecialPurposeMemorySize;
    DEBUG ((
      DEBUG_INFO,
      "Updated Platform Resource Info: SpecialPurposeMemoryInfo.Base=0x%016lx, Size=0x%016lx\n",
      PlatformResourceInfo->SpecialPurposeMemoryInfo.Base,
      PlatformResourceInfo->SpecialPurposeMemoryInfo.Size
      ));
  } else {
    DEBUG ((
      DEBUG_WARN,
      "Failed to find or access Platform Resource Info HOB for Special Purpose Memory\n"
      ));
  }

  DEBUG ((
    DEBUG_ERROR,
    "Split max region: System Memory 0x%016lx-0x%016lx, Firmware Device Memory (Special Purpose) 0x%016lx-0x%016lx\n",
    MaxRegionStart,
    MaxRegionStart + *MaxRegionSize,
    SpecialPurposeMemoryStart,
    SpecialPurposeMemoryStart + SpecialPurposeMemorySize
    ));

  return TRUE;
}

/**
  Updates MMU mapping and relocates HOB to largest region

**/
VOID
UpdateMemoryMap (
  VOID
  )
{
  UINTN                 Index          = 0;
  UINTN                 ResourcesCount = 0;
  VOID                  *HobList       = NULL;
  EFI_PHYSICAL_ADDRESS  MaxRegionStart;
  UINTN                 MaxRegionSize;
  EFI_STATUS            Status;
  UINT64                SpecialPurposeMemorySize;
  BOOLEAN               SpecialPurposeMemoryCreated = FALSE;

  MaxRegionStart = 0;
  MaxRegionSize  = 0;

  Status = InstallSystemResources (&ResourcesCount, &MaxRegionStart, &MaxRegionSize);
  NV_ASSERT_EFI_ERROR_RETURN (Status, return );

  ASSERT (ResourcesCount != 0);

  // Get Special Purpose Memory Size PCD
  SpecialPurposeMemorySize = FixedPcdGet64 (PcdSpecialPurposeMemorySize);

  // Walk HOB list for resources
  HobList = GetHobList ();
  NV_ASSERT_RETURN (HobList != NULL, return , "Missing HobList\n");

  HobList = GetNextHob (EFI_HOB_TYPE_RESOURCE_DESCRIPTOR, HobList);
  while (NULL != HobList) {
    EFI_HOB_RESOURCE_DESCRIPTOR  *Resource = (EFI_HOB_RESOURCE_DESCRIPTOR *)HobList;
    DEBUG ((
      DEBUG_VERBOSE,
      "ArmPlatformGetVirtualMemoryMap() Resource: Base: 0x%016lx, Size: 0x%016lx, Type: 0x%x\n",
      Resource->PhysicalStart,
      Resource->ResourceLength,
      Resource->ResourceType
      ));

    // Handle special purpose memory if PCD is set and not already processed
    if ((SpecialPurposeMemorySize != 0) && !SpecialPurposeMemoryCreated) {
      SpecialPurposeMemoryCreated = HandleSpecialPurposeMemory (Resource, MaxRegionStart, &MaxRegionSize, SpecialPurposeMemorySize);
    }

    if (ResourceNeedsWriteBackMapping (Resource)) {
      ArmSetMemoryAttributes (Resource->PhysicalStart, Resource->ResourceLength, EFI_MEMORY_WB, 0);
    } else {
      ArmSetMemoryAttributes (Resource->PhysicalStart, Resource->ResourceLength, EFI_MEMORY_UC, 0);
    }

    Index++;
    HobList = GetNextHob (EFI_HOB_TYPE_RESOURCE_DESCRIPTOR, GET_NEXT_HOB (HobList));
  }

  // Account for the extra resource descriptor HOB created for special purpose memory
  ASSERT (Index == (ResourcesCount + (SpecialPurposeMemoryCreated ? 1 : 0)));

  MigrateHobList (MaxRegionStart, MaxRegionSize);
}
