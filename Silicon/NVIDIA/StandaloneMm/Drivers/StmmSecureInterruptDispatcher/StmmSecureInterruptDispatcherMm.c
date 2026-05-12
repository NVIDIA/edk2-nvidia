/** @file
  StandaloneMM secure-interrupt dispatcher MM driver.

  Has no Depex so the MM Core dispatches it first.  Installs
  gStmmSecureInterruptProtocolGuid (Register/Unregister/Dispatch) for
  consumer drivers and for the SP entry-point loop:

   - Consumer drivers Depex on this protocol, locate it from their
     EntryPoint, and call Register(IntId, Handler, Context).

   - The SP entry-point loop (in StandaloneMmEl0EntryPoint) locates
     this protocol once on the first FFA_INTERRUPT, caches it, and
     calls Proto->Dispatch(intid) on every subsequent FFA_INTERRUPT.

  The Dispatch callback runs in the FFA reply path.  The matched
  handler must clear the source device's interrupt-status register
  (level-triggered devices) before returning; otherwise the SPMC's
  EOI re-pends the line.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <PiMm.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MmServicesTableLib.h>
#include <Protocol/StmmSecureInterrupt.h>

//
// Maximum simultaneous secure-interrupt handlers.  Single SP, single
// CPU dispatch, no per-CPU multiplexing -- a small fixed-size table
// avoids any allocation in MM init.
//
#define STMM_INTR_REGISTRY_SIZE  16

typedef struct {
  BOOLEAN                     InUse;
  UINTN                       IntId;
  STMM_SECURE_INTR_HANDLER    Handler;
  VOID                        *Context;
} STMM_INTR_ENTRY;

STATIC STMM_INTR_ENTRY                 mRegistry[STMM_INTR_REGISTRY_SIZE];
STATIC STMM_SECURE_INTERRUPT_PROTOCOL  mProto;
STATIC EFI_HANDLE                      mProtoHandle = NULL;

STATIC
EFI_STATUS
EFIAPI
SecureIntrRegister (
  IN STMM_SECURE_INTERRUPT_PROTOCOL  *This,
  IN UINTN                           IntId,
  IN STMM_SECURE_INTR_HANDLER        Handler,
  IN VOID                            *Context  OPTIONAL
  )
{
  UINTN  Idx;
  UINTN  Free;

  if (Handler == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Free = STMM_INTR_REGISTRY_SIZE;
  for (Idx = 0; Idx < STMM_INTR_REGISTRY_SIZE; Idx++) {
    if (mRegistry[Idx].InUse && (mRegistry[Idx].IntId == IntId)) {
      return EFI_ALREADY_STARTED;
    }

    if (!mRegistry[Idx].InUse && (Free == STMM_INTR_REGISTRY_SIZE)) {
      Free = Idx;
    }
  }

  if (Free == STMM_INTR_REGISTRY_SIZE) {
    return EFI_OUT_OF_RESOURCES;
  }

  mRegistry[Free].InUse   = TRUE;
  mRegistry[Free].IntId   = IntId;
  mRegistry[Free].Handler = Handler;
  mRegistry[Free].Context = Context;

  DEBUG ((DEBUG_INFO, "StmmSecureIntr: registered intid=%u\n", (UINT32)IntId));
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
SecureIntrUnregister (
  IN STMM_SECURE_INTERRUPT_PROTOCOL  *This,
  IN UINTN                           IntId
  )
{
  UINTN  Idx;

  for (Idx = 0; Idx < STMM_INTR_REGISTRY_SIZE; Idx++) {
    if (mRegistry[Idx].InUse && (mRegistry[Idx].IntId == IntId)) {
      ZeroMem (&mRegistry[Idx], sizeof (mRegistry[Idx]));
      DEBUG ((DEBUG_INFO, "StmmSecureIntr: unregistered intid=%u\n", (UINT32)IntId));
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

STATIC
VOID
EFIAPI
SecureIntrDispatch (
  IN STMM_SECURE_INTERRUPT_PROTOCOL  *This,
  IN UINTN                           IntId
  )
{
  UINTN  Idx;

  for (Idx = 0; Idx < STMM_INTR_REGISTRY_SIZE; Idx++) {
    if (mRegistry[Idx].InUse && (mRegistry[Idx].IntId == IntId)) {
      mRegistry[Idx].Handler (IntId, mRegistry[Idx].Context);
      return;
    }
  }

  DEBUG ((DEBUG_WARN, "StmmSecureIntr: no handler for intid=%u\n", (UINT32)IntId));
}

EFI_STATUS
EFIAPI
StmmSecureInterruptDispatcherMmInitialize (
  IN EFI_HANDLE           ImageHandle,
  IN EFI_MM_SYSTEM_TABLE  *MmSystemTable
  )
{
  ZeroMem (mRegistry, sizeof (mRegistry));
  mProto.Register   = SecureIntrRegister;
  mProto.Unregister = SecureIntrUnregister;
  mProto.Dispatch   = SecureIntrDispatch;

  return gMmst->MmInstallProtocolInterface (
                  &mProtoHandle,
                  &gStmmSecureInterruptProtocolGuid,
                  EFI_NATIVE_INTERFACE,
                  &mProto
                  );
}
