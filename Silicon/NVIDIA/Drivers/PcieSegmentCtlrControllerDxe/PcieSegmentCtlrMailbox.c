/** @file

  PCIe SegmentCtlr Controller Driver

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/
#include <Library/DebugLib.h>
#include <Library/DeviceDiscoveryDriverLib.h>
#include <Library/IoLib.h>
#include "PcieSegmentCtlrMailbox.h"

/**
 * Register offset for PXIR mailbox communication
 */
#define NV_PXIR__NVRISC_0__REG1136_0  0x11C0

/**
 * @brief Writes data to the mailbox register
 *
 * Writes the specified 32-bit value to the mailbox register at the PXIR base address.
 *
 * @param[in] PxirBase Base address of the PXIR register space
 * @param[in] Value    32-bit value to write to the mailbox register
 */
STATIC VOID
WriteMailbox (
  IN UINT64  PxirBase,
  IN UINT32  Value
  )
{
  MmioWrite32 (PxirBase + NV_PXIR__NVRISC_0__REG1136_0, Value);
}

/**
 * @brief Reads data from the mailbox register
 *
 * Reads the 32-bit value from the mailbox register at the PXIR base address.
 *
 * @param[in]  PxirBase Base address of the PXIR register space
 * @param[out] Value    Pointer to store the 32-bit value read from the mailbox register
 */
STATIC VOID
ReadMailbox (
  IN UINT64   PxirBase,
  OUT UINT32  *Value
  )
{
  *Value = MmioRead32 (PxirBase + NV_PXIR__NVRISC_0__REG1136_0);
}

/**
 * @brief Checks if UEFI has ownership of the mailbox
 *
 * Reads the mailbox and checks if the state indicates that UEFI has ownership
 * (either UEFI_FW state or IDLE state).
 *
 * @param[in] PxirBase Base address of the PXIR register space
 *
 * @return TRUE if UEFI has ownership, FALSE otherwise
 */
STATIC BOOLEAN
IsUefiOwner (
  IN UINT64  PxirBase
  )
{
  MAILBOX_RESPONSE  Response;

  ReadMailbox (PxirBase, &Response.Data);
  if ((Response.Bits.State == MAILBOX_REQUEST_STATE_UEFI_FW) ||
      (Response.Bits.State == MAILBOX_REQUEST_STATE_IDLE))
  {
    return TRUE;
  }

  return FALSE;
}

/**
 * @brief Sends a mailbox request and waits for a response
 *
 * Sends the specified request to the mailbox and waits for a response.
 * Will time out after 10ms (1000 iterations of 10us).
 *
 * @param[in]  PxirBase  Base address of the PXIR register space
 * @param[in]  Request   Pointer to the request to send
 * @param[out] Response  Pointer to store the response
 *
 * @return EFI_SUCCESS            Request was successfully processed
 * @return EFI_ACCESS_DENIED      UEFI does not have ownership of the mailbox
 * @return EFI_INVALID_PARAMETER  Request or Response pointer is NULL
 * @return EFI_PROTOCOL_ERROR     Response indicates an error
 * @return EFI_TIMEOUT            No response received within timeout period
 */
