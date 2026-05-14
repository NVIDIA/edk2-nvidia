# EepromDxe Design Document

## Overview

`EepromDxe` publishes NVIDIA board EEPROM protocols from platform-provided
EEPROM data and, when bound to individual controllers, from I2C EEPROM devices.
On silicon it consumes CVM and CVB EEPROM payloads from the platform resource
HOB, validates and converts them to `TEGRA_EEPROM_BOARD_INFO`, and installs
protocols for other firmware modules. On non-silicon platforms it can generate
fallback CVM data using RNG so network identity consumers still have a MAC
address source.

## Functional Requirements

| ID | Requirement |
|----|-------------|
| FR-01 | The driver shall validate EEPROM version, size, and CRC for supported chip IDs. |
| FR-02 | The driver shall populate board ID, product ID, serial number, MAC address, and MAC count from valid EEPROM data. |
| FR-03 | The driver shall prefer customer Ethernet MAC data when customer signatures are valid. |
| FR-04 | The driver shall install CVM EEPROM protocol data from the platform resource HOB when valid. |
| FR-05 | The driver shall install dummy CVM data when CVM EEPROM data is missing or invalid. |
| FR-06 | The driver shall install CVB EEPROM protocol data when valid CVB data is present. |
| FR-07 | The driver shall support binding to I2C EEPROM controllers on silicon. |
| FR-08 | The driver shall support RNG-backed CVM EEPROM data on non-silicon platforms. |
| FR-09 | The driver shall publish Driver Binding, Component Name, Component Name 2, and Driver Health. |

## EEPROM Data Handling

`ValidateEepromData()` supports T234 and T264 EEPROM layouts. It checks the
expected EEPROM version unless the caller explicitly ignores it, validates the
reported size, and validates the Maxim CRC8 unless the caller allows a CRC
skip. Camera EEPROMs are allowed to skip CRC validation in the controller
binding path.

`PopulateEepromData()` converts raw EEPROM layout into
`TEGRA_EEPROM_BOARD_INFO`. The board ID is derived from the part number.
Product ID and serial number are copied from EEPROM fields. MAC address and MAC
count come from the customer Ethernet block when customer signatures are valid;
otherwise the default Ethernet fields are used.

## Initialization Flow

`InitializeEepromDxe()` reads `gNVIDIAPlatformResourceDataGuid`. On silicon, it
validates CVM EEPROM data from the HOB. Valid CVM data is populated and
installed with `gNVIDIACvmEepromProtocolGuid`. Missing or invalid CVM data
causes dummy board ID, product ID, and serial number values to be installed so
downstream consumers have a protocol to query.

CVB EEPROM data is optional. When valid CVB data exists, the driver installs
`gNVIDIACvbEepromProtocolGuid`. Missing CVB data is tolerated, while present but
invalid CVB data is treated as a configuration problem.

After protocol installation, the driver installs the standard driver model
protocols and publishes the accumulated health status.

## Driver Binding Flow

On silicon, `EepromDxeDriverBindingSupported()` binds to controllers whose
`EFI_I2C_IO_PROTOCOL` device GUID is `gNVIDIAEeprom`. Start reads 256 bytes from
I2C offset zero, validates and populates the data, and installs
`gNVIDIAEepromProtocolGuid` or `gNVIDIACvmEepromProtocolGuid`.

On non-silicon platforms, the binding path opens `EFI_RNG_PROTOCOL`, generates a
MAC address, and installs CVM EEPROM data.

Stop removes the installed EEPROM protocol, closes the consumed controller
protocol, and frees the allocated board information.

## Protocols

| Protocol | Purpose |
|----------|---------|
| `gNVIDIACvmEepromProtocolGuid` | CVM board information. |
| `gNVIDIACvbEepromProtocolGuid` | CVB board information. |
| `gNVIDIAEepromProtocolGuid` | I2C EEPROM board information. |
| `EFI_I2C_IO_PROTOCOL` | Controller access for silicon binding path. |
| `EFI_RNG_PROTOCOL` | Non-silicon fallback MAC generation. |
| `EFI_DRIVER_HEALTH_PROTOCOL` | Reports EEPROM data validity and fallback state. |

## Health Reporting

| Status | Trigger |
|--------|---------|
| `Healthy` | Valid CVM data is installed, and any absent CVB data is simply optional. |
| `ConfigurationRequired` | Silicon CVM data is missing or invalid and dummy CVM data is installed, or present CVB data fails validation. |

Hard failures during allocation, data population, or protocol installation
return an error before Driver Health can be updated because driver model
protocols are installed at the end of initialization.

## Testing

Host-based unit coverage is provided by `UnitTest/EepromDxeUnitTests.c`.
The tests cover the data handling paths that can be validated without target
I2C hardware:

- valid T234/T264 EEPROM version, size, and CRC validation
- invalid version rejection and explicit version-check bypass
- invalid size rejection
- CRC mismatch rejection and explicit CRC-check bypass
- unsupported chip ID rejection
- board-info population from default Ethernet MAC fields
- customer Ethernet MAC preference when customer signatures are valid

Platform builds and boot-time protocol consumers continue to validate I2C/RNG
binding, protocol installation, and Driver Health reporting after
initialization succeeds.

## Related Files

- `Silicon/NVIDIA/Drivers/EepromDxe/Eeprom.c`
- `Silicon/NVIDIA/Drivers/EepromDxe/Eeprom.inf`
- `Silicon/NVIDIA/Include/Protocol/Eeprom.h`
- `Silicon/NVIDIA/Include/Library/PlatformResourceLib.h`

## Copyright

SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

SPDX-License-Identifier: BSD-2-Clause-Patent
