/** @file

  CXL Driver

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include "CxlDxe.h"
#include "CxlHostBridgeParser/CxlHostBridgeParser.h"
#include "Protocol/CxlEntityProtocol.h"

#include <PiDxe.h>

#include <Library/BaseMemoryLib.h>
#include <Library/CxlLib.h>
#include <Library/CxlProtocolLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/UefiBootServicesTableLib.h>

#include <Protocol/PciIo.h>
#include <Protocol/PciHostBridgeConfiguration.h>

/**
 * A list of all the CXL type parsers that have been registered.
 **/
CXL_PARSER_INFO  *mCxlTypeParsers    = NULL;
UINT32           mCxlTypeParserCount = 0;

// Events for CXL
STATIC EFI_EVENT  PcieEnumerationCompletedEvent        = NULL;
VOID              *mPciEnumerationCompleteRegistration = NULL;

/**
  Event handler for CXL that programs the HDMs once the PCIE enumeration is complete.

  @param[in]  Event   The event that occurred.
  @param[in]  Context The context for the event.
**/
VOID
EFIAPI
CxlEventHandler (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  EFI_STATUS                                Status;
  CXL_ENTITY_PROTOCOL                       *CxlEntityProtocol;
  EFI_HANDLE                                *CxlEntityHandles = NULL;
  UINTN                                     CxlEntityCount;
  UINTN                                     CxlEntityIndex;
  CXL_ENTITY_PROTOCOL                       **CxlEntityProtocols = NULL;
  CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD  EventInterruptPolicy = {
    .InformationalEventLogInterruptSettings   = {
      .Bits                                   = {
        .InterruptMode                        = CXL_EVENT_LOG_INTERRUPT_MODE_MSI_MSIX,
      }
    },
    .WarningEventLogInterruptSettings         = {
      .Bits                                   = {
        .InterruptMode                        = CXL_EVENT_LOG_INTERRUPT_MODE_MSI_MSIX,
      }
    },
    .FailureEventLogInterruptSettings         = {
      .Bits                                   = {
        .InterruptMode                        = CXL_EVENT_LOG_INTERRUPT_MODE_MSI_MSIX,
      }
    },
    .FatalEventLogInterruptSettings           = {
      .Bits                                   = {
        .InterruptMode                        = CXL_EVENT_LOG_INTERRUPT_MODE_MSI_MSIX,
      }
    },
    .DynamicCapacityEventLogInterruptSettings = {
      .Bits                                   = {
        .InterruptMode                        = CXL_EVENT_LOG_INTERRUPT_MODE_MSI_MSIX,
      }
    }
  };

  if (Event == PcieEnumerationCompletedEvent) {
    gBS->CloseEvent (PcieEnumerationCompletedEvent);

    CxlProtocolLibDumpHierarchy (DEBUG_VERBOSE);

    // Update the fabric routing to allow for all the plugged devices to be routed
    Status = CxlProtocolLibUpdateFabricRouting ();
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to update fabric routing - %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    // Gather all the CXL entity handles
    CxlEntityHandles = NULL;

    Status = gBS->LocateHandleBuffer (
                    ByProtocol,
                    &gNVIDIACxlEntityProtocolGuid,
                    NULL,
                    &CxlEntityCount,
                    &CxlEntityHandles
                    );
    if (Status == EFI_NOT_FOUND) {
      DEBUG ((DEBUG_INFO, "%a: No CXL entity handles found; no CXL programming required\n", __FUNCTION__));
      Status = EFI_SUCCESS;
      goto CleanupAndReturn;
    }

    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol handles - %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    // Translate the handles into CxlEntityProtocol pointers
    CxlEntityProtocols = AllocateZeroPool (CxlEntityCount * sizeof (CXL_ENTITY_PROTOCOL *));
    if (CxlEntityProtocols == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for CxlEntityProtocols - %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    for (CxlEntityIndex = 0; CxlEntityIndex < CxlEntityCount; CxlEntityIndex++) {
      Status = gBS->HandleProtocol (
                      CxlEntityHandles[CxlEntityIndex],
                      &gNVIDIACxlEntityProtocolGuid,
                      (VOID **)&CxlEntityProtocols[CxlEntityIndex]
                      );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol - %r\n", __FUNCTION__, Status));
        goto CleanupAndReturn;
      }
    }

    // Generate the memory regions for each entity, rooted in the HBs
    for (CxlEntityIndex = 0; CxlEntityIndex < CxlEntityCount; CxlEntityIndex++) {
      if (CxlEntityProtocols[CxlEntityIndex]->Type == CXL_HOST_BRIDGE) {
        Status = CxlProtocolLibGenerateMemoryRegions (CxlEntityProtocols[CxlEntityIndex]);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to generate CXL memory regions - %r. Continuing to the next entity.\n", __FUNCTION__, Status));
          continue;
        }
      }
    }

    // Assign memory addresess
    Status = CxlProtocolLibAssignAddressesToMemoryRegions ();
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to assign addresses to memory regions - %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    // Set Extended Security for each HB that has a vCXL behind it
    Status = CxlProtocolLibProgramType2DeviceExtendedSecurityCapability (CXL_SECURITY_DEVICE_TRUST_LEVEL_TRUSTED_CXL_MEMORY_ONLY);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to program type 2 device extended security capability - %r\n", __FUNCTION__, Status));
    }

    // For each CXL entity, program its HDM decoders (if any) and update/lock the DVSEC range (if any)
    // Write the DVSEC range bases for the devices and locks them if CCA or vCXL
    for (CxlEntityIndex = 0; CxlEntityIndex < CxlEntityCount; CxlEntityIndex++) {
      CXL_HDM_DECODER_INFO  *HdmDecoderInfo;
      UINT8                 HdmDecoderInfoCount;
      UINT8                 SoftwareVersion;
      BOOLEAN               LockEverything;
      BOOLEAN               IsDevice;
      BOOLEAN               PoisonOnDecodeError = TRUE;

      CxlEntityProtocol = CxlEntityProtocols[CxlEntityIndex];

      DEBUG ((DEBUG_VERBOSE, "%a: Programming CxlEntityProtocol->Name: %s\n", __FUNCTION__, CxlEntityProtocol->Name));

      IsDevice = ((CxlEntityProtocol->Type == CXL_TYPE2_DEVICE) ||
                  (CxlEntityProtocol->Type == CXL_TYPE3_DEVICE));

      LockEverything = TRUE; // JDS TODO query CcaEnabled;

      // Program the HDM decoders for the entity
      if (CxlEntityProtocol->HdmDecoderCount > 0) {
        DEBUG ((DEBUG_VERBOSE, "%a: Generating HDM decoder programming info for %s\n", __FUNCTION__, CxlEntityProtocol->Name));
        Status = CxlProtocolLibGenerateHdmDecoderProgrammingInfo (CxlEntityProtocol, LockEverything, &HdmDecoderInfo, &HdmDecoderInfoCount, &SoftwareVersion);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to generate HDM decoder programming info - %r\n", __FUNCTION__, Status));
          continue;
        }

        DEBUG ((DEBUG_VERBOSE, "%a: Programming HDM decoders for %s, HdmDecoderInfoCount: %u\n", __FUNCTION__, CxlEntityProtocol->Name, HdmDecoderInfoCount));
        Status = CxlLibProgramHdmDecoders (CxlEntityProtocol->RegisterOffsets.ComponentRegisters, IsDevice, PoisonOnDecodeError, SoftwareVersion, HdmDecoderInfoCount, HdmDecoderInfo);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to program HDM decoders - %r\n", __FUNCTION__, Status));
          continue;
        }
      }

      // For devices, program the DVSEC range bases & set the Event Interrupt Policy
      if (IsDevice) {
        DEBUG ((DEBUG_VERBOSE, "%a: Programming DVSEC range bases for %s\n", __FUNCTION__, CxlEntityProtocol->Name));
        Status = CxlProtocolLibProgramDvsecRangeBases (CxlEntityProtocol, LockEverything);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to program DVSEC range bases - %r\n", __FUNCTION__, Status));
          continue;
        }

        DEBUG ((DEBUG_VERBOSE, "%a: Setting Event Interrupt Policy for %s\n", __FUNCTION__, CxlEntityProtocol->Name));
        Status = CxlProtocolLibSetEventInterruptPolicy (CxlEntityProtocol, NULL, &EventInterruptPolicy);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to set Event Interrupt Policy - %r\n", __FUNCTION__, Status));
          if (Status == EFI_UNSUPPORTED) {
            DEBUG ((DEBUG_ERROR, "%a: This device may not support device registers (eg. CXL 2.0 device).\n", __FUNCTION__));
          } else {
            continue;
          }
        }
      }
    }

    // Program the top level regions into the memory map
    Status = CxlProtocolLibProgramTopLevelRegions ();
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to program top level regions - %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  }

