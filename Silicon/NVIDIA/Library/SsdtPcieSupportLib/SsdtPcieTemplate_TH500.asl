/** @file
  SSDT Pci Osc (Operating System Capabilities)

  SPDX-FileCopyrightText: Copyright (c) 2022-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  Copyright (c) 2021, Arm Limited. All rights reserved.<BR>

  SPDX-License-Identifier: BSD-2-Clause-Patent

  @par Reference(s):
  - PCI Firmware Specification - Revision 3.3
  - ACPI 6.4 specification:
   - s6.2.13 "_PRT (PCI Routing Table)"
   - s6.1.1 "_ADR (Address)"
  - linux kernel code
**/

#include <TH500/TH500Definitions.h>

DefinitionBlock ("SsdtPciOsc.aml", "SSDT", 2, "NVIDIA", "PCI-OSC", 1) {

  // This table is just a template and is never installed as a table.
  // Pci devices are dynamically created at runtime as:
  // ASL:
  // Device (PCIx) {
  //   ...
  // }
  // and the _OSC method available below is appended to the PCIx device as:
  // ASL:
  // Device (PCIx) {
  //   ...
  //   Method (_OSC, 4 {
  //    ...
  //   })
  // }
  Method (_OSC, 4) {
    //
    // OS Control Handoff
    //
    Local1 = Zero // Scratch space for local calculations

    // Store UUID comparisons for reuse
    Local2 = LEqual (Arg0, ToUUID ("33DB4D5B-1FF7-401C-9657-7441C03DD766")) // PCIe
    Local3 = LEqual (Arg0, ToUUID ("68F2D50B-C469-4D8A-BD3D-941A103FD3FC")) // CXL

    // It gets overwritten runtime based on the approach selected
    // Currently we have two approaches supported viz. Firmware-First and OS-First
    Name (OSCC, 0x0)
    // Similar to OSCC, but for CXL
    Name (COSC, 0x0)

    // Create DWord-addressable fields from the Capabilities Buffer for PCIe
    CreateDWordField (Arg3, 0, CDW1)

    // Check for the correct number of capability DWORDs (3 for PCIe, 5 for
    // CXL) before creating the fields that read past the first one
    If ((Local2 && LLess (Arg2, 3)) || (Local3 && LLess (Arg2, 5))) {
      Or (CDW1, 2, CDW1) // Bit 1: _OSC failure (request/query could not be processed)
      Return (Arg3)
    }

    CreateDWordField (Arg3, 8, CDW3)

    // Check for PCIe or CXL UUID
    If (Local2 || Local3) {
      // Handle the common PCIe portion

      // Save Capabilities DWord3
      Store (CDW3, Local1)

      And(Local1,OSCC,Local1)

      If (LNotEqual (Arg1, One)) {  // Unknown revision
        Or (CDW1, 0x08, CDW1)
      }

      If (LNotEqual (CDW3, Local1)) {  // Capabilities bits were masked
        Or (CDW1, 0x10, CDW1)
      }

      // Update DWORD3 in the buffer
      Store (Local1,CDW3)

      If (LGreaterEqual (Arg2, 5)) { // CXL arguments are present
        // CXL fields
        CreateDWordField (Arg3, 12, CDW4)
        CreateDWordField (Arg3, 16, CDW5)

        // Check for VH capability (bit1 set), since spec says either that or RCD/RCH is required, and we don't support RCD/RCH
        Store (CDW4, Local1)
        And(Local1,0x2,Local1)
        If (LNotEqual (Local1, 0x2)) {
          // If VH is not supported by OS, don't give OS any control
          Store (0x0, Local1)
        } Else {
          // If VH is supported, mask control with what we allow
          Store (CDW5, Local1)
          And(Local1,COSC,Local1)
        }

        If (LNotEqual (CDW5, Local1)) {  // Capabilities bits were masked
          Or (CDW1, 0x10, CDW1)
        }

        // Update DWORD5 in the buffer
        Store (Local1,CDW5)
      }

      Return (Arg3)
    } Else {
      Or (CDW1, 4, CDW1) // Unrecognized UUID
      Return (Arg3)
    } // If
  } // _OSC

  Device (RP00)
  {
    Name (_ADR, 0x0000)  // _ADR: Address

    // The "ADDR" named object would be patched by UEFI to have the correct
    // address of the NS shared memory region of this particular instance.
    Name (ADDR, 0xFFFFFFFFFFFFFFFF)

    // The "_LOC" named object would be patched by UEFI to have the correct
    // physical PCIe segment location.
    Name (_LOC, 0xFFFFFFFFFFFFFFFF)

    OperationRegion (SMEM, SystemMemory, ADDR, 0x10)
    Field (SMEM, DWordAcc, NoLock, Preserve) {
      DPC0, 32, SOC0, 32, SEG0, 32, ESR0, 32
    }

    Method (_DSM, 4, Serialized) {
      If (LEqual (Arg0, ToUUID ("E5C937D0-3553-4D7A-9117-EA4D19C3434D"))) {
        // Check for Revision ID
        If (LEqual (Arg1, 0x5)) {
          Switch(ToInteger(Arg2)) {
            //
            // Function Index:0
            // Standard query - A bitmask of functions supported
            //
            Case (0) {
              Local0 = Buffer(2) {0, 0}
              CreateBitField(Local0, 0, FUN0)
              CreateBitField(Local0, 13, FUND)

              Store(1, FUN0)
              Store(1, FUND)
              Return(Local0)
            }
            //
            // Function Index: D
            // Downstream Port Containment Device Location
            //
            Case(13) {
              Local0 = 0xFFFFFFFF
              Local1 = 0xFFFFFFFF
              Store (DPC0, Local0)
              // Only if an active DPC is going on
              If (LEqual (Local0, 0x1)) {
                Store (ESR0, Local1)
                Return (Local1)
              }
              Return (Local1)
            }
          } // End of switch(Arg2)
        } // end Check for Revision ID
      } // end Check UUID
      //
      // If not one of the UUIDs we recognize, then return a buffer
      // with bit 0 set to 0 indicating no functions supported.
      //
      Return (Buffer () {0})
    } // end _DSM

    OperationRegion (LIC4, SystemMemory, TH500_SW_IO4_BASE_SOCKET_0, TH500_SW_IO4_SIZE)
    Field (LIC4, DWordAcc, NoLock, Preserve) {
      STS4, 32,
      SET4, 32,
      CLR4, 32,
      RVD4, 32,
      DAL4, 32,
      DAH4, 32,
    }

    Method (_OST, 3, Serialized) {
      // OSPM calls this method after processing ErrorDisconnectRecover
      // notification from firmware
      If (LEqual (And (Arg0, 0xFF), 0xF)) {
        // Mask to retain low byte

        // Invoke RAS-FW for both cases i.e
        // OST_SUCCESS (Arg1=0x80) and
        // OST_FAILURE (Arg1=0x81)

        /* Save BDF to DAH4 */
        Local0 = (Arg1 >> 16)

        /* Embed Segment number also in DAH4 */
        Store (_LOC, Local1)
        Local0 |= (Local1 << 16)

        /* Make sure DAH4 is zero to avoid overwriting the value of
           an ongoing RAS-FW handling of _OST() call */
        Local1 = Zero
        While ((Local1 < (TH500_ACPI_MAX_LOOP_TIMEOUT * 1000)) && (LNotEqual (DAH4, 0))) {
          Local1 += 2;
          Sleep (2)
        }

        Store (Local0, DAH4)
        Store (0x1, SET4)
      }
    }   // End _OST
  }

  Device(GPU0) {
    Name (_ADR, 0x0000)

    // The "_LOC" named object is inherited from the RP00 node
    External (_LOC)

    // The "LICA" named object would be patched by UEFI to have the correct
    // address of the LIC region of this particular instance.
    Name (LICA, 0xFFFFFFFFFFFFFFFF)

    // The "GFBP" named object would be patched by UEFI to indicate whether
    // gfw boot complete polling is required or not.
    Name (GFBP, 0x1)

    OperationRegion (LIC1, SystemMemory, LICA, TH500_SW_IO1_SIZE)
        Field (LIC1, DWordAcc, NoLock, Preserve)
    {
      STAT, 32,
      SET, 32,
      CLR, 32,
      RSV0, 32,
      C9RS, 1,
      C8RS, 1,
      RSV1, 30,
      C9CO, 2,
      C8CO, 2,
      RSV2, 28
    }

    // The "FSPA" named object is patched by UEFI to provide the correct location
    // this is the address of the FSP Boot partition in VDM space
    Name (FSPA, 0xFFFFFFFFFFFFFFFF)

    OperationRegion (FSPB, SystemMemory, FSPA, 4)
    Field (FSPB, DWordAcc, NoLock, Preserve)
    {
      GFBC, 32, // < GFW Boot Completed
    }

    Method(_RST, 0) {
      Local1 = 1 // Do the reset

      /* Issue GPU reset request via LIC IO1 interrupt */
      If ((_LOC & 0xF) == 8) {
        C8RS = 1
      } ElseIf ((_LOC & 0xF) == 9) {
        C9RS = 1
      } Else {
        Local1 = 0 // Exit without doing the reset, but don't call "Return" explicitly to avoid fwts error
      }

      If (Local1 == 1) {
        SET = 1

        /* Wait for reset to complete, poll for TH500_ACPI_GPU_RST_MAX_LOOP_TIMEOUT sec */
        For (Local0 = 0, Local0 < (TH500_ACPI_GPU_RST_MAX_LOOP_TIMEOUT * 1000), Local0 +=2) {
          If (((_LOC & 0xF) == 8) && (C8RS == 0)) {
            Break
          } ElseIf (((_LOC & 0xF) == 9) && (C9RS == 0)){
            Break
          }
          Sleep(2)
        }

        If (GFBP == 0x1) {
          /* Wait for reset to complete, poll for TH500_ACPI_GPU_RST_MAX_LOOP_TIMEOUT sec */
          For (Local0 = 0, Local0 < (TH500_ACPI_GPU_RST_MAX_LOOP_TIMEOUT * 1000), Local0 +=2) {
            If (GFBC == 0xFF) {
              Break
            }
            Sleep(2)
          }
        }
      }
    }
  }
}
