/** @file
  Host-build wrapper for CedtParser.c.

  CedtParser.c reaches DynamicTablesPkg headers (via NvCmObjectDescUtility)
  before including <Uefi.h>.  In a HOST_APPLICATION build AutoGen.h does not
  pre-define UEFI base types, so those headers fail to compile.  This wrapper
  includes <Uefi.h> first so that all UEFI types are visible when the parser
  source is processed.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include "../CedtParser.c"