CleanupAndReturn:
  FREE_NON_NULL (CxlEntityHandles);
  FREE_NON_NULL (CxlEntityProtocols);

  return;
}

/**
  Tests to see if this driver supports a given controller. If a child device is provided,
  it further tests to see if this driver supports creating a handle for the specified child device.

  This function checks to see if the driver specified by This supports the device specified by
  ControllerHandle. Drivers will typically use the device path attached to
  ControllerHandle and/or the services from the bus I/O abstraction attached to
  ControllerHandle to determine if the driver supports ControllerHandle. This function
  may be called many times during platform initialization. In order to reduce boot times, the tests
  performed by this function must be very small, and take as little time as possible to execute. This
  function must not change the state of any hardware devices, and this function must be aware that the
  device specified by ControllerHandle may already be managed by the same driver or a
  different driver. This function must match its calls to AllocatePages() with FreePages(),
  AllocatePool() with FreePool(), and OpenProtocol() with CloseProtocol().
  Since ControllerHandle may have been previously started by the same driver, if a protocol is
  already in the opened state, then it must not be closed with CloseProtocol(). This is required
  to guarantee the state of ControllerHandle is not modified by this function.

  @param[in]  This                 A pointer to the EFI_DRIVER_BINDING_PROTOCOL instance.
  @param[in]  ControllerHandle     The handle of the controller to test. This handle
                                   must support a protocol interface that supplies
                                   an I/O abstraction to the driver.
  @param[in]  RemainingDevicePath  A pointer to the remaining portion of a device path.  This
                                   parameter is ignored by device drivers, and is optional for bus
                                   drivers. For bus drivers, if this parameter is not NULL, then
                                   the bus driver must determine if the bus controller specified
                                   by ControllerHandle and the child controller specified
                                   by RemainingDevicePath are both supported by this
                                   bus driver.

  @retval EFI_SUCCESS              The device specified by ControllerHandle and
                                   RemainingDevicePath is supported by the driver specified by This.
  @retval EFI_ALREADY_STARTED      The device specified by ControllerHandle and
                                   RemainingDevicePath is already being managed by the driver
                                   specified by This.
  @retval EFI_ACCESS_DENIED        The device specified by ControllerHandle and
                                   RemainingDevicePath is already being managed by a different
                                   driver or an application that requires exclusive access.
                                   Currently not implemented.
  @retval EFI_UNSUPPORTED          The device specified by ControllerHandle and
                                   RemainingDevicePath is not supported by the driver specified by This.
**/
EFI_STATUS
EFIAPI
CxlDriverBindingSupported (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   Controller,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath
  )
{
  EFI_STATUS                                     Status;
  EFI_DEVICE_PATH_PROTOCOL                       *DevicePath;
  EFI_PCI_IO_PROTOCOL                            *PciIo;
  UINTN                                          Segment;
  UINTN                                          Bus;
  UINTN                                          Device;
  UINTN                                          Function;
  UINTN                                          ParserIndex;
  UINT32                                         ExtCapOffset;
  EFI_HANDLE                                     CxlParentHandle;
  NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL  *PciHbConfig;

  if (mCxlTypeParserCount == 0) {
    DEBUG ((DEBUG_WARN, "%a: No CXL type parsers registered\n", __FUNCTION__));
    return EFI_UNSUPPORTED;
  }

  // Return success if we already have a Cxl Entity for this controller
  Status = gBS->OpenProtocol (
                  Controller,
                  &gNVIDIACxlEntityProtocolGuid,
                  NULL,
                  NULL,
                  NULL,
                  EFI_OPEN_PROTOCOL_TEST_PROTOCOL
                  );
  if (!EFI_ERROR (Status)) {
    return EFI_SUCCESS;
  }

  //
  // Open the EFI Device Path protocol needed to determine the CXL parent of the controller
  //
  Status = gBS->OpenProtocol (
                  Controller,
                  &gEfiDevicePathProtocolGuid,
                  (VOID **)&DevicePath,
                  This->DriverBindingHandle,
                  Controller,
                  EFI_OPEN_PROTOCOL_GET_PROTOCOL // EFI_OPEN_PROTOCOL_BY_DRIVER
                  );
  if (Status == EFI_ALREADY_STARTED) {
    Status = EFI_SUCCESS;
    goto Done;
  }

  if (EFI_ERROR (Status)) {
    goto Done;
  }

  // Check if this controller is a Host Bridge
  Status = gBS->OpenProtocol (
                  Controller,
                  &gNVIDIAPciHostBridgeConfigurationProtocolGuid,
                  (VOID **)&PciHbConfig,
                  This->DriverBindingHandle,
                  Controller,
                  EFI_OPEN_PROTOCOL_GET_PROTOCOL // EFI_OPEN_PROTOCOL_BY_DRIVER
                  );
  if (!EFI_ERROR (Status)) {
    Status = CxlHostBridge (Controller, DevicePath, PciHbConfig);
    if (!EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Segment: 0x%02x\t Bus: 0x%02x\t Device: 0x%02x\t Function: 0x%02x - %a device found\n", __FUNCTION__, PciHbConfig->Segment, 0, 0, 0, "CxlHostBridge"));
      Status = EFI_SUCCESS;
    } else {
      DEBUG ((DEBUG_ERROR, "%a: Failed to parse CXL host bridge - %r\n", __FUNCTION__, Status));
      Status = EFI_UNSUPPORTED;
    }

    goto Done;
  }

  // Locate the CXL parent
  Status = gBS->LocateDevicePath (
                  &gNVIDIACxlEntityProtocolGuid,
                  &DevicePath,
                  &CxlParentHandle
                  );
  if (EFI_ERROR (Status)) {
    // If it's not found, this must not be a CXL entity
    Status = EFI_UNSUPPORTED;
    goto Done;
  }

  // If we found ourself, we're done
  if (CxlParentHandle == Controller) {
    Status = EFI_SUCCESS;
    goto Done;
  }

  // Attempt to Open PCI I/O Protocol
  Status = gBS->OpenProtocol (
                  Controller,
                  &gEfiPciIoProtocolGuid,
                  (VOID **)&PciIo,
                  This->DriverBindingHandle,
                  Controller,
                  EFI_OPEN_PROTOCOL_GET_PROTOCOL
                  );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  //
  // Read Segment, Bus, Device and Function of the CXL entity
  //
  Status = PciIo->GetLocation (
                    PciIo,
                    &Segment,
                    &Bus,
                    &Device,
                    &Function
                    );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: GetLocation failed with error %r\n", __FUNCTION__, Status));
    goto Done;
  }

  // Look for any CXL DVSEC Capability
  ExtCapOffset = 0;
  Status       = CxlLibLocateCxlDvsec (PciIo, &ExtCapOffset, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_VERBOSE,
      "%a: Segment: 0x%02x\t Bus: 0x%02x\t Device: 0x%02x\t Function: 0x%02x - No CXL DVSEC found\n",
      __FUNCTION__,
      Segment,
      Bus,
      Device,
      Function
      ));
    Status = EFI_UNSUPPORTED;
    goto Done;
  }

  // Attempt to find a parser that knows how to parse this CXL entity
  Status = EFI_UNSUPPORTED;
  for (ParserIndex = 0; ParserIndex < mCxlTypeParserCount; ParserIndex++) {
    if (EFI_ERROR (mCxlTypeParsers[ParserIndex].Parser (Controller, CxlParentHandle, PciIo))) {
      continue;
    }

    DEBUG ((
      DEBUG_ERROR,
      "%a: Segment: 0x%02x\t Bus: 0x%02x\t Device: 0x%02x\t Function: 0x%02x - %a device found\n",
      __FUNCTION__,
      Segment,
      Bus,
      Device,
      Function,
      mCxlTypeParsers[ParserIndex].ParserName
      ));
    Status = EFI_SUCCESS;
    break;
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Segment: 0x%02x\t Bus: 0x%02x\t Device: 0x%02x\t Function: 0x%02x - No suitable CXL parser found, it will be ignored\n",
      __FUNCTION__,
      Segment,
      Bus,
      Device,
      Function
      ));
    goto Done;
  }

