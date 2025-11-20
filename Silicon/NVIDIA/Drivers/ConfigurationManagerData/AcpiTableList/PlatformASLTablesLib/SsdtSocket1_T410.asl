/** @file
  SSDT for T410 Socket 1 devices

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA Corporation. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

  Template for [SSDT] ACPI Table (AML byte code table)
**/

#include <T410/T410Definitions.h>

DefinitionBlock("SsdtSocket1_t410.aml", "SSDT", 2, "NVIDIA", "T41_S1", 0x00000001) {
  Scope(_SB) {
    External(\_SB.PLAT, MethodObj)
    External(\_SB.MODS, MethodObj)

    //---------------------------------------------------------------------
    // PSC Device
    //---------------------------------------------------------------------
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

    //---------------------------------------------------------------------
    // Compute GPIO Device
    //---------------------------------------------------------------------
    Device (IOC1) {
      Name (_HID, "NVDA0708")
      Name (_UID, 1)
      Name (_STA, 0xF)

      Name (_CRS, ResourceTemplate () {
        QWordMemory (
          ,                                          // ResourceUsage
          ,                                          // Decode
          ,                                          // IsMinFixed
          ,                                          // IsMaxFixed
          ,                                          // Cacheable
          ReadWrite,                                 // ReadAndWrite
          0x0,                                       // AddressGranularity
          T410_COMPUTE_GPIO_CTL_TOP_BASE_SOCKET_1,   // AddressMinimum
          T410_COMPUTE_GPIO_CTL_TOP_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                         // AddressTranslation
          T410_COMPUTE_GPIO_CTL_TOP_SIZE,            // RangeLength
          ,                                          // ResourceSourceIndex
          ,                                          // ResourceSource
          ,                                          // DescriptorName
          ,                                          // MemoryRangeType
                                                     // TranslationType
        ) // QWordMemory
        QWordMemory (
          ,                                            // ResourceUsage
          ,                                            // Decode
          ,                                            // IsMinFixed
          ,                                            // IsMaxFixed
          ,                                            // Cacheable
          ReadWrite,                                   // ReadAndWrite
          0x0,                                         // AddressGranularity
          T410_COMPUTE_GPIO_CTL0_GPIO_BASE_SOCKET_1,   // AddressMinimum
          T410_COMPUTE_GPIO_CTL0_GPIO_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                           // AddressTranslation
          T410_COMPUTE_GPIO_CTL0_GPIO_SIZE,            // RangeLength
          ,                                            // ResourceSourceIndex
          ,                                            // ResourceSource
          ,                                            // DescriptorName
          ,                                            // MemoryRangeType
                                                       // TranslationType
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive,          // Shared
          ,                   // ResourceSourceIndex
          ,                   // ResourceSource
                              // DescriptorName
          ) {
            T410_COMPUTE_GPIO_CTL0_INTR0_SOCKET_1,
            T410_COMPUTE_GPIO_CTL0_INTR1_SOCKET_1,
            T410_COMPUTE_GPIO_CTL0_INTR2_SOCKET_1,
            T410_COMPUTE_GPIO_CTL0_INTR3_SOCKET_1,
            T410_COMPUTE_GPIO_CTL0_INTR4_SOCKET_1,
            T410_COMPUTE_GPIO_CTL0_INTR5_SOCKET_1,
            T410_COMPUTE_GPIO_CTL0_INTR6_SOCKET_1,
            T410_COMPUTE_GPIO_CTL0_INTR7_SOCKET_1,
            T410_COMPUTE_GPIO_CTL1_INTR0_SOCKET_1,
            T410_COMPUTE_GPIO_CTL1_INTR1_SOCKET_1,
            T410_COMPUTE_GPIO_CTL1_INTR2_SOCKET_1,
            T410_COMPUTE_GPIO_CTL1_INTR3_SOCKET_1,
            T410_COMPUTE_GPIO_CTL1_INTR4_SOCKET_1,
            T410_COMPUTE_GPIO_CTL1_INTR5_SOCKET_1,
            T410_COMPUTE_GPIO_CTL1_INTR6_SOCKET_1,
            T410_COMPUTE_GPIO_CTL1_INTR7_SOCKET_1,
            T410_COMPUTE_GPIO_CTL2_INTR0_SOCKET_1,
            T410_COMPUTE_GPIO_CTL2_INTR1_SOCKET_1,
            T410_COMPUTE_GPIO_CTL2_INTR2_SOCKET_1,
            T410_COMPUTE_GPIO_CTL2_INTR3_SOCKET_1,
            T410_COMPUTE_GPIO_CTL2_INTR4_SOCKET_1,
            T410_COMPUTE_GPIO_CTL2_INTR5_SOCKET_1,
            T410_COMPUTE_GPIO_CTL2_INTR6_SOCKET_1,
            T410_COMPUTE_GPIO_CTL2_INTR7_SOCKET_1
        } // Interrupt
      }) // Name
    }

    //---------------------------------------------------------------------
    // System GPIO Device
    //---------------------------------------------------------------------
    Device (IOS1) {
      Name (_HID, "NVDA0808")
      Name (_UID, 1)
      Name (_STA, 0xF)

      Name (_CRS, ResourceTemplate () {
        QWordMemory (
          ,                                         // ResourceUsage
          ,                                         // Decode
          ,                                         // IsMinFixed
          ,                                         // IsMaxFixed
          ,                                         // Cacheable
          ReadWrite,                                // ReadAndWrite
          0x0,                                      // AddressGranularity
          T410_SYSTEM_GPIO_CTL_TOP_BASE_SOCKET_1,   // AddressMinimum
          T410_SYSTEM_GPIO_CTL_TOP_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                        // AddressTranslation
          T410_SYSTEM_GPIO_CTL_TOP_SIZE,           // RangeLength
          ,                                         // ResourceSourceIndex
          ,                                         // ResourceSource
          ,                                         // DescriptorName
          ,                                         // MemoryRangeType
                                                    // TranslationType
        ) // QWordMemory
        QWordMemory (
          ,                                           // ResourceUsage
          ,                                           // Decode
          ,                                           // IsMinFixed
          ,                                           // IsMaxFixed
          ,                                           // Cacheable
          ReadWrite,                                  // ReadAndWrite
          0x0,                                        // AddressGranularity
          T410_SYSTEM_GPIO_CTL0_GPIO_BASE_SOCKET_1,   // AddressMinimum
          T410_SYSTEM_GPIO_CTL0_GPIO_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                          // AddressTranslation
          T410_SYSTEM_GPIO_CTL0_GPIO_SIZE,            // RangeLength
          ,                                           // ResourceSourceIndex
          ,                                           // ResourceSource
          ,                                           // DescriptorName
          ,                                           // MemoryRangeType
                                                      // TranslationType
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive,          // Shared
          ,                   // ResourceSourceIndex
          ,                   // ResourceSource
                              // DescriptorName
          ) {
            T410_SYSTEM_GPIO_CTL0_INTR0_SOCKET_1,
            T410_SYSTEM_GPIO_CTL0_INTR1_SOCKET_1,
            T410_SYSTEM_GPIO_CTL0_INTR2_SOCKET_1,
            T410_SYSTEM_GPIO_CTL0_INTR3_SOCKET_1,
            T410_SYSTEM_GPIO_CTL0_INTR4_SOCKET_1,
            T410_SYSTEM_GPIO_CTL0_INTR5_SOCKET_1,
            T410_SYSTEM_GPIO_CTL0_INTR6_SOCKET_1,
            T410_SYSTEM_GPIO_CTL0_INTR7_SOCKET_1,
            T410_SYSTEM_GPIO_CTL1_INTR0_SOCKET_1,
            T410_SYSTEM_GPIO_CTL1_INTR1_SOCKET_1,
            T410_SYSTEM_GPIO_CTL1_INTR2_SOCKET_1,
            T410_SYSTEM_GPIO_CTL1_INTR3_SOCKET_1,
            T410_SYSTEM_GPIO_CTL1_INTR4_SOCKET_1,
            T410_SYSTEM_GPIO_CTL1_INTR5_SOCKET_1,
            T410_SYSTEM_GPIO_CTL1_INTR6_SOCKET_1,
            T410_SYSTEM_GPIO_CTL1_INTR7_SOCKET_1,
            T410_SYSTEM_GPIO_CTL2_INTR0_SOCKET_1,
            T410_SYSTEM_GPIO_CTL2_INTR1_SOCKET_1,
            T410_SYSTEM_GPIO_CTL2_INTR2_SOCKET_1,
            T410_SYSTEM_GPIO_CTL2_INTR3_SOCKET_1,
            T410_SYSTEM_GPIO_CTL2_INTR4_SOCKET_1,
            T410_SYSTEM_GPIO_CTL2_INTR5_SOCKET_1,
            T410_SYSTEM_GPIO_CTL2_INTR6_SOCKET_1,
            T410_SYSTEM_GPIO_CTL2_INTR7_SOCKET_1
        } // Interrupt
      }) // Name
    }

    //---------------------------------------------------------------------
    // Compute EFUSE device
    //---------------------------------------------------------------------
    Device(FC10) {
      Name (_HID, "NVDA2030")
      Name (_UID, 10)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                  // ResourceUsage
          ,                                  // Decode
          ,                                  // IsMinFixed
          ,                                  // IsMaxFixed
          ,                                  // Cacheable
          ReadWrite,                         // ReadAndWrite
          0x0,                               // AddressGranularity
          T410_COMPUTE_FUSE_BASE_SOCKET_1,   // AddressMinimum
          T410_COMPUTE_FUSE_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                 // AddressTranslation
          T410_COMPUTE_FUSE_SIZE,            // RangeLength
          ,                                  // ResourceSourceIndex
          ,                                  // ResourceSource
          ,                                  // DescriptorName
          ,                                  // MemoryRangeType
                                             // TranslationType
        ) // QWordMemory
      })
    }

    //---------------------------------------------------------------------
    // System EFUSE device
    //---------------------------------------------------------------------
    Device(FS10) {
      Name (_HID, "NVDA2031")
      Name (_UID, 10)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                 // ResourceUsage
          ,                                 // Decode
          ,                                 // IsMinFixed
          ,                                 // IsMaxFixed
          ,                                 // Cacheable
          ReadWrite,                        // ReadAndWrite
          0x0,                              // AddressGranularity
          T410_SYSTEM_FUSE_BASE_SOCKET_1,   // AddressMinimum
          T410_SYSTEM_FUSE_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                // AddressTranslation
          T410_SYSTEM_FUSE_SIZE,            // RangeLength
          ,                                 // ResourceSourceIndex
          ,                                 // ResourceSource
          ,                                 // DescriptorName
          ,                                 // MemoryRangeType
                                            // TranslationType
        ) // QWordMemory
      })
    }

    //---------------------------------------------------------------------
    // Memory EFUSE0 device
    //---------------------------------------------------------------------
    Device(FM10) {
      Name (_HID, "NVDA2032")
      Name (_UID, 10)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MEMORY_0_FUSE_BASE_SOCKET_1,   // AddressMinimum
          T410_MEMORY_0_FUSE_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MEMORY_0_FUSE_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        ) // QWordMemory
      })
    }

    //---------------------------------------------------------------------
    // Memory EFUSE1 device
    //---------------------------------------------------------------------
    Device(FM11) {
      Name (_HID, "NVDA2032")
      Name (_UID, 11)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MEMORY_1_FUSE_BASE_SOCKET_1,   // AddressMinimum
          T410_MEMORY_1_FUSE_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MEMORY_1_FUSE_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        ) // QWordMemory
      })
    }

    //---------------------------------------------------------------------
    // Memory EFUSE2 device
    //---------------------------------------------------------------------
    Device(FM12) {
      Name (_HID, "NVDA2032")
      Name (_UID, 12)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MEMORY_2_FUSE_BASE_SOCKET_1,   // AddressMinimum
          T410_MEMORY_2_FUSE_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MEMORY_2_FUSE_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        ) // QWordMemory
      })
    }

    //---------------------------------------------------------------------
    // Memory EFUSE3 device
    //---------------------------------------------------------------------
    Device(FM13) {
      Name (_HID, "NVDA2032")
      Name (_UID, 13)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MEMORY_3_FUSE_BASE_SOCKET_1,   // AddressMinimum
          T410_MEMORY_3_FUSE_LIMIT_SOCKET_1,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MEMORY_3_FUSE_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        ) // QWordMemory
      })
    }
    //---------------------------------------------------------------------
    // I2C2 Device
    //---------------------------------------------------------------------
    Device (I212) {
      Name (_HID, "NVDA2017")
      Name (_UID, 12)
      Name (_CCA, 1)

      Name (_CRS, ResourceTemplate () {
        QWordMemory (
          ResourceConsumer,   // ResourceUsage
          ,                   // Decode
          MinFixed,           // IsMinFixed
          MaxFixed,           // IsMaxFixed
          NonCacheable,       // Cacheable
          ReadWrite,          // ReadAndWrite
          0x0,                        // AddressGranularity
          T410_I2C2_BASE_SOCKET_1,    // AddressMinimum
          T410_I2C2_LIMIT_SOCKET_1,   // AddressMaximum
          0x0,                        // AddressTranslation
          T410_I2C2_SIZE              // RangeLength
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive           // Shared
        ) {
          T410_I2C2_INTR_SOCKET_1
        } // Interrupt
      }) // Name

      Name (_DSD, Package () {
        ToUUID("daffd814-6eba-4d8c-8a91-bc9bbf4aa301"),
        Package () {
          Package (2) {"interrupt-names", Package () { "default" } },
          Package (2) {"clock-frequency", 400000 },
        }
      })

      Method (_STA) {
        Return (0xF)
      }
    }

    //---------------------------------------------------------------------
    // I2C3 Device
    //---------------------------------------------------------------------
    Device (I213) {
      Name (_HID, "NVDA2017")
      Name (_UID, 13)
      Name (_CCA, 1)

      Name (_CRS, ResourceTemplate () {
        QWordMemory (
          ResourceConsumer,   // ResourceUsage
          ,                   // Decode
          MinFixed,           // IsMinFixed
          MaxFixed,           // IsMaxFixed
          NonCacheable,       // Cacheable
          ReadWrite,          // ReadAndWrite
          0x0,                        // AddressGranularity
          T410_I2C3_BASE_SOCKET_1,    // AddressMinimum
          T410_I2C3_LIMIT_SOCKET_1,   // AddressMaximum
          0x0,                        // AddressTranslation
          T410_I2C3_SIZE              // RangeLength
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive           // Shared
        ) {
          T410_I2C3_INTR_SOCKET_1
        } // Interrupt
      }) // Name

      Name (_DSD, Package () {
        ToUUID("daffd814-6eba-4d8c-8a91-bc9bbf4aa301"),
        Package () {
          Package (2) {"interrupt-names", Package () { "default" } },
          Package (2) {"clock-frequency", 400000 },
        }
      })

      Method (_STA) {
        Return (0xF)
      }
    }

    //---------------------------------------------------------------------
    // QSPI0 Device
    //---------------------------------------------------------------------
    Device (QSP2)
    {
      Name (_HID, "NVDA1513")
      Name (_UID, 2)
      Name (_CCA, 1)

      Name (_CRS, ResourceTemplate () {
        QWordMemory (
          ResourceConsumer,   // ResourceUsage
          ,                   // Decode
          MinFixed,           // IsMinFixed
          MaxFixed,           // IsMaxFixed
          NonCacheable,       // Cacheable
          ReadWrite,          // ReadAndWrite
          0x0,                        // AddressGranularity
          T410_QSPI0_BASE_SOCKET_1,   // AddressMinimum
          T410_QSPI0_LIMIT_SOCKET_1,  // AddressMaximum
          0x0,                        // AddressTranslation
          T410_QSPI0_SIZE             // RangeLength
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive           // Shared
        ) {
          T410_QSPI0_INTR_SOCKET_1
        } // Interrupt
      }) // Name

      Name (_DSD, Package () {
        ToUUID("daffd814-6eba-4d8c-8a91-bc9bbf4aa301"),
        Package () {
          Package () {"spi-max-frequency", 10000000},
        }
      })

      Method (_STA) {
        If (And (LEqual (\_SB.PLAT, 0x0), LEqual (\_SB.MODS, 0x1))) {
          Return (0xF)
        } Else {
          Return (0x0)
        }
      }
    }

    //---------------------------------------------------------------------
    // QSPI1 Device
    //---------------------------------------------------------------------
    Device (QSP3)
    {
      Name (_HID, "NVDA1513")
      Name (_UID, 3)
      Name (_CCA, 1)

      Name (_CRS, ResourceTemplate () {
        QWordMemory (
          ResourceConsumer,   // ResourceUsage
          ,                   // Decode
          MinFixed,           // IsMinFixed
          MaxFixed,           // IsMaxFixed
          NonCacheable,       // Cacheable
          ReadWrite,          // ReadAndWrite
          0x0,                        // AddressGranularity
          T410_QSPI1_BASE_SOCKET_1,   // AddressMinimum
          T410_QSPI1_LIMIT_SOCKET_1,  // AddressMaximum
          0x0,                        // AddressTranslation
          T410_QSPI1_SIZE             // RangeLength
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive           // Shared
        ) {
          T410_QSPI1_INTR_SOCKET_1
        } // Interrupt
      }) // Name

      Name (_DSD, Package () {
        ToUUID("daffd814-6eba-4d8c-8a91-bc9bbf4aa301"),
        Package () {
          Package () {"spi-max-frequency", 10000000},
        }
      })

      Method (_STA) {
        If (And (LEqual (\_SB.PLAT, 0x0), LEqual (\_SB.MODS, 0x1))) {
          Return (0xF)
        } Else {
          Return (0x0)
        }
      }
    }
  } //Scope(_SB)
}
