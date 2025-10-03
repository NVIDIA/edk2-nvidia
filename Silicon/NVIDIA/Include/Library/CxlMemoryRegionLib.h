/** @file

  CXL Memory Region Library header

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __CXL_MEMORY_REGION_LIB_H__
#define __CXL_MEMORY_REGION_LIB_H__

#include <Uefi.h>

#include <Protocol/CxlMemoryRegion.h>

#define FREE_NON_NULL(a) \
  if ((a) != NULL) { \
    FreePool ((a));  \
    (a) = NULL;      \
  }

#define CXL_MAX_CHILDREN                  8
#define STARTING_ALLOCATED_ENTRIES_COUNT  4
#define CXL_MAX_INTERLEAVE_WAYS           16

typedef struct {
  UINT8                ChildCount; // Number of valid children in the group
  UINT8                ChildrenWithRegions;
  UINT8                AllocatedEntriesCount[CXL_MAX_CHILDREN]; // Number of allocated entries in each of the arrays
  UINT8                ChildRegionCount[CXL_MAX_CHILDREN];      // Number of used entries in each of the arrays
  CXL_MEMORY_REGION    **ChildRegions[CXL_MAX_CHILDREN];        // Array of pointers to (CXL_MEMORY_REGION *) arrays
} REGION_GROUP;

typedef BOOLEAN (*REGION_FILTER) (
  CXL_MEMORY_REGION  *Region,
  VOID               *Context
  );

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
  );

/**
  Filter to check if a region can be combined with the base region

  @param[in] Region    The region to check
  @param[in] Context   A pointer to a CXL_MEMORY_REGION that contains the base region

  @retval TRUE         The region can be combined with the base region
  @retval FALSE        The region cannot be combined with the base region

**/
BOOLEAN
CanCombineRegionsFilter (
  IN CXL_MEMORY_REGION  *Region,
  IN VOID               *Context
  );

/**
  Filter to check if a region supports a specific interleave way

  @param[in] Region    The region to check
  @param[in] Context   A pointer to a UINT32 that contains the target interleave way

  @retval TRUE         The region supports the target interleave way
  @retval FALSE        The region does not support the target interleave way

**/
BOOLEAN
SupportedInterleaveWaysFilter (
  IN CXL_MEMORY_REGION  *Region,
  IN VOID               *Context
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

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
  );

#endif // __CXL_MEMORY_REGION_LIB_H__
