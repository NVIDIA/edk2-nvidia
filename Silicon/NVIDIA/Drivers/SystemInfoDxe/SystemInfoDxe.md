<!-- SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved. -->
<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->

# SystemInfoDxe - System Information DXE Driver

## Overview

SystemInfoDxe is a DXE driver that prints system configuration information at the EndOfDxe event (before BDS phase). It provides a centralized mechanism to dump various system configuration details for debugging and validation purposes.

## Purpose

This driver addresses the requirement to automatically print system configuration information (such as clock frequencies) during boot for debugging and validation. It is particularly useful for:

1. **Debug Builds** - Validating system configuration before OS handoff
2. **Datacenter Platforms** - Verifying hardware configuration on server systems
3. **Platform Validation** - Ensuring correct clock/power settings

**Note:** This driver only runs on silicon platforms. It is automatically disabled on simulation, emulation, and FPGA platforms.

## Features

### Currently Implemented

- **Clock Frequencies** - Prints all system clocks with their names, states, frequencies, and parent clock IDs
- **Multi-Socket Support** - Automatically discovers and enumerates clocks across all sockets using BPMP phandles

### Planned for Future

- Memory configuration
- PCIe topology
- CPU configuration

## Configuration

### KConfig Options

The driver is controlled via KConfig options in `Platform/NVIDIA/Kconfig`:

```kconfig
config SYSTEM_INFO_AT_END_OF_DXE
  bool "Print system info at EndOfDxe"
  default y if BUILD_DATACENTER
  help
    Print system configuration information at the EndOfDxe event (before BDS).

if SYSTEM_INFO_AT_END_OF_DXE
  menu "System Info Options"
    config SYSTEM_INFO_CLOCK
      bool "Print clock frequencies"
      default y
      help
        Print all clock frequencies at EndOfDxe.
  endmenu
endif
```

### PCDs

| PCD | Type | Default | Description |
|-----|------|---------|-------------|
| `PcdSystemInfoAtEndOfDxe` | BOOLEAN | FALSE | Master switch - enables the driver |
| `PcdSystemInfoPrintClocks` | BOOLEAN | FALSE | Enable clock frequency printing |

### Default Behavior

- **DEBUG builds only**: The driver is only compiled for non-RELEASE builds
- **Datacenter DEBUG builds** (`BUILD_DATACENTER`): Enabled by default via KConfig
- **Other DEBUG builds**: Disabled by default (can be enabled via KConfig)
- **RELEASE builds**: Not available (driver is not compiled)

### Enabling/Disabling

To disable for a specific DEBUG build, add to your `.defconfig`:
```
CONFIG_SYSTEM_INFO_AT_END_OF_DXE=n
```

To enable for non-datacenter DEBUG builds:
```
CONFIG_SYSTEM_INFO_AT_END_OF_DXE=y
CONFIG_SYSTEM_INFO_CLOCK=y
```

**Note:** This driver cannot be enabled for RELEASE builds as it is excluded from compilation.

## Output Format

When enabled, the driver produces output similar to:

```
SystemInfo: ===== System Configuration at EndOfDxe =====
ClockInfo: --- Clock Frequencies (2 sockets) ---
ClockInfo: [S0:C  0] clk_m                    : 19 MHz
ClockInfo: [S0:C  1] pll_e                    : 100 MHz         Parent: clk_m
ClockInfo: [S0:C  2] nafll_cluster0           : 2300 MHz        Parent: pll_e
...
ClockInfo: [S1:C  0] clk_m                    : 19 MHz
ClockInfo: [S1:C  1] pll_e                    : 100 MHz         Parent: clk_m
...
ClockInfo: --- End Clock Frequencies (128 clocks) ---
SystemInfo: ===== End System Configuration =====
```

Output format:
- Only **enabled clocks** are printed (disabled clocks are skipped)
- `[S<socket>:C<id>]` shows socket number and clock ID for easy identification
- Clock name is left-aligned with fixed width for consistent formatting
- Frequency and parent clock name (if available) follow

## Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                    SystemInfoDxe Flow                       │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│  SystemInfoDxeInitialize()                                  │
│           ↓                                                 │
│  ┌─────────────────────────────────────────┐                │
│  │ Check PcdSystemInfoAtEndOfDxe           │                │
│  └─────────────────────────────────────────┘                │
│           ↓ (if TRUE)                                       │
│  ┌─────────────────────────────────────────┐                │
│  │ Register EndOfDxe Event Callback        │                │
│  └─────────────────────────────────────────┘                │
│           ↓                                                 │
│         ... DXE phase continues ...                         │
│           ↓                                                 │
│  ┌─────────────────────────────────────────┐                │
│  │ EndOfDxe Event Triggered (before BDS)   │                │
│  └─────────────────────────────────────────┘                │
│           ↓                                                 │
│  SystemInfoEndOfDxeCallback()                               │
│           ↓                                                 │
│  ┌─────────────────────────────────────────┐                │
│  │ if (PcdSystemInfoPrintClocks)           │                │
│  │   ClockInfoPrintAll()                   │                │
│  └─────────────────────────────────────────┘                │
│           ↓                                                 │
│  ┌─────────────────────────────────────────┐                │
│  │ (Future: Memory, PCIe, etc.)            │                │
│  └─────────────────────────────────────────┘                │
│           ↓                                                 │
│  ┌─────────────────────────────────────────┐                │
│  │ Close Event (single execution)          │                │
│  └─────────────────────────────────────────┘                │
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

## Dependencies

### Library Classes

| Library | Purpose |
|---------|---------|
| `BaseLib` | Basic operations |
| `ClockInfoLib` | Clock enumeration and printing |
| `DebugLib` | Debug output |
| `PcdLib` | PCD access |
| `TegraPlatformInfoLib` | Platform type detection (silicon vs simulation) |
| `UefiBootServicesTableLib` | Boot services |
| `UefiDriverEntryPoint` | Driver entry point |

### Protocols

| Protocol | GUID | Usage |
|----------|------|-------|
| SCMI Clock2 Protocol | `gArmScmiClock2ProtocolGuid` | Driver DEPEX (waits for clock protocol) |
| BPMP IPC Protocol | `gNVIDIABpmpIpcProtocolGuid` | Used by ClockInfoLib for multi-socket phandle discovery |

### GUIDs

| GUID | Purpose |
|------|---------|
| `gEfiEndOfDxeEventGroupGuid` | EndOfDxe event registration |

## Build Information

### Module INF

```
Silicon/NVIDIA/Drivers/SystemInfoDxe/SystemInfoDxe.inf
```

### DSC/FDF Integration

The driver is automatically included in DEBUG builds when `CONFIG_SYSTEM_INFO_AT_END_OF_DXE` is enabled:

```ini
!if $(TARGET) != RELEASE
!ifdef CONFIG_SYSTEM_INFO_AT_END_OF_DXE
  Silicon/NVIDIA/Drivers/SystemInfoDxe/SystemInfoDxe.inf
!endif
!endif
```

**Note:** The driver is excluded from RELEASE builds to avoid any performance impact in production.

## Extending the Driver

To add a new info type (e.g., memory info):

1. **Create the info library** (e.g., `MemInfoLib`)
   ```c
   EFI_STATUS MemInfoPrintAll (VOID);
   ```

2. **Add KConfig option** in `Platform/NVIDIA/Kconfig`:
   ```kconfig
   config SYSTEM_INFO_MEMORY
     bool "Print memory configuration"
     default y
   ```

3. **Add PCD** in `Silicon/NVIDIA/NVIDIA.dec`:
   ```ini
   gNVIDIATokenSpaceGuid.PcdSystemInfoPrintMemory|FALSE|BOOLEAN|0x00000181
   ```

4. **Add PCD mapping** in `NVIDIA.common.dsc.inc`:
   ```ini
   !ifdef CONFIG_SYSTEM_INFO_MEMORY
     gNVIDIATokenSpaceGuid.PcdSystemInfoPrintMemory|TRUE
   !endif
   ```

5. **Update SystemInfoDxe** callback:
   ```c
   if (PcdGetBool (PcdSystemInfoPrintMemory)) {
     MemInfoPrintAll ();
   }
   ```

6. **Update INF** with new library and PCD dependencies

## Related Components

| Component | Description |
|-----------|-------------|
| `ClockInfoLib` | Library providing clock enumeration functions |
| `ClockUtil` | Shell application for interactive clock management |
| `BpmpScmi` | SCMI protocol implementation |

## License

SPDX-License-Identifier: BSD-2-Clause-Patent

Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
