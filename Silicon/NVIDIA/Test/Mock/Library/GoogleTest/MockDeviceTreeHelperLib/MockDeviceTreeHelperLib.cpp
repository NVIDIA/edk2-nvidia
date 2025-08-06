/** @file
  Google Test mocks for DeviceTreeHelperLib

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <GoogleTest/Library/MockDeviceTreeHelperLib.h>

MOCK_INTERFACE_DEFINITION (MockDeviceTreeHelperLib);

// Basic pointer management functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, SetDeviceTreePointer, 2, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, GetDeviceTreePointer, 2, EFIAPI);

// Node navigation functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNextCompatibleNode, 2, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNextCompatibleSubnode, 3, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetCompatibleNodeCount, 2, EFIAPI);

// CPU node functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNextCpuNode, 1, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetCpuNodeCount, 1, EFIAPI);

// Memory node functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNextMemoryNode, 1, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetMemoryNodeCount, 1, EFIAPI);

// Phandle functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeByPHandle, 2, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodePHandle, 2, EFIAPI);

// Path functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeByPath, 2, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodePath, 3, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetParentOffset, 2, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNamedSubnode, 3, EFIAPI);

// Property functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeProperty, 4, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodePropertyValue64, 3, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodePropertyValue32, 3, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeLocateStringIndex, 4, EFIAPI);

// Register/ranges functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeRegister, 3, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetRegisters, 3, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeRanges, 3, EFIAPI);

// Interrupt functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeInterrupt, 3, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeInterruptMap, 3, EFIAPI);

// Cache functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeCache, 3, EFIAPI);

// IOMMU functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeIommus, 3, EFIAPI);

// MSI map functions
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, DeviceTreeGetNodeMsiIommuMap, 3, EFIAPI);

// Deprecated functions (may be included)
#ifndef DISABLE_DEVICETREE_HELPER_DEPRECATED_APIS
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, GetMatchingEnabledDeviceTreeNodes, 3, EFIAPI);
MOCK_FUNCTION_DEFINITION (MockDeviceTreeHelperLib, GetKernelAddress, 2, EFIAPI);
#endif
