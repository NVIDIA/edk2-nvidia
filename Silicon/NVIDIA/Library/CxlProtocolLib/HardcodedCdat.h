/** @file

  Hardcoded CDAT definitions

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef _HARDCODED_CDAT_H_
#define _HARDCODED_CDAT_H_

#include <Uefi.h>

#include <Library/Cdat_1_04.h>

#define CDAT_TYPE2_DPA_BASE    0
#define CDAT_TYPE2_DPA_LENGTH  (3ull*SIZE_1GB)

typedef struct {
  CDAT_HEADER         Header;
  DSMAS_STRUCTURE     Dsmas;  // Memory with or without initiator, one per memory range
  DSIS_STRUCTURE      Dsis;   // Initiator, one per initiator
  DSEMTS_STRUCTURE    Dsemts; // Memory type, one or more per DSMAS
} TYPE2_CDAT_TABLE;

extern TYPE2_CDAT_TABLE  CdatType2;

#endif // _HARDCODED_CDAT_H_