Done:
  //
  // Close protocols before returning
  //
  gBS->CloseProtocol (
         Controller,
         &gEfiDevicePathProtocolGuid,
         This->DriverBindingHandle,
         Controller
         );

  gBS->CloseProtocol (
         Controller,
         &gEfiPciIoProtocolGuid,
         This->DriverBindingHandle,
         Controller
         );

  return Status;
}

/**
  Starts a device controller or a bus controller.

  The Start() function is designed to be invoked from the EFI boot service ConnectController().
  As a result, much of the error checking on the parameters to Start() has been moved into this
  common boot service. It is legal to call Start() from other locations,
  but the following calling restrictions must be followed or the system behavior will not be deterministic.
  1. ControllerHandle must be a valid EFI_HANDLE.
  2. If RemainingDevicePath is not NULL, then it must be a pointer to a naturally aligned
     EFI_DEVICE_PATH_PROTOCOL.
  3. Prior to calling Start(), the Supported() function for the driver specified by This must
     have been called with the same calling parameters, and Supported() must have returned EFI_SUCCESS.

  @param[in]  This                 A pointer to the EFI_DRIVER_BINDING_PROTOCOL instance.
  @param[in]  ControllerHandle     The handle of the controller to start. This handle
                                   must support a protocol interface that supplies
                                   an I/O abstraction to the driver.
  @param[in]  RemainingDevicePath  A pointer to the remaining portion of a device path.  This
                                   parameter is ignored by device drivers, and is optional for bus
                                   drivers. For a bus driver, if this parameter is NULL, then handles
                                   for all the children of Controller are created by this driver.
                                   If this parameter is not NULL and the first Device Path Node is
                                   not the End of Device Path Node, then only the handle for the
                                   child device specified by the first Device Path Node of
                                   RemainingDevicePath is created by this driver.
                                   If the first Device Path Node of RemainingDevicePath is
                                   the End of Device Path Node, no child handle is created by this
                                   driver.

  @retval EFI_SUCCESS              The device was started.
  @retval EFI_DEVICE_ERROR         The device could not be started due to a device error.Currently not implemented.
  @retval EFI_OUT_OF_RESOURCES     The request could not be completed due to a lack of resources.
  @retval Others                   The driver failded to start the device.

**/
EFI_STATUS
EFIAPI
CxlDriverBindingStart (
  IN EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN EFI_HANDLE                   Controller,
  IN EFI_DEVICE_PATH_PROTOCOL     *RemainingDevicePath
  )
{
  return EFI_SUCCESS;
}

