/** @file

  PCIe SegmentCtlr Controller Driver

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __PCIE_SEGMENT_CTLR_MAILBOX_H__
#define __PCIE_SEGMENT_CTLR_MAILBOX_H__

#include <PiDxe.h>
#include <Library/BaseLib.h>
#include <Base.h>

/**
 * @enum MAILBOX_REQUEST_OP_CODE_ENUM
 * @brief Operation codes for mailbox requests sent to PXIR firmware
 */
typedef enum {
  MAILBOX_REQUEST_OP_CODE_CLOSE_CONNECTION  = 0, ///< Command to close the mailbox communication
  MAILBOX_REQUEST_OP_CODE_PXIR_CONFIG_READY = 1, ///< Command to check if PXIR configuration is ready
  MAILBOX_REQUEST_OP_CODE_PERST_DEASSERT    = 2, ///< Command to deassert PERST signal for specified links
} MAILBOX_REQUEST_OP_CODE_ENUM;

/**
 * @enum MAILBOX_REQUEST_STATE_ENUM
 * @brief Mailbox state identifiers used in requests
 */
typedef enum {
  MAILBOX_REQUEST_STATE_IDLE             = 0, ///< Mailbox is in idle state
  MAILBOX_REQUEST_STATE_PX_FW            = 1, ///< Command is targeted for PCIe firmware
  MAILBOX_REQUEST_STATE_UEFI_FW          = 2, ///< Command is targeted for UEFI firmware
  MAILBOX_REQUEST_STATE_CLOSE_CONNECTION = 3, ///< Mailbox is in close connection state
} MAILBOX_REQUEST_STATE_ENUM;

/**
 * @union MAILBOX_REQUEST
 * @brief Union structure representing different types of mailbox requests
 *
 * This union is used to send different kinds of requests to PXIR firmware
 * through a single register interface.
 */
typedef union {
  /**
   * @struct config_ready
   * @brief Structure for PXIR configuration ready request
   */
  struct {
    UINT32    ReservedAt0  : 16; ///< Reserved bits
    UINT32    OpCode       : 8;  ///< Command Op Code
    UINT32    ReservedAt18 : 6;  ///< Reserved bits
    UINT32    State        : 2;  ///< Mailbox State define by MAILBOX_REQUEST_STATE_ENUM
  } ConfigReady;

  /**
   * @struct perst_deassert
   * @brief Structure for PERST deassert request with link bitmap
   */
  struct {
    UINT32    Links        : 8;  ///< Bit per LLink. Set if the corresponding link got perst deassert
    UINT32    ReservedAt8  : 8;  ///< Reserved bits
    UINT32    OpCode       : 8;  ///< Command Op Code
    UINT32    ReservedAt18 : 6;  ///< Reserved bits
    UINT32    State        : 2;  ///< Mailbox State define by MAILBOX_REQUEST_STATE_ENUM
  } PerstDeassert;

  /**
   * @struct generic
   * @brief Generic request structure
   */
  struct {
    UINT32    Data         : 16; ///< Payload for the request
    UINT32    OpCode       : 8;  ///< Command Op Code
    UINT32    ReservedAt18 : 6;  ///< Reserved bits
    UINT32    State        : 2;  ///< Mailbox State define by MAILBOX_REQUEST_STATE_ENUM
  } Generic;

  UINT32    Data;                  ///< Raw 32-bit data for the request
} MAILBOX_REQUEST;

/**
 * @enum MAILBOX_RESPONSE_STATUS_ENUM
 * @brief Status codes returned in mailbox responses
 */
typedef enum {
  MAILBOX_RESPONSE_STATUS_SUCCESS       = 0, ///< Operation completed successfully
  MAILBOX_RESPONSE_STATUS_MAILBOX_ERROR = 1, ///< Error occurred in mailbox communication
  MAILBOX_RESPONSE_STATUS_PXIR_ERROR    = 2, ///< Error occurred in PXIR firmware
} MAILBOX_RESPONSE_STATUS_ENUM;

/**
 * @enum MAILBOX_RESPONSE_OP_CODE_ENUM
 * @brief Operation codes for mailbox responses received from PXIR firmware
 */
typedef enum {
  MAILBOX_RESPONSE_OP_CODE_CLOSE_CONNECTION = 0, ///< Response for close connection command
  MAILBOX_RESPONSE_OP_CODE_PXIR_CONFIG_DONE = 1, ///< Response for PXIR configuration ready command
  MAILBOX_RESPONSE_OP_CODE_PERST_DEASSERT   = 2, ///< Response for PERST deassert command
} MAILBOX_RESPONSE_OP_CODE_ENUM;

/**
 * @union MAILBOX_RESPONSE
 * @brief Union structure representing mailbox responses
 *
 * This union is used to receive responses from PXIR firmware
 * through a single register interface.
 */
typedef union {
  /**
   * @struct bits
   * @brief Bit-field structure for response data
   */
  struct {
    UINT32    Data         : 12; ///< Payload data from the response
    UINT32    Status       : 4;  ///< PXIR Status
    UINT32    OpCode       : 8;  ///< Command Op Code
    UINT32    ReservedAt18 : 6;  ///< Reserved bits
    UINT32    State        : 2;  ///< Mailbox State define by MAILBOX_REQUEST_STATE_ENUM
  } Bits;

  UINT32    Data;                  ///< Raw 32-bit data for the response
} MAILBOX_RESPONSE;

/**
 * @brief Check if PXIR configuration is ready
 *
 * Sends a mailbox request to check if the PXIR configuration is ready.
 *
 * @param[in] PxirBase Base address of the PXIR register space
 *
 * @return TRUE if configuration is ready, FALSE otherwise
 */
BOOLEAN
IsPcieSegmentCtlrConfigReady (
  IN UINT64  PxirBase
  );

/**
 * @brief Close the mailbox connection with PXIR firmware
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
  );

/**
 * @brief Deassert PERST signal for a specific root port
 *
 * Sends a mailbox request to indicate that PERST signal is deasserted for the specified root port.
 *
 * @param[in] PxirBase Base address of the PXIR register space
 * @param[in] rp       Root port number to deassert PERST for (0-7)
 *
 * @return EFI_SUCCESS if PERST deasserted successfully, error status code otherwise
 */
EFI_STATUS
PcieSegmentCtlrMailboxPerstDeassert (
  IN UINT64  PxirBase,
  IN UINT8   Rp
  );

#endif
