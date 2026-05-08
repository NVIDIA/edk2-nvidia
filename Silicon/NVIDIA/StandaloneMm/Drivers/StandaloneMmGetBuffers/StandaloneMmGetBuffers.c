/** @file

  MM driver to get buffers from the Standalone MM SP.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include "Uefi/UefiBaseType.h"
#include <Library/MmServicesTableLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/DebugLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/StandaloneMmOpteeDeviceMem.h>
#include <Library/ArmStandaloneMmCoreEntryPoint.h>
#include <Protocol/MmCommunication.h>
#include <Guid/MmramMemoryReserve.h>
#include <Library/HobLib.h>

/**
 * Get the NS Buffer FID handler.
 *
 * @param[out] BufferBase   The base address of the NS Buffer.
 * @param[out] BufferSize   The size of the NS Buffer.
 *
 * @retval EFI_SUCCESS     If the NS Buffer is successfully retrieved.
 * @retval EFI_UNSUPPORTED If the NS Buffer is not allocated.
 */
STATIC
EFI_STATUS
GetBufferFidHandler (
  IN  EFI_GUID  *Guid,
  OUT UINT64    *BufferBase,
  OUT UINT64    *BufferSize
  )
{
  EFI_STATUS            Status;
  EFI_MMRAM_DESCRIPTOR  *NsCommBuff;
  EFI_HOB_GUID_TYPE     *GuidHob;

  GuidHob = GetFirstGuidHob (Guid);
  if (GuidHob == NULL) {
    DEBUG ((DEBUG_ERROR, "%a:%d: Failed to get NS Buffer Guid\n", __FUNCTION__, __LINE__));
    Status = EFI_UNSUPPORTED;
    goto ExitGetNsBufferFidHandler;
  }

  NsCommBuff = (EFI_MMRAM_DESCRIPTOR *)GET_GUID_HOB_DATA (GuidHob);
  if (NsCommBuff == NULL) {
    DEBUG ((DEBUG_ERROR, "%a:%d: Failed to get NS Buffer Data\n", __FUNCTION__, __LINE__));
    Status = EFI_UNSUPPORTED;
    goto ExitGetNsBufferFidHandler;
  }

  if ((NsCommBuff->PhysicalSize == 0) || (NsCommBuff->PhysicalStart == 0)) {
    DEBUG ((DEBUG_ERROR, "%a:%d: NS Buffer is not allocated\n", __FUNCTION__, __LINE__));
    Status = EFI_UNSUPPORTED;
    goto ExitGetNsBufferFidHandler;
  }

  *BufferBase = NsCommBuff->PhysicalStart;
  *BufferSize = NsCommBuff->PhysicalSize;
  Status      = EFI_SUCCESS;
ExitGetNsBufferFidHandler:
  return Status;
}

/**
 * Get the S Buffer FID handler.
 *
 * @param[out] BufferBase   The base address of the S Buffer.
 * @param[out] BufferSize   The size of the S Buffer.
 *
 * @retval EFI_SUCCESS     If the S Buffer is successfully retrieved.
 * @retval EFI_UNSUPPORTED If the S Buffer is not allocated.
 */
STATIC
EFI_STATUS
GetSBufferFidHandler (
  OUT UINT64  *BufferBase,
  OUT UINT64  *BufferSize
  )
{
  EFI_STATUS                      Status;
  EFI_HOB_GUID_TYPE               *GuidHob;
  EFI_MMRAM_HOB_DESCRIPTOR_BLOCK  *MmramRangesHob;
  EFI_MMRAM_DESCRIPTOR            *SCommBuff;

  GuidHob = GetFirstGuidHob (&gEfiMmPeiMmramMemoryReserveGuid);
  if (GuidHob == NULL) {
    DEBUG ((DEBUG_ERROR, "%a:%d: Failed to get S Buffer Guid\n", __FUNCTION__, __LINE__));
    Status = EFI_UNSUPPORTED;
    goto ExitGetSBufferFidHandler;
  }

  MmramRangesHob = GET_GUID_HOB_DATA (GuidHob);
  if (MmramRangesHob == NULL) {
    DEBUG ((DEBUG_ERROR, "%a:%d: Failed to get S Buffer Data\n", __FUNCTION__, __LINE__));
    Status = EFI_UNSUPPORTED;
    goto ExitGetSBufferFidHandler;
  }

  SCommBuff = &MmramRangesHob->Descriptor[MMRAM_DESC_IDX_SECURE_SHARED_BUFFER];
  if ((SCommBuff == NULL) || (SCommBuff->PhysicalSize == 0) || (SCommBuff->PhysicalStart == 0)) {
    DEBUG ((DEBUG_ERROR, "%a:%d: Failed to get S Buffer\n", __FUNCTION__, __LINE__));
    Status = EFI_UNSUPPORTED;
    goto ExitGetSBufferFidHandler;
  }

  *BufferBase = SCommBuff->PhysicalStart;
  *BufferSize = SCommBuff->PhysicalSize;
  Status      = EFI_SUCCESS;
ExitGetSBufferFidHandler:
  return Status;
}