/**
  Stops a device controller or a bus controller.

  The Stop() function is designed to be invoked from the EFI boot service DisconnectController().
  As a result, much of the error checking on the parameters to Stop() has been moved
  into this common boot service. It is legal to call Stop() from other locations,
  but the following calling restrictions must be followed or the system behavior will not be deterministic.
  1. ControllerHandle must be a valid EFI_HANDLE that was used on a previous call to this
     same driver's Start() function.
  2. The first NumberOfChildren handles of ChildHandleBuffer must all be a valid
     EFI_HANDLE. In addition, all of these handles must have been created in this driver's
     Start() function, and the Start() function must have called OpenProtocol() on
     ControllerHandle with an Attribute of EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER.

  @param[in]  This              A pointer to the EFI_DRIVER_BINDING_PROTOCOL instance.
  @param[in]  ControllerHandle  A handle to the device being stopped. The handle must
                                support a bus specific I/O protocol for the driver
                                to use to stop the device.
  @param[in]  NumberOfChildren  The number of child device handles in ChildHandleBuffer.
  @param[in]  ChildHandleBuffer An array of child handles to be freed. May be NULL
                                if NumberOfChildren is 0.

  @retval EFI_SUCCESS           The device was stopped.
  @retval EFI_DEVICE_ERROR      The device could not be stopped due to a device error.

**/
EFI_STATUS
EFIAPI
CxlDriverBindingStop (
  IN  EFI_DRIVER_BINDING_PROTOCOL  *This,
  IN  EFI_HANDLE                   Controller,
  IN  UINTN                        NumberOfChildren,
  IN  EFI_HANDLE                   *ChildHandleBuffer
  )
{
  return EFI_SUCCESS;
}

