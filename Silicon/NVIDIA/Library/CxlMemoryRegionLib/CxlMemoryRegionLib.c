/** @file

  Common routines for working with CXL Memory Region Protocol

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Base.h>
#include <Library/BaseMemoryLib.h>
#include <Library/CxlMemoryRegionLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/NVIDIADebugLib.h>

#include <Protocol/CxlMemoryRegion.h>

/**
  Filter used to check if a region has a matching size

  @param[in] Region    The region to check
  @param[in] Context   A pointer to a UINT64 that contains the target size

  @retval TRUE         The region has a matching size
  @retval FALSE        The region does not have a matching size

 */
BOOLEAN
MatchingSizeFilter (
  IN CXL_MEMORY_REGION  *Region,
  IN VOID               *Context
  )
{
  UINT64  TargetSize;

  if ((Region == NULL) || (Context == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Region or Context is NULL. Region: %p, Context: %p\n", __FUNCTION__, Region, Context));
    return FALSE;
  }

  TargetSize = *(UINT64 *)Context;
  if (Region->Size == TargetSize) {
    return TRUE;
  }

  return FALSE;
}

/**
  Filter used to check if a region has a matching interleave ways mask

  @param[in] Region    The region to check
  @param[in] Context   A pointer to a UINT32 that contains the target interleave ways mask

  @retval TRUE         The region has a matching interleave ways mask

 */
BOOLEAN
InterleaveWaysMaskFilter (
  IN CXL_MEMORY_REGION  *Region,
  IN VOID               *Context
  )
{
  UINT32  TargetInterleaveWaysMask;

  if ((Region == NULL) || (Context == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Region or Context is NULL. Region: %p, Context: %p\n", __FUNCTION__, Region, Context));
    return FALSE;
  }

  TargetInterleaveWaysMask = *(UINT32 *)Context;

  if (Region->SupportedInterleaveWaysMask == TargetInterleaveWaysMask) {
    return TRUE;
  }

  return FALSE;
}

/**
  Filter used to check if a region can be interleaved with another region

  @param[in] Region    The region to check
  @param[in] Context   A pointer to a CXL_MEMORY_REGION that contains the other region

  @retval TRUE         The region can be interleaved with the other region
  @retval FALSE        The region cannot be interleaved with the other region

**/
BOOLEAN
CanInterleaveFilter (
  IN CXL_MEMORY_REGION  *Region,
  IN VOID               *Context
  )
{
  CXL_MEMORY_REGION  *OtherRegion;

  if ((Region == NULL) || (Context == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Region or Context is NULL. Region: %p, Context: %p\n", __FUNCTION__, Region, Context));
    return FALSE;
  }

  OtherRegion = (CXL_MEMORY_REGION *)Context;

  if (Region == OtherRegion) {
    DEBUG ((DEBUG_VERBOSE, "%a: Region is the base region. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
    return TRUE;
  }

  // Must be from different children
  NV_ASSERT_RETURN (Region->AssociatedCxlEntityHandle != OtherRegion->AssociatedCxlEntityHandle, return FALSE, "%a: Region and OtherRegion have the same AssociatedCxlEntityHandle. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion);

  // Check size compatibility
  // JDS TODO - extend this to support breaking up region into a smaller region
  if (Region->Size != OtherRegion->Size) {
    DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion have different sizes. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
    return FALSE;
  }

  // Check volatile vs persistent compatibility
  if (Region->Attributes.Bits.Volatile != OtherRegion->Attributes.Bits.Volatile) {
    DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion have different volatile attributes. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
    return FALSE;
  }

  // Check coherent compatibility
  if ((Region->Attributes.Bits.HostOnlyCoherent != OtherRegion->Attributes.Bits.HostOnlyCoherent) ||
      (Region->Attributes.Bits.DeviceCoherent != OtherRegion->Attributes.Bits.DeviceCoherent))
  {
    DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion have different coherent attributes. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
    return FALSE;
  }

  // Check memory attributes compatibility
  if (Region->EfiMemoryAttributes != OtherRegion->EfiMemoryAttributes) {
    DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion have different memory attributes. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
    return FALSE;
  }

  // Check memory type compatibility
  if (Region->EfiMemoryType != OtherRegion->EfiMemoryType) {
    DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion have different memory types. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
    return FALSE;
  }

  // Check granularity compatibility - regions must have overlapping granularity support
  if (!((Region->A11To8Capable && OtherRegion->A11To8Capable) ||
        (Region->A14To12Capable && OtherRegion->A14To12Capable)))
  {
    DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion have different granularity support. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
    return FALSE;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion are compatible. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
  return TRUE;
}

/**
  Filter to check if a region can be combined with the base region

  @param[in] Region    The region to check
  @param[in] Context   A pointer to a CXL_MEMORY_REGION that contains the base region

  @retval TRUE         The region can be combined with the base region
  @retval FALSE        The region cannot be combined with the base region

*/
BOOLEAN
CanCombineRegionsFilter (
  IN CXL_MEMORY_REGION  *Region,
  IN VOID               *Context
  )
{
  CXL_MEMORY_REGION  *OtherRegion;

  if ((Region == NULL) || (Context == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Region or Context is NULL. Region: %p, Context: %p\n", __FUNCTION__, Region, Context));
    return FALSE;
  }

  OtherRegion = (CXL_MEMORY_REGION *)Context;

  // Must be from the same child
  if (Region->AssociatedCxlEntityHandle != OtherRegion->AssociatedCxlEntityHandle) {
    DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion have different AssociatedCxlEntityHandle. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
    return FALSE;
  }

  // Check for Type 2 memory compatibility
  if (Region->Attributes.Bits.HasType2Memory != OtherRegion->Attributes.Bits.HasType2Memory) {
    DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion have different Type 2 memory attributes. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
    return FALSE;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: Region and OtherRegion are compatible. Region: %p, OtherRegion: %p\n", __FUNCTION__, Region, OtherRegion));
  return TRUE;
}

/**
  Filter to check if a region supports a specific interleave way

  @param[in] Region    The region to check
  @param[in] Context   A pointer to a UINT32 that contains the target interleave way

  @retval TRUE         The region supports the target interleave way
  @retval FALSE        The region does not support the target interleave way

 */
BOOLEAN
SupportedInterleaveWaysFilter (
  IN CXL_MEMORY_REGION  *Region,
  IN VOID               *Context
  )
{
  UINT32  TargetInterleaveWays;

  if ((Region == NULL) || (Context == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Region or Context is NULL. Region: %p, Context: %p\n", __FUNCTION__, Region, Context));
    return FALSE;
  }

  TargetInterleaveWays = *(UINT32 *)Context;
  switch (TargetInterleaveWays) {
    case 1:
    case 2:
    case 3:
    case 4:
    case 6:
    case 8:
    case 12:
    case 16:
      break;
    default:
      DEBUG ((DEBUG_ERROR, "%a: Invalid target interleave way. TargetInterleaveWays: %d\n", __FUNCTION__, TargetInterleaveWays));
      return FALSE;
  }

  if (Region->SupportedInterleaveWaysMask & (1 << TargetInterleaveWays)) {
    return TRUE;
  }

  return FALSE;
}

/**
  Zero the contents of a region group

  @param[in] Group   The region group to zero

  @retval EFI_SUCCESS            Successfully zeroed the region group
  @retval EFI_INVALID_PARAMETER  The group is NULL

**/
EFI_STATUS
EFIAPI
ZeroGroup (
  IN REGION_GROUP  *Group
  )
{
  UINT8  ChildIndex;

  if (Group == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Group is NULL. Group: %p\n", __FUNCTION__, Group));
    return EFI_INVALID_PARAMETER;
  }

  for (ChildIndex = 0; ChildIndex < Group->ChildCount; ChildIndex++) {
    if (Group->ChildRegions[ChildIndex] != NULL) {
      ZeroMem (Group->ChildRegions[ChildIndex], Group->AllocatedEntriesCount[ChildIndex] * sizeof (CXL_MEMORY_REGION *));
      Group->ChildRegionCount[ChildIndex] = 0;
    }
  }

  Group->ChildCount          = 0;
  Group->ChildrenWithRegions = 0;
  return EFI_SUCCESS;
}

/**
  Free the contents of a region group

  @param[in] Group   The region group to free

  @retval EFI_SUCCESS            Successfully freed the region group
  @retval EFI_INVALID_PARAMETER  The group is NULL

**/
EFI_STATUS
EFIAPI
FreeGroup (
  IN REGION_GROUP  *Group
  )
{
  UINT8  ChildIndex;

  if (Group == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Group is NULL. Group: %p\n", __FUNCTION__, Group));
    return EFI_INVALID_PARAMETER;
  }

  for (ChildIndex = 0; ChildIndex < Group->ChildCount; ChildIndex++) {
    if (Group->ChildRegions[ChildIndex] != NULL) {
      FreePool (Group->ChildRegions[ChildIndex]);
      Group->ChildRegions[ChildIndex] = NULL;
    }
  }

  return EFI_SUCCESS;
}

/**
  Add a region to a child of a region group

  @param[in] Group       The region group to add the region to
  @param[in] Region      The region to add
  @param[in] ChildIndex  The index of the child to add the region to

  @retval EFI_SUCCESS            Successfully added the region to the child
  @retval EFI_INVALID_PARAMETER  The group or region is NULL
  @retval EFI_INVALID_PARAMETER  The child index is out of bounds
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory for the child regions array

**/
EFI_STATUS
EFIAPI
AddRegionToChild (
  IN REGION_GROUP       *Group,
  IN CXL_MEMORY_REGION  *Region,
  IN UINT8              ChildIndex
  )
{
  UINT32  AllocatedEntriesCount;

  if ((Group == NULL) || (Region == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Group or Region is NULL. Group: %p, Region: %p\n", __FUNCTION__, Group, Region));
    return EFI_INVALID_PARAMETER;
  }

  if (ChildIndex >= Group->ChildCount) {
    DEBUG ((DEBUG_ERROR, "%a: ChildIndex is out of bounds. ChildIndex: %d\n", __FUNCTION__, ChildIndex));
    return EFI_INVALID_PARAMETER;
  }

  if (Group->ChildRegionCount[ChildIndex] == 0) {
    Group->ChildrenWithRegions++;
  }

  AllocatedEntriesCount = Group->AllocatedEntriesCount[ChildIndex];
  if (Group->ChildRegionCount[ChildIndex] == AllocatedEntriesCount) {
    if (AllocatedEntriesCount == 0) {
      Group->AllocatedEntriesCount[ChildIndex] = STARTING_ALLOCATED_ENTRIES_COUNT;
      Group->ChildRegions[ChildIndex]          = AllocatePool (Group->AllocatedEntriesCount[ChildIndex] * sizeof (CXL_MEMORY_REGION *));
    } else {
      Group->ChildRegions[ChildIndex]           = ReallocatePool (AllocatedEntriesCount * sizeof (CXL_MEMORY_REGION *), (AllocatedEntriesCount * 2) * sizeof (CXL_MEMORY_REGION *), Group->ChildRegions[ChildIndex]);
      Group->AllocatedEntriesCount[ChildIndex] *= 2;
    }

    if (Group->ChildRegions[ChildIndex] == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to re/allocate memory for ChildRegions[%d]. Group: %p, AllocatedEntriesCount: %d\n", __FUNCTION__, ChildIndex, Group, AllocatedEntriesCount));
      return EFI_OUT_OF_RESOURCES;
    }
  }

  Group->ChildRegions[ChildIndex][Group->ChildRegionCount[ChildIndex]] = Region;
  Group->ChildRegionCount[ChildIndex]++;
  return EFI_SUCCESS;
}

/**
  Remove a region from a child of a region group

  @param[in] Group       The region group to remove the region from
  @param[in] Region      The region to remove
  @param[in] ChildIndex  The index of the child to remove the region from

  @retval EFI_SUCCESS            Successfully removed the region from the child
  @retval EFI_INVALID_PARAMETER  The group or region is NULL
  @retval EFI_INVALID_PARAMETER  The child index is out of bounds
  @retval EFI_NOT_FOUND          The region is not in the group

**/
EFI_STATUS
EFIAPI
RemoveRegionFromChild (
  IN REGION_GROUP       *Group,
  IN CXL_MEMORY_REGION  *Region,
  IN UINT8              ChildIndex
  )
{
  UINT32  RegionIndex;

  if ((Group == NULL) || (Region == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Group or Region is NULL. Group: %p, Region: %p\n", __FUNCTION__, Group, Region));
    return EFI_INVALID_PARAMETER;
  }

  if (ChildIndex >= Group->ChildCount) {
    DEBUG ((DEBUG_ERROR, "%a: ChildIndex is out of bounds. ChildIndex: %d\n", __FUNCTION__, ChildIndex));
    return EFI_INVALID_PARAMETER;
  }

  if (Group->ChildRegionCount[ChildIndex] == 0) {
    DEBUG ((DEBUG_ERROR, "%a: Region is not in the group. Group: %p, Region: %p\n", __FUNCTION__, Group, Region));
    return EFI_INVALID_PARAMETER;
  }

  // Find and remove the region, then update counts
  for (RegionIndex = 0; RegionIndex < Group->ChildRegionCount[ChildIndex]; RegionIndex++) {
    if (Group->ChildRegions[ChildIndex][RegionIndex] == Region) {
      if (RegionIndex < Group->ChildRegionCount[ChildIndex] - 1) {
        CopyMem (&Group->ChildRegions[ChildIndex][RegionIndex], &Group->ChildRegions[ChildIndex][RegionIndex + 1], (Group->ChildRegionCount[ChildIndex] - RegionIndex - 1) * sizeof (CXL_MEMORY_REGION *));
      }

      Group->ChildRegions[ChildIndex][Group->ChildRegionCount[ChildIndex] - 1] = NULL;
      Group->ChildRegionCount[ChildIndex]--;
      if (Group->ChildRegionCount[ChildIndex] == 0) {
        Group->ChildrenWithRegions--;
        while (Group->ChildCount > 0 && Group->ChildRegionCount[Group->ChildCount - 1] == 0) {
          Group->ChildCount--;
        }
      }

      return EFI_SUCCESS;
    }
  }

  DEBUG ((DEBUG_ERROR, "%a: Region is not in the group. Group: %p, Region: %p\n", __FUNCTION__, Group, Region));
  return EFI_NOT_FOUND;
}

/**
  Find the child with the fewest regions

  @param[in]  Group       The region group to find the child with the fewest regions
  @param[out] ChildIndex  The index of the child with the fewest regions, if found

  @retval EFI_SUCCESS            Successfully found the child with the fewest regions
  @retval EFI_INVALID_PARAMETER  The group or child index is NULL
  @retval EFI_NOT_FOUND          No child with regions was found

**/
EFI_STATUS
EFIAPI
ChildWithFewestRegions (
  IN REGION_GROUP  *Group,
  OUT UINT8        *ChildIndex
  )
{
  UINT8  ChildWithFewestRegions = MAX_UINT8;
  UINT8  LowestRegionCount      = MAX_UINT8;
  UINT8  LocalChildIndex;

  if ((Group == NULL) || (ChildIndex == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Group or ChildIndex is NULL. Group: %p, ChildIndex: %p\n", __FUNCTION__, Group, ChildIndex));
    return EFI_INVALID_PARAMETER;
  }

  if (Group->ChildrenWithRegions == 0) {
    DEBUG ((DEBUG_ERROR, "%a: No children with regions. Group: %p\n", __FUNCTION__, Group));
    return EFI_NOT_FOUND;
  }

  for (LocalChildIndex = 0; LocalChildIndex < Group->ChildCount; LocalChildIndex++) {
    if ((Group->ChildRegionCount[LocalChildIndex] < LowestRegionCount) && (Group->ChildRegionCount[LocalChildIndex] > 0)) {
      LowestRegionCount      = Group->ChildRegionCount[LocalChildIndex];
      ChildWithFewestRegions = LocalChildIndex;
    }
  }

  if (ChildWithFewestRegions == MAX_UINT8) {
    DEBUG ((DEBUG_ERROR, "%a: No child with fewest regions. Group: %p\n", __FUNCTION__, Group));
    return EFI_NOT_FOUND;
  }

  *ChildIndex = ChildWithFewestRegions;
  return EFI_SUCCESS;
}

/**
  Find another child with a specific number of regions.

  Will look through CandidateGroup's children for a child with the specific number of regions
  that is not yet represented in Group.

  @param[in]  Group            The group of already found children
  @param[in]  CandidateGroups  The candidate groups to find the child with the specific number of regions
  @param[in]  Count            The region count to look for in the unrepresented children
  @param[out] ChildIndex       The index of the unrepresented child with the specific number of regions, if found

  @retval EFI_SUCCESS            Successfully found the child with the specific number of regions
  @retval EFI_INVALID_PARAMETER  The group or candidate groups or count or child index is NULL
  @retval EFI_NOT_FOUND          No child with the specific number of regions was found

**/
EFI_STATUS
EFIAPI
FindAnotherChildWithRegionCount (
  IN REGION_GROUP  *Group,
  IN REGION_GROUP  *CandidateGroups,
  IN UINT8         Count,
  OUT UINT8        *ChildIndex
  )
{
  UINT8  LocalChildIndex;

  if ((Group == NULL) || (CandidateGroups == NULL) || (Count == 0) || (ChildIndex == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Group or CandidateGroups or Count or ChildIndex is NULL. Group: %p, CandidateGroups: %p, Count: %d, ChildIndex: %p\n", __FUNCTION__, Group, CandidateGroups, Count, ChildIndex));
    return EFI_INVALID_PARAMETER;
  }

  for (LocalChildIndex = 0; LocalChildIndex < Group->ChildCount; LocalChildIndex++) {
    if ((Group->ChildRegionCount[LocalChildIndex] == 0) && (CandidateGroups->ChildRegionCount[LocalChildIndex] == Count)) {
      *ChildIndex = LocalChildIndex;
      return EFI_SUCCESS;
    }
  }

  DEBUG ((DEBUG_ERROR, "%a: No other child with %d regions. Group: %p, CandidateGroups: %p, Count: %d\n", __FUNCTION__, Count, Group, CandidateGroups, Count));
  return EFI_NOT_FOUND;
}

/**
  Copy a group of regions to a new group, filtering out regions that don't pass the keep filter

  @param[in]  Group            The group to copy
  @param[out] FilteredCopy     The new group to copy the regions into
  @param[in]  KeepFilter       The filter to use to determine which regions to keep
  @param[in]  Context          The context to pass to the keep filter, if any

  @retval EFI_SUCCESS            Successfully copied the group
  @retval EFI_INVALID_PARAMETER  The group or filtered copy or keep filter is NULL

**/
EFI_STATUS
EFIAPI
CopyGroupWithFilter (
  IN REGION_GROUP   *Group,
  IN REGION_GROUP   *FilteredCopy,
  IN REGION_FILTER  KeepFilter,
  IN VOID           *Context OPTIONAL
  )
{
  if ((Group == NULL) || (FilteredCopy == NULL) || (KeepFilter == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Group or FilteredCopy or KeepFilter is NULL. Group: %p, FilteredCopy: %p, KeepFilter: %p\n", __FUNCTION__, Group, FilteredCopy, KeepFilter));
    return EFI_INVALID_PARAMETER;
  }

  ZeroGroup (FilteredCopy);
  FilteredCopy->ChildCount = Group->ChildCount;

  for (UINT8 ChildIndex = 0; ChildIndex < Group->ChildCount; ChildIndex++) {
    for (UINT8 RegionIndex = 0; RegionIndex < Group->ChildRegionCount[ChildIndex]; RegionIndex++) {
      if (KeepFilter (Group->ChildRegions[ChildIndex][RegionIndex], Context)) {
        AddRegionToChild (FilteredCopy, Group->ChildRegions[ChildIndex][RegionIndex], ChildIndex);
      }
    }
  }

  return EFI_SUCCESS;
}

/**
  Pick a region from a child of a source group and add it to a target group.
  Will remove the entire child from the source group.

  @param[in]  TargetGroup    The target group to add the region to
  @param[in]  SourceGroup    The source group to pick the region from
  @param[in]  ChildIndex     The index of the child to pick the region from
  @param[in]  Region         The region to add to the target group

  @retval EFI_SUCCESS            Successfully picked the region and added it to the target group
  @retval EFI_INVALID_PARAMETER  The target group or source group or region is NULL
  @retval EFI_INVALID_PARAMETER  The child index is out of bounds
  @retval EFI_NOT_FOUND          The region is not in the source group

**/
EFI_STATUS
EFIAPI
PickRegionFromChild (
  IN REGION_GROUP       *TargetGroup,
  IN REGION_GROUP       *SourceGroup,
  IN UINT8              ChildIndex,
  IN CXL_MEMORY_REGION  *Region
  )
{
  UINT8  RegionIndex;

  if ((TargetGroup == NULL) || (SourceGroup == NULL) || (Region == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: TargetGroup or SourceGroup or Region is NULL. TargetGroup: %p, SourceGroup: %p, Region: %p\n", __FUNCTION__, TargetGroup, SourceGroup, Region));
    return EFI_INVALID_PARAMETER;
  }

  if (ChildIndex >= SourceGroup->ChildCount) {
    DEBUG ((DEBUG_ERROR, "%a: ChildIndex is out of bounds. ChildIndex: %d, SourceGroup->ChildCount: %d\n", __FUNCTION__, ChildIndex, SourceGroup->ChildCount));
    return EFI_INVALID_PARAMETER;
  }

  if (SourceGroup->ChildRegionCount[ChildIndex] == 0) {
    DEBUG ((DEBUG_ERROR, "%a: SourceGroup->ChildRegionCount[%d] is 0. SourceGroup: %p\n", __FUNCTION__, ChildIndex, SourceGroup));
    return EFI_NOT_FOUND;
  }

  // Confirm that the source has the region
  for (RegionIndex = 0; RegionIndex < SourceGroup->ChildRegionCount[ChildIndex]; RegionIndex++) {
    if (SourceGroup->ChildRegions[ChildIndex][RegionIndex] == Region) {
      AddRegionToChild (TargetGroup, Region, ChildIndex);

      // Remove the entire child from the source group
      ZeroMem (SourceGroup->ChildRegions[ChildIndex], sizeof (CXL_MEMORY_REGION *) * SourceGroup->ChildRegionCount[ChildIndex]);
      SourceGroup->ChildRegionCount[ChildIndex] = 0;
      SourceGroup->ChildrenWithRegions--;

      return EFI_SUCCESS;
    }
  }

  DEBUG ((DEBUG_ERROR, "%a: Region is not in the source group. Region: %p, SourceGroup: %p\n", __FUNCTION__, Region, SourceGroup));
  return EFI_NOT_FOUND;
}

/**
  Remove a group of regions from a parent group

  @param[in]  ParentGroup    The parent group to remove the regions from
  @param[in]  RemovedGroup   The group of regions to remove from the parent group

  @retval EFI_SUCCESS            Successfully removed the regions from the parent group
  @retval EFI_INVALID_PARAMETER  The parent group or removed group is NULL

**/
EFI_STATUS
EFIAPI
RemoveRegionsFromGroup (
  IN REGION_GROUP  *ParentGroup,
  IN REGION_GROUP  *RemovedGroup
  )
{
  EFI_STATUS  Status = EFI_SUCCESS;
  UINT8       ChildIndex;
  UINT8       RemovedRegionIndex;
  UINT8       ParentRegionIndex;

  if ((ParentGroup == NULL) || (RemovedGroup == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: ParentGroup or RemovedGroup is NULL. ParentGroup: %p, RemovedGroup: %p\n", __FUNCTION__, ParentGroup, RemovedGroup));
    return EFI_INVALID_PARAMETER;
  }

  for (ChildIndex = 0; ChildIndex < ParentGroup->ChildCount; ChildIndex++) {
    for (RemovedRegionIndex = 0; RemovedRegionIndex < RemovedGroup->ChildRegionCount[ChildIndex]; RemovedRegionIndex++) {
      for (ParentRegionIndex = 0; ParentRegionIndex < ParentGroup->ChildRegionCount[ChildIndex]; ParentRegionIndex++) {
        if (ParentGroup->ChildRegions[ChildIndex][ParentRegionIndex] == RemovedGroup->ChildRegions[ChildIndex][RemovedRegionIndex]) {
          Status = RemoveRegionFromChild (ParentGroup, RemovedGroup->ChildRegions[ChildIndex][RemovedRegionIndex], ChildIndex);
          if (EFI_ERROR (Status)) {
            DEBUG ((DEBUG_ERROR, "%a: Failed to remove region from child. Status: %r\n", __FUNCTION__, Status));
            return Status;
          }

          break;
        }
      }
    }
  }

  return EFI_SUCCESS;
}

/**
  Combine multiple memory regions into a single region, possibly interleaving them.

  @param[in]  AssociatedCxlEntityHandle     The CXL entity protocol handle, if any
  @param[in]  ParentTargetPortNumber        The parent's TargetPortNumber for the region being created
  @param[in]  SourceRegions                 Array of source regions to combine
  @param[in]  SourceRegionCount             Number of source regions to combine
  @param[in]  InterleaveWays                Interleave ways for the combined region (1 for combining, >1 for interleaving)
  @param[out] CombinedRegion                Pointer to the created combined region, which was allocated by this function

  @retval EFI_SUCCESS            Successfully combined the regions
  @retval EFI_INVALID_PARAMETER  The source regions or combined region is NULL
  @retval EFI_INVALID_PARAMETER  The source region count is 0
  @retval EFI_INVALID_PARAMETER  The interleave ways is greater than 1 and the source region count is not equal to the interleave ways
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory for the combined region

**/
EFI_STATUS
EFIAPI
CombineRegions (
  IN EFI_HANDLE          AssociatedCxlEntityHandle OPTIONAL,
  IN UINT8               ParentTargetPortNumber,
  IN CXL_MEMORY_REGION   **SourceRegions,
  IN UINT32              SourceRegionCount,
  IN UINT32              InterleaveWays,
  OUT CXL_MEMORY_REGION  **CombinedRegion
  )
{
  EFI_STATUS         Status     = EFI_SUCCESS;
  CXL_MEMORY_REGION  *NewRegion = NULL;
  UINT32             SourceRegionIndex;

  if ((SourceRegions == NULL) || (SourceRegionCount == 0) || (CombinedRegion == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid parameters for region combining\n", __FUNCTION__));
    Status = EFI_INVALID_PARAMETER;
    goto CleanupAndReturn;
  }

  // For interleaving, SourceRegionCount must equal InterleaveWays
  if ((InterleaveWays > 1) && (SourceRegionCount != InterleaveWays)) {
    DEBUG ((DEBUG_ERROR, "%a: For interleaving, SourceRegionCount (%u) must equal InterleaveWays (%u)\n", __FUNCTION__, SourceRegionCount, InterleaveWays));
    Status = EFI_INVALID_PARAMETER;
    goto CleanupAndReturn;
  }

  // Create combined region by copying the first source region
  NewRegion = AllocateCopyPool (sizeof (CXL_MEMORY_REGION), SourceRegions[0]);
  if (NewRegion == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for combined region\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  // Modify fields for the combined region
  NewRegion->SelfHandle                = NULL;
  NewRegion->AssociatedCxlEntityHandle = AssociatedCxlEntityHandle;
  NewRegion->InterleaveWays            = InterleaveWays;
  NewRegion->ChildRegionCount          = SourceRegionCount;
  NewRegion->ChildRegions              = AllocateZeroPool (SourceRegionCount * sizeof (CXL_MEMORY_REGION *));
  if (NewRegion->ChildRegions == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for combined region child array\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  // Set up child regions and calculate total size
  NewRegion->Attributes.Uint16 = 0;
  NewRegion->Size              = 0;

  // Set up child regions and accumulate attributes & size
  for (SourceRegionIndex = 0; SourceRegionIndex < SourceRegionCount; SourceRegionIndex++) {
    NewRegion->ChildRegions[SourceRegionIndex]     = SourceRegions[SourceRegionIndex];
    SourceRegions[SourceRegionIndex]->ParentRegion = NewRegion;
    NewRegion->ParentTargetPortNumber              = ParentTargetPortNumber;
    NewRegion->Attributes.Uint16                  |= SourceRegions[SourceRegionIndex]->Attributes.Uint16;
    NewRegion->Size                               += SourceRegions[SourceRegionIndex]->Size;
  }

  // Set supported interleave ways mask based on operation type
  if (InterleaveWays == 1) {
    // Combining operation - no more interleaving
    NewRegion->SupportedInterleaveWaysMask = 1;
  } else {
    // Interleaving operation - calculate from child masks
    NewRegion->SupportedInterleaveWaysMask = MAX_UINT32;
    for (SourceRegionIndex = 0; SourceRegionIndex < SourceRegionCount; SourceRegionIndex++) {
      UINT32  ChildMask   = SourceRegions[SourceRegionIndex]->SupportedInterleaveWaysMask;
      UINT32  ShiftAmount = 0;
      if (InterleaveWays == 2) {
        ShiftAmount = 1;
      } else if (InterleaveWays == 4) {
        ShiftAmount = 2;
      } else if (InterleaveWays == 8) {
        ShiftAmount = 3;
      }

      NewRegion->SupportedInterleaveWaysMask &= (ChildMask >> ShiftAmount);
    }
  }

  *CombinedRegion = NewRegion;

CleanupAndReturn:
  if (EFI_ERROR (Status)) {
    for (SourceRegionIndex = 0; SourceRegionIndex < SourceRegionCount; SourceRegionIndex++) {
      if ((SourceRegions[SourceRegionIndex] != NULL) && (SourceRegions[SourceRegionIndex]->ParentRegion != NULL)) {
        SourceRegions[SourceRegionIndex]->ParentRegion = NULL;
      }
    }

    if (NewRegion != NULL) {
      FREE_NON_NULL (NewRegion->ChildRegions);
      FREE_NON_NULL (NewRegion);
    }
  }

  return Status;
}

/**
  Create an interleave region from a group of regions

  @param[in]  AssociatedCxlEntityHandle     The CXL entity protocol handle, if any
  @param[in]  ParentTargetPortNumber        The parent's TargetPortNumber for the region being created
  @param[in]  InterleaveGroup               The group of regions to create the interleave region from
  @param[out] InterleaveRegion              The created interleave region which was allocated by this function
  @param[in]  Ways                          The number of ways to interleave, must be equal to the number of children with regions in the interleave group

  @retval EFI_SUCCESS            Successfully created the interleave region
  @retval EFI_INVALID_PARAMETER  The interleave group or interleave region is NULL
  @retval EFI_INVALID_PARAMETER  The interleave group does not have the correct number of children with regions

**/
EFI_STATUS
EFIAPI
CreateInterleaveRegionFromGroup (
  IN EFI_HANDLE          AssociatedCxlEntityHandle OPTIONAL,
  IN UINT8               ParentTargetPortNumber,
  IN REGION_GROUP        *InterleaveGroup,
  OUT CXL_MEMORY_REGION  **InterleaveRegion,
  IN UINT32              Ways
  )
{
  UINT32             WayIndex;
  CXL_MEMORY_REGION  *RegionList[CXL_MAX_INTERLEAVE_WAYS];

  if ((InterleaveGroup == NULL) || (InterleaveRegion == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: InterleaveGroup or InterleaveRegion is NULL. InterleaveGroup: %p, InterleaveRegion: %p\n", __FUNCTION__, InterleaveGroup, InterleaveRegion));
    return EFI_INVALID_PARAMETER;
  }

  if (InterleaveGroup->ChildrenWithRegions != Ways) {
    DEBUG ((DEBUG_ERROR, "%a: InterleaveGroup->ChildrenWithRegions is not equal to Ways. InterleaveGroup: %p, Ways: %d, ChildrenWithRegions: %d\n", __FUNCTION__, InterleaveGroup, Ways, InterleaveGroup->ChildrenWithRegions));
    return EFI_INVALID_PARAMETER;
  }

  if (Ways > CXL_MAX_INTERLEAVE_WAYS) {
    DEBUG ((DEBUG_ERROR, "%a: Ways is greater than CXL_MAX_INTERLEAVE_WAYS. Ways: %d, CXL_MAX_INTERLEAVE_WAYS: %d\n", __FUNCTION__, Ways, CXL_MAX_INTERLEAVE_WAYS));
    return EFI_INVALID_PARAMETER;
  }

  for (WayIndex = 0; WayIndex < Ways; WayIndex++) {
    NV_ASSERT_RETURN (InterleaveGroup->ChildRegions[WayIndex] != NULL, return EFI_INVALID_PARAMETER, "%a: InterleaveGroup->ChildRegions[%d] is NULL. InterleaveGroup: %p, Ways: %d\n", __FUNCTION__, WayIndex, InterleaveGroup, Ways);
    NV_ASSERT_RETURN (InterleaveGroup->ChildRegionCount[WayIndex] == 1, return EFI_INVALID_PARAMETER, "%a: InterleaveGroup->ChildRegionCount[%d] is not 1. InterleaveGroup: %p, Ways: %d, ChildRegionCount: %d\n", __FUNCTION__, WayIndex, InterleaveGroup, Ways, InterleaveGroup->ChildRegionCount[WayIndex]);
    RegionList[WayIndex] = InterleaveGroup->ChildRegions[WayIndex][0];
  }

  return CombineRegions (AssociatedCxlEntityHandle, ParentTargetPortNumber, RegionList, Ways, Ways, InterleaveRegion);
}

/**
  Find the child with the highest number of regions

  @param[in]  Group                     The group to find the child with the highest number of regions
  @param[out] HighestChildRegionCount   The number of regions in the child with the highest number of regions, if found

  @retval EFI_SUCCESS            Successfully found the child with the highest number of regions
  @retval EFI_INVALID_PARAMETER  The group or highest child region count is NULL

**/
EFI_STATUS
EFIAPI
FindHighestChildRegionCount (
  IN REGION_GROUP  *Group,
  OUT UINT8        *HighestChildRegionCount
  )
{
  UINT8  ChildIndex;
  UINT8  LocalHighestChildRegionCount = 0;

  if ((Group == NULL) || (HighestChildRegionCount == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Group or HighestChildRegionCount is NULL. Group: %p, HighestChildRegionCount: %p\n", __FUNCTION__, Group, HighestChildRegionCount));
    return EFI_INVALID_PARAMETER;
  }

  for (ChildIndex = 0; ChildIndex < Group->ChildCount; ChildIndex++) {
    if (Group->ChildRegionCount[ChildIndex] > LocalHighestChildRegionCount) {
      LocalHighestChildRegionCount = Group->ChildRegionCount[ChildIndex];
    }
  }

  *HighestChildRegionCount = LocalHighestChildRegionCount;
  return EFI_SUCCESS;
}

/**
  Locate the best child candidate region

  @param[in]  Group             The group of regions already in the interleave group
  @param[in]  CandidateGroups   The candidate groups to locate the best child candidate region from
  @param[in]  ChildIndex        The index of the child to locate the best child candidate region from
  @param[out] BestRegion        The best child candidate region

  @retval EFI_SUCCESS            Successfully located the best child candidate region
  @retval EFI_INVALID_PARAMETER  The group or candidate groups or best region is NULL

**/
EFI_STATUS
EFIAPI
LocateBestChildCandidateRegion (
  IN REGION_GROUP        *Group,
  IN REGION_GROUP        *CandidateGroups,
  IN UINT8               ChildIndex,
  OUT CXL_MEMORY_REGION  **BestRegion
  )
{
  EFI_STATUS    Status;
  UINT32        InterleaveWaysMask;
  REGION_GROUP  *BestChildGroup         = NULL;
  REGION_GROUP  MatchingSizeGroup       = { 0 };
  REGION_GROUP  InterleaveWaysMaskGroup = { 0 };
  UINT32        GroupChildIndex;
  UINT64        MatchingSize;

  if ((Group == NULL) || (CandidateGroups == NULL) || (BestRegion == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Group or CandidateGroups or BestRegion is NULL. Group: %p, CandidateGroups: %p, BestRegion: %p\n", __FUNCTION__, Group, CandidateGroups, BestRegion));
    return EFI_INVALID_PARAMETER;
  }

  if (ChildIndex >= CandidateGroups->ChildCount) {
    DEBUG ((DEBUG_ERROR, "%a: ChildIndex is out of bounds. ChildIndex: %d, CandidateGroups: %p\n", __FUNCTION__, ChildIndex, CandidateGroups));
    return EFI_INVALID_PARAMETER;
  }

  if (Group->ChildrenWithRegions == 0) {
    DEBUG ((DEBUG_ERROR, "%a: Group has no children with regions. Group: %p\n", __FUNCTION__, Group));
    return EFI_INVALID_PARAMETER;
  }

  if (CandidateGroups->ChildRegionCount[ChildIndex] == 0) {
    DEBUG ((DEBUG_ERROR, "%a: CandidateGroups->ChildRegionCount[%d] is 0. CandidateGroups: %p, ChildIndex: %d\n", __FUNCTION__, ChildIndex, CandidateGroups, ChildIndex));
    return EFI_INVALID_PARAMETER;
  }

  // Skip filtering if there's only one candidate
  BestChildGroup = CandidateGroups;
  if (BestChildGroup->ChildRegionCount[ChildIndex] == 1) {
    goto CleanupAndReturn;
  }

  // *** Of the remaining candidates, prefer the ones with matching size ***

  // Group regions should all have the same size, so just get the size of the first one to filter on
  MatchingSize = 0;
  for (GroupChildIndex = 0; GroupChildIndex < Group->ChildCount; GroupChildIndex++) {
    if (Group->ChildRegionCount[GroupChildIndex] > 0) {
      MatchingSize = Group->ChildRegions[GroupChildIndex][0]->Size;
      break;
    }
  }

  if (MatchingSize == 0) {
    DEBUG ((DEBUG_ERROR, "%a: Group has no regions with a size. Group: %p\n", __FUNCTION__, Group));
    return EFI_INVALID_PARAMETER;
  }

  Status = CopyGroupWithFilter (BestChildGroup, &MatchingSizeGroup, MatchingSizeFilter, (VOID *)&MatchingSize);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to copy group with matching size. CandidateGroups: %p, MatchingSize: %d, Status: %r\n", __FUNCTION__, CandidateGroups, MatchingSize, Status));
    return Status;
  }

  if (MatchingSizeGroup.ChildRegionCount[ChildIndex] > 0) {
    BestChildGroup = &MatchingSizeGroup;
    if (BestChildGroup->ChildRegionCount[ChildIndex] == 1) {
      goto CleanupAndReturn;
    }
  }

  // *** Of the remaining candidates, prefer the ones with most similar NUMA performance ***
  // JDS TODO

  // *** Of the remaining candidates, prefer the ones with matching interleavability ***

  InterleaveWaysMask = MAX_UINT32;
  for (GroupChildIndex = 0; GroupChildIndex < Group->ChildCount; GroupChildIndex++) {
    if (Group->ChildRegionCount[GroupChildIndex] > 0) {
      InterleaveWaysMask &= Group->ChildRegions[GroupChildIndex][0]->SupportedInterleaveWaysMask;
    }
  }

  Status = CopyGroupWithFilter (BestChildGroup, &InterleaveWaysMaskGroup, InterleaveWaysMaskFilter, (VOID *)&InterleaveWaysMask);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to copy group with interleave ways mask. CandidateGroups: %p, InterleaveWaysMask: %d, Status: %r\n", __FUNCTION__, CandidateGroups, InterleaveWaysMask, Status));
    return Status;
  }

  if (InterleaveWaysMaskGroup.ChildRegionCount[ChildIndex] > 0) {
    BestChildGroup = &InterleaveWaysMaskGroup;
    if (BestChildGroup->ChildRegionCount[ChildIndex] == 1) {
      goto CleanupAndReturn;
    }
  }

  // Finally, just grab the first one that's left after filtering
CleanupAndReturn:
  if (BestChildGroup->ChildRegionCount[ChildIndex] > 0) {
    *BestRegion = BestChildGroup->ChildRegions[ChildIndex][0];
    Status      = EFI_SUCCESS;
  } else {
    Status = EFI_NOT_FOUND;
  }

  FreeGroup (&MatchingSizeGroup);
  FreeGroup (&InterleaveWaysMaskGroup);
  return Status;
}

/**
  Create as many N-way interleave groups as possible.

  @param[in]     AssociatedCxlEntityHandle    The CXL entity protocol handle, if any
  @param[in]     ParentTargetPortNumber       The parent's TargetPortNumber for the regions being created
  @param[in,out] UnassignedChildRegionsGroup  The group to create the N-way interleave groups from, with the used ones removed when done
  @param[in]     Ways                         The number of ways to interleave
  @param[out]    InterleaveRegions            The array of interleave regions that were created, which were allocated by this function
  @param[in,out] RemainingRegionSlots         The number of remaining region slots in the InterleaveRegions array.
                                              This is decremented as each interleave region is created.

  @retval EFI_SUCCESS            Successfully created the N-way interleave groups
  @retval EFI_NOT_FOUND          No N-way interleave groups could be created
  @retval EFI_INVALID_PARAMETER  The input is invalid
  @retval EFI_OUT_OF_RESOURCES   Memory allocation failed or no more region slots are available

**/
EFI_STATUS
EFIAPI
CreateNwayInterleaves (
  IN EFI_HANDLE          AssociatedCxlEntityHandle OPTIONAL,
  IN UINT8               ParentTargetPortNumber,
  IN REGION_GROUP        *UnassignedChildRegionsGroup,
  IN UINT32              Ways,
  OUT CXL_MEMORY_REGION  **InterleaveRegions,
  IN OUT UINT32          *RemainingRegionSlots
  )
{
  EFI_STATUS         Status;
  REGION_GROUP       NwayGroup            = { 0 };
  REGION_GROUP       InterleaveGroup      = { 0 };
  REGION_GROUP       InterleaveCandidates = { 0 };
  CXL_MEMORY_REGION  *BaseRegion          = NULL;
  CXL_MEMORY_REGION  *BestRegion          = NULL;
  CXL_MEMORY_REGION  *NewInterleaveRegion = NULL;
  UINT8              BaseChildIndex;
  UINT8              RegionCount;
  UINT8              BestChildIndex;
  UINT8              HighestChildRegionCount;

  if ((UnassignedChildRegionsGroup == NULL) || (Ways == 0) || (InterleaveRegions == NULL) || (RemainingRegionSlots == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: UnassignedChildRegionsGroup or Ways or InterleaveRegions or RemainingRegionSlots is NULL. UnassignedChildRegionsGroup: %p, Ways: %d, InterleaveRegions: %p, RemainingRegionSlots: %p\n", __FUNCTION__, UnassignedChildRegionsGroup, Ways, InterleaveRegions, RemainingRegionSlots));
    Status = EFI_INVALID_PARAMETER;
    goto CleanupAndReturn;
  }

  if (UnassignedChildRegionsGroup->ChildrenWithRegions < Ways) {
    DEBUG ((DEBUG_VERBOSE, "%a: UnassignedChildRegionsGroup has less than %d children with regions. UnassignedChildRegionsGroup: %p, Ways: %d\n", __FUNCTION__, UnassignedChildRegionsGroup, Ways));
    Status = EFI_NOT_FOUND;
    goto CleanupAndReturn;
  }

  if (*RemainingRegionSlots == 0) {
    DEBUG ((DEBUG_VERBOSE, "%a: No remaining region slots. RemainingRegionSlots: %d\n", __FUNCTION__, *RemainingRegionSlots));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  Status = CopyGroupWithFilter (UnassignedChildRegionsGroup, &NwayGroup, SupportedInterleaveWaysFilter, &Ways);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to create NwayGroup. UnassignedChildRegionsGroup: %p, Ways: %d, Status: %r\n", __FUNCTION__, UnassignedChildRegionsGroup, Ways, Status));
    goto CleanupAndReturn;
  }

  while ((NwayGroup.ChildrenWithRegions >= Ways) && (*RemainingRegionSlots > 0)) {
    Status = ChildWithFewestRegions (&NwayGroup, &BaseChildIndex);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to find child with fewest regions. NwayGroup: %p, Ways: %d, Status: %r\n", __FUNCTION__, NwayGroup, Ways, Status));
      goto CleanupAndReturn;
    }

    RegionCount = NwayGroup.ChildRegionCount[BaseChildIndex];
    BaseRegion  = NwayGroup.ChildRegions[BaseChildIndex][0];
    Status      = CopyGroupWithFilter (&NwayGroup, &InterleaveCandidates, CanInterleaveFilter, BaseRegion);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create InterleaveCandidates. NwayGroup: %p, Ways: %d, Status: %r\n", __FUNCTION__, NwayGroup, Ways, Status));
      goto CleanupAndReturn;
    }

    if (InterleaveCandidates.ChildrenWithRegions < Ways) {
      DEBUG ((DEBUG_VERBOSE, "%a: InterleaveCandidates has less than %d children with regions. InterleaveCandidates: %p, Ways: %d, \n", __FUNCTION__, InterleaveCandidates, Ways));
      // This child region can't be interleaved N ways, so remove it from the NwayGroup
      RemoveRegionFromChild (&NwayGroup, BaseRegion, BaseChildIndex);
      continue;
    }

    Status = ZeroGroup (&InterleaveGroup);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to zero group. InterleaveGroup: %p, Status: %r\n", __FUNCTION__, &InterleaveGroup, Status));
      goto CleanupAndReturn;
    }

    InterleaveGroup.ChildCount = InterleaveCandidates.ChildCount;

    Status = PickRegionFromChild (&InterleaveGroup, &InterleaveCandidates, BaseChildIndex, BaseRegion);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to pick region from child. InterleaveCandidates: %p, BaseChildIndex: %d, BaseRegion: %p, Status: %r\n", __FUNCTION__, &InterleaveCandidates, BaseChildIndex, BaseRegion, Status));
      goto CleanupAndReturn;
    }

    Status = FindHighestChildRegionCount (&InterleaveCandidates, &HighestChildRegionCount);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to find highest child region count. InterleaveCandidates: %p, Status: %r\n", __FUNCTION__, &InterleaveCandidates, Status));
      goto CleanupAndReturn;
    }

    while ((InterleaveGroup.ChildrenWithRegions < Ways) && (RegionCount <= HighestChildRegionCount)) {
      Status = FindAnotherChildWithRegionCount (&InterleaveGroup, &InterleaveCandidates, RegionCount, &BestChildIndex);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_VERBOSE, "%a: Failed to find another child with region count %d. InterleaveGroup: %p, InterleaveCandidates: %p, Status: %r\n", __FUNCTION__, RegionCount, &InterleaveGroup, &InterleaveCandidates, Status));
        RegionCount++;
        continue;
      }

      Status = LocateBestChildCandidateRegion (&InterleaveGroup, &InterleaveCandidates, BestChildIndex, &BestRegion);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to locate best child candidate region. InterleaveGroup: %p, InterleaveCandidates: %p, Status: %r\n", __FUNCTION__, &InterleaveGroup, &InterleaveCandidates, Status));
        goto CleanupAndReturn;
      }

      Status = PickRegionFromChild (&InterleaveGroup, &InterleaveCandidates, BestChildIndex, BestRegion);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to pick region from child. InterleaveGroup: %p, InterleaveCandidates: %p, Status: %r\n", __FUNCTION__, &InterleaveGroup, &InterleaveCandidates, Status));
        goto CleanupAndReturn;
      }
    }

    if (InterleaveGroup.ChildrenWithRegions < Ways) {
      DEBUG ((DEBUG_ERROR, "%a: CODE BUG: InterleaveGroup has less than %d children with regions. InterleaveGroup: %p, Ways: %d\n", __FUNCTION__, InterleaveGroup, Ways));
      Status = EFI_DEVICE_ERROR;
      goto CleanupAndReturn;
    }

    // We now have a full InterleaveGroup, so create it's region
    Status = CreateInterleaveRegionFromGroup (AssociatedCxlEntityHandle, ParentTargetPortNumber, &InterleaveGroup, &NewInterleaveRegion, Ways);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create interleave region. InterleaveGroup: %p, NwayGroup: %p, UnassignedChildRegionsGroup: %p, Status: %r\n", __FUNCTION__, &InterleaveGroup, &NwayGroup, &UnassignedChildRegionsGroup, Status));
      goto CleanupAndReturn;
    }

    *InterleaveRegions = NewInterleaveRegion;
    InterleaveRegions++;
    (*RemainingRegionSlots)--;

    // Remove all of the children from the InterleaveGroup from the NwayGroup and UnassignedChildRegionsGroup
    Status = RemoveRegionsFromGroup (&NwayGroup, &InterleaveGroup);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to remove regions from group. NwayGroup: %p, InterleaveGroup: %p, Status: %r\n", __FUNCTION__, &NwayGroup, &InterleaveGroup, Status));
      goto CleanupAndReturn;
    }

    Status = RemoveRegionsFromGroup (UnassignedChildRegionsGroup, &InterleaveGroup);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to remove regions from group. UnassignedChildRegionsGroup: %p, InterleaveGroup: %p, Status: %r\n", __FUNCTION__, UnassignedChildRegionsGroup, &InterleaveGroup, Status));
      goto CleanupAndReturn;
    }
  }

CleanupAndReturn:
  FreeGroup (&NwayGroup);
  FreeGroup (&InterleaveGroup);
  FreeGroup (&InterleaveCandidates);
  return Status;
}

/**
  Create as many 8-way, 4-way, and 2-way interleave regions as possible (in that order)

  @param[in]     AssociatedCxlEntityHandle    The CXL entity protocol handle, if any
  @param[in]     ParentTargetPortNumber       The parent's TargetPortNumber for the regions being created
  @param[in,out] UnassignedChildRegionsGroup  The group to create the interleave regions from, with the used ones removed when done
  @param[out]    InterleaveRegions            The array of interleave regions that were created, which were allocated by this function
  @param[in,out] RemainingRegionSlots         The number of remaining region slots in the InterleaveRegions array.
                                              This is decremented as each interleave region is created.

  @retval EFI_SUCCESS            Successfully created the interleave regions
  @retval EFI_INVALID_PARAMETER  The input is invalid

**/
EFI_STATUS
EFIAPI
CreateInterleaveRegions (
  IN EFI_HANDLE          AssociatedCxlEntityHandle OPTIONAL,
  IN UINT8               ParentTargetPortNumber,
  IN REGION_GROUP        *UnassignedChildRegionsGroup,
  OUT CXL_MEMORY_REGION  **InterleaveRegions,
  IN OUT UINT32          *RemainingRegionSlots
  )
{
  EFI_STATUS  Status;
  UINT32      WaysToTry[]    = { 8, 4, 2 };
  UINT32      WaysToTryCount = sizeof (WaysToTry) / sizeof (WaysToTry[0]);
  UINT32      Ways;
  UINT32      WaysIndex;

  if ((UnassignedChildRegionsGroup == NULL) || (InterleaveRegions == NULL) || (RemainingRegionSlots == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: UnassignedChildRegionsGroup or InterleaveRegions or RemainingRegionSlots is NULL. UnassignedChildRegionsGroup: %p, InterleaveRegions: %p, RemainingRegionSlots: %p\n", __FUNCTION__, UnassignedChildRegionsGroup, InterleaveRegions, RemainingRegionSlots));
    return EFI_INVALID_PARAMETER;
  }

  for (WaysIndex = 0; WaysIndex < WaysToTryCount; WaysIndex++) {
    Ways   = WaysToTry[WaysIndex];
    Status = CreateNwayInterleaves (AssociatedCxlEntityHandle, ParentTargetPortNumber, UnassignedChildRegionsGroup, Ways, InterleaveRegions, RemainingRegionSlots);
    if (EFI_ERROR (Status)) {
      if ((Status == EFI_OUT_OF_RESOURCES) && (*RemainingRegionSlots == 0)) {
        DEBUG ((DEBUG_VERBOSE, "%a: No more region slots available. AssociatedCxlEntityHandle: %p, UnassignedChildRegionsGroup: %p, Ways: %d, Status: %r\n", __FUNCTION__, AssociatedCxlEntityHandle, UnassignedChildRegionsGroup, Ways, Status));
        break;
      } else if (Status == EFI_NOT_FOUND) {
        DEBUG ((DEBUG_VERBOSE, "%a: No N-way interleave groups could be created. AssociatedCxlEntityHandle: %p, UnassignedChildRegionsGroup: %p, Ways: %d, Status: %r\n", __FUNCTION__, AssociatedCxlEntityHandle, UnassignedChildRegionsGroup, Ways, Status));
        continue;
      } else {
        DEBUG ((DEBUG_ERROR, "%a: Failed to create NwayInterleaves. AssociatedCxlEntityHandle: %p, UnassignedChildRegionsGroup: %p, Ways: %d, Status: %r\n", __FUNCTION__, AssociatedCxlEntityHandle, UnassignedChildRegionsGroup, Ways, Status));
        return Status;
      }
    }
  }

  return EFI_SUCCESS;
}

/**
  Create combined regions for a given child.

  @param[in]     AssociatedCxlEntityHandle    The CXL entity protocol handle, if any
  @param[in]     ParentTargetPortNumber       The parent's TargetPortNumber for the regions being created
  @param[in,out] UnassignedChildRegionsGroup  The group to create the combined regions from, with the used ones removed when done
  @param[in]     ChildIndex                   The index of the child to create the combined regions for
  @param[out]    CombinedRegions              The array of combined regions that were created, which were allocated by this function
  @param[in,out] RemainingRegionSlots         The number of remaining region slots in the CombinedRegions array.
                                              This is decremented as each combined region is created.

  @retval EFI_SUCCESS            Successfully created the combined regions
  @retval EFI_INVALID_PARAMETER  The input is invalid
  @retval EFI_OUT_OF_RESOURCES   Memory allocation failed or there are no more region slots available

**/
EFI_STATUS
EFIAPI
CreateCombinedRegionsForChild (
  IN EFI_HANDLE          AssociatedCxlEntityHandle OPTIONAL,
  IN UINT8               ParentTargetPortNumber,
  IN REGION_GROUP        *UnassignedChildRegionsGroup,
  IN UINT32              ChildIndex,
  OUT CXL_MEMORY_REGION  **CombinedRegions,
  IN OUT UINT32          *RemainingRegionSlots
  )
{
  EFI_STATUS         Status;
  REGION_GROUP       CombinedRegionsGroup = { 0 };
  CXL_MEMORY_REGION  *BaseRegion          = NULL;
  CXL_MEMORY_REGION  *NewCombinedRegion   = NULL;

  if ((UnassignedChildRegionsGroup == NULL) || (CombinedRegions == NULL) || (RemainingRegionSlots == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: UnassignedChildRegionsGroup or CombinedRegions or RemainingRegionSlots is NULL. UnassignedChildRegionsGroup: %p, CombinedRegions: %p, RemainingRegionSlots: %p\n", __FUNCTION__, UnassignedChildRegionsGroup, CombinedRegions, RemainingRegionSlots));
    Status = EFI_INVALID_PARAMETER;
    goto CleanupAndReturn;
  }

  if (*RemainingRegionSlots == 0) {
    DEBUG ((DEBUG_VERBOSE, "%a: No remaining region slots. RemainingRegionSlots: %d\n", __FUNCTION__, *RemainingRegionSlots));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  if (ChildIndex >= UnassignedChildRegionsGroup->ChildCount) {
    DEBUG ((DEBUG_ERROR, "%a: ChildIndex is greater than or equal to UnassignedChildRegionsGroup->ChildCount. ChildIndex: %d, UnassignedChildRegionsGroup->ChildCount: %d\n", __FUNCTION__, ChildIndex, UnassignedChildRegionsGroup->ChildCount));
    Status = EFI_INVALID_PARAMETER;
    goto CleanupAndReturn;
  }

  if (UnassignedChildRegionsGroup->ChildRegionCount[ChildIndex] == 0) {
    DEBUG ((DEBUG_VERBOSE, "%a: Child %d has no regions. UnassignedChildRegionsGroup: %p, ChildIndex: %d\n", __FUNCTION__, ChildIndex, UnassignedChildRegionsGroup, ChildIndex));
    Status = EFI_SUCCESS;
    goto CleanupAndReturn;
  }

  while (UnassignedChildRegionsGroup->ChildRegionCount[ChildIndex] > 0 && *RemainingRegionSlots > 0) {
    Status = ZeroGroup (&CombinedRegionsGroup);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to zero group. CombinedRegionsGroup: %p, Status: %r\n", __FUNCTION__, &CombinedRegionsGroup, Status));
      goto CleanupAndReturn;
    }

    CombinedRegionsGroup.ChildCount = UnassignedChildRegionsGroup->ChildCount;

    BaseRegion = UnassignedChildRegionsGroup->ChildRegions[ChildIndex][0];
    NV_ASSERT_RETURN (BaseRegion != NULL, return EFI_DEVICE_ERROR, "%a: BaseRegion is NULL. UnassignedChildRegionsGroup: %p, ChildIndex: %d\n", __FUNCTION__, UnassignedChildRegionsGroup, ChildIndex);

    // Find all regions that can be combined with the base region (including itself)
    Status = CopyGroupWithFilter (UnassignedChildRegionsGroup, &CombinedRegionsGroup, CanCombineRegionsFilter, BaseRegion);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to copy group with filter. UnassignedChildRegionsGroup: %p, ChildIndex: %d, Status: %r\n", __FUNCTION__, UnassignedChildRegionsGroup, ChildIndex, Status));
      goto CleanupAndReturn;
    }

    Status = CombineRegions (AssociatedCxlEntityHandle, ParentTargetPortNumber, &CombinedRegionsGroup.ChildRegions[ChildIndex][0], CombinedRegionsGroup.ChildRegionCount[ChildIndex], 1, &NewCombinedRegion);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create combined region. CombinedRegionsGroup: %p, UnassignedChildRegionsGroup: %p, Status: %r\n", __FUNCTION__, &CombinedRegionsGroup, &UnassignedChildRegionsGroup, Status));
      goto CleanupAndReturn;
    }

    *CombinedRegions = NewCombinedRegion;
    CombinedRegions++;
    (*RemainingRegionSlots)--;

    // Remove all of the children from the CombinedRegionsGroup from the UnassignedChildRegionsGroup
    Status = RemoveRegionsFromGroup (UnassignedChildRegionsGroup, &CombinedRegionsGroup);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to remove regions from group. CombinedRegionsGroup: %p, Status: %r\n", __FUNCTION__, &CombinedRegionsGroup, Status));
      goto CleanupAndReturn;
    }
  }

CleanupAndReturn:
  FreeGroup (&CombinedRegionsGroup);
  return Status;
}

/**
  Create as few combined regions as possible that cover the entire remaining region space

  @param[in]     AssociatedCxlEntityHandle    The CXL entity protocol handle, if any
  @param[in]     ParentTargetPortNumber       The parent's TargetPortNumber for the regions being created
  @param[in,out] UnassignedChildRegionsGroup  The group to create the combined regions from, with the used ones removed when done
  @param[out]    CombinedRegions              The array of combined regions that were created, which were allocated by this function
  @param[in,out] RemainingRegionSlots         The number of remaining region slots in the CombinedRegions array.
                                              This is decremented as each combined region is created.

  @retval EFI_SUCCESS            Successfully created the combined regions
  @retval EFI_INVALID_PARAMETER  The input is invalid

**/
EFI_STATUS
EFIAPI
CreateCombinedRegions (
  IN EFI_HANDLE          AssociatedCxlEntityHandle OPTIONAL,
  IN UINT8               ParentTargetPortNumber,
  IN REGION_GROUP        *UnassignedChildRegionsGroup,
  OUT CXL_MEMORY_REGION  **CombinedRegions,
  IN OUT UINT32          *RemainingRegionSlots
  )
{
  EFI_STATUS  Status;
  UINT8       ChildIndex;
  UINT32      RegionsCreatedForChild;
  UINT32      PreviousRemainingSlots;

  if ((UnassignedChildRegionsGroup == NULL) || (CombinedRegions == NULL) || (RemainingRegionSlots == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: UnassignedChildRegionsGroup or CombinedRegions or RemainingRegionSlots is NULL. UnassignedChildRegionsGroup: %p, CombinedRegions: %p, RemainingRegionSlots: %p\n", __FUNCTION__, UnassignedChildRegionsGroup, CombinedRegions, RemainingRegionSlots));
    return EFI_INVALID_PARAMETER;
  }

  for (ChildIndex = 0; ChildIndex < UnassignedChildRegionsGroup->ChildCount; ChildIndex++) {
    PreviousRemainingSlots = *RemainingRegionSlots;
    Status                 = CreateCombinedRegionsForChild (AssociatedCxlEntityHandle, ParentTargetPortNumber, UnassignedChildRegionsGroup, ChildIndex, CombinedRegions, RemainingRegionSlots);
    if (EFI_ERROR (Status)) {
      if ((Status == EFI_OUT_OF_RESOURCES) && (*RemainingRegionSlots == 0)) {
        DEBUG ((DEBUG_VERBOSE, "%a: No more region slots available. AssociatedCxlEntityHandle: %p, UnassignedChildRegionsGroup: %p, ChildIndex: %d, Status: %r\n", __FUNCTION__, AssociatedCxlEntityHandle, UnassignedChildRegionsGroup, ChildIndex, Status));
        break;
      } else if (Status == EFI_NOT_FOUND) {
        DEBUG ((DEBUG_VERBOSE, "%a: No combined regions could be created for child %d. AssociatedCxlEntityHandle: %p, UnassignedChildRegionsGroup: %p, ChildIndex: %d, Status: %r\n", __FUNCTION__, ChildIndex, AssociatedCxlEntityHandle, UnassignedChildRegionsGroup, ChildIndex, Status));
        continue;
      } else {
        DEBUG ((DEBUG_ERROR, "%a: Failed to create combined regions for child %d. AssociatedCxlEntityHandle: %p, UnassignedChildRegionsGroup: %p, ChildIndex: %d, Status: %r\n", __FUNCTION__, AssociatedCxlEntityHandle, UnassignedChildRegionsGroup, ChildIndex, Status));
        return Status;
      }
    }

    // Advance the CombinedRegions pointer by the number of regions created for this child
    RegionsCreatedForChild = PreviousRemainingSlots - *RemainingRegionSlots;
    CombinedRegions       += RegionsCreatedForChild;
  }

  return EFI_SUCCESS;
}
