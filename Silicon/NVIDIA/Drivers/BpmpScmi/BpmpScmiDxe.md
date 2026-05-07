# BpmpScmiDxe Driver

## Overview

`BpmpScmiDxe` exposes ARM SCMI clock services backed by the NVIDIA BPMP IPC
protocol. The driver installs SCMI clock protocol instances on its image
handle so DXE consumers can query clock inventory, read and set rates, enable
and disable clocks, and manage parent clock relationships through standard
SCMI interfaces.

## Architecture

```
BpmpScmiDxe
    |
    +-- Locates NVIDIA_BPMP_IPC_PROTOCOL
    |
    +-- Installs SCMI_CLOCK_PROTOCOL
    |
    +-- Installs SCMI_CLOCK2_PROTOCOL
    |
    +-- Installs NVIDIA_CLOCK_PARENTS_PROTOCOL
    |
    +-- Installs Component Name and Driver Health protocols
```

Clock protocol requests are translated into BPMP `MRQ_CLK` commands. Clock IDs
may encode a BPMP phandle in their upper bits, allowing the same SCMI protocol
instance to route requests to the correct BPMP instance on multi-socket
platforms.

## Protocols

| Protocol | Direction | Purpose |
|----------|-----------|---------|
| `gNVIDIABpmpIpcProtocolGuid` | Consumes | BPMP transport for `MRQ_CLK` commands |
| `gArmScmiClockProtocolGuid` | Produces | SCMI clock v1 operations |
| `gArmScmiClock2ProtocolGuid` | Produces | SCMI clock v2 operations including enable |
| `gNVIDIAClockParentsProtocolGuid` | Produces | NVIDIA parent clock helper operations |
| `gEfiComponentNameProtocolGuid` | Produces | User-readable driver name |
| `gEfiComponentName2ProtocolGuid` | Produces | ISO 639-2 successor component name protocol |
| `gEfiDriverHealthProtocolGuid` | Produces | Driver Health reporting |

## Data Flow

```
DXE Entry
    |
    +-- ScmiClockProtocolInit()
          |
          +-- Locate NVIDIA_BPMP_IPC_PROTOCOL
          |
          +-- Populate SCMI clock protocol function tables
          |
          +-- Install SCMI clock and parent protocols
    |
    +-- Install Component Name and Driver Health protocols

SCMI Consumer Request
    |
    +-- Validate parameters and clock ID
    |
    +-- Select BPMP phandle from clock ID when present
    |
    +-- Send MRQ_CLK command through NVIDIA_BPMP_IPC_PROTOCOL
    |
    +-- Map BPMP_EINVAL to EFI_NOT_FOUND for clocks hidden from MRQ_CLK
```

## Driver Health

The driver publishes Driver Health after the SCMI protocols are installed.
Health reflects the most recent BPMP transport or resource result observed by
the clock paths:

| Path | Health Result |
|------|---------------|
| SCMI protocol initialization succeeds | Healthy |
| BPMP `MRQ_CLK` command succeeds | Healthy |
| BPMP transport or unexpected protocol error occurs | Failed |
| BPMP phandle discovery fails or returns no phandles | Failed |
| Required allocation for BPMP phandle or parent data fails | Failed |
| BPMP reports `BPMP_EINVAL` for a clock hidden from MRQ_CLK | Unchanged |
| BPMP returns `EFI_UNSUPPORTED` for optional rate or enable changes | Unchanged |

Expected discovery results, such as an unavailable clock ID mapped to
`EFI_NOT_FOUND`, do not mark the driver failed. A later successful BPMP command
returns the health state to healthy.

## Build Configuration

`BpmpScmiDxe` is included by the common NVIDIA DSC when BPMP IPC support is
available. T41x datacenter builds consume it through the platform defconfig and
use the BPMP-backed clock protocols for platform clock management.

SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

SPDX-License-Identifier: BSD-2-Clause-Patent
