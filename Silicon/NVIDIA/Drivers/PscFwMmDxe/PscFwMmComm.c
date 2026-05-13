/** @file

  PSC FW MM communication (DXE side)

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiRuntimeLib.h>
#include <Protocol/MmCommunication2.h>
#include <Protocol/PscFwProtocol.h>
#include "PscFwMmComm.h"

/**
  Initialize the MM communication buffer with header and optional data pointer.

  @param[out] DataPtr   Optional pointer to receive address of payload data area.
  @param[in]  DataSize  Size of payload data in bytes.
  @param[in]  Function  PSC FW communication function code.

  @retval EFI_SUCCESS            Buffer initialized.
  @retval EFI_INVALID_PARAMETER  DataSize exceeds maximum allowed.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwMmInitCommBuffer (
  OUT     VOID   **DataPtr OPTIONAL,
  IN      UINTN  DataSize,
  IN      UINTN  Function
  )
{
  EFI_MM_COMMUNICATE_HEADER  *MmCommHeader;
  PSC_FW_COMM_HEADER         *PscCommHeader;

  if (DataSize > PSC_FW_COMM_BUFFER_SIZE - OFFSET_OF (EFI_MM_COMMUNICATE_HEADER, Data) - PSC_FW_COMM_HEADER_SIZE) {
    DEBUG ((DEBUG_ERROR, "%a: size=%u error\n", __FUNCTION__, (UINT32)DataSize));
    return EFI_INVALID_PARAMETER;
  }

  MmCommHeader = (EFI_MM_COMMUNICATE_HEADER *)mPscFwMmCommBuffer;
  CopyGuid (&MmCommHeader->HeaderGuid, &gNVIDIAPscFwProtocolGuid);
  MmCommHeader->MessageLength = DataSize + PSC_FW_COMM_HEADER_SIZE;

  PscCommHeader               = (PSC_FW_COMM_HEADER *)MmCommHeader->Data;
  PscCommHeader->Function     = Function;
  PscCommHeader->ReturnStatus = EFI_PROTOCOL_ERROR;
  if (DataPtr != NULL) {
    *DataPtr = PscCommHeader->Data;
  }

  SetMem (PscCommHeader->Data, DataSize, 0);

  return EFI_SUCCESS;
}

/**
  Send the MM communication buffer to Standalone MM and wait for response.

  @param[in]  DataSize  Total size of payload data in bytes.

  @retval EFI_SUCCESS            Request sent and completed successfully.
  @retval EFI_INVALID_PARAMETER  DataSize exceeds buffer capacity.
  @retval Other                  Error from MmCommunication2 or MM handler.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwMmSendCommBuffer (
  IN  UINTN  DataSize
  )
{
  EFI_STATUS                 Status;
  EFI_MM_COMMUNICATE_HEADER  *MmCommHeader;
  PSC_FW_COMM_HEADER         *PscCommHeader;
  UINTN                      TotalSize;

  if (DataSize > PSC_FW_COMM_BUFFER_SIZE - PSC_FW_COMM_HEADER_SIZE - OFFSET_OF (EFI_MM_COMMUNICATE_HEADER, Data)) {
    return EFI_INVALID_PARAMETER;
  }

  MmCommHeader  = (EFI_MM_COMMUNICATE_HEADER *)mPscFwMmCommBuffer;
  PscCommHeader = (PSC_FW_COMM_HEADER *)MmCommHeader->Data;
  TotalSize     = DataSize + PSC_FW_COMM_HEADER_SIZE + OFFSET_OF (EFI_MM_COMMUNICATE_HEADER, Data);

  DEBUG ((DEBUG_INFO, "%a: sending request %u, size=%u\n", __FUNCTION__, PscCommHeader->Function, TotalSize));
  Status = mPscFwMmCommProtocol->Communicate (
                                   mPscFwMmCommProtocol,
                                   mPscFwMmCommBufferPhysical,
                                   mPscFwMmCommBuffer,
                                   &TotalSize
                                   );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: communicate opcode=%u failed: %r\n", __FUNCTION__, PscCommHeader->Function, Status));
    return Status;
  }

  DEBUG ((DEBUG_INFO, "%a: opcode=%u complete: %r\n", __FUNCTION__, PscCommHeader->Function, PscCommHeader->ReturnStatus));

  if (!EfiAtRuntime ()) {
    ASSERT_EFI_ERROR (PscCommHeader->ReturnStatus);
  }

  return PscCommHeader->ReturnStatus;
}

/**
  Send initialize request to PSC FW in Standalone MM.

  @param[out] VersionMismatch     Optional; on EFI_SUCCESS, set to TRUE if MM reported
                                  a cross-socket PSC FW init blob version mismatch.
  @param[out] VersionMismatchLog  Optional; on EFI_SUCCESS, receives VersionMismatchLog
                                  from MM. When non-NULL, VersionMismatchLogSize must be
                                  at least PSC_FW_VERSION_MISMATCH_LOG_SIZE.

  @retval EFI_SUCCESS            Initialize completed successfully.
  @retval EFI_INVALID_PARAMETER  VersionMismatchLog is non-NULL but VersionMismatchLogSize
                                 is too small.
  @retval Other                  Error from communication or MM handler.
**/
EFI_STATUS
EFIAPI
PscFwMmSendInitialize (
  OUT BOOLEAN  *VersionMismatch         OPTIONAL,
  OUT CHAR8    *VersionMismatchLog      OPTIONAL,
  IN  UINTN    VersionMismatchLogSize
  )
{
  EFI_STATUS              Status;
  PSC_FW_COMM_INITIALIZE  *Payload;
  UINTN                   PayloadSize;

  if ((VersionMismatchLog != NULL) && (VersionMismatchLogSize < PSC_FW_VERSION_MISMATCH_LOG_SIZE)) {
    return EFI_INVALID_PARAMETER;
  }

  PayloadSize = sizeof (PSC_FW_COMM_INITIALIZE);
  Status      = PscFwMmInitCommBuffer ((VOID **)&Payload, PayloadSize, PSC_FW_COMM_FUNCTION_INITIALIZE);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: INITIALIZE buffer setup failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  Status = PscFwMmSendCommBuffer (PayloadSize);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: INITIALIZE send failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (VersionMismatch != NULL) {
    *VersionMismatch = Payload->VersionMismatch;
  }

  if (VersionMismatchLog != NULL) {
    CopyMem (VersionMismatchLog, Payload->VersionMismatchLog, PSC_FW_VERSION_MISMATCH_LOG_SIZE);
  }

  DEBUG ((DEBUG_INFO, "%a: INITIALIZE complete: %r\n", __FUNCTION__, Status));

  return Status;
}

