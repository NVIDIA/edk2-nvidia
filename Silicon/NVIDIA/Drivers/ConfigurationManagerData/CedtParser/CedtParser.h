/** @file
  CXL Early Discovery Table (CEDT) Parser.

  This module provides the CEDT parser functionality for dynamically generating
  CXL Host Bridge Structures (CHBS) and CXL Fixed Memory Window Structures (CFMWS)
  based on NVIDIA PCI Host Bridge Configuration Protocol instances.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef CEDT_PARSER_H_
#define CEDT_PARSER_H_

#include <Library/NvCmObjectDescUtility.h>
#include <Protocol/PciHostBridgeConfiguration.h>

/** CEDT parser function.

  This parser dynamically generates CXL Host Bridge Structures (CHBS) and
  CXL Fixed Memory Window Structures (CFMWS) based on the NVIDIA PCI Host
  Bridge Configuration Protocol instances. It also creates CXL System
  Description Structures (CSDS) for ACPI 6.5 revision 2 support.

  The parser locates all NVIDIA PCI Host Bridge Configuration Protocol instances
  and uses their data to populate the Configuration Manager with:
  - CXL Host Bridge Information objects
  - CXL Fixed Memory Window Information objects
  - CXL System Description Information objects
  - CEDT ACPI table generator registration

  A parser parses a Device Tree to populate a specific CmObj type. None,
  one or many CmObj can be created by the parser.
  The created CmObj are then handed to the parser's caller through the
  HW_INFO_ADD_OBJECT interface.
  This can also be a dispatcher. I.e. a function that not parsing a
  Device Tree but calling other parsers.

  @param [in]  ParserHandle    A handle to the parser instance.
  @param [in]  FdtBranch       When searching for DT node name, restrict
                               the search to this Device Tree branch.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_ABORTED             An error occurred.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
  @retval EFI_NOT_FOUND           Not found.
  @retval EFI_UNSUPPORTED         Unsupported.
  @retval EFI_OUT_OF_RESOURCES    Insufficient memory.
**/
EFI_STATUS
EFIAPI
CedtParser (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        INT32                  FdtBranch
  );

#endif // CEDT_PARSER_H_
