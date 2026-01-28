/** @file

  PSC Mailbox Driver for Standalone MM

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi/UefiBaseType.h>
#include <Library/MmServicesTableLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/NVIDIADebugLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/StandaloneMmOpteeDeviceMem.h>
#include <Library/TimerLib.h>
#include <Protocol/PscMailbox.h>
#include <T410/T410Definitions.h>

#define PSC_MAILBOX_OFFSET_CHANNEL_ID   0x0000
#define PSC_MAILBOX_OFFSET_EXT_CONTROL  0x0004
#define PSC_MAILBOX_OFFSET_PSC_CONTROL  0x0008
#define PSC_MAILBOX_OFFSET_MUTEX        0x000c
#define PSC_MAILBOX_OFFSET_IN_0         0x0800
#define PSC_MAILBOX_OFFSET_OUT_0        0x1000
#define PSC_MAILBOX_OFFSET_IN_OUT_MAX   16

#define PSC_MAILBOX_CHANNEL_ID_START_BIT  0
#define PSC_MAILBOX_CHANNEL_ID_END_BIT    4
#define PSC_MAILBOX_CHANNEL_ID_GP2        15

#define PSC_MAILBOX_EXT_CONTROL_MBOX_IN_VALID_BIT     0
#define PSC_MAILBOX_EXT_CONTROL_MBOX_OUT_DONE_BIT     4
#define PSC_MAILBOX_EXT_CONTROL_MBOX_LIC_INTR_EN_BIT  8

#define PSC_MAILBOX_PSC_CONTROL_MBOX_OUT_VALID_BIT  0
#define PSC_MAILBOX_PSC_CONTROL_MBOX_IN_DONE_BIT    4

#define PSC_MAILBOX_MUTEX_ACQUIRE_BIT      0
#define PSC_MAILBOX_MUTEX_RELEASE_BIT      4
#define PSC_MAILBOX_MUTEX_STATE_BIT        16
#define PSC_MAILBOX_MUTEX_OWNER_START_BIT  20
#define PSC_MAILBOX_MUTEX_OWNER_END_BIT    23

#define PSC_MAILBOX_MUTEX_STATE_MASK  0x00010000
#define PSC_MAILBOX_MUTEX_OWNER_MASK  0x00f00000

#define PSC_MAILBOX_MUTEX_STATE_ACQUIRED  1
#define PSC_MAILBOX_MUTEX_STATE_RELEASED  0
#define PSC_MAILBOX_MUTEX_MY_OWNER        1

#define PSC_MAILBOX_MUTEX_ACQUIRE_TIMEOUT_MS  (10 * 1000)
#define PSC_MAILBOX_MUTEX_RELEASE_TIMEOUT_MS  10

#define PSC_US_PER_MS          1000
#define PSC_MAILBOX_SIGNATURE  SIGNATURE_32('P','S','C','M')

typedef struct {
  UINT32                         Signature;
  NVIDIA_PSC_MAILBOX_PROTOCOL    Protocol;
  EFI_PHYSICAL_ADDRESS           BaseAddress;
  BOOLEAN                        MutexAcquired;
  UINT32                         Socket;
} PSC_MAILBOX_PRIVATE_DATA;

/**
  Acquire the PSC mailbox hardware mutex so the caller can send a command.

  @param[in]  Private  Private data for the PSC mailbox instance.

  @retval EFI_SUCCESS      Mutex acquired.
  @retval EFI_NOT_READY    Mutex was not released, or timeout acquiring mutex.
  @retval EFI_UNSUPPORTED  Mutex already held.
**/
EFI_STATUS
EFIAPI
PscMailboxMutexAcquire (
  IN PSC_MAILBOX_PRIVATE_DATA  *Private
  )
{
  UINTN   Address;
  UINT32  MutexState;
  UINTN   TimeoutMs;

  Address = (UINTN)Private->BaseAddress + PSC_MAILBOX_OFFSET_MUTEX;

  NV_ASSERT_RETURN (!Private->MutexAcquired, return EFI_UNSUPPORTED, "%a: mutex %u already held\n", __FUNCTION__, Private->Socket);

  MmioBitFieldWrite32 (Address, PSC_MAILBOX_MUTEX_ACQUIRE_BIT, PSC_MAILBOX_MUTEX_ACQUIRE_BIT, 1);

  TimeoutMs = PSC_MAILBOX_MUTEX_ACQUIRE_TIMEOUT_MS;
  while (TimeoutMs > 0) {
    MutexState  = MmioRead32 (Address);
    MutexState &= (PSC_MAILBOX_MUTEX_STATE_MASK | PSC_MAILBOX_MUTEX_OWNER_MASK);
    if (MutexState == ((PSC_MAILBOX_MUTEX_STATE_ACQUIRED << PSC_MAILBOX_MUTEX_STATE_BIT) |
                       (PSC_MAILBOX_MUTEX_MY_OWNER << PSC_MAILBOX_MUTEX_OWNER_START_BIT)))
    {
      break;
    }

    TimeoutMs--;
    MicroSecondDelay (PSC_US_PER_MS);
  }

  NV_ASSERT_RETURN (TimeoutMs != 0, return EFI_NOT_READY, "%a: timeout acquiring mutex, state=0x%x\n", __FUNCTION__, MutexState);

  DEBUG ((DEBUG_INFO, "%a: mutex %u acquired after %u ms\n", __FUNCTION__, Private->Socket, PSC_MAILBOX_MUTEX_ACQUIRE_TIMEOUT_MS - TimeoutMs));
  if (TimeoutMs < PSC_MAILBOX_MUTEX_ACQUIRE_TIMEOUT_MS/2) {
    DEBUG ((DEBUG_WARN, "%a: WARNING mutex %u acquired took %u ms out of %u ms\n", __FUNCTION__, Private->Socket, PSC_MAILBOX_MUTEX_ACQUIRE_TIMEOUT_MS - TimeoutMs, PSC_MAILBOX_MUTEX_ACQUIRE_TIMEOUT_MS));
  }

  Private->MutexAcquired = TRUE;

  return EFI_SUCCESS;
}

