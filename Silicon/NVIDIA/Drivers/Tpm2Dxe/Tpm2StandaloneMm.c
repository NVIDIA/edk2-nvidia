/** @file
  TPM2 Driver for Standalone MM image.

  SPDX-FileCopyrightText: Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <PiMm.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/HobLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MmServicesTableLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/StandaloneMmOpteeDeviceMem.h>
#include <Library/TimerLib.h>
#include <Protocol/QspiController.h>
#include <Protocol/Tpm2.h>

#include "Tpm2Internal.h"

/**
  Performs read/write data transfer to/from TPM over QSPI

  @param  This         pointer to NVIDIA_TPM2_PROTOCOL
  @param  ReadAccess   TRUE:  for read request; FALSE: for write request
  @param  Addr         TPM register address
  @param  Data         pointer to the data buffer
  @param  DataSize     data size in bytes

  @retval EFI_SUCCESS           The transfer completes successfully.
  @retval EFI_INVALID_PARAMETER Data size is out of range.
  @retval Others                Data transmission failed.
**/
STATIC
EFI_STATUS
Tpm2Transfer (
  IN     NVIDIA_TPM2_PROTOCOL  *This,
  IN     BOOLEAN               ReadAccess,
  IN     UINT16                Addr,
  IN OUT UINT8                 *Data,
  IN     UINT16                DataSize
  )
{
  EFI_STATUS                       Status;
  EFI_STATUS                       RetStatus;
  QSPI_TRANSACTION_PACKET          Packet;
  UINT8                            TxBuf[TPM_MAX_TRANSFER_SIZE];
  TPM2_PRIVATE_DATA                *Private;
  NVIDIA_QSPI_CONTROLLER_PROTOCOL  *QspiInstance;

  if ((DataSize < 1) || (DataSize > TPM_MAX_TRANSFER_SIZE)) {
    ASSERT (FALSE);
    return EFI_INVALID_PARAMETER;
  }

  Private      = TPM2_PRIVATE_DATA (This);
  QspiInstance = Private->QspiController;

  Packet.Command = (ReadAccess ? 0x80 : 0x00) | (DataSize - 1);
  Packet.Address = ((Addr & 0xFF) << 16) | (Addr & 0xFF00) | TPM_SPI_ADDR_PREFIX;

  if (ReadAccess) {
    Packet.TxBuf      = NULL;
    Packet.TxLen      = 0;
    Packet.RxBuf      = Data;
    Packet.RxLen      = DataSize;
    Packet.WaitCycles = 0;
    Packet.ChipSelect = Private->ChipSelect;
    Packet.Control    = QSPI_CONTROLLER_CONTROL_CMB_SEQ_MODE_3B_ADDR;
  } else {
    CopyMem (TxBuf, Data, DataSize);
    Packet.TxBuf      = TxBuf;
    Packet.TxLen      = DataSize;
    Packet.RxBuf      = NULL;
    Packet.RxLen      = 0;
    Packet.WaitCycles = 0;
    Packet.ChipSelect = Private->ChipSelect;
    Packet.Control    = QSPI_CONTROLLER_CONTROL_CMB_SEQ_MODE_3B_ADDR;
  }

  Status = QspiInstance->ApplyDeviceSpecificSettings (QspiInstance, QspiDevFeatWaitStateEn);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  RetStatus = QspiInstance->PerformTransaction (QspiInstance, &Packet);
  if (EFI_ERROR (RetStatus)) {
    DEBUG ((DEBUG_ERROR, "%a: Fail to %a %04x. %r\n", __FUNCTION__, ReadAccess ? "read" : "write", Addr, RetStatus));
  }

  Status = QspiInstance->ApplyDeviceSpecificSettings (QspiInstance, QspiDevFeatWaitStateDis);
  if (EFI_ERROR (Status) && !EFI_ERROR (RetStatus)) {
    return Status;
  }

  return RetStatus;
}

