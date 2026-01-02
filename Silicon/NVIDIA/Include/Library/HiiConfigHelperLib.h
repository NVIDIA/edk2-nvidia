/** @file
*  HII Config Helper Library
*
*  This library provides common HII infrastructure helper functions to reduce
*  code duplication across HII-based configuration drivers. It provides both
*  high-level helpers for single-varstore drivers and low-level helpers for
*  multi-varstore drivers.
*
*  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#ifndef __HII_CONFIG_HELPER_LIB_H__
#define __HII_CONFIG_HELPER_LIB_H__

#include <Uefi.h>
#include <Protocol/HiiConfigAccess.h>

/**
  Context structure for single-varstore HII drivers.

  This structure holds all the information needed to handle ExtractConfig
  and RouteConfig operations for a driver with a single varstore.
**/
typedef struct {
  EFI_GUID      *FormsetGuid;    ///< Pointer to the formset GUID
  CHAR16        *VarStoreName;   ///< Varstore name (e.g., L"CpuConfigT410")
  EFI_HANDLE    DriverHandle;    ///< Driver handle for HII
  VOID          *ConfigData;     ///< Pointer to the config data structure
  UINTN         ConfigDataSize;  ///< Size of the config data structure
} HII_CONFIG_CONTEXT;

/**
  High-level ExtractConfig helper for single-varstore drivers.

  This function implements the standard ExtractConfig pattern used by
  single-varstore HII drivers. It handles request validation, config header
  construction, and BlockToConfig conversion.

  @param[in]  Context     Pointer to the HII config context
  @param[in]  Request     Configuration request string (may be NULL)
  @param[out] Progress    Pointer to progress string
  @param[out] Results     Pointer to results string

  @retval EFI_SUCCESS           Configuration extracted successfully
  @retval EFI_INVALID_PARAMETER Progress or Results is NULL
  @retval EFI_NOT_FOUND         Request doesn't match our varstore
  @retval EFI_OUT_OF_RESOURCES  Memory allocation failed
  @retval Other                 Error from BlockToConfig
**/
EFI_STATUS
EFIAPI
HiiConfigExtractConfig (
  IN  HII_CONFIG_CONTEXT  *Context,
  IN  CONST EFI_STRING    Request,
  OUT EFI_STRING          *Progress,
  OUT EFI_STRING          *Results
  );

/**
  High-level RouteConfig helper for single-varstore drivers.

  This function implements the standard RouteConfig pattern used by
  single-varstore HII drivers. It handles configuration validation
  and ConfigToBlock conversion. The caller is responsible for committing
  the updated config data to persistent storage.

  @param[in]  Context        Pointer to the HII config context
  @param[in]  Configuration  Configuration string to apply
  @param[out] Progress       Pointer to progress string

  @retval EFI_SUCCESS           Configuration routed successfully
  @retval EFI_INVALID_PARAMETER Configuration or Progress is NULL
  @retval EFI_NOT_FOUND         Configuration doesn't match our varstore
  @retval Other                 Error from ConfigToBlock
**/
EFI_STATUS
EFIAPI
HiiConfigRouteConfig (
  IN  HII_CONFIG_CONTEXT  *Context,
  IN  CONST EFI_STRING    Configuration,
  OUT EFI_STRING          *Progress
  );

/**
  Remove HII packages and uninstall the device path/config access protocols
  installed by a HII configuration driver.

  This helper centralizes the standard cleanup path used when initialization
  fails after HII packages or ConfigAccess protocols have been installed.

  The protocols are uninstalled first and the HII packages are removed only
  once that succeeds -- the browser reaches the driver through ConfigAccess, so
  the reverse order could leave a reachable ConfigAccess with no backing
  packages.

  A handle is only set to NULL once the cleanup it refers to has actually been
  performed. On uninstall failure neither step runs and both handles are left
  intact. If neither DevicePath nor ConfigAccess is supplied there is nothing
  to uninstall, so DriverHandle is left untouched and the caller keeps its
  reference.

  @param[in,out] HiiHandle     Pointer to the HII package handle.
  @param[in,out] DriverHandle  Pointer to the driver handle.
  @param[in]     DevicePath    Device path interface installed on DriverHandle.
  @param[in]     ConfigAccess  Config access protocol installed on DriverHandle.
**/
VOID
EFIAPI
HiiConfigCleanupHiiInstall (
  IN OUT EFI_HII_HANDLE                  *HiiHandle,
  IN OUT EFI_HANDLE                      *DriverHandle,
  IN     VOID                            *DevicePath,
  IN     EFI_HII_CONFIG_ACCESS_PROTOCOL  *ConfigAccess
  );

/**
  Low-level BlockToConfig helper for multi-varstore drivers.

  This function wraps the standard BlockToConfig pattern, handling config
  header construction when needed. Use this for drivers with multiple
  varstores where each varstore needs separate handling.

  @param[in]  FormsetGuid     Pointer to the formset GUID
  @param[in]  VarStoreName    Varstore name
  @param[in]  DriverHandle    Driver handle for HII
  @param[in]  ConfigData      Pointer to the config data
  @param[in]  ConfigDataSize  Size of the config data
  @param[in]  Request         Configuration request string
  @param[out] Progress        Pointer to progress string
  @param[out] Results         Pointer to results string

  @retval EFI_SUCCESS           Conversion successful
  @retval EFI_INVALID_PARAMETER Invalid parameters
  @retval EFI_OUT_OF_RESOURCES  Memory allocation failed
  @retval Other                 Error from BlockToConfig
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
  );

/**
  Low-level ConfigToBlock helper for multi-varstore drivers.

  This function wraps the standard ConfigToBlock pattern. Use this for
  drivers with multiple varstores where each varstore needs separate handling.

  @param[in]     FormsetGuid      Pointer to the formset GUID
  @param[in]     VarStoreName     Varstore name
  @param[in]     Configuration    Configuration string
  @param[in,out] ConfigData       Pointer to the config data (updated on success)
  @param[in,out] ConfigDataSize   Size of the config data
  @param[out]    Progress         Pointer to progress string

  @retval EFI_SUCCESS           Conversion successful
  @retval EFI_INVALID_PARAMETER Invalid parameters
  @retval Other                 Error from ConfigToBlock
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
  );

/**
  Check if a configuration request matches a specific varstore.

  This is a convenience wrapper around HiiIsConfigHdrMatch for checking
  if a request string matches a particular formset GUID and varstore name.

  @param[in]  FormsetGuid   Pointer to the formset GUID
  @param[in]  VarStoreName  Varstore name to check
  @param[in]  Request       Configuration request string

  @retval TRUE   Request matches the specified varstore
  @retval FALSE  Request doesn't match or is NULL
**/
BOOLEAN
EFIAPI
HiiConfigIsOurVarStore (
  IN  EFI_GUID    *FormsetGuid,
  IN  CHAR16      *VarStoreName,
  IN  EFI_STRING  Request
  );

#endif // __HII_CONFIG_HELPER_LIB_H__
