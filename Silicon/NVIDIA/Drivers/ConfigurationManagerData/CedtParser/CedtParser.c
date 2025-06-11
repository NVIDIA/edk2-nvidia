/** @file
  CXL Early Discovery Table (CEDT) Parser

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "CedtParser.h"
#include "../ConfigurationManagerDataRepoLib.h"

#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/NVIDIADebugLib.h>

#include <Protocol/ConfigurationManagerDataProtocol.h>
#include <Protocol/PciHostBridgeConfiguration.h>
#include <IndustryStandard/Cxl32.h>
#include <T410/T410Definitions.h>

// CXL Version for Host Bridge Structures
#define CXL_HOST_BRIDGE_VERSION  1
#define MAX_REAL_HOST_BRIDGES    (T410_MAX_SOCKETS * T410_MAX_SEGMENT_CTLR_PER_SOCKET)

/**
  Locate all NVIDIA PCI Host Bridge Configuration Protocol instances.

  This function searches for all handles that support the NVIDIA PCI Host Bridge
  Configuration Protocol and validates their instances.

  @param [out]  HandleBuffer      Array to store protocol handles
  @param [out]  HandleCount       Number of protocol handles found

  @retval EFI_SUCCESS             Protocol handles located successfully
  @retval EFI_NOT_FOUND           No protocol instances found
  @retval EFI_INVALID_PARAMETER   Invalid parameter
  @retval EFI_OUT_OF_RESOURCES    Insufficient memory
**/
STATIC
EFI_STATUS
LocateHostBridgeProtocols (
  OUT EFI_HANDLE  **HandleBuffer,
  OUT UINTN       *HandleCount
  )
{
  EFI_STATUS  Status;

  if ((HandleBuffer == NULL) || (HandleCount == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Found NULL input. HandleBuffer = %p, HandleCount = %p\n", __FUNCTION__, HandleBuffer, HandleCount));
    return EFI_INVALID_PARAMETER;
  }

  *HandleCount  = 0;
  *HandleBuffer = NULL;

  // Get all handles that support the NVIDIA PCI Host Bridge Configuration Protocol
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gNVIDIAPciHostBridgeConfigurationProtocolGuid,
                  NULL,
                  HandleCount,
                  HandleBuffer
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate host bridge protocol handles - %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (*HandleCount == 0) {
    DEBUG ((DEBUG_ERROR, "%a: No host bridge protocol instances found\n", __FUNCTION__));
    return EFI_NOT_FOUND;
  }

  if (*HandleCount > MAX_REAL_HOST_BRIDGES) {
    DEBUG ((DEBUG_ERROR, "%a: Too many host bridge instances (%d), limiting to %d\n", __FUNCTION__, *HandleCount, MAX_REAL_HOST_BRIDGES));
    *HandleCount = MAX_REAL_HOST_BRIDGES;
  }

  DEBUG ((DEBUG_INFO, "%a: Successfully located %d host bridge protocol handles\n", __FUNCTION__, *HandleCount));
  return EFI_SUCCESS;
}

/**
  Create CXL Host Bridge Information structure from a protocol instance.

  @param [in]  ProtocolInstance  Protocol Instance
  @param [in]  Token             Token to identify this object
  @param [out] HostBridgeInfo    Pointer to store host bridge information

  @retval EFI_SUCCESS             Host bridge info created successfully
  @retval EFI_INVALID_PARAMETER   Invalid parameter
**/
STATIC
EFI_STATUS
CreateHostBridgeInfo (
  IN  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  *ProtocolInstance,
  IN  CM_OBJECT_TOKEN                                Token,
  OUT CM_ARCH_COMMON_CXL_HOST_BRIDGE_INFO            *HostBridgeInfo
  )
{
  if ((ProtocolInstance == NULL) || (HostBridgeInfo == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Found NULL input. ProtocolInstance = %p, HostBridgeInfo = %p\n", __FUNCTION__, ProtocolInstance, HostBridgeInfo));
    return EFI_INVALID_PARAMETER;
  }

  // Validate protocol instance data
  if (ProtocolInstance->CxlBrgBase == 0) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Invalid CXL bridge base address (0x%lx)\n",
      __FUNCTION__,
      ProtocolInstance->CxlBrgBase
      ));
    return EFI_INVALID_PARAMETER;
  }

  // Populate host bridge info
  HostBridgeInfo->Token                 = Token;
  HostBridgeInfo->Uid                   = ProtocolInstance->UID;
  HostBridgeInfo->Version               = CXL_CEDT_CHBS_VERSION_20;
  HostBridgeInfo->ComponentRegisterBase = ProtocolInstance->CxlBrgBase + T410_CXL_BRG_CAP_CHBCR_CAP_0 - CXL_COMPONENT_REGISTER_RANGE_OFFSET_CACHE_MEM;

  DEBUG ((
    DEBUG_ERROR,
    "%a: Created CHBS - UID: %d, Base: 0x%lx\n",
    __FUNCTION__,
    HostBridgeInfo->Uid,
    HostBridgeInfo->ComponentRegisterBase
    ));

  return EFI_SUCCESS;
}

