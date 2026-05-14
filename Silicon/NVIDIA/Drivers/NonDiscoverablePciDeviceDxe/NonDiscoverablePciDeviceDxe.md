# NonDiscoverablePciDeviceDxe Design Document

## Overview

`NonDiscoverablePciDeviceDxe` adapts selected non-discoverable MMIO devices into
minimal `EFI_PCI_IO_PROTOCOL` instances. This allows PCI-oriented consumers to
access devices described by non-discoverable device resources even though the
devices do not appear in PCI configuration space.

## Functional Requirements

| ID | Requirement |
|----|-------------|
| FR-01 | The driver shall bind only to supported non-discoverable device type GUIDs. |
| FR-02 | The driver shall reject non-MMIO resource descriptors. |
| FR-03 | The driver shall create a minimal emulated PCI configuration header for each bound device. |
| FR-04 | The driver shall expose MMIO resources as virtual PCI BARs. |
| FR-05 | The driver shall support PCI I/O memory read and write operations for BAR-backed MMIO ranges. |
| FR-06 | The driver shall support PCI I/O mapping and unmapping for DMA-style consumers. |
| FR-07 | The driver shall assign a unique location value to each managed instance. |
| FR-08 | The driver shall publish Driver Binding, Component Name, Component Name 2, and Driver Health. |

## Supported Devices

The driver currently supports NVIDIA T234 and T264 display
non-discoverable device GUIDs. A controller is supported only when all resource
descriptors are ACPI memory descriptors.

## Start Flow

`NonDiscoverablePciDeviceStart()` allocates a
`NON_DISCOVERABLE_PCI_DEVICE`, opens `gEdkiiNonDiscoverableDeviceProtocolGuid`
by driver, initializes the PCI I/O protocol, installs
`gEfiPciIoProtocolGuid` on the same handle, assigns a unique ID, and reports
healthy state.

`InitializePciIoProtocol()` fills the emulated PCI configuration space, assigns
BAR offsets and counts from MMIO resource descriptors, initializes supported PCI
I/O service pointers, and prepares the uncached allocation list.

## PCI I/O Behavior

Memory access services validate width, BAR index, offset, alignment, and range
against the backing MMIO resource descriptor. FIFO and fill widths are handled
through stride-aware memory copy helpers. Unsupported polling and I/O-space
operations return unsupported because these devices are MMIO-only.

Configuration-space reads return values from the emulated `PCI_TYPE00`
structure. Attribute operations track whether the device is enabled and expose
the supported PCI device and dual-address-cycle attributes.

## Stop Flow

`NonDiscoverablePciDeviceStop()` opens the installed PCI I/O protocol, derives
private data, uninstalls the PCI I/O protocol, closes the consumed
non-discoverable device protocol, frees private data, and reports healthy state.

If the controller is not managed by this driver, the open failure is returned
without changing health.

## Protocols

| Protocol | Purpose |
|----------|---------|
| `gEdkiiNonDiscoverableDeviceProtocolGuid` | Consumed resource description. |
| `EFI_PCI_IO_PROTOCOL` | Produced PCI-like I/O abstraction. |
| `EFI_CPU_ARCH_PROTOCOL` | Used by PCI I/O support routines. |
| `EFI_DRIVER_HEALTH_PROTOCOL` | Reports start and stop health. |

## Health Reporting

| Status | Trigger |
|--------|---------|
| `Healthy` | PCI I/O protocol installation succeeds or stop cleanup completes. |
| `Failed` | Unique ID exhaustion, allocation failure, open failure after support, PCI I/O initialization failure, protocol installation failure, or uninstall failure occurs. |

Unsupported devices and stop requests for handles not managed by this driver
are normal Driver Binding outcomes and are not treated as health failures.

## Testing

Host-based unit coverage is provided by
`UnitTest/NonDiscoverablePciDeviceDxeUnitTests.c`. The tests exercise the
driver requirements that can regress without target hardware:

- Driver Binding `Supported()` accepts NVIDIA display GUIDs only when all
  resources are MMIO descriptors.
- Driver Binding `Start()` consumes GOP DCB data from
  `EFI_PLATFORM_TO_DRIVER_CONFIGURATION_PROTOCOL`, initializes PCI
  configuration-space IDs from the copied DCB image, exposes MMIO through
  `EFI_PCI_IO_PROTOCOL`, assigns the first instance location, and reports
  healthy state after installing PCI I/O.
- Missing DCB data and allocation failure paths report failed driver health and
  avoid publishing PCI I/O.
- Driver Binding `Stop()` preserves health for unmanaged handles, reports
  uninstall failures as failed health, and reports healthy state after cleanup.

Target validation is still required for GOP display access because the host test
uses synthetic DCB contents and synthetic MMIO backing storage.

## Related Files

- `Silicon/NVIDIA/Drivers/NonDiscoverablePciDeviceDxe/NonDiscoverablePciDeviceDxe.c`
- `Silicon/NVIDIA/Drivers/NonDiscoverablePciDeviceDxe/NonDiscoverablePciDeviceIo.c`
- `Silicon/NVIDIA/Drivers/NonDiscoverablePciDeviceDxe/NonDiscoverablePciDeviceIo.h`
- `Silicon/NVIDIA/Drivers/NonDiscoverablePciDeviceDxe/NonDiscoverablePciDeviceDxe.inf`

## Copyright

SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

SPDX-License-Identifier: BSD-2-Clause-Patent