/**
  Release the PSC mailbox hardware mutex after command and response are done.

  @param[in]  Private  Private data for the PSC mailbox instance.

  @retval EFI_SUCCESS      Mutex released, or was not held.
  @retval EFI_DEVICE_ERROR Mutex still held after release attempt.
  @retval EFI_UNSUPPORTED  Mutex already released.
**/
EFI_STATUS
EFIAPI
PscMailboxMutexRelease (
  IN PSC_MAILBOX_PRIVATE_DATA  *Private
  )
{
  UINTN   Address;
  UINT32  MutexState;
  UINTN   TimeoutMs;

  NV_ASSERT_RETURN (Private->MutexAcquired, return EFI_UNSUPPORTED, "%a: mutex %u not held\n", __FUNCTION__, Private->Socket);

  Address = (UINTN)Private->BaseAddress + PSC_MAILBOX_OFFSET_MUTEX;
  MmioBitFieldWrite32 (Address, PSC_MAILBOX_MUTEX_RELEASE_BIT, PSC_MAILBOX_MUTEX_RELEASE_BIT, 1);

  // check and trace release status, but this is not part of the required handshake
  TimeoutMs = PSC_MAILBOX_MUTEX_RELEASE_TIMEOUT_MS;
  while (TimeoutMs > 0) {
    MutexState = MmioBitFieldRead32 (Address, PSC_MAILBOX_MUTEX_STATE_BIT, PSC_MAILBOX_MUTEX_STATE_BIT);
    if (MutexState == PSC_MAILBOX_MUTEX_STATE_RELEASED) {
      break;
    }

    TimeoutMs--;
    MicroSecondDelay (PSC_US_PER_MS);
  }

  if (TimeoutMs == 0) {
    DEBUG ((DEBUG_ERROR, "%a: mutex %u state not updated after release\n", __FUNCTION__, Private->Socket));
  }

  DEBUG ((DEBUG_INFO, "%a: mutex %u state after %u ms: 0x%x\n", __FUNCTION__, Private->Socket, PSC_MAILBOX_MUTEX_RELEASE_TIMEOUT_MS - TimeoutMs, MutexState));

  Private->MutexAcquired = FALSE;

  return EFI_SUCCESS;
}

