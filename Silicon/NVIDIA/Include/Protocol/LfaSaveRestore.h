/** @file
  LFA Save/Restore protocol for StandaloneMM Live Firmware Activation support.

  Drivers that hold state requiring preservation across an LFA activation
  cycle install this protocol during their DriverEntryPoint. The entry point
  calls Save on all registered instances at SPLC_STOP, and Restore on all
  registered instances after driver dispatch on LFA re-entry.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef LFA_SAVE_RESTORE_H_
#define LFA_SAVE_RESTORE_H_

#include <Uefi/UefiBaseType.h>

#define LFA_SAVE_RESTORE_PROTOCOL_GUID \
  { 0xa3f1c285, 0x6e47, 0x4db2, { 0x91, 0x5c, 0x08, 0xd3, 0xf2, 0x7a, 0x6b, 0x4e } }

typedef struct _LFA_SAVE_RESTORE_PROTOCOL LFA_SAVE_RESTORE_PROTOCOL;

/**
  Report the maximum payload size the next Save call will need.

  Called by the entry point in a pre-pass before the Save loop runs, so the
  framework can reject the cycle when registered drivers collectively
  overcommit the LFA state store.  The value returned here is passed back as
  BufSize to Save; a driver must not later write more than it reported.

  Must not allocate memory or acquire locks — called in SPLC_STOP context.

  @param[in]  This     Protocol instance.
  @param[out] MaxSize  Maximum payload size in bytes the next Save will need.

  @retval EFI_SUCCESS  Size reported.
  @retval other        Size unknown; framework treats this driver as
                       contributing 0 bytes and skips it in the Save pass.
**/
typedef
EFI_STATUS
(EFIAPI *LFA_GET_SAVE_SIZE_FN)(
  IN  LFA_SAVE_RESTORE_PROTOCOL  *This,
  OUT UINTN                      *MaxSize
  );

/**
  Serialize driver state into the LFA state store at SPLC_STOP.

  Called by the entry point for each registered protocol instance when
  FFA_SPLC_STOP is received.  The entry point has already reserved space for
  the LFA_STORE_ENTRY header and passes a pointer directly to the data area
  that follows it.  The callee writes only its payload there and returns the
  payload byte count; the entry point writes the header and advances the
  cursor.

  Must not allocate memory or acquire locks — called in SPLC_STOP context.

  @param[in]  This      Protocol instance.
  @param[out] DataBuf   Pointer to the payload area in the LFA state store.
                        The caller guarantees at least BufSize bytes are
                        available at this address.
  @param[in]  BufSize   Bytes available for the payload.
  @param[out] DataSize  Bytes written to DataBuf (payload only, not the
                        LFA_STORE_ENTRY header).

  @retval EFI_SUCCESS           State saved successfully.
  @retval EFI_BUFFER_TOO_SMALL  Payload does not fit in BufSize.
**/
typedef
EFI_STATUS
(EFIAPI *LFA_SAVE_FN)(
  IN  LFA_SAVE_RESTORE_PROTOCOL  *This,
  OUT VOID                       *DataBuf,
  IN  UINTN                       BufSize,
  OUT UINTN                      *DataSize
  );

/**
  Restore driver state from the LFA state store on LFA re-entry.

  Called by the entry point after ProcessModuleEntryPointList completes,
  once for each registered protocol instance whose DriverGuid matches an
  entry in the store.  The entry point locates the matching LFA_STORE_ENTRY
  and passes only the payload.

  @param[in]  This      Protocol instance.
  @param[in]  Data      Pointer to the saved payload (past the LFA_STORE_ENTRY
                        header).
  @param[in]  DataSize  Payload size in bytes.

  @retval EFI_SUCCESS  State restored successfully.
  @retval other        Restore failed; entry point logs and continues.
**/
typedef
EFI_STATUS
(EFIAPI *LFA_RESTORE_FN)(
  IN  LFA_SAVE_RESTORE_PROTOCOL  *This,
  IN  VOID                       *Data,
  IN  UINTN                       DataSize
  );

struct _LFA_SAVE_RESTORE_PROTOCOL {
  EFI_GUID                DriverGuid;     // matches EntryGuid in LFA_STORE_ENTRY
  LFA_GET_SAVE_SIZE_FN    GetSaveSize;    // queried in pre-pass before Save
  LFA_SAVE_FN             Save;
  LFA_RESTORE_FN          Restore;
};

extern EFI_GUID  gLfaSaveRestoreProtocolGuid;

#endif // LFA_SAVE_RESTORE_H_
