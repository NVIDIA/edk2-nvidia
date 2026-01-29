/** @file
  PSC FW protocol

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef __PSC_FW_PROTOCOL_H__
#define __PSC_FW_PROTOCOL_H__

#include <Uefi/UefiBaseType.h>
#include <Protocol/PscMailbox.h>

#define NVIDIA_PSC_FW_PROTOCOL_GUID \
  { 0x5b6f1a9d, 0x2c83, 0x4e6f, { 0x92, 0x1a, 0x7b, 0x3e, 0x14, 0xf1, 0x63, 0x2c } }

typedef struct _NVIDIA_PSC_FW_PROTOCOL NVIDIA_PSC_FW_PROTOCOL;

typedef
EFI_STATUS
(EFIAPI *PSC_FW_BOOT_COMPLETE)(
  IN NVIDIA_PSC_FW_PROTOCOL  *This
  );

typedef
EFI_STATUS
(EFIAPI *PSC_FW_GET_ACTIVE_FW_VERSION)(
  IN  NVIDIA_PSC_FW_PROTOCOL  *This,
  IN UINT32                    FwComponentId,
  OUT PSC_FW_VERSION_INFO     *VersionInfo
  );

typedef
EFI_STATUS
(EFIAPI *PSC_FW_COPY_TO_CARVEOUT)(
  IN NVIDIA_PSC_FW_PROTOCOL  *This,
  IN UINTN                   Offset,
  IN CONST VOID              *Data,
  IN UINTN                   Length
  );

typedef
EFI_STATUS
(EFIAPI *PSC_FW_UPDATE_FIRMWARE)(
  IN NVIDIA_PSC_FW_PROTOCOL  *This
  );

typedef
EFI_STATUS
(EFIAPI *PSC_FW_GET_MEASUREMENT_DATA)(
  IN NVIDIA_PSC_FW_PROTOCOL  *This,
  IN UINT32                  Socket,
  OUT UINT8                  *MeasurementData,
  IN OUT UINTN               *Length
  );

struct _NVIDIA_PSC_FW_PROTOCOL {
  PSC_FW_BOOT_COMPLETE            BootComplete;
  PSC_FW_GET_ACTIVE_FW_VERSION    GetActiveFwVersion;
  PSC_FW_COPY_TO_CARVEOUT         CopyToCarveout;
  PSC_FW_UPDATE_FIRMWARE          UpdateFirmware;
  PSC_FW_GET_MEASUREMENT_DATA     GetMeasurementData;
};

extern EFI_GUID  gNVIDIAPscFwProtocolGuid;

#endif