STATIC EFI_STATUS
MailboxSendRequest (
  IN UINT64             PxirBase,
  IN MAILBOX_REQUEST    *Request,
  OUT MAILBOX_RESPONSE  *Response
  )
{
  UINT32  Index = 0;

  if (!IsUefiOwner (PxirBase)) {
    return EFI_ACCESS_DENIED;
  }

  if (Request == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  DEBUG ((EFI_D_VERBOSE, "%a: Mailbox write data : %x\n", __FUNCTION__, Request->Data));
  WriteMailbox (PxirBase, Request->Data);

  if (Request->Generic.OpCode == MAILBOX_REQUEST_OP_CODE_CLOSE_CONNECTION) {
    return EFI_SUCCESS;
  }

  if (Response == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  // Wait for 10us before reading the response
  DeviceDiscoveryThreadMicroSecondDelay (10);

  do {
    ReadMailbox (PxirBase, &Response->Data);
    DEBUG ((EFI_D_VERBOSE, "%a: Mailbox read data : %x\n", __FUNCTION__, Response->Data));
    if (Response->Bits.State == MAILBOX_REQUEST_STATE_UEFI_FW) {
      if (Response->Bits.Status == MAILBOX_RESPONSE_STATUS_SUCCESS) {
        return EFI_SUCCESS;
      } else {
        return EFI_PROTOCOL_ERROR;
      }
    }

    DeviceDiscoveryThreadMicroSecondDelay (10);
    Index++;
  } while (Index < 1000);

  return EFI_TIMEOUT;
}

/**
 * @brief Checks if PXIR configuration is ready
 *
 * Sends a mailbox request to check if the PXIR configuration is ready.
 *
 * @param[in] PxirBase Base address of the PXIR register space
 *
 * @return TRUE if configuration is ready, FALSE otherwise
 */
BOOLEAN
IsPcieSegmentCtlrConfigReady (
  UINT64  PxirBase
  )
{
  MAILBOX_REQUEST   Request;
  MAILBOX_RESPONSE  Response;
  EFI_STATUS        Status;

  Request.Data               = 0;
  Request.ConfigReady.OpCode = MAILBOX_REQUEST_OP_CODE_PXIR_CONFIG_READY;
  Request.ConfigReady.State  = MAILBOX_REQUEST_STATE_PX_FW;

  Status = MailboxSendRequest (PxirBase, &Request, &Response);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "%a: failed to send request\n", __FUNCTION__));
    return 0;
  }

  return TRUE;
}

/**
 * @brief Closes the mailbox connection with PXIR firmware
 *
 * Sends a mailbox request to close the connection with PXIR firmware.
 *
 * @param[in] PxirBase Base address of the PXIR register space
 *
 * @return EFI_SUCCESS if connection closed successfully, error status code otherwise
 */
EFI_STATUS
PcieSegmentCtlrMailboxCloseConnection (
  IN UINT64  PxirBase
  )
{
  MAILBOX_REQUEST   Request;
  MAILBOX_RESPONSE  Response;
  EFI_STATUS        Status;

  Request.Data           = 0;
  Request.Generic.OpCode = MAILBOX_REQUEST_OP_CODE_CLOSE_CONNECTION;
  Request.Generic.State  = MAILBOX_REQUEST_STATE_CLOSE_CONNECTION;

  Status = MailboxSendRequest (PxirBase, &Request, &Response);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "%a: failed to send request\n", __FUNCTION__));
  }

  return Status;
}

/**
 * @brief Deasserts PERST signal for a specific root port
 *
 * Sends a mailbox request to indicate that PERST signal is deasserted for the specified root port.
 * The root port number is provided as a parameter and used to set a bit in the links field.
 *
 * @param[in] PxirBase Base address of the PXIR register space
 * @param[in] Rp       Root port number to deassert PERST for (0-7)
 *
 * @return EFI_SUCCESS if PERST deasserted successfully, error status code otherwise
 */
EFI_STATUS
PcieSegmentCtlrMailboxPerstDeassert (
  IN UINT64  PxirBase,
  IN UINT8   Rp
  )
{
  MAILBOX_REQUEST   Request;
  MAILBOX_RESPONSE  Response;
  EFI_STATUS        Status;

  Request.Data                 = 0;
  Request.PerstDeassert.OpCode = MAILBOX_REQUEST_OP_CODE_PERST_DEASSERT;
  Request.PerstDeassert.State  = MAILBOX_REQUEST_STATE_PX_FW;
  Request.PerstDeassert.Links  = 1 << Rp;

  Status = MailboxSendRequest (PxirBase, &Request, &Response);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "%a: failed to send request\n", __FUNCTION__));
    return Status;
  }

  return EFI_SUCCESS;
}
