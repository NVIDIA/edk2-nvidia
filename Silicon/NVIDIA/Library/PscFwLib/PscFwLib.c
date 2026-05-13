/** @file

  PSC FW library

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <PiDxe.h>
#include <Uefi/UefiBaseType.h>
#include <Uefi/UefiSpec.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/HobLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/PrintLib.h>
#include <Library/PcdLib.h>
#include <Library/PscFwLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/PscFwProtocol.h>

#define PSC_FW_LIB_SYSTEM_VERSION_STRING_LENGTH_MAX  255

STATIC BOOLEAN                 mPscFwLibInitialized = FALSE;
STATIC NVIDIA_PSC_FW_PROTOCOL  *mPscFwProtocol      = NULL;

/**
  Locate PSC FW protocol interface.

  @retval EFI_SUCCESS     Operation completed normally.
  @retval Others          Failure occurred.

**/
STATIC
EFI_STATUS
EFIAPI
PscFwLocateProtocol (
  VOID
  )
{
  EFI_STATUS  Status;

  Status = gBS->LocateProtocol (
                  &gNVIDIAPscFwProtocolGuid,
                  NULL,
                  (VOID **)&mPscFwProtocol
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: LocateProtocol failed for gNVIDIAPscFwProtocolGuid: %r\n",
      __FUNCTION__,
      Status
      ));
    return Status;
  }

  DEBUG ((DEBUG_INFO, "%a: PSC FW Protocol located successfully\n", __FUNCTION__));

  return EFI_SUCCESS;
}

/**
  Initialize PSC FW library - locate protocol and set initialized flag.

  @retval EFI_SUCCESS  Library initialized or already initialized.
  @retval Other        PscFwLocateProtocol failed.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwLibInit (
  VOID
  )
{
  EFI_STATUS  Status;

  if (mPscFwLibInitialized) {
    return EFI_SUCCESS;
  }

  Status = PscFwLocateProtocol ();
  if (EFI_ERROR (Status)) {
    return Status;
  }

  mPscFwLibInitialized = TRUE;

  return EFI_SUCCESS;
}

/**
  Ensure PSC FW protocol is located and ready for use.

  @retval EFI_SUCCESS     Protocol ready.
  @retval EFI_NOT_READY   Protocol pointer is NULL after init.
  @retval Other           PscFwLibInit failed.
**/
STATIC
EFI_STATUS
EFIAPI
PscFwSetupProtocol (
  VOID
  )
{
  EFI_STATUS  Status;

  Status = PscFwLibInit ();
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PscFwLibInit failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (mPscFwProtocol == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PSC FW Protocol is NULL\n", __FUNCTION__));
    return EFI_NOT_READY;
  }

  return EFI_SUCCESS;
}

/**
  Send boot complete notification to PSC FW via protocol.

  @retval EFI_SUCCESS   Boot complete sent successfully.
  @retval Other         Protocol setup or BootComplete call failed.
**/
EFI_STATUS
EFIAPI
PscFwSendBootComplete (
  VOID
  )
{
  EFI_STATUS           Status;
  TEGRA_PLATFORM_TYPE  PlatformType;

  PlatformType = TegraGetPlatform ();
  if (PlatformType == TEGRA_PLATFORM_VDK) {
    DEBUG ((DEBUG_INFO, "%a: sim detected\n", __FUNCTION__));
    return EFI_UNSUPPORTED;
  }

  Status = PscFwSetupProtocol ();
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PscFwSetupProtocol failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

  DEBUG ((DEBUG_INFO, "%a: Calling BootComplete\n", __FUNCTION__));

  Status = mPscFwProtocol->BootComplete (mPscFwProtocol);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: BootComplete failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

Done:
  DEBUG ((DEBUG_INFO, "%a: BootComplete completed: %r\n", __FUNCTION__, Status));

  ASSERT_EFI_ERROR (Status);
  return Status;
}