// NVIDIA_PSC_MAILBOX_PROTOCOL.DoCommand
STATIC
EFI_STATUS
EFIAPI
PscMailboxDoCommand (
  IN  NVIDIA_PSC_MAILBOX_PROTOCOL  *This,
  IN  UINTN                        TimeoutMs,
  IN  CONST PSC_MAILBOX_COMMAND    *Command,
  IN  UINTN                        CommandSize,
  OUT PSC_MAILBOX_RESPONSE         *Response,
  IN  UINTN                        ResponseSize
  )
{
  PSC_MAILBOX_PRIVATE_DATA  *Private;
  UINT32                    *Data;
  UINTN                     Address;
  UINT32                    MboxOutValid;
  UINT32                    MboxInValid;
  UINT32                    ChannelId;
  UINT32                    Value;
  UINTN                     Remaining;
  EFI_STATUS                Status;
  UINTN                     OriginalTimeoutMs = TimeoutMs;

  if ((This == NULL) || (TimeoutMs == 0) ||
      (Command == NULL) || (CommandSize == 0) ||
      (CommandSize > sizeof (PSC_MAILBOX_COMMAND)) ||
      ((CommandSize % sizeof (UINT32)) != 0) ||
      (Response == NULL) || (ResponseSize == 0) ||
      (ResponseSize > sizeof (PSC_MAILBOX_RESPONSE)) ||
      ((ResponseSize % sizeof (UINT32)) != 0))
  {
    DEBUG ((DEBUG_ERROR, "%a: invalid This 0x%p Command 0x%p CommandSize %u Response 0x%p ResponseSize %u TimeoutMs %u\n", __FUNCTION__, This, Command, CommandSize, Response, ResponseSize, TimeoutMs));
    return EFI_INVALID_PARAMETER;
  }

  Private = CR (This, PSC_MAILBOX_PRIVATE_DATA, Protocol, PSC_MAILBOX_SIGNATURE);

  DEBUG ((DEBUG_INFO, "%a: %u command 0x%x (%.*a) CommandSize: %u ResponseSize: %u\n", __FUNCTION__, Private->Socket, Command->Raw.Command, sizeof (Command->Raw.Command), &Command->Raw.Command, CommandSize, ResponseSize));

  if (PscMailboxMutexAcquire (Private) != EFI_SUCCESS) {
    DEBUG ((DEBUG_ERROR, "%a: %u AcquireMutex failed\n", __FUNCTION__, Private->Socket));
    return EFI_NOT_READY;
  }

  // Verify channel ID and initialize EXT_CONTROL register
  Status    = EFI_DEVICE_ERROR;
  ChannelId = MmioBitFieldRead32 (Private->BaseAddress + PSC_MAILBOX_OFFSET_CHANNEL_ID, PSC_MAILBOX_CHANNEL_ID_START_BIT, PSC_MAILBOX_CHANNEL_ID_END_BIT);
  NV_ASSERT_RETURN (ChannelId == PSC_MAILBOX_CHANNEL_ID_GP2, goto Done, "%a: %u invalid channel ID: 0x%x\n", __FUNCTION__, Private->Socket, ChannelId);
  MmioBitFieldWrite32 (Private->BaseAddress + PSC_MAILBOX_OFFSET_EXT_CONTROL, PSC_MAILBOX_EXT_CONTROL_MBOX_LIC_INTR_EN_BIT, PSC_MAILBOX_EXT_CONTROL_MBOX_LIC_INTR_EN_BIT, 0);
  MmioBitFieldWrite32 (Private->BaseAddress + PSC_MAILBOX_OFFSET_EXT_CONTROL, PSC_MAILBOX_EXT_CONTROL_MBOX_OUT_DONE_BIT, PSC_MAILBOX_EXT_CONTROL_MBOX_OUT_DONE_BIT, 1);

  // Write command to mailbox in registers
  Data    = (UINT32 *)Command;
  Address = Private->BaseAddress + PSC_MAILBOX_OFFSET_IN_0;
  while (CommandSize > 0) {
    MmioWrite32 (Address, *Data++);
    Address     += sizeof (UINT32);
    CommandSize -= sizeof (UINT32);
  }

  // set IN_VALID bit and ensure OUT_DONE bit is cleared
  Value  = MmioRead32 (Private->BaseAddress + PSC_MAILBOX_OFFSET_EXT_CONTROL);
  Value &= ~(1 << PSC_MAILBOX_EXT_CONTROL_MBOX_OUT_DONE_BIT);
  Value |= (1 << PSC_MAILBOX_EXT_CONTROL_MBOX_IN_VALID_BIT);
  MmioWrite32 (Private->BaseAddress + PSC_MAILBOX_OFFSET_EXT_CONTROL, Value);
  MicroSecondDelay (PSC_US_PER_MS);

  // Poll for completion (mbox out registers valid bit set and mbox in registers valid bit clear)
  MboxOutValid = 0;
  MboxInValid  = 1;
  Status       = EFI_TIMEOUT;
  DEBUG ((DEBUG_INFO, "%a: %u after cmd PSC ctrl data: 0x%x\n", __FUNCTION__, Private->Socket, MmioRead32 (Private->BaseAddress + PSC_MAILBOX_OFFSET_PSC_CONTROL)));
  while (TimeoutMs > 0) {
    MboxInValid = MmioBitFieldRead32 (
                    Private->BaseAddress + PSC_MAILBOX_OFFSET_EXT_CONTROL,
                    PSC_MAILBOX_EXT_CONTROL_MBOX_IN_VALID_BIT,
                    PSC_MAILBOX_EXT_CONTROL_MBOX_IN_VALID_BIT
                    );
    MboxOutValid = MmioBitFieldRead32 (
                     Private->BaseAddress + PSC_MAILBOX_OFFSET_PSC_CONTROL,
                     PSC_MAILBOX_PSC_CONTROL_MBOX_OUT_VALID_BIT,
                     PSC_MAILBOX_PSC_CONTROL_MBOX_OUT_VALID_BIT
                     );
    if (MboxOutValid && !MboxInValid) {
      break;
    }

    TimeoutMs--;
    MicroSecondDelay (PSC_US_PER_MS);
  }

  NV_ASSERT_RETURN ((MboxOutValid && !MboxInValid), goto Done, "%a: %u timeout waiting for response in=%u out=%u\n", __FUNCTION__, Private->Socket, MboxInValid, MboxOutValid);

  DEBUG ((DEBUG_INFO, "%a: %u mbox out valid after %u ms\n", __FUNCTION__, Private->Socket, OriginalTimeoutMs - TimeoutMs));
  if (TimeoutMs < OriginalTimeoutMs/2) {
    DEBUG ((DEBUG_WARN, "%a: WARNING %u mbox out valid took %u ms out of %u ms\n", __FUNCTION__, Private->Socket, OriginalTimeoutMs - TimeoutMs, OriginalTimeoutMs));
  }

  // Read response from mailbox out registers
  Status    = EFI_SUCCESS;
  Data      = (UINT32 *)Response;
  Address   = Private->BaseAddress + PSC_MAILBOX_OFFSET_OUT_0;
  Remaining = ResponseSize;
  while (Remaining > 0) {
    *Data++    = MmioRead32 (Address);
    Address   += sizeof (UINT32);
    Remaining -= sizeof (UINT32);
  }

  MmioBitFieldWrite32 (Private->BaseAddress + PSC_MAILBOX_OFFSET_EXT_CONTROL, PSC_MAILBOX_EXT_CONTROL_MBOX_OUT_DONE_BIT, PSC_MAILBOX_EXT_CONTROL_MBOX_OUT_DONE_BIT, 1);

Done:
  PscMailboxMutexRelease (Private);

  DEBUG ((DEBUG_INFO, "%a: %u command 0x%x (%.*a) complete: %r\n", __FUNCTION__, Private->Socket, Command->Raw.Command, sizeof (Command->Raw.Command), &Command->Raw.Command, Status));

  return Status;
}

