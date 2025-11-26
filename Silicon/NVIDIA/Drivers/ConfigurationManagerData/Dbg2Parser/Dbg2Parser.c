/** @file
  Dbg2 parser.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "Dbg2Parser.h"
#include "../ConfigurationManagerDataRepoLib.h"
#include <Library/NvCmObjectDescUtility.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/PcdLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/NVIDIADebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/BaseMemoryLib.h>

#include <IndustryStandard/DebugPort2Table.h>
#include <IndustryStandard/Acpi.h>
#include <IndustryStandard/Pci22.h>

// Use NVIDIA-specific compatible string to identify DBG2 devices
// This avoids conflicts with SerialPortInfoParser which uses arm,sbsa-uart/arm,pl011
// Device tree nodes should include both "nvidia,dbg2" and the hardware type
// Example: compatible = "nvidia,dbg2", "arm,sbsa-uart";
STATIC CONST CHAR8  *Dbg2CompatibleStrings[] = {
  "nvidia,dbg2",
  NULL
};

/** DBG2 parser function

  The following structure is populated:
  typedef struct CmArchCommonDbg2DeviceInfo {
    CM_OBJECT_TOKEN    AddressResourceToken;
    UINT16             PortType;
    UINT16             PortSubtype;
    UINT8              AccessSize;
    CHAR8              ObjectName[AML_NAME_SEG_SIZE + 1];
  } CM_ARCH_COMMON_DBG2_DEVICE_INFO;

  A parser parses a Device Tree to populate a specific CmObj type. None,
  one or many CmObj can be created by the parser.
  The created CmObj are then handed to the parser's caller through the
  HW_INFO_ADD_OBJECT interface.
  This can also be a dispatcher. I.e. a function that not parsing a
  Device Tree but calling other parsers.

  @param [in]  ParserHandle    A handle to the parser instance.
  @param [in]  FdtBranch       When searching for DT node name, restrict
                               the search to this Device Tree branch.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_ABORTED             An error occurred.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
  @retval EFI_NOT_FOUND           Not found.
  @retval EFI_UNSUPPORTED         Unsupported.
**/
EFI_STATUS
EFIAPI
Dbg2Parser (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        INT32                  FdtBranch
  )
{
  EFI_STATUS                              Status;
  UINT32                                  NumberOfDbg2Devices;
  CM_ARCH_COMMON_DBG2_DEVICE_INFO         *Dbg2DeviceInfo;
  NVIDIA_DEVICE_TREE_REGISTER_DATA        *RegisterData;
  UINT32                                  RegisterSize;
  INT32                                   NodeOffset;
  UINT32                                  Index;
  UINT32                                  DeviceIndex;
  CM_STD_OBJ_ACPI_TABLE_INFO              AcpiTableHeader;
  CM_OBJ_DESCRIPTOR                       Desc;
  UINT32                                  RegIoWidth;
  EFI_STATUS                              RegIoWidthStatus;
  CM_ARCH_COMMON_MEMORY_RANGE_DESCRIPTOR  *MemoryRanges;
  CM_OBJ_DESCRIPTOR                       *MemoryRangeCmObjDesc;

  Dbg2DeviceInfo = NULL;
  RegisterData   = NULL;
  MemoryRanges   = NULL;

  if (ParserHandle == NULL) {
    ASSERT (0);
    return EFI_INVALID_PARAMETER;
  }

  // Get count of DBG2 compatible nodes
  Status = DeviceTreeGetCompatibleNodeCount (Dbg2CompatibleStrings, &NumberOfDbg2Devices);
  if (EFI_ERROR (Status) || (NumberOfDbg2Devices == 0)) {
    DEBUG ((DEBUG_INFO, "%a: No DBG2 nodes found in device tree\n", __FUNCTION__));
    return EFI_NOT_FOUND;
  }

  // Allocate array for DBG2 device info
  Dbg2DeviceInfo = (CM_ARCH_COMMON_DBG2_DEVICE_INFO *)AllocateZeroPool (
                                                        sizeof (*Dbg2DeviceInfo) * NumberOfDbg2Devices
                                                        );
  if (Dbg2DeviceInfo == NULL) {
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  // Parse each DBG2 node
  NodeOffset  = -1;
  DeviceIndex = 0;
  while (EFI_SUCCESS == DeviceTreeGetNextCompatibleNode (Dbg2CompatibleStrings, &NodeOffset)) {
    if (DeviceIndex >= NumberOfDbg2Devices) {
      DEBUG ((DEBUG_ERROR, "%a: Device index %u exceeds count %u\n", __FUNCTION__, DeviceIndex, NumberOfDbg2Devices));
      Status = EFI_BAD_BUFFER_SIZE;
      goto CleanupAndReturn;
    }

    // Get register information
    RegisterSize = 0;
    Status       = DeviceTreeGetRegisters (NodeOffset, RegisterData, &RegisterSize);
    if (Status == EFI_BUFFER_TOO_SMALL) {
      RegisterData = (NVIDIA_DEVICE_TREE_REGISTER_DATA *)AllocatePool (
                                                           sizeof (NVIDIA_DEVICE_TREE_REGISTER_DATA) * RegisterSize
                                                           );
      if (RegisterData == NULL) {
        Status = EFI_OUT_OF_RESOURCES;
        goto CleanupAndReturn;
      }

      Status = DeviceTreeGetRegisters (NodeOffset, RegisterData, &RegisterSize);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to get registers for node: %r\n", __FUNCTION__, Status));
        goto CleanupAndReturn;
      }
    } else if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get register size: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    if (RegisterSize == 0) {
      DEBUG ((DEBUG_ERROR, "%a: No registers found for DBG2 device\n", __FUNCTION__));
      Status = EFI_NOT_FOUND;
      goto CleanupAndReturn;
    }

    MemoryRanges = (CM_ARCH_COMMON_MEMORY_RANGE_DESCRIPTOR *)AllocateZeroPool (sizeof (*MemoryRanges) * RegisterSize);
    if (MemoryRanges == NULL) {
      Status = EFI_OUT_OF_RESOURCES;
      goto CleanupAndReturn;
    }

    // Populate DBG2 device info
    ZeroMem (&Dbg2DeviceInfo[DeviceIndex], sizeof (CM_ARCH_COMMON_DBG2_DEVICE_INFO));

    // Create memory range objects and add token to DBG2 device info
    for (Index = 0; Index < RegisterSize; Index++) {
      MemoryRanges[Index].BaseAddress = RegisterData[Index].BaseAddress;
      MemoryRanges[Index].Length      = RegisterData[Index].Size;
    }

    Status = NvCreateCmObjDesc (
               CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjMemoryRangeDescriptor),
               RegisterSize,
               MemoryRanges,
               sizeof (CM_ARCH_COMMON_MEMORY_RANGE_DESCRIPTOR) * RegisterSize,
               &MemoryRangeCmObjDesc
               );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "Failed to create CM object descriptor for DBG2 MemoryRanges:%r\n", Status));
      goto CleanupAndReturn;
    }

    Status = NvAddMultipleCmObjGetTokens (
               ParserHandle,
               MemoryRangeCmObjDesc,
               NULL,
               &Dbg2DeviceInfo[DeviceIndex].AddressResourceToken
               );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "Failed to add MemoryRanges to Dbg2 device %u: %r\n", DeviceIndex, Status));
      goto CleanupAndReturn;
    }

    // Set port type and subtype
    // Always use ARM SBSA Generic UART subtype for DBG2 devices
    Dbg2DeviceInfo[DeviceIndex].PortType    = EFI_ACPI_DBG2_PORT_TYPE_SERIAL;
    Dbg2DeviceInfo[DeviceIndex].PortSubtype = EFI_ACPI_DBG2_PORT_SUBTYPE_SERIAL_ARM_SBSA_GENERIC_UART;

    // Set access size based on reg-io-width property from device tree
    // Default to DWORD (4 bytes) if property is absent
    RegIoWidthStatus = DeviceTreeGetNodePropertyValue32 (NodeOffset, "reg-io-width", &RegIoWidth);
    if (!EFI_ERROR (RegIoWidthStatus)) {
      // Map reg-io-width (bytes) to EFI_ACPI access size
      switch (RegIoWidth) {
        case 1:
          Dbg2DeviceInfo[DeviceIndex].AccessSize = EFI_ACPI_6_6_BYTE;
          break;
        case 2:
          Dbg2DeviceInfo[DeviceIndex].AccessSize = EFI_ACPI_6_6_WORD;
          break;
        case 4:
          Dbg2DeviceInfo[DeviceIndex].AccessSize = EFI_ACPI_6_6_DWORD;
          break;
        case 8:
          Dbg2DeviceInfo[DeviceIndex].AccessSize = EFI_ACPI_6_6_QWORD;
          break;
        default:
          // Invalid value, default to DWORD
          DEBUG ((DEBUG_WARN, "%a: Invalid reg-io-width value %u, defaulting to DWORD\n", __FUNCTION__, RegIoWidth));
          Dbg2DeviceInfo[DeviceIndex].AccessSize = EFI_ACPI_6_6_DWORD;
          break;
      }
    } else {
      // Property absent, default to DWORD
      Dbg2DeviceInfo[DeviceIndex].AccessSize = EFI_ACPI_6_6_DWORD;
    }

    // Set ObjectName to empty string to use "." as namespace string
    // This avoids requiring an SSDT table to create the device node in ACPI namespace
    // Per DBG2 spec, "." means "current namespace" and doesn't require a device node
    Dbg2DeviceInfo[DeviceIndex].ObjectName[0] = '\0';

    // Free register data for next iteration
    FREE_NON_NULL (RegisterData);
    FREE_NON_NULL (MemoryRanges);
    DeviceIndex++;
  }

  if (DeviceIndex == 0) {
    Status = EFI_NOT_FOUND;
    goto CleanupAndReturn;
  }

  // Extend ACPI table list with the DBG2 table header
  AcpiTableHeader.AcpiTableSignature = EFI_ACPI_6_6_DEBUG_PORT_2_TABLE_SIGNATURE;
  AcpiTableHeader.AcpiTableRevision  = EFI_ACPI_DEBUG_PORT_2_TABLE_REVISION;
  AcpiTableHeader.TableGeneratorId   = CREATE_STD_ACPI_TABLE_GEN_ID (EStdAcpiTableIdDbg2);
  AcpiTableHeader.AcpiTableData      = NULL;
  AcpiTableHeader.OemTableId         = PcdGet64 (PcdAcpiDefaultOemTableId);
  AcpiTableHeader.OemRevision        = FixedPcdGet64 (PcdAcpiDefaultOemRevision);
  AcpiTableHeader.MinorRevision      = 0;

  Status = NvAddAcpiTableGenerator (ParserHandle, &AcpiTableHeader);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to add DBG2 table generator: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  // Create the DBG2 device info objects
  Desc.ObjectId = CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjGenericDbg2DeviceInfo);
  Desc.Size     = sizeof (*Dbg2DeviceInfo) * DeviceIndex;
  Desc.Count    = DeviceIndex;
  Desc.Data     = Dbg2DeviceInfo;

  Status = NvAddMultipleCmObjGetTokens (ParserHandle, &Desc, NULL, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to add DBG2 device info objects: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  // Success - don't free Dbg2DeviceInfo as it's now owned by CM
  Dbg2DeviceInfo = NULL;

CleanupAndReturn:
  FREE_NON_NULL (Dbg2DeviceInfo);
  FREE_NON_NULL (RegisterData);
  FREE_NON_NULL (MemoryRanges);
  return Status;
}

REGISTER_PARSER_FUNCTION (Dbg2Parser, NULL)
