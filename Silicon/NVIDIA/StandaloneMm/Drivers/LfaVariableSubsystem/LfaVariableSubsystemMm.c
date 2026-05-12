/** @file
  LFA Save/Restore producer for the UEFI variable subsystem.

  Combines two related concerns into a single LFA_SAVE_RESTORE_PROTOCOL
  instance:
    1. Volatile UEFI variables (filtered: NV skipped, non-RT skipped,
       time-based-auth skipped)
    2. Variable Policy database (snapshot + replay via the VarCheckPolicy
       MMI handler, invoked from within MM via gMmst->MmiManage)

  Restore order is fixed inside the callback: variables first, then
  policies, then LOCK the policy interface.  This avoids the ordering
  hazard that separately-registered LFA producers would have, where a
  LOCK_NOW policy restored before its target variable would reject the
  variable write with EFI_WRITE_PROTECTED.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <PiMm.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MmServicesTableLib.h>
#include <Protocol/SmmVariable.h>
#include <Protocol/MmCommunication.h>
#include <Protocol/LfaSaveRestore.h>
#include <Protocol/VariablePolicy.h>
#include <Guid/VarCheckPolicyMmi.h>
#include <StandaloneMm/LfaStore.h>

#define LFA_VAR_MAX_NAME_SIZE  512   // bytes, covers 255 CHAR16 + null
#define LFA_VAR_MAX_DATA_SIZE  2048  // bytes, sufficient for NVIDIA volatile vars

STATIC LFA_SAVE_RESTORE_PROTOCOL  mLfaProto;
STATIC EFI_HANDLE                 mLfaHandle = NULL;

//
// Scratch buffer for VarCheckPolicy MMI handler calls.  Sized to the maximum
// the handler accepts (VAR_CHECK_POLICY_MM_COMM_BUFFER_SIZE).  Reused across
// DUMP / REGISTER / LOCK invocations within Save and Restore.
//
STATIC UINT8  mMmiScratch[VAR_CHECK_POLICY_MM_COMM_BUFFER_SIZE];

/**
  Return TRUE iff this volatile variable should be saved across LFA.
**/
STATIC
BOOLEAN
IsSaveableVariable (
  IN UINT32  Attributes
  )
{
  if ((Attributes & EFI_VARIABLE_NON_VOLATILE) != 0) {
    return FALSE;
  }

  // Non-RT volatiles are boot-only scratch state; consumers ran during boot
  // and finished.  Restoring after LFA has no observable effect.
  if ((Attributes & EFI_VARIABLE_RUNTIME_ACCESS) == 0) {
    return FALSE;
  }

  // Time-based-auth volatiles strip their cert wrapper on Get; SmmSetVariable
  // would reject the replay with EFI_SECURITY_VIOLATION.  AuthVariableLib
  // regenerates its own metadata (certdbv) on demand.
  if ((Attributes & EFI_VARIABLE_TIME_BASED_AUTHENTICATED_WRITE_ACCESS) != 0) {
    return FALSE;
  }

  return TRUE;
}

//
// ---- Volatile variable Save/Restore ----
//

/**
  Compute the byte budget needed to serialize all saveable volatile vars.
**/
STATIC
EFI_STATUS
ComputeVarsSize (
  OUT UINTN  *TotalSize
  )
{
  EFI_SMM_VARIABLE_PROTOCOL  *SmmVar;
  EFI_STATUS                 Status;
  CHAR16                     Name[LFA_VAR_MAX_NAME_SIZE / sizeof (CHAR16)];
  UINTN                      NameSize;
  UINTN                      VarDataSize;
  UINT32                     Attributes;
  EFI_GUID                   Guid;
  UINTN                      Total;

  *TotalSize = 0;

  Status = gMmst->MmLocateProtocol (
                    &gEfiSmmVariableProtocolGuid,
                    NULL,
                    (VOID **)&SmmVar
                    );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Total = 0;
  ZeroMem (Name, sizeof (Name));
  ZeroMem (&Guid, sizeof (Guid));

  while (TRUE) {
    NameSize = sizeof (Name);
    Status   = SmmVar->SmmGetNextVariableName (&NameSize, Name, &Guid);
    if (Status == EFI_NOT_FOUND) {
      break;
    }

    if (EFI_ERROR (Status)) {
      break;
    }

    VarDataSize = 0;
    Status      = SmmVar->SmmGetVariable (Name, &Guid, &Attributes, &VarDataSize, NULL);
    if (Status != EFI_BUFFER_TOO_SMALL) {
      continue;
    }

    if (!IsSaveableVariable (Attributes)) {
      continue;
    }

    Total += ALIGN_VALUE (
               sizeof (LFA_VOLATILE_VAR_ENTRY) + StrSize (Name) + VarDataSize,
               LFA_STORE_ENTRY_ALIGN
               );
  }

  *TotalSize = Total;
  return EFI_SUCCESS;
}

