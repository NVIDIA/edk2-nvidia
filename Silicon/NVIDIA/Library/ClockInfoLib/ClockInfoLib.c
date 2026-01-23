/** @file
  Clock Information Library Implementation

  This library provides functions to enumerate and display clock information
  using the SCMI Clock2 Protocol.

  SPDX-FileCopyrightText: Copyright (c) 2018-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/ClockInfoLib.h>

#include <Protocol/ArmScmiClock2Protocol.h>
#include <Protocol/BpmpIpc.h>
#include <Protocol/ClockParents.h>

//
// Maximum size for formatted rate string
//
#define CLOCK_RATE_STRING_SIZE  32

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
  )
{
  UINT64  MhzPart;
  UINT64  KhzPart;
  UINT64  HzPart;

  if ((Buffer == NULL) || (BufferSize == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  if (BufferSize < CLOCK_RATE_STRING_SIZE) {
    return EFI_BUFFER_TOO_SMALL;
  }

  MhzPart = RateHz / 1000000;
  KhzPart = (RateHz % 1000000) / 1000;
  HzPart  = RateHz % 1000;

  if (MhzPart != 0) {
    if ((KhzPart != 0) || (HzPart != 0)) {
      if (HzPart != 0) {
        AsciiSPrint (Buffer, BufferSize, "%lu.%03lu%03lu MHz", MhzPart, KhzPart, HzPart);
      } else {
        AsciiSPrint (Buffer, BufferSize, "%lu.%03lu MHz", MhzPart, KhzPart);
      }
    } else {
      AsciiSPrint (Buffer, BufferSize, "%lu MHz", MhzPart);
    }
  } else if (KhzPart != 0) {
    if (HzPart != 0) {
      AsciiSPrint (Buffer, BufferSize, "%lu.%03lu KHz", KhzPart, HzPart);
    } else {
      AsciiSPrint (Buffer, BufferSize, "%lu KHz", KhzPart);
    }
  } else {
    AsciiSPrint (Buffer, BufferSize, "%lu Hz", HzPart);
  }

  return EFI_SUCCESS;
}

/**
  Print all clock frequencies via DEBUG macro.

  Enumerates all clocks using SCMI_CLOCK2_PROTOCOL and prints
  their ID, name, enabled state, frequency, and parent ID.
  Supports multi-socket systems by using BPMP phandles to route
  clock queries to the correct socket's BPMP.

  Output format:
    ClockInfo: [S<socket>:C<id>] name : State, Frequency, Parent: N

  @retval EFI_SUCCESS           Clocks printed successfully.
  @retval EFI_NOT_FOUND         Clock protocol not available.
  @retval EFI_NOT_READY         Clock parents protocol not available.
**/
EFI_STATUS
EFIAPI
ClockInfoPrintAll (
  VOID
  )
{
  EFI_STATUS                     Status;
  SCMI_CLOCK2_PROTOCOL           *ClockProtocol;
  NVIDIA_BPMP_IPC_PROTOCOL       *BpmpIpcProtocol;
  NVIDIA_CLOCK_PARENTS_PROTOCOL  *ClockParents;
  UINT32                         TotalClocks;
  UINT32                         ClocksPerSocket;
  UINT32                         SocketCount;
  UINT32                         *BpmpPhandles;
  UINT32                         Socket;
  UINT32                         LocalClockId;
  UINT32                         EncodedClockId;
  UINT32                         PrintedCount;
  CHAR8                          ClockName[SCMI_MAX_STR_LEN];
  CHAR8                          ParentName[SCMI_MAX_STR_LEN];
  BOOLEAN                        Enabled;
  BOOLEAN                        ParentEnabled;
  UINT64                         RateHz;
  UINT32                         ParentId;
  UINT32                         ParentEncodedId;
  CHAR8                          RateString[CLOCK_RATE_STRING_SIZE];

  BpmpPhandles = NULL;

  //
  // Locate the SCMI Clock2 Protocol
  //
  Status = gBS->LocateProtocol (&gArmScmiClock2ProtocolGuid, NULL, (VOID **)&ClockProtocol);
  if (EFI_ERROR (Status) || (ClockProtocol == NULL)) {
    DEBUG ((DEBUG_ERROR, "ClockInfo: Failed to locate SCMI Clock2 Protocol: %r\n", Status));
    return EFI_NOT_FOUND;
  }

  //
  // Locate the BPMP IPC Protocol to get socket phandles
  //
  Status = gBS->LocateProtocol (&gNVIDIABpmpIpcProtocolGuid, NULL, (VOID **)&BpmpIpcProtocol);
  if (EFI_ERROR (Status) || (BpmpIpcProtocol == NULL)) {
    DEBUG ((DEBUG_ERROR, "ClockInfo: Failed to locate BPMP IPC Protocol: %r\n", Status));
    return EFI_NOT_FOUND;
  }

  //
  // Locate the Clock Parents Protocol (optional)
  //
  Status = gBS->LocateProtocol (&gNVIDIAClockParentsProtocolGuid, NULL, (VOID **)&ClockParents);
  if (EFI_ERROR (Status) || (ClockParents == NULL)) {
    DEBUG ((DEBUG_ERROR, "ClockInfo: Clock Parents Protocol not available, parent info will be unavailable\n"));
    ClockParents = NULL;
  }

  //
  // Get BPMP phandle count first
  //
  SocketCount = 0;
  Status      = BpmpIpcProtocol->GetPhandles (BpmpIpcProtocol, NULL, &SocketCount);
  if (EFI_ERROR (Status) && (Status != EFI_BUFFER_TOO_SMALL)) {
    DEBUG ((DEBUG_ERROR, "ClockInfo: Failed to get BPMP phandle count: %r\n", Status));
    return Status;
  }

  if (SocketCount == 0) {
    DEBUG ((DEBUG_ERROR, "ClockInfo: No BPMP sockets available\n"));
    return EFI_NOT_FOUND;
  }

  //
  // Allocate buffer for phandles
  //
  BpmpPhandles = AllocatePool (SocketCount * sizeof (UINT32));
  if (BpmpPhandles == NULL) {
    DEBUG ((DEBUG_ERROR, "ClockInfo: Failed to allocate phandle buffer\n"));
    return EFI_OUT_OF_RESOURCES;
  }

  //
  // Get BPMP phandles
  //
  Status = BpmpIpcProtocol->GetPhandles (BpmpIpcProtocol, BpmpPhandles, &SocketCount);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "ClockInfo: Failed to get BPMP phandles: %r\n", Status));
    FreePool (BpmpPhandles);
    return Status;
  }

  //
  // Get total number of clocks across all sockets
  //
  Status = ClockProtocol->GetTotalClocks (ClockProtocol, &TotalClocks);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "ClockInfo: Failed to get total clocks: %r\n", Status));
    FreePool (BpmpPhandles);
    return Status;
  }

  //
  // Calculate clocks per socket
  // TotalClocks = (ClocksPerSocket * MaxSockets) + 1 (as per BpmpScmi formula)
  //
  if ((SocketCount > 0) && (TotalClocks > 1)) {
    ClocksPerSocket = (TotalClocks - 1) / SocketCount;
  } else {
    ClocksPerSocket = TotalClocks;
  }

  DEBUG ((DEBUG_ERROR, "ClockInfo: --- Clock Frequencies (%u sockets) ---\n", SocketCount));

  PrintedCount = 0;

  //
  // Enumerate clocks for each socket
  //
  for (Socket = 0; Socket < SocketCount; Socket++) {
    for (LocalClockId = 0; LocalClockId < ClocksPerSocket; LocalClockId++) {
      //
      // Encode ClockId with BPMP phandle in upper 16 bits
      // This routes the request to the correct socket's BPMP
      //
      EncodedClockId = NVIDIA_CLOCK_ID_ENCODE (BpmpPhandles[Socket], LocalClockId);

      //
      // Get clock attributes
      //
      Status = ClockProtocol->GetClockAttributes (ClockProtocol, EncodedClockId, &Enabled, ClockName);
      if (EFI_ERROR (Status)) {
        continue;
      }

      //
      // Only print enabled clocks with their rate and parent info
      //
      if (!Enabled) {
        continue;
      }

      Status = ClockProtocol->RateGet (ClockProtocol, EncodedClockId, &RateHz);
      if (EFI_ERROR (Status)) {
        RateHz = 0;
      }

      ParentId      = MAX_UINT32;
      ParentName[0] = '\0';
      if (ClockParents != NULL) {
        Status = ClockParents->GetParent (ClockParents, EncodedClockId, &ParentId);
        if (!EFI_ERROR (Status) && (ParentId != MAX_UINT32)) {
          //
          // Get parent clock name
          //
          ParentEncodedId = NVIDIA_CLOCK_ID_ENCODE (BpmpPhandles[Socket], ParentId);
          Status          = ClockProtocol->GetClockAttributes (ClockProtocol, ParentEncodedId, &ParentEnabled, ParentName);
          if (EFI_ERROR (Status)) {
            ParentName[0] = '\0';
          }
        }
      }

      if (RateHz != 0) {
        ClockInfoFormatRate (RateHz, RateString, sizeof (RateString));
      } else {
        AsciiStrCpyS (RateString, sizeof (RateString), "Unknown");
      }

      if (ParentName[0] != '\0') {
        DEBUG ((
          DEBUG_ERROR,
          "ClockInfo: [S%u:C%3u] %-24a : %-16a Parent: %a\n",
          Socket,
          LocalClockId,
          ClockName,
          RateString,
          ParentName
          ));
      } else {
        DEBUG ((
          DEBUG_ERROR,
          "ClockInfo: [S%u:C%3u] %-24a : %a\n",
          Socket,
          LocalClockId,
          ClockName,
          RateString
          ));
      }

      PrintedCount++;
    }
  }

  DEBUG ((DEBUG_ERROR, "ClockInfo: --- End Clock Frequencies (%u clocks) ---\n", PrintedCount));

  FreePool (BpmpPhandles);
  return EFI_SUCCESS;
}
