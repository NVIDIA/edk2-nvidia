/** @file
  C2C Infrastructure Library header

  This library provides infrastructure for c2c initialization.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __C2C_INFRA_LIB_H__
#define __C2C_INFRA_LIB_H__

#include <Uefi.h>
#include <Protocol/BpmpIpc.h>
#include <Protocol/C2CNodeProtocol.h>

typedef enum {
  CmdC2cQueryAbi            = 0,
  CmdC2cStartInitialization = 1,
  CmdC2cGetStatus           = 2,
  CmdC2cHotresetPrep        = 3,
  CmdC2cStartHotreset       = 4,
  CmdC2cMax,
} MRQ_C2C_COMMANDS;

#pragma pack (1)
typedef struct {
  UINT32    Command;
  UINT8     Partitions;
} MRQ_C2C_COMMAND_PACKET;
#pragma pack ()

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
EFI_STATUS
EFIAPI
C2cProcessCommand (
  IN  NVIDIA_BPMP_IPC_PROTOCOL  *BpmpIpcProtocol,
  IN  UINT32                    BpmpPhandle,
  IN  MRQ_C2C_COMMAND_PACKET    *Request,
  OUT VOID                      *Response,
  IN  UINTN                     ResponseSize
  );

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
  );

#endif // __C2C_INFRA_LIB_H__
