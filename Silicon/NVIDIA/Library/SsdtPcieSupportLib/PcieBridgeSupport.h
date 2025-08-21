/** @file
  PCIe Bridge Support Functions

  This file contains function declarations for PCIe bridge support functions.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  @par Reference(s):
  - PCI Firmware Specification - Revision 3.0
  - ACPI 6.4 specification
**/

#ifndef PCIE_BRIDGE_SUPPORT_H_
#define PCIE_BRIDGE_SUPPORT_H_

#include <Library/AcpiLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/PciRootBridgeConfigurationIo.h>
#include <Protocol/AcpiTable.h>

// Module specific include files.
#include <AcpiTableGenerator.h>
#include <ConfigurationManagerObject.h>

//
// PCIe Bridge Register Values used to program _HPX (PCI Hot-Plug Parameters
// Type 2). The OS reads _HPX and applies these to every device under the
// bridge, including switch DSPs/USPs and Endpoints. To match the spec
// programming for those tiers, _HPX must NOT carry the Root-Port-only bits.
//
// AER Uncorrectable Error Mask (S-DSP / USP / EP tier):
//   bit 22 - Uncorrectable Internal Error  (masked)
//   bit 26 - Poisoned TLP Egress Blocked   (masked)
//   bit 14 - Completion Timeout            (UNMASKED -- RP-only mask)
//   all other bits = 0
//
#define UE_MASK  (BIT22 | BIT26)
// AER Uncorrectable Error Severity (uniform across RP / S-DSP / EP):
//   bit 4 - data link protocol error
//   bit 5 - surprise down
//   bit 13 - flow control protocol
//   bit 17 - receiver overflow
//   bit 18 - malformed tlp
//   bit 22 - internal error
//   bit 28 - IDE check fail
#define UE_SEV  ((1<<4) | (1<<5) | (1<<13) | (1<<17) | (1<<18) | (1<<22) | (1<<28))
// AER Correctable Error Mask (uniform across RP / S-DSP / EP):
//   bit 13 - Advisory Non-Fatal Error
//   bit 14 - Corrected Internal Error
//   bit 15 - Header Log Overflow
#define CE_MASK  (BIT13 | BIT14 | BIT15)

#define ADV_ERR_CAP_AND_MASK  0xFFFFFFFF
#define ADV_ERR_CAP_OR_VALUE  0x00000000

#define DEV_CTRL  0x5957

#define LINK_CTRL_AND_MASK  0xFFFF
#define LINK_CTRL_OR_VALUE  0x0000

#define SEC_UE_SEV_AND_MASK  0xFFFFFFFF
#define SEC_UE_SEV_OR_VALUE  0x00000000

#define SEC_UE_MASK_AND_MASK  0xFFFFFFFF
#define SEC_UE_MASK_OR_VALUE  0x00000000

#define DEV_CAP2_MATCH  0x00000003

#define DEV_CTRL2_MATCH_MASK   0xFFFFFFF0
#define DEV_CTRL2_MATCH_VALUE  0x00000005

// PCIe Capability Register Offsets
#define PCIE_CAP_DEVICE_CONTROL_OFFSET  0x08
#define PCIE_CAP_LINK_CONTROL_OFFSET    0x10

// AER Capability Register Offsets
#define AER_CAP_UNCORRECTABLE_ERROR_MASK_OFFSET      0x08
#define AER_CAP_UNCORRECTABLE_ERROR_SEVERITY_OFFSET  0x0C
#define AER_CAP_CORRECTABLE_ERROR_MASK_OFFSET        0x14
#define AER_CAP_ADVANCED_ERROR_CAPABILITIES_OFFSET   0x18

// PCIe Capability and AER Capability IDs
#define PCIE_CAPABILITY_ID          0x10
#define AER_EXTENDED_CAPABILITY_ID  0x0001

// Forward declaration of PCIE_BRIDGE_REGISTERS structure
typedef struct {
  UINT32    UncorrectableErrorMask;              // AER capability offset 0x04
  UINT32    UncorrectableErrorSeverity;          // AER capability offset 0x08
  UINT32    CorrectableErrorMask;                // AER capability offset 0x0C
  UINT32    AdvancedErrorCapabilities;           // AER capability offset 0x10
  UINT16    DeviceControl;                       // PCIe capability offset 0x08 (Device Control Register)
  UINT16    LinkControl;                         // PCIe capability offset 0x10 (Link Control Register)
} PCIE_BRIDGE_REGISTERS;

/** Add an _HPX template method to the PciNode.

  The _HPX method is provided as an AML blob. The blob is
  parsed and attached at the end of the PciNode list of variable elements.
  Package values can be updated based on MB1 BCT settings.

  @param [in]       PciInfo     Pci device information.
  @param [in, out]  PciNode     Pci node to amend.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
  @retval EFI_OUT_OF_RESOURCES    Could not allocate memory.
**/
EFI_STATUS
EFIAPI
AddHpxMethod (
  IN      CONST CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO  *PciInfo,
  IN  OUT   AML_OBJECT_NODE_HANDLE                    PciNode
  );

#endif // PCIE_BRIDGE_SUPPORT_H_
