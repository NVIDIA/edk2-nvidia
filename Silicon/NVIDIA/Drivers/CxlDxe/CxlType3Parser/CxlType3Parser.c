/** @file
  CXL Type 3 parser.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "CxlType3Parser.h"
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
  DVSEC_CXL_DEVICE = 0,
  DVSEC_FLEX_BUS_PORT,
  DVSEC_REGISTER_LOCATOR,

  MANDATORY_IDS_COUNT,

  // Optional IDs
  DVSEC_GPF_CXL_DEVICE = MANDATORY_IDS_COUNT,

  TOTAL_IDS_COUNT
} TYPE3_DVSEC_OFFSET_INDEXES;
#define  OPTIONAL_IDS_COUNT  (TOTAL_IDS_COUNT - MANDATORY_IDS_COUNT)

/**
  Function to parse a Type 3 CXL device.

  @param  [in]  Controller        The Controller handle of the entity.
  @param  [in]  CxlParentHandle   The handle of the entity's parent.
  @param  [in]  PciIo             The PciIo protocol of the entity.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
**/
EFI_STATUS
EFIAPI
CxlType3 (
  IN  EFI_HANDLE           Controller,
  IN  EFI_HANDLE           CxlParentHandle,
  IN  EFI_PCI_IO_PROTOCOL  *PciIo
  )
{
  EFI_STATUS                          Status;
  UINT16                              DvsecIds[MANDATORY_IDS_COUNT + OPTIONAL_IDS_COUNT] = {
    // Mandatory Offsets for Type 3 device
    [DVSEC_CXL_DEVICE]       = CXL_DVSEC_ID_PCIE_DVSEC_FOR_CXL_DEVICE,
    [DVSEC_FLEX_BUS_PORT]    = CXL_DVSEC_ID_PCIE_DVSEC_FOR_FLEX_BUS_PORT,
    [DVSEC_REGISTER_LOCATOR] = CXL_DVSEC_ID_REGISTER_LOCATOR,
    // Optional Offsets for Type 3 device
    [DVSEC_GPF_CXL_DEVICE] = CXL_DVSEC_ID_GPF_DVSEC_FOR_CXL_DEVICES
  };
  UINT32                              DvsecOffsets[MANDATORY_IDS_COUNT + OPTIONAL_IDS_COUNT]   = { 0 };
  INT8                                DvsecRevisions[MANDATORY_IDS_COUNT + OPTIONAL_IDS_COUNT] = { 0 };
  UINTN                               OffsetIndex;
  CXL_3_2_DVSEC_FLEX_BUS_PORT_STATUS  ExpectedPortStatus = {
    .Bits                     = {
      .Cxl68bFlitAndVhEnabled = 1,
      .MemEnabled             = 1,
      .IoEnabled              = 1
    }
  };
  CXL_3_2_DVSEC_FLEX_BUS_PORT_STATUS  PortStatusMask = {
    .Bits                     = {
      .Cxl68bFlitAndVhEnabled = 1,
      .MemEnabled             = 1,
      .IoEnabled              = 1
    }
  };
  UINT8                               DevicePortType;
  CXL_ENTITY_PROTOCOL                 *CxlEntityProtocol = NULL;
  CXL_DVSEC_FLEX_BUS_DEVICE_CONTROL   DeviceControl;

  // Make sure PCIE header says this is a device
  if (!PcieLibIsHeaderType (PciIo, HEADER_TYPE_DEVICE)) {
    return EFI_UNSUPPORTED;
  }

  // Make sure device is an endpoint
  Status = PcieLibGetDevicePortType (PciIo, &DevicePortType);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "%a: Failed to get device port type: %r\n", __FUNCTION__, Status));
    return EFI_UNSUPPORTED;
  }

  if (DevicePortType != PCIE_DEVICE_PORT_TYPE_PCIE_ENDPOINT) {
    DEBUG ((DEBUG_INFO, "%a: Device is not an endpoint\n", __FUNCTION__));
    return EFI_UNSUPPORTED;
  }

  // Make sure ClassCode is for Type 3 device
  if (!PcieLibIsClassCode (PciIo, &mCxlType3ClassCode)) {
    return EFI_UNSUPPORTED;
  }

  // Locate the CXL DVSEC capabilities
  Status = CxlLibFindCxlDvsecIds (PciIo, MANDATORY_IDS_COUNT + OPTIONAL_IDS_COUNT, DvsecIds, DvsecOffsets, DvsecRevisions);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to find any required CXL DVSEC IDs: %r\n", __FUNCTION__, Status));
    return EFI_UNSUPPORTED;
  }

  // Make sure we found all the mandatory offsets
  for (OffsetIndex = 0; OffsetIndex < MANDATORY_IDS_COUNT; OffsetIndex++) {
    if (DvsecOffsets[OffsetIndex] == 0) {
      DEBUG ((DEBUG_ERROR, "%a: Didn't find a CXL DVSEC offset for mandatory CXL DVSEC ID 0x%x\n", __FUNCTION__, DvsecIds[OffsetIndex]));
      return EFI_UNSUPPORTED;
    }
  }

  // Make sure CXL DEVICE revision is 1 or higher
  if (DvsecRevisions[DVSEC_CXL_DEVICE] < CXL_DVSEC_CXL_DEVICE_REVISION_1) {
    DEBUG ((DEBUG_ERROR, "%a: Only CXL DEVICE revision %d or higher is supported, but found revision %d\n", __FUNCTION__, CXL_DVSEC_CXL_DEVICE_REVISION_1, DvsecRevisions[DVSEC_CXL_DEVICE]));
    return EFI_UNSUPPORTED;
  }

  // Make sure CXL FLEX BUS PORT revision is 1 or higher
  if (DvsecRevisions[DVSEC_FLEX_BUS_PORT] < CXL_DVSEC_FLEX_BUS_PORT_REVISION_1) {
    DEBUG ((DEBUG_ERROR, "%a: Only FLEX_BUS_PORT revision %d or higher is supported, but found revision %d\n", __FUNCTION__, CXL_DVSEC_FLEX_BUS_PORT_REVISION_1, DvsecRevisions[DVSEC_FLEX_BUS_PORT]));
    return EFI_UNSUPPORTED;
  }

  // Make sure we trained as CXL.mem and not CXL.cache
  Status = CxlProtocolLibCheckPortStatus (PciIo, DvsecOffsets[DVSEC_FLEX_BUS_PORT], ExpectedPortStatus.Uint16, PortStatusMask.Uint16, CxlParentHandle);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to check CXL port status: %r\n", __FUNCTION__, Status));
    return EFI_UNSUPPORTED;
  }

  DEBUG ((DEBUG_ERROR, "%a: Determined that this is a CXL Type 3 device\n", __FUNCTION__));

  // Enable Memory
  Status = CxlLibGetDeviceControl (PciIo, DvsecOffsets[DVSEC_CXL_DEVICE], &DeviceControl);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get device control: %r\n", __FUNCTION__, Status));
    return EFI_UNSUPPORTED;
  }

  if (DeviceControl.Bits.MemEnable == 0) {
    DeviceControl.Bits.MemEnable = 1;
    Status                       = CxlLibWriteDeviceControl (PciIo, DvsecOffsets[DVSEC_CXL_DEVICE], &DeviceControl);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to write device control: %r\n", __FUNCTION__, Status));
      return EFI_UNSUPPORTED;
    }
  }

  Status = PcieLibSetCommandRegister (PciIo, EFI_PCI_COMMAND_MEMORY_SPACE | EFI_PCI_COMMAND_IO_SPACE | EFI_PCI_COMMAND_BUS_MASTER);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to set command register to enable memory and io space: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  // Create the protocol for this entity
  CxlEntityProtocol = AllocateZeroPool (sizeof (CXL_ENTITY_PROTOCOL));
  if (CxlEntityProtocol == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate CxlEntity protocol\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  CxlEntityProtocol->Handle = Controller;
  CxlEntityProtocol->Type   = CXL_TYPE3_DEVICE;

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

  CxlEntityProtocol->DvsecOffsets.Devices         = DvsecOffsets[DVSEC_CXL_DEVICE];
  CxlEntityProtocol->DvsecOffsets.FlexBus         = DvsecOffsets[DVSEC_FLEX_BUS_PORT];
  CxlEntityProtocol->DvsecOffsets.RegisterLocator = DvsecOffsets[DVSEC_REGISTER_LOCATOR];
  CxlEntityProtocol->DvsecOffsets.GpfForDevices   = DvsecOffsets[DVSEC_GPF_CXL_DEVICE];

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

REGISTER_CXL_PARSER_FUNCTION (CxlType3, "skip-cxl-type3");