EFI_DRIVER_BINDING_PROTOCOL  gCxlDriverBinding = {
  CxlDriverBindingSupported,
  CxlDriverBindingStart,
  CxlDriverBindingStop,
  0x1,
  NULL,
  NULL
};

/**
  The user Entry Point for module CxlDxe. The user code starts with this function.

  @param[in] ImageHandle    The firmware allocated handle for the EFI image.
  @param[in] SystemTable    A pointer to the EFI System Table.

  @retval EFI_SUCCESS       The entry point is executed successfully.
  @retval other             Some errors occur when executing this entry point.
**/
EFI_STATUS
EFIAPI
InitializeCxlDxe (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  if (PcdGetBool (PcdSkipCxl)) {
    DEBUG ((DEBUG_WARN, "%a: Skipping CXL Driver due to PcdSkipCxl being TRUE\n", __FUNCTION__));
    return EFI_SUCCESS;
  }

  // Register the callback to process the CXL entities once we're done with PCIE enumeration
  Status = gBS->CreateEvent (
                  EVT_NOTIFY_SIGNAL,
                  TPL_CALLBACK,
                  CxlEventHandler,
                  NULL,
                  &PcieEnumerationCompletedEvent
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to create PcieEnumerationCompletedEvent - %r\n", __FUNCTION__, Status));
    return Status;
  }

  Status = gBS->RegisterProtocolNotify (
                  &gNVIDIABdsDeviceConnectCompleteGuid,
                  PcieEnumerationCompletedEvent,
                  &mPciEnumerationCompleteRegistration
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to register PcieEnumerationCompletedEvent - %r\n", __FUNCTION__, Status));
    return Status;
  }

  Status = EfiLibInstallDriverBinding (
             ImageHandle,
             SystemTable,
             &gCxlDriverBinding,
             ImageHandle
             );
  DEBUG ((DEBUG_ERROR, "%a: CxlDxe installed - %r\n", __FUNCTION__, Status));
  return Status;
}

