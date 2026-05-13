# PSC Firmware MM Drivers

## Overview

`PscFwMmDxe` and `PscFwStandaloneMm` provide the DXE-to-Standalone-MM path for
PSC firmware services on T410. DXE publishes `NVIDIA_PSC_FW_PROTOCOL`; the
protocol methods marshal requests into an MM communication buffer and send
them through `EFI_MM_COMMUNICATION2_PROTOCOL`. Standalone MM receives those
messages, validates the request payload, and performs PSC mailbox or saved
carveout-blob operations.

## Functional Flow

1. `PscFwStandaloneMm` locates PSC mailbox protocol instances and maps them by
   socket ID.
2. It locates `mss-security-sys` device regions, reads the PSC carveout base
   and size from MSS registers, and copies the PSC initialization blob per
   socket.
3. It compares secondary-socket PSC firmware version information against the
   primary socket and records mismatch text for DXE.
4. It registers `PscFwMmHandler()` for `gNVIDIAPscFwProtocolGuid`.
5. `PscFwMmDxe` locates the MM communication protocol, allocates a runtime
   communication buffer, sends `INITIALIZE`, and installs
   `NVIDIA_PSC_FW_PROTOCOL`.

## MM Messages

| Function | Producer | Behavior |
|----------|----------|----------|
| `INITIALIZE` | DXE init | Returns cross-socket version mismatch state and log text. |
| `BOOT_COMPLETE` | DXE protocol | Sends boot-complete to each available PSC mailbox. |
| `GET_ACTIVE_FW_VERSION` | DXE protocol | Returns NV or OEM version info from the primary init blob. |
| `COPY_TO_CARVEOUT` | DXE protocol | Unsupported in Standalone MM; retained in the protocol ABI. |
| `UPDATE_FIRMWARE` | DXE protocol | Unsupported in Standalone MM; update is handled elsewhere. |
| `GET_MEASUREMENT_DATA` | DXE protocol | Returns measurement bytes saved in the selected socket init blob. |

## Version Mismatch Policy

Standalone MM compares each secondary socket against the primary socket for NV
and OEM version information. It checks comparison stamp, release date, version
string length, and version string contents. Any mismatch is logged with
`DEBUG_WARN`, appended to a bounded log buffer, and returned in the
`INITIALIZE` reply.

DXE prints the returned mismatch log. If
`PcdHaltOnCrossSocketFwVersionMismatch` is TRUE, DXE halts in `CpuDeadLoop()`
after reporting the mismatch; otherwise it continues and installs the PSC
firmware protocol.

## Error Handling

- DXE returns the MM communication status if `INITIALIZE` fails and frees the
  runtime communication buffer on failure.
- Standalone MM rejects malformed messages with an error in
  `PSC_FW_COMM_HEADER.ReturnStatus`.
- Missing mailbox protocols, invalid socket IDs, invalid MSS regions, invalid
  carveout size, and corrupted carveout blobs fail initialization before the MM
  handler is registered.
- Initialization failure clears saved mailbox protocol pointers, carveout
  addresses, carveout blobs, and version mismatch state.

## Health Reporting

This driver does not install UEFI Driver Health Protocol. Its health signal is
reported through initialization status and the version-mismatch log returned to
DXE. A firmware mismatch can be configured as fatal through
`PcdHaltOnCrossSocketFwVersionMismatch`.

## Testing

Host-based tests cover DXE protocol marshalling, MM handler validation,
measurement and active-version reads, initialization failure cleanup, version
mismatch log propagation, and the DXE policy that continues when the halt PCD
is disabled.

## Related Files

- `PscFwMmDxe.c`
- `PscFwMmComm.c`
- `PscFwStandaloneMm.c`
- `PscFwMmCommMsgs.h`
- `UnitTest/PscFwMmDxeUnitTests.c`
- `UnitTest/PscFwStandaloneMmUnitTests.c`

## Copyright

SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

SPDX-License-Identifier: BSD-2-Clause-Patent
