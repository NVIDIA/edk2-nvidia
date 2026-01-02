<!-- SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved. -->
<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->

# HiiConfigHelperLib - Shared HII Configuration Helpers

## 1. Overview

Common helpers for HII-based configuration drivers, so that the parts of
`EFI_HII_CONFIG_ACCESS_PROTOCOL` handling that every driver gets identically
wrong in slightly different ways are written once.

### 1.1 Key Features

- `ExtractConfig` / `RouteConfig` wrappers for single-varstore drivers
- Low-level `BlockToConfig` / `ConfigToBlock` wrappers for multi-varstore drivers
- Varstore matching (`HiiConfigIsOurVarStore`)
- A single teardown path for drivers that fail to start

## 2. Public API

### 2.1 HiiConfigExtractConfig / HiiConfigRouteConfig

High-level helpers for drivers with one varstore. They take a
`HII_CONFIG_CONTEXT` naming the formset GUID, varstore name, driver handle and
the backing config buffer, and handle request validation and conversion.

`HiiConfigRouteConfig` returns `EFI_NOT_FOUND` when the configuration string
belongs to a different varstore. That is a normal outcome during browser
routing, not a failure: the browser offers a routed string to every driver and
expects all but one to decline it. Callers must not treat it as an error, and
in particular must not `ASSERT` on it.

### 2.2 HiiConfigBlockToConfig / HiiConfigConfigToBlock

Lower-level wrappers for drivers that own several varstores and therefore have
to dispatch on the varstore themselves.

Both functions honour the `*Progress` contract even on their early-exit paths.
If `gHiiConfigRouting` is NULL (the routing protocol was not located at boot,
which can happen when ASSERTs are compiled out), `HiiConfigBlockToConfig` sets
`*Progress = Request` and `*Results = NULL` before returning `EFI_NOT_READY`;
`HiiConfigConfigToBlock` sets `*Progress = Configuration` before returning
`EFI_NOT_READY`. Callers may legitimately read `*Progress` on any return path,
and UEFI 2.10 §33.4.3 requires it to designate a position in the caller's
string (or be NULL when there is no such string).

**Library type note:** `MODULE_TYPE = DXE_DRIVER` rather than `BASE`. The
standard `UefiBootServicesTableLib` implementation only declares `DXE_DRIVER`,
`UEFI_DRIVER`, and `UEFI_APPLICATION` as supported consumer types. A `BASE`
module would link a NULL-gBS stub and fault on the first `gBS->` call inside
this library. The host-based test INF supplies its own `UefiBootServicesTableLib`
override (which provides a real stub), so the test build is not affected by this
constraint.

### 2.3 HiiConfigCleanupHiiInstall

Centralizes the failure path a configuration driver takes once it has installed
its device path / ConfigAccess protocols or added its HII packages.

```
HiiConfigCleanupHiiInstall (
  IN OUT EFI_HII_HANDLE                  *HiiHandle,
  IN OUT EFI_HANDLE                      *DriverHandle,
  IN     VOID                            *DevicePath,
  IN     EFI_HII_CONFIG_ACCESS_PROTOCOL  *ConfigAccess
  );
```

**Ordering is the reason this exists.** The protocols are uninstalled first and
`HiiRemovePackages()` runs only once that has succeeded. The browser reaches a
driver through ConfigAccess, so doing it the other way round — dropping the
packages first — leaves a window where a reachable ConfigAccess has no backing
packages, and the caller cannot recover because the HII handle is already gone.

Each handle is cleared only after the teardown step it names has actually run:

| Situation | Result |
| --- | --- |
| Uninstall succeeds | `*DriverHandle` set to NULL, packages removed, `*HiiHandle` set to NULL |
| Uninstall fails | Neither step runs; **both** handles left intact so the caller can see the driver is still published, and the failure is logged at `DEBUG_ERROR` |
| Neither `DevicePath` nor `ConfigAccess` supplied | Nothing to uninstall; `*DriverHandle` left untouched |
| `HiiHandle` NULL or `*HiiHandle` NULL | Package removal skipped |
| Protocols named but `DriverHandle` NULL or `*DriverHandle` NULL | **Both** steps refused and logged. The uninstall is impossible, and removing the packages regardless would leave a reachable ConfigAccess with nothing behind it — the state this function exists to prevent |

The function returns `VOID`. It is called from paths that are already failing
and that have their own error status to return; the caller's recovery signal is
whether the handles were cleared, not a second status code.

## 3. Adoption

The teardown helper is intended for the T410 configuration drivers, which each
hand-roll this sequence today. Adoption is per-driver and lands with each
driver's own change rather than here, so this file deliberately does not list
consumers — a list would go stale the moment one more driver converts. To see
who actually calls it:

```bash
grep -rl HiiConfigCleanupHiiInstall Silicon/NVIDIA/Drivers --include=*.c
```

A driver that converts must also make sure its host-based test can still link:
suites that include the driver `.c` directly do not link this library, and need
a local stub of `HiiConfigCleanupHiiInstall`.

**A local stub must mirror the real ordering** — uninstall first, and leave both
handles intact if that fails. A stub that removes packages first will keep
passing even if this library's guarantee is broken, which defeats the point of
having the guarantee in one place.

Note also that the helper clears `*DriverHandle` once the uninstall succeeds. A
driver's existing tests may assert that the recorded uninstall handle still
equals the driver handle afterwards; that assertion holds only for the
hand-rolled form and has to be updated when the driver converts.

## 4. Testing

`UnitTest/HiiConfigHelperLibUnitTests.c`, registered in
`Platform/NVIDIA/HostBasedTests/HostBasedTests.dsc`, covers the teardown
helper: all three uninstall branches, the refusal cases, that a failed
uninstall leaves the HII packages in place and both handles non-NULL, and the
ordering guarantee pinned as an actual sequence (each step stamps a monotonic
counter, so swapping the two steps fails the test rather than going unnoticed).
For teardown, this suite is the check that matters; the per-driver stubs are
link-fodder, not verification.

What it does **not** cover, so that the gap is not mistaken for coverage:
`HiiConfigBlockToConfig` and `HiiConfigConfigToBlock` have no tests, and the
success paths of `HiiConfigExtractConfig` / `HiiConfigRouteConfig` are
unreachable in this host binary because `gHiiConfigRouting` is never
populated. Their parameter-validation and varstore-decline paths are
exercised, including that RouteConfig reports a NULL Progress for a NULL
Configuration and that ExtractConfig anchors Progress at the caller's Request
before rejecting anything else; the conversion paths themselves are not. Testing the rest requires an `EFI_HII_CONFIG_ROUTING_PROTOCOL` stub
that this suite does not yet provide.