/**
  Serialize all saveable volatile vars into Buf.  Returns bytes written.
**/
STATIC
EFI_STATUS
SaveVars (
  OUT VOID   *Buf,
  IN  UINTN  BufSize,
  OUT UINTN  *BytesWritten
  )
{
  EFI_SMM_VARIABLE_PROTOCOL  *SmmVar;
  EFI_STATUS                 Status;
  CHAR16                     Name[LFA_VAR_MAX_NAME_SIZE / sizeof (CHAR16)];
  UINT8                      Data[LFA_VAR_MAX_DATA_SIZE];
  UINTN                      NameSize;
  UINTN                      VarDataSize;
  UINT32                     Attributes;
  EFI_GUID                   Guid;
  UINTN                      WriteCursor;
  UINTN                      Remaining;
  LFA_VOLATILE_VAR_ENTRY     *Entry;
  UINTN                      EntrySize;

  *BytesWritten = 0;

  Status = gMmst->MmLocateProtocol (
                    &gEfiSmmVariableProtocolGuid,
                    NULL,
                    (VOID **)&SmmVar
                    );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  WriteCursor = (UINTN)Buf;
  Remaining   = BufSize;
  ZeroMem (Name, sizeof (Name));
  ZeroMem (&Guid, sizeof (Guid));

  while (TRUE) {
    NameSize = sizeof (Name);
    Status   = SmmVar->SmmGetNextVariableName (&NameSize, Name, &Guid);
    if (Status == EFI_NOT_FOUND) {
      break;
    }

    if (EFI_ERROR (Status)) {
      break;
    }

    VarDataSize = sizeof (Data);
    Status      = SmmVar->SmmGetVariable (Name, &Guid, &Attributes, &VarDataSize, Data);
    if (EFI_ERROR (Status)) {
      continue;
    }

    if (!IsSaveableVariable (Attributes)) {
      continue;
    }

    EntrySize = ALIGN_VALUE (
                  sizeof (LFA_VOLATILE_VAR_ENTRY) + StrSize (Name) + VarDataSize,
                  LFA_STORE_ENTRY_ALIGN
                  );
    if (Remaining < EntrySize) {
      DEBUG ((DEBUG_ERROR, "LfaVarSubsys SaveVars: budget exhausted\r\n"));
      return EFI_BUFFER_TOO_SMALL;
    }

    Entry             = (LFA_VOLATILE_VAR_ENTRY *)WriteCursor;
    Entry->EntrySize  = (UINT32)EntrySize;
    Entry->Attributes = Attributes;
    CopyGuid (&Entry->VendorGuid, &Guid);
    Entry->NameSize = (UINT32)StrSize (Name);
    Entry->DataSize = (UINT32)VarDataSize;
    CopyMem ((UINT8 *)Entry + sizeof (LFA_VOLATILE_VAR_ENTRY), Name, StrSize (Name));
    CopyMem (
      (UINT8 *)Entry + sizeof (LFA_VOLATILE_VAR_ENTRY) + StrSize (Name),
      Data,
      VarDataSize
      );

    WriteCursor += EntrySize;
    Remaining   -= EntrySize;
  }

  *BytesWritten = WriteCursor - (UINTN)Buf;
  return EFI_SUCCESS;
}

