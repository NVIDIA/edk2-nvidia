/** @file
  SSDT Pci Osc (Operating System Capabilities)

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  Copyright (c) 2021, Arm Limited. All rights reserved.<BR>

  SPDX-License-Identifier: BSD-2-Clause-Patent

  @par Reference(s):
  - PCI Firmware Specification - Revision 3.3
  - ACPI 6.4 specification:
   - s6.2.13 "_PRT (PCI Routing Table)"
   - s6.1.1 "_ADR (Address)"
  - linux kernel code
**/

#include <T410/T410Definitions.h>
#include "PcieBridgeSupport.h"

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
    Local1 = Zero // PCI/CXL _OSC Control Field value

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

      If (Local3) { // CXL UUID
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

    // The "_PKG" named object would be patched by UEFI to have the correct
    // Package/Socket number.
    Name (_PKG, 0xFFFFFFFFFFFFFFFF)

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

    OperationRegion (LI02, SystemMemory, T410_RAS_SW_IO2_BASE_SOCKET_0, T410_RAS_SW_IO2_SIZE)
    Field (LI02, DWordAcc, NoLock, Preserve) {
      ST02, 32,
      SE02, 32,
      CL02, 32,
      RV02, 32,
      DL02, 32,
      DH02, 32,
    }

    OperationRegion (LI12, SystemMemory, T410_RAS_SW_IO2_BASE_SOCKET_1, T410_RAS_SW_IO2_SIZE)
    Field (LI12, DWordAcc, NoLock, Preserve) {
      ST12, 32,
      SE12, 32,
      CL12, 32,
      RV12, 32,
      DL12, 32,
      DH12, 32,
    }

    Method (_OST, 3, Serialized) {
      // OSPM calls this method after processing ErrorDisconnectRecover
      // notification from firmware
      If (LEqual (And (Arg0, 0xFF), 0xF)) {
        // Mask to retain low byte

        // Invoke RAS-FW for both cases i.e
        // OST_SUCCESS (Arg1=0x80) and
        // OST_FAILURE (Arg1=0x81)

        /* Save BDF to DHxx */
        Local0 = (Arg1 >> 16)

        /* Embed Segment number also in DHxx */
        Store (_LOC, Local1)
        Local0 |= (Local1 << 16)

        /* Use xx02 variant if _PKG is 0, xx12 variant if _PKG is 1 */
        If (LEqual (_PKG, 0)) {
          /* Make sure DH02 is zero to avoid overwriting the value of
             an ongoing RAS-FW handling of _OST() call */
          Local1 = Zero
          While ((Local1 < (T410_ACPI_MAX_LOOP_TIMEOUT * 1000)) && (LNotEqual (DH02, 0))) {
            Local1 += 2;
            Sleep (2)
          }

          Store (Local0, DH02)
          Store (0x1, SE02)
        } ElseIf (LEqual (_PKG, 1)) {
          /* Make sure DH12 is zero to avoid overwriting the value of
             an ongoing RAS-FW handling of _OST() call */
          Local1 = Zero
          While ((Local1 < (T410_ACPI_MAX_LOOP_TIMEOUT * 1000)) && (LNotEqual (DH12, 0))) {
            Local1 += 2;
            Sleep (2)
          }

          Store (Local0, DH12)
          Store (0x1, SE12)
        }
      }
    }   // End _OST

    // Default value will be patched with actual register settings value
    // _HPX is used by OS to config PCIe device in hot plug and DPC flow, reference pcie firmware specification for details
    Method (_HPX, 0) {

      Name (UMAM, UE_MASK)     // UE Mask And mask
      Name (UMOM, UE_MASK)     // UE Mask Or value
      Name (USAM, UE_SEV)      // UE Sev And mask
      Name (USOM, UE_SEV)      // UE Sev Or mask
      Name (CMAM, CE_MASK)     // CE Mask And mask
      Name (CMOM, CE_MASK)                // CE Mask Or mask
      Name (CCAM, ADV_ERR_CAP_AND_MASK)   // AER Cap&Ctrl And mask
      Name (CCOM, ADV_ERR_CAP_OR_VALUE)   // AER Cap&Ctrl Or mask
      Name (DCAM, DEV_CTRL)               // Dev Ctrl And mask
      Name (DCOM, DEV_CTRL)               // Dev Ctrl Or mask
      Name (LCAM, LINK_CTRL_AND_MASK)     // Link Ctrl And mask
      Name (LCOM, LINK_CTRL_OR_VALUE)     // Link Ctrl Or mask
      Name (SUSA, SEC_UE_SEV_AND_MASK)    // Sec UE Sev And mask
      Name (SUSO, SEC_UE_SEV_OR_VALUE)    // Sec UE Sev Or mask
      Name (SUMA, SEC_UE_MASK_AND_MASK)   // Sec UE Mask And mask
      Name (SUMO, SEC_UE_MASK_OR_VALUE)   // Sec UE Mask Or mask
      Name (TOCM, DEV_CAP2_MATCH)         // Device Cap 2 Match AND Mask Check Range A/B
      Name (TOCV, DEV_CAP2_MATCH)         // Device Cap 2 Match AND Mask Check Range A/B
      Name (TOSM, DEV_CTRL2_MATCH_MASK)   // Device Ctrl 2 Clear CTO Range
      Name (TOSV, DEV_CTRL2_MATCH_VALUE)  // Device Ctrl 2 Set CTO range 11 to 55 ms range A/B

      Return (Package(3){
        Package(18){
          0x02,               //Type 2
          0x01,               //Revision
          UMAM,               //Uncorrectable Error Mask Register AND Mask
          UMOM,               //Uncorrectable Error Mask Register OR Mask
          USAM,               //Uncorrectable Error Severity Register AND Mask
          USOM,               //Uncorrectable Error Severity Register OR Mask
          CMAM,               //Correctable Error Mask Register AND Mask
          CMOM,               //Correctable Error Mask Register OR Mask
          CCAM,               //Advanced Error Capabilities and Control Register AND Mask
          CCOM,               //Advanced Error Capabilities and Control Register OR Mask
          DCAM,               //Device Control Register AND Mask
          DCOM,               //Device Control Register OR Mask
          LCAM,               //Link Control Register AND Mask
          LCOM,               //Link Control Register OR Mask
          SUSA,               //Secondary Uncorrectable Error Severity Register AND Mask
          SUSO,               //Secondary Uncorrectable Error Severity Register OR Mask
          SUMA,               //Secondary Uncorrectable Error Mask Register AND Mask
          SUMO                //Secondary Uncorrectable Error Mask Register OR Mask
        },
        Package(17){       // PCI Express Descriptor setting Record (Type 3)
          0x03,            // Type 3
          0x01,            // Revision 1
          0x01,            // Number of Register Descriptors
          0x01FF,          // Device/Port Type - All types in PCIe 4.0
          0x03,            // Function Type - All but VFs
          0x01,            // Configuration Space Location - Capability Structure
          0x10,            // PCIe Capability ID - PCI Express Cap Struct
          0x12,            // PCIe Capability Version - Applies to rev 2 and higher
          0x0000,          // PCIe Vendor ID - N/A
          0x00,            // VSEC/DVSEC ID - N/A
          0x00,            // VSEC/DVSEC Rev - N/A
          0x24,            // Match Register Offset - Device Cap 2
          TOCM,            // Match AND Mask - Check Range A/B
          TOCV,            // Match Value - Check Range A/B
          0x28,            // Write Register Offset - Device Ctrl 2
          TOSM,            // Write AND Mask - Clear CTO Range
          TOSV             // Write OR Mask - Set CTO range 11 to 55 ms
        },
        Package(17){       // PCI Express Descriptor setting Record (Type 3)
          0x03,          // Type 3
          0x01,          // Revision 1
          0x01,          // Number of Register Descriptors
          0x0003,        // Device/Port Type - All types in PCIe 4.0
          0x03,          // Function Type - All but VFs
          0x01,          // Configuration Space Location - Capability Structure
          0x10,          // PCIe Capability ID - PCI Express Cap Struct
          0x12,          // PCIe Capability Version - Applies to rev 2 and higher
          0x0000,        // PCIe Vendor ID - N/A
          0x00,          // VSEC/DVSEC ID - N/A
          0x00,          // VSEC/DVSEC Rev - N/A
          0x00,          // Match Register Offset - Unused - Apply unconditionally
          0x00,          // Match AND Mask        - Unused - Apply unconditionally
          0x00,          // Match Value           - Unused - Apply unconditionally
          0x08,          // Write Register Offset - Device Ctrl
          DCAM,          // Write AND Mask
          DCOM           // Write OR Mask
        }
      })
    } // End _HPX
  }

  Device(GPU0) {
    Name (_ADR, 0x0000)

  }
}
