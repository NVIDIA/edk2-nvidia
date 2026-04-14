/** @file

  PrmMmCommunicate Driver.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <PiDxe.h>
#include <Uefi.h>
#include <Library/ArmFfaLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/StMmDxeGetBuffersLib.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Protocol/MmCommunication2.h>

STATIC UINT64      PrmNsBufBase;
STATIC UINT32      PrmNsBufSize;
STATIC EFI_HANDLE  mMmPrmCommunicateHandle;
STATIC UINT16      StmmPartId;
STATIC EFI_EVENT   mVirtualAddressChangeEvent;

/**
  Convert physical PRM NS buffer address to virtual on SetVirtualAddressMap.

  @param[in] Event    The event that was signaled.
  @param[in] Context  Unused.
**/
STATIC
VOID
EFIAPI
NotifyChangeVirtualAddress (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  EFI_STATUS  Status;

  if (PrmNsBufBase != 0) {
    Status = gRT->ConvertPointer (
                    EFI_OPTIONAL_PTR,
                    (VOID **)&PrmNsBufBase
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_ERROR,
        "%a:Unable to convert PRM runtime pointer. Status:0x%r\n",
        __FUNCTION__,
        Status
        ));
      PrmNsBufBase = 0;
      PrmNsBufSize = 0;
    }
  }
}

