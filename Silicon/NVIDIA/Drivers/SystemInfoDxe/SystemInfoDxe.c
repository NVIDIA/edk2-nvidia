/** @file
  System Info DXE Driver

  This driver prints system configuration information at the EndOfDxe event.
  It is controlled by PCDs that are set based on KConfig options.

  Currently supports:
  - Clock frequencies (via ClockInfoLib)

  Future support planned for:
  - Memory configuration
  - PCIe topology
  - CPU configuration

  SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/PcdLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/ClockInfoLib.h>

#include <Pi/PiDxeCis.h>

//
// Event handle for EndOfDxe callback
//
STATIC EFI_EVENT  mEndOfDxeEvent = NULL;

/**
  EndOfDxe event callback function.

  This function is called at the end of DXE phase, before BDS.
  It prints system configuration information based on PCD settings.

  @param[in] Event    The event that triggered this callback.
  @param[in] Context  Context pointer (unused).

**/
STATIC
VOID
EFIAPI
SystemInfoEndOfDxeCallback (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  DEBUG ((DEBUG_ERROR, "\n"));
  DEBUG ((DEBUG_ERROR, "SystemInfo: ===== System Configuration at EndOfDxe =====\n"));

  //
  // Print clock information if enabled
  //
  if (PcdGetBool (PcdSystemInfoPrintClocks)) {
    ClockInfoPrintAll ();
  }

  //
  // Future: Print memory information if enabled
  //
  // if (PcdGetBool (PcdSystemInfoPrintMemory)) {
  //   MemInfoPrintAll ();
  // }

  //
  // Future: Print PCIe information if enabled
  //
  // if (PcdGetBool (PcdSystemInfoPrintPcie)) {
  //   PcieInfoPrintAll ();
  // }

  DEBUG ((DEBUG_ERROR, "SystemInfo: ===== End System Configuration =====\n"));
  DEBUG ((DEBUG_ERROR, "\n"));

  //
  // Close the event so we only print once
  //
  gBS->CloseEvent (Event);
  mEndOfDxeEvent = NULL;
}

/**
  Entry point for the System Info DXE driver.

  This function registers an EndOfDxe event callback to print
  system configuration information before BDS phase.

  @param[in] ImageHandle  The firmware allocated handle for the EFI image.
  @param[in] SystemTable  A pointer to the EFI System Table.

  @retval EFI_SUCCESS     The driver was initialized successfully.
  @retval Other           An error occurred during initialization.

**/
EFI_STATUS
EFIAPI
SystemInfoDxeInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS           Status;
  BOOLEAN              MasterEnabled;
  BOOLEAN              ClocksEnabled;
  TEGRA_PLATFORM_TYPE  PlatformType;

  //
  // Only run on silicon platforms
  //
  PlatformType = TegraGetPlatform ();
  if (PlatformType != TEGRA_PLATFORM_SILICON) {
    DEBUG ((DEBUG_ERROR, "SystemInfoDxe: Not running on silicon (platform=%d), skipping\n", PlatformType));
    return EFI_SUCCESS;
  }

  MasterEnabled = PcdGetBool (PcdSystemInfoAtEndOfDxe);
  ClocksEnabled = PcdGetBool (PcdSystemInfoPrintClocks);

  //
  // Check if the master switch is enabled
  //
  if (!MasterEnabled) {
    return EFI_SUCCESS;
  }

  //
  // Check if any info dump is enabled
  //
  if (!ClocksEnabled) {
    // Add more checks here as more info types are added
    // && !PcdGetBool (PcdSystemInfoPrintMemory)
    // && !PcdGetBool (PcdSystemInfoPrintPcie)
    return EFI_SUCCESS;
  }

  //
  // Register EndOfDxe event callback
  //
  Status = gBS->CreateEventEx (
                  EVT_NOTIFY_SIGNAL,
                  TPL_CALLBACK,
                  SystemInfoEndOfDxeCallback,
                  NULL,
                  &gEfiEndOfDxeEventGroupGuid,
                  &mEndOfDxeEvent
                  );

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "SystemInfoDxe: Failed to register EndOfDxe callback: %r\n", Status));
    return Status;
  }

  return EFI_SUCCESS;
}
