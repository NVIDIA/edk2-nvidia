/** @file
  SSDT for T410 Socket 1 devices

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA Corporation. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  Template for [SSDT] ACPI Table (AML byte code table)
**/

#include <T410/T410Definitions.h>

DefinitionBlock("SsdtSocket1_t410.aml", "SSDT", 2, "NVIDIA", "T410_S1", 0x00000001) {
  Scope(_SB) {
    Device (PSC1)
    {
      Name (_HID, "NVDA2026")
      Name (_UID, 1)
      Name (_CCA, 1)
      Name(_CRS, ResourceTemplate() {
        QWordMemory (ResourceConsumer,
                     ,
                     MinFixed,
                     MaxFixed,
                     NonCacheable,
                     ReadWrite,
                     0x0,                              // Granularity
                     T410_PSC_MBOX_VM_BASE_SOCKET_1,   // Range Minimum
                     T410_PSC_MBOX_LIMIT_SOCKET_1,     // Range Maximum
                     0x0,                              // Translation Offset
                     T410_PSC_MBOX_TOTAL_SIZE          // Length
                     )
        Interrupt(ResourceConsumer, Level, ActiveHigh, Exclusive) {
            T410_PSC_MBOX_VM0_INTR_SOCKET_1,
            T410_PSC_MBOX_VM1_INTR_SOCKET_1,
            T410_PSC_MBOX_VM2_INTR_SOCKET_1,
            T410_PSC_MBOX_VM3_INTR_SOCKET_1,
            T410_PSC_MBOX_VM4_INTR_SOCKET_1,
            T410_PSC_MBOX_VM5_INTR_SOCKET_1,
            T410_PSC_MBOX_VM6_INTR_SOCKET_1,
            T410_PSC_MBOX_VM7_INTR_SOCKET_1
        }
      })
      Method (_STA) {
        Return (0xF)
      }
    }
  } //Scope(_SB)
}
