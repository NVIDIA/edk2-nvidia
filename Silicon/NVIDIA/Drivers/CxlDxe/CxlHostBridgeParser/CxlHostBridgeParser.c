/** @file
  CXL Host Bridge parser.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "CxlHostBridgeParser.h"

#include <PiDxe.h>

#include <Library/CxlProtocolLib.h>
#include <Library/DebugLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>

#include <Protocol/CxlEntityProtocol.h>
#include <Protocol/PciHostBridgeConfiguration.h>

#include <T410/T410Definitions.h>

/**
  Function to parse a CXL Host Bridge.

  @param  [in]  Controller        The Controller handle of the Host Bridge.
  @param  [in]  DevicePath        The Device Path of the Host Bridge.
  @param  [in]  PciHbConfig       The PciHbConfig protocol of the Host Bridge.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
**/
EFI_STATUS
EFIAPI
CxlHostBridge (
  IN  EFI_HANDLE                                     Controller,
  IN  EFI_DEVICE_PATH_PROTOCOL                       *DevicePath,
  IN  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  *PciHbConfig
  )
{
  EFI_STATUS           Status;
  CXL_ENTITY_PROTOCOL  *CxlEntityProtocol = NULL;
  UINT32               Socket;

  // Register the protocol for this entity
  CxlEntityProtocol = AllocateZeroPool (sizeof (CXL_ENTITY_PROTOCOL));
  if (CxlEntityProtocol == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate CxlEntity protocol\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto CleanupAndReturn;
  }

  DEBUG ((DEBUG_ERROR, "%a: PciHbConfig->Segment = %u, UID = %u, Socket = %u, CxlBrgBase = 0x%lx\n", __FUNCTION__, PciHbConfig->Segment, PciHbConfig->UID, PciHbConfig->SocketId, PciHbConfig->CxlBrgBase));

  Socket                                                = PciHbConfig->SocketId;
  CxlEntityProtocol->Handle                             = Controller;
  CxlEntityProtocol->Type                               = CXL_HOST_BRIDGE;
  CxlEntityProtocol->RegisterOffsets.ComponentRegisters = PciHbConfig->CxlBrgBase + T410_CXL_BRG_CAP_CHBCR_CAP_0 - CXL_COMPONENT_REGISTER_RANGE_OFFSET_CACHE_MEM;
  CxlEntityProtocol->Socket                             = Socket;
  CxlEntityProtocol->Segment                            = PciHbConfig->Segment;

  Status = CxlProtocolLibGatherMemoryInfo (CxlEntityProtocol, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to populate CxlEntity protocol memory info: %r\n", __FUNCTION__, Status));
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
  if (EFI_ERROR (Status)) {
    CxlProtocolLibFree (CxlEntityProtocol);
  }

  return Status;
}
