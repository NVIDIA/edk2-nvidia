/** @file

  PSC FW MM communication (DXE side)

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef __PSC_FW_MM_COMM_H__
#define __PSC_FW_MM_COMM_H__

#include <Library/BaseLib.h>
#include "PscFwMmCommMsgs.h"
#include <Protocol/MmCommunication2.h>

#define PSC_FW_COMM_BUFFER_SIZE  (PSC_FW_MEASUREMENT_DATA_MAX + SIZE_8KB)

EFI_STATUS
EFIAPI
PscFwMmSendInitialize (
  OUT BOOLEAN  *VersionMismatch         OPTIONAL,
  OUT CHAR8    *VersionMismatchLog      OPTIONAL,
  IN  UINTN    VersionMismatchLogSize
  );

EFI_STATUS
EFIAPI
PscFwMmSendBootComplete (
  VOID
  );

EFI_STATUS
EFIAPI
PscFwMmSendGetActiveFwVersion (
  IN UINT32                FwComponentId,
  OUT PSC_FW_VERSION_INFO  *VersionInfo
  );

EFI_STATUS
EFIAPI
PscFwMmSendCopyToCarveout (
  IN UINTN       Offset,
  IN CONST VOID  *Data,
  IN UINTN       Length
  );

EFI_STATUS
EFIAPI
PscFwMmSendUpdateFirmware (
  VOID
  );

EFI_STATUS
EFIAPI
PscFwMmSendGetMeasurementData (
  IN UINT32     Socket,
  OUT UINT8     *MeasurementData,
  IN OUT UINTN  *Length
  );

extern EFI_MM_COMMUNICATION2_PROTOCOL  *mPscFwMmCommProtocol;
extern VOID                            *mPscFwMmCommBuffer;
extern VOID                            *mPscFwMmCommBufferPhysical;

#endif