/**
 * MMI handler for Get Buffers service.
 * This Service expects an FFA_DIRECT_MSG_REQ2 message type's payload with the following arguments:
 * - Arg0:          FID (example: GET_MM_NS_BUFFER_FID)
 * - Arg1-Arg4:     FID specific arguments.
 * After servicing the request, populate the following arguments:
 * - Arg0:          EFI_STATUS Return code.
 * - Arg1-Arg4:     Return code specific arguments.
 *
 * @params[in]   DispatchHandle   Handle of the registered MMI..
 * @params[in]   RegisterContext  Context Info from MMI root handler.
 * @params[out]  CommBuffer       Comm Buffer sent by the client.
 * @params[out]  CommBufferSize   Comm Buffer Size sent from the client.
 *
 * @retval       EFI_SUCCESS     If the Basic Arguments are valid, return Success to the MMI root handler.
 *                               (Service specific errors will be returned in-band of the arguments).
 * @retval       Other           If the Basic Arguments are invalid (Too small or unknown FID).
 **/
STATIC
EFI_STATUS
EFIAPI
StandaloneMmGetBuffersMsgHandler (
  IN     EFI_HANDLE  DispatchHandle,
  IN     CONST VOID  *RegisterContext,
  IN OUT VOID        *CommBuffer,
  IN OUT UINTN       *CommBufferSize
  )
{
  EFI_STATUS       Status;
  DIRECT_MSG_ARGS  *DirectMsgArgs;

  if ((CommBuffer == NULL) || (CommBufferSize == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a:%d: Communication buffer : %r\n", __FUNCTION__, __LINE__, EFI_INVALID_PARAMETER));
    return EFI_SUCCESS;
  }

  if (*CommBufferSize < sizeof (DIRECT_MSG_ARGS)) {
    DEBUG ((DEBUG_ERROR, "%a:%d: Communication buffer : %r\n", __FUNCTION__, __LINE__, EFI_BUFFER_TOO_SMALL));
    return EFI_BUFFER_TOO_SMALL;
  }

  DirectMsgArgs = (DIRECT_MSG_ARGS *)CommBuffer;

  switch (DirectMsgArgs->Arg0) {
    case GET_MM_NS_BUFFER_FID:
      Status = GetBufferFidHandler (&gEfiStandaloneMmNonSecureBufferGuid, &DirectMsgArgs->Arg1, &DirectMsgArgs->Arg2);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a:%d: Failed to get NS Buffer\n", __FUNCTION__, __LINE__));
        goto ExitStandaloneMmGetBuffersMsgHandler;
      }

      break;
    case GET_MM_S_BUFFER_FID:
      Status = GetSBufferFidHandler (&DirectMsgArgs->Arg1, &DirectMsgArgs->Arg2);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a:%d: Failed to get S Buffer\n", __FUNCTION__, __LINE__));
        goto ExitStandaloneMmGetBuffersMsgHandler;
      }

      break;
    case GET_MM_PRM_BUFFER_FID:
      Status = GetBufferFidHandler (&gNVIDIAPrmBufferGuid, &DirectMsgArgs->Arg1, &DirectMsgArgs->Arg2);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a:%d: Failed to get PRM Buffer\n", __FUNCTION__, __LINE__));
        goto ExitStandaloneMmGetBuffersMsgHandler;
      }

      break;
    default:
      DEBUG ((DEBUG_ERROR, "%a:%d: Unsupported FID %u\n", __FUNCTION__, __LINE__, DirectMsgArgs->Arg0));
      Status = EFI_UNSUPPORTED;
      break;
  }

ExitStandaloneMmGetBuffersMsgHandler:
  DirectMsgArgs->Arg0 = Status;
  return Status;
}

/**
  Initialize the Standalone MM Get Buffers Driver

  @param[in]  ImageHandle   of the loaded driver
  @param[in]  SystemTable   Pointer to the System Table

**/
EFI_STATUS
EFIAPI
StandaloneMmGetBuffersEntryPoint (
  IN EFI_HANDLE           ImageHandle,
  IN EFI_MM_SYSTEM_TABLE  *MmSystemTable
  )
{
  EFI_STATUS  Status;
  EFI_HANDLE  Handle;

  Handle = NULL;
  Status = gMmst->MmiHandlerRegister (
                    StandaloneMmGetBuffersMsgHandler,
                    &gNVIDIAStandaloneMmBuffersGuid,
                    &Handle
                    );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a:%d: Register MMI handler failed (%r)\n",
      __FUNCTION__,
      __LINE__,
      Status
      ));
    goto ExitStandaloneMmGetBuffersRegister;
  }

  DEBUG ((DEBUG_INFO, "%a:%d: Standalone MM Get Buffers Driver registered\n", __FUNCTION__, __LINE__));

ExitStandaloneMmGetBuffersRegister:
  return Status;
}
