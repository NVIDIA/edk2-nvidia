/** @file
  LFA state store framework helpers.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef LFA_STATE_STORE_LIB_H_
#define LFA_STATE_STORE_LIB_H_

#include <PiMm.h>
#include <StandaloneMm/LfaStore.h>

typedef
EFI_STATUS
(EFIAPI *LFA_PLATFORM_SAVE_CALLBACK)(
  OUT VOID   *DataBuf,
  IN  UINTN  BufSize,
  OUT UINTN  *DataSize
  );

/**
  Save platform and registered driver state into the LFA state store.

  @param[in]  Mmst          MM system table used to enumerate registered
                            LFA_SAVE_RESTORE_PROTOCOL producers.
  @param[in]  StoreBase     Base address of the LFA state store.
  @param[in]  StoreSize     Bytes available in the LFA state store.
  @param[in]  PlatformSave  Callback that serializes the platform region map.

  @retval EFI_SUCCESS            Store saved successfully.
  @retval EFI_NOT_READY          Store location is unavailable.
  @retval EFI_INVALID_PARAMETER  Required input is NULL.
  @retval EFI_ABORTED            Store contents were invalidated after a
                                 framework or producer error.
**/
EFI_STATUS
EFIAPI
LfaStateStoreSave (
  IN EFI_MM_SYSTEM_TABLE         *Mmst,
  IN UINTN                       StoreBase,
  IN UINTN                       StoreSize,
  IN LFA_PLATFORM_SAVE_CALLBACK  PlatformSave
  );

/**
  Restore registered driver state from the LFA state store.

  Restore callback failures are logged and do not stop other matching
  producers from being restored.

  @param[in]  Mmst       MM system table used to enumerate registered
                         LFA_SAVE_RESTORE_PROTOCOL producers.
  @param[in]  StoreBase  Base address of the LFA state store.
  @param[in]  StoreSize  Bytes available in the LFA state store.
**/
VOID
EFIAPI
LfaStateStoreRestore (
  IN EFI_MM_SYSTEM_TABLE  *Mmst,
  IN UINTN                StoreBase,
  IN UINTN                StoreSize
  );

/**
  Read the platform region map entry from an LFA state store.

  @param[in]  StoreBase  Base address of the LFA state store.
  @param[in]  StoreSize  Bytes available in the LFA state store.
  @param[out] RegionMap  Parsed region map.

  @retval TRUE   A complete region map was found and copied.
  @retval FALSE  The store or region map entry is invalid or absent.
**/
BOOLEAN
EFIAPI
LfaStateStoreReadRegionMap (
  IN  UINTN           StoreBase,
  IN  UINTN           StoreSize,
  OUT LFA_REGION_MAP  *RegionMap
  );

#endif // LFA_STATE_STORE_LIB_H_
