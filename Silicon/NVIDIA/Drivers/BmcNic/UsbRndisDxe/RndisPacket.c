/** @file
  RNDIS packet validation helpers.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include "Rndis.h"

/**
  Validate an RNDIS packet message received from USB.

  @param[in]  RndisMessage     RNDIS packet message buffer.
  @param[in]  TransferLength   Actual received transfer length in bytes.

  @retval EFI_SUCCESS           RNDIS packet message is valid.
  @retval EFI_INVALID_PARAMETER RndisMessage is NULL.
  @retval EFI_DEVICE_ERROR      RNDIS packet message is malformed.

**/
EFI_STATUS
RndisValidatePacketMessage (
  IN CONST VOID  *RndisMessage,
  IN UINTN       TransferLength
  )
{
  CONST RNDIS_PACKET_MSG_DATA  *RndisPacketMsg;
  UINTN                        PayloadOffset;

  if (RndisMessage == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (TransferLength < sizeof (RNDIS_PACKET_MSG_DATA)) {
    return EFI_DEVICE_ERROR;
  }

  RndisPacketMsg = (CONST RNDIS_PACKET_MSG_DATA *)RndisMessage;
  if ((RndisPacketMsg->MessageType != RNDIS_PACKET_MSG) ||
      (RndisPacketMsg->DataOffset != (sizeof (RNDIS_PACKET_MSG_DATA) - 8)))
  {
    return EFI_DEVICE_ERROR;
  }

  PayloadOffset = sizeof (RNDIS_PACKET_MSG_DATA);

  if ((RndisPacketMsg->MessageLength < PayloadOffset) ||
      (TransferLength < RndisPacketMsg->MessageLength) ||
      ((UINTN)RndisPacketMsg->DataLength > ((UINTN)RndisPacketMsg->MessageLength - PayloadOffset)))
  {
    return EFI_DEVICE_ERROR;
  }

  return EFI_SUCCESS;
}
