/** @file
  PCIe Bridge Support Functions

  This file contains PCIe bridge support functions for reading registers
  and calculating HPX masks.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  @par Reference(s):
  - PCI Firmware Specification - Revision 3.0
  - ACPI 6.4 specification
**/

#include <Library/AcpiLib.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/PciIo.h>
#include <Library/AmlLib/AmlLib.h>
#include "PcieBridgeSupport.h"
#include <Library/IoLib.h>

/** Find PCIe capability in standard capability list.

  @param  PciIo           PCI I/O protocol instance.
  @param  CapabilityId    Capability ID to search for (e.g., 0x10 for PCIe).

  @retval 0               Capability not found.
  @retval Other           Capability offset if found.
**/
static
UINT8
EFIAPI
FindPcieCapability (
  IN      CONST CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO  *PciInfo,
  IN  UINT8                                           CapabilityId
  )
{
  UINT8        CapabilityPointer;
  UINT8        NextCapabilityOffset;
  UINT8        PreviousOffset = 0;
  UINT8        LoopCount      = 0;
  UINT16       CapabilityHeader;
  UINT8        CurrentCapabilityId;
  const UINT8  MAX_CAPABILITY_LOOPS = 32; // Prevent infinite loops
  UINT16       StatusReg;
  UINT64       CfgBase;

  ASSERT (PciInfo != NULL);

  CfgBase = PciInfo->BaseAddress + (PciInfo->StartBusNumber << 20);

  StatusReg = MmioRead16 (CfgBase+0x06);
  if (!(StatusReg & 0x10)) {
    DEBUG ((DEBUG_VERBOSE, "%a: Device has no capabilities\n", __FUNCTION__));
    return 0;
  }

  // Get capability pointer
  CapabilityPointer = MmioRead8 (CfgBase+0x34);
  if ((CapabilityPointer == 0) || (CapabilityPointer == 0xFF)) {
    DEBUG ((DEBUG_VERBOSE, "%a: Invalid capability pointer\n", __FUNCTION__));
    return 0;
  }

  // Find capability in standard capability list
  NextCapabilityOffset = CapabilityPointer;

  while (NextCapabilityOffset != 0 && LoopCount < MAX_CAPABILITY_LOOPS) {
    // Force DWORD alignment by masking out bits 0 and 1
    NextCapabilityOffset = NextCapabilityOffset & 0xFC;

    // Check if alignment resulted in 0 (invalid)
    if (NextCapabilityOffset == 0) {
      DEBUG ((DEBUG_VERBOSE, "%a: Alignment resulted in 0, stopping search\n", __FUNCTION__));
      break;
    }

    // Bounds check: offset must be >= 0x40 (first valid capability) and <= 0xFC (last valid offset)
    if ((NextCapabilityOffset < 0x40) || (NextCapabilityOffset > 0xFC)) {
      DEBUG ((DEBUG_VERBOSE, "%a: Invalid capability offset 0x%02X\n", __FUNCTION__, NextCapabilityOffset));
      break;
    }

    // Bounds check: offset must be incrementing (not going backward)
    if (NextCapabilityOffset <= PreviousOffset) {
      DEBUG ((DEBUG_VERBOSE, "%a: Capability offset going backward (0x%02X -> 0x%02X)\n", __FUNCTION__, PreviousOffset, NextCapabilityOffset));
      break;
    }

    CapabilityHeader = MmioRead16 (CfgBase+NextCapabilityOffset);

    CurrentCapabilityId = (UINT8)(CapabilityHeader & 0xFF);
    if (CurrentCapabilityId == CapabilityId) {
      DEBUG ((DEBUG_INFO, "%a: Found capability 0x%02X at offset 0x%02X\n", __FUNCTION__, CapabilityId, NextCapabilityOffset));
      return NextCapabilityOffset;
    }

    PreviousOffset       = NextCapabilityOffset;
    NextCapabilityOffset = (UINT8)(CapabilityHeader >> 8);
    LoopCount++;
  }

  if (LoopCount >= MAX_CAPABILITY_LOOPS) {
    DEBUG ((DEBUG_VERBOSE, "%a: Maximum capability loops reached\n", __FUNCTION__));
  }

  DEBUG ((DEBUG_VERBOSE, "%a: Capability 0x%02X not found\n", __FUNCTION__, CapabilityId));
  return 0;
}

