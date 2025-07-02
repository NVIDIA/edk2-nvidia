/** @file
  CXL Root Port parser.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "CxlRootPortParser.h"
#include "../CxlDxe.h"

#include <IndustryStandard/Cxl.h>
#include <IndustryStandard/Pci.h>

#include <Library/CxlLib.h>
#include <Library/CxlProtocolLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcieLib.h>
#include <Library/UefiBootServicesTableLib.h>

#include <Protocol/CxlEntityProtocol.h>

typedef enum {
  // Mandatory IDs
  DVSEC_CXL_PORT = 0,
  DVSEC_GPF_CXL_PORT,
  DVSEC_FLEX_BUS_PORT,
  DVSEC_REGISTER_LOCATOR,

  MANDATORY_IDS_COUNT,

  // Optional IDs

  TOTAL_IDS_COUNT = MANDATORY_IDS_COUNT
} ROOT_PORT_DVSEC_OFFSET_INDEXES;
#define OPTIONAL_IDS_COUNT  (TOTAL_IDS_COUNT - MANDATORY_IDS_COUNT)

/**
  Function to parse a Root Port CXL entity.

  @param  [in]  Controller        The Controller handle of the entity.
  @param  [in]  CxlParentHandle   The handle of the entity's parent.
  @param  [in]  PciIo             The PciIo protocol of the entity.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
**/
EFI_STATUS
EFIAPI
CxlRootPort (
  IN  EFI_HANDLE           Controller,
  IN  EFI_HANDLE           CxlParentHandle,
  IN  EFI_PCI_IO_PROTOCOL  *PciIo
  )
{
  EFI_STATUS           Status;
  UINT16               DvsecIds[MANDATORY_IDS_COUNT + OPTIONAL_IDS_COUNT] = {
    // Mandatory Offsets
    [DVSEC_CXL_PORT]         = CXL_DVSEC_ID_CXL20_EXTENSIONS_DVSEC_FOR_PORTS,
    [DVSEC_GPF_CXL_PORT]     = CXL_DVSEC_ID_GPF_DVSEC_FOR_CXL_PORTS,
    [DVSEC_FLEX_BUS_PORT]    = CXL_DVSEC_ID_PCIE_DVSEC_FOR_FLEX_BUS_PORT,
    [DVSEC_REGISTER_LOCATOR] = CXL_DVSEC_ID_REGISTER_LOCATOR,
    // Optional Offsets
  };
  UINT32               DvsecOffsets[MANDATORY_IDS_COUNT + OPTIONAL_IDS_COUNT]   = { 0 };
  INT8                 DvsecRevisions[MANDATORY_IDS_COUNT + OPTIONAL_IDS_COUNT] = { 0 };
  UINTN                OffsetIndex;
  UINT8                DevicePortType;
  CXL_ENTITY_PROTOCOL  *CxlEntityProtocol = NULL;

  // Make sure PCIE header says this is a bridge
  if (!PcieLibIsHeaderType (PciIo, HEADER_TYPE_PCI_TO_PCI_BRIDGE)) {
    return EFI_UNSUPPORTED;
  }

  Status = PcieLibGetDevicePortType (PciIo, &DevicePortType);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "%a: Failed to get device port type: %r\n", __FUNCTION__, Status));
    return EFI_UNSUPPORTED;
  }

  if (DevicePortType != PCIE_DEVICE_PORT_TYPE_ROOT_PORT) {
    DEBUG ((DEBUG_INFO, "%a: Device is not a root port\n", __FUNCTION__));
    return EFI_UNSUPPORTED;
  }

  // Locate the CXL DVSEC capabilities
  Status = CxlLibFindCxlDvsecIds (PciIo, MANDATORY_IDS_COUNT + OPTIONAL_IDS_COUNT, DvsecIds, DvsecOffsets, DvsecRevisions);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "%a: Failed to find any required CXL DVSEC IDs: %r\n", __FUNCTION__, Status));
    return EFI_UNSUPPORTED;
  }

  // Make sure we found all the mandatory offsets
  for (OffsetIndex = 0; OffsetIndex < MANDATORY_IDS_COUNT; OffsetIndex++) {
    if (DvsecOffsets[OffsetIndex] == 0) {
      DEBUG ((DEBUG_ERROR, "%a: Didn't find a CXL DVSEC offset for mandatory CXL DVSEC ID 0x%x\n", __FUNCTION__, DvsecIds[OffsetIndex]));
      return EFI_UNSUPPORTED;
    }
  }

  // Make sure CXL FLEX BUS PORT revision is 1 or higher
  if (DvsecRevisions[DVSEC_FLEX_BUS_PORT] < CXL_DVSEC_FLEX_BUS_PORT_REVISION_1) {
    DEBUG ((DEBUG_ERROR, "%a: Only FLEX_BUS_PORT revision %d or higher is supported, but found revision %d\n", __FUNCTION__, CXL_DVSEC_FLEX_BUS_PORT_REVISION_1, DvsecRevisions[DVSEC_FLEX_BUS_PORT]));
    return EFI_UNSUPPORTED;
  }

  DEBUG ((DEBUG_ERROR, "%a: Determined that this is a CXL Root Port\n", __FUNCTION__));

  // Register the protocol for this entity
  CxlEntityProtocol = AllocateZeroPool (sizeof (CXL_ENTITY_PROTOCOL));
  if (CxlEntityProtocol == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate CxlEntity protocol\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  CxlEntityProtocol->Handle = Controller;
  CxlEntityProtocol->Type   = CXL_ROOT_PORT;

  Status = PcieLibGetLinkPortNumber (PciIo, &CxlEntityProtocol->ParentPortNumber);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get link port number: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  Status = PciIo->GetLocation (PciIo, &CxlEntityProtocol->Segment, &CxlEntityProtocol->Bus, &CxlEntityProtocol->Device, &CxlEntityProtocol->Function);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get PCI location: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  CxlEntityProtocol->DvsecOffsets.ExtensionsForPorts = DvsecOffsets[DVSEC_CXL_PORT];
  CxlEntityProtocol->DvsecOffsets.GpfForDevices      = DvsecOffsets[DVSEC_GPF_CXL_PORT];
  CxlEntityProtocol->DvsecOffsets.FlexBus            = DvsecOffsets[DVSEC_FLEX_BUS_PORT];
  CxlEntityProtocol->DvsecOffsets.RegisterLocator    = DvsecOffsets[DVSEC_REGISTER_LOCATOR];

  Status = CxlProtocolLibGatherRegisterOffsets (CxlEntityProtocol, PciIo);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to populate CxlEntity protocol register offsets: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  Status = CxlProtocolLibGatherMemoryInfo (CxlEntityProtocol, PciIo);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to populate CxlEntity protocol memory info: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  Status = CxlProtocolLibConnectChildToParent (CxlEntityProtocol, CxlParentHandle);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to connect CxlEntity protocol to its parent: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  CxlProtocolLibAddName (CxlEntityProtocol);

  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Controller,
                  &gNVIDIACxlEntityProtocolGuid,
                  CxlEntityProtocol,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Got %r installing CxlEntity protocol\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  CxlProtocolLibDump (CxlEntityProtocol, DEBUG_VERBOSE);

CleanupAndReturn:
  if (EFI_ERROR (Status) && (CxlEntityProtocol != NULL)) {
    CxlProtocolLibFree (CxlEntityProtocol);
  }

  return Status;
}

REGISTER_CXL_PARSER_FUNCTION (CxlRootPort, "skip-cxl-root-port");