/**
  Driver entry point - install the PSC Mailbox protocol.

  Locates the PSC mailbox device regions (psc-mbox15) via GetDeviceTypeRegions,
  allocates private data for each region, and installs one NVIDIA PSC Mailbox
  protocol instance per region on separate handles.

  @param[in]  ImageHandle    Image handle for this driver.
  @param[in]  MmSystemTable  MM system table.

  @retval EFI_SUCCESS             At least one protocol installed.
  @retval EFI_INVALID_PARAMETER   Device regions not found or invalid.
  @retval EFI_OUT_OF_RESOURCES    Memory allocation failed.
  @retval EFI_DEVICE_ERROR        Failed to install protocol.
**/
EFI_STATUS
EFIAPI
PscMailboxStMmInitialize (
  IN EFI_HANDLE           ImageHandle,
  IN EFI_MM_SYSTEM_TABLE  *MmSystemTable
  )
{
  EFI_STATUS                Status;
  PSC_MAILBOX_PRIVATE_DATA  *PrivateArray = NULL;
  EFI_MM_DEVICE_REGION      *Regions      = NULL;
  EFI_HANDLE                *Handles      = NULL;
  UINT32                    *SockNumArray = NULL;
  UINT32                    NumRegions;
  UINT32                    Index;
  PSC_MAILBOX_PRIVATE_DATA  *Private;

  Status = GetDeviceTypeRegions ("psc-mbox15", &Regions, &NumRegions);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: psc-mbox15 regions failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

  DEBUG ((DEBUG_INFO, "%a: found %u psc-mbox15 region(s)\n", __FUNCTION__, NumRegions));

  if ((NumRegions == 0) || (NumRegions > T410_MAX_SOCKETS)) {
    DEBUG ((DEBUG_ERROR, "%a: invalid NumRegions %u\n", __FUNCTION__, NumRegions));
    Status = EFI_INVALID_PARAMETER;
    goto Done;
  }

  PrivateArray = AllocateZeroPool (NumRegions * sizeof (PSC_MAILBOX_PRIVATE_DATA));
  if (PrivateArray == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: alloc PrivateArray failed\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto Done;
  }

  Handles = AllocateZeroPool (NumRegions * sizeof (EFI_HANDLE));
  if (Handles == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: alloc Handles failed\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto Done;
  }

  SockNumArray = AllocateZeroPool (NumRegions * sizeof (UINT32));
  if (SockNumArray == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: alloc SockNumArray failed\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto Done;
  }

  for (Index = 0; Index < NumRegions; Index++) {
    SockNumArray[Index] = GetDeviceSocketNum (Regions[Index].DeviceRegionName);
    if (SockNumArray[Index] >= T410_MAX_SOCKETS) {
      DEBUG ((DEBUG_ERROR, "%a: invalid socket %u for region %u\n", __FUNCTION__, SockNumArray[Index], Index));
      Status = EFI_INVALID_PARAMETER;
      goto Rollback;
    }

    Private                     = &PrivateArray[Index];
    Private->Signature          = PSC_MAILBOX_SIGNATURE;
    Private->Protocol.DoCommand = PscMailboxDoCommand;
    Private->BaseAddress        = Regions[Index].DeviceRegionStart;
    Private->Socket             = SockNumArray[Index];

    DEBUG ((DEBUG_INFO, "%a: %u region %u mb15 address: 0x%lx\n", __FUNCTION__, Private->Socket, Index, Private->BaseAddress));

    Handles[Index] = NULL;
    Status         = gMmst->MmInstallProtocolInterface (
                              &Handles[Index],
                              &gNVIDIAPscMailboxProtocolGuid,
                              EFI_NATIVE_INTERFACE,
                              &Private->Protocol
                              );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to install %u PscMailbox protocol for region %u: %r\n", __FUNCTION__, Private->Socket, Index, Status));
      goto Rollback;
    }

    DEBUG ((DEBUG_INFO, "%a: installed %u PscMailbox protocol for region %u\n", __FUNCTION__, Private->Socket, Index));

    Status = gMmst->MmInstallProtocolInterface (
                      &Handles[Index],
                      &gNVIDIASocketIdProtocolGuid,
                      EFI_NATIVE_INTERFACE,
                      &SockNumArray[Index]
                      );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to install SocketId protocol for %u region %u: %r\n", __FUNCTION__, Private->Socket, Index, Status));
      goto Rollback;
    }

    DEBUG ((DEBUG_INFO, "%a: installed SocketId protocol for region %u (socket %u)\n", __FUNCTION__, Index, SockNumArray[Index]));
  }

  DEBUG ((DEBUG_INFO, "%a: installed PSC Mailbox and SocketId on %u handle(s)\n", __FUNCTION__, NumRegions));
  Status = EFI_SUCCESS;
  goto Done;

Rollback:
  for (Index = 0; Index < NumRegions; Index++) {
    if (Handles[Index] != NULL) {
      gMmst->MmUninstallProtocolInterface (
               Handles[Index],
               &gNVIDIASocketIdProtocolGuid,
               &SockNumArray[Index]
               );
      gMmst->MmUninstallProtocolInterface (
               Handles[Index],
               &gNVIDIAPscMailboxProtocolGuid,
               &PrivateArray[Index].Protocol
               );
    }
  }

Done:
  ASSERT_EFI_ERROR (Status);
  if (EFI_ERROR (Status)) {
    if (SockNumArray != NULL) {
      FreePool (SockNumArray);
    }

    if (PrivateArray != NULL) {
      FreePool (PrivateArray);
    }
  }

  if (Handles != NULL) {
    FreePool (Handles);
  }

  if (Regions != NULL) {
    FreePool (Regions);
  }

  return Status;
}