/**
  Create and install CXL Fixed Memory Window Information structures for a single host bridge.

  @param [in]  ParserHandle          Parser handle for configuration manager
  @param [in]  ProtocolInstance      Protocol instance for the host bridge
  @param [in]  HostBridgeToken       Token for the host bridge

  @retval EFI_SUCCESS             Memory window info created and installed successfully
  @retval EFI_INVALID_PARAMETER   Invalid parameter
**/
STATIC
EFI_STATUS
CreateAndInstallMemoryWindows (
  IN  CONST HW_INFO_PARSER_HANDLE                    ParserHandle,
  IN  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  *ProtocolInstance,
  IN  CM_OBJECT_TOKEN                                HostBridgeToken
  )
{
  EFI_STATUS                                   Status;
  CM_ARCH_COMMON_CXL_FIXED_MEMORY_WINDOW_INFO  FixedMemoryWindowInfo;
  CM_OBJ_DESCRIPTOR                            Desc;

  if ((ParserHandle == NULL) || (ProtocolInstance == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: Found NULL input. ParserHandle = %p, ProtocolInstance = %p\n", __FUNCTION__, ParserHandle, ProtocolInstance));
    return EFI_INVALID_PARAMETER;
  }

  // Create vCXL window if present (both base and size must be non-zero)
  if ((ProtocolInstance->vCxlWindowBase != 0) && (ProtocolInstance->vCxlWindowSize != 0)) {
    ZeroMem (&FixedMemoryWindowInfo, sizeof (FixedMemoryWindowInfo));

    // Populate vCXL memory window
    FixedMemoryWindowInfo.BaseHostPhysicalAddress         = ProtocolInstance->vCxlWindowBase;
    FixedMemoryWindowInfo.WindowSizeBytes                 = ProtocolInstance->vCxlWindowSize;
    FixedMemoryWindowInfo.NumberOfInterleaveWays          = 1;
    FixedMemoryWindowInfo.InterleaveArithmetic            = CXL_INTERLEAVE_ARITHMETIC_STANDARD_MODULO;
    FixedMemoryWindowInfo.HostBridgeInterleaveGranularity = 256;
    FixedMemoryWindowInfo.WindowRestrictions              =
      (CXL_WINDOW_RESTRICTIONS_VOLATILE |
       CXL_WINDOW_RESTRICTIONS_FIXED_DEVICE_CONFIGURATION);
    FixedMemoryWindowInfo.QtgId                     = 1;
    FixedMemoryWindowInfo.InterleaveTargetTokens[0] = HostBridgeToken;

    // Install vCXL memory window using NvExtendCmObj
    Desc.ObjectId = CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjCxlFixedMemoryWindowInfo);
    Desc.Size     = sizeof (FixedMemoryWindowInfo);
    Desc.Count    = 1;
    Desc.Data     = &FixedMemoryWindowInfo;

    Status = NvExtendCmObj (ParserHandle, &Desc, CM_NULL_TOKEN, NULL);
    if (Status == EFI_NOT_FOUND) {
      // First object of this type, use NvAddMultipleCmObjWithTokens
      Status = NvAddMultipleCmObjGetTokens (ParserHandle, &Desc, NULL, NULL);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to add first vCXL memory window - %r\n", __FUNCTION__, Status));
        return Status;
      }
    } else if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to extend vCXL memory window - %r\n", __FUNCTION__, Status));
      return Status;
    }

    DEBUG ((
      DEBUG_ERROR,
      "%a: Added vCXL memory window - Base: 0x%lx, Size: 0x%lx\n",
      __FUNCTION__,
      FixedMemoryWindowInfo.BaseHostPhysicalAddress,
      FixedMemoryWindowInfo.WindowSizeBytes
      ));
  }

  // Create CXL window if present (both base and size must be non-zero)
  if ((ProtocolInstance->CxlWindowBase != 0) && (ProtocolInstance->CxlWindowSize != 0)) {
    ZeroMem (&FixedMemoryWindowInfo, sizeof (FixedMemoryWindowInfo));

    // Populate CXL memory window
    FixedMemoryWindowInfo.BaseHostPhysicalAddress         = ProtocolInstance->CxlWindowBase;
    FixedMemoryWindowInfo.WindowSizeBytes                 = ProtocolInstance->CxlWindowSize;
    FixedMemoryWindowInfo.NumberOfInterleaveWays          = 1;
    FixedMemoryWindowInfo.InterleaveArithmetic            = CXL_INTERLEAVE_ARITHMETIC_STANDARD_MODULO;
    FixedMemoryWindowInfo.HostBridgeInterleaveGranularity = 256;
    FixedMemoryWindowInfo.WindowRestrictions              =
      (CXL_WINDOW_RESTRICTIONS_HOST_ONLY_COHERENT |
       CXL_WINDOW_RESTRICTIONS_VOLATILE |
       CXL_WINDOW_RESTRICTIONS_PERSISTENT);
    FixedMemoryWindowInfo.QtgId                     = 1;
    FixedMemoryWindowInfo.InterleaveTargetTokens[0] = HostBridgeToken;

    // Install CXL memory window using NvExtendCmObj
    Desc.ObjectId = CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjCxlFixedMemoryWindowInfo);
    Desc.Size     = sizeof (FixedMemoryWindowInfo);
    Desc.Count    = 1;
    Desc.Data     = &FixedMemoryWindowInfo;

    Status = NvExtendCmObj (ParserHandle, &Desc, CM_NULL_TOKEN, NULL);
    if (Status == EFI_NOT_FOUND) {
      // First object of this type, use NvAddMultipleCmObjWithTokens
      Status = NvAddMultipleCmObjGetTokens (ParserHandle, &Desc, NULL, NULL);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to add first CXL memory window - %r\n", __FUNCTION__, Status));
        return Status;
      }
    } else if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to extend CXL memory window - %r\n", __FUNCTION__, Status));
      return Status;
    }

    DEBUG ((
      DEBUG_ERROR,
      "%a: Added CXL memory window - Base: 0x%lx, Size: 0x%lx\n",
      __FUNCTION__,
      FixedMemoryWindowInfo.BaseHostPhysicalAddress,
      FixedMemoryWindowInfo.WindowSizeBytes
      ));
  }

  return EFI_SUCCESS;
}

