/** @file

  PSC FW protocol Standalone MM handler

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include <Uefi/UefiBaseType.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/NVIDIADebugLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MmServicesTableLib.h>
#include <Library/PrintLib.h>
#include <Library/StandaloneMmOpteeDeviceMem.h>
#include <Protocol/PscFwProtocol.h>
#include <Protocol/PscMailbox.h>
#include <T410/T410Definitions.h>

#include "PscFwMmCommMsgs.h"

#define PSC_FW_VERSION_INFO_STRING_MAX_LOG_LENGTH  32

// PSC carveout initialization blob (offset 0): FourCC and layout version.
#define PSC_FW_CARVEOUT_INITIALIZATION_BLOB_MAGIC  (((UINT32)'P') | ((UINT32)'S' << 8) | ((UINT32)'C' << 16) | ((UINT32)'V' << 24))
#define PSC_FW_CARVEOUT_INITIALIZATION_BLOB_V1     1

// Fixed blob at offset 0 of the PSC carveout during initialization.
typedef struct {
  UINT32                 Magic;
  UINT32                 BlobVersion;
  UINT32                 BlobSize;
  UINT32                 MeasurementSize;
  PSC_FW_VERSION_INFO    NvVersionInfo;
  PSC_FW_VERSION_INFO    OemVersionInfo;
  UINT8                  MeasurementData[1];
} PSC_FW_CARVEOUT_INITIALIZATION_BLOB;

STATIC NVIDIA_PSC_MAILBOX_PROTOCOL          *mPscMailboxProtocols[T410_MAX_SOCKETS];
STATIC PHYSICAL_ADDRESS                     mPscCarveoutBaseAddr[T410_MAX_SOCKETS]     = { 0 };
STATIC UINT64                               mPscCarveoutSize[T410_MAX_SOCKETS]         = { 0 };
STATIC PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *mPscCarveoutInitBlob[T410_MAX_SOCKETS]    = { 0 };
STATIC UINTN                                mPscCarveoutInitBlobSize[T410_MAX_SOCKETS] = { 0 };
STATIC BOOLEAN                              mPscFwVersionMismatch                      = FALSE;
STATIC CHAR8                                mPscFwVersionMismatchLog[PSC_FW_VERSION_MISMATCH_LOG_SIZE];
STATIC UINTN                                mPscFwVersionMismatchLogUsed = 0;
STATIC CHAR8                                mPscFwVersionMismatchLogLineBuffer[PSC_FW_VERSION_MISMATCH_LOG_SIZE];

STATIC
VOID
PscFwClearVersionMismatchLog (
  VOID
  )
{
  ZeroMem (mPscFwVersionMismatchLog, sizeof (mPscFwVersionMismatchLog));
  mPscFwVersionMismatchLogUsed = 0;
}

/**
  Emit a DEBUG_WARN and append the same formatted line to mPscFwVersionMismatchLog.

  Lines are truncated to fit the remaining space in mPscFwVersionMismatchLog
  (PSC_FW_VERSION_MISMATCH_LOG_SIZE bytes total, NUL-terminated).

  @param[in]  Fmt   AsciiVSPrint format string.
  @param[in]  ...   Arguments for Fmt.
**/
STATIC
VOID
EFIAPI
PscFwVersionMismatchWarnAndLogFmt (
  IN CONST CHAR8  *Fmt,
  ...
  )
{
  VA_LIST  Va;
  UINTN    LineLen;
  UINTN    Room;
  UINTN    CopyLen;
  CHAR8    *Line    = mPscFwVersionMismatchLogLineBuffer;
  UINTN    LineSize = sizeof (mPscFwVersionMismatchLogLineBuffer);

  VA_START (Va, Fmt);
  LineLen = AsciiVSPrint (Line, LineSize, Fmt, Va);
  VA_END (Va);

  if (LineLen >= LineSize) {
    Line[LineSize - 1] = '\0';
    LineLen            = LineSize - 1;
  }

  DEBUG ((DEBUG_WARN, "%a", Line));

  if (mPscFwVersionMismatchLogUsed >= PSC_FW_VERSION_MISMATCH_LOG_SIZE - 1) {
    return;
  }

  Room    = PSC_FW_VERSION_MISMATCH_LOG_SIZE - 1 - mPscFwVersionMismatchLogUsed;
  CopyLen = LineLen;
  if (CopyLen > Room) {
    CopyLen = Room;
  }

  if (CopyLen == 0) {
    return;
  }

  CopyMem (mPscFwVersionMismatchLog + mPscFwVersionMismatchLogUsed, Line, CopyLen);
  mPscFwVersionMismatchLogUsed                          += CopyLen;
  mPscFwVersionMismatchLog[mPscFwVersionMismatchLogUsed] = '\0';
}

STATIC
VOID
PscFwClearCarveoutInitBlob (
  VOID
  )
{
  UINT32  Socket;

  for (Socket = 0; Socket < T410_MAX_SOCKETS; Socket++) {
    if (mPscCarveoutInitBlob[Socket] != NULL) {
      FreePool (mPscCarveoutInitBlob[Socket]);
      mPscCarveoutInitBlob[Socket] = NULL;
    }

    mPscCarveoutInitBlobSize[Socket] = 0;
  }
}

