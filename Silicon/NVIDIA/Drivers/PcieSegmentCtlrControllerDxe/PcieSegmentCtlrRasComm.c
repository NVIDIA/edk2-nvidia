/** @file

  PCIe SegmentCtlr Controller Driver

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include "PcieSegmentCtlrRasComm.h"

EFI_STATUS
PcieUpdatePxirReadinessToRas (
  IN UINT32   Socket,
  IN UINT32   SegmentCtlrId,
  IN UINT32   Segment,
  IN BOOLEAN  OsNativeAER
  )
{
  EFI_STATUS                 Status           = EFI_SUCCESS;
  RAS_FW_INTERFACE           *RasFwInterface  = NULL;
  PCIE_HSP_COMM_DATA         *PcieHspCommData = NULL;
  EFI_MM_COMMUNICATE_HEADER  CommunicationHeader;

  RasFwInterface = GetRasFwInterface ();
  if (RasFwInterface == NULL) {
    return EFI_UNSUPPORTED;
  }

  CopyGuid (&(CommunicationHeader.HeaderGuid), &gEfiApeiPcieCommGuid);
  CommunicationHeader.MessageLength = sizeof (PCIE_HSP_COMM_DATA);
  PcieHspCommData                   = (PCIE_HSP_COMM_DATA *)(RasFwInterface->RasFwBufferInfo[Socket].CommBase + sizeof (CommunicationHeader.HeaderGuid) +
                                                             sizeof (CommunicationHeader.MessageLength));

  PcieHspCommData->Command                      = PXIR_FW_READY;
  PcieHspCommData->Data.PxirFwReady.HbNum       = SegmentCtlrId;
  PcieHspCommData->Data.PxirFwReady.Segment     = Segment;
  PcieHspCommData->Data.PxirFwReady.OsNativeAER = OsNativeAER;

  DEBUG ((DEBUG_INFO, "PcieUpdatePxirReadinessToRas: Socket: %u, SegmentCtlrId: %u, Segment: %u, OsNativeAER: %u\n", Socket, SegmentCtlrId, Segment, OsNativeAER));

  Status = RasFwInterface->GuidedComm (Socket, &CommunicationHeader, &(RasFwInterface->RasFwBufferInfo[Socket]));
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return Status;
}

EFI_STATUS
PcieNotifyEnumerationCompleteToRas (
  IN UINT8  SocketID,
  IN UINT8  ControllerID,
  IN UINT8  RPID
  )
{
  EFI_STATUS                 Status;
  RAS_FW_INTERFACE           *RasFwInterface;
  PCIE_HSP_COMM_DATA         *PcieHspCommData;
  EFI_MM_COMMUNICATE_HEADER  CommunicationHeader;

  RasFwInterface = GetRasFwInterface ();
  if (RasFwInterface == NULL) {
    return EFI_UNSUPPORTED;
  }

  DEBUG ((
    DEBUG_INFO,
    "PcieNotifyEnumerationCompleteToRas: Socket: %u, ControllerID: %u, RPID: %u\n",
    SocketID,
    ControllerID,
    RPID
    ));

  CopyGuid (&(CommunicationHeader.HeaderGuid), &gEfiApeiPcieCommGuid);
  CommunicationHeader.MessageLength = sizeof (PCIE_HSP_COMM_DATA);
  PcieHspCommData                   = (PCIE_HSP_COMM_DATA *)(RasFwInterface->RasFwBufferInfo[SocketID].CommBase + sizeof (CommunicationHeader.HeaderGuid) +
                                                             sizeof (CommunicationHeader.MessageLength));

  PcieHspCommData->Command                               = PCIE_ENUMERATION_COMPLETE;
  PcieHspCommData->Data.EnumerationComplete.ControllerID = ControllerID;
  PcieHspCommData->Data.EnumerationComplete.RPID         = RPID;

  Status = RasFwInterface->GuidedComm (SocketID, &CommunicationHeader, &(RasFwInterface->RasFwBufferInfo[SocketID]));
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "PcieNotifyEnumerationCompleteToRas: FAILED: %r\n", Status));
  }

  return Status;
}
