# SmmuLib

## Overview

`SmmuLib` provides helper logic for the legacy `SmmuDriverDxe` path. It derives
the SMMUv3 source ID for a PCI handle from the matching root bridge protocol and
selects translate or bypass mode for silicon platforms.

The current t410 common platform path uses `SmmuConfigPlatformLib` with
`ArmPkg/Drivers/SmmuDxe`, but `SmmuLib` still consumes the same device-tree
policy for platforms or configurations that bind `SmmuDriverDxe`.

## Vendor Bypass Policy

The optional `/firmware/uefi` `skip-smmu-vid` property identifies one or more
PCI vendors that cannot reliably operate with SMMU translation enabled. Each
32-bit DTB cell contains one PCI vendor ID.

`SmmuLib` parses the full cell array during construction and caches the valid
16-bit PCI vendor IDs. Missing, empty, malformed, zero, or out-of-range values
fail closed by leaving the bypass vendor list empty.

When a PCI handle is queried on silicon, the library walks the PCI device path
from the root toward the leaf device. If a configured vendor appears anywhere in
that PCI path, either on the leaf device or an ancestor bridge/controller, the
library returns bypass mode for the queried leaf device. Otherwise, it returns
translate mode.

The bypass decision is cached per handle after the first PCI path walk. If the
fixed-size cache is full, the library returns the computed bypass decision
without caching it and logs a warning once.

## Stream ID Selection

PCIe stream IDs are derived from the root bridge stream ID base plus the
requester ID encoded from BDF:

```
SID = StreamIdBase + ((Bus << 8) | (Device << 3) | Function)
```

`SmmuLib` matches the root bridge by segment number before deriving the stream
ID from that bridge's `StreamIdBase`.

## Related Files

- `Silicon/NVIDIA/Library/SmmuLib/SmmuLib.c`
- `Silicon/NVIDIA/Library/SmmuLib/SmmuLib.inf`
- `Silicon/NVIDIA/Drivers/SmmuDriverDxe/SmmuDriverDxe.inf`
- `Silicon/NVIDIA/Library/SmmuConfigPlatformLib/SmmuConfigPlatformLib.md`

## Copyright

SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

SPDX-License-Identifier: BSD-2-Clause-Patent