/**
  Validate PSC_FW_CARVEOUT_INITIALIZATION_BLOB header in the carveout, allocate
  BlobSize bytes, and copy the full blob from the carveout into the buffer.

  @param[in]   CarveoutBase  Physical base of the PSC carveout.
  @param[in]   CarveoutSize  Size of the carveout in bytes.
  @param[out]  Blob          Receives pointer to allocated copy; NULL on error.
  @param[out]  BlobSize      Receives byte length of the copy; 0 on error.

  @retval EFI_SUCCESS             Blob copied.
  @retval EFI_INVALID_PARAMETER   Blob or BlobSize is NULL, or carveout base is 0.
  @retval EFI_BAD_BUFFER_SIZE     Carveout smaller than the fixed header.
  @retval EFI_VOLUME_CORRUPTED    Magic, BlobSize, or MeasurementSize invalid.
  @retval EFI_UNSUPPORTED         BlobVersion is not v1.
  @retval EFI_OUT_OF_RESOURCES    Allocation failed.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwGetBlob (
  IN  PHYSICAL_ADDRESS                     CarveoutBase,
  IN  UINT64                               CarveoutSize,
  OUT PSC_FW_CARVEOUT_INITIALIZATION_BLOB  **Blob,
  OUT UINTN                                *BlobSize
  )
{
  CONST PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *CarveoutBlob;

  if ((Blob == NULL) || (BlobSize == NULL) || (CarveoutBase == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  *Blob     = NULL;
  *BlobSize = 0;

  if (CarveoutSize < OFFSET_OF (PSC_FW_CARVEOUT_INITIALIZATION_BLOB, MeasurementData)) {
    DEBUG ((DEBUG_ERROR, "%a: carveout too small: %lx\n", __FUNCTION__, CarveoutSize));
    return EFI_BAD_BUFFER_SIZE;
  }

  CarveoutBlob = (CONST PSC_FW_CARVEOUT_INITIALIZATION_BLOB *)(UINTN)CarveoutBase;

  if (CarveoutBlob->Magic != PSC_FW_CARVEOUT_INITIALIZATION_BLOB_MAGIC) {
    DEBUG ((DEBUG_ERROR, "%a: bad magic 0x%x expected 0x%x\n", __FUNCTION__, CarveoutBlob->Magic, PSC_FW_CARVEOUT_INITIALIZATION_BLOB_MAGIC));
    return EFI_VOLUME_CORRUPTED;
  }

  if (CarveoutBlob->BlobVersion != PSC_FW_CARVEOUT_INITIALIZATION_BLOB_V1) {
    DEBUG ((DEBUG_ERROR, "%a: unsupported BlobVersion %u\n", __FUNCTION__, CarveoutBlob->BlobVersion));
    return EFI_UNSUPPORTED;
  }

  if (CarveoutBlob->MeasurementSize > PSC_FW_MEASUREMENT_DATA_MAX) {
    DEBUG ((DEBUG_ERROR, "%a: MeasurementSize too large %u (max %u)\n", __FUNCTION__, CarveoutBlob->MeasurementSize, PSC_FW_MEASUREMENT_DATA_MAX));
    return EFI_VOLUME_CORRUPTED;
  }

  if ((CarveoutBlob->BlobSize != OFFSET_OF (PSC_FW_CARVEOUT_INITIALIZATION_BLOB, MeasurementData) + CarveoutBlob->MeasurementSize) ||
      (CarveoutBlob->BlobSize > CarveoutSize))
  {
    DEBUG ((DEBUG_ERROR, "%a: invalid BlobSize %u/%lx\n", __FUNCTION__, CarveoutBlob->BlobSize, CarveoutSize));
    return EFI_VOLUME_CORRUPTED;
  }

  *Blob = AllocateCopyPool ((UINTN)CarveoutBlob->BlobSize, CarveoutBlob);
  if (*Blob == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: AllocateZeroPool %u failed\n", __FUNCTION__, CarveoutBlob->BlobSize));
    return EFI_OUT_OF_RESOURCES;
  }

  *BlobSize = (UINTN)CarveoutBlob->BlobSize;
  DEBUG ((DEBUG_INFO, "%a: copied PSC init blob %u bytes\n", __FUNCTION__, *BlobSize));

  return EFI_SUCCESS;
}

/**
  Compare PSC_FW_VERSION_INFO for a secondary socket against the primary socket.

  Logs a separate DEBUG_WARN for each mismatch (comparison stamp, release date,
  unequal ActiveVersionStringLength, or ActiveVersionString contents) and appends
  the same text to mPscFwVersionMismatchLog (truncated to PSC_FW_VERSION_MISMATCH_LOG_SIZE).
  Stamp and release date checks do not skip later string checks: mismatches are accumulated
  and the function still evaluates string length and string bytes afterward.

  When ActiveVersionStringLength values differ, both strings are printed using
  MIN(PSC_FW_VERSION_INFO_STRING_MAX_LOG_LENGTH, length) for each side. When lengths
  match, string bytes are compared with CompareMem for that many bytes, capped at
  PSC_FW_VERSION_INFO_STRING_MAX_LENGTH.

  @param[in]  ComponentName        Label for debug (e.g. "NV" or "OEM").
  @param[in]  SecondarySocket      Socket index (must be > T410_PRIMARY_SOCKET).
  @param[in]  PrimaryVersionInfo   Version info from T410_PRIMARY_SOCKET init blob.
  @param[in]  SecondaryVersionInfo Version info from SecondarySocket init blob.

  @retval TRUE   At least one field differed between the two sockets (warnings were logged).
  @retval FALSE  No cross-socket field difference detected for the checks performed.
**/
STATIC
BOOLEAN
PscFwWarnIfVersionInfoDiffersFromPrimary (
  IN CONST CHAR8                *ComponentName,
  IN UINT32                     SecondarySocket,
  IN CONST PSC_FW_VERSION_INFO  *PrimaryVersionInfo,
  IN CONST PSC_FW_VERSION_INFO  *SecondaryVersionInfo
  )
{
  BOOLEAN  Mismatch;
  UINT32   PrimLen;
  UINT32   SecLen;

  Mismatch = FALSE;

  if (PrimaryVersionInfo->ActiveComparisonStamp != SecondaryVersionInfo->ActiveComparisonStamp) {
    PscFwVersionMismatchWarnAndLogFmt (
      "%a: %a ComparisonStamp mismatch: primary socket %u 0x%x vs socket %u 0x%x\n",
      __FUNCTION__,
      ComponentName,
      (UINT32)T410_PRIMARY_SOCKET,
      PrimaryVersionInfo->ActiveComparisonStamp,
      SecondarySocket,
      SecondaryVersionInfo->ActiveComparisonStamp
      );
    Mismatch = TRUE;
  }

  if (CompareMem (PrimaryVersionInfo->ActiveReleaseDate, SecondaryVersionInfo->ActiveReleaseDate, sizeof (PrimaryVersionInfo->ActiveReleaseDate)) != 0) {
    PscFwVersionMismatchWarnAndLogFmt (
      "%a: %a ReleaseDate mismatch: primary socket %u {%02x %02x %02x %02x %02x %02x %02x %02x} vs socket %u {%02x %02x %02x %02x %02x %02x %02x %02x}\n",
      __FUNCTION__,
      ComponentName,
      (UINT32)T410_PRIMARY_SOCKET,
      PrimaryVersionInfo->ActiveReleaseDate[0],
      PrimaryVersionInfo->ActiveReleaseDate[1],
      PrimaryVersionInfo->ActiveReleaseDate[2],
      PrimaryVersionInfo->ActiveReleaseDate[3],
      PrimaryVersionInfo->ActiveReleaseDate[4],
      PrimaryVersionInfo->ActiveReleaseDate[5],
      PrimaryVersionInfo->ActiveReleaseDate[6],
      PrimaryVersionInfo->ActiveReleaseDate[7],
      SecondarySocket,
      SecondaryVersionInfo->ActiveReleaseDate[0],
      SecondaryVersionInfo->ActiveReleaseDate[1],
      SecondaryVersionInfo->ActiveReleaseDate[2],
      SecondaryVersionInfo->ActiveReleaseDate[3],
      SecondaryVersionInfo->ActiveReleaseDate[4],
      SecondaryVersionInfo->ActiveReleaseDate[5],
      SecondaryVersionInfo->ActiveReleaseDate[6],
      SecondaryVersionInfo->ActiveReleaseDate[7]
      );
    Mismatch = TRUE;
  }

  PrimLen = PrimaryVersionInfo->ActiveVersionStringLength;
  SecLen  = SecondaryVersionInfo->ActiveVersionStringLength;

  if (PrimLen != SecLen) {
    PscFwVersionMismatchWarnAndLogFmt (
      "%a: %a VersionString lengths differ: primary socket %u (%u): '%.*a' vs socket %u (%u): '%.*a'\n",
      __FUNCTION__,
      ComponentName,
      (UINT32)T410_PRIMARY_SOCKET,
      PrimLen,
      (UINTN)MIN (PSC_FW_VERSION_INFO_STRING_MAX_LOG_LENGTH, PrimLen),
      PrimaryVersionInfo->ActiveVersionString,
      SecondarySocket,
      SecLen,
      (UINTN)MIN (PSC_FW_VERSION_INFO_STRING_MAX_LOG_LENGTH, SecLen),
      SecondaryVersionInfo->ActiveVersionString
      );
    return TRUE;
  }

  if (CompareMem (PrimaryVersionInfo->ActiveVersionString, SecondaryVersionInfo->ActiveVersionString, (UINTN)MIN (PSC_FW_VERSION_INFO_STRING_MAX_LENGTH, PrimLen)) != 0) {
    PscFwVersionMismatchWarnAndLogFmt (
      "%a: %a VersionString mismatch (length %u): primary socket %u: '%.*a' vs socket %u: '%.*a'\n",
      __FUNCTION__,
      ComponentName,
      PrimLen,
      (UINT32)T410_PRIMARY_SOCKET,
      (UINTN)MIN (PSC_FW_VERSION_INFO_STRING_MAX_LOG_LENGTH, PrimLen),
      PrimaryVersionInfo->ActiveVersionString,
      SecondarySocket,
      (UINTN)MIN (PSC_FW_VERSION_INFO_STRING_MAX_LOG_LENGTH, SecLen),
      SecondaryVersionInfo->ActiveVersionString
      );
    return TRUE;
  }

  return Mismatch;
}

