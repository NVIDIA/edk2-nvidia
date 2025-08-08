/** @file
*
*  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#ifndef T410RASNSINTERFACE_H_
#define T410RASNSINTERFACE_H_

#include <Uefi.h>
#include <IndustryStandard/Acpi.h>
#include <T410/T410Definitions.h>
#include <RASNSInterface.h>

/*
 * The NS buffer shared between RAS-FW and Non-Secure world is going to have
 * the data in this structure format for all the PCIe controllers of all
 * sockets.
 */
typedef struct {
  RAS_FW_PCIE_DPC_INFO    PcieDpcInfo[T410_MAX_SOCKETS][T410_MAX_SEGMENT_CTLR_PER_SOCKET][T410_MAX_RP_PER_SEGMENT_CTLR];
} RAS_FW_T410_PCIE_DPC_COMM_STRUCT;

#endif
