/** @file

  Common routines for working with Cdat

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Library/CdatLib.h>
#include <Library/Cdat_1_04.h>
#include <Library/DebugLib.h>

/**
  Determine whether the CDAT structure matches the given type.

  @param[in] Cdat               Cdat pointer.
  @param[in] CdatType           The CDAT structure type to check for.

  @retval TRUE              Cdat matches CdatType.
  @retval FALSE             Cdat does not match CdatType.
**/
STATIC
BOOLEAN
CdatLibLocateByType (
  IN CDAT_STRUCTURE_HEADER  *CdatStructure,
  IN UINT32                 CdatType
  )
{
  return CdatStructure->Type == CdatType;
}

/**
  Determine whether the CDAT structure matches the given DSMAS or DSIS handle.

  @param[in] Cdat               Cdat pointer.
  @param[in] CdatHandle         The CDAT handle to check for.

  @retval TRUE              Cdat matches the given handle.
  @retval FALSE             Cdat does not match the given handle.
**/
STATIC
BOOLEAN
CdatLibLocateByHandle (
  IN CDAT_STRUCTURE_HEADER  *CdatStructure,
  IN UINT32                 CdatHandle
  )
{
  if (CdatStructure->Type == CDAT_STRUCTURE_TYPE_DSMAS) {
    return ((DSMAS_STRUCTURE *)CdatStructure)->DsmadHandle == CdatHandle;
  } else if (CdatStructure->Type == CDAT_STRUCTURE_TYPE_DSIS) {
    return ((DSIS_STRUCTURE *)CdatStructure)->Handle == CdatHandle;
  } else {
    return FALSE;
  }
}

/**
  Determine whether the CDAT structure is DSMAS type and matches the NonVolatile setting.

  @param[in] Cdat               Cdat pointer.
  @param[in] NonVolatile        The NonVolatile setting to check for.

  @retval TRUE              Cdat is DSMAS with the given NonVolatile setting.
  @retval FALSE             Cdat is not DSMAS or does not match the given NonVolatile setting.
**/
STATIC
BOOLEAN
CdatLibLocateByNonVolatile (
  IN CDAT_STRUCTURE_HEADER  *CdatStructure,
  IN UINT32                 NonVolatile
  )
{
  if (CdatStructure->Type == CDAT_STRUCTURE_TYPE_DSMAS) {
    return ((DSMAS_STRUCTURE *)CdatStructure)->Flags.Bits.NonVolatile == (NonVolatile ? 1 : 0);
  } else {
    return FALSE;
  }
}

/**
  Determine whether the CDAT structure is DSEMTS type and matches the DsmasHandle.

  @param[in] Cdat               Cdat pointer.
  @param[in] DsmasHandle        The DsmasHandle to check for.

  @retval TRUE              Cdat is DSEMTS with the given DsmasHandle.
  @retval FALSE             Cdat is not DSEMTS or does not match the given DsmasHandle.
**/
STATIC
BOOLEAN
CdatLibLocateDsemtsByDsmasHandle (
  IN CDAT_STRUCTURE_HEADER  *CdatStructure,
  IN UINT32                 DsmasHandle
  )
{
  if (CdatStructure->Type == CDAT_STRUCTURE_TYPE_DSEMTS) {
    return ((DSEMTS_STRUCTURE *)CdatStructure)->DsmasHandle == DsmasHandle;
  } else {
    return FALSE;
  }
}

/**
  Determine whether the CDAT structure is DSLBIS type and matches the DsmasHandle.

  @param[in] Cdat               Cdat pointer.
  @param[in] DsmasHandle        The DsmasHandle to check for.

  @retval TRUE              Cdat is DSLBIS with the given DsmasHandle.
  @retval FALSE             Cdat is not DSLBIS or does not match the given DsmasHandle.
**/
STATIC
BOOLEAN
CdatLibLocateDslbisByDsmasHandle (
  IN CDAT_STRUCTURE_HEADER  *CdatStructure,
  IN UINT32                 DsmasHandle
  )
{
  if (CdatStructure->Type == CDAT_STRUCTURE_TYPE_DSLBIS) {
    return ((DSLBIS_STRUCTURE *)CdatStructure)->Handle == DsmasHandle;
  } else {
    return FALSE;
  }
}