/**
  Replay variable records via SmmSetVariable.  Per-entry failures are
  logged at DEBUG_ERROR and skipped.
**/
STATIC
EFI_STATUS
RestoreVars (
  IN VOID   *Data,
  IN UINTN  DataSize
  )
{
  EFI_SMM_VARIABLE_PROTOCOL  *SmmVar;
  EFI_STATUS                 Status;
  LFA_VOLATILE_VAR_ENTRY     *Entry;
  CHAR16                     *Name;
  UINT8                      *VarData;
  UINTN                      Offset;

  Status = gMmst->MmLocateProtocol (
                    &gEfiSmmVariableProtocolGuid,
                    NULL,
                    (VOID **)&SmmVar
                    );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "LfaVarSubsys RestoreVars: SmmVariable not ready: %r\r\n", Status));
    return Status;
  }

  Offset = 0;
  while (Offset + sizeof (LFA_VOLATILE_VAR_ENTRY) <= DataSize) {
    Entry = (LFA_VOLATILE_VAR_ENTRY *)((UINT8 *)Data + Offset);
    if ((Entry->EntrySize == 0) || (Entry->EntrySize > (DataSize - Offset))) {
      break;
    }

    Name    = (CHAR16 *)((UINT8 *)Entry + sizeof (LFA_VOLATILE_VAR_ENTRY));
    VarData = (UINT8 *)Entry + sizeof (LFA_VOLATILE_VAR_ENTRY) + Entry->NameSize;

    Status = SmmVar->SmmSetVariable (
                       Name,
                       &Entry->VendorGuid,
                       Entry->Attributes,
                       Entry->DataSize,
                       VarData
                       );
    DEBUG ((
      EFI_ERROR (Status) ? DEBUG_ERROR : DEBUG_INFO,
      "LfaVarSubsys RestoreVar: name=%s vendor=%g attrs=0x%x size=%u -> %r\r\n",
      Name,
      &Entry->VendorGuid,
      Entry->Attributes,
      Entry->DataSize,
      Status
      ));

    Offset += Entry->EntrySize;
  }

  return EFI_SUCCESS;
}

//
// ---- Variable Policy Save/Restore via VarCheckPolicy MMI ----
//

/**
  Issue a single VarCheckPolicy MMI command synchronously.  CommBuffer must
  be sized at least to sizeof(VAR_CHECK_POLICY_COMM_HEADER) and have its
  Signature/Revision/Command pre-populated.  Returns the handler's status
  in *HandlerResult.
**/
STATIC
EFI_STATUS
PolicyMmiCall (
  IN OUT VOID        *CommBuffer,
  IN     UINTN       CommBufferSize,
  OUT    EFI_STATUS  *HandlerResult
  )
{
  VAR_CHECK_POLICY_COMM_HEADER  *Hdr;
  UINTN                         Size;
  EFI_STATUS                    Status;

  // Caller has already set Hdr->Command and any per-command params.
  // We fill the signature/revision and a default Result here.
  Hdr            = (VAR_CHECK_POLICY_COMM_HEADER *)CommBuffer;
  Hdr->Signature = VAR_CHECK_POLICY_COMM_SIG;
  Hdr->Revision  = VAR_CHECK_POLICY_COMM_REVISION;
  Hdr->Result    = EFI_ABORTED;

  Size   = CommBufferSize;
  Status = gMmst->MmiManage (
                    &gVarCheckPolicyLibMmiHandlerGuid,
                    NULL,
                    CommBuffer,
                    &Size
                    );
  *HandlerResult = Hdr->Result;
  return Status;
}

/**
  Query the current policy table total size via a single DUMP with
  PageRequested=0.  Returns 0 if the engine is uninitialized or empty.
**/
STATIC
EFI_STATUS
ComputePolicySize (
  OUT UINTN  *TotalSize
  )
{
  VAR_CHECK_POLICY_COMM_HEADER       *Hdr;
  VAR_CHECK_POLICY_COMM_DUMP_PARAMS  *Params;
  EFI_STATUS                         Status;
  EFI_STATUS                         HandlerResult;

  *TotalSize = 0;

  ZeroMem (mMmiScratch, sizeof (mMmiScratch));
  Hdr                   = (VAR_CHECK_POLICY_COMM_HEADER *)mMmiScratch;
  Params                = (VAR_CHECK_POLICY_COMM_DUMP_PARAMS *)(Hdr + 1);
  Hdr->Command          = VAR_CHECK_POLICY_COMMAND_DUMP;
  Params->PageRequested = 0;

  Status = PolicyMmiCall (
             mMmiScratch,
             sizeof (VAR_CHECK_POLICY_COMM_HEADER)
             + sizeof (VAR_CHECK_POLICY_COMM_DUMP_PARAMS)
             + VAR_CHECK_POLICY_MM_DUMP_BUFFER_SIZE,
             &HandlerResult
             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "LfaVarSubsys ComputePolicySize: MmiManage: %r\r\n", Status));
    return Status;
  }

  if (EFI_ERROR (HandlerResult)) {
    DEBUG ((DEBUG_WARN, "LfaVarSubsys ComputePolicySize: handler: %r\r\n", HandlerResult));
    return HandlerResult;
  }

  *TotalSize = Params->TotalSize;
  return EFI_SUCCESS;
}

