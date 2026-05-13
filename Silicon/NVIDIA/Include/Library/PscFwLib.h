/** @file

  PSC FW library

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __PSC_FW_LIB_H__
#define __PSC_FW_LIB_H__

#include <Uefi/UefiBaseType.h>

#define PSC_FW_MEASUREMENT_MAGIC_SIZE   sizeof (UINT32)
#define PSC_FW_MEASUREMENT_SHA384_SIZE  48
#define PSC_FW_MAX_MEASUREMENT_SOCKETS  2

typedef struct {
  UINT8    Magic[PSC_FW_MEASUREMENT_MAGIC_SIZE];
  UINT8    Digest[PSC_FW_MEASUREMENT_SHA384_SIZE];
} PSC_FW_MEASUREMENT_SHA384;

typedef struct {
  UINT32                       NumMeasurements;
  PSC_FW_MEASUREMENT_SHA384    Measurements[];
} PSC_FW_TPM_COMMIT_LOG;

/**
  Send boot complete message to PSC FW.

  @retval EFI_SUCCESS     Operation completed normally.
  @retval Others          Failure occurred.

**/
EFI_STATUS
EFIAPI
PscFwSendBootComplete (
  VOID
  );

/**
  Read PSC carveout initialization measurement data via protocol.

  Allocates a buffer of PSC_FW_MEASUREMENT_DATA_MAX bytes, fills it via
  GetMeasurementData, and returns it to the caller. The caller must FreePool
  *MeasurementData when successful.

  @param[in]  Socket           Socket index.
  @param[out] MeasurementData  On success, pointer to allocated measurement bytes.
  @param[out] MeasurementSize  On success, number of valid bytes (from firmware).
  @retval EFI_SUCCESS             Measurement data returned.
  @retval EFI_INVALID_PARAMETER   MeasurementData or MeasurementSize is NULL.
  @retval EFI_OUT_OF_RESOURCES    Allocation failed.
  @retval Others                  Protocol setup or GetMeasurementData failed.
**/
EFI_STATUS
EFIAPI
PscFwGetMeasurementData (
  IN UINT32  Socket,
  OUT UINT8  **MeasurementData,
  OUT UINTN  *MeasurementSize
  );

/**
  Get PSC measurement list for all present sockets.

  Returns socket-ordered measurement entries only. The per-socket NumMeasurements
  fields are consumed for validation and are not included in the returned array.
  The caller must FreePool *Measurements when successful.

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
  );

/**
  Get system firmware version and/or version string.
  Note: returns allocated string pointer that must be freed by the caller.

  @param[out] Version               Pointer to return version number. OPTIONAL
  @param[out] VersionString         Pointer to return version string. OPTIONAL

  @retval EFI_SUCCESS               No errors found.
  @retval Others                    Error detected.

**/
EFI_STATUS
EFIAPI
PscFwGetVersion (
  OUT UINT32 *Version, OPTIONAL
  OUT CHAR16  **VersionString OPTIONAL
  );

// TODO: move to FmpPscFwLib
EFI_STATUS
EFIAPI
PscFwMmGetAndSetVersionInfo (
  VOID
  );

#endif
