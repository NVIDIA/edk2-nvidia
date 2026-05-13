/** @file

  PSC FW MM communication message definitions

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef __PSC_FW_MM_COMM_MSGS_H__
#define __PSC_FW_MM_COMM_MSGS_H__

#include <Uefi/UefiBaseType.h>
#include <Library/BaseLib.h>
#include <Protocol/PscMailbox.h>

#define PSC_FW_MM_DEVICE_NAME_LENGTH  16
#define PSC_FW_COMM_HEADER_SIZE       (OFFSET_OF (PSC_FW_COMM_HEADER, Data))

#define PSC_FW_COMM_FUNCTION_NOOP                   0
#define PSC_FW_COMM_FUNCTION_INITIALIZE             1
#define PSC_FW_COMM_FUNCTION_BOOT_COMPLETE          2
#define PSC_FW_COMM_FUNCTION_GET_ACTIVE_FW_VERSION  3
#define PSC_FW_COMM_FUNCTION_COPY_TO_CARVEOUT       4
#define PSC_FW_COMM_FUNCTION_UPDATE_FIRMWARE        5
#define PSC_FW_COMM_FUNCTION_GET_MEASUREMENT_DATA   6

#define PSC_FW_VERSION_MISMATCH_LOG_SIZE  1024

typedef struct {
  UINTN         Function;
  EFI_STATUS    ReturnStatus;
  UINT8         Data[1];
} PSC_FW_COMM_HEADER;

typedef struct {
  // reply: set by Standalone MM handler (PSC_FW_COMM_FUNCTION_INITIALIZE).
  BOOLEAN    VersionMismatch;
  CHAR8      VersionMismatchLog[PSC_FW_VERSION_MISMATCH_LOG_SIZE];
} PSC_FW_COMM_INITIALIZE;

typedef struct {
  // request fields
  UINT32                 FwComponentId;
  // reply fields
  PSC_FW_VERSION_INFO    VersionInfo;
} PSC_FW_COMM_GET_ACTIVE_FW_VERSION;

typedef struct {
  // request fields
  UINTN    Offset;
  UINTN    Length;
  UINT8    Data[1];
} PSC_FW_COMM_COPY_TO_CARVEOUT;

typedef struct {
  // request fields
  UINT8    Unused;
} PSC_FW_COMM_UPDATE_FIRMWARE;

typedef struct {
  // request: Socket selects which saved init blob; MaxLength is caller buffer size
  // (must be >= that blob's MeasurementSize).
  // reply: Length is always blob MeasurementSize (full blob only; no partial copy).
  UINT32    Socket;
  UINTN     MaxLength;
  UINTN     Length;
  UINT8     MeasurementData[1];
} PSC_FW_COMM_GET_MEASUREMENT_DATA;

#endif