/**
  Read PSC carveout initialization measurement data via protocol.

  Allocates a buffer of PSC_FW_MEASUREMENT_DATA_MAX bytes, fills it via
  GetMeasurementData for the given socket, and returns it to the caller. The caller
  must FreePool *MeasurementData when successful.

  @param[in]  Socket            Socket index whose measurement is read.
  @param[out] MeasurementData  On success, pointer to allocated measurement bytes.
  @param[out] MeasurementSize  On success, number of valid bytes (from firmware).

  @retval EFI_SUCCESS               Measurement data returned.
  @retval EFI_INVALID_PARAMETER     MeasurementData or MeasurementSize is NULL.
  @retval EFI_OUT_OF_RESOURCES      Allocation failed.
  @retval Others                    Protocol setup or GetMeasurementData failed.
**/
EFI_STATUS
EFIAPI
PscFwGetMeasurementData (
  IN UINT32  Socket,
  OUT UINT8  **MeasurementData,
  OUT UINTN  *MeasurementSize
  )
{
  EFI_STATUS  Status;
  UINTN       Length;
  UINT8       *Buf = NULL;

  if ((MeasurementData == NULL) || (MeasurementSize == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *MeasurementData = NULL;
  *MeasurementSize = 0;

  Status = PscFwSetupProtocol ();
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PscFwSetupProtocol failed: %r\n", __FUNCTION__, Status));
    goto Done;
  }

  Buf = AllocatePool (PSC_FW_MEASUREMENT_DATA_MAX);
  if (Buf == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: AllocatePool %u failed\n", __FUNCTION__, PSC_FW_MEASUREMENT_DATA_MAX));
    Status = EFI_OUT_OF_RESOURCES;
    goto Done;
  }

  Length = PSC_FW_MEASUREMENT_DATA_MAX;
  DEBUG ((DEBUG_INFO, "%a: socket %u Calling GetMeasurementData Length=%u\n", __FUNCTION__, Socket, (UINT32)Length));

  Status = mPscFwProtocol->GetMeasurementData (mPscFwProtocol, Socket, Buf, &Length);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: %u GetMeasurementData failed: %r\n", __FUNCTION__, Socket, Status));
    FreePool (Buf);
    goto Done;
  }

  *MeasurementData = Buf;
  *MeasurementSize = Length;

Done:
  DEBUG ((DEBUG_INFO, "%a: %u completed: %r\n", __FUNCTION__, Socket, Status));

  return Status;
}

