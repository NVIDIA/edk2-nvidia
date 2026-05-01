/** @file
  Host-build wrapper for GicParser files.

  Includes all five Gic parser source files so that RegisterGicParsers and
  each sub-parser are compiled into a single translation unit for the
  HOST_APPLICATION build.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include "../RegisterGicParsers.c"
#include "../GicDParser.c"
#include "../GicItsParser.c"
#include "../GicMsiFrameParser.c"
#include "../GicRedistributorParser.c"
