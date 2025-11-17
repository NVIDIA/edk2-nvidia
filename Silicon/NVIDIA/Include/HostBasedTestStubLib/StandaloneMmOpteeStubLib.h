/** @file

StandaloneMmOpteeStubLib definitions.

SPDX-FileCopyrightText: Copyright (c) 2023-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef _STANDALONE_MM_OPTEE_STUB_LIB_H_
#define _STANDALONE_MM_OPTEE_STUB_LIB_H_

#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>

#include <Uefi.h>
#include <Protocol/NorFlash.h>

/**
 * Setup the check for OP-TEE return
 *
 * @param[in] ReturnStatus Return status for the call to give
 *
**/
VOID
MockIsOpteePresent (
  IN BOOLEAN  ReturnStatus
  );

VOID
MockFfaGetTxRxBuffer (
  IN EFI_STATUS  ReturnStatus,
  IN UINT64      *FfaTxBufferAddr,
  IN UINT32      *FfaTxBufferSize,
  IN UINT64      *FfaRxBufferAddr,
  IN UINT32      *FfaRxBufferSize
  );

VOID
MockFfaGetOpteeVmId (
  IN EFI_STATUS  ReturnStatus,
  IN UINT16      *OpteeVmId
  );

VOID
MockFfaGetMmVmId (
  IN EFI_STATUS  ReturnStatus,
  IN UINT16      *MmVmId
  );

VOID
MockPrepareFfaMemoryDescriptor (
  IN EFI_STATUS  ReturnStatus,
  IN UINT32      *TotalLength
  );

VOID
MockFfaSendShareCommand (
  IN EFI_STATUS  ReturnStatus,
  IN UINT64      *Handle
  );

/**
 * Setup the CPU BL Params Address.
 *
 * @param[in] CpuBlAddr    Address for the CPU Bootloader Params.
 * @param[in] ReturnStatus Return status for the call to give
 *
**/
VOID
MockGetCpuBlParamsAddrStMm (
  IN EFI_PHYSICAL_ADDRESS  *CpuBlAddr,
  IN EFI_STATUS            ReturnStatus
  );

/**
 * Set the NorFlashProtocol for a given socket.
 *
 * @param[in] SocketNum         Socket Number for which the NOR Flash protocol
 *                              is to be installed.
 * @param[in] NorFlashProtocol  The NOR Flash protocol to install.
 *
 * @retval    EFI_SUCCESS           On Success.
 *            EFI_INVALID_PARAMETER Invalid Socket Number.
 **/
EFI_STATUS
EFIAPI
MockGetSocketNorFlashProtocol (
  IN UINT32                     SocketNum,
  IN NVIDIA_NOR_FLASH_PROTOCOL  *NorFlashProtocol
  );

/**
  Initialize the StandaloneMmOpteeStubLib

  @retval EFI_SUCCESS           Initialization succeeded.
**/
EFI_STATUS
EFIAPI
StandaloneMmOpteeStubLibInitialize (
  );

/**
  Clean up the space used by the StandaloneMmOpteeStubLib stub if necessary.

  @retval EFI_SUCCESS Clean up was successful.
**/
EFI_STATUS
EFIAPI
StandaloneMmOpteeStubLibDestroy (
  );

/**
 * Get the Partition Data.
 *
 * @param[in] PartitionIndex       Index into CPU BL's partition Info structure.
 * @param[in] PartitionByteOffset  Offset into CPU BL's partition Info structure.
 * @param[in] PartitionSize        Size of the partition.
 * @param[in] ReturnStatus         Return status for the call to give
 *
**/
VOID
MockGetPartitionData (
  IN  UINT32      PartitionIndex,
  IN  UINT64      PartitionByteOffset,
  IN  UINT64      PartitionSize,
  IN  EFI_STATUS  ReturnStatus
  );

#endif
