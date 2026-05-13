/** @file

  PSC FW protocol over MM communication DXE runtime driver

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcdLib.h>
#include <Library/NVIDIADebugLib.h>
#include <Library/PscFwLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Protocol/MmCommunication2.h>
#include <Protocol/PscFwProtocol.h>
#include "PscFwMmComm.h"

#define PSC_FW_PRIVATE_SIGNATURE  SIGNATURE_32 ('P','S','C','F')
#define PSC_FW_PRIVATE_FROM_THIS(a)  CR (a, PSC_FW_PRIVATE, Protocol, PSC_FW_PRIVATE_SIGNATURE)

#define PSC_FW_MM_VERSION_MISMATCH_LOG_CHUNK  256

typedef struct {
  UINT32                    Signature;
  NVIDIA_PSC_FW_PROTOCOL    Protocol;
} PSC_FW_PRIVATE;

STATIC PSC_FW_PRIVATE  mPrivate = { 0 };

EFI_MM_COMMUNICATION2_PROTOCOL  *mPscFwMmCommProtocol;
VOID                            *mPscFwMmCommBuffer         = NULL;
VOID                            *mPscFwMmCommBufferPhysical = NULL;

/**
  Notify PSC FW that boot is complete (NVIDIA_PSC_FW_PROTOCOL.BootComplete).

  @param[in]  This  Protocol instance.

  @retval EFI_SUCCESS            Boot complete sent successfully.
  @retval EFI_INVALID_PARAMETER  This is NULL or invalid instance.
  @retval Other                  Error from communication or MM handler.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwMmBootComplete (
  IN NVIDIA_PSC_FW_PROTOCOL  *This
  )
{
  PSC_FW_PRIVATE  *Private;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = PSC_FW_PRIVATE_FROM_THIS (This);
  if (Private != &mPrivate) {
    return EFI_INVALID_PARAMETER;
  }

  return PscFwMmSendBootComplete ();
}

/**
  Get active firmware version (NVIDIA_PSC_FW_PROTOCOL.GetActiveFwVersion).

  @param[in]   This           Protocol instance.
  @param[in]   FwComponentId  Component ID (e.g. PSC_NV_FW_COMPONENT_ID, PSC_OEM_FW_COMPONENT_ID).
  @param[out]  VersionInfo    Receives full PSC_FW_VERSION_INFO.

  @retval EFI_SUCCESS            Version info returned.
  @retval EFI_INVALID_PARAMETER  This or VersionInfo NULL; or invalid instance.
  @retval Other                  Error from communication or MM handler.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwMmGetActiveFwVersion (
  IN  NVIDIA_PSC_FW_PROTOCOL  *This,
  IN UINT32                   FwComponentId,
  OUT PSC_FW_VERSION_INFO     *VersionInfo
  )
{
  PSC_FW_PRIVATE  *Private;

  if ((This == NULL) || (VersionInfo == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Private = PSC_FW_PRIVATE_FROM_THIS (This);
  if (Private != &mPrivate) {
    return EFI_INVALID_PARAMETER;
  }

  return PscFwMmSendGetActiveFwVersion (FwComponentId, VersionInfo);
}

/**
  Copy data to PSC carveout (NVIDIA_PSC_FW_PROTOCOL.CopyToCarveout).

  @param[in]  This    Protocol instance.
  @param[in]  Offset  Offset in carveout to write.
  @param[in]  Data    Data to copy; may be NULL if Length is 0.
  @param[in]  Length  Number of bytes to copy.

  @retval EFI_SUCCESS            Copy request sent and completed.
  @retval EFI_INVALID_PARAMETER  This NULL, or Data NULL with non-zero Length; or invalid instance.
  @retval Other                  Error from communication or MM handler.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwMmCopyToCarveout (
  IN NVIDIA_PSC_FW_PROTOCOL  *This,
  IN UINTN                   Offset,
  IN CONST VOID              *Data,
  IN UINTN                   Length
  )
{
  PSC_FW_PRIVATE  *Private;

  if ((This == NULL) || ((Data == NULL) && (Length != 0))) {
    return EFI_INVALID_PARAMETER;
  }

  Private = PSC_FW_PRIVATE_FROM_THIS (This);
  if (Private != &mPrivate) {
    return EFI_INVALID_PARAMETER;
  }

  return PscFwMmSendCopyToCarveout (Offset, Data, Length);
}

/**
  Trigger PSC firmware update (NVIDIA_PSC_FW_PROTOCOL.UpdateFirmware).

  @param[in]  This  Protocol instance.

  @retval EFI_SUCCESS            Update request sent successfully.
  @retval EFI_INVALID_PARAMETER  This is NULL or invalid instance.
  @retval Other                  Error from communication or MM handler.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwMmUpdateFirmware (
  IN NVIDIA_PSC_FW_PROTOCOL  *This
  )
{
  PSC_FW_PRIVATE  *Private;

  if (This == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Private = PSC_FW_PRIVATE_FROM_THIS (This);
  if (Private != &mPrivate) {
    return EFI_INVALID_PARAMETER;
  }

  return PscFwMmSendUpdateFirmware ();
}

/**
  Read PSC carveout initialization measurement data (NVIDIA_PSC_FW_PROTOCOL.GetMeasurementData).

  @param[in]      This              Protocol instance.
  @param[in]      Socket            Socket index whose init blob measurement is read.
  @param[out]     MeasurementData   Buffer to receive measurement bytes.
  @param[in, out] Length            On input, size of MeasurementData; must be >= blob MeasurementSize.

  @retval EFI_SUCCESS               Full measurement returned.
  @retval EFI_INVALID_PARAMETER     This, MeasurementData, or Length invalid.
  @retval Other                     Error from communication or MM handler.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwMmGetMeasurementData (
  IN NVIDIA_PSC_FW_PROTOCOL  *This,
  IN UINT32                  Socket,
  OUT UINT8                  *MeasurementData,
  IN OUT UINTN               *Length
  )
{
  PSC_FW_PRIVATE  *Private;

  if ((This == NULL) || (MeasurementData == NULL) || (Length == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Private = PSC_FW_PRIVATE_FROM_THIS (This);
  if (Private != &mPrivate) {
    return EFI_INVALID_PARAMETER;
  }

  return PscFwMmSendGetMeasurementData (Socket, MeasurementData, Length);
}

/**
  DXE driver entry point - locate MM communication, initialize PSC FW, install protocol.

  Allocates communication buffer, sends initialize to Standalone MM, and installs
  NVIDIA PSC FW protocol on a new handle.

  @param[in]  ImageHandle  Image handle for this driver.
  @param[in]  SystemTable  Pointer to the EFI system table.

  @retval EFI_SUCCESS             Protocol installed.
  @retval EFI_NOT_FOUND           MmCommunication2 protocol not found.
  @retval EFI_OUT_OF_RESOURCES    Communication buffer allocation failed.
  @retval Other                   Initialize or InstallMultipleProtocolInterfaces failed.
**/
EFI_STATUS
EFIAPI
PscFwMmDxeInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS           Status;
  PSC_FW_PRIVATE       *Private;
  EFI_HANDLE           Handle;
  TEGRA_PLATFORM_TYPE  PlatformType;
  BOOLEAN              PscFwVersionMismatchFromMm;
  CHAR8                *PscFwVersionMismatchLogFromMm = NULL;

  PlatformType = TegraGetPlatform ();
  if (PlatformType == TEGRA_PLATFORM_VDK) {
    DEBUG ((DEBUG_INFO, "%a: sim detected\n", __FUNCTION__));
    return EFI_UNSUPPORTED;
  }

  Status = gBS->LocateProtocol (
                  &gEfiMmCommunication2ProtocolGuid,
                  NULL,
                  (VOID **)&mPscFwMmCommProtocol
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate MmCommunication2: %r\n", __FUNCTION__, Status));
    return Status;
  }

  mPscFwMmCommBuffer = AllocateRuntimePool (PSC_FW_COMM_BUFFER_SIZE);
  if (mPscFwMmCommBuffer == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: CommBuffer allocation failed\n", __FUNCTION__));
    return EFI_OUT_OF_RESOURCES;
  }

  mPscFwMmCommBufferPhysical = mPscFwMmCommBuffer;

  PscFwVersionMismatchLogFromMm = AllocateZeroPool (PSC_FW_VERSION_MISMATCH_LOG_SIZE + 1); // +1 for null terminator
  if (PscFwVersionMismatchLogFromMm == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: MismatchLog allocation failed\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto Done;
  }

  Status = PscFwMmSendInitialize (&PscFwVersionMismatchFromMm, PscFwVersionMismatchLogFromMm, PSC_FW_VERSION_MISMATCH_LOG_SIZE);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Initialize failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

  if (PscFwVersionMismatchFromMm) {
    UINTN  LogOffset;
    UINTN  LogLen;
    UINTN  ThisChunk;

    DEBUG ((DEBUG_WARN, "%a: PSC FW cross-socket version mismatch reported by Standalone MM:\n", __FUNCTION__));

    LogLen = AsciiStrLen (PscFwVersionMismatchLogFromMm);
    for (LogOffset = 0; LogOffset < LogLen; LogOffset += PSC_FW_MM_VERSION_MISMATCH_LOG_CHUNK) {
      ThisChunk = MIN (PSC_FW_MM_VERSION_MISMATCH_LOG_CHUNK, LogLen - LogOffset);
      DEBUG ((DEBUG_WARN, "%.*a", (UINTN)ThisChunk, &PscFwVersionMismatchLogFromMm[LogOffset]));
    }

    DEBUG ((DEBUG_WARN, "\n"));
    if (PcdGetBool (PcdHaltOnCrossSocketFwVersionMismatch)) {
      DEBUG ((DEBUG_WARN, "%a: Halting on cross-socket PSC FW version mismatch\n", __FUNCTION__));
      CpuDeadLoop ();
    } else {
      DEBUG ((DEBUG_WARN, "%a: Continuing boot using socket 0 version info\n", __FUNCTION__));
    }
  }

  Private                              = &mPrivate;
  Private->Signature                   = PSC_FW_PRIVATE_SIGNATURE;
  Private->Protocol.BootComplete       = PscFwMmBootComplete;
  Private->Protocol.GetActiveFwVersion = PscFwMmGetActiveFwVersion;
  Private->Protocol.CopyToCarveout     = PscFwMmCopyToCarveout;
  Private->Protocol.UpdateFirmware     = PscFwMmUpdateFirmware;
  Private->Protocol.GetMeasurementData = PscFwMmGetMeasurementData;

  Handle = NULL;
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gNVIDIAPscFwProtocolGuid,
                  &Private->Protocol,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Install protocol failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

  // TODO: move to FmpPscFwLib
  PscFwMmGetAndSetVersionInfo ();

Done:
  if (EFI_ERROR (Status)) {
    if (mPscFwMmCommBuffer != NULL) {
      FreePool (mPscFwMmCommBuffer);
      mPscFwMmCommBuffer         = NULL;
      mPscFwMmCommBufferPhysical = NULL;
    }
  }

  if (PscFwVersionMismatchLogFromMm != NULL) {
    FreePool (PscFwVersionMismatchLogFromMm);
    PscFwVersionMismatchLogFromMm = NULL;
  }

  DEBUG ((DEBUG_INFO, "%a: Exiting with Status=%r\n", __FUNCTION__, Status));
  return Status;
}