/**
  Determine whether the CDAT structure is SSLBIS type and matches the PortId.

  @param[in] Cdat               Cdat pointer.
  @param[in] PortId             The PortId to check for.

  @retval TRUE              Cdat is SSLBIS with the given PortId.
  @retval FALSE             Cdat is not SSLBIS or does not match the given PortId.
**/
STATIC
BOOLEAN
CdatLibLocateSslbisByPortId (
  IN CDAT_STRUCTURE_HEADER  *CdatStructure,
  IN UINT32                 PortId
  )
{
  if (CdatStructure->Type == CDAT_STRUCTURE_TYPE_SSLBIS) {
    SSLBIS_STRUCTURE  *Sslbis = (SSLBIS_STRUCTURE *)CdatStructure;
    // Check if any entry matches the PortId
    UINT32  EntryCount = (Sslbis->Header.Length - sizeof (SSLBIS_STRUCTURE)) / sizeof (SSLB_ENTRY);
    for (UINT32 i = 0; i < EntryCount; i++) {
      if ((Sslbis->Entry[i].PortXId == (UINT16)PortId) ||
          (Sslbis->Entry[i].PortYId == (UINT16)PortId) ||
          (Sslbis->Entry[i].PortXId == SSLB_ENTRY_PORT_ANY) ||
          (Sslbis->Entry[i].PortYId == SSLB_ENTRY_PORT_ANY) ||
          (PortId == SSLB_ENTRY_PORT_ANY))
      {
        return TRUE;
      }
    }
  }

  return FALSE;
}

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
  )
{
  CDAT_STRUCTURE_HEADER  *StructureHeader;
  CDAT_STRUCTURE_HEADER  *NextHeader;

  if ((Cdat == NULL) || (Pointer == NULL) || (ConditionFunction == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (Cdat->Revision < CDAT_HEADER_REVISION_MINIMUM) {
    DEBUG ((DEBUG_ERROR, "%a: CXL CDAT version %u not supported, minimum supported version is %u\r\n", __FUNCTION__, Cdat->Revision, CDAT_HEADER_REVISION_MINIMUM));
    return EFI_UNSUPPORTED;
  }

  // Start with the first structure if Pointer is NULL
  if (*Pointer == NULL) {
    StructureHeader = (CDAT_STRUCTURE_HEADER *)((UINT8 *)Cdat + sizeof (CDAT_HEADER));
  } else if ((VOID *)*Pointer >= (VOID *)Cdat) {
    StructureHeader = *Pointer;
  } else {
    DEBUG ((DEBUG_ERROR, "%a: Invalid pointer 0x%p, Cdat 0x%p\n", __FUNCTION__, *Pointer, Cdat));
    return EFI_INVALID_PARAMETER;
  }

  // Search until we reach the end of CDAT or find the next match
  while ((VOID *)StructureHeader < (VOID *)((UINT8 *)Cdat + Cdat->Length)) {
    NextHeader = (CDAT_STRUCTURE_HEADER *)((UINT8 *)StructureHeader + StructureHeader->Length);
    ASSERT (StructureHeader != NextHeader);
    DEBUG ((DEBUG_VERBOSE, "%a: StructureHeader 0x%p, Cdat 0x%p, Cdat->Length 0x%lx, NextHeader 0x%p\n", __FUNCTION__, StructureHeader, Cdat, Cdat->Length, NextHeader));
    if (ConditionFunction (StructureHeader, ConditionValue)) {
      *Pointer = StructureHeader;
      if (NextStructure != NULL) {
        *NextStructure = NextHeader;
      }

      return EFI_SUCCESS;
    }

    StructureHeader = NextHeader;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: Reached the end of Cdat without finding a match\n", __FUNCTION__));
  return EFI_NOT_FOUND;
}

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
  )
{
  return CdatLibLocateCdat (Cdat, CdatLibLocateByType, CdatType, Pointer, NextStructure);
}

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
  )
{
  return CdatLibLocateCdat (Cdat, CdatLibLocateByHandle, CdatHandle, Pointer, NULL);
}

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
  )
{
  return CdatLibLocateCdat (Cdat, CdatLibLocateByNonVolatile, NonVolatile, Pointer, NextStructure);
}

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
  )
{
  return CdatLibLocateCdat (Cdat, CdatLibLocateDsemtsByDsmasHandle, DsmasHandle, Pointer, NextStructure);
}

