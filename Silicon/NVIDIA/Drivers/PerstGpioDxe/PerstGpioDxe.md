# PerstGpioDxe Driver

## Overview

The PerstGpioDxe (PCIe Reset GPIO Driver) is a DXE driver responsible for managing PCIe PERST (PCI Express Reset) signals via GPIO pins. This driver ensures proper reset sequencing for PCIe devices during system initialization.

## Purpose

PCIe devices require a proper reset sequence before they can be configured and enumerated by the system. This driver:

1. Parses device tree nodes to identify PERST GPIO pins
2. Asserts reset (GPIO LOW) to ensure devices start from a known state
3. De-asserts reset (GPIO HIGH) in a synchronized manner after appropriate delays
4. Ensures PCIe spec-compliant timing is met

## Boot Sequence Integration

```
Boot Start
    ↓
[PerstGpioDxe loads - depends on gEmbeddedGpioProtocolGuid]
    ↓
[Parse DT for PERST GPIOs]
    ↓
[Assert Reset: Set all GPIOs LOW]
    ↓
[Wait 500ms - Reset Assertion Period]
    ↓
[De-assert Reset: Set all GPIOs HIGH - Synchronized Release]
    ↓
[Wait 200ms - Post-Reset Stabilization]
    ↓
[Install gNVIDIAPerstGpioProtocolGuid]
    ↓
[Dependent drivers can now start - they wait on this protocol via DEPEX]
```

## Protocol Interface

### Installed Protocol
- **GUID**: `gNVIDIAPerstGpioProtocolGuid`
- **Purpose**: Signals that PERST GPIO sequencing is complete
- **Data**: NULL (marker protocol only)

Drivers that depend on PERST signals being properly sequenced should declare a dependency on this protocol in their `.inf` DEPEX section:

```
[Depex]
  gNVIDIAPerstGpioProtocolGuid
```

## Device Tree Binding

The driver searches for device tree nodes with the compatible string:
```
compatible = "nvidia,t410-perst";
```

### Required Properties

#### `gpios`
Array of GPIO specifiers for PERST control. Each entry consists of 3 uint32 values:
- GPIO controller phandle
- GPIO pin number
- GPIO flags (currently unused)

### Example Device Tree Node

```dts
pcie_perst: pcie-perst {
    compatible = "nvidia,t410-perst";
    status = "okay";
    gpios = <&gpio_main 0x10 0>,  /* Controller 1, GPIO 16 */
            <&gpio_main 0x11 0>;  /* Controller 1, GPIO 17 */
};
```

## Reset Sequence Timing

The driver implements a two-phase reset sequence:

### Phase 1: Reset Assertion (GPIO LOW)
- **Duration**: 500ms (conservative, spec requires 100ms minimum)
- **Purpose**: 
  - Ensure devices enter a known reset state
  - Allow power supplies to stabilize
  - Handle devices that may not be in reset at boot

### Phase 2: Reset De-assertion (GPIO HIGH)
- **Synchronization**: All GPIOs toggled in quick succession
- **Post-Reset Wait**: 200ms (conservative, spec requires 100ms minimum)
- **Purpose**:
  - Ensure all devices exit reset simultaneously
  - Allow time for link training (Gen-3+)
  - Prepare devices for configuration space access

### Rationale for Two-Phase Approach

1. **Unknown Initial State**: GPIO pins may be floating or in undefined states at boot
2. **Synchronized Release**: Multiple PCIe devices released from reset at the same time ensures:
   - Coordinated link training
   - Predictable enumeration order
   - No race conditions between interconnected devices
3. **Clean Reset Pulse**: Some devices may not be in reset at boot and require explicit reset

## Design Evolution

### Previous Implementation (Event-Based)
The original design used an event-driven callback mechanism:
- Driver registered for `gNVIDIAPcieControllerInitCompleteProtocolGuid` notification
- GPIO toggle occurred in callback after PCIe controllers initialized
- More complex with event management and cleanup

### Current Implementation (Synchronous)
The refactored design performs GPIO sequencing during driver initialization:
- Simpler, more maintainable code
- Eliminates event handling complexity
- Ensures PERST completion before dependent drivers start (via DEPEX)
- Clearer boot sequence ordering

## Error Handling

The driver uses a graceful degradation approach:
- If no PERST nodes are found in device tree, the protocol is still installed
- If individual GPIO operations fail, processing continues for remaining GPIOs
- Warnings are logged for failures, but boot continues
- This ensures the system can boot even if PERST control is unavailable

## Dependencies

### Required Protocols (DEPEX)
- `gEmbeddedGpioProtocolGuid` - GPIO control interface

### Library Classes
- `DebugLib` - Debug logging
- `UefiBootServicesTableLib` - UEFI boot services
- `UefiDriverEntryPoint` - Driver entry point
- `DeviceTreeHelperLib` - Device tree parsing
- `FdtLib` - Flattened device tree library
- `MemoryAllocationLib` - Memory management

## PCIe Specification Compliance

This driver implements timing requirements from:
- **PCIe Base Specification 6.0, Revision 0.1, Section 6.6.1**
  - Minimum 100ms reset assertion (T-PVPERL)
  - Minimum 100ms post-reset wait before config access
  - Extended timing for Gen-3+ link training

Conservative timing values (500ms/200ms) are used to accommodate:
- Slower devices
- Higher generation link speeds (Gen-3, Gen-4, Gen-5)
- Platform-specific variations

## Troubleshooting

### Device Tree Issues
- Verify node has `compatible = "nvidia,t410-perst"`
- Check that node `status = "okay"`
- Validate GPIO phandles and pin numbers

### GPIO Control Failures
- Check `gEmbeddedGpioProtocolGuid` is available
- Verify GPIO controller initialization
- Review debug logs for specific GPIO failures

### Timing Issues
- If devices fail to enumerate, timing delays may need adjustment
- Check PCIe device datasheets for specific PERST requirements
- Consider increasing delays for slower devices

## Debug Output

Enable debug output to see driver operation:
```
DEBUG_INFO: "Toggling N PERST GPIO(s) during initialization"
DEBUG_INFO: "PERST GPIO toggle sequence completed"
DEBUG_INFO: "PerstGpio protocol installed successfully"
```

Failures are logged as:
```
DEBUG_WARN: Failed to find/parse device tree nodes
DEBUG_ERROR: Failed to assert/de-assert specific GPIOs
```

## Integration Notes

1. **Platform Integration**: Add device tree nodes for platform-specific PERST GPIOs
2. **Dependent Drivers**: Add `gNVIDIAPerstGpioProtocolGuid` to DEPEX of drivers requiring PERST
3. **Timing Tuning**: Adjust `PERST_DELAY_IN_MILLISEC` values if needed for specific platforms
4. **Multiple Controllers**: Driver handles multiple PERST nodes and multiple GPIOs per node

## References

- PCIe Base Specification 6.0 (Section 6.6.1 - Conventional Reset)
- NVIDIA Device Tree Bindings
- UEFI Specification (Boot Services, Protocol Management)

## Copyright

SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

SPDX-License-Identifier: BSD-2-Clause-Patent