/**
  If primary and secondary init blobs are both present, compare NV/OEM version info.

  @param[in]  SecondarySocket  Socket index; must be > T410_PRIMARY_SOCKET and < T410_MAX_SOCKETS.

  @retval TRUE   NV or OEM version info differed (warnings were logged).
  @retval FALSE  Blobs missing or both NV and OEM matched primary.
**/
STATIC
BOOLEAN
PscFwWarnSecondaryBlobVersionInfoAgainstPrimary (
  IN UINT32  SecondarySocket
  )
{
  CONST PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *PrimaryBlob;
  CONST PSC_FW_CARVEOUT_INITIALIZATION_BLOB  *SecondaryBlob;
  BOOLEAN                                    NvMismatch;
  BOOLEAN                                    OemMismatch;

  if ((SecondarySocket <= T410_PRIMARY_SOCKET) || (SecondarySocket >= T410_MAX_SOCKETS)) {
    return FALSE;
  }

  PrimaryBlob   = mPscCarveoutInitBlob[T410_PRIMARY_SOCKET];
  SecondaryBlob = mPscCarveoutInitBlob[SecondarySocket];
  if ((PrimaryBlob == NULL) || (SecondaryBlob == NULL)) {
    return FALSE;
  }

  NvMismatch  = PscFwWarnIfVersionInfoDiffersFromPrimary ("NV", SecondarySocket, &PrimaryBlob->NvVersionInfo, &SecondaryBlob->NvVersionInfo);
  OemMismatch = PscFwWarnIfVersionInfoDiffersFromPrimary ("OEM", SecondarySocket, &PrimaryBlob->OemVersionInfo, &SecondaryBlob->OemVersionInfo);

  return (BOOLEAN)(NvMismatch || OemMismatch);
}

