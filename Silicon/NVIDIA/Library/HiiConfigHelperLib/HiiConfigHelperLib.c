/** @file
*  HII Config Helper Library Implementation
*
*  Provides common HII infrastructure helper functions to reduce code
*  duplication across HII-based configuration drivers.
*
*  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/HiiLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiHiiServicesLib.h>
#include <Library/HiiConfigHelperLib.h>
#include <Protocol/DevicePath.h>

/**
  Low-level BlockToConfig helper for multi-varstore drivers.

  This function wraps the standard BlockToConfig pattern, handling config
  header construction when needed.
**/
EFI_STATUS
EFIAPI
HiiConfigBlockToConfig (
  IN  EFI_GUID    *FormsetGuid,
  IN  CHAR16      *VarStoreName,
  IN  EFI_HANDLE  DriverHandle,
  IN  VOID        *ConfigData,
  IN  UINTN       ConfigDataSize,
  IN  EFI_STRING  Request,
  OUT EFI_STRING  *Progress,
  OUT EFI_STRING  *Results
  )
{
  EFI_STATUS  Status;
  EFI_STRING  ConfigRequest;
  EFI_STRING  ConfigRequestHdr;
  UINTN       Size;
  BOOLEAN     AllocatedRequest;

  if ((FormsetGuid == NULL) || (VarStoreName == NULL) ||
      (ConfigData == NULL) || (Progress == NULL) || (Results == NULL))
  {
    return EFI_INVALID_PARAMETER;
  }

  //
  // UefiHiiServicesLib's constructor only ASSERTs when it cannot locate the
  // routing protocol, so in a build with ASSERTs compiled out the driver still
  // loads with this global NULL. Refuse rather than fault on the first browser
  // request.
  //
  if (gHiiConfigRouting == NULL) {
    *Progress = Request;
    *Results  = NULL;
    return EFI_NOT_READY;
  }

  AllocatedRequest = FALSE;
  ConfigRequest    = Request;

  //
  // If Request is NULL or doesn't contain OFFSET, construct a full request
  //
  if ((Request == NULL) || (StrStr (Request, L"OFFSET") == NULL)) {
    ConfigRequestHdr = HiiConstructConfigHdr (
                         FormsetGuid,
                         VarStoreName,
                         DriverHandle
                         );
    if (ConfigRequestHdr == NULL) {
      *Progress = Request;
      *Results  = NULL;
      return EFI_OUT_OF_RESOURCES;
    }

    Size          = (StrLen (ConfigRequestHdr) + 32 + 1) * sizeof (CHAR16);
    ConfigRequest = AllocateZeroPool (Size);
    if (ConfigRequest == NULL) {
      FreePool (ConfigRequestHdr);
      *Progress = Request;
      *Results  = NULL;
      return EFI_OUT_OF_RESOURCES;
    }

    AllocatedRequest = TRUE;
    UnicodeSPrint (
      ConfigRequest,
      Size,
      L"%s&OFFSET=0&WIDTH=%016LX",
      ConfigRequestHdr,
      (UINT64)ConfigDataSize
      );
    FreePool (ConfigRequestHdr);
  }

  //
  // Convert config data block to config string
  //
  Status = gHiiConfigRouting->BlockToConfig (
                                gHiiConfigRouting,
                                ConfigRequest,
                                (UINT8 *)ConfigData,
                                ConfigDataSize,
                                Results,
                                Progress
                                );

  if (AllocatedRequest) {
    FreePool (ConfigRequest);
    //
    // Re-anchor Progress: it pointed into our now-freed buffer. Per UEFI
    // 2.10 s33.4.3, end of string on success, beginning (or NULL) on error.
    //
    if (!EFI_ERROR (Status) && (Request != NULL)) {
      *Progress = Request + StrLen (Request);
    } else {
      *Progress = Request;
    }
  }

  //
  // When AllocatedRequest is FALSE the caller's Request was passed through
  // directly; the routing protocol already set *Progress into it correctly
  // and must not be overwritten.
  //

  return Status;
}

/**
  Low-level ConfigToBlock helper for multi-varstore drivers.

  This function wraps the standard ConfigToBlock pattern.
**/
EFI_STATUS
EFIAPI
HiiConfigConfigToBlock (
  IN     EFI_GUID    *FormsetGuid,
  IN     CHAR16      *VarStoreName,
  IN     EFI_STRING  Configuration,
  IN OUT VOID        *ConfigData,
  IN OUT UINTN       *ConfigDataSize,
  OUT    EFI_STRING  *Progress
  )
{
  EFI_STATUS  Status;

  if ((FormsetGuid == NULL) || (VarStoreName == NULL) ||
      (Configuration == NULL) || (ConfigData == NULL) ||
      (ConfigDataSize == NULL) || (Progress == NULL))
  {
    return EFI_INVALID_PARAMETER;
  }

  if (gHiiConfigRouting == NULL) {
    *Progress = Configuration;
    return EFI_NOT_READY;
  }

  //
  // Convert configuration string to config data block
  //
  Status = gHiiConfigRouting->ConfigToBlock (
                                gHiiConfigRouting,
                                Configuration,
                                (UINT8 *)ConfigData,
                                ConfigDataSize,
                                Progress
                                );

  return Status;
}

/**
  Check if a configuration request matches a specific varstore.
**/
BOOLEAN
EFIAPI
HiiConfigIsOurVarStore (
  IN  EFI_GUID    *FormsetGuid,
  IN  CHAR16      *VarStoreName,
  IN  EFI_STRING  Request
  )
{
  if ((FormsetGuid == NULL) || (VarStoreName == NULL) || (Request == NULL)) {
    return FALSE;
  }

  return HiiIsConfigHdrMatch (Request, FormsetGuid, VarStoreName);
}

