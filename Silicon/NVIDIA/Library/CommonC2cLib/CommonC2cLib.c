/** @file
  Common C2C Library implementation

  This library provides common C2C initialization helpers that are independent of SoC.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <PiDxe.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/CommonC2cLib.h>

#include "CommonC2cLibPrivate.h"

/**
  This function processes a C2C command through BPMP IPC.

  @param[in]     BpmpIpcProtocol     The instance of the NVIDIA_BPMP_IPC_PROTOCOL.
  @param[in]     BpmpPhandle         BPMP phandle for the communication
  @param[in]     Request             C2C command request packet
  @param[out]    Response            C2C response data
  @param[in]     ResponseSize        Size of response buffer

  @return EFI_SUCCESS                C2C command processed successfully
  @return EFI_INVALID_PARAMETER      Invalid parameters provided
  @return EFI_DEVICE_ERROR           Failed to process C2C command
**/
STATIC
EFI_STATUS
EFIAPI
C2cProcessCommand (
  IN  NVIDIA_BPMP_IPC_PROTOCOL  *BpmpIpcProtocol,
  IN  UINT32                    BpmpPhandle,
  IN  MRQ_C2C_COMMAND_PACKET    *Request,
  OUT VOID                      *Response,
  IN  UINTN                     ResponseSize
  )
{
  EFI_STATUS  Status;

  if ((Request == NULL) || (BpmpIpcProtocol == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if ((Request->Partitions == CmdC2cPartitionNone) ||
      (Request->Partitions >= CmdC2cPartitionMax))
  {
    return EFI_INVALID_PARAMETER;
  }

  Status = BpmpIpcProtocol->Communicate (
                              BpmpIpcProtocol,
                              NULL,
                              BpmpPhandle,
                              MRQ_C2C,
                              (VOID *)Request,
                              sizeof (MRQ_C2C_COMMAND_PACKET),
                              Response,
                              ResponseSize,
                              NULL
                              );
  if (Status == EFI_UNSUPPORTED) {
    Status = EFI_SUCCESS;
  } else if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: C2C command failed, Status=%r\n", __FUNCTION__, Status));
    Status = EFI_DEVICE_ERROR;
  }

  return Status;
}

/**
  This function initializes C2C partitions.

  @param[in]     This                The instance of the NVIDIA_C2C_NODE_PROTOCOL.
  @param[in]     Partitions          Partitions to be initialized.
  @param[out]    C2cStatus           Status of initialization.

  @return EFI_SUCCESS                C2C initialized successfully
  @return EFI_NOT_READY              BPMP-IPC protocol is not installed
  @return EFI_DEVICE_ERROR           Failed to initialize C2C
**/
EFI_STATUS
EFIAPI
C2cInitializePartitions (
  IN   NVIDIA_C2C_NODE_PROTOCOL  *This,
  IN   UINT8                     Partitions,
  OUT  UINT8                     *C2cStatus
  )
{
  NVIDIA_BPMP_IPC_PROTOCOL  *BpmpIpcProtocol = NULL;
  EFI_STATUS                Status;
  MRQ_C2C_COMMAND_PACKET    Request;

  if ((This == NULL) || (C2cStatus == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = gBS->LocateProtocol (&gNVIDIABpmpIpcProtocolGuid, NULL, (VOID **)&BpmpIpcProtocol);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: BPMP IPC protocol not available, Status=%r\n", __FUNCTION__, Status));
    return EFI_NOT_READY;
  }

  Request.Command    = CmdC2cStartInitialization;
  Request.Partitions = Partitions;

  Status = C2cProcessCommand (BpmpIpcProtocol, This->BpmpPhandle, &Request, C2cStatus, sizeof (UINT8));
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: C2C initialization failed, Status=%r\n", __FUNCTION__, Status));
  } else {
    DEBUG ((
      DEBUG_INFO,
      "%a: C2C initialization completed, Status=0x%x\n",
      __FUNCTION__,
      *C2cStatus
      ));
  }

  return Status;
}