/**
  Get PSC measurement list for all present sockets.

  Returns socket-ordered measurement entries only. The per-socket NumMeasurements
  fields are consumed for validation and are not included in the returned array.
  Only sockets marked enabled by platform resource data are queried. The caller must
  FreePool *Measurements when successful.

  @param[out] NumMeasurements  Number of returned measurement entries.
  @param[out] Measurements     On success, allocated measurement entries.

  @retval EFI_SUCCESS             Measurement entries returned.
  @retval EFI_INVALID_PARAMETER   NumMeasurements or Measurements is NULL.
  @retval EFI_NOT_FOUND           No present socket returned measurement entries.
  @retval EFI_BAD_BUFFER_SIZE     PSC measurement data has invalid size or count.
  @retval EFI_OUT_OF_RESOURCES    Allocation failed.
  @retval Others                  PSC measurement retrieval failed.
**/
EFI_STATUS
EFIAPI
PscFwGetMeasurementList (
  OUT UINT32                     *NumMeasurements,
  OUT PSC_FW_MEASUREMENT_SHA384  **Measurements
  )
{
  EFI_STATUS                    Status;
  VOID                          *Hob;
  TEGRA_PLATFORM_RESOURCE_INFO  *PlatformResourceInfo;
  UINT32                        Socket;
  UINT8                         *SocketMeasurementData;
  UINTN                         SocketMeasurementDataSize;
  CONST PSC_FW_TPM_COMMIT_LOG   *SocketCommitLog;
  UINTN                         CommitLogHeaderSize;
  PSC_FW_MEASUREMENT_SHA384     *NewMeasurements;
  UINT32                        NewNumMeasurements;
  UINTN                         SocketMeasurementsSize;
  UINTN                         NewMeasurementsSize;

  Status = EFI_SUCCESS;

  if ((NumMeasurements == NULL) || (Measurements == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *NumMeasurements    = 0;
  *Measurements       = NULL;
  CommitLogHeaderSize = OFFSET_OF (PSC_FW_TPM_COMMIT_LOG, Measurements);

  Hob = GetFirstGuidHob (&gNVIDIAPlatformResourceDataGuid);
  if ((Hob == NULL) || (GET_GUID_HOB_DATA_SIZE (Hob) != sizeof (TEGRA_PLATFORM_RESOURCE_INFO))) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get platform resource HOB\n", __FUNCTION__));
    return EFI_NOT_FOUND;
  }

  PlatformResourceInfo = (TEGRA_PLATFORM_RESOURCE_INFO *)GET_GUID_HOB_DATA (Hob);
  if ((PlatformResourceInfo->SocketMask & BIT0) == 0) {
    DEBUG ((DEBUG_ERROR, "%a: socket 0 is not enabled, SocketMask=0x%x\n", __FUNCTION__, PlatformResourceInfo->SocketMask));
    ASSERT (FALSE);
    return EFI_NOT_FOUND;
  }

  for (Socket = 0; Socket < PSC_FW_MAX_MEASUREMENT_SOCKETS; Socket++) {
    if ((PlatformResourceInfo->SocketMask & (1U << Socket)) == 0) {
      continue;
    }

    SocketMeasurementData     = NULL;
    SocketMeasurementDataSize = 0;

    Status = PscFwGetMeasurementData (Socket, &SocketMeasurementData, &SocketMeasurementDataSize);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get socket %u PSC measurement data: %r\n", __FUNCTION__, Socket, Status));
      if (Socket == 0) {
        ASSERT (FALSE);
      }

      break;
    }

    if ((SocketMeasurementData == NULL) || (SocketMeasurementDataSize < CommitLogHeaderSize)) {
      DEBUG ((DEBUG_ERROR, "%a: socket %u PSC measurement data is invalid\n", __FUNCTION__, Socket));
      Status = EFI_BAD_BUFFER_SIZE;
      break;
    }

    SocketCommitLog = (CONST PSC_FW_TPM_COMMIT_LOG *)SocketMeasurementData;
    if (SocketCommitLog->NumMeasurements == 0) {
      DEBUG ((DEBUG_ERROR, "%a: socket %u returned no PSC measurements\n", __FUNCTION__, Socket));
      Status = EFI_NOT_FOUND;
      break;
    }

    SocketMeasurementsSize = (UINTN)SocketCommitLog->NumMeasurements * sizeof (SocketCommitLog->Measurements[0]);
    if ((SocketMeasurementsSize / sizeof (SocketCommitLog->Measurements[0])) != SocketCommitLog->NumMeasurements) {
      DEBUG ((DEBUG_ERROR, "%a: socket %u PSC measurement count 0x%x would overflow\n", __FUNCTION__, Socket, SocketCommitLog->NumMeasurements));
      Status = EFI_BAD_BUFFER_SIZE;
      break;
    }

    if ((SocketMeasurementsSize > (MAX_UINTN - CommitLogHeaderSize)) ||
        (SocketMeasurementDataSize < CommitLogHeaderSize + SocketMeasurementsSize))
    {
      DEBUG ((DEBUG_ERROR, "%a: PSC measurement data size 0x%lx too small\n", __FUNCTION__, SocketMeasurementDataSize));
      Status = EFI_BAD_BUFFER_SIZE;
      break;
    }

    if (SocketCommitLog->NumMeasurements > (MAX_UINT32 - *NumMeasurements)) {
      DEBUG ((DEBUG_ERROR, "%a: socket %u PSC measurement total would overflow\n", __FUNCTION__, Socket));
      Status = EFI_BAD_BUFFER_SIZE;
      break;
    }

    NewNumMeasurements  = *NumMeasurements + SocketCommitLog->NumMeasurements;
    NewMeasurementsSize = (UINTN)NewNumMeasurements * sizeof (**Measurements);
    if ((NewMeasurementsSize / sizeof (**Measurements)) != NewNumMeasurements) {
      DEBUG ((DEBUG_ERROR, "%a: PSC measurement allocation size would overflow\n", __FUNCTION__));
      Status = EFI_BAD_BUFFER_SIZE;
      break;
    }

    NewMeasurements = ReallocatePool (
                        (UINTN)*NumMeasurements * sizeof (**Measurements),
                        NewMeasurementsSize,
                        *Measurements
                        );
    if (NewMeasurements == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to allocate %u PSC measurements\n", __FUNCTION__, NewNumMeasurements));
      Status = EFI_OUT_OF_RESOURCES;
      break;
    }

    *Measurements = NewMeasurements;
    CopyMem (&(*Measurements)[*NumMeasurements], SocketCommitLog->Measurements, SocketMeasurementsSize);
    *NumMeasurements = NewNumMeasurements;

    FreePool (SocketMeasurementData);
    SocketMeasurementData = NULL;
  }

  if (SocketMeasurementData != NULL) {
    FreePool (SocketMeasurementData);
    SocketMeasurementData = NULL;
  }

  if (EFI_ERROR (Status)) {
    if (*Measurements != NULL) {
      FreePool (*Measurements);
      *Measurements = NULL;
    }

    *NumMeasurements = 0;
    return Status;
  }

  if (*NumMeasurements == 0) {
    DEBUG ((DEBUG_ERROR, "%a: no PSC measurement data returned\n", __FUNCTION__));
    if (*Measurements != NULL) {
      FreePool (*Measurements);
      *Measurements = NULL;
    }

    return EFI_ERROR (Status) ? Status : EFI_NOT_FOUND;
  }

  return EFI_SUCCESS;
}