/**
  Function to register a parser for use by the CXL Driver.

  @param  [in]  Parser            The CXL parser library to register.
  @param  [in]  ParserSkipString  The DTB property to check to see if
                                  the parser should be skipped.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
**/
EFI_STATUS
EFIAPI
CxlDxeRegisterTypeParser (
  CXL_PARSER_INFO  *Parser,
  CHAR8            *ParserSkipString
  )
{
  EFI_STATUS       Status;
  INT32            NodeOffset;
  CXL_PARSER_INFO  *NewParserList;

  DEBUG ((DEBUG_VERBOSE, "%a: Called, mCxlTypeParserCount = %u\n", __FUNCTION__, mCxlTypeParserCount));

  if (Parser == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (ParserSkipString != NULL) {
    Status = DeviceTreeGetNodeByPath ("/firmware/uefi", &NodeOffset);
    if (Status == EFI_NOT_FOUND) {
      DEBUG ((DEBUG_WARN, "%a: Can't find /firmware/uefi to check for %a\n", __FUNCTION__, ParserSkipString));
    } else if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Got %r trying to check for %a\n", __FUNCTION__, Status, ParserSkipString));
      return Status;
    } else if (NodeOffset >= 0) {
      Status = DeviceTreeGetNodeProperty (NodeOffset, ParserSkipString, NULL, NULL);
      if (Status == EFI_SUCCESS) {
        DEBUG ((DEBUG_ERROR, "%a: Skipping %a due to seeing %a\n", __FUNCTION__, Parser->ParserName, ParserSkipString));
        return EFI_SUCCESS;
      }
    }
  }

  NewParserList = ReallocatePool ((mCxlTypeParserCount) * sizeof (CXL_PARSER_INFO), (mCxlTypeParserCount+1) * sizeof (CXL_PARSER_INFO), mCxlTypeParsers);
  if (NewParserList == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: No resources to add parser for %a to the parser list\n", __FUNCTION__, Parser->ParserName));
    return EFI_OUT_OF_RESOURCES;
  }

  mCxlTypeParsers = NewParserList;

  CopyMem (&mCxlTypeParsers[mCxlTypeParserCount], Parser, sizeof (CXL_PARSER_INFO));
  mCxlTypeParserCount++;

  return EFI_SUCCESS;
}