/**
  EFI_MM_COMMUNICATION2_PROTOCOL.Communicate() implementation for the PRM path.

  Copies the caller's comm buffer into the dedicated PRM NS shared buffer,
  sends a DIRECT_REQ2 to StMM under gNVIDIAPrmFfaServiceGuid, then copies
  the MM response back to the caller.

  @param[in]      This               Protocol instance.
  @param[in,out]  CommBufferPhysical Physical address of the comm buffer.
  @param[in,out]  CommBufferVirtual  Virtual address of the comm buffer.
  @param[in,out]  CommSize           On input, size of the buffer. On output,
                                     size of the data returned by MM.

  @retval EFI_SUCCESS            Communication succeeded.
  @retval EFI_INVALID_PARAMETER  Invalid buffer or size.
  @retval EFI_BAD_BUFFER_SIZE    Buffer too large or MessageLength zero.
  @retval other                  ArmFfaLibMsgSendDirectReq2 failure.
**/
STATIC
EFI_STATUS
EFIAPI
PrmMmCommunicate (
  IN CONST EFI_MM_COMMUNICATION2_PROTOCOL  *This,
  IN OUT VOID                              *CommBufferPhysical,
  IN OUT VOID                              *CommBufferVirtual,
  IN OUT UINTN                             *CommSize OPTIONAL
  )
{
  EFI_MM_COMMUNICATE_HEADER  *CommunicateHeader;
  EFI_STATUS                 Status;
  UINTN                      BufferSize;
  UINTN                      HeaderOverhead;
  UINTN                      ResponseOverhead;
  DIRECT_MSG_ARGS            DirectMsgArgs;

  if ((CommBufferVirtual == NULL) || (CommBufferPhysical == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: NULL buffer\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  Status            = EFI_SUCCESS;
  CommunicateHeader = CommBufferVirtual;

  HeaderOverhead = sizeof (CommunicateHeader->HeaderGuid) +
                   sizeof (CommunicateHeader->MessageLength);

  if (CommunicateHeader->MessageLength > (MAX_UINTN - HeaderOverhead)) {
    Status = EFI_INVALID_PARAMETER;
    goto ExitPrmMmCommunicate;
  }

  BufferSize = CommunicateHeader->MessageLength + HeaderOverhead;

  // If CommSize is not omitted, perform size inspection before proceeding.
  if (CommSize != NULL) {
    if ((*CommSize == 0) ||
        (*CommSize > PrmNsBufSize))
    {
      *CommSize = PrmNsBufSize;
      Status    = EFI_BAD_BUFFER_SIZE;
      goto ExitPrmMmCommunicate;
    }

    //
    // CommSize should cover at least MessageLength + sizeof (EFI_MM_COMMUNICATE_HEADER);
    //
    if (*CommSize < BufferSize) {
      Status = EFI_INVALID_PARAMETER;
      goto ExitPrmMmCommunicate;
    }
  }

  if ((CommunicateHeader->MessageLength == 0) ||
      (BufferSize > PrmNsBufSize))
  {
    CommunicateHeader->MessageLength = PrmNsBufSize -
                                       sizeof (CommunicateHeader->HeaderGuid) -
                                       sizeof (CommunicateHeader->MessageLength);
    Status = EFI_BAD_BUFFER_SIZE;
    goto ExitPrmMmCommunicate;
  }

  // Copy Communication Payload
  CopyMem ((VOID *)PrmNsBufBase, CommBufferVirtual, BufferSize);
  ZeroMem (&DirectMsgArgs, sizeof (DIRECT_MSG_ARGS));
  Status = ArmFfaLibMsgSendDirectReq2 (StmmPartId, &gNVIDIAPrmFfaServiceGuid, &DirectMsgArgs);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to send FFA Direct Msg Request 2 %r\n", __FUNCTION__, Status));
    goto ExitPrmMmCommunicate;
  }

  if (EFI_ERROR ((EFI_STATUS)DirectMsgArgs.Arg0)) {
    Status = (EFI_STATUS)DirectMsgArgs.Arg0;
    DEBUG ((DEBUG_ERROR, "%a: PRM service returned error %r\n", __FUNCTION__, Status));
    goto ExitPrmMmCommunicate;
  }

  CommunicateHeader = (EFI_MM_COMMUNICATE_HEADER *)PrmNsBufBase;

  ResponseOverhead = sizeof (CommunicateHeader->HeaderGuid) +
                     sizeof (CommunicateHeader->MessageLength);

  if (CommunicateHeader->MessageLength > (MAX_UINTN - ResponseOverhead)) {
    Status = EFI_DEVICE_ERROR;
    goto ExitPrmMmCommunicate;
  }

  BufferSize = CommunicateHeader->MessageLength + ResponseOverhead;
  if (BufferSize > PrmNsBufSize) {
    Status = EFI_DEVICE_ERROR;
    goto ExitPrmMmCommunicate;
  }

  if ((CommSize != NULL) && (BufferSize > *CommSize)) {
    *CommSize = BufferSize;
    Status    = EFI_BAD_BUFFER_SIZE;
    goto ExitPrmMmCommunicate;
  }

  ZeroMem (CommBufferVirtual, BufferSize);
  CopyMem (
    CommBufferVirtual,
    (VOID *)PrmNsBufBase,
    BufferSize
    );

  if (CommSize != NULL) {
    *CommSize = BufferSize;
  }

ExitPrmMmCommunicate:
  return Status;
}

STATIC EFI_MM_COMMUNICATION2_PROTOCOL  mMmPrmCommunication2 = {
  PrmMmCommunicate
};

/**
  Entry point for PrmMmCommunicate FFA Dxe.

  @param[in] ImageHandle    The firmware allocated handle for the EFI image.
  @param[in] SystemTable    A pointer to the EFI System Table.

  @retval EFI_SUCCESS       The entry point is executed successfully.
  @retval other             Some error occurred when executing this entry point.
**/
EFI_STATUS
EFIAPI
PrmMmCommunicateFfaDxeInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  Status = StMmDxeGetBuffer (GET_MM_PRM_BUFFER_FID, &PrmNsBufBase, &PrmNsBufSize);
  if (EFI_ERROR (Status)) {
    if (Status == EFI_UNSUPPORTED) {
      // PRM NS buffer is not allocated on this platform — skip protocol installation
      // but do not propagate the error since PRM support is optional.
      DEBUG ((DEBUG_WARN, "%a: PRM NS Buffer not available, skipping protocol installation\n", __FUNCTION__));
      Status = EFI_SUCCESS;
    } else {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get PRM NS Buffer %r\n", __FUNCTION__, Status));
    }

    goto ExitPrmMmCommunicateFfaDxeInitialize;
  }

  Status = GetStmmPartId (&StmmPartId);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get StMM Partition Id.%r\n", __FUNCTION__, Status));
    goto ExitPrmMmCommunicateFfaDxeInitialize;
  }

  Status = gDS->SetMemorySpaceAttributes (
                  PrmNsBufBase,
                  PrmNsBufSize,
                  EFI_MEMORY_UC | EFI_MEMORY_RUNTIME
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Failed to set RUNTIME attribute on PRM NS buffer 0x%lx:%u %r\n",
      __FUNCTION__,
      PrmNsBufBase,
      PrmNsBufSize,
      Status
      ));
    goto ExitPrmMmCommunicateFfaDxeInitialize;
  }

  DEBUG ((DEBUG_INFO, "%a: PRM Buf 0x%lx:%u StmmId 0x%x\n", __FUNCTION__, PrmNsBufBase, PrmNsBufSize, StmmPartId));

  Status = gBS->InstallProtocolInterface (
                  &mMmPrmCommunicateHandle,
                  &gNVIDIAMmPrmCommunication2ProtocolGuid,
                  EFI_NATIVE_INTERFACE,
                  &mMmPrmCommunication2
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Failed to install MM-PRM communication protocol %r\n",
      __FUNCTION__,
      Status
      ));
    goto ExitPrmMmCommunicateFfaDxeInitialize;
  }

  Status = gBS->CreateEvent (
                  EVT_SIGNAL_VIRTUAL_ADDRESS_CHANGE,
                  TPL_NOTIFY,
                  NotifyChangeVirtualAddress,
                  NULL,
                  &mVirtualAddressChangeEvent
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to create virtual address change event %r\n", __FUNCTION__, Status));
    gBS->UninstallProtocolInterface (
           mMmPrmCommunicateHandle,
           &gNVIDIAMmPrmCommunication2ProtocolGuid,
           &mMmPrmCommunication2
           );
    goto ExitPrmMmCommunicateFfaDxeInitialize;
  }

ExitPrmMmCommunicateFfaDxeInitialize:
  return Status;
}