/** Find extended PCIe capability in extended capability list.

  @param  PciIo           PCI I/O protocol instance.
  @param  CapabilityId    Extended capability ID to search for (e.g., 0x0001 for AER).

  @retval 0               Capability not found.
  @retval Other           Capability offset if found.
**/
static
UINT32
EFIAPI
FindExtendedPcieCapability (
  IN      CONST CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO  *PciInfo,
  IN  UINT16                                          CapabilityId
  )
{
  UINT32       NextExtCapabilityOffset;
  UINT32       PreviousExtOffset = 0;
  UINT8        ExtLoopCount      = 0;
  UINT32       TempValue;
  UINT16       CurrentCapabilityId;
  const UINT8  MAX_EXT_CAPABILITY_LOOPS = 64; // Prevent infinite loops
  UINT64       CfgBase;

  ASSERT (PciInfo != NULL);

  CfgBase = PciInfo->BaseAddress + (PciInfo->StartBusNumber << 20);

  // Find extended capability starting at 0x100
  NextExtCapabilityOffset = 0x100;

  while (NextExtCapabilityOffset != 0 && NextExtCapabilityOffset < 0x1000 && ExtLoopCount < MAX_EXT_CAPABILITY_LOOPS) {
    // Force DWORD alignment by masking out bits 0 and 1
    NextExtCapabilityOffset = NextExtCapabilityOffset & 0xFFC;

    // Check if alignment resulted in 0 (invalid)
    if (NextExtCapabilityOffset == 0) {
      DEBUG ((DEBUG_VERBOSE, "%a: Alignment resulted in 0, stopping search\n", __FUNCTION__));
      break;
    }

    // Bounds check: offset must be >= 0x100 (first valid extended capability) and <= 0xFFC (last valid offset)
    if ((NextExtCapabilityOffset < 0x100) || (NextExtCapabilityOffset > 0xFFC)) {
      DEBUG ((DEBUG_VERBOSE, "%a: Invalid extended capability offset 0x%03X\n", __FUNCTION__, NextExtCapabilityOffset));
      break;
    }

    // Bounds check: offset must be incrementing (not going backward)
    if (NextExtCapabilityOffset <= PreviousExtOffset) {
      DEBUG ((DEBUG_VERBOSE, "%a: Extended capability offset going backward (0x%03X -> 0x%03X)\n", __FUNCTION__, PreviousExtOffset, NextExtCapabilityOffset));
      break;
    }

    TempValue = MmioRead32 (CfgBase+NextExtCapabilityOffset);

    CurrentCapabilityId = (UINT16)(TempValue & 0xFFFF);
    if (CurrentCapabilityId == CapabilityId) {
      DEBUG ((DEBUG_INFO, "%a: Found extended capability 0x%04X at offset 0x%03X\n", __FUNCTION__, CapabilityId, NextExtCapabilityOffset));
      return NextExtCapabilityOffset;
    }

    PreviousExtOffset       = NextExtCapabilityOffset;
    NextExtCapabilityOffset = (TempValue >> 20) & 0xFFC;  // Next capability offset
    ExtLoopCount++;
  }

  if (ExtLoopCount >= MAX_EXT_CAPABILITY_LOOPS) {
    DEBUG ((DEBUG_VERBOSE, "%a: Maximum extended capability loops reached\n", __FUNCTION__));
  }

  DEBUG ((DEBUG_VERBOSE, "%a: Extended capability 0x%04X not found\n", __FUNCTION__, CapabilityId));
  return 0;
}

