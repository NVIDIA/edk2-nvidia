/** @file

  LFA state store framework helper library.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <PiMm.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/LfaStateStoreLib.h>
#include <Protocol/LfaSaveRestore.h>
#include <StandaloneMm/LfaStore.h>

#define MAX_LFA_HANDLERS  8

STATIC
VOID
LfaStateStoreInvalidate (
  IN UINTN  StoreBase,
  IN UINTN  StoreSize
  )
{
  if ((StoreBase != 0) && (StoreSize >= sizeof (LFA_STORE_HEADER))) {
    ZeroMem ((VOID *)StoreBase, sizeof (LFA_STORE_HEADER));
  }
}

STATIC
BOOLEAN
LfaStateStoreGetEntryTotalSize (
  IN  UINTN  DataSize,
  OUT UINTN  *TotalSize
  )
{
  UINTN  AlignedDataSize;

  if ((DataSize > MAX_UINT32) ||
      (DataSize > (MAX_UINTN - (LFA_STORE_ENTRY_ALIGN - 1U))))
  {
    return FALSE;
  }

  AlignedDataSize = ALIGN_VALUE (DataSize, LFA_STORE_ENTRY_ALIGN);
  if (AlignedDataSize > (MAX_UINTN - sizeof (LFA_STORE_ENTRY))) {
    return FALSE;
  }

  *TotalSize = sizeof (LFA_STORE_ENTRY) + AlignedDataSize;
  return TRUE;
}

STATIC
EFI_STATUS
LfaStateStoreFindEntry (
  IN  UINTN     StoreBase,
  IN  UINTN     StoreSize,
  IN  EFI_GUID  *EntryGuid,
  OUT VOID      **Data,
  OUT UINTN     *DataSize
  )
{
  LFA_STORE_HEADER  Header;
  LFA_STORE_ENTRY   Entry;
  UINTN             Offset;
  UINTN             Remaining;
  UINTN             EntryTotalSize;
  UINT32            Index;

  if ((StoreBase == 0) || (EntryGuid == NULL) || (Data == NULL) || (DataSize == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (StoreSize < sizeof (LFA_STORE_HEADER)) {
    return EFI_COMPROMISED_DATA;
  }

  CopyMem (&Header, (VOID *)StoreBase, sizeof (Header));
  if ((Header.Magic != LFA_STORE_MAGIC) || (Header.Version != LFA_STORE_VERSION)) {
    DEBUG ((DEBUG_WARN, "LFA store header invalid (magic=%x version=%x)\r\n", Header.Magic, Header.Version));
    return EFI_COMPROMISED_DATA;
  }

  if ((Header.TotalSize < sizeof (LFA_STORE_HEADER)) || (Header.TotalSize > StoreSize)) {
    DEBUG ((DEBUG_ERROR, "LFA store total size invalid (%u > %lx)\r\n", Header.TotalSize, StoreSize));
    return EFI_COMPROMISED_DATA;
  }

  Offset = sizeof (LFA_STORE_HEADER);
  for (Index = 0; Index < Header.EntryCount; Index++) {
    if ((Offset > Header.TotalSize) ||
        ((Header.TotalSize - Offset) < sizeof (LFA_STORE_ENTRY)))
    {
      return EFI_COMPROMISED_DATA;
    }

    CopyMem (&Entry, (VOID *)(StoreBase + Offset), sizeof (Entry));
    if (!LfaStateStoreGetEntryTotalSize (Entry.DataSize, &EntryTotalSize)) {
      return EFI_COMPROMISED_DATA;
    }

    Remaining = Header.TotalSize - Offset;
    if (EntryTotalSize > Remaining) {
      return EFI_COMPROMISED_DATA;
    }

    if (CompareGuid (&Entry.EntryGuid, EntryGuid)) {
      *Data     = (VOID *)(StoreBase + Offset + sizeof (LFA_STORE_ENTRY));
      *DataSize = Entry.DataSize;
      return EFI_SUCCESS;
    }

    Offset += EntryTotalSize;
  }

  return EFI_NOT_FOUND;
}

BOOLEAN
EFIAPI
LfaStateStoreReadRegionMap (
  IN  UINTN           StoreBase,
  IN  UINTN           StoreSize,
  OUT LFA_REGION_MAP  *RegionMap
  )
{
  VOID        *Data;
  UINTN       DataSize;
  EFI_STATUS  Status;

  if (RegionMap == NULL) {
    return FALSE;
  }

  Status = LfaStateStoreFindEntry (
             StoreBase,
             StoreSize,
             &gLfaRegionMapGuid,
             &Data,
             &DataSize
             );
  if (EFI_ERROR (Status)) {
    if (Status == EFI_NOT_FOUND) {
      DEBUG ((DEBUG_WARN, "LFA store: gLfaRegionMapGuid entry not found\r\n"));
    }

    return FALSE;
  }

  if (DataSize < sizeof (LFA_REGION_MAP)) {
    return FALSE;
  }

  CopyMem (RegionMap, Data, sizeof (LFA_REGION_MAP));
  return TRUE;
}

EFI_STATUS
EFIAPI
LfaStateStoreSave (
  IN EFI_MM_SYSTEM_TABLE         *Mmst,
  IN UINTN                       StoreBase,
  IN UINTN                       StoreSize,
  IN LFA_PLATFORM_SAVE_CALLBACK  PlatformSave
  )
{
  LFA_STORE_HEADER           *Header;
  LFA_STORE_ENTRY            *Entry;
  UINTN                      WriteCursor;
  UINTN                      StoreAvail;
  UINTN                      EntryCount;
  UINTN                      DataSize;
  EFI_HANDLE                 Handles[MAX_LFA_HANDLERS];
  UINTN                      BufferSize;
  UINTN                      HandleCount;
  LFA_SAVE_RESTORE_PROTOCOL  *Protocol;
  EFI_STATUS                 Status;
  UINTN                      Index;
  UINTN                      ReportedSize[MAX_LFA_HANDLERS];
  UINTN                      TotalNeeded;
  UINTN                      EntryTotalSize;

  if ((StoreBase == 0) || (StoreSize == 0)) {
    return EFI_NOT_READY;
  }

  if ((Mmst == NULL) || (Mmst->MmLocateHandle == NULL) ||
      (Mmst->MmHandleProtocol == NULL) || (PlatformSave == NULL))
  {
    return EFI_INVALID_PARAMETER;
  }

  if (StoreSize < sizeof (LFA_STORE_HEADER)) {
    return EFI_BUFFER_TOO_SMALL;
  }

  Header      = (LFA_STORE_HEADER *)StoreBase;
  WriteCursor = StoreBase + sizeof (LFA_STORE_HEADER);
  StoreAvail  = StoreSize - sizeof (LFA_STORE_HEADER);
  EntryCount  = 0;

  if (StoreAvail < sizeof (LFA_STORE_ENTRY)) {
    goto InvalidateStore;
  }

  Status = PlatformSave (
             (VOID *)(WriteCursor + sizeof (LFA_STORE_ENTRY)),
             StoreAvail - sizeof (LFA_STORE_ENTRY),
             &DataSize
             );
  if (EFI_ERROR (Status) ||
      !LfaStateStoreGetEntryTotalSize (DataSize, &EntryTotalSize) ||
      (EntryTotalSize > StoreAvail))
  {
    goto InvalidateStore;
  }

  Entry = (LFA_STORE_ENTRY *)WriteCursor;
  CopyGuid (&Entry->EntryGuid, &gLfaRegionMapGuid);
  Entry->DataSize = (UINT32)DataSize;
  Entry->Pad      = 0;
  WriteCursor    += EntryTotalSize;
  StoreAvail     -= EntryTotalSize;
  EntryCount++;

  BufferSize = sizeof (Handles);
  Status     = Mmst->MmLocateHandle (
                       ByProtocol,
                       &gLfaSaveRestoreProtocolGuid,
                       NULL,
                       &BufferSize,
                       Handles
                       );
  if (Status == EFI_NOT_FOUND) {
    goto CompleteStore;
  }

  if (EFI_ERROR (Status)) {
    goto InvalidateStore;
  }

  HandleCount = BufferSize / sizeof (EFI_HANDLE);
  if (HandleCount > MAX_LFA_HANDLERS) {
    goto InvalidateStore;
  }

  TotalNeeded = 0;
  for (Index = 0; Index < HandleCount; Index++) {
    ReportedSize[Index] = 0;
    Status              = Mmst->MmHandleProtocol (
                                  Handles[Index],
                                  &gLfaSaveRestoreProtocolGuid,
                                  (VOID **)&Protocol
                                  );
    if (EFI_ERROR (Status) || (Protocol == NULL) || (Protocol->GetSaveSize == NULL)) {
      continue;
    }

    Status = Protocol->GetSaveSize (Protocol, &ReportedSize[Index]);
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_WARN,
        "LFA store: GetSaveSize for %g failed: %r - skipping driver\r\n",
        &Protocol->DriverGuid,
        Status
        ));
      ReportedSize[Index] = 0;
      continue;
    }

    if (!LfaStateStoreGetEntryTotalSize (ReportedSize[Index], &EntryTotalSize) ||
        (EntryTotalSize > (MAX_UINTN - TotalNeeded)))
    {
      goto InvalidateStore;
    }

    TotalNeeded += EntryTotalSize;
  }

  if (TotalNeeded > StoreAvail) {
    DEBUG ((
      DEBUG_ERROR,
      "LFA store: drivers overcommit %u > %u available\r\n",
      (UINT32)TotalNeeded,
      (UINT32)StoreAvail
      ));
    goto InvalidateStore;
  }

  for (Index = 0; Index < HandleCount; Index++) {
    if (ReportedSize[Index] == 0) {
      continue;
    }

    Status = Mmst->MmHandleProtocol (
                     Handles[Index],
                     &gLfaSaveRestoreProtocolGuid,
                     (VOID **)&Protocol
                     );
    if (EFI_ERROR (Status) || (Protocol == NULL) || (Protocol->Save == NULL)) {
      continue;
    }

    if (!LfaStateStoreGetEntryTotalSize (ReportedSize[Index], &EntryTotalSize) ||
        (EntryTotalSize > StoreAvail))
    {
      goto InvalidateStore;
    }

    Status = Protocol->Save (
                         Protocol,
                         (VOID *)(WriteCursor + sizeof (LFA_STORE_ENTRY)),
                         ReportedSize[Index],
                         &DataSize
                         );
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_ERROR,
        "LFA store: Save for %g failed: %r - skipping\r\n",
        &Protocol->DriverGuid,
        Status
        ));
      continue;
    }

    if ((DataSize > ReportedSize[Index]) ||
        !LfaStateStoreGetEntryTotalSize (DataSize, &EntryTotalSize) ||
        (EntryTotalSize > StoreAvail))
    {
      DEBUG ((DEBUG_ERROR, "LFA store: Save for %g exceeded reported size\r\n", &Protocol->DriverGuid));
      goto InvalidateStore;
    }

    Entry = (LFA_STORE_ENTRY *)WriteCursor;
    CopyGuid (&Entry->EntryGuid, &Protocol->DriverGuid);
    Entry->DataSize = (UINT32)DataSize;
    Entry->Pad      = 0;
    WriteCursor    += EntryTotalSize;
    StoreAvail     -= EntryTotalSize;
    EntryCount++;
  }

CompleteStore:
  Header->Magic      = LFA_STORE_MAGIC;
  Header->Version    = LFA_STORE_VERSION;
  Header->EntryCount = (UINT32)EntryCount;
  Header->TotalSize  = (UINT32)(WriteCursor - StoreBase);
  DEBUG ((DEBUG_INFO, "LFA store saved: %u entries %u bytes\r\n", EntryCount, Header->TotalSize));
  return EFI_SUCCESS;

InvalidateStore:
  LfaStateStoreInvalidate (StoreBase, StoreSize);
  return EFI_ABORTED;
}

VOID
EFIAPI
LfaStateStoreRestore (
  IN EFI_MM_SYSTEM_TABLE  *Mmst,
  IN UINTN                StoreBase,
  IN UINTN                StoreSize
  )
{
  EFI_HANDLE                 Handles[MAX_LFA_HANDLERS];
  UINTN                      BufferSize;
  UINTN                      HandleCount;
  LFA_SAVE_RESTORE_PROTOCOL  *Protocol;
  EFI_STATUS                 Status;
  UINTN                      Index;
  VOID                       *Data;
  UINTN                      DataSize;

  if ((Mmst == NULL) || (Mmst->MmLocateHandle == NULL) ||
      (Mmst->MmHandleProtocol == NULL) || (StoreBase == 0) ||
      (StoreSize < sizeof (LFA_STORE_HEADER)))
  {
    return;
  }

  BufferSize = sizeof (Handles);
  Status     = Mmst->MmLocateHandle (
                       ByProtocol,
                       &gLfaSaveRestoreProtocolGuid,
                       NULL,
                       &BufferSize,
                       Handles
                       );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "LFA re-entry: no LFA_SAVE_RESTORE_PROTOCOL instances\r\n"));
    return;
  }

  HandleCount = BufferSize / sizeof (EFI_HANDLE);
  if (HandleCount > MAX_LFA_HANDLERS) {
    return;
  }

  for (Index = 0; Index < HandleCount; Index++) {
    Status = Mmst->MmHandleProtocol (
                     Handles[Index],
                     &gLfaSaveRestoreProtocolGuid,
                     (VOID **)&Protocol
                     );
    if (EFI_ERROR (Status) || (Protocol == NULL) ||
        (Protocol->Restore == NULL))
    {
      continue;
    }

    Status = LfaStateStoreFindEntry (
               StoreBase,
               StoreSize,
               &Protocol->DriverGuid,
               &Data,
               &DataSize
               );
    if (EFI_ERROR (Status)) {
      continue;
    }

    Status = Protocol->Restore (Protocol, Data, DataSize);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "LFA re-entry: Restore callback failed: %r\r\n", Status));
    }
  }
}
