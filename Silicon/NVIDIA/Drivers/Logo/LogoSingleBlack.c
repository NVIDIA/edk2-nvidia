/** @file
  Single Black Logo DXE Driver logo images

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/PcdLib.h>

#include "LogoPrivate.h"

EFI_IMAGE_ID  mLogoImageId[] = {
  FixedPcdGetBool (PcdLogoUseHorizontalImage) ? IMAGE_TOKEN (IMG_LOGO_HORIZONTAL) : IMAGE_TOKEN (IMG_LOGO)
};

UINTN  mLogoImageIdCount = sizeof (mLogoImageId) / sizeof (mLogoImageId[0]);