/**
  Get active PSC FW version (OEM component) and optional formatted string.

  Retrieves NV and OEM firmware version via protocol and returns OEM comparison
  stamp and/or a "NV_SBIOS: ..., OEM_SBIOS: ..." string.

  @param[out] Version        Optional; receives OEM ActiveComparisonStamp.
  @param[out] VersionString  Optional; receives allocated Unicode version string (caller must FreePool).

  @retval EFI_SUCCESS             Version and/or string returned.
  @retval EFI_OUT_OF_RESOURCES     Allocation failed.
  @retval EFI_INVALID_PARAMETER   Invalid version string length from firmware.
  @retval Other                   Protocol setup or GetActiveFwVersion failed.
**/
EFI_STATUS
EFIAPI
PscFwGetVersion (
  OUT UINT32  *Version OPTIONAL,
  OUT CHAR16  **VersionString OPTIONAL
  )
{
  EFI_STATUS           Status;
  UINTN                TempStrSize;
  CHAR8                *V0String       = "00.";
  UINTN                V0StringLength  = AsciiStrLen (V0String);
  CHAR16               *TempVersion    = NULL;
  PSC_FW_VERSION_INFO  *NvVersionInfo  = NULL;
  PSC_FW_VERSION_INFO  *OemVersionInfo = NULL;

  Status = PscFwSetupProtocol ();
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PscFwSetupProtocol failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  NvVersionInfo = (PSC_FW_VERSION_INFO *)AllocateZeroPool (sizeof (PSC_FW_VERSION_INFO));
  if (NvVersionInfo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: nv alloc failed\n", __FUNCTION__));
    return EFI_OUT_OF_RESOURCES;
  }

  // get NV FW version
  Status = mPscFwProtocol->GetActiveFwVersion (mPscFwProtocol, PSC_NV_FW_COMPONENT_ID, NvVersionInfo);
  ASSERT_EFI_ERROR (Status);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: nv get version failed: %r\n", __FUNCTION__, Status));
    goto Exit;
  }

  DEBUG ((DEBUG_INFO, "%a: nv get version complete\n", __FUNCTION__));

  if (NvVersionInfo->ActiveVersionStringLength > PSC_FW_VERSION_INFO_STRING_MAX_LENGTH) {
    DEBUG ((DEBUG_ERROR, "%a: bad nv version string length: %u\n", __FUNCTION__, NvVersionInfo->ActiveVersionStringLength));
    Status = EFI_INVALID_PARAMETER;
    goto Exit;
  }

  // get OEM FW version
  OemVersionInfo = (PSC_FW_VERSION_INFO *)AllocateZeroPool (sizeof (PSC_FW_VERSION_INFO));
  if (OemVersionInfo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: oem alloc failed\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto Exit;
  }

  Status = mPscFwProtocol->GetActiveFwVersion (mPscFwProtocol, PSC_OEM_FW_COMPONENT_ID, OemVersionInfo);
  ASSERT_EFI_ERROR (Status);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: oem get version failed: %r\n", __FUNCTION__, Status));
    goto Exit;
  }

  DEBUG ((DEBUG_INFO, "%a: oem get version complete\n", __FUNCTION__));

  if (OemVersionInfo->ActiveVersionStringLength > PSC_FW_VERSION_INFO_STRING_MAX_LENGTH) {
    DEBUG ((DEBUG_ERROR, "%a: bad oem version string length: %u\n", __FUNCTION__, OemVersionInfo->ActiveVersionStringLength));
    Status = EFI_INVALID_PARAMETER;
    goto Exit;
  }

  // allocate unicode buffer and convert ascii versions
  TempStrSize = PSC_FW_LIB_SYSTEM_VERSION_STRING_LENGTH_MAX * sizeof (CHAR16);
  TempVersion = (CHAR16 *)AllocateRuntimePool (TempStrSize);
  if (TempVersion == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: string alloc failed\n", __FUNCTION__));
    Status = EFI_OUT_OF_RESOURCES;
    goto Exit;
  }

  UnicodeSPrintAsciiFormat (
    TempVersion,
    TempStrSize,
    "NV_SBIOS: %.*a, OEM_SBIOS: %.*a",
    (UINTN)NvVersionInfo->ActiveVersionStringLength,
    NvVersionInfo->ActiveVersionString,
    (UINTN)OemVersionInfo->ActiveVersionStringLength,
    OemVersionInfo->ActiveVersionString
    );

  DEBUG ((DEBUG_INFO, "FW version: 0x%08x (%s)\n", OemVersionInfo->ActiveComparisonStamp, TempVersion));

  if ((NvVersionInfo->ActiveVersionStringLength >= V0StringLength) &&
      (OemVersionInfo->ActiveVersionStringLength >= V0StringLength) &&
      (AsciiStrnCmp (NvVersionInfo->ActiveVersionString, V0String, V0StringLength) == 0) &&
      (AsciiStrnCmp (OemVersionInfo->ActiveVersionString, V0String, V0StringLength) == 0))
  {
    DEBUG ((DEBUG_ERROR, "%a: nv and oem versions begin with %a\n", __FUNCTION__, V0String));
    Status = EFI_UNSUPPORTED;
    goto Exit;
  }

  // return requested data
  if (Version != NULL) {
    *Version = OemVersionInfo->ActiveComparisonStamp;
  }

  if (VersionString != NULL) {
    *VersionString = TempVersion;
  } else {
    FreePool (TempVersion);
    TempVersion = NULL;
  }