/**
  Initialize TPM driver in Standalone MM.

  @param[in]  ImageHandle   Image Handle
  @param[in]  MmSystemTable MM System Table

  @retval EFI_SUCCESS       The entry point is executed successfully.
  @retval other             Some errors occur when executing this entry point.
**/
EFI_STATUS
EFIAPI
Tpm2StMmInitialize (
  IN EFI_HANDLE           ImageHandle,
  IN EFI_MM_SYSTEM_TABLE  *MmSystemTable
  )
{
  EFI_STATUS                       Status = EFI_SUCCESS;
  TPM2_PRIVATE_DATA                *Private;
  NVIDIA_QSPI_CONTROLLER_PROTOCOL  *QspiInstance;
  EFI_HANDLE                       Handle;
  UINTN                            NumHandles;
  EFI_HANDLE                       *HandleBuffer;
  UINT32                           *QspiSocket = NULL;
  UINTN                            Index;
  UINT8                            NumChipSelects;

  HandleBuffer = NULL;
  NumHandles   = 0;
  Status       = GetProtocolHandleBuffer (
                   &gNVIDIAQspiControllerProtocolGuid,
                   &NumHandles,
                   &HandleBuffer
                   );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "%a: QSPI Controller Protocol not found: %r\n", __FUNCTION__, Status));
    return EFI_SUCCESS;
  }

  for (Index = 0; Index < NumHandles; Index++) {
    Status = gMmst->MmHandleProtocol (
                      HandleBuffer[Index],
                      &gNVIDIAQspiControllerProtocolGuid,
                      (VOID **)&QspiInstance
                      );
    if (EFI_ERROR (Status)) {
      continue;
    }

    Status = gMmst->MmHandleProtocol (
                      HandleBuffer[Index],
                      &gNVIDIASocketIdProtocolGuid,
                      (VOID **)&QspiSocket
                      );
    if (EFI_ERROR (Status) || (*QspiSocket != 0)) {
      // TPM is expected to be on QSPI controller of socket 0 only
      continue;
    }

    // Allocate Private Data
    Private = AllocateRuntimeZeroPool (sizeof (TPM2_PRIVATE_DATA));
    if (Private == NULL) {
      Status = EFI_OUT_OF_RESOURCES;
      goto ErrorExit;
    }

    Private->Signature      = TPM2_SIGNATURE;
    Private->QspiController = QspiInstance;

    // Get number of chip selects
    Status = QspiInstance->GetNumChipSelects (QspiInstance, &NumChipSelects);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get number of chip selects: %r\n", __FUNCTION__, Status));
      FreePool (Private);
      continue;
    }

    // Only chipselect is supported for TPM
    Private->ChipSelect = 1;

    if (Private->ChipSelect >= NumChipSelects) {
      DEBUG ((
        DEBUG_ERROR,
        "%a: Invalid chip select %u (max: %u)\n",
        __FUNCTION__,
        Private->ChipSelect,
        NumChipSelects - 1
        ));
      FreePool (Private);
      continue;
    }

    // Install TPM2 Protocol
    Private->Tpm2Protocol.Transfer = Tpm2Transfer;

    Handle = NULL;
    Status = gMmst->MmInstallProtocolInterface (
                      &Handle,
                      &gNVIDIATpm2ProtocolGuid,
                      EFI_NATIVE_INTERFACE,
                      &Private->Tpm2Protocol
                      );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to install Tpm2 protocol: %r\n", __FUNCTION__, Status));
      FreePool (Private);
      goto ErrorExit;
    }

    Private->Tpm2Handle         = Handle;
    Private->ProtocolsInstalled = TRUE;

    DEBUG ((DEBUG_INFO, "%a: TPM2 protocol installed successfully\n", __FUNCTION__));

    // Only support one TPM device
    break;
  }

ErrorExit:
  if (HandleBuffer != NULL) {
    FreePool (HandleBuffer);
  }

  return Status;
}