/**
  Send boot complete notification to PSC FW in Standalone MM.

  @retval EFI_SUCCESS   Boot complete sent successfully.
  @retval Other         Error from communication or MM handler.
**/
EFI_STATUS
EFIAPI
PscFwMmSendBootComplete (
  VOID
  )
{
  EFI_STATUS  Status;

  Status = PscFwMmInitCommBuffer (NULL, 0, PSC_FW_COMM_FUNCTION_BOOT_COMPLETE);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return PscFwMmSendCommBuffer (0);
}

/**
  Request active firmware version from PSC FW via Standalone MM.

  @param[in]   FwComponentId  Component ID (e.g. PSC_NV_FW_COMPONENT_ID, PSC_OEM_FW_COMPONENT_ID).
  @param[out]  VersionInfo    Receives full PSC_FW_VERSION_INFO.

  @retval EFI_SUCCESS            Version info returned.
  @retval EFI_INVALID_PARAMETER  VersionInfo is NULL.
  @retval Other                  Error from communication or MM handler.
**/
EFI_STATUS
EFIAPI
PscFwMmSendGetActiveFwVersion (
  IN UINT32                FwComponentId,
  OUT PSC_FW_VERSION_INFO  *VersionInfo
  )
{
  EFI_STATUS                         Status;
  PSC_FW_COMM_GET_ACTIVE_FW_VERSION  *Payload;
  UINTN                              PayloadSize;

  if (VersionInfo == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  PayloadSize = sizeof (PSC_FW_COMM_GET_ACTIVE_FW_VERSION);
  Status      = PscFwMmInitCommBuffer (
                  (VOID **)&Payload,
                  PayloadSize,
                  PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Payload->FwComponentId = FwComponentId;
  Status                 = PscFwMmSendCommBuffer (PayloadSize);
  if (!EFI_ERROR (Status)) {
    CopyMem (VersionInfo, &Payload->VersionInfo, sizeof (PSC_FW_VERSION_INFO));
  }

  return Status;
}

/**
  Send copy-to-carveout request to PSC FW in Standalone MM.

  @param[in] Offset  Offset in carveout to write.
  @param[in] Data    Data to copy; may be NULL if Length is 0.
  @param[in] Length  Number of bytes to copy.

  @retval EFI_SUCCESS            Request sent and completed.
  @retval EFI_INVALID_PARAMETER  Data NULL with non-zero Length, or Length too large.
  @retval Other                  Error from communication or MM handler.
**/
EFI_STATUS
EFIAPI
PscFwMmSendCopyToCarveout (
  IN UINTN       Offset,
  IN CONST VOID  *Data,
  IN UINTN       Length
  )
{
  EFI_STATUS                    Status;
  PSC_FW_COMM_COPY_TO_CARVEOUT  *Payload;
  UINTN                         PayloadSize;

  if ((Data == NULL) && (Length != 0)) {
    return EFI_INVALID_PARAMETER;
  }

  if (Length > PSC_FW_COMM_BUFFER_SIZE - OFFSET_OF (PSC_FW_COMM_COPY_TO_CARVEOUT, Data)) {
    return EFI_INVALID_PARAMETER;
  }

  PayloadSize = OFFSET_OF (PSC_FW_COMM_COPY_TO_CARVEOUT, Data) + Length;
  Status      = PscFwMmInitCommBuffer (
                  (VOID **)&Payload,
                  PayloadSize,
                  PSC_FW_COMM_FUNCTION_COPY_TO_CARVEOUT
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Payload->Offset = Offset;
  Payload->Length = Length;
  if (Length > 0) {
    CopyMem (Payload->Data, Data, Length);
  }

  return PscFwMmSendCommBuffer (PayloadSize);
}

/**
  Send update firmware request to PSC FW in Standalone MM.

  @retval EFI_SUCCESS   Request sent and completed successfully.
  @retval Other         Error from communication or MM handler.
**/
EFI_STATUS
EFIAPI
PscFwMmSendUpdateFirmware (
  VOID
  )
{
  EFI_STATUS                   Status;
  PSC_FW_COMM_UPDATE_FIRMWARE  *Payload;

  Status = PscFwMmInitCommBuffer (
             (VOID **)&Payload,
             sizeof (*Payload),
             PSC_FW_COMM_FUNCTION_UPDATE_FIRMWARE
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return PscFwMmSendCommBuffer (sizeof (*Payload));
}

/**
  Request PSC carveout initialization measurement data from Standalone MM.

  Returns the full MeasurementSize bytes from the saved blob for Socket in one
  response. The caller buffer (*Length on input) must be at least MeasurementSize;
  otherwise EFI_BAD_BUFFER_SIZE. Oversized buffers receive exactly MeasurementSize
  bytes; *Length is set to MeasurementSize on success.

  @param[in]      Socket           Socket index whose init blob measurement is read.
  @param[out]     MeasurementData  Buffer to receive measurement bytes.
  @param[in, out] Length          On input, size of MeasurementData; must be >= blob MeasurementSize.

  @retval EFI_SUCCESS             Full measurement copied.
  @retval EFI_BAD_BUFFER_SIZE    *Length smaller than blob MeasurementSize.
  @retval EFI_INVALID_PARAMETER   MeasurementData or Length NULL.
  @retval Other                   Error from communication or MM handler.
**/
EFI_STATUS
EFIAPI
PscFwMmSendGetMeasurementData (
  IN UINT32     Socket,
  OUT UINT8     *MeasurementData,
  IN OUT UINTN  *Length
  )
{
  EFI_STATUS                        Status;
  PSC_FW_COMM_GET_MEASUREMENT_DATA  *Payload;
  UINTN                             PayloadSize;

  if ((MeasurementData == NULL) || (Length == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (*Length > PSC_FW_MEASUREMENT_DATA_MAX) {
    return EFI_INVALID_PARAMETER;
  }

  PayloadSize = OFFSET_OF (PSC_FW_COMM_GET_MEASUREMENT_DATA, MeasurementData) + *Length;
  Status      = PscFwMmInitCommBuffer (
                  (VOID **)&Payload,
                  PayloadSize,
                  PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Payload->Socket    = Socket;
  Payload->MaxLength = *Length;
  Payload->Length    = 0;
  Status             = PscFwMmSendCommBuffer (PayloadSize);
  if (!EFI_ERROR (Status)) {
    if (Payload->Length > Payload->MaxLength) {
      return EFI_BAD_BUFFER_SIZE;
    }

    CopyMem (MeasurementData, Payload->MeasurementData, Payload->Length);
    *Length = Payload->Length;
  }

  return Status;
}