/** Read all relevant PCIe bridge registers.

  This function reads all PCIe bridge registers needed for _HPX configuration.

  @param [in]       PciIo       PCI IO protocol instance.
  @param [out]      BridgeRegs  Structure to store register values.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
  @retval EFI_DEVICE_ERROR        Device error.
**/
static
EFI_STATUS
EFIAPI
ReadPcieBridgeRegisters (
  IN      CONST CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO  *PciInfo,
  OUT     PCIE_BRIDGE_REGISTERS                       *BridgeRegs
  )
{
  UINT32  AerCapabilityOffset;
  UINT8   PcieCapabilityOffset;
  UINT64  CfgBase;

  ASSERT (PciInfo != NULL);
  ASSERT (BridgeRegs != NULL);

  CfgBase = PciInfo->BaseAddress + (PciInfo->StartBusNumber << 20);

  //
  // _HPX is applied by the OS to every device under this bridge (switch
  // DSPs/USPs and EPs). The AER UE Mask / UE Severity / CE Mask values
  // delivered through _HPX must therefore be the spec values for the
  // S-DSP / USP / EP tier, not the Root Port's runtime register contents
  // (which include RP-only masking such as Completion Timeout).
  //
  // We use the static spec values from PcieBridgeSupport.h directly and
  // skip reading those three registers from hardware.
  //
  BridgeRegs->UncorrectableErrorMask     = UE_MASK;
  BridgeRegs->UncorrectableErrorSeverity = UE_SEV;
  BridgeRegs->CorrectableErrorMask       = CE_MASK;
  BridgeRegs->DeviceControl              = DEV_CTRL;

  // Find PCIe capability in standard capability list
  PcieCapabilityOffset = FindPcieCapability (PciInfo, PCIE_CAPABILITY_ID);
  if (PcieCapabilityOffset == 0) {
    DEBUG ((DEBUG_WARN, "%a: PCIe capability not found, using default values\n", __FUNCTION__));
    return EFI_DEVICE_ERROR;
  }

  // Find AER capability in extended capability list
  AerCapabilityOffset = FindExtendedPcieCapability (PciInfo, AER_EXTENDED_CAPABILITY_ID);
  if (AerCapabilityOffset == 0) {
    DEBUG ((DEBUG_WARN, "%a: AER capability not found, using default values for AER registers\n", __FUNCTION__));
    return EFI_DEVICE_ERROR;
  }

  // Read Advanced Error Capabilities and Control Register (informational only;
  // _HPX does not consume this for AER UE/CE programming).
  BridgeRegs->AdvancedErrorCapabilities = MmioRead32 (CfgBase+AerCapabilityOffset + AER_CAP_ADVANCED_ERROR_CAPABILITIES_OFFSET);
  // Read Device Control Register
  BridgeRegs->DeviceControl = MmioRead16 (CfgBase+PcieCapabilityOffset + PCIE_CAP_DEVICE_CONTROL_OFFSET);
  // Read Link Control Register
  BridgeRegs->LinkControl = MmioRead16 (CfgBase+PcieCapabilityOffset + PCIE_CAP_LINK_CONTROL_OFFSET);

  DEBUG ((
    DEBUG_INFO,
    "%a: HPX bridge register values - UEM: 0x%08x (spec), UES: 0x%08x (spec), CEM: 0x%08x (spec), AEC: 0x%08x\n",
    __FUNCTION__,
    BridgeRegs->UncorrectableErrorMask,
    BridgeRegs->UncorrectableErrorSeverity,
    BridgeRegs->CorrectableErrorMask,
    BridgeRegs->AdvancedErrorCapabilities
    ));

  DEBUG ((
    DEBUG_INFO,
    "%a: HPX bridge register values - DC: 0x%04x, LC: 0x%04x\n",
    __FUNCTION__,
    BridgeRegs->DeviceControl,
    BridgeRegs->LinkControl
    ));

  return EFI_SUCCESS;
}

/** Update named integer in HPX object directly.

  This function updates a named integer in the HPX object using direct name lookup.

  @param [in, out]  HpxNode     _HPX method node to update.
  @param [in]       Name        Name of the integer to update.
  @param [in]       Value       Value to set.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
  @retval EFI_NOT_FOUND           Named integer not found.
**/
static
EFI_STATUS
EFIAPI
UpdateHpxNamedInteger (
  IN  OUT   AML_OBJECT_NODE_HANDLE  HpxNode,
  IN        CONST CHAR8             *Name,
  IN        UINT32                  Value
  )
{
  EFI_STATUS              Status;
  AML_OBJECT_NODE_HANDLE  NamedNode;

  ASSERT (HpxNode != NULL);
  ASSERT (Name != NULL);

  // Find the named integer in the HPX object
  Status = AmlFindNode (HpxNode, Name, &NamedNode);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "%a: Failed to find named integer '%a', %r\n", __FUNCTION__, Name, Status));
    return Status;
  }

  // Update the integer value
  Status = AmlNameOpUpdateInteger (NamedNode, Value);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_WARN, "%a: Failed to update named integer '%a', %r\n", __FUNCTION__, Name, Status));
    return Status;
  }

  return EFI_SUCCESS;
}

