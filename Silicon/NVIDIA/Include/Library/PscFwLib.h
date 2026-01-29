/** @file

  PSC FW library

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __PSC_FW_LIB_H__
#define __PSC_FW_LIB_H__

#include <Uefi/UefiBaseType.h>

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
  @retval EFI_INVALID_PARAMETER   BadSocket or MeasurementData or MeasurementSize is NULL.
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
