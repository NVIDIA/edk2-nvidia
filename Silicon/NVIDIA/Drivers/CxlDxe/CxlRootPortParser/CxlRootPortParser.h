/** @file
  CXL Root Port parser header.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef CXL_ROOT_PORT_PARSER_H_
#define CXL_ROOT_PORT_PARSER_H_

#include "../CxlDxe.h"

/**
  Function to parse a CXL Root Port CXL entity.

  @param  [in]  Controller        The Controller handle of the entity.
  @param  [in]  CxlParentHandle   The handle of the entity's parent.
  @param  [in]  PciIo             The PciIo protocol of the entity.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
**/
EFI_STATUS
EFIAPI
CxlRootPort (
  IN  EFI_HANDLE           Controller,
  IN  EFI_HANDLE           CxlParentHandle,
  IN  EFI_PCI_IO_PROTOCOL  *PciIo
  );

#endif // CXL_ROOT_PORT_PARSER_H_
