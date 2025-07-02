/** @file

  CDAT Library header

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __CDAT_LIB_H__
#define __CDAT_LIB_H__

#include <Uefi.h>

#include <Library/Cdat_1_04.h>

/**
  Check the Cdat structure for the given value.

  The checker may need to cast the header to the desired type to do the check.

  @param[in] CdatStructure      Pointer to the Cdta structure.
  @param[in] ConditionValue     The value to pass to check for.

  @retval TRUE      The condition was met.
  @retval FALSE     The condition was not met.

**/
typedef BOOLEAN (*CDAT_LIB_LOCATE_CHECKER) (
  IN CDAT_STRUCTURE_HEADER  *CdatStructure,
  IN UINT32                 CheckValue
  );

/**
  Get the pointer to the next CDAT structure matching the condition.

  When searching for multiple instances of structures, pass in the NextStructure
  pointer from the previous call as the starting pointer to continue the search.

  Pass in a pointer to NULL to start the search at the beginning.

  @param[in] Cdat               Cdat pointer.
  @param[in] ConditionFunction  The Condition matching function to call.
  @param[in] ConditionValue     The value to pass to the ConditionFunction.
  @param[inout] Pointer         Starting pointer on entry, found pointer on success.
  @param[out] NextStructure     Pointer to the next CDAT structure of any type.

  @retval EFI_SUCCESS      Successfully located a structure matching the condition.
  @retval EFI_INVALID_PARAMETER Cdat, Pointer, or Condition is NULL.
  @retval EFI_NOT_FOUND    Structure not found.
  @retval EFI_UNSUPPORTED  Structure version is too low.
  @retval Others           Other error.

**/
EFI_STATUS
EFIAPI
CdatLibLocateCdat (
  IN CDAT_HEADER                *Cdat,
  IN CDAT_LIB_LOCATE_CHECKER    ConditionFunction,
  IN UINT32                     ConditionValue,
  IN OUT CDAT_STRUCTURE_HEADER  **Pointer,
  OUT CDAT_STRUCTURE_HEADER     **NextStructure OPTIONAL
  );

/**
  Get the pointer to the next CDAT structure matching the CDAT Type.

  When searching for multiple instances of structures, pass in the NextStructure
  pointer from the previous call as the starting pointer to continue the search.

  Pass in a pointer to NULL to start the search at the beginning.

  @param[in] Cdat             Cdat pointer.
  @param[in] CdatType         The CDAT Type to locate.
  @param[inout] Pointer       Starting pointer on entry, found pointer on success.
  @param[out] NextStructure   Pointer to the next CDAT structure of any type.

  @retval EFI_SUCCESS      Successfully located a structure with the CDAT Type.
  @retval EFI_INVALID_PARAMETER Cdat is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND    Structure not found.
  @retval EFI_UNSUPPORTED  Structure version is too low.
  @retval Others           Other error.

**/
EFI_STATUS
EFIAPI
CdatLibLocateCdatType (
  IN CDAT_HEADER                *Cdat,
  IN UINT32                     CdatType,
  IN OUT CDAT_STRUCTURE_HEADER  **Pointer,
  OUT CDAT_STRUCTURE_HEADER     **NextStructure OPTIONAL
  );

/**
  Locate the structure for the CDAT Handle.

  @param[in] Cdat             Cdat pointer.
  @param[in] CdatHandle       The CDAT Handle to locate.
  @param[out] Pointer         Found pointer on success.

  @retval EFI_SUCCESS      Successfully located a structure with the CDAT Type.
  @retval EFI_INVALID_PARAMETER Cdat is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND    Structure not found.
  @retval EFI_UNSUPPORTED  Structure version is too low.
  @retval Others           Other error.

**/
EFI_STATUS
EFIAPI
CdatLibLocateCdatHandle (
  IN CDAT_HEADER             *Cdat,
  IN UINT32                  CdatHandle,
  OUT CDAT_STRUCTURE_HEADER  **Pointer
  );

/**
  Get the pointer to the next CDAT DSMAS structure matching the NonVolatatile setting.

  When searching for multiple instances of structures, pass in the NextStructure
  pointer from the previous call as the starting pointer to continue the search.

  Pass in a pointer to NULL to start the search at the beginning.

  @param[in] Cdat             Cdat pointer.
  @param[in] NonVolatile      The NonVolatile setting to locate.
  @param[inout] Pointer       Starting pointer on entry, found pointer on success.
  @param[out] NextStructure   Pointer to the next CDAT structure of any type.

  @retval EFI_SUCCESS      Successfully located a DSMAS structure with the NonVolatile setting.
  @retval EFI_INVALID_PARAMETER Cdat is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND    Structure not found.
  @retval EFI_UNSUPPORTED  Structure version is too low.
  @retval Others           Other error.

**/
EFI_STATUS
EFIAPI
CdatLibLocateCdatNonVolatile (
  IN CDAT_HEADER                *Cdat,
  IN BOOLEAN                    NonVolatile,
  IN OUT CDAT_STRUCTURE_HEADER  **Pointer,
  OUT CDAT_STRUCTURE_HEADER     **NextStructure OPTIONAL
  );

