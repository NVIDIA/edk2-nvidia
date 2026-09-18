# PreIsoInstaller — QSPI Capsule Update for Installer Boot Flow

## Overview

PreIsoInstaller adds firmware capsule update support to L4TLauncher for
installer boot media on NVIDIA Jetson platforms. When installer boot media
is detected, PreIsoInstaller compares the
capsule version against both A/B firmware slots and, if either slot needs an
update, stages a capsule file and triggers a warm reset for the firmware to
apply it.

## Boot Flow

```
L4TLauncher
  |
  +-- HandleInstallerBootMedia()
        |
        +-- IsInstallerIdFileValid()
        |     +-- Check EFI\INSTALLER_ID matches SHA256(EFI\version + "L4T")
        |     +-- Otherwise check EFI\ISO_ID with the same rule
        +-- Clear rootfs status register
        +-- RunPreIsoInstaller()
        |     +-- PreIsoLogInit (open/create EFI\PreIsoInstaller.log)
        |     +-- Validate BootChain and read firmware versions
        |     |      (SystemFwVersions variable or ESRT fallback)
        |     +-- Read capsule version from EFI\version
        |     +-- Compare capsule version against current and non-current slots
        |     +-- Boot-loop guard (max 5 staging attempts via PreIsoCapsuleStaged variable)
        |     +-- Read board info from CVM EEPROM
        |     +-- Ensure TegraPlatformSpec / TegraPlatformCompatSpec variables
        |     +-- Select capsule file based on board ID, SKU, FAB
        |     +-- Prompt user for confirmation (wait indefinitely; abort if declined)
        |     +-- Copy capsule to EFI\UpdateCapsule\, set OsIndications, warm reset
        |     +-- PreIsoLogClose
        |
        +-- ISO_ID media: LoadAndStartShim()
        |      -- load EFI\BOOT\shimaa64.efi (fatal if missing)
        +-- INSTALLER_ID media: return to normal L4TLauncher boot
```

The expected `EFI_NOT_READY` status from `RunPreIsoInstaller()` permits boot to
continue. Any unexpected error is handled as `EFI_ABORTED`, causing L4TLauncher
to halt the installer boot flow rather than continue with an incomplete
PreIsoInstaller operation.

## Installer Media Detection

Installer media is detected by `EFI\INSTALLER_ID` or `EFI\ISO_ID`. The
`INSTALLER_ID` file is checked first. If it is missing or invalid, the
`ISO_ID` file is checked. Both files are supported, and either file must
contain the 64-character
hex value of `SHA256(trimmed EFI\version content + "L4T")`.

Trailing CR, LF, and space characters are ignored in the version file. The ID
value is read until CR, LF, or space, and uppercase `A`-`F` are normalized to
lowercase before comparison.

Only media identified by `ISO_ID` loads and starts Shim. Media identified by
`INSTALLER_ID` returns to the normal L4TLauncher boot flow after
`RunPreIsoInstaller()` completes.

## User Confirmation Prompt

When a capsule update is needed (and this is the first staging attempt),
a prompt is displayed on the console:

```
  *** NVIDIA QSPI Firmware Update Required ***

  A newer firmware version has been detected.
  New FW version   : <branch>.<major>.<minor>
  Lower FW version : <branch>.<major>.<minor>

  WARNING: The installation cannot continue until
  this firmware update is accepted.

  Do you want to update the firmware?
  Press [Y] to accept and proceed.
  Any other key keeps waiting for confirmation.
  Waiting for input; no timeout is applied.

  The older firmware will be updated to the new version.
  Automatic reboots will occur. Do not power off
  the system until the update is complete.
```

The lower firmware version shown in the prompt is the lower value between
the current and non-current firmware slot versions.

Version format `0xAABBCCDD` is displayed as `BB.CC.DD` in decimal;
`0xAA` is always 0 (e.g., `0x00270000` -> `39.00.00`).

- **[Y]**: Proceeds with capsule update (stages capsule, sets OsIndications,
  warm reset). On success, `ResetSystem` does not return.
- **Any other key**: Prints a reminder and keeps waiting.
- **No timeout**: The prompt waits indefinitely until the user presses `Y`.

On subsequent staging attempts (StagedFlag > 0, i.e., after a reboot from a
previous capsule update for a remaining slot), the prompt is skipped and
the update proceeds automatically.

## Version Comparison

The capsule version is parsed from `EFI\version` as a UINT32 hex value. The
installed firmware versions come from the `SystemFwVersions` NVRAM variable
when present; if that variable cannot be read, the ESRT system firmware
version is used for both slots. The ESRT system firmware entry also provides
`LowestSupportedFwVersion` for the capsule update decision.

`BootChain` selects which firmware slot is current:

| BootChain | Current slot | Non-current slot |
|-----------|--------------|------------------|
| 0         | Slot A       | Slot B           |
| 1         | Slot B       | Slot A           |