/**
  Dump the entire policy table into Buf by paging through DUMP commands.
**/
STATIC
EFI_STATUS
DumpPolicies (
  OUT VOID   *Buf,
  IN  UINTN  BufSize,
  OUT UINTN  *BytesWritten
  )
{
  VAR_CHECK_POLICY_COMM_HEADER       *Hdr;
  VAR_CHECK_POLICY_COMM_DUMP_PARAMS  *Params;
  UINT8                              *PageData;
  EFI_STATUS                         Status;
  EFI_STATUS                         HandlerResult;
  UINTN                              WriteCursor;
  UINT32                             Page;

  *BytesWritten = 0;
  WriteCursor   = 0;
  Page          = 0;

  Hdr      = (VAR_CHECK_POLICY_COMM_HEADER *)mMmiScratch;
  Params   = (VAR_CHECK_POLICY_COMM_DUMP_PARAMS *)(Hdr + 1);
  PageData = (UINT8 *)(Params + 1);

  while (TRUE) {
    ZeroMem (mMmiScratch, sizeof (mMmiScratch));
    Hdr->Command          = VAR_CHECK_POLICY_COMMAND_DUMP;
    Params->PageRequested = Page;

    Status = PolicyMmiCall (
               mMmiScratch,
               sizeof (VAR_CHECK_POLICY_COMM_HEADER)
               + sizeof (VAR_CHECK_POLICY_COMM_DUMP_PARAMS)
               + VAR_CHECK_POLICY_MM_DUMP_BUFFER_SIZE,
               &HandlerResult
               );
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if (EFI_ERROR (HandlerResult)) {
      return HandlerResult;
    }

    if (Params->PageSize > 0) {
      if (WriteCursor + Params->PageSize > BufSize) {
        DEBUG ((DEBUG_ERROR, "LfaVarSubsys DumpPolicies: buf too small\r\n"));
        return EFI_BUFFER_TOO_SMALL;
      }

      CopyMem ((UINT8 *)Buf + WriteCursor, PageData, Params->PageSize);
      WriteCursor += Params->PageSize;
    }

    if (!Params->HasMore) {
      break;
    }

    Page++;
  }

  *BytesWritten = WriteCursor;
  return EFI_SUCCESS;
}

/**
  Replay policies by walking the saved table and issuing REGISTER for each
  entry via the MMI handler.
**/
STATIC
EFI_STATUS
RestorePolicies (
  IN VOID   *Data,
  IN UINTN  DataSize
  )
{
  VAR_CHECK_POLICY_COMM_HEADER  *Hdr;
  VARIABLE_POLICY_ENTRY         *DstEntry;
  UINT8                         *Cur;
  UINT8                         *End;
  VARIABLE_POLICY_ENTRY         *SrcEntry;
  EFI_STATUS                    Status;
  EFI_STATUS                    HandlerResult;
  UINTN                         Count;
  UINTN                         Failures;

  Cur      = (UINT8 *)Data;
  End      = Cur + DataSize;
  Count    = 0;
  Failures = 0;

  Hdr      = (VAR_CHECK_POLICY_COMM_HEADER *)mMmiScratch;
  DstEntry = (VARIABLE_POLICY_ENTRY *)(Hdr + 1);

  while (Cur + sizeof (VARIABLE_POLICY_ENTRY) <= End) {
    SrcEntry = (VARIABLE_POLICY_ENTRY *)Cur;
    if ((SrcEntry->Size < sizeof (VARIABLE_POLICY_ENTRY)) ||
        (Cur + SrcEntry->Size > End))
    {
      break;
    }

    ZeroMem (mMmiScratch, sizeof (mMmiScratch));
    Hdr->Command = VAR_CHECK_POLICY_COMMAND_REGISTER;
    CopyMem (DstEntry, SrcEntry, SrcEntry->Size);

    Status = PolicyMmiCall (
               mMmiScratch,
               sizeof (VAR_CHECK_POLICY_COMM_HEADER) + SrcEntry->Size,
               &HandlerResult
               );
    if (EFI_ERROR (Status) || EFI_ERROR (HandlerResult)) {
      Failures++;
    }

    DEBUG ((
      DEBUG_INFO,
      "LfaVarSubsys RestorePolicy[%u]: size=%u -> mmi=%r handler=%r\r\n",
      (UINT32)Count,
      (UINT32)SrcEntry->Size,
      Status,
      HandlerResult
      ));

    Cur += SrcEntry->Size;
    Count++;
  }

  if (Failures > 0) {
    DEBUG ((
      DEBUG_ERROR,
      "LfaVarSubsys RestorePolicies: %u/%u entries failed (likely interface locked; expected in single-boot test, real LFA starts unlocked)\r\n",
      (UINT32)Failures,
      (UINT32)Count
      ));
  } else {
    DEBUG ((
      DEBUG_INFO,
      "LfaVarSubsys RestorePolicies: %u entries replayed\r\n",
      (UINT32)Count
      ));
  }

  return EFI_SUCCESS;
}

