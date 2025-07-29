/** @file

  PCIe SegmentCtlr Controller Driver

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __PCIE_SEGMENT_CTLR_RAS_COMM_H__
#define __PCIE_SEGMENT_CTLR_RAS_COMM_H__

#include <PiDxe.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/RASFwInterfaceLib.h>
#include <Protocol/MmCommunication.h>

/* NOTE:- The following structures should be in sync with the RAS-FW */

/**
 * @brief PCIe HSP communication commands
 */
typedef enum {
  PXIR_FW_READY = 0x1            /* Notification from PXIR-FW that it is ready */
} PCIE_HSP_COMMANDS;

/**
 * @brief PCIe HSP communication data union
 */
typedef union {
  struct {
    UINT8      HbNum;          /* Host bridge/SegmentCtlr number */
    UINT16     Segment;        /* Segment number of the host bridge */
    BOOLEAN    OsNativeAER;    /* Whether the Error handling is done by the OS or RAS-FW */
  } PxirFwReady;
} PCIE_HSP_DATA;

/**
 * @brief A structure to represent PCIe communication data with HSP
 */
typedef struct {
  PCIE_HSP_COMMANDS    Command;
  PCIE_HSP_DATA        Data;
} PCIE_HSP_COMM_DATA;

/**
 * @brief Update the PXIR-FW readiness to RAS-FW
 *
 * @param Socket Socket number
 * @param SegmentCtlrId SegmentCtlr number
 * @param Segment Segment number
 *
 * @return EFI_STATUS
 */
EFI_STATUS
PcieUpdatePxirReadinessToRas (
  IN UINT32   Socket,
  IN UINT32   SegmentCtlrId,
  IN UINT32   Segment,
  IN BOOLEAN  OsNativeAER
  );

#endif /* __PCIE_SEGMENT_CTLR_RAS_COMM_H__ */