Any other `BootChain` value is invalid and aborts the PreIsoInstaller flow.
An update is required only when the capsule version is greater than or
equal to `LowestSupportedFwVersion` and newer than either the current or
non-current slot.
The comparison has three early-exit cases:

1. If the current slot version is earlier than 35.5.0, the firmware is too old
   to support the installer-media capsule layout change. PreIsoInstaller prints
   an error message and returns `EFI_ABORTED`, causing L4TLauncher to halt
   instead of continuing installer boot.
2. If the capsule version is earlier than `LowestSupportedFwVersion`,
   PreIsoInstaller skips the capsule update and continues installer boot.
3. If the capsule version is not newer than either the current or non-current
   slot, PreIsoInstaller skips the capsule update and continues installer boot.

If no update is needed, `PreIsoCapsuleStaged` is deleted. ISO media then
continues through Shim, while `INSTALLER_ID` media returns to the normal
L4TLauncher boot flow.

## Platform Spec Variables

PreIsoInstaller ensures the following NVRAM variables exist. It creates
`TegraPlatformSpec` from Tegra-format EEPROM data and the root DTB
`compatible` property when `TegraPlatformSpec` is missing.
`TegraPlatformCompatSpec` is generated from the cached `TegraPlatformSpec`
fields and rewritten when it is missing, when `TegraPlatformSpec` was newly
created, or when the cached `TegraPlatformSpec` identifies Orin Nano SKU 5 and
the existing `TegraPlatformCompatSpec` does not already contain
`jetson-orin-nano-devkit-super`:

- **TegraPlatformSpec**: `<BoardId>-<FAB>-<SKU>-<Rev>.0-1-2-<BoardName>-`
- **TegraPlatformCompatSpec**: `<BoardId>-<CompatFAB>-<SKU>--1--<BoardName>-`

These variables are consumed by downstream boot components for platform
identification.

When PreIsoInstaller creates `TegraPlatformSpec` or derives
`TegraPlatformCompatSpec`, the base board name and compatible FAB are
resolved as follows:

| Board ID | SKU | BoardName | CompatFAB |
|----------|-----|-----------|-----------|
| 3701 | 4, 5 | jetson-agx-orin-devkit | 300 |
| 3701 | 8 | jetson-agx-orin-devkit-industrial | 300 |
| 3701 | 0 | jetson-agx-orin-devkit | 000 for T*, E*, or numeric FAB < 300; otherwise 300 |
| 3701 | other | jetson-agx-orin-devkit | 300 |
| 3767 | 5 | jetson-orin-nano-devkit-super | 000 |
| 3767 | other | jetson-orin-nano-devkit | 000 |
| 3834 | 0 | jetson-agx-thor-t4000 | 000 |
| 3834 | 8 | jetson-agx-thor-devkit | 401 for EB9+, TS5+, RC2+, or numeric FAB > 400; otherwise 000 |
| 3834 | other | jetson-agx-thor-devkit | 000 |
| other | any | unsupported | unsupported |

Unsupported board IDs, or unavailable root DTB `compatible` data while
resolving platform identity, stop the capsule update. PreIsoInstaller returns
an error and L4TLauncher blocks installer boot.

### DT compatible variant board names

Variants that cannot be distinguished from EEPROM SKU/FAB alone are detected
from the root DTB `compatible` property when PreIsoInstaller creates
`TegraPlatformSpec` and derives `TegraPlatformCompatSpec`.

The `DTB compatible match` column shows the raw token in the DTB compatible
property. The generated `TegraPlatformCompatSpec` stores the full BoardName
shown in the table, and capsule selection matches that generated board name.

| Board ID | DTB compatible match | BoardName                          | CompatFAB |
|----------|----------------------|------------------------------------|-----------|
| 3701     | `super`              | jetson-agx-orin-devkit-super       | EEPROM rule |
| 3767     | `nanoe8gb` + `super` | jetson-orin-nanoe8gb-devkit-super  | 000 |
| 3767     | `nanoe8gb`           | jetson-orin-nanoe8gb-devkit        | 000 |
| 3767     | `super`              | jetson-orin-nano-devkit-super      | 000 |

For Orin Nano, NanoE8GB has base and Super variants. Orin Nano SKU 5 is
always treated as `jetson-orin-nano-devkit-super` as it is devkit.

## Capsule File Selection

`EnsurePlatformSpecVariables()` reads `TegraPlatformCompatSpec`, regenerates
and rewrites it only when required, then stores its board ID, CompatFAB, SKU,
and BoardName fields in the cached compat-spec structure. `SelectCapsuleFile()`
uses those cached fields directly. It does not read CVM EEPROM or reread the
NVRAM variable for capsule selection. The expected format is:

```
<BoardId>-<CompatFAB>-<SKU>--1--<BoardName>-
```

Board ID, SKU, and CompatFAB drive the base capsule choice. The parsed
BoardName is used only for variant checks such as NanoE8GB and Super:

| Parsed Board ID | Parsed SKU | Parsed BoardName condition                     | Capsule File                     |
|-----------------|------------|------------------------------------------------|----------------------------------|
| 3701            | any        | contains `super`                               | TEGRA_BL_3701_agx_super.Cap      |
| 3701            | 4, 5       | otherwise                                      | TEGRA_BL_3701_agx.Cap            |
| 3701            | 8          | otherwise                                      | TEGRA_BL_3701_agx_ind.Cap        |
| 3701            | 0          | otherwise, and parsed CompatFAB == 300         | TEGRA_BL_3701_agx.Cap            |
| 3701            | 0          | otherwise, and parsed CompatFAB != 300         | TEGRA_BL_3701_000.Cap            |
| 3701            | other      | otherwise                                      | TEGRA_BL_3701_agx.Cap (default)  |
| 3767            | any        | contains `jetson-orin-nanoe8gb-devkit` and `super` | TEGRA_BL_3767_nanoe8gb_super.Cap |
| 3767            | any        | contains `jetson-orin-nanoe8gb-devkit` only    | TEGRA_BL_3767_nanoe8gb.Cap       |
| 3767            | any        | contains `super` only                          | TEGRA_BL_3767_super.Cap          |
| 3767            | any        | otherwise                                      | TEGRA_BL_3767.Cap                |
| 3834            | any        | `igx-thor-devkit` or `igx-thor-devkit-mini`    | TEGRA_BL_3834_igx.Cap            |
| 3834            | any        | otherwise                                      | TEGRA_BL_3834_agx.Cap            |
| other           | any        | any                                            | unsupported                       |

For an unsupported parsed board ID, `SelectCapsuleFile()` returns
`EFI_UNSUPPORTED` and L4TLauncher blocks installer boot.

BoardName matching is done against the parsed BoardName field, not the full
CompatSpec string. `jetson-orin-nanoe8gb-devkit` identifies NanoE8GB, and
`super` identifies Super board names. Since SKU 5 synthesizes
`jetson-orin-nano-devkit-super`, it selects `TEGRA_BL_3767_super.Cap`.
Capsule files are copied from `EFI\` to `EFI\UpdateCapsule\`; the destination
directory is created if needed.

## Boot-Loop Guard

A `PreIsoCapsuleStaged` NVRAM variable (UINT8) tracks how many times a
capsule has been staged. A non-existing variable is treated as zero. Normal A/B
slot updates require 2 staging cycles. If the counter reaches
`MAX_PREISO_CAPSULE_STAGED_TIMES` (5 by default) without the firmware version
being bumped (indicating the capsule is failing to apply), the update is
aborted with `EFI_ABORTED` and the `OsIndications` capsule delivery flag is
cleared. PreIsoInstaller attempts to delete the staged counter. A deletion failure
is logged, and the current installation attempt still aborts. If the counter
remains at the limit, subsequent attempts that require a firmware update also
abort until it is cleared. `L4TLauncher` prints `PreIsoInstaller blocked boot, halting`
and halts the system (`CpuDeadLoop`) on `EFI_ABORTED`.

If the variable cannot be read for any reason other than not existing, the
counter is considered out of control and the installer flow stops: no flow that
depends on it (including capsule staging) is allowed to proceed. The error is
reported as `EFI_ABORTED`, so `L4TLauncher` halts as described above. To
recover, clear the `PreIsoCapsuleStaged` variable.

Failed staging attempts (e.g., `PerformCapsuleUpdate` errors) still count
toward the limit — the counter is not decremented on failure. This ensures
a consistently-failing capsule (corrupt file, full filesystem) eventually
triggers the guard rather than retrying indefinitely. The counter is cleared
on the success path when the firmware version has been bumped.

## Logging

All diagnostic output is written to `EFI\PreIsoInstaller.log` on the ESP
(capped at 10 MB, truncated when exceeded). Key messages are also printed
to the UEFI console (`ConOut`) via `PreIsoLogPrint`; log-only messages
use `PreIsoLogWrite`.

The log file is opened by `PreIsoLogInit` at the start of
`RunPreIsoInstaller`. Detection-phase messages from
`IsInstallerIdFileValid` (called before `RunPreIsoInstaller`) go through
`PreIsoLogWrite`, which is a no-op until `PreIsoLogInit` opens the log file.
Detection-phase `PreIsoLogWrite` calls are silently dropped; direct
`Print()` and `ErrorPrint()` output still reaches the console. Log writes
are buffered; `PreIsoLogClose` flushes before closing the file handle.
When capsule update is staged, `PerformCapsuleUpdate` also flushes cached
log data before resetting the system.

## Files

| File | Description |
|------|-------------|
| `L4TPreIsoInstaller.h` | Public API, constants, board definitions |
| `L4TPreIsoInstaller.c` | Implementation |
| `L4TLauncher.c` | Integration point (calls `HandleInstallerBootMedia`) |
