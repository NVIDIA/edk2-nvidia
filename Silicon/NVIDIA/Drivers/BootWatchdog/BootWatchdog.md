# BootWatchdog DXE Driver

## Overview

`BootWatchdog` arms the UEFI boot watchdog early in DXE and clears the
watchdog at ReadyToBoot. The watchdog gives firmware a bounded recovery path
if boot stalls before the OS loader takes over.

The default timeout is configured by `PcdBootWatchdogTime` in minutes. Platform
device tree data can override the timeout and the debug print mask used to
decide whether the watchdog should remain armed.

## Device Tree Overrides

The driver reads optional `UINT32` properties from `/firmware/uefi`:

- `override-boot-watchdog-seconds` sets the watchdog timeout in seconds,
  replacing the default derived from `PcdBootWatchdogTime`, which is in minutes.
- `override-boot-watchdog-print-level-mask` replaces the default
  `PcdDebugPrintErrorLevel` mask with the active debug levels that may keep the
  watchdog armed.

If either property is missing or malformed, the driver keeps the corresponding
PCD-derived default.

## Debug Print Policy

The watchdog is disabled when the active debug print level is outside the
configured print-level mask. This prevents long debug boots from tripping a
watchdog timeout that was sized for normal logging.

The configured print-level mask is authoritative. There is one effective mask:
it defaults to `PcdDebugPrintErrorLevel`, and a valid
`override-boot-watchdog-print-level-mask` replaces that default rather than
merging with it. Active `DEBUG_INFO` or `DEBUG_VERBOSE` disables the watchdog
only when those bits are not present in the effective mask.

## Boot Flow

```
InitializeWatchdog()
    |
    +-- Create ReadyToBoot callback
    |
    +-- Call WatchDogTimerReady()

WatchDogTimerReady()
    |
    +-- Load platform DTB
    |
    +-- Read optional watchdog timeout and print-mask overrides
    |
    +-- Resolve active debug print level
    |
    +-- Disable watchdog for debug levels outside the mask
    |
    +-- Program EFI_WATCHDOG_TIMER_ARCH_PROTOCOL
    |
    +-- Keep the notify event open if the watchdog timer is not ready
    |
    +-- Close the notify event after success or a non-transient failure

ReadyToBoot()
    |
    +-- Clear watchdog timer
    +-- Clear watchdog status register
```

## Protocols

| Protocol | Direction | Purpose |
|----------|-----------|---------|
| `gEfiWatchdogTimerArchProtocolGuid` | Consumes | Programs and clears the boot watchdog timer. |

## Failure Handling

If the watchdog timer arch protocol is not available when the notify event is
first signaled, the driver leaves the protocol notify event registered so the
callback can run again when the protocol is installed.

If watchdog programming fails after the service is available, the driver logs
the returned status and closes the protocol notify event. That failure path is
not retried from the same event registration.

## Testing

`BootWatchdogUnitTestsHost` covers event registration, default timeout use,
device tree overrides, disabling for active debug levels outside the mask,
allowing active debug levels inside PCD and DT masks, watchdog programming
retry and failure cleanup, and ReadyToBoot watchdog cleanup.

## Related Files

- `Silicon/NVIDIA/Drivers/BootWatchdog/BootWatchdog.c`
- `Silicon/NVIDIA/Drivers/BootWatchdog/BootWatchdog.inf`
- `Silicon/NVIDIA/Drivers/BootWatchdog/UnitTest/BootWatchdogUnitTests.c`
- `Silicon/NVIDIA/Drivers/BootWatchdog/UnitTest/BootWatchdogUnitTestsHost.inf`

## Copyright

SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

SPDX-License-Identifier: BSD-2-Clause-Patent