/**
  High-level ExtractConfig helper for single-varstore drivers.
**/
EFI_STATUS
EFIAPI
HiiConfigExtractConfig (
  IN  HII_CONFIG_CONTEXT  *Context,
  IN  CONST EFI_STRING    Request,
  OUT EFI_STRING          *Progress,
  OUT EFI_STRING          *Results
  )
{
  EFI_STATUS  Status;

  if ((Progress == NULL) || (Results == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *Progress = Request;

  if (Context == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  //
  // Validate request matches our varstore (if request is provided)
  //
  if (Request != NULL) {
    if (!HiiConfigIsOurVarStore (Context->FormsetGuid, Context->VarStoreName, Request)) {
      return EFI_NOT_FOUND;
    }
  }

  //
  // Use low-level helper for the actual conversion
  //
  Status = HiiConfigBlockToConfig (
             Context->FormsetGuid,
             Context->VarStoreName,
             Context->DriverHandle,
             Context->ConfigData,
             Context->ConfigDataSize,
             Request,
             Progress,
             Results
             );

  return Status;
}

/**
  High-level RouteConfig helper for single-varstore drivers.
**/
EFI_STATUS
EFIAPI
HiiConfigRouteConfig (
  IN  HII_CONFIG_CONTEXT  *Context,
  IN  CONST EFI_STRING    Configuration,
  OUT EFI_STRING          *Progress
  )
{
  EFI_STATUS  Status;
  UINTN       BufferSize;

  if (Progress == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  //
  // Write Progress before rejecting anything else. UEFI 2.10 s33.4.3 requires
  // it to report where parsing stopped, and with no configuration string to
  // point into that is NULL -- the caller must not be left reading the value
  // it passed in.
  //
  *Progress = Configuration;

  if ((Configuration == NULL) || (Context == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  //
  // Validate configuration matches our varstore
  //
  if (!HiiConfigIsOurVarStore (Context->FormsetGuid, Context->VarStoreName, Configuration)) {
    return EFI_NOT_FOUND;
  }

  BufferSize = Context->ConfigDataSize;
  Status     = HiiConfigConfigToBlock (
                 Context->FormsetGuid,
                 Context->VarStoreName,
                 Configuration,
                 Context->ConfigData,
                 &BufferSize,
                 Progress
                 );

  if (EFI_ERROR (Status)) {
    return Status;
  }

  *Progress = Configuration + StrLen (Configuration);
  return EFI_SUCCESS;
}

/**
  Remove HII packages and uninstall ConfigAccess protocols for HII drivers.
**/
VOID
EFIAPI
HiiConfigCleanupHiiInstall (
  IN OUT EFI_HII_HANDLE                  *HiiHandle,
  IN OUT EFI_HANDLE                      *DriverHandle,
  IN     VOID                            *DevicePath,
  IN     EFI_HII_CONFIG_ACCESS_PROTOCOL  *ConfigAccess
  )
{
  EFI_STATUS  Status;

  Status = EFI_SUCCESS;

  //
  // A caller that names protocols to uninstall but gives no handle to
  // uninstall them from has lost track of its own installation. Removing the
  // HII packages anyway would produce precisely the state this function
  // exists to prevent -- a reachable ConfigAccess with nothing behind it --
  // so refuse both steps and leave everything as it was.
  //
  if (((DevicePath != NULL) || (ConfigAccess != NULL)) &&
      ((DriverHandle == NULL) || (*DriverHandle == NULL)))
  {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Protocols named with no driver handle; HII packages left in place.\n",
      __FUNCTION__
      ));
    return;
  }

  //
  // Uninstall the protocols before removing the HII packages. The browser
  // reaches this driver through ConfigAccess, so tearing the packages down
  // first would leave a reachable ConfigAccess with no backing packages if
  // the uninstall then failed, and the caller could not recover because the
  // HII handle would already be gone.
  //
  if ((DriverHandle != NULL) && (*DriverHandle != NULL) &&
      ((DevicePath != NULL) || (ConfigAccess != NULL)))
  {
    if ((DevicePath != NULL) && (ConfigAccess != NULL)) {
      Status = gBS->UninstallMultipleProtocolInterfaces (
                      *DriverHandle,
                      &gEfiDevicePathProtocolGuid,
                      DevicePath,
                      &gEfiHiiConfigAccessProtocolGuid,
                      ConfigAccess,
                      NULL
                      );
    } else if (DevicePath != NULL) {
      Status = gBS->UninstallMultipleProtocolInterfaces (
                      *DriverHandle,
                      &gEfiDevicePathProtocolGuid,
                      DevicePath,
                      NULL
                      );
    } else if (ConfigAccess != NULL) {
      Status = gBS->UninstallMultipleProtocolInterfaces (
                      *DriverHandle,
                      &gEfiHiiConfigAccessProtocolGuid,
                      ConfigAccess,
                      NULL
                      );
    }

    if (EFI_ERROR (Status)) {
      //
      // Leave both handles intact so the caller can tell the driver is still
      // published and the HII packages are still backing it.
      //
      DEBUG ((
        DEBUG_ERROR,
        "%a: Failed to uninstall HII protocols: %r. Handles retained.\n",
        __FUNCTION__,
        Status
        ));
      return;
    }

    *DriverHandle = NULL;
  }

  if ((HiiHandle != NULL) && (*HiiHandle != NULL)) {
    HiiRemovePackages (*HiiHandle);
    *HiiHandle = NULL;
  }
}
