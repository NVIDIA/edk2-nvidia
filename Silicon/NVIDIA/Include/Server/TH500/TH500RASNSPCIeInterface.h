/** @file
*
*  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#ifndef TH500RASNSINTERFACE_H_
#define TH500RASNSINTERFACE_H_

#include <Uefi.h>
#include <IndustryStandard/Acpi.h>
#include <TH500/TH500Definitions.h>
#include <RASNSInterface.h>

/*
 * The NS buffer shared between RAS-FW and Non-Secure world is going to have
 * the data in this structure format for all the PCIe controllers of all
 * sockets.
 */
typedef struct {
  RAS_FW_PCIE_DPC_INFO    PcieDpcInfo[TH500_MAX_SOCKETS][TH500_PCIE_PER_SOCKET];
} RAS_FW_TH500_PCIE_DPC_COMM_STRUCT;

#endif
