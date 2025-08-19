/** @file
  Common C2C Library private header (internal use only)

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef __COMMON_C2C_LIB_PRIVATE_H__
#define __COMMON_C2C_LIB_PRIVATE_H__

typedef enum {
  CmdC2cQueryAbi            = 0,
  CmdC2cStartInitialization = 1,
  CmdC2cGetStatus           = 2,
  CmdC2cHotresetPrep        = 3,
  CmdC2cStartHotreset       = 4,
  CmdC2cMax,
} MRQ_C2C_COMMANDS;

#pragma pack (1)
typedef struct {
  UINT32    Command;
  UINT8     Partitions;
} MRQ_C2C_COMMAND_PACKET;
#pragma pack ()

#endif // __COMMON_C2C_LIB_PRIVATE_H__