/**
  CXL Early Discovery Table (CEDT) Parser.

  This parser dynamically generates CXL Host Bridge Structures (CHBS) and
  CXL Fixed Memory Window Structures (CFMWS) based on the NVIDIA PCI Host
  Bridge Configuration Protocol instances. It also creates CXL System
  Description Structures (CSDS).

  Each protocol instance results in one CHBS entry with UID and Base pulled
  from the UID and CxlBrgBase fields of the structure.

  For memory windows:
  - If vCxlWindowBase and vCxlWindowSize are non-zero, creates a CFMWS using
    those values for Base HPA and Window Size with vCXL Window Restriction bits
  - If CxlWindowBase and CxlWindowSize are non-zero, creates a CFMWS using
    those values for Base HPA and Window Size with CXL Window Restriction bits
  - Some Host Bridges might have both windows

  @param [in]  ParserHandle    A handle to the parser instance.
  @param [in]  FdtBranch       When searching the tree, this FDT branch node
                               is used to start the search.

  @retval EFI_SUCCESS             The parser executed successfully.
  @retval EFI_ABORTED             An error occurred.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
  @retval EFI_NOT_FOUND           Not found.
  @retval EFI_UNSUPPORTED         Unsupported.
**/
EFI_STATUS
EFIAPI
CedtParser (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        INT32                  FdtBranch
  )
{
  EFI_STATUS                                  Status;
  CM_ARCH_COMMON_CXL_HOST_BRIDGE_INFO         *HostBridgeInfo = NULL;
  CM_ARCH_COMMON_CXL_SYSTEM_DESCRIPTION_INFO  SystemDescriptionInfo;
  CM_STD_OBJ_ACPI_TABLE_INFO                  AcpiTableHeader;
  CM_OBJ_DESCRIPTOR                           Desc;
  CM_OBJECT_TOKEN                             *HostBridgeTokens = NULL;
  UINTN                                       HandleIndex;
  EFI_HANDLE                                  *HandleBuffer = NULL;
  UINTN                                       HandleCount;

  NV_ASSERT_RETURN (ParserHandle != NULL, return EFI_INVALID_PARAMETER, "%a: ParserHandle must not be NULL!\n", __FUNCTION__);

  DEBUG ((DEBUG_INFO, "%a: Parsing CXL Early Discovery Table (CEDT)\n", __FUNCTION__));

  // Get handles
  Status = LocateHostBridgeProtocols (&HandleBuffer, &HandleCount);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate host bridge protocols - %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (HandleCount == 0) {
    DEBUG ((DEBUG_ERROR, "%a: No host bridge protocols found\n", __FUNCTION__));
    Status = EFI_NOT_FOUND;
    goto CleanupAndReturn;
  }

  // Allocate tokens for host bridges
  Status = NvAllocateCmTokens (ParserHandle, (UINT32)HandleCount, &HostBridgeTokens);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate host bridge tokens - %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  // Allocate array for all host bridge structures
  HostBridgeInfo = AllocateZeroPool (HandleCount * sizeof (CM_ARCH_COMMON_CXL_HOST_BRIDGE_INFO));
  if (HostBridgeInfo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate host bridge info array\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  // Loop through each handle to process individually
  for (HandleIndex = 0; HandleIndex < HandleCount; HandleIndex++) {
    NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  *ProtocolInstance;

    // Get the protocol instance for this handle
    Status = gBS->HandleProtocol (
                    HandleBuffer[HandleIndex],
                    &gNVIDIAPciHostBridgeConfigurationProtocolGuid,
                    (VOID **)&ProtocolInstance
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get protocol from handle %u - %r\n", __FUNCTION__, (UINT32)HandleIndex, Status));
      goto CleanupAndReturn;
    }

    // Create host bridge info structure for this handle
    Status = CreateHostBridgeInfo (ProtocolInstance, HostBridgeTokens[HandleIndex], &HostBridgeInfo[HandleIndex]);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create host bridge info for handle %u - %r\n", __FUNCTION__, (UINT32)HandleIndex, Status));
      goto CleanupAndReturn;
    }

    // Create and install memory windows for this host bridge
    Status = CreateAndInstallMemoryWindows (ParserHandle, ProtocolInstance, HostBridgeTokens[HandleIndex]);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to create memory windows for handle %u - %r\n", __FUNCTION__, (UINT32)HandleIndex, Status));
      goto CleanupAndReturn;
    }

    DEBUG ((DEBUG_INFO, "%a: Successfully processed host bridge %u\n", __FUNCTION__, (UINT32)HandleIndex));
  }

  // Install all host bridge info structures with a single NvAddMultipleCmObjWithTokens call
  Desc.ObjectId = CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjCxlHostBridgeInfo);
  Desc.Size     = HandleCount * sizeof (CM_ARCH_COMMON_CXL_HOST_BRIDGE_INFO);
  Desc.Count    = (UINT32)HandleCount;
  Desc.Data     = HostBridgeInfo;

  Status = NvAddMultipleCmObjWithTokens (ParserHandle, &Desc, HostBridgeTokens, CM_NULL_TOKEN);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to add host bridge info structures - %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  // Add CSDS structure
  // Configure CSDS structure with system capabilities
  // Bit 2 is set (viral policy enabled)
  SystemDescriptionInfo.SystemCapabilities = CXL_SYSTEM_DESCRIPTION_STRUCTURE_SYSTEM_CAPABILITIES_VIRAL_POLICY;

  // Add CXL System Description Info object to Configuration Manager
  Desc.ObjectId = CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjCxlSystemDescriptionInfo);
  Desc.Size     = sizeof (CM_ARCH_COMMON_CXL_SYSTEM_DESCRIPTION_INFO);
  Desc.Count    = 1;
  Desc.Data     = &SystemDescriptionInfo;

  Status = NvAddMultipleCmObjGetTokens (ParserHandle, &Desc, NULL, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to add CXL System Description Info - %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  DEBUG ((DEBUG_INFO, "*** CEDT PARSER: Successfully added System Description object! ***\n"));

  // Register the CEDT ACPI table generator with CXL revision 2 support
  AcpiTableHeader.AcpiTableSignature = CXL_EARLY_DISCOVERY_TABLE_SIGNATURE;
  AcpiTableHeader.AcpiTableRevision  = CXL_EARLY_DISCOVERY_TABLE_REVISION_02;
  AcpiTableHeader.TableGeneratorId   = CREATE_STD_ACPI_TABLE_GEN_ID (EStdAcpiTableIdCedt);
  AcpiTableHeader.AcpiTableData      = NULL;
  AcpiTableHeader.OemTableId         = PcdGet64 (PcdAcpiDefaultOemTableId);
  AcpiTableHeader.OemRevision        = FixedPcdGet64 (PcdAcpiDefaultOemRevision);
  AcpiTableHeader.MinorRevision      = 0;

  Status = NvAddAcpiTableGenerator (ParserHandle, &AcpiTableHeader);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to add CEDT ACPI table generator - %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  DEBUG ((DEBUG_INFO, "%a: Successfully parsed CEDT information with CSDS support\n", __FUNCTION__));
  DEBUG ((
    DEBUG_INFO,
    "%a: Created %u CHBS entries from %u protocol instances\n",
    __FUNCTION__,
    (UINT32)HandleCount,
    (UINT32)HandleCount
    ));

CleanupAndReturn:
  FREE_NON_NULL (HostBridgeTokens);
  FREE_NON_NULL (HostBridgeInfo);
  FREE_NON_NULL (HandleBuffer);

  return Status;
}

REGISTER_PARSER_FUNCTION (CedtParser, "skip-cedt-table")
