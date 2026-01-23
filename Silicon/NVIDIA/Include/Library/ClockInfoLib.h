/** @file
  Clock Information Library

  This library provides functions to enumerate and display clock information
  using the SCMI Clock2 Protocol. It can be used by shell applications and
  DXE drivers to print clock frequencies.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef CLOCK_INFO_LIB_H_
#define CLOCK_INFO_LIB_H_

#include <Uefi.h>
#include <Protocol/ArmScmiClock2Protocol.h>

//
// Clock ID encoding macros for multi-socket systems.
// The SCMI Clock Protocol uses a 32-bit ClockId where:
//   - Upper 16 bits: BPMP phandle (identifies the socket)
//   - Lower 16 bits: Local clock ID
//

/// Mask for extracting local clock ID from encoded ClockId
#define NVIDIA_CLOCK_ID_MASK  ((UINT32)0x0000FFFF)

/// Encode a ClockId from BPMP phandle and local clock ID
#define NVIDIA_CLOCK_ID_ENCODE(BpmpPhandle, LocalClockId) \
  (((UINT32)(BpmpPhandle) << 16) | ((UINT32)(LocalClockId) & NVIDIA_CLOCK_ID_MASK))

/// Extract local clock ID from encoded ClockId
#define NVIDIA_CLOCK_ID_DECODE(EncodedClockId) \
  ((UINT32)(EncodedClockId) & NVIDIA_CLOCK_ID_MASK)

/// Extract BPMP phandle from encoded ClockId
#define NVIDIA_CLOCK_PHANDLE_DECODE(EncodedClockId) \
  ((UINT32)(EncodedClockId) >> 16)

/**
  Print all clock frequencies via DEBUG macro.

  Enumerates all clocks using SCMI_CLOCK2_PROTOCOL and prints
  their ID, name, enabled state, frequency, and parent ID.

  Output format:
    ClockInfo: [  ID] name                     : State, Frequency, Parent: N

  @retval EFI_SUCCESS           Clocks printed successfully.
  @retval EFI_NOT_FOUND         Clock protocol not available.
  @retval EFI_NOT_READY         Clock parents protocol not available.
**/
EFI_STATUS
EFIAPI
ClockInfoPrintAll (
  VOID
  );

/**
  Format clock rate into human-readable string.

  Converts Hz to appropriate unit (Hz, KHz, MHz, GHz) with proper formatting.

  @param[in]   RateHz     Clock rate in Hz.
  @param[out]  Buffer     Output buffer for formatted string.
  @param[in]   BufferSize Size of output buffer in bytes.

  @retval EFI_SUCCESS           Rate formatted successfully.
  @retval EFI_BUFFER_TOO_SMALL  Buffer too small for formatted string.
  @retval EFI_INVALID_PARAMETER Invalid parameter provided.
**/
EFI_STATUS
EFIAPI
ClockInfoFormatRate (
  IN  UINT64  RateHz,
  OUT CHAR8   *Buffer,
  IN  UINTN   BufferSize
  );

#endif // CLOCK_INFO_LIB_H_