/**
  Get the pointer to the next CDAT DSEMTS structure matching the DsmasHandle.

  When searching for multiple instances of structures, pass in the NextStructure
  pointer from the previous call as the starting pointer to continue the search.

  Pass in a pointer to NULL to start the search at the beginning.

  @param[in] Cdat             Cdat pointer.
  @param[in] DsmasHandle      The DsmasHandle to locate.
  @param[inout] Pointer       Starting pointer on entry, found pointer on success.
  @param[out] NextStructure   Pointer to the next CDAT structure of any type.

  @retval EFI_SUCCESS      Successfully located a DSEMTS structure with the DsmasHandle.
  @retval EFI_INVALID_PARAMETER Cdat is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND    Structure not found.
  @retval EFI_UNSUPPORTED  Structure version is too low.
  @retval Others           Other error.

**/
EFI_STATUS
EFIAPI
CdatLibLocateDsemtsHandle (
  IN CDAT_HEADER                *Cdat,
  IN UINT8                      DsmasHandle,
  IN OUT CDAT_STRUCTURE_HEADER  **Pointer,
  OUT CDAT_STRUCTURE_HEADER     **NextStructure OPTIONAL
  );

/**
  Locate the DSEMTS structure for the DSMAS Handle.

  When searching for multiple instances of structures, pass in the NextStructure
  pointer from the previous call as the starting pointer to continue the search.

  Pass in a pointer to NULL to start the search at the beginning.

  @param[in] Cdat             Cdat pointer.
  @param[in] DsmasHandle      The DSMAS Handle to locate DSEMTS for.
  @param[inout] Pointer       Starting pointer on entry, found pointer on success.
  @param[out] NextStructure   Pointer to the next CDAT structure of any type.

  @retval EFI_SUCCESS      Successfully located a DSEMTS structure with the DSMAS Handle.
  @retval EFI_INVALID_PARAMETER Cdat is NULL or Pointer is NULL.
  @retval EFI_NOT_FOUND    Structure not found.
  @retval EFI_UNSUPPORTED  Structure version is too low.
  @retval Others           Other error.

**/
EFI_STATUS
EFIAPI
CdatLibLocateDsemtsHandle (
  IN CDAT_HEADER                *Cdat,
  IN UINT8                      DsmasHandle,
  IN OUT CDAT_STRUCTURE_HEADER  **Pointer,
  OUT CDAT_STRUCTURE_HEADER     **NextStructure OPTIONAL
  );

/**
  Locate the DSLBIS structure for the DSMAS Handle.

  When searching for multiple instances of structures, pass in the NextStructure
  pointer from the previous call as the starting pointer to continue the search.

  Pass in a pointer to NULL to start the search at the beginning.

  @param[in] Cdat             Cdat pointer.
  @param[in] DsmasHandle      The DSMAS Handle to locate DSLBIS for.
  @param[inout] Pointer       Starting pointer on entry, found pointer on success.
  @param[out] NextStructure   Pointer to the next CDAT structure of any type.

  @retval EFI_SUCCESS      Successfully located a DSLBIS structure with the DSMAS Handle.
  @retval EFI_INVALID_PARAMETER Cdat is NULL or Pointer is NULL.
  @retval EFI_NOT_FOUND    Structure not found.
  @retval EFI_UNSUPPORTED  Structure version is too low.
  @retval Others           Other error.

**/
EFI_STATUS
EFIAPI
CdatLibLocateDslbisHandle (
  IN CDAT_HEADER                *Cdat,
  IN UINT8                      DsmasHandle,
  IN OUT CDAT_STRUCTURE_HEADER  **Pointer,
  OUT CDAT_STRUCTURE_HEADER     **NextStructure OPTIONAL
  );

/**
  Locate the SSLBIS structure for the specified port.

  When searching for multiple instances of structures, pass in the NextStructure
  pointer from the previous call as the starting pointer to continue the search.

  Pass in a pointer to NULL to start the search at the beginning.

  @param[in] Cdat             Cdat pointer.
  @param[in] PortId           The Port ID to locate SSLBIS for (0x100 for Upstream, 0xFFFF for any port, or specific port number).
  @param[inout] Pointer       Starting pointer on entry, found pointer on success.
  @param[out] NextStructure   Pointer to the next CDAT structure of any type.

  @retval EFI_SUCCESS      Successfully located a SSLBIS structure with the Port ID.
  @retval EFI_INVALID_PARAMETER Cdat is NULL or Pointer is NULL.
  @retval EFI_NOT_FOUND    Structure not found.
  @retval EFI_UNSUPPORTED  Structure version is too low.
  @retval Others           Other error.

**/
EFI_STATUS
EFIAPI
CdatLibLocateSslbisPort (
  IN CDAT_HEADER                *Cdat,
  IN UINT16                     PortId,
  IN OUT CDAT_STRUCTURE_HEADER  **Pointer,
  OUT CDAT_STRUCTURE_HEADER     **NextStructure OPTIONAL
  );

/**
  Get the memory requested by the CDAT.

  @param[in] Cdat             Cdat pointer.
  @param[out] VolatileSize    Pointer to the requested volatile size.
  @param[out] NonVolatileSize Pointer to the requested non-volatile size.

  @retval EFI_SUCCESS            Successfully populated the sizes.
  @retval EFI_INVALID_PARAMETER  Cdat is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CdatLibGetMemoryRequests (
  IN CDAT_HEADER  *Cdat,
  OUT UINTN       *VolatileSize OPTIONAL,
  OUT UINTN       *NonVolatileSize OPTIONAL
  );

/**
  Dump the CDAT to the debug log.

  @param[in] Cdat             Cdat pointer.
  @param[in] DebugLevel       Debug level.

**/
VOID
EFIAPI
CdatLibDumpCdat (
  IN CDAT_HEADER  *Cdat,
  IN UINT32       DebugLevel
  );

#endif // __CDAT_LIB_H__
