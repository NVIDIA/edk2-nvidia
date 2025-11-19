/** @file
*
*  SPDX-FileCopyrightText: Copyright (c) 2024-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#ifndef __T410_RESOURCE_CONFIG_PRIVATE_H__
#define __T410_RESOURCE_CONFIG_PRIVATE_H__

#include <Uefi/UefiBaseType.h>
#include <Library/PlatformResourceLib.h>
#include <Library/PcdLib.h>
#include <T410/T410Definitions.h>
#include <T410/T410MB1Configuration.h>

// NOTE The register map would change
#define TEGRA_UART_SUPPORT_FLAG  0x6        // UART_0..1

#define MAX_RETIRED_DRAM_PAGES  4096

/* Permanent carveouts */
#define CARVEOUT_ROOT_RMM  1
#define CARVEOUT_CSWP      2
#define CARVEOUT_RAS_APEI  3
/* 4 Reserved */
#define CARVEOUT_BPMP_RAS            5
#define CARVEOUT_BPMP                6
#define CARVEOUT_BPMP_ROOT           7
#define CARVEOUT_PSC_HSS_KEYROT      8
#define CARVEOUT_MSEQ_DATA           9
#define CARVEOUT_EMC_TRAINING_R0     10
#define CARVEOUT_EMC_TRAINING_R1     11
#define CARVEOUT_MSEQP               12
#define CARVEOUT_RAS_HSS_SCRUB       13
#define CARVEOUT_RAS_HSS_MSEQ        14
#define CARVEOUT_ETR                 15
#define CARVEOUT_PSC                 16
#define CARVEOUT_PSC_CPUTZ           17
#define CARVEOUT_LFA_STAGING_NVAUXP  18
#define CARVEOUT_LFA_STAGING_CCPLEX  19
#define CARVEOUT_PSC_SYSRAM          20
/* 21 to 32 reserved */
#define CARVEOUT_ROOT_SRAM                33
#define CARVEOUT_RAS_UEFIMM               34
#define CARVEOUT_RMM                      35
#define CARVEOUT_CCPLEX_INTERWORLD_SHMEM  36
#define CARVEOUT_ROOT_RAS                 37
#define CARVEOUT_TZDRAM                   38
#define CARVEOUT_BPMP_CPUNS               39
#define CARVEOUT_RAS                      40
#define CARVEOUT_PSC_ROOT                 41
#define CARVEOUT_L1L2_PT                  42
#define CARVEOUT_VPR                      43
/* Unprotected carveouts */
#define CARVEOUT_UEFI       44
#define CARVEOUT_PROFILING  45
#define CARVEOUT_OS         46
#define CARVEOUT_GR         47
/* Other carveouts */
#define CARVEOUT_CCPLEX_LA_BUFFERS  48
#define CARVEOUT_GPT                49
/* IST carveouts */
#define CARVEOUT_IST_USB   50
#define CARVEOUT_BPMP_IST  51
/* 52 to 60 reserved */
#define CARVEOUT_OEM_COUNT  60

#define TEGRABL_DRAM_CAMM_DEVICE_TYPE  (0)
#define MAX_SPD_INSTANCE               (FixedPcdGet32 (PcdMaxDimmPerSocket))

#define CARVEOUT_ONE                          CARVEOUT_ROOT_RMM
#define TEGRABL_TEGRABL_FRU_EEPROM_DATA_SIZE  256

#pragma pack(1)

typedef struct {
  UINT64    SerialNumber[MAX_SPD_INSTANCE];
  UINT64    ChannelMap[MAX_SPD_INSTANCE];
  UINT64    Size;
  UINT16    TotalWidth;
  UINT16    DataWidth;
  UINT16    ManufacturerId;
  UINT8     FormFactor;
  UINT8     Rank;
  UINT8     Attribute[MAX_SPD_INSTANCE];
  UINT8     PartNumber[MAX_SPD_INSTANCE][30];
  UINT8     NumModules;
  UINT8     SpdDetect;
  UINT8     Reserved[30];
} TEGRABL_DRAM_CAMM_INFO;

#pragma pack()

#endif //__T410_RESOURCE_CONFIG_PRIVATE_H__
