/** @file
  StandaloneMM Secure-Interrupt Dispatcher Protocol.

  Installed by the StmmSecureInterruptDispatcher MM driver during the
  MM Core dispatch pass (the driver has no Depex so it runs first).
  Drivers that own a GIC INTID routed to this Secure Partition (via
  the SP manifest's `interrupts = <...>` property) declare a Depex on
  this protocol, locate it in their EntryPoint, and call
  Register(IntId, Handler, Context) once.

  When the SPMC delivers ARM_FID_FFA_INTERRUPT, the entry-point loop
  hands the INTID to Dispatch(), which looks up the registered handler
  and invokes it.  After the handler returns, the loop replies with
  ARM_FID_FFA_WAIT so the SPMC drops priority and EOIs at the GIC.

  The handler is responsible for clearing the source device's
  interrupt-status register (level-triggered devices), reading any
  device-side state, and any device-specific acknowledgement, before
  returning.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef STMM_SECURE_INTERRUPT_H_
#define STMM_SECURE_INTERRUPT_H_

#include <Uefi/UefiBaseType.h>

#define STMM_SECURE_INTERRUPT_PROTOCOL_GUID \
  { 0x3c2f8b14, 0xa7d6, 0x4f59, { 0x9b, 0x21, 0x6d, 0xe4, 0x82, 0x7c, 0x1a, 0x35 } }

typedef struct _STMM_SECURE_INTERRUPT_PROTOCOL STMM_SECURE_INTERRUPT_PROTOCOL;

/**
  Per-INTID handler invoked by the dispatcher.

  @param[in]  IntId    GIC INTID acknowledged by the SPMC.
  @param[in]  Context  Opaque value supplied at Register() time.
**/
typedef
VOID
(EFIAPI *STMM_SECURE_INTR_HANDLER)(
  IN UINTN  IntId,
  IN VOID   *Context
  );

/**
  Register a handler for a specific GIC INTID.

  @param[in]  This     Protocol instance.
  @param[in]  IntId    GIC INTID; must match the manifest entry for this SP.
  @param[in]  Handler  Callback invoked on FFA_INTERRUPT for this INTID.
  @param[in]  Context  Opaque value passed back to the handler. May be NULL.

  @retval EFI_SUCCESS           Handler installed.
  @retval EFI_ALREADY_STARTED   IntId already has a registered handler.
  @retval EFI_OUT_OF_RESOURCES  Registry full.
  @retval EFI_INVALID_PARAMETER Handler is NULL.
**/
typedef
EFI_STATUS
(EFIAPI *STMM_SECURE_INTR_REGISTER)(
  IN STMM_SECURE_INTERRUPT_PROTOCOL  *This,
  IN UINTN                           IntId,
  IN STMM_SECURE_INTR_HANDLER        Handler,
  IN VOID                            *Context  OPTIONAL
  );

/**
  Remove a previously-registered handler.

  @param[in]  This   Protocol instance.
  @param[in]  IntId  GIC INTID to release.

  @retval EFI_SUCCESS    Handler removed.
  @retval EFI_NOT_FOUND  No handler registered for IntId.
**/
typedef
EFI_STATUS
(EFIAPI *STMM_SECURE_INTR_UNREGISTER)(
  IN STMM_SECURE_INTERRUPT_PROTOCOL  *This,
  IN UINTN                           IntId
  );

/**
  Dispatch entry point invoked by the SP entry-point loop on every
  FFA_INTERRUPT.  Walks the registry, invokes the handler matching
  IntId.  If no handler is registered, logs and returns -- the caller
  still replies FFA_WAIT.

  @param[in]  This   Protocol instance.
  @param[in]  IntId  GIC INTID delivered by the SPMC in arg2.
**/
typedef
VOID
(EFIAPI *STMM_SECURE_INTR_DISPATCH)(
  IN STMM_SECURE_INTERRUPT_PROTOCOL  *This,
  IN UINTN                           IntId
  );

struct _STMM_SECURE_INTERRUPT_PROTOCOL {
  STMM_SECURE_INTR_REGISTER      Register;
  STMM_SECURE_INTR_UNREGISTER    Unregister;
  STMM_SECURE_INTR_DISPATCH      Dispatch;
};

extern EFI_GUID  gStmmSecureInterruptProtocolGuid;

#endif // STMM_SECURE_INTERRUPT_H_