/**
  Get the pointer to the next CDAT DSLBIS structure matching the DsmasHandle.

  When searching for multiple instances of structures, pass in the NextStructure
  pointer from the previous call as the starting pointer to continue the search.

  Pass in a pointer to NULL to start the search at the beginning.

  @param[in] Cdat             Cdat pointer.
  @param[in] DsmasHandle      The DsmasHandle to locate.
  @param[inout] Pointer       Starting pointer on entry, found pointer on success.
  @param[out] NextStructure   Pointer to the next CDAT structure of any type.

  @retval EFI_SUCCESS      Successfully located a DSLBIS structure with the DsmasHandle.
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
  )
{
  return CdatLibLocateCdat (Cdat, CdatLibLocateDslbisByDsmasHandle, DsmasHandle, Pointer, NextStructure);
}

/**
  Get the pointer to the next CDAT SSLBIS structure matching the PortId.

  When searching for multiple instances of structures, pass in the NextStructure
  pointer from the previous call as the starting pointer to continue the search.

  Pass in a pointer to NULL to start the search at the beginning.

  @param[in] Cdat             Cdat pointer.
  @param[in] PortId           The PortId to locate
  @param[inout] Pointer       Starting pointer on entry, found pointer on success.
  @param[out] NextStructure   Pointer to the next CDAT structure of any type.

  @retval EFI_SUCCESS      Successfully located a SSLBIS structure with the PortId.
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
  )
{
  return CdatLibLocateCdat (Cdat, CdatLibLocateSslbisByPortId, PortId, Pointer, NextStructure);
}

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
  )
{
  EFI_STATUS             Status;
  DSMAS_STRUCTURE        *StructureHeader;
  CDAT_STRUCTURE_HEADER  *NextHeader;
  UINTN                  VolatileSizeValue;
  UINTN                  NonVolatileSizeValue;

  if (Cdat == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  StructureHeader      = NULL;
  NextHeader           = NULL;
  VolatileSizeValue    = 0;
  NonVolatileSizeValue = 0;
  while (!EFI_ERROR (Status = CdatLibLocateCdatType (Cdat, CDAT_STRUCTURE_TYPE_DSMAS, (CDAT_STRUCTURE_HEADER **)&StructureHeader, &NextHeader))) {
    DEBUG ((DEBUG_VERBOSE, "%a: DSMAS: %p, Next: %p, Volatile: 0x%llx, NonVolatile: 0x%llx\n", __FUNCTION__, StructureHeader, NextHeader, VolatileSizeValue, NonVolatileSizeValue));
    if (StructureHeader->Flags.Bits.NonVolatile) {
      NonVolatileSizeValue += StructureHeader->DpaLength;
    } else {
      VolatileSizeValue += StructureHeader->DpaLength;
    }

    StructureHeader = (DSMAS_STRUCTURE *)NextHeader;
  }

  if (Status == EFI_NOT_FOUND) {
    Status = EFI_SUCCESS;
  }

  if (VolatileSize != NULL) {
    *VolatileSize = VolatileSizeValue;
  }

  if (NonVolatileSize != NULL) {
    *NonVolatileSize = NonVolatileSizeValue;
  }

  return Status;
}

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
  )
{
  CDAT_STRUCTURE_HEADER  *StructureHeader;
  UINT32                 *Data;
  UINT32                 EntryIndex;

  if (Cdat == NULL) {
    DEBUG ((DebugLevel, "%a: Cdat is NULL\n", __FUNCTION__));
    return;
  }

  DEBUG ((DebugLevel, "%a: CDAT: %p\n", __FUNCTION__, Cdat));

  DEBUG ((DebugLevel, "%a:   Cdat->Length = 0x%08x\n", __FUNCTION__, Cdat->Length));
  DEBUG ((DebugLevel, "%a:   Cdat->Revision = 0x%02x\n", __FUNCTION__, Cdat->Revision));
  DEBUG ((DebugLevel, "%a:   Cdat->Checksum = 0x%02x\n", __FUNCTION__, Cdat->Checksum));
  DEBUG ((DebugLevel, "%a:   Cdat->Sequence = 0x%08x\n", __FUNCTION__, Cdat->Sequence));

  StructureHeader = (CDAT_STRUCTURE_HEADER *)((UINT8 *)Cdat + sizeof (CDAT_HEADER));
  while ((UINT8 *)StructureHeader < (UINT8 *)Cdat + Cdat->Length) {
    DEBUG ((DebugLevel, "%a:     Type = 0x%02x\n", __FUNCTION__, StructureHeader->Type));
    DEBUG ((DebugLevel, "%a:     Length = 0x%04x\n", __FUNCTION__, StructureHeader->Length));

    Data = (UINT32 *)((UINT8 *)StructureHeader + sizeof (CDAT_STRUCTURE_HEADER));
    switch (StructureHeader->Type) {
      case CDAT_STRUCTURE_TYPE_DSMAS:
        DEBUG ((DebugLevel, "%a:     DSMAS\n", __FUNCTION__));
        DEBUG ((DebugLevel, "%a:       DsmadHandle = 0x%02x\n", __FUNCTION__, ((DSMAS_STRUCTURE *)StructureHeader)->DsmadHandle));
        DEBUG ((DebugLevel, "%a:       Flags = 0x%02x\n", __FUNCTION__, ((DSMAS_STRUCTURE *)StructureHeader)->Flags.Uint8));
        DEBUG ((DebugLevel, "%a:       DpaBase = 0x%016llx\n", __FUNCTION__, ((DSMAS_STRUCTURE *)StructureHeader)->DpaBase));
        DEBUG ((DebugLevel, "%a:       DpaLength = 0x%016llx\n", __FUNCTION__, ((DSMAS_STRUCTURE *)StructureHeader)->DpaLength));
        break;
      case CDAT_STRUCTURE_TYPE_DSLBIS:
        DEBUG ((DebugLevel, "%a:     DSLBIS\n", __FUNCTION__));
        DEBUG ((DebugLevel, "%a:       Handle = 0x%02x\n", __FUNCTION__, ((DSLBIS_STRUCTURE *)StructureHeader)->Handle));
        DEBUG ((DebugLevel, "%a:       Flags = 0x%02x\n", __FUNCTION__, ((DSLBIS_STRUCTURE *)StructureHeader)->Flags.Uint8));
        DEBUG ((DebugLevel, "%a:       DataType = 0x%02x\n", __FUNCTION__, ((DSLBIS_STRUCTURE *)StructureHeader)->DataType));
        DEBUG ((DebugLevel, "%a:       EntryBaseUnit = 0x%016llx\n", __FUNCTION__, ((DSLBIS_STRUCTURE *)StructureHeader)->EntryBaseUnit));
        DEBUG ((DebugLevel, "%a:       Entry.IngressToMemory = 0x%04x\n", __FUNCTION__, ((DSLBIS_STRUCTURE *)StructureHeader)->Entry.Type2.IngressToMemory));
        DEBUG ((DebugLevel, "%a:       Entry.EgressToInitiator = 0x%04x\n", __FUNCTION__, ((DSLBIS_STRUCTURE *)StructureHeader)->Entry.Type2.EgressToInitiator));
        DEBUG ((DebugLevel, "%a:       Entry.InitiatorToMemory = 0x%04x\n", __FUNCTION__, ((DSLBIS_STRUCTURE *)StructureHeader)->Entry.Type2.InitiatorToMemory));
        break;
      case CDAT_STRUCTURE_TYPE_DSMSCIS:
        DEBUG ((DebugLevel, "%a:     DSMSCIS\n", __FUNCTION__));
        DEBUG ((DebugLevel, "%a:       DsmasHandle = 0x%02x\n", __FUNCTION__, ((DSMSCIS_STRUCTURE *)StructureHeader)->DsmasHandle));
        DEBUG ((DebugLevel, "%a:       MemorySideCacheSize = 0x%016llx\n", __FUNCTION__, ((DSMSCIS_STRUCTURE *)StructureHeader)->MemorySideCacheSize));
        DEBUG ((DebugLevel, "%a:       CacheAttributes = 0x%08x\n", __FUNCTION__, ((DSMSCIS_STRUCTURE *)StructureHeader)->CacheAttributes.Uint32));
        DEBUG ((DebugLevel, "%a:       TotalCacheLevels = 0x%02x\n", __FUNCTION__, ((DSMSCIS_STRUCTURE *)StructureHeader)->CacheAttributes.Bits.TotalCacheLevels));
        DEBUG ((DebugLevel, "%a:       CacheLevel = 0x%02x\n", __FUNCTION__, ((DSMSCIS_STRUCTURE *)StructureHeader)->CacheAttributes.Bits.CacheLevel));
        DEBUG ((DebugLevel, "%a:       CacheAssociativity = 0x%02x\n", __FUNCTION__, ((DSMSCIS_STRUCTURE *)StructureHeader)->CacheAttributes.Bits.CacheAssociativity));
        DEBUG ((DebugLevel, "%a:       WritePolicy = 0x%02x\n", __FUNCTION__, ((DSMSCIS_STRUCTURE *)StructureHeader)->CacheAttributes.Bits.WritePolicy));
        DEBUG ((DebugLevel, "%a:       CacheLineSize = 0x%04x\n", __FUNCTION__, ((DSMSCIS_STRUCTURE *)StructureHeader)->CacheAttributes.Bits.CacheLineSize));
        break;
      case CDAT_STRUCTURE_TYPE_DSIS:
        DEBUG ((DebugLevel, "%a:     DSIS\n", __FUNCTION__));
        DEBUG ((DebugLevel, "%a:       Handle = 0x%02x\n", __FUNCTION__, ((DSIS_STRUCTURE *)StructureHeader)->Handle));
        DEBUG ((DebugLevel, "%a:       Flags = 0x%02x\n", __FUNCTION__, ((DSIS_STRUCTURE *)StructureHeader)->Flags.Uint8));
        DEBUG ((DebugLevel, "%a:       InitiatorWithMemoryAttached = 0x%01x\n", __FUNCTION__, ((DSIS_STRUCTURE *)StructureHeader)->Flags.Bits.InitiatorWithMemoryAttached));
        break;
      case CDAT_STRUCTURE_TYPE_DSEMTS:
        DEBUG ((DebugLevel, "%a:     DSEMTS\n", __FUNCTION__));
        DEBUG ((DebugLevel, "%a:       DsmasHandle = 0x%02x\n", __FUNCTION__, ((DSEMTS_STRUCTURE *)StructureHeader)->DsmasHandle));
        DEBUG ((DebugLevel, "%a:       EfiMemoryType = 0x%02x\n", __FUNCTION__, ((DSEMTS_STRUCTURE *)StructureHeader)->EfiMemoryType));
        DEBUG ((DebugLevel, "%a:       DpaOffset = 0x%016llx\n", __FUNCTION__, ((DSEMTS_STRUCTURE *)StructureHeader)->DpaOffset));
        DEBUG ((DebugLevel, "%a:       DpaLength = 0x%016llx\n", __FUNCTION__, ((DSEMTS_STRUCTURE *)StructureHeader)->DpaLength));
        break;
      case CDAT_STRUCTURE_TYPE_SSLBIS:
        DEBUG ((DebugLevel, "%a:     SSLBIS\n", __FUNCTION__));
        DEBUG ((DebugLevel, "%a:       DataType = 0x%02x\n", __FUNCTION__, ((SSLBIS_STRUCTURE *)StructureHeader)->DataType));
        DEBUG ((DebugLevel, "%a:       EntryBaseUnit = 0x%016llx\n", __FUNCTION__, ((SSLBIS_STRUCTURE *)StructureHeader)->EntryBaseUnit));
        for (EntryIndex = 0; EntryIndex < ((StructureHeader->Length - OFFSET_OF (SSLBIS_STRUCTURE, Entry[0])) / sizeof (SSLB_ENTRY)); EntryIndex++) {
          DEBUG ((DebugLevel, "%a:       Entry[%u].PortXId = 0x%04x\n", __FUNCTION__, EntryIndex, ((SSLBIS_STRUCTURE *)StructureHeader)->Entry[EntryIndex].PortXId));
          DEBUG ((DebugLevel, "%a:       Entry[%u].PortYId = 0x%04x\n", __FUNCTION__, EntryIndex, ((SSLBIS_STRUCTURE *)StructureHeader)->Entry[EntryIndex].PortYId));
          DEBUG ((DebugLevel, "%a:       Entry[%u].LatencyOrBandwidth = 0x%04x\n", __FUNCTION__, EntryIndex, ((SSLBIS_STRUCTURE *)StructureHeader)->Entry[EntryIndex].LatencyOrBandwidth));
        }

        break;
      default:
        DEBUG ((DebugLevel, "%a:     Unknown type 0x%02x\n", __FUNCTION__, StructureHeader->Type));
        break;
    }

    for (int i = 0; i < ((StructureHeader->Length - sizeof (CDAT_STRUCTURE_HEADER)) / sizeof (UINT32)); i++) {
      DEBUG ((DebugLevel, "%a:     RawData[%d] = 0x%08x\n", __FUNCTION__, i, Data[i]));
    }

    StructureHeader = (CDAT_STRUCTURE_HEADER *)((UINT8 *)StructureHeader + StructureHeader->Length);
  }
}
