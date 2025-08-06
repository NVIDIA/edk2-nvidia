/** @file
  Google Test mocks for DeviceTreeHelperLib

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef MOCK_DEVICE_TREE_HELPER_LIB_H_
#define MOCK_DEVICE_TREE_HELPER_LIB_H_

#include <Library/GoogleTestLib.h>
#include <Library/FunctionMockLib.h>

extern "C" {
  #include <Uefi.h>
  #include <Library/DeviceTreeHelperLib.h>
}

struct MockDeviceTreeHelperLib {
  MOCK_INTERFACE_DECLARATION (MockDeviceTreeHelperLib);

  // Basic pointer management functions
  MOCK_FUNCTION_DECLARATION (
    VOID,
    SetDeviceTreePointer,
    (
     IN  VOID   *DeviceTree,
     IN  UINTN  DeviceTreeSize
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    GetDeviceTreePointer,
    (
     OUT  VOID   **DeviceTree,
     OUT  UINTN  *DeviceTreeSize
    )
    );

  // Node navigation functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNamedSubnode,
    (
     IN      CONST CHAR8  *NodeName,
     IN            INT32  NodeOffset,
     OUT           INT32  *SubNodeOffset
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNextCompatibleNode,
    (
     IN      CONST CHAR8  **CompatibleInfo,
     IN OUT        INT32  *NodeOffset
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNextCompatibleSubnode,
    (
     IN      CONST CHAR8  **CompatibleInfo,
     IN            INT32  ParentOffset,
     IN OUT        INT32  *NodeOffset
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetCompatibleNodeCount,
    (
     IN      CONST CHAR8  **CompatibleInfo,
     OUT UINT32           *NodeCount
    )
    );

  // CPU node functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNextCpuNode,
    (
     IN OUT        INT32  *NodeOffset
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetCpuNodeCount,
    (
     OUT UINT32  *NodeCount
    )
    );

  // Memory node functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNextMemoryNode,
    (
     IN OUT        INT32  *NodeOffset
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetMemoryNodeCount,
    (
     OUT UINT32  *NodeCount
    )
    );

  // Phandle functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeByPHandle,
    (
     IN UINT32  NodePHandle,
     OUT INT32  *NodeOffset
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodePHandle,
    (
     IN  INT32   NodeOffset,
     OUT UINT32  *NodePHandle
    )
    );

  // Path functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeByPath,
    (
     IN CONST CHAR8  *NodePath,
     OUT INT32       *NodeOffset
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodePath,
    (
     IN  INT32   NodeOffset,
     OUT CHAR8   **NodePath,
     OUT UINT32  *NodePathSize
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetParentOffset,
    (
     IN  INT32  NodeOffset,
     OUT INT32  *ParentOffset
    )
    );

  // Property functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeProperty,
    (
     IN  INT32        NodeOffset,
     IN  CONST CHAR8  *Property,
     OUT CONST VOID   **PropertyData,
     OUT UINT32       *PropertySize
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodePropertyValue64,
    (
     IN  INT32        NodeOffset,
     IN  CONST CHAR8  *Property,
     OUT UINT64       *PropertyValue
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodePropertyValue32,
    (
     IN  INT32        NodeOffset,
     IN  CONST CHAR8  *Property,
     OUT UINT32       *PropertyValue
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeLocateStringIndex,
    (
     IN INT32        NodeOffset,
     IN CONST CHAR8  *Property,
     IN CONST CHAR8  *String,
     OUT UINT32      *Index
    )
    );

  // Register/ranges functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeRegister,
    (
     IN  INT32                               NodeOffset,
     IN  NVIDIA_DEVICE_TREE_REGISTER_DATA    *RegisterArray,
     IN OUT UINT32                           *RegisterArraySize
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetRegisters,
    (
     IN INT32                              NodeOffset,
     OUT NVIDIA_DEVICE_TREE_REGISTER_DATA  *RegisterArray,
     IN OUT UINT32                         *NumberOfRegisters
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeRanges,
    (
     IN  INT32                             NodeOffset,
     IN  NVIDIA_DEVICE_TREE_RANGES_DATA    *RangesArray,
     IN OUT UINT32                         *RangesArraySize
    )
    );

  // Interrupt functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeInterrupt,
    (
     IN  INT32                                NodeOffset,
     IN  NVIDIA_DEVICE_TREE_INTERRUPT_DATA   *InterruptArray,
     IN OUT UINT32                           *InterruptArraySize
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeInterruptMap,
    (
     IN  INT32                                    NodeOffset,
     IN  NVIDIA_DEVICE_TREE_INTERRUPT_MAP_DATA   *InterruptMapArray,
     IN OUT UINT32                               *InterruptMapArraySize
    )
    );

  // Cache functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeCache,
    (
     IN  INT32                            NodeOffset,
     IN  NVIDIA_DEVICE_TREE_CACHE_DATA   *CacheArray,
     IN OUT UINT32                       *CacheArraySize
    )
    );

  // IOMMU functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeIommus,
    (
     IN  INT32                              NodeOffset,
     IN  NVIDIA_DEVICE_TREE_IOMMUS_DATA    *IommusArray,
     IN OUT UINT32                         *IommusArraySize
    )
    );

  // MSI map functions
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    DeviceTreeGetNodeMsiIommuMap,
    (
     IN  INT32                                     NodeOffset,
     IN  NVIDIA_DEVICE_TREE_MSI_IOMMU_MAP_DATA    *MsiIommuMapArray,
     IN OUT UINT32                                *MsiIommuMapArraySize
    )
    );

  // Deprecated function (may be included)
 #ifndef DISABLE_DEVICETREE_HELPER_DEPRECATED_APIS
  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    GetMatchingEnabledDeviceTreeNodes,
    (
     IN CONST CHAR8  *CompatibleString,
     OUT UINT32      *NodeHandleArray,
     IN OUT UINT32   *NumberOfNodes
    )
    );

  MOCK_FUNCTION_DECLARATION (
    EFI_STATUS,
    GetKernelAddress,
    (
     OUT UINT64  *KernelStart,
     OUT UINT64  *KernelDtbStart
    )
    );
 #endif
};

#endif // MOCK_DEVICE_TREE_HELPER_LIB_H_