/**
  Lock the policy interface.  Called from Restore if PolicyWasLocked was set.
**/
STATIC
EFI_STATUS
LockPolicies (
  VOID
  )
{
  VAR_CHECK_POLICY_COMM_HEADER  *Hdr;
  EFI_STATUS                    Status;
  EFI_STATUS                    HandlerResult;

  ZeroMem (mMmiScratch, sizeof (mMmiScratch));
  Hdr          = (VAR_CHECK_POLICY_COMM_HEADER *)mMmiScratch;
  Hdr->Command = VAR_CHECK_POLICY_COMMAND_LOCK;

  Status = PolicyMmiCall (
             mMmiScratch,
             sizeof (VAR_CHECK_POLICY_COMM_HEADER),
             &HandlerResult
             );
  DEBUG ((
    (EFI_ERROR (Status) || EFI_ERROR (HandlerResult)) ? DEBUG_ERROR : DEBUG_INFO,
    "LfaVarSubsys LockPolicies: mmi=%r handler=%r\r\n",
    Status,
    HandlerResult
    ));
  return Status;
}

//
// ---- LFA_SAVE_RESTORE_PROTOCOL callbacks ----
//

STATIC
EFI_STATUS
EFIAPI
LfaVarSubsysGetSaveSize (
  IN  LFA_SAVE_RESTORE_PROTOCOL  *This,
  OUT UINTN                      *MaxSize
  )
{
  EFI_STATUS  Status;
  UINTN       VarsSize;
  UINTN       PolicySize;

  *MaxSize = 0;

  VarsSize = 0;
  Status   = ComputeVarsSize (&VarsSize);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "LfaVarSubsys GetSaveSize: ComputeVarsSize: %r\r\n", Status));
    return Status;
  }

  PolicySize = 0;
  Status     = ComputePolicySize (&PolicySize);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "LfaVarSubsys GetSaveSize: ComputePolicySize: %r\r\n", Status));
    // Continue with vars-only — policies may simply not be initialized yet.
    PolicySize = 0;
  }

  *MaxSize = sizeof (LFA_VAR_SUBSYS_HEADER) + VarsSize + PolicySize;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
