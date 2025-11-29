/** @file
  BPMP Clock Protocol Definitions

  This header provides definitions for BPMP clock-related structures and
  subcommands that can be used by clients to communicate with BPMP via
  MRQ_CLK message requests.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __BPMP_CLOCK_PROTOCOL_H__
#define __BPMP_CLOCK_PROTOCOL_H__

#include <Uefi/UefiBaseType.h>

/**
  Clock subcommands for BPMP MRQ_CLK messages
**/
typedef enum {
  ClockSubcommandGetRate                 = 1,
  ClockSubcommandSetRate                 = 2,
  ClockSubcommandRoundRate               = 3,
  ClockSubcommandGetParent               = 4,
  ClockSubcommandSetParent               = 5,
  ClockSubcommandIsEnabled               = 6,
  ClockSubcommandEnable                  = 7,
  ClockSubcommandDisable                 = 8,
  ClockSubcommandProperties              = 9,
  ClockSubcommandPossibleParents         = 10,
  ClockSubcommandNumberOfPossibleParents = 11,
  ClockSubcommandGetPossibleParents      = 12,
  ClockSubcommandResetReferenceCount     = 13,
  ClockSubcommandGetAllInfo              = 14,
  ClockSubcommandGetMaxClockId           = 15,
  ClockSubcommandGetFmaxAtVMin           = 16,
  ClockSubcommandMax
} CLOCK_SUBCOMMAND;

#pragma pack (1)

/**
  BPMP Clock Request structure for MRQ_CLK messages

  This structure is used to send clock-related requests to BPMP via the
  BPMP IPC protocol using MRQ_CLK message type.
**/
typedef struct {
  UINT32    ClockId    : 24;  ///< Clock identifier (24 bits)
  UINT32    Subcommand : 8;   ///< Clock subcommand (8 bits)
  UINT32    ParentId;         ///< Parent clock ID (only used for set parent)
  UINT64    Rate;             ///< Clock rate in Hz (only used for set rate and round rate)
} BPMP_CLOCK_REQUEST;

#pragma pack ()

#endif /* __BPMP_CLOCK_PROTOCOL_H__ */