/**
  Send a command to PSC mailbox via protocol and check response status.

  @param[in]  Socket        Socket index to select which mailbox protocol to use.
  @param[in]  Command       Pointer to command buffer.
  @param[in]  CommandSize   Size of command in bytes.
  @param[out] Response      Buffer to receive response.
  @param[in]  ResponseSize  Size of response buffer in bytes.

  @retval EFI_SUCCESS       Command sent and PSC returned OK.
  @retval EFI_NOT_FOUND     PSC Mailbox protocol not available for socket.
  @retval EFI_DEVICE_ERROR  PSC returned non-OK status.
  @retval Other             Error from DoCommand.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwMmDoMailboxCommand (
  IN UINT32                     Socket,
  IN CONST PSC_MAILBOX_COMMAND  *Command,
  IN UINTN                      CommandSize,
  OUT PSC_MAILBOX_RESPONSE      *Response,
  IN UINTN                      ResponseSize
  )
{
  EFI_STATUS                   Status;
  NVIDIA_PSC_MAILBOX_PROTOCOL  *Protocol;

  DEBUG ((DEBUG_INFO, "%a: socket %u command 0x%x (%.*a) CommandSize: %u ResponseSize: %u\n", __FUNCTION__, Socket, Command->Raw.Command, (INT32)sizeof (Command->Raw.Command), &Command->Raw.Command, CommandSize, ResponseSize));

  if ((Socket >= T410_MAX_SOCKETS) || (mPscMailboxProtocols[Socket] == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: no PSC Mailbox protocol for socket %u\n", __FUNCTION__, Socket));
    return EFI_NOT_FOUND;
  }

  Protocol = mPscMailboxProtocols[Socket];
  Status   = Protocol->DoCommand (
                         Protocol,
                         PSC_MAILBOX_DEFAULT_TIMEOUT_MS,
                         Command,
                         CommandSize,
                         Response,
                         ResponseSize
                         );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: socket %u command 0x%x (%.*a) failed: %r\n", __FUNCTION__, Socket, Command->Raw.Command, (INT32)sizeof (Command->Raw.Command), &Command->Raw.Command, Status));
    return Status;
  }

  if (Response->Raw.Status != PSC_MAILBOX_RESPONSE_OK) {
    DEBUG ((DEBUG_ERROR, "%a: socket %u command 0x%x (%.*a) returned error 0x%x (%.*a)\n", __FUNCTION__, Socket, Command->Raw.Command, (INT32)sizeof (Command->Raw.Command), &Command->Raw.Command, Response->Raw.Status, (INT32)sizeof (Response->Raw.Status), &Response->Raw.Status));
    return EFI_DEVICE_ERROR;
  }

  DEBUG ((DEBUG_INFO, "%a: socket %u command 0x%x (%.*a) complete\n", __FUNCTION__, Socket, Command->Raw.Command, (INT32)sizeof (Command->Raw.Command), &Command->Raw.Command));
  return EFI_SUCCESS;
}

/**
  MM communication handler - process PSC FW requests from DXE.

  Dispatches on CommBuffer header function code: INITIALIZE (VersionMismatch and
  VersionMismatchLog reply), BOOT_COMPLETE,
  GET_ACTIVE_FW_VERSION (Nv/Oem from primary-socket init blob), COPY_TO_CARVEOUT,
  UPDATE_FIRMWARE, GET_MEASUREMENT_DATA (full MeasurementData for requested Socket).
  Writes
  ReturnStatus into the communication buffer.

  @param[in]     DispatchHandle   Handle for this registration.
  @param[in]     RegisterContext  Context passed at registration (unused).
  @param[in, out] CommBuffer      Buffer containing PSC_FW_COMM_HEADER and payload.
  @param[in, out] CommBufferSize  Size of CommBuffer; not modified.

  @retval EFI_SUCCESS  Handler completed; check CommBuffer ReturnStatus for result.
**/
EFI_STATUS
EFIAPI
PscFwMmHandler (
  IN     EFI_HANDLE  DispatchHandle,
  IN     CONST VOID  *RegisterContext,
  IN OUT VOID        *CommBuffer,
  IN OUT UINTN       *CommBufferSize
  )
{
  PSC_FW_COMM_HEADER    *Hdr;
  UINTN                 PayloadSize;
  EFI_STATUS            Status;
  PSC_MAILBOX_COMMAND   Command;
  PSC_MAILBOX_RESPONSE  Response;

  if ((CommBuffer == NULL) || (CommBufferSize == NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: invalid buffer ptrs\n", __FUNCTION__));
    return EFI_SUCCESS;
  }

  if (*CommBufferSize < OFFSET_OF (PSC_FW_COMM_HEADER, Data)) {
    DEBUG ((DEBUG_ERROR, "%a: size %u no header\n", __FUNCTION__, *CommBufferSize));
    return EFI_SUCCESS;
  }

  Hdr               = (PSC_FW_COMM_HEADER *)CommBuffer;
  PayloadSize       = *CommBufferSize - PSC_FW_COMM_HEADER_SIZE;
  Hdr->ReturnStatus = EFI_DEVICE_ERROR;

  DEBUG ((DEBUG_INFO, "%a: request %u received, size=%u\n", __FUNCTION__, Hdr->Function, PayloadSize));

  switch (Hdr->Function) {
    case PSC_FW_COMM_FUNCTION_INITIALIZE:
    {
      PSC_FW_COMM_INITIALIZE  *Payload;

      if (PayloadSize < sizeof (PSC_FW_COMM_INITIALIZE)) {
        DEBUG ((DEBUG_ERROR, "%a: INITIALIZE PayloadSize too small: %u need %u\n", __FUNCTION__, (UINT32)PayloadSize, (UINT32)sizeof (PSC_FW_COMM_INITIALIZE)));
        Hdr->ReturnStatus = EFI_BUFFER_TOO_SMALL;
        break;
      }

      Payload                  = (PSC_FW_COMM_INITIALIZE *)Hdr->Data;
      Payload->VersionMismatch = mPscFwVersionMismatch;
      CopyMem (Payload->VersionMismatchLog, mPscFwVersionMismatchLog, sizeof (Payload->VersionMismatchLog));
      Hdr->ReturnStatus = EFI_SUCCESS;
      break;
    }
    case PSC_FW_COMM_FUNCTION_BOOT_COMPLETE:
    {
      UINTN  Socket;

      SetMem (&Command, sizeof (Command), 0);
      Command.BootComplete.Command = PSC_MAILBOX_COMMAND_CODE_BOOT_COMPLETE;
      Hdr->ReturnStatus            = EFI_SUCCESS;
      for (Socket = 0; Socket < T410_MAX_SOCKETS; Socket++) {
        SetMem (&Response, sizeof (Response), 0);
        if (mPscMailboxProtocols[Socket] == NULL) {
          continue;
        }

        Status = PscFwMmDoMailboxCommand (Socket, &Command, sizeof (Command.BootComplete), &Response, sizeof (Response.BootComplete));
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: BootComplete failed for socket %u: %r\n", __FUNCTION__, Socket, Status));
          Hdr->ReturnStatus = Status;
        } else {
          DEBUG ((DEBUG_ERROR, "BootComplete successful for socket %u\n", Socket));
        }
      }

      break;
    }
    case PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION:
    {
      CONST PSC_FW_VERSION_INFO          *VersionInfo;
      PSC_FW_COMM_GET_ACTIVE_FW_VERSION  *Payload;

      if (PayloadSize < sizeof (PSC_FW_COMM_GET_ACTIVE_FW_VERSION)) {
        DEBUG ((DEBUG_ERROR, "%a: GET_ACTIVE_FW_VERSION PayloadSize too small: %u\n", __FUNCTION__, PayloadSize));
        Hdr->ReturnStatus = EFI_INVALID_PARAMETER;
        break;
      }

      Payload = (PSC_FW_COMM_GET_ACTIVE_FW_VERSION *)Hdr->Data;
      DEBUG ((DEBUG_INFO, "%a: GET_ACTIVE_FW_VERSION id=0x%x (from init blob)\n", __FUNCTION__, Payload->FwComponentId));

      if ((Payload->FwComponentId != PSC_NV_FW_COMPONENT_ID) && (Payload->FwComponentId != PSC_OEM_FW_COMPONENT_ID)) {
        DEBUG ((DEBUG_ERROR, "%a: bad id=0x%x\n", __FUNCTION__, Payload->FwComponentId));
        Hdr->ReturnStatus = EFI_INVALID_PARAMETER;
        break;
      }

      if (mPscCarveoutInitBlob[T410_PRIMARY_SOCKET] == NULL) {
        DEBUG ((DEBUG_ERROR, "%a: no init blob for id=0x%x\n", __FUNCTION__, Payload->FwComponentId));
        Hdr->ReturnStatus = EFI_NOT_READY;
        break;
      }

      if (Payload->FwComponentId == PSC_NV_FW_COMPONENT_ID) {
        VersionInfo = &mPscCarveoutInitBlob[T410_PRIMARY_SOCKET]->NvVersionInfo;
      } else {
        VersionInfo = &mPscCarveoutInitBlob[T410_PRIMARY_SOCKET]->OemVersionInfo;
      }

      if (VersionInfo->ActiveVersionStringLength > PSC_FW_VERSION_INFO_STRING_MAX_LENGTH) {
        DEBUG ((DEBUG_ERROR, "%a: bad version string length id=0x%x: %u\n", __FUNCTION__, Payload->FwComponentId, VersionInfo->ActiveVersionStringLength));
        Hdr->ReturnStatus = EFI_INVALID_PARAMETER;
        break;
      }

      CopyMem (&Payload->VersionInfo, VersionInfo, sizeof (PSC_FW_VERSION_INFO));
      Hdr->ReturnStatus = EFI_SUCCESS;
      break;
    }
    case PSC_FW_COMM_FUNCTION_COPY_TO_CARVEOUT:
    {
      Hdr->ReturnStatus = EFI_UNSUPPORTED;
      break;
    }
    case PSC_FW_COMM_FUNCTION_UPDATE_FIRMWARE:
    {
      Hdr->ReturnStatus = EFI_UNSUPPORTED;
      break;
    }
    case PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA:
    {
      PSC_FW_COMM_GET_MEASUREMENT_DATA  *Payload;
      UINT32                            MeasurementSize;
      UINT32                            BlobSocket;

      if (PayloadSize < OFFSET_OF (PSC_FW_COMM_GET_MEASUREMENT_DATA, MeasurementData)) {
        DEBUG ((DEBUG_ERROR, "%a: GET_MEASUREMENT_DATA PayloadSize too small: %u\n", __FUNCTION__, PayloadSize));
        Hdr->ReturnStatus = EFI_INVALID_PARAMETER;
        break;
      }

      Payload = (PSC_FW_COMM_GET_MEASUREMENT_DATA *)Hdr->Data;

      if (Payload->MaxLength > PSC_FW_MEASUREMENT_DATA_MAX) {
        DEBUG ((DEBUG_ERROR, "%a: GET_MEASUREMENT_DATA bad MaxLength: %u\n", __FUNCTION__, (UINT32)Payload->MaxLength));
        Hdr->ReturnStatus = EFI_INVALID_PARAMETER;
        break;
      }

      if (PayloadSize < OFFSET_OF (PSC_FW_COMM_GET_MEASUREMENT_DATA, MeasurementData) + Payload->MaxLength) {
        DEBUG ((DEBUG_ERROR, "%a: GET_MEASUREMENT_DATA buffer vs PayloadSize: MaxLength=%u PayloadSize=%u\n", __FUNCTION__, (UINT32)Payload->MaxLength, (UINT32)PayloadSize));
        Hdr->ReturnStatus = EFI_INVALID_PARAMETER;
        break;
      }

      BlobSocket = Payload->Socket;
      if (BlobSocket >= T410_MAX_SOCKETS) {
        DEBUG ((DEBUG_ERROR, "%a: GET_MEASUREMENT_DATA bad Socket %u\n", __FUNCTION__, BlobSocket));
        Hdr->ReturnStatus = EFI_INVALID_PARAMETER;
        break;
      }

      if (mPscCarveoutInitBlob[BlobSocket] == NULL) {
        DEBUG ((DEBUG_ERROR, "%a: GET_MEASUREMENT_DATA no init blob for socket %u\n", __FUNCTION__, BlobSocket));
        Hdr->ReturnStatus = EFI_NOT_READY;
        break;
      }

      MeasurementSize = mPscCarveoutInitBlob[BlobSocket]->MeasurementSize;

      if (Payload->MaxLength < MeasurementSize) {
        DEBUG ((DEBUG_ERROR, "%a: GET_MEASUREMENT_DATA buffer too small: %u < %u\n", __FUNCTION__, (UINT32)Payload->MaxLength, MeasurementSize));
        Hdr->ReturnStatus = EFI_BAD_BUFFER_SIZE;
        break;
      }

      CopyMem (Payload->MeasurementData, mPscCarveoutInitBlob[BlobSocket]->MeasurementData, MeasurementSize);
      Payload->Length   = MeasurementSize;
      Hdr->ReturnStatus = EFI_SUCCESS;
      break;
    }
    default:
      Hdr->ReturnStatus = EFI_UNSUPPORTED;
      DEBUG ((DEBUG_ERROR, "%a: unsupported request: %u\n", __FUNCTION__, Hdr->Function));
      break;
  }

  DEBUG ((DEBUG_INFO, "%a: request %u complete: %r\n", __FUNCTION__, Hdr->Function, Hdr->ReturnStatus));

  return EFI_SUCCESS;
}