LfaVarSubsysSave (
  IN  LFA_SAVE_RESTORE_PROTOCOL  *This,
  OUT VOID                       *DataBuf,
  IN  UINTN                      BufSize,
  OUT UINTN                      *DataSize
  )
{
  LFA_VAR_SUBSYS_HEADER  *Hdr;
  EFI_STATUS             Status;
  UINTN                  VarsBytes;
  UINTN                  PolicyBytes;

  *DataSize = 0;
  if (BufSize < sizeof (LFA_VAR_SUBSYS_HEADER)) {
    return EFI_BUFFER_TOO_SMALL;
  }

  Hdr          = (LFA_VAR_SUBSYS_HEADER *)DataBuf;
  Hdr->Magic   = LFA_VAR_SUBSYS_MAGIC;
  Hdr->Version = LFA_VAR_SUBSYS_VERSION;
  ZeroMem (Hdr->Reserved, sizeof (Hdr->Reserved));

  VarsBytes = 0;
  Status    = SaveVars (
                (UINT8 *)DataBuf + sizeof (LFA_VAR_SUBSYS_HEADER),
                BufSize - sizeof (LFA_VAR_SUBSYS_HEADER),
                &VarsBytes
                );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Hdr->VarsSize = (UINT32)VarsBytes;

  PolicyBytes = 0;
  Status      = DumpPolicies (
                  (UINT8 *)DataBuf + sizeof (LFA_VAR_SUBSYS_HEADER) + VarsBytes,
                  BufSize - sizeof (LFA_VAR_SUBSYS_HEADER) - VarsBytes,
                  &PolicyBytes
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "LfaVarSubsys Save: policy dump failed: %r\r\n", Status));
    PolicyBytes = 0;
  }

  Hdr->PolicySize = (UINT32)PolicyBytes;

  // SPLC_STOP fires post-EndOfDxe, where the policy interface is always
  // locked.  Always replay the lock on Restore.
  Hdr->PolicyWasLocked = 1;

  *DataSize = sizeof (LFA_VAR_SUBSYS_HEADER) + VarsBytes + PolicyBytes;
  DEBUG ((
    DEBUG_INFO,
    "LfaVarSubsys Save: total=%u (hdr=%u vars=%u policy=%u)\r\n",
    (UINT32)*DataSize,
    (UINT32)sizeof (LFA_VAR_SUBSYS_HEADER),
    (UINT32)VarsBytes,
    (UINT32)PolicyBytes
    ));
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
LfaVarSubsysRestore (
  IN  LFA_SAVE_RESTORE_PROTOCOL  *This,
  IN  VOID                       *Data,
  IN  UINTN                      DataSize
  )
{
  LFA_VAR_SUBSYS_HEADER  *Hdr;
  UINT8                  *VarBlob;
  UINT8                  *PolicyBlob;

  if (DataSize < sizeof (LFA_VAR_SUBSYS_HEADER)) {
    return EFI_INVALID_PARAMETER;
  }

  Hdr = (LFA_VAR_SUBSYS_HEADER *)Data;
  if ((Hdr->Magic != LFA_VAR_SUBSYS_MAGIC) || (Hdr->Version != LFA_VAR_SUBSYS_VERSION)) {
    DEBUG ((
      DEBUG_ERROR,
      "LfaVarSubsys Restore: bad header (magic=0x%x ver=%u)\r\n",
      Hdr->Magic,
      Hdr->Version
      ));
    return EFI_INVALID_PARAMETER;
  }

  if ((UINTN)sizeof (LFA_VAR_SUBSYS_HEADER) + Hdr->VarsSize + Hdr->PolicySize > DataSize) {
    DEBUG ((DEBUG_ERROR, "LfaVarSubsys Restore: header size overruns payload\r\n"));
    return EFI_INVALID_PARAMETER;
  }

  VarBlob    = (UINT8 *)Data + sizeof (LFA_VAR_SUBSYS_HEADER);
  PolicyBlob = VarBlob + Hdr->VarsSize;

  // Order: variables first (no policy in effect yet on fresh MM init),
  // then policies, then lock.  Sequence is fixed inside this callback —
  // does not rely on framework iteration order.
  RestoreVars (VarBlob, Hdr->VarsSize);
  RestorePolicies (PolicyBlob, Hdr->PolicySize);
  if (Hdr->PolicyWasLocked) {
    LockPolicies ();
  }

  DEBUG ((DEBUG_INFO, "LfaVarSubsys Restore: complete\r\n"));
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
LfaVariableSubsystemMmEntry (
  IN EFI_HANDLE           ImageHandle,
  IN EFI_MM_SYSTEM_TABLE  *MmSystemTable
  )
{
  EFI_STATUS  Status;

  CopyGuid (&mLfaProto.DriverGuid, &gLfaVariableSubsystemGuid);
  mLfaProto.GetSaveSize = LfaVarSubsysGetSaveSize;
  mLfaProto.Save        = LfaVarSubsysSave;
  mLfaProto.Restore     = LfaVarSubsysRestore;

  Status = gMmst->MmInstallProtocolInterface (
                    &mLfaHandle,
                    &gLfaSaveRestoreProtocolGuid,
                    EFI_NATIVE_INTERFACE,
                    &mLfaProto
                    );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "LfaVarSubsys: failed to install LFA proto: %r\r\n", Status));
  } else {
    DEBUG ((DEBUG_INFO, "LfaVarSubsys: installed\r\n"));
  }

  return Status;
}
