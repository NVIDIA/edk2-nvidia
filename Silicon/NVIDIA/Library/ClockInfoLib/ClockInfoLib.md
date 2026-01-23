<!-- SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved. -->
<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->

# ClockInfoLib - Clock Information Library

## Overview

ClockInfoLib is a UEFI library that provides functions to enumerate and display clock information using the SCMI Clock2 Protocol. It is designed to be consumed by both shell applications and DXE drivers for querying and displaying system clock configurations.

The library supports multi-socket systems by using the BPMP IPC Protocol to discover BPMP phandles for each socket and properly route clock queries to the correct socket's BPMP.

## Purpose

This library extracts common clock enumeration and display logic into a reusable component that can be used by:

1. **SystemInfoDxe** - To print clock frequencies at EndOfDxe event
2. **ClockUtil** - Shell application for interactive clock management
3. **Other drivers/applications** - Any component needing clock information

## API Reference

### ClockInfoPrintAll

```c
EFI_STATUS
EFIAPI
ClockInfoPrintAll (
  VOID
  );
```

Enumerates all clocks using `SCMI_CLOCK2_PROTOCOL` and prints their information via the `DEBUG()` macro.

**Output Format:**
```
ClockInfo: --- Clock Frequencies (2 sockets) ---
ClockInfo: [S0:C  0] clk_m                    : 19 MHz
ClockInfo: [S0:C  1] pll_e                    : 100 MHz         Parent: clk_m
ClockInfo: [S0:C  2] nafll_cluster0           : 2300 MHz        Parent: pll_e
...
ClockInfo: [S1:C  0] clk_m                    : 19 MHz
ClockInfo: [S1:C  1] pll_e                    : 100 MHz         Parent: clk_m
...
ClockInfo: --- End Clock Frequencies (N clocks) ---
```

Output format:
- Only **enabled clocks** are printed (disabled clocks are skipped)
- `[S<socket>:C<id>]` shows socket number and clock ID for easy identification
- Clock name is left-aligned with fixed width for consistent formatting
- Frequency and parent clock name (if available) follow

### Clock ID Encoding Macros

The library provides macros for encoding/decoding clock IDs for multi-socket systems:

```c
// Encode a ClockId from BPMP phandle and local clock ID
NVIDIA_CLOCK_ID_ENCODE(BpmpPhandle, LocalClockId)

// Extract local clock ID from encoded ClockId
NVIDIA_CLOCK_ID_DECODE(EncodedClockId)

// Extract BPMP phandle from encoded ClockId
NVIDIA_CLOCK_PHANDLE_DECODE(EncodedClockId)

// Mask for local clock ID (lower 16 bits)
NVIDIA_CLOCK_ID_MASK
```

**Usage Example:**
```c
UINT32 BpmpPhandle = 0x1234;
UINT32 LocalClockId = 5;
UINT32 EncodedId = NVIDIA_CLOCK_ID_ENCODE(BpmpPhandle, LocalClockId);
// EncodedId = 0x12340005

// To decode:
UINT32 ClockId = NVIDIA_CLOCK_ID_DECODE(EncodedId);   // = 5
UINT32 Phandle = NVIDIA_CLOCK_PHANDLE_DECODE(EncodedId); // = 0x1234
```

**Return Values:**
| Status | Description |
|--------|-------------|
| `EFI_SUCCESS` | Clocks printed successfully |
| `EFI_NOT_FOUND` | SCMI Clock2 Protocol not available |

### ClockInfoFormatRate

```c
EFI_STATUS
EFIAPI
ClockInfoFormatRate (
  IN  UINT64  RateHz,
  OUT CHAR8   *Buffer,
  IN  UINTN   BufferSize
  );
```

Formats a clock rate in Hz into a human-readable string.

**Parameters:**
| Parameter | Direction | Description |
|-----------|-----------|-------------|
| `RateHz` | IN | Clock rate in Hz |
| `Buffer` | OUT | Output buffer for formatted string |
| `BufferSize` | IN | Size of output buffer in bytes |

**Output Examples:**
- `19200000` Hz → `"19 MHz"`
- `19200500` Hz → `"19.200 MHz"`
- `100000` Hz → `"100 KHz"`
- `500` Hz → `"500 Hz"`

**Return Values:**
| Status | Description |
|--------|-------------|
| `EFI_SUCCESS` | Rate formatted successfully |
| `EFI_BUFFER_TOO_SMALL` | Buffer too small (need at least 32 bytes) |
| `EFI_INVALID_PARAMETER` | Invalid parameter provided |

## Dependencies

### Protocols Consumed

| Protocol | GUID | Description |
|----------|------|-------------|
| SCMI Clock2 Protocol | `gArmScmiClock2ProtocolGuid` | ARM SCMI clock management |
| BPMP IPC Protocol | `gNVIDIABpmpIpcProtocolGuid` | BPMP communication for multi-socket phandle discovery |
| Clock Parents Protocol | `gNVIDIAClockParentsProtocolGuid` | NVIDIA clock parent information (optional) |

### Library Classes

- `BaseLib`
- `BaseMemoryLib`
- `DebugLib`
- `MemoryAllocationLib`
- `PrintLib`
- `UefiBootServicesTableLib`

## Usage Example

### In a DXE Driver

```c
#include <Library/ClockInfoLib.h>

EFI_STATUS
MyDriverFunction (
  VOID
  )
{
  // Print all clocks to debug output
  ClockInfoPrintAll ();

  return EFI_SUCCESS;
}
```

### In DSC File

```ini
[LibraryClasses.common]
  ClockInfoLib|Silicon/NVIDIA/Library/ClockInfoLib/ClockInfoLib.inf
```

## Build Information

### Module INF

```
Silicon/NVIDIA/Library/ClockInfoLib/ClockInfoLib.inf
```

### Supported Module Types

- `DXE_DRIVER`
- `UEFI_APPLICATION`
- `UEFI_DRIVER`

## Related Components

| Component | Description |
|-----------|-------------|
| `SystemInfoDxe` | DXE driver that uses this library to print clock info at EndOfDxe |
| `ClockUtil` | Shell application for interactive clock management |
| `BpmpScmi` | SCMI protocol implementation that provides clock data |

## License

SPDX-License-Identifier: BSD-2-Clause-Patent

Copyright (c) 2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
