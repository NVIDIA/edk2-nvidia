/** @file
  NVIDIA PSC Mailbox Protocol for Standalone MM.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef __NVIDIA_PSC_MAILBOX_PROTOCOL_H__
#define __NVIDIA_PSC_MAILBOX_PROTOCOL_H__

#include <Uefi/UefiBaseType.h>

#define NVIDIA_PSC_MAILBOX_PROTOCOL_GUID \
  { 0x9f00a9a0, 0x9d3b, 0x4e6a, { 0x9b, 0x1a, 0x7a, 0x3c, 0x9d, 0x7e, 0xb8, 0x21 } }

// mailbox definitions
#define PSC_MAILBOX_COMMAND_CODE_BOOT_COMPLETE    0x55434341   // "UCCA"
#define PSC_MAILBOX_COMMAND_CODE_UPDATE_FIRMWARE  0x49425550   // "IBUP"

#define PSC_MAILBOX_RESPONSE_OK       0x4F4B4F4B // "OKOK"
#define PSC_MAILBOX_RESPONSE_INVALID  0x494E5641 // "INVA"
#define PSC_MAILBOX_RESPONSE_AGAIN    0x41474149 // "AGAI"

#define PSC_MAILBOX_DEFAULT_TIMEOUT_MS  (60 * 1000)

#define PSC_MAILBOX_PARAMETERS_DATA_MAX_LENGTH  15
#define PSC_MAILBOX_RESPONSE_DATA_MAX_LENGTH    15

// get active firmware version definitions
#define PSC_NV_FW_COMPONENT_ID   0x0002            // SBIOS_FMC component
#define PSC_OEM_FW_COMPONENT_ID  0x0201            // SBIOS_FW component

#define PSC_FW_VERSION_INFO_STRING_MAX_LENGTH  255
#define PSC_FW_VERSION_INFO_SIZE_MAX           (OFFSET_OF (PSC_FW_VERSION_INFO, ActiveVersionString) + PSC_FW_VERSION_INFO_STRING_MAX_LENGTH)

// firmware version info that PSC puts into carveout memory for the get fw version command
typedef struct {
  UINT32    ActiveComparisonStamp;
  CHAR8     ActiveReleaseDate[8];
  UINT32    ActiveVersionStringLength;
  CHAR8     ActiveVersionString[1];
} PSC_FW_VERSION_INFO;

// raw mailbox command and response registers
typedef struct {
  UINT32    Command;
  UINT32    Data[PSC_MAILBOX_PARAMETERS_DATA_MAX_LENGTH];
} PSC_MAILBOX_COMMAND_RAW;

typedef struct {
  UINT32    Status;
  UINT32    Data[PSC_MAILBOX_RESPONSE_DATA_MAX_LENGTH];
} PSC_MAILBOX_RESPONSE_RAW;

// send boot complete
typedef struct {
  UINT32    Command;
} PSC_MAILBOX_COMMAND_BOOT_COMPLETE;

typedef struct {
  UINT32    Status;
} PSC_MAILBOX_RESPONSE_BOOT_COMPLETE;

// comand and response unions
typedef union {
  PSC_MAILBOX_COMMAND_BOOT_COMPLETE    BootComplete;
  PSC_MAILBOX_COMMAND_RAW              Raw;
} PSC_MAILBOX_COMMAND;

typedef union {
  PSC_MAILBOX_RESPONSE_BOOT_COMPLETE    BootComplete;
  PSC_MAILBOX_RESPONSE_RAW              Raw;
} PSC_MAILBOX_RESPONSE;

// forward declaration
typedef struct _NVIDIA_PSC_MAILBOX_PROTOCOL NVIDIA_PSC_MAILBOX_PROTOCOL;

/**
  Send a command to PSC mailbox and wait for the response.

  @param[in]  This            Protocol instance.
  @param[in]  TimeoutMs       Timeout in milliseconds.
  @param[in]  Command         Pointer to command buffer.
  @param[in]  CommandSize     Size of command buffer in bytes.
  @param[out] Response        Buffer to receive response.
  @param[in]  ResponseSize    Size of response data expected in bytes.

  @retval EFI_SUCCESS            Command sent and response received.
  @retval EFI_TIMEOUT            Timeout waiting for response.
  @retval EFI_INVALID_PARAMETER  CommandSize invalid (not multiple of 4, or exceeds max).
  @retval EFI_INVALID_PARAMETER  ResponseSize invalid (not multiple of 4, or exceeds max).
  @retval EFI_DEVICE_ERROR       Other error occurred.
**/
typedef
EFI_STATUS
(EFIAPI *PSC_MAILBOX_DO_COMMAND)(
  IN  NVIDIA_PSC_MAILBOX_PROTOCOL  *This,
  IN  UINTN                        TimeoutMs,
  IN  CONST PSC_MAILBOX_COMMAND    *Command,
  IN  UINTN                        CommandSize,
  OUT PSC_MAILBOX_RESPONSE         *Response,
  IN  UINTN                        ResponseSize
  );

struct _NVIDIA_PSC_MAILBOX_PROTOCOL {
  PSC_MAILBOX_DO_COMMAND    DoCommand;
};

extern EFI_GUID  gNVIDIAPscMailboxProtocolGuid;

#endif