Exit:
  if (NvVersionInfo != NULL) {
    FreePool (NvVersionInfo);
  }

  if (OemVersionInfo != NULL) {
    FreePool (OemVersionInfo);
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: failed %r\n", __FUNCTION__, Status));
    if (TempVersion != NULL) {
      FreePool (TempVersion);
    }
  }

  return Status;
}

/**
  Get PSC FW version and set PcdFirmwareVersionString.

  Calls PscFwGetVersion and writes the formatted version string to the
  firmware version PCD. TODO: move to FmpPscFwLib.

  @retval EFI_SUCCESS   Version retrieved and PCD set.
  @retval Other         PscFwGetVersion or PcdSetPtrS failed.
**/
EFI_STATUS
EFIAPI
PscFwMmGetAndSetVersionInfo (
  VOID
  )
{
  UINT32      Version        = 0;
  CHAR16      *VersionString = NULL;
  UINTN       Size;
  EFI_STATUS  Status;

  Status = PscFwGetVersion (&Version, &VersionString);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: GetVersion failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  Size   = StrSize (VersionString);
  Status = PcdSetPtrS (PcdFirmwareVersionString, &Size, VersionString);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: version PcdSet (%s) %u failed: %r\n", __FUNCTION__, VersionString, Size, Status));
  }

  DEBUG ((DEBUG_ERROR, "PSC FW version: 0x%08x (%s)\n", Version, VersionString));

  FreePool (VersionString);

  return EFI_SUCCESS;
}
