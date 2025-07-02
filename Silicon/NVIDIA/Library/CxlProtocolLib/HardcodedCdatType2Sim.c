/** @file

  Hardcoded CDAT for Type 2 in Sim

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include "HardcodedCdat.h"
#include <Uefi.h>

#include <Library/Cdat_1_04.h>

TYPE2_CDAT_TABLE  CdatType2 = {
  .Header                            = {
    .Length   = sizeof (TYPE2_CDAT_TABLE),
    .Revision = CDAT_HEADER_REVISION,
    .Checksum = 0,
    .Sequence = 0
  },
  .Dsmas                             = {
    .Header                          = {
      .Type   = CDAT_STRUCTURE_TYPE_DSMAS,
      .Length = sizeof (DSMAS_STRUCTURE)
    },
    .DsmadHandle = 0,
    .Flags       = {
      .Uint8                         = 0
    },
    .DpaBase   = CDAT_TYPE2_DPA_BASE,
    .DpaLength = CDAT_TYPE2_DPA_LENGTH
  },
  .Dsis                              = {
    .Header                          = {
      .Type   = CDAT_STRUCTURE_TYPE_DSIS,
      .Length = sizeof (DSIS_STRUCTURE)
    },
    .Flags                           = {
      .Bits                          = {
        .InitiatorWithMemoryAttached = 1
      }
    },
    .Handle                          = 0
  },
  .Dsemts                            = {
    .Header                          = {
      .Type   = CDAT_STRUCTURE_TYPE_DSEMTS,
      .Length = sizeof (DSEMTS_STRUCTURE)
    },
    .DsmasHandle   = 0,
    .EfiMemoryType = DSEMTS_EFI_CONVENTIONAL_MEMORY_WITH_SP_ATTRIBUTE,
    .DpaOffset     = CDAT_TYPE2_DPA_BASE,
    .DpaLength     = CDAT_TYPE2_DPA_LENGTH
  }
};