/** Update all _HPX named integers based on actual bridge register settings.

  This function updates all named integers in the _HPX method based on
  actual PCIe bridge register values read from hardware.

  @param [in, out]  HpxNode     _HPX method node to update.
  @param [in]       BridgeRegs  Bridge register values.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
  @retval EFI_OUT_OF_RESOURCES    Could not allocate memory.
**/
static
EFI_STATUS
EFIAPI
UpdateAllHpxPackageElements (
  IN  OUT   AML_OBJECT_NODE_HANDLE  HpxNode,
  IN        PCIE_BRIDGE_REGISTERS   *BridgeRegs
  )
{
  EFI_STATUS  Status;

  ASSERT (HpxNode != NULL);
  ASSERT (BridgeRegs != NULL);

  // Update Type 2 HPX values (18 elements) - Direct named integer updates
  Status = UpdateHpxNamedInteger (HpxNode, "UMAM", BridgeRegs->UncorrectableErrorMask);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateHpxNamedInteger (HpxNode, "UMOM", BridgeRegs->UncorrectableErrorMask);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateHpxNamedInteger (HpxNode, "USAM", BridgeRegs->UncorrectableErrorSeverity);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateHpxNamedInteger (HpxNode, "USOM", BridgeRegs->UncorrectableErrorSeverity);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateHpxNamedInteger (HpxNode, "CMAM", BridgeRegs->CorrectableErrorMask);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateHpxNamedInteger (HpxNode, "CMOM", BridgeRegs->CorrectableErrorMask);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateHpxNamedInteger (HpxNode, "DCAM", BridgeRegs->DeviceControl);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateHpxNamedInteger (HpxNode, "DCOM", BridgeRegs->DeviceControl);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  DEBUG ((
    DEBUG_INFO,
    "%a: Successfully updated all _HPX package elements\n",
    __FUNCTION__
    ));

  return EFI_SUCCESS;
}

/** Update _HPX package values based on actual bridge register settings.

  This function modifies the _HPX method's package values based on
  actual PCIe bridge register settings read from hardware.

  @param [in]       PciInfo     Pci device information.
  @param [in, out]  HpxNode     _HPX method node to update.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
  @retval EFI_OUT_OF_RESOURCES    Could not allocate memory.
**/
static
EFI_STATUS
EFIAPI
UpdateHpxPackageValues (
  IN      CONST CM_ARCH_COMMON_PCI_CONFIG_SPACE_INFO  *PciInfo,
  IN  OUT   AML_OBJECT_NODE_HANDLE                    HpxNode
  )
{
  EFI_STATUS             Status;
  PCIE_BRIDGE_REGISTERS  BridgeRegs = { 0 };

  ASSERT (HpxNode != NULL);
  ASSERT (PciInfo != NULL);

  // Read all relevant PCIe bridge registers
  Status = ReadPcieBridgeRegisters (PciInfo, &BridgeRegs);
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_WARN,
      "%a: Failed to read PCIe bridge registers, Status = %r\n",
      __FUNCTION__,
      Status
      ));
    return Status;
  }

  // Update all _HPX package elements based on actual register settings
  Status = UpdateAllHpxPackageElements (HpxNode, &BridgeRegs);
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_WARN,
      "%a: Failed to update _HPX package elements, Status = %r\n",
      __FUNCTION__,
      Status
      ));
  }

  return Status;
}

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
  )
{
  EFI_STATUS              Status;
  AML_OBJECT_NODE_HANDLE  HpxNode;

  ASSERT (PciNode != NULL);

  Status = AmlFindNode (PciNode, "_HPX", &HpxNode);
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_WARN,
      "%a: Failed to find _HPX node, Status = %r\n",
      __FUNCTION__,
      Status
      ));
    return Status;
  }

  // Update _HPX package values
  Status = UpdateHpxPackageValues (PciInfo, HpxNode);

  return Status;
}