/**
  Standalone MM entry point - locate PSC mailbox, carveout, and register handler.

  Locates up to T410_MAX_SOCKETS PSC Mailbox protocol instances and saves them;
  queries each mss-security-sys device region for MSS base/size and PSC carveout
  base/size, copies the PSC initialization blob per socket via PscFwGetBlob. After
  that loop, iterates socket indices 0 .. T410_MAX_SOCKETS - 1 and compares each
  secondary socket's NV/OEM PSC_FW_VERSION_INFO to T410_PRIMARY_SOCKET when both
  blobs exist (DEBUG_WARN on mismatch, text saved to mPscFwVersionMismatchLog, and a
  single summary WARN if any mismatch). Registers MmiHandler for
  gNVIDIAPscFwProtocolGuid. GET_ACTIVE_FW_VERSION uses the primary socket init blob
  only; GET_MEASUREMENT_DATA selects blob by Socket in the comm payload.

  @param[in]  ImageHandle   Image handle for this driver.
  @param[in]  MmSystemTable MM system table.

  @retval EFI_SUCCESS             Handler registered.
  @retval EFI_UNSUPPORTED         Mailbox count 0 or > T410_MAX_SOCKETS, region invalid, or init blob version unsupported.
  @retval EFI_INVALID_PARAMETER   Carveout base/size invalid.
  @retval EFI_VOLUME_CORRUPTED    Init blob magic or size fields invalid.
  @retval EFI_BAD_BUFFER_SIZE     Carveout too small for the blob header.
  @retval EFI_OUT_OF_RESOURCES    Init blob allocation failed.
  @retval Other                   LocateHandle, HandleProtocol, or MmiHandlerRegister failed.
**/
EFI_STATUS
EFIAPI
PscFwStandaloneMmInitialize (
  IN EFI_HANDLE           ImageHandle,
  IN EFI_MM_SYSTEM_TABLE  *MmSystemTable
  )
{
  EFI_STATUS                   Status;
  EFI_HANDLE                   HandleBuffer[T410_MAX_SOCKETS];
  UINTN                        HandleBufferSize = sizeof (HandleBuffer);
  UINTN                        NumHandles       = 0;
  UINTN                        Index;
  UINT32                       *SocketIdProtocol;
  UINT32                       Socket;
  NVIDIA_PSC_MAILBOX_PROTOCOL  *Protocol        = NULL;
  EFI_HANDLE                   DispatcherHandle = NULL;
  EFI_MM_DEVICE_REGION         *Region          = NULL;
  UINT32                       NumRegions;
  UINT32                       RegionIndex;
  PHYSICAL_ADDRESS             MssBaseAddr;
  PHYSICAL_ADDRESS             CarveoutBaseAddr;
  UINT64                       CarveoutSize;
  UINT64                       CarveoutSize128K;
  UINT64                       CarveoutSize4K;
  UINT32                       OtherSocket;

  SetMem (mPscMailboxProtocols, sizeof (mPscMailboxProtocols), 0);
  mPscFwVersionMismatch = FALSE;
  PscFwClearVersionMismatchLog ();

  Status = gMmst->MmLocateHandle (
                    ByProtocol,
                    &gNVIDIAPscMailboxProtocolGuid,
                    NULL,
                    &HandleBufferSize,
                    HandleBuffer
                    );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: LocateHandle failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

  NumHandles = HandleBufferSize / sizeof (EFI_HANDLE);
  if ((NumHandles == 0) || (NumHandles > T410_MAX_SOCKETS)) {
    DEBUG ((DEBUG_ERROR, "%a: invalid mailbox protocol count: %u\n", __FUNCTION__, (UINT32)NumHandles));
    Status = EFI_UNSUPPORTED;
    goto Done;
  }

  for (Index = 0; Index < NumHandles; Index++) {
    Protocol = NULL;
    Status   = gMmst->MmHandleProtocol (
                        HandleBuffer[Index],
                        &gNVIDIAPscMailboxProtocolGuid,
                        (VOID **)&Protocol
                        );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: HandleProtocol failed for handle %u: %r\n", __FUNCTION__, (UINT32)Index, Status));
      goto Done;
    }

    SocketIdProtocol = NULL;
    Status           = gMmst->MmHandleProtocol (
                                HandleBuffer[Index],
                                &gNVIDIASocketIdProtocolGuid,
                                (VOID **)&SocketIdProtocol
                                );
    if (EFI_ERROR (Status) || (SocketIdProtocol == NULL)) {
      DEBUG ((DEBUG_ERROR, "%a: SocketId protocol failed for handle %u: %r\n", __FUNCTION__, (UINT32)Index, Status));
      goto Done;
    }

    Socket = *SocketIdProtocol;
    if (Socket >= T410_MAX_SOCKETS) {
      DEBUG ((DEBUG_ERROR, "%a: invalid socket %u for handle %u\n", __FUNCTION__, Socket, (UINT32)Index));
      Status = EFI_INVALID_PARAMETER;
      goto Done;
    }

    mPscMailboxProtocols[Socket] = Protocol;
  }

  DEBUG ((DEBUG_INFO, "%a: found %u mailbox protocol(s)\n", __FUNCTION__, NumHandles));

  NV_ASSERT_RETURN (mPscMailboxProtocols[T410_PRIMARY_SOCKET] != NULL, return EFI_UNSUPPORTED, "%a: no PSC Mailbox protocol for socket %u\n", __FUNCTION__, T410_PRIMARY_SOCKET);

  Status = GetDeviceTypeRegions ("mss-security-sys", &Region, &NumRegions);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: mss-security-sys region failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

  DEBUG ((DEBUG_INFO, "%a: found %u mss-security-sys region(s)\n", __FUNCTION__, NumRegions));

  if ((NumRegions == 0) || (NumRegions > T410_MAX_SOCKETS)) {
    DEBUG ((DEBUG_ERROR, "%a: invalid NumRegions %u\n", __FUNCTION__, NumRegions));
    Status = EFI_INVALID_PARAMETER;
    goto Done;
  }

  if (NumRegions > (UINT32)NumHandles) {
    DEBUG ((DEBUG_ERROR, "%a: MSS regions %u exceed mailbox instances %u\n", __FUNCTION__, NumRegions, (UINT32)NumHandles));
    Status = EFI_UNSUPPORTED;
    goto Done;
  }

  PscFwClearCarveoutInitBlob ();

  for (RegionIndex = 0; RegionIndex < NumRegions; RegionIndex++) {
    Socket = GetDeviceSocketNum (Region[RegionIndex].DeviceRegionName);
    if (Socket >= T410_MAX_SOCKETS) {
      DEBUG ((DEBUG_ERROR, "%a: invalid socket %u for mss-security-sys region %u (%a)\n", __FUNCTION__, Socket, RegionIndex, Region[RegionIndex].DeviceRegionName));
      Status = EFI_INVALID_PARAMETER;
      goto Done;
    }

    MssBaseAddr = Region[RegionIndex].DeviceRegionStart;

    CarveoutBaseAddr  = MmioRead32 (MssBaseAddr + T410_MSS_CARVEOUT17_BOM_LO_OFFSET);
    CarveoutBaseAddr |= ((PHYSICAL_ADDRESS)MmioRead32 (MssBaseAddr + T410_MSS_CARVEOUT17_BOM_HI_OFFSET) << 32);
    CarveoutSize128K  = MmioBitFieldRead32 (MssBaseAddr + T410_MSS_CARVEOUT17_SIZE_OFFSET, T410_MSS_CARVEOUT17_SIZE_128K_START_BIT, T410_MSS_CARVEOUT17_SIZE_128K_END_BIT);
    CarveoutSize4K    = MmioBitFieldRead32 (MssBaseAddr + T410_MSS_CARVEOUT17_SIZE_OFFSET, T410_MSS_CARVEOUT17_SIZE_4K_START_BIT, T410_MSS_CARVEOUT17_SIZE_4K_END_BIT);
    CarveoutSize      = (CarveoutSize128K << T410_MSS_CARVEOUT17_SIZE_128K_SHIFT) | (CarveoutSize4K << T410_MSS_CARVEOUT17_SIZE_4K_SHIFT);
    if ((CarveoutSize < SIZE_4KB) || (CarveoutBaseAddr == 0)) {
      DEBUG ((DEBUG_ERROR, "%a: invalid CO socket %u: %lx/%lx\n", __FUNCTION__, Socket, CarveoutBaseAddr, CarveoutSize));
      Status = EFI_INVALID_PARAMETER;
      goto Done;
    }

    CarveoutBaseAddr += T410_DRAM_STRIDE * Socket;

    mPscCarveoutBaseAddr[Socket] = CarveoutBaseAddr;
    mPscCarveoutSize[Socket]     = CarveoutSize;

    DEBUG ((
      DEBUG_INFO,
      "%a: socket %u mss-security-sys 0x%lx/0x%x carveout 0x%lx/0x%lx\n",
      __FUNCTION__,
      Socket,
      MssBaseAddr,
      Region[RegionIndex].DeviceRegionSize,
      mPscCarveoutBaseAddr[Socket],
      mPscCarveoutSize[Socket]
      ));

    Status = PscFwGetBlob (
               mPscCarveoutBaseAddr[Socket],
               mPscCarveoutSize[Socket],
               &mPscCarveoutInitBlob[Socket],
               &mPscCarveoutInitBlobSize[Socket]
               );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: PscFwGetBlob socket %u failed: %r\n", __FUNCTION__, Socket, Status));
      goto Done;
    }
  }

  for (OtherSocket = 0; OtherSocket < T410_MAX_SOCKETS; OtherSocket++) {
    if (OtherSocket != T410_PRIMARY_SOCKET) {
      if (PscFwWarnSecondaryBlobVersionInfoAgainstPrimary (OtherSocket)) {
        mPscFwVersionMismatch = TRUE;
      }
    }
  }

  if (mPscFwVersionMismatch) {
    PscFwVersionMismatchWarnAndLogFmt (
      "%a: PSC FW init blob version mismatch between primary socket %u vs one or more secondary sockets\n",
      __FUNCTION__,
      (UINT32)T410_PRIMARY_SOCKET
      );
  }

  Status = gMmst->MmiHandlerRegister (PscFwMmHandler, &gNVIDIAPscFwProtocolGuid, &DispatcherHandle);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: MmiHandlerRegister failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

Done:
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: failed: %r\n", __FUNCTION__, Status));
    mPscFwVersionMismatch = FALSE;
    PscFwClearVersionMismatchLog ();
    SetMem (mPscMailboxProtocols, sizeof (mPscMailboxProtocols), 0);
    SetMem (mPscCarveoutBaseAddr, sizeof (mPscCarveoutBaseAddr), 0);
    SetMem (mPscCarveoutSize, sizeof (mPscCarveoutSize), 0);
    PscFwClearCarveoutInitBlob ();
  }

  if (Region != NULL) {
    FreePool (Region);
  }

  return Status;
}
