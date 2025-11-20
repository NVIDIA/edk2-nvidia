/*
 * Intel ACPI Component Architecture
 * iASL Compiler/Disassembler version 20180105 (64-bit version)
 * SPDX-FileCopyrightText: Copyright (c) 2024-2026, NVIDIA Corporation. All rights reserved.
 * Copyright (c) 2000 - 2018 Intel Corporation
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * Template for [DSDT] ACPI Table (AML byte code table)
 */

#include <T410/T410Definitions.h>
#include <T410/T410SocHwpmDefinitions.h>
#include <DsdtDefinitions.h>

DefinitionBlock ("dsdt_t410.aml", "DSDT", 2, "NVIDIA", "T41", 0x00000001)
{
  Scope(_SB)
  {
    Name(PLAT, 0xFF)
    Name(MODS, 0x00)
    Name(SSBU, 0xFF)

    //---------------------------------------------------------------------
    // PSC Device
    //---------------------------------------------------------------------
    Device (PSC0)
    {
      Name (_HID, "NVDA2026")
      Name (_UID, 0)
      Name (_CCA, 1)
      Name(_CRS, ResourceTemplate() {
        QWordMemory (ResourceConsumer,
                     ,
                     MinFixed,
                     MaxFixed,
                     NonCacheable,
                     ReadWrite,
                     0x0,                              // Granularity
                     T410_PSC_MBOX_VM_BASE_SOCKET_0,   // Range Minimum
                     T410_PSC_MBOX_LIMIT_SOCKET_0,     // Range Maximum
                     0x0,                              // Translation Offset
                     T410_PSC_MBOX_TOTAL_SIZE          // Length
                     )
        Interrupt(ResourceConsumer, Level, ActiveHigh, Exclusive) {
            T410_PSC_MBOX_VM0_INTR_SOCKET_0,
            T410_PSC_MBOX_VM1_INTR_SOCKET_0,
            T410_PSC_MBOX_VM2_INTR_SOCKET_0,
            T410_PSC_MBOX_VM3_INTR_SOCKET_0,
            T410_PSC_MBOX_VM4_INTR_SOCKET_0,
            T410_PSC_MBOX_VM5_INTR_SOCKET_0,
            T410_PSC_MBOX_VM6_INTR_SOCKET_0,
            T410_PSC_MBOX_VM7_INTR_SOCKET_0
        }
      })
      Method (_STA) {
        Return (0xF)
      }
    }

    //---------------------------------------------------------------------
    // Compute GPIO Device
    //---------------------------------------------------------------------
    Device (IOC0) {
      Name (_HID, "NVDA0708")
      Name (_UID, 0)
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
          T410_COMPUTE_GPIO_CTL_TOP_BASE_SOCKET_0,   // AddressMinimum
          T410_COMPUTE_GPIO_CTL_TOP_LIMIT_SOCKET_0,  // AddressMaximum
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
          T410_COMPUTE_GPIO_CTL0_GPIO_BASE_SOCKET_0,   // AddressMinimum
          T410_COMPUTE_GPIO_CTL0_GPIO_LIMIT_SOCKET_0,  // AddressMaximum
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
            T410_COMPUTE_GPIO_CTL0_INTR0_SOCKET_0,
            T410_COMPUTE_GPIO_CTL0_INTR1_SOCKET_0,
            T410_COMPUTE_GPIO_CTL0_INTR2_SOCKET_0,
            T410_COMPUTE_GPIO_CTL0_INTR3_SOCKET_0,
            T410_COMPUTE_GPIO_CTL0_INTR4_SOCKET_0,
            T410_COMPUTE_GPIO_CTL0_INTR5_SOCKET_0,
            T410_COMPUTE_GPIO_CTL0_INTR6_SOCKET_0,
            T410_COMPUTE_GPIO_CTL0_INTR7_SOCKET_0,
            T410_COMPUTE_GPIO_CTL1_INTR0_SOCKET_0,
            T410_COMPUTE_GPIO_CTL1_INTR1_SOCKET_0,
            T410_COMPUTE_GPIO_CTL1_INTR2_SOCKET_0,
            T410_COMPUTE_GPIO_CTL1_INTR3_SOCKET_0,
            T410_COMPUTE_GPIO_CTL1_INTR4_SOCKET_0,
            T410_COMPUTE_GPIO_CTL1_INTR5_SOCKET_0,
            T410_COMPUTE_GPIO_CTL1_INTR6_SOCKET_0,
            T410_COMPUTE_GPIO_CTL1_INTR7_SOCKET_0,
            T410_COMPUTE_GPIO_CTL2_INTR0_SOCKET_0,
            T410_COMPUTE_GPIO_CTL2_INTR1_SOCKET_0,
            T410_COMPUTE_GPIO_CTL2_INTR2_SOCKET_0,
            T410_COMPUTE_GPIO_CTL2_INTR3_SOCKET_0,
            T410_COMPUTE_GPIO_CTL2_INTR4_SOCKET_0,
            T410_COMPUTE_GPIO_CTL2_INTR5_SOCKET_0,
            T410_COMPUTE_GPIO_CTL2_INTR6_SOCKET_0,
            T410_COMPUTE_GPIO_CTL2_INTR7_SOCKET_0
        } // Interrupt
      }) // Name
    }

    //---------------------------------------------------------------------
    // System GPIO Device
    //---------------------------------------------------------------------
    Device (IOS0) {
      Name (_HID, "NVDA0808")
      Name (_UID, 0)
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
          T410_SYSTEM_GPIO_CTL_TOP_BASE_SOCKET_0,   // AddressMinimum
          T410_SYSTEM_GPIO_CTL_TOP_LIMIT_SOCKET_0,  // AddressMaximum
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
          T410_SYSTEM_GPIO_CTL0_GPIO_BASE_SOCKET_0,   // AddressMinimum
          T410_SYSTEM_GPIO_CTL0_GPIO_LIMIT_SOCKET_0,  // AddressMaximum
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
            T410_SYSTEM_GPIO_CTL0_INTR0_SOCKET_0,
            T410_SYSTEM_GPIO_CTL0_INTR1_SOCKET_0,
            T410_SYSTEM_GPIO_CTL0_INTR2_SOCKET_0,
            T410_SYSTEM_GPIO_CTL0_INTR3_SOCKET_0,
            T410_SYSTEM_GPIO_CTL0_INTR4_SOCKET_0,
            T410_SYSTEM_GPIO_CTL0_INTR5_SOCKET_0,
            T410_SYSTEM_GPIO_CTL0_INTR6_SOCKET_0,
            T410_SYSTEM_GPIO_CTL0_INTR7_SOCKET_0,
            T410_SYSTEM_GPIO_CTL1_INTR0_SOCKET_0,
            T410_SYSTEM_GPIO_CTL1_INTR1_SOCKET_0,
            T410_SYSTEM_GPIO_CTL1_INTR2_SOCKET_0,
            T410_SYSTEM_GPIO_CTL1_INTR3_SOCKET_0,
            T410_SYSTEM_GPIO_CTL1_INTR4_SOCKET_0,
            T410_SYSTEM_GPIO_CTL1_INTR5_SOCKET_0,
            T410_SYSTEM_GPIO_CTL1_INTR6_SOCKET_0,
            T410_SYSTEM_GPIO_CTL1_INTR7_SOCKET_0,
            T410_SYSTEM_GPIO_CTL2_INTR0_SOCKET_0,
            T410_SYSTEM_GPIO_CTL2_INTR1_SOCKET_0,
            T410_SYSTEM_GPIO_CTL2_INTR2_SOCKET_0,
            T410_SYSTEM_GPIO_CTL2_INTR3_SOCKET_0,
            T410_SYSTEM_GPIO_CTL2_INTR4_SOCKET_0,
            T410_SYSTEM_GPIO_CTL2_INTR5_SOCKET_0,
            T410_SYSTEM_GPIO_CTL2_INTR6_SOCKET_0,
            T410_SYSTEM_GPIO_CTL2_INTR7_SOCKET_0
        } // Interrupt
      }) // Name
      Name (_AEI, ResourceTemplate () {
        GpioInt (
          Edge,
          ActiveLow,
          ExclusiveAndWake,
          PullDefault,
          ,
          "\\\_SB.IOS0"
          ) {
            70
        }
      })
      Method (_EVT, 1) {
        Switch (Arg0) {
          Case (70) {
            If (LEqual (\_SB.PLAT, 0x0)) {
              Notify (\_SB, 0x81)
            }
          }
        }
      }
    }

    //---------------------------------------------------------------------
    // I2C2 Device
    //---------------------------------------------------------------------
    Device (I202) {
      Name (_HID, "NVDA2017")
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
          T410_I2C2_BASE_SOCKET_0,    // AddressMinimum
          T410_I2C2_LIMIT_SOCKET_0,   // AddressMaximum
          0x0,                        // AddressTranslation
          T410_I2C2_SIZE              // RangeLength
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive           // Shared
        ) {
          T410_I2C2_INTR_SOCKET_0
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
        If (LEqual (\_SB.PLAT, 0x0)) {
          Return (0xF)
        } Else {
          Return (0x0)
        }
      }
    }

    //---------------------------------------------------------------------
    // I2C3 Device
    //---------------------------------------------------------------------
    Device (I203) {
      Name (_HID, "NVDA2017")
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
          T410_I2C3_BASE_SOCKET_0,    // AddressMinimum
          T410_I2C3_LIMIT_SOCKET_0,   // AddressMaximum
          0x0,                        // AddressTranslation
          T410_I2C3_SIZE              // RangeLength
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive           // Shared
        ) {
          T410_I2C3_INTR_SOCKET_0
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
        If (LEqual (\_SB.PLAT, 0x0)) {
          Return (0xF)
        } Else {
          Return (0x0)
        }
      }
    }

    //---------------------------------------------------------------------
    // System SMMU CMDQV Device
    //---------------------------------------------------------------------
    Device (SQ00) {
      Name (_HID, "NVDA200C")
      Name (_UID, 0xFFFFFFFF)
      Name (_CCA, 1)

      Name (_CRS, ResourceTemplate() {
        QWordMemory (ResourceConsumer, , MinFixed, MaxFixed, Cacheable, ReadWrite,
                     0x0,                              // Granularity
                     0xfe1506000000,                   // Range Minimum
                     0xfe150682ffff,                   // Range Maximum
                     0x0,                              // Translation Offset
                     0x830000                          // Length
                     )
        Interrupt (ResourceConsumer, Edge, ActiveHigh, Exclusive) { 276 }
      })
    }

    //-------------------------------------------------------------
    // _OSC(): Operating System Capabilities
    //   Arg0 - UUID (Buffer)
    //   Arg1 - Revision ID (Integer): 1
    //   Arg2 - Count of Entries in Arg3 (Integer): 2
    //   Arg3 - DWORD capabilities (Buffer):
    //     First DWORD  (DWD1): status
    //     Second DWORD (DWD2): capabilities bitmap
    //-------------------------------------------------------------
    /* _OSC: Operating System Capabilities */
    Method (_OSC, 4, Serialized) {
      CreateDWordField (Arg3, 0x00, STS0)
      CreateDWordField (Arg3, 0x04, CAP0)

      /* Platform-wide Capabilities */
      If (LEqual (Arg0, ToUUID("0811b06e-4a27-44f9-8d60-3cbbc22e7b48"))) {
        /* OSC rev 1 supported, for other version, return failure */
        If (LEqual (Arg1, One)) {
          And (STS0, Not (OSC_STS_MASK), STS0)

          If (And (CAP0, OSC_CAP_OS_INITIATED_LPI)) {
            /* OS initiated LPI not supported */
            And (CAP0, Not (OSC_CAP_OS_INITIATED_LPI), CAP0)
            Or (STS0, OSC_STS_CAPABILITY_MASKED, STS0)
          }
          Or (CAP0, 0x10, CAP0) // Bit [4] - APEI Support
        } Else {
          And (STS0, Not (OSC_STS_MASK), STS0)
          Or (STS0, Or (OSC_STS_FAILURE, OSC_STS_UNRECOGNIZED_REV), STS0)
        }
      } ElseIf (LEqual (Arg0, ToUUID("ED855E0C-6C90-47BF-A62A-26DE0FC5AD5C"))) {
        // WHEA UUID for APEI
        Or (CAP0, 0x10, CAP0) // Bit [4] - APEI Support
      } Else {
        And (STS0, Not (OSC_STS_MASK), STS0)
        Or (STS0, Or (OSC_STS_FAILURE, OSC_STS_UNRECOGNIZED_UUID), STS0)
      }

      Return (Arg3)
    }

    //
    // CPER parser virtual device.
    //
    Device (CPER) {
      External(\_SB.PRMT, DeviceObj)
      External(\_SB.PRMT.RUNS, MethodObj)
      External(\_SB.PRMT.ULCK, MethodObj)
      External(\_SB.PRMT.LCKH, MethodObj)
      //
      // vendor-specific for CPER log collection
      Name (_HID, "NVDA2012")
      Name (_UID, 0)

      //
      // PRM cper parser handler guid
      // Below GUID must be consistent with PRM firmware handler.
      // {0xad16d36e, 0x1933, 0x480e, {0x9b, 0x52, 0xd1, 0x7d, 0xe5, 0xb4, 0xe6, 0x32}}
      Name (PCPG, ToUUID("AD16D36E-1933-480E-9B52-D17DE5B4E632"))

      //
      // _DSM - Device Specific Method
      //
      // Arg0   Function UUID
      // Arg1   Revision ID
      // Arg2   Command value
      // Arg3   Package containing function-specific parameters
      Method (_DSM, 4, Serialized) {
        If (LEqual (Arg0, PCPG)) {
          // Check for Revision ID
          If (Arg1 >= 0) {
            Switch (ToInteger (Arg2)) {
              // 0x0 - run the PRM service associated with the GUID parameter
              case (0x0) {
                //
                // Invoke PRM handler, if \_SB.PRMT.RUNS is available.
                If (CondRefOf (\_SB.PRMT.RUNS)) {
                  Store (\_SB.PRMT.RUNS(PCPG), Local0)
                  Return (Local0)
                }
                Return (0xFF)
              }
              // 0x1 - start a sequence of PRM calls
              case (0x1) {
                //
                // Invoke PRM handler, if \_SB.PRMT.ULCK is available.
                If (CondRefOf (\_SB.PRMT.ULCK)) {
                  Store (\_SB.PRMT.ULCK(PCPG), Local0)
                  Return (Local0)
                }
                Return (0xFF)
              }
              // 0x2 - terminate a sequence of PRM calls
              case (0x2) {
                //
                // Invoke PRM handler, if \_SB.PRMT.LCKH is available.
                If (CondRefOf (\_SB.PRMT.LCKH)) {
                  Store (\_SB.PRMT.LCKH(PCPG), Local0)
                  Return (Local0)
                }
                Return (0xFF)
              }

              default {
                Return (0xFF)
              }
            }
          }
        }
      }
    }

    // ---------------------------------------------------------------------
    // SoC HWPM - HW Performance Monitoring
    //---------------------------------------------------------------------
    Device(HWP0)
    {
      Name (_HID, "NVDA3006")
      Name (_UID, 0)
      Name (_CCA, 1)

      Name(_CRS, ResourceTemplate() {

        QWordMemory (
          ,                                              // ResourceUsage
          ,                                              // Decode
          ,                                              // IsMinFixed
          ,                                              // IsMaxFixed
          ,                                              // Cacheable
          ReadWrite,                                     // ReadAndWrite
          0x0,                                           // AddressGranularity
          T410_COMPUTE_0_RPG_PM_NVTHERM_BASE_SOCKET_0,   // AddressMinimum
          T410_COMPUTE_0_RPG_PM_NVTHERM_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                             // AddressTranslation
          T410_COMPUTE_0_RPG_PM_NVTHERM_SIZE,            // RangeLength
          ,                                              // ResourceSourceIndex
          ,                                              // ResourceSource
          ,                                              // DescriptorName
          ,                                              // MemoryRangeType
                                                         // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_COMPUTE_0_RTR_BASE_SOCKET_0,   // AddressMinimum
          T410_COMPUTE_0_RTR_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_COMPUTE_0_RTR_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE2_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE2_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE2_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE3_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE3_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE3_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE4_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE4_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE4_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE5_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE5_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE5_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE6_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE6_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE6_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE7_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE7_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE7_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE8_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE8_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE8_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE9_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE9_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE9_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE10_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE10_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE10_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE11_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE11_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE11_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE12_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE12_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE12_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE13_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE13_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE13_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE14_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE14_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE14_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE15_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE15_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE15_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE16_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE16_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE16_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE17_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE17_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE17_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE18_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE18_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE18_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE19_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE19_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE19_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE20_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE20_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE20_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE21_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE21_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE21_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE22_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE22_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE22_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE23_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE23_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE23_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE24_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE24_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE24_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE25_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE25_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE25_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE26_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE26_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE26_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE27_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE27_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE27_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE28_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE28_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE28_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE29_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE29_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE29_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE30_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE30_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE30_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE31_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE31_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE31_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE32_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE32_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE32_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE33_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE33_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE33_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE34_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE34_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE34_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE35_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE35_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE35_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE36_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE36_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE36_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE37_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE37_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE37_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE38_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE38_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE38_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE39_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE39_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE39_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE40_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE40_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE40_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE41_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE41_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE41_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE42_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE42_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE42_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE43_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE43_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE43_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE44_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE44_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE44_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE45_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE45_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE45_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE46_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE46_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE46_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE47_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE47_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE47_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE48_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE48_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE48_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE49_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE49_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE49_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE50_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE50_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE50_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE51_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE51_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE51_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE52_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE52_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE52_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE53_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE53_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE53_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE54_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE54_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE54_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE55_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE55_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE55_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE56_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE56_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE56_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE57_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE57_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE57_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE58_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE58_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE58_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE59_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE59_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE59_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE60_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE60_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE60_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE61_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE61_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE61_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE62_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE62_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE62_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE63_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE63_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE63_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE64_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE64_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE64_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE65_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE65_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE65_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE66_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE66_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE66_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE67_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE67_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE67_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE68_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE68_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE68_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE69_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE69_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE69_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE70_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE70_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE70_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE71_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE71_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE71_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE72_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE72_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE72_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE73_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE73_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE73_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE74_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE74_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE74_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE75_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE75_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE75_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE76_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE76_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE76_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE77_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE77_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE77_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE78_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE78_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE78_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE79_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE79_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE79_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE80_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE80_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE80_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE81_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE81_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE81_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE82_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE82_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE82_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE83_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE83_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE83_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE84_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE84_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE84_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE85_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE85_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE85_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE86_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE86_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE86_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE87_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE87_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE87_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE88_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE88_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE88_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE89_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE89_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE89_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE90_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE90_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE90_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE91_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE91_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE91_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE92_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE92_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE92_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE93_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE93_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE93_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE94_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE94_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE94_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE95_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE95_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE95_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE96_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE96_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE96_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CORE97_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CORE97_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CORE97_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN0_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN0_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN0_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN1_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN1_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN1_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN2_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN2_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN2_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN3_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN3_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN3_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN4_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN4_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN4_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN5_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN5_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN5_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN6_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN6_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN6_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN7_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN7_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN7_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN8_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN8_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN8_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN9_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN9_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN9_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN10_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN10_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN10_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN11_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN11_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN11_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN12_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN12_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN12_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN13_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN13_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN13_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN14_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN14_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN14_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN15_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN15_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN15_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN16_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN16_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN16_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN17_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN17_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN17_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN18_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN18_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN18_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN19_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN19_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN19_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN20_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN20_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN20_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN21_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN21_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN21_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN22_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN22_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN22_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN23_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN23_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN23_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN24_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN24_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN24_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN25_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN25_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN25_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN26_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN26_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN26_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN27_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN27_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN27_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN28_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN28_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN28_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN29_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN29_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN29_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN30_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN30_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN30_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN31_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN31_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN31_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN32_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN32_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN32_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN33_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN33_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN33_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN34_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN34_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN34_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN35_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN35_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN35_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN36_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN36_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN36_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN37_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN37_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN37_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN38_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN38_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN38_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN39_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN39_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN39_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN40_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN40_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN40_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN41_0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN41_0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN41_0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
  QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN0_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN0_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN0_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN1_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN1_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN1_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN2_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN2_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN2_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN3_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN3_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN3_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN4_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN4_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN4_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN5_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN5_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN5_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN6_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN6_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN6_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN7_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN7_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN7_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN8_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN8_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN8_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN9_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN9_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN9_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN10_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN10_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN10_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN11_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN11_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN11_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN12_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN12_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN12_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN13_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN13_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN13_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN14_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN14_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN14_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN15_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN15_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN15_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN16_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN16_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN16_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN17_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN17_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN17_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN18_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN18_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN18_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN19_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN19_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN19_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN20_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN20_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN20_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN21_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN21_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN21_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN22_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN22_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN22_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN23_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN23_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN23_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN24_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN24_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN24_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN25_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN25_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN25_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN26_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN26_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN26_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN27_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN27_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN27_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN28_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN28_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN28_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN29_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN29_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN29_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN30_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN30_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN30_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN31_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN31_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN31_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN32_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN32_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN32_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN33_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN33_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN33_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN34_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN34_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN34_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN35_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN35_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN35_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN36_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN36_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN36_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN37_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN37_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN37_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN38_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN38_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN38_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN39_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN39_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN39_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN40_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN40_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN40_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSN41_1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSN41_1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSN41_1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSNH0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSNH0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSNH0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSNH1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSNH1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSNH1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSNH2_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSNH2_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSNH2_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSNH3_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSNH3_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSNH3_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSNH4_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSNH4_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSNH4_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSNH5_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSNH5_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSNH5_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_CSNH6_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_CSNH6_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_CSNH6_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_GRS0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_GRS0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_GRS0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_GRS1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_GRS1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_GRS1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_GRS2_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_GRS2_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_GRS2_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_GRS3_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_GRS3_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_GRS3_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LLIC0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LLIC0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LLIC0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LLIC1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LLIC1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LLIC1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LLIC2_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LLIC2_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LLIC2_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LLIC3_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LLIC3_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LLIC3_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LLIC4_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LLIC4_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LLIC4_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LLIC5_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LLIC5_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LLIC5_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LLIC6_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LLIC6_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LLIC6_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LLIC7_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LLIC7_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LLIC7_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LPIC0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LPIC0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LPIC0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LPIC1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LPIC1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LPIC1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LPIC2_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LPIC2_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LPIC2_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LPIC3_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LPIC3_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LPIC3_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_MEM_0_C2C_LLIM0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_MEM_0_C2C_LLIM0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_MEM_0_C2C_LLIM0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_MEM_0_C2C_LLIM1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_MEM_0_C2C_LLIM1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_MEM_0_C2C_LLIM1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_MEM_0_RTR_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_MEM_0_RTR_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_MEM_0_RTR_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_MEM_1_C2C_LLIM0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_MEM_1_C2C_LLIM0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_MEM_1_C2C_LLIM0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_MEM_1_C2C_LLIM1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_MEM_1_C2C_LLIM1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_MEM_1_C2C_LLIM1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_MEM_1_RTR_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_MEM_1_RTR_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_MEM_1_RTR_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_MEM_2_C2C_LLIM0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_MEM_2_C2C_LLIM0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_MEM_2_C2C_LLIM0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_MEM_2_C2C_LLIM1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_MEM_2_C2C_LLIM1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_MEM_2_C2C_LLIM1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_MEM_2_RTR_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_MEM_2_RTR_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_MEM_2_RTR_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_MEM_3_C2C_LLIM0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_MEM_3_C2C_LLIM0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_MEM_3_C2C_LLIM0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_MEM_3_C2C_LLIM1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_MEM_3_C2C_LLIM1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_MEM_3_C2C_LLIM1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_MEM_3_RTR_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_MEM_3_RTR_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_MEM_3_RTR_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CORE0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CORE0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CORE0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CORE1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CORE1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CORE1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CORE2_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CORE2_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CORE2_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CORE3_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CORE3_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CORE3_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CORE4_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CORE4_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CORE4_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CORE5_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CORE5_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CORE5_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CXLB0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CXLB0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CXLB0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CXLB1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CXLB1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CXLB1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CXLB2_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CXLB2_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CXLB2_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CXLB3_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CXLB3_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CXLB3_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CXLB4_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CXLB4_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CXLB4_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_PCIE_CXLB5_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_PCIE_CXLB5_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_PCIE_CXLB5_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LPIS0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LPIS0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LPIS0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LPIS1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LPIS1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LPIS1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LPIS2_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LPIS2_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LPIS2_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_LPIS3_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_LPIS3_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_LPIS3_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_UPHY0_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_UPHY0_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_UPHY0_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_UPHY1_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_UPHY1_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_UPHY1_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_UPHY2_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_UPHY2_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_UPHY2_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_UPHY3_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_UPHY3_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_UPHY3_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_UPHY4_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_UPHY4_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_UPHY4_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_RPG_PM_C2C_UPHY5_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_RPG_PM_C2C_UPHY5_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_RPG_PM_C2C_UPHY5_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_SYS_RPG_PM_HWPM_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_SYS_RPG_PM_HWPM_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_SYS_RPG_PM_HWPM_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_SYS_PMA_BASE_SOCKET_0,   // AddressMinimum
          T410_MAP_SYS_PMA_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_SYS_PMA_SIZE,            // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MAP_SYS_RTR_BASE_SOCKET_0,     // AddressMinimum
          T410_MAP_SYS_RTR_BASE_LIMIT_SOCKET_0,  // AddressMaximum
          0,                                  // AddressTranslation
          T410_MAP_SYS_RTR_SIZE,              // RangeLength
          ,                                   // ResourceSourceIndex
          ,                                   // ResourceSource
          ,                                   // DescriptorName
          ,                                   // MemoryRangeType
                                              // TranslationType
        )
      })

      // _STA(): Report device status (0xF: Present, 0x0: Absent)
      Method (_STA) {
        Return (0xF)
      }
    }

    //---------------------------------------------------------------------
    // GED to receive RAS events
    //---------------------------------------------------------------------
    Device(GED0)
    {
      Name(_HID, "ACPI0013") /* Generic Event Device */
      Name(_UID, 0)

      Name (_CRS, ResourceTemplate () {
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) {
          T410_SW_IO4_INTR
        }
      })

      OperationRegion (LIC4, SystemMemory, T410_SW_IO4_BASE, T410_SW_IO4_SIZE)
      Field (LIC4, DWordAcc, NoLock, Preserve)
      {
        STAT, 32,
        SET, 32,
        CLR, 32,
        RSVD, 32,
        DALO, 32,
        DAHI, 32,
      }

      Method (_INI)
      {
        Store (0x1, CLR)
      }

      Method (_EVT, 1) {
        Switch(Arg0) {
          Case(T410_SW_IO4_INTR) {
            Store (0x1, CLR)
            Notify (\_SB.RASD, 0x80)
          }
        }
      }

      Method (_STA) {
        Return (0xF)
      }
    }

    // ---------------------------------------------------------------------
    // GED for PCIe DPC
    // ---------------------------------------------------------------------
    Device (GED1)
    {
      Name (_HID, "ACPI0013") /* Generic Event Device */
      Name (_UID, 1)

      // Names of the PCIe SSDT nods have the following format
      // Pxyz where x=Socket ID, y=Controller ID, z=Rootport ID

      // Socket-0, SegmentCtlr-0, Rp:0~7
      External (\_SB.P000.RP00)
      External (\_SB.P001.RP00)
      External (\_SB.P002.RP00)
      External (\_SB.P003.RP00)
      External (\_SB.P004.RP00)
      External (\_SB.P005.RP00)
      External (\_SB.P006.RP00)
      External (\_SB.P007.RP00)

      // Socket-0, SegmentCtlr-1, Rp:0~7
      External (\_SB.P010.RP00)
      External (\_SB.P011.RP00)
      External (\_SB.P012.RP00)
      External (\_SB.P013.RP00)
      External (\_SB.P014.RP00)
      External (\_SB.P015.RP00)
      External (\_SB.P016.RP00)
      External (\_SB.P017.RP00)

      // Socket-0, SegmentCtlr-2, Rp:0~7
      External (\_SB.P020.RP00)
      External (\_SB.P021.RP00)
      External (\_SB.P022.RP00)
      External (\_SB.P023.RP00)
      External (\_SB.P024.RP00)
      External (\_SB.P025.RP00)
      External (\_SB.P026.RP00)
      External (\_SB.P027.RP00)

      // Socket-0, SegmentCtlr-3, Rp:0~7
      External (\_SB.P030.RP00)
      External (\_SB.P031.RP00)
      External (\_SB.P032.RP00)
      External (\_SB.P033.RP00)
      External (\_SB.P034.RP00)
      External (\_SB.P035.RP00)
      External (\_SB.P036.RP00)
      External (\_SB.P037.RP00)

      // Socket-0, SegmentCtlr-4, Rp:0~7
      External (\_SB.P040.RP00)
      External (\_SB.P041.RP00)
      External (\_SB.P042.RP00)
      External (\_SB.P043.RP00)
      External (\_SB.P044.RP00)
      External (\_SB.P045.RP00)
      External (\_SB.P046.RP00)
      External (\_SB.P047.RP00)

      // Socket-0, SegmentCtlr-5, Rp:0~7
      External (\_SB.P050.RP00)
      External (\_SB.P051.RP00)
      External (\_SB.P052.RP00)
      External (\_SB.P053.RP00)
      External (\_SB.P054.RP00)
      External (\_SB.P055.RP00)
      External (\_SB.P056.RP00)
      External (\_SB.P057.RP00)

      // Socket-1, SegmentCtlr-0, Rp:0~7
      External (\_SB.P100.RP00)
      External (\_SB.P101.RP00)
      External (\_SB.P102.RP00)
      External (\_SB.P103.RP00)
      External (\_SB.P104.RP00)
      External (\_SB.P105.RP00)
      External (\_SB.P106.RP00)
      External (\_SB.P107.RP00)

      // Socket-1, SegmentCtlr-1, Rp:0~7
      External (\_SB.P110.RP00)
      External (\_SB.P111.RP00)
      External (\_SB.P112.RP00)
      External (\_SB.P113.RP00)
      External (\_SB.P114.RP00)
      External (\_SB.P115.RP00)
      External (\_SB.P116.RP00)
      External (\_SB.P117.RP00)

      // Socket-1, SegmentCtlr-2, Rp:0~7
      External (\_SB.P120.RP00)
      External (\_SB.P121.RP00)
      External (\_SB.P122.RP00)
      External (\_SB.P123.RP00)
      External (\_SB.P124.RP00)
      External (\_SB.P125.RP00)
      External (\_SB.P126.RP00)
      External (\_SB.P127.RP00)

      // Socket-1, SegmentCtlr-3, Rp:0~7
      External (\_SB.P130.RP00)
      External (\_SB.P131.RP00)
      External (\_SB.P132.RP00)
      External (\_SB.P133.RP00)
      External (\_SB.P134.RP00)
      External (\_SB.P135.RP00)
      External (\_SB.P136.RP00)
      External (\_SB.P137.RP00)

      // Socket-1, SegmentCtlr-4, Rp:0~7
      External (\_SB.P140.RP00)
      External (\_SB.P141.RP00)
      External (\_SB.P142.RP00)
      External (\_SB.P143.RP00)
      External (\_SB.P144.RP00)
      External (\_SB.P145.RP00)
      External (\_SB.P146.RP00)
      External (\_SB.P147.RP00)

      // Socket-1, SegmentCtlr-5, Rp:0~7
      External (\_SB.P150.RP00)
      External (\_SB.P151.RP00)
      External (\_SB.P152.RP00)
      External (\_SB.P153.RP00)
      External (\_SB.P154.RP00)
      External (\_SB.P155.RP00)
      External (\_SB.P156.RP00)
      External (\_SB.P157.RP00)

      // The "SMR1" named object in the OperationRegion would be patched
      // by UEFI to have the correct address of the NS shared memory region.
      OperationRegion (SMR1, SystemMemory, 0xFFFFFFFFFFFFFFFF, 0x600)
      Field (SMR1, DWordAcc, NoLock, Preserve) {
        // D = IsInDPC
        // P = Package / Socket ID
        // S = Segment ID
        // E = Error Source

        // Package/Socket-0, SegmentCtlr-0
        D000, 32, P000, 32, S000, 32, E000, 32,
        D001, 32, P001, 32, S001, 32, E001, 32,
        D002, 32, P002, 32, S002, 32, E002, 32,
        D003, 32, P003, 32, S003, 32, E003, 32,
        D004, 32, P004, 32, S004, 32, E004, 32,
        D005, 32, P005, 32, S005, 32, E005, 32,
        D006, 32, P006, 32, S006, 32, E006, 32,
        D007, 32, P007, 32, S007, 32, E007, 32,

        // Package/Socket-0, SegmentCtlr-1
        D010, 32, P010, 32, S010, 32, E010, 32,
        D011, 32, P011, 32, S011, 32, E011, 32,
        D012, 32, P012, 32, S012, 32, E012, 32,
        D013, 32, P013, 32, S013, 32, E013, 32,
        D014, 32, P014, 32, S014, 32, E014, 32,
        D015, 32, P015, 32, S015, 32, E015, 32,
        D016, 32, P016, 32, S016, 32, E016, 32,
        D017, 32, P017, 32, S017, 32, E017, 32,

        // Package/Socket-0, SegmentCtlr-2
        D020, 32, P020, 32, S020, 32, E020, 32,
        D021, 32, P021, 32, S021, 32, E021, 32,
        D022, 32, P022, 32, S022, 32, E022, 32,
        D023, 32, P023, 32, S023, 32, E023, 32,
        D024, 32, P024, 32, S024, 32, E024, 32,
        D025, 32, P025, 32, S025, 32, E025, 32,
        D026, 32, P026, 32, S026, 32, E026, 32,
        D027, 32, P027, 32, S027, 32, E027, 32,

        // Package/Socket-0, SegmentCtlr-3
        D030, 32, P030, 32, S030, 32, E030, 32,
        D031, 32, P031, 32, S031, 32, E031, 32,
        D032, 32, P032, 32, S032, 32, E032, 32,
        D033, 32, P033, 32, S033, 32, E033, 32,
        D034, 32, P034, 32, S034, 32, E034, 32,
        D035, 32, P035, 32, S035, 32, E035, 32,
        D036, 32, P036, 32, S036, 32, E036, 32,
        D037, 32, P037, 32, S037, 32, E037, 32,

        // Package/Socket-0, SegmentCtlr-4
        D040, 32, P040, 32, S040, 32, E040, 32,
        D041, 32, P041, 32, S041, 32, E041, 32,
        D042, 32, P042, 32, S042, 32, E042, 32,
        D043, 32, P043, 32, S043, 32, E043, 32,
        D044, 32, P044, 32, S044, 32, E044, 32,
        D045, 32, P045, 32, S045, 32, E045, 32,
        D046, 32, P046, 32, S046, 32, E046, 32,
        D047, 32, P047, 32, S047, 32, E047, 32,

        // Package/Socket-0, SegmentCtlr-5
        D050, 32, P050, 32, S050, 32, E050, 32,
        D051, 32, P051, 32, S051, 32, E051, 32,
        D052, 32, P052, 32, S052, 32, E052, 32,
        D053, 32, P053, 32, S053, 32, E053, 32,
        D054, 32, P054, 32, S054, 32, E054, 32,
        D055, 32, P055, 32, S055, 32, E055, 32,
        D056, 32, P056, 32, S056, 32, E056, 32,
        D057, 32, P057, 32, S057, 32, E057, 32,

        // Package/Socket-1, SegmentCtlr-0
        D100, 32, P100, 32, S100, 32, E100, 32,
        D101, 32, P101, 32, S101, 32, E101, 32,
        D102, 32, P102, 32, S102, 32, E102, 32,
        D103, 32, P103, 32, S103, 32, E103, 32,
        D104, 32, P104, 32, S104, 32, E104, 32,
        D105, 32, P105, 32, S105, 32, E105, 32,
        D106, 32, P106, 32, S106, 32, E106, 32,
        D107, 32, P107, 32, S107, 32, E107, 32,

        // Package/Socket-1, SegmentCtlr-1
        D110, 32, P110, 32, S110, 32, E110, 32,
        D111, 32, P111, 32, S111, 32, E111, 32,
        D112, 32, P112, 32, S112, 32, E112, 32,
        D113, 32, P113, 32, S113, 32, E113, 32,
        D114, 32, P114, 32, S114, 32, E114, 32,
        D115, 32, P115, 32, S115, 32, E115, 32,
        D116, 32, P116, 32, S116, 32, E116, 32,
        D117, 32, P117, 32, S117, 32, E117, 32,

        // Package/Socket-1, SegmentCtlr-2
        D120, 32, P120, 32, S120, 32, E120, 32,
        D121, 32, P121, 32, S121, 32, E121, 32,
        D122, 32, P122, 32, S122, 32, E122, 32,
        D123, 32, P123, 32, S123, 32, E123, 32,
        D124, 32, P124, 32, S124, 32, E124, 32,
        D125, 32, P125, 32, S125, 32, E125, 32,
        D126, 32, P126, 32, S126, 32, E126, 32,
        D127, 32, P127, 32, S127, 32, E127, 32,

        // Package/Socket-1, SegmentCtlr-3
        D130, 32, P130, 32, S130, 32, E130, 32,
        D131, 32, P131, 32, S131, 32, E131, 32,
        D132, 32, P132, 32, S132, 32, E132, 32,
        D133, 32, P133, 32, S133, 32, E133, 32,
        D134, 32, P134, 32, S134, 32, E134, 32,
        D135, 32, P135, 32, S135, 32, E135, 32,
        D136, 32, P136, 32, S136, 32, E136, 32,
        D137, 32, P137, 32, S137, 32, E137, 32,

        // Package/Socket-1, SegmentCtlr-4
        D140, 32, P140, 32, S140, 32, E140, 32,
        D141, 32, P141, 32, S141, 32, E141, 32,
        D142, 32, P142, 32, S142, 32, E142, 32,
        D143, 32, P143, 32, S143, 32, E143, 32,
        D144, 32, P144, 32, S144, 32, E144, 32,
        D145, 32, P145, 32, S145, 32, E145, 32,
        D146, 32, P146, 32, S146, 32, E146, 32,
        D147, 32, P147, 32, S147, 32, E147, 32,

        // Package/Socket-1, SegmentCtlr-5
        D150, 32, P150, 32, S150, 32, E150, 32,
        D151, 32, P151, 32, S151, 32, E151, 32,
        D152, 32, P152, 32, S152, 32, E152, 32,
        D153, 32, P153, 32, S153, 32, E153, 32,
        D154, 32, P154, 32, S154, 32, E154, 32,
        D155, 32, P155, 32, S155, 32, E155, 32,
        D156, 32, P156, 32, S156, 32, E156, 32,
        D157, 32, P157, 32, S157, 32, E157, 32,
      }

      Name (
        _CRS,
          ResourceTemplate () {
            Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive) {
              T410_SW_IO5_INTR
            }
          }
      )

      OperationRegion (LIC5, SystemMemory, T410_SW_IO5_BASE, T410_SW_IO5_SIZE)
      Field (LIC5, DWordAcc, NoLock, Preserve) {
        STAT, 32,
        SET, 32,
        CLR, 32,
        RSVD, 32,
        DALO, 32,
        DAHI, 32,
      }

      Method (_EVT, 1) {
        Switch (Arg0) {
          Case (T410_SW_IO5_INTR) {
            // Socket-0, SegmentCtlr-0
            If (LEqual (D000, 0x1)) {
              Notify (\_SB.P000.RP00, 0xF)
            }
            If (LEqual (D001, 0x1)) {
              Notify (\_SB.P001.RP00, 0xF)
            }
            If (LEqual (D002, 0x1)) {
              Notify (\_SB.P002.RP00, 0xF)
            }
            If (LEqual (D003, 0x1)) {
              Notify (\_SB.P003.RP00, 0xF)
            }
            If (LEqual (D004, 0x1)) {
              Notify (\_SB.P004.RP00, 0xF)
            }
            If (LEqual (D005, 0x1)) {
              Notify (\_SB.P005.RP00, 0xF)
            }
            If (LEqual (D006, 0x1)) {
              Notify (\_SB.P006.RP00, 0xF)
            }
            If (LEqual (D007, 0x1)) {
              Notify (\_SB.P007.RP00, 0xF)
            }

            // Socket-0, SegmentCtlr-1
            If (LEqual (D010, 0x1)) {
              Notify (\_SB.P010.RP00, 0xF)
            }
            If (LEqual (D011, 0x1)) {
              Notify (\_SB.P011.RP00, 0xF)
            }
            If (LEqual (D012, 0x1)) {
              Notify (\_SB.P012.RP00, 0xF)
            }
            If (LEqual (D013, 0x1)) {
              Notify (\_SB.P013.RP00, 0xF)
            }
            If (LEqual (D014, 0x1)) {
              Notify (\_SB.P014.RP00, 0xF)
            }
            If (LEqual (D015, 0x1)) {
              Notify (\_SB.P015.RP00, 0xF)
            }
            If (LEqual (D016, 0x1)) {
              Notify (\_SB.P016.RP00, 0xF)
            }
            If (LEqual (D017, 0x1)) {
              Notify (\_SB.P017.RP00, 0xF)
            }

            // Socket-0, SegmentCtlr-2
            If (LEqual (D020, 0x1)) {
              Notify (\_SB.P020.RP00, 0xF)
            }
            If (LEqual (D021, 0x1)) {
              Notify (\_SB.P021.RP00, 0xF)
            }
            If (LEqual (D022, 0x1)) {
              Notify (\_SB.P022.RP00, 0xF)
            }
            If (LEqual (D023, 0x1)) {
              Notify (\_SB.P023.RP00, 0xF)
            }
            If (LEqual (D024, 0x1)) {
              Notify (\_SB.P024.RP00, 0xF)
            }
            If (LEqual (D025, 0x1)) {
              Notify (\_SB.P025.RP00, 0xF)
            }
            If (LEqual (D026, 0x1)) {
              Notify (\_SB.P026.RP00, 0xF)
            }
            If (LEqual (D027, 0x1)) {
              Notify (\_SB.P027.RP00, 0xF)
            }

            // Socket-0, SegmentCtlr-3
            If (LEqual (D030, 0x1)) {
              Notify (\_SB.P030.RP00, 0xF)
            }
            If (LEqual (D031, 0x1)) {
              Notify (\_SB.P031.RP00, 0xF)
            }
            If (LEqual (D032, 0x1)) {
              Notify (\_SB.P032.RP00, 0xF)
            }
            If (LEqual (D033, 0x1)) {
              Notify (\_SB.P033.RP00, 0xF)
            }
            If (LEqual (D034, 0x1)) {
              Notify (\_SB.P034.RP00, 0xF)
            }
            If (LEqual (D035, 0x1)) {
              Notify (\_SB.P035.RP00, 0xF)
            }
            If (LEqual (D036, 0x1)) {
              Notify (\_SB.P036.RP00, 0xF)
            }
            If (LEqual (D037, 0x1)) {
              Notify (\_SB.P037.RP00, 0xF)
            }

            // Socket-0, SegmentCtlr-4
            If (LEqual (D040, 0x1)) {
              Notify (\_SB.P040.RP00, 0xF)
            }
            If (LEqual (D041, 0x1)) {
              Notify (\_SB.P041.RP00, 0xF)
            }
            If (LEqual (D042, 0x1)) {
              Notify (\_SB.P042.RP00, 0xF)
            }
            If (LEqual (D043, 0x1)) {
              Notify (\_SB.P043.RP00, 0xF)
            }
            If (LEqual (D044, 0x1)) {
              Notify (\_SB.P044.RP00, 0xF)
            }
            If (LEqual (D045, 0x1)) {
              Notify (\_SB.P045.RP00, 0xF)
            }
            If (LEqual (D046, 0x1)) {
              Notify (\_SB.P046.RP00, 0xF)
            }
            If (LEqual (D047, 0x1)) {
              Notify (\_SB.P047.RP00, 0xF)
            }

            // Socket-0, SegmentCtlr-5
            If (LEqual (D050, 0x1)) {
              Notify (\_SB.P050.RP00, 0xF)
            }
            If (LEqual (D051, 0x1)) {
              Notify (\_SB.P051.RP00, 0xF)
            }
            If (LEqual (D052, 0x1)) {
              Notify (\_SB.P052.RP00, 0xF)
            }
            If (LEqual (D053, 0x1)) {
              Notify (\_SB.P053.RP00, 0xF)
            }
            If (LEqual (D054, 0x1)) {
              Notify (\_SB.P054.RP00, 0xF)
            }
            If (LEqual (D055, 0x1)) {
              Notify (\_SB.P055.RP00, 0xF)
            }
            If (LEqual (D056, 0x1)) {
              Notify (\_SB.P056.RP00, 0xF)
            }
            If (LEqual (D057, 0x1)) {
              Notify (\_SB.P057.RP00, 0xF)
            }

            // Socket-1, SegmentCtlr-0
            If (LEqual (D100, 0x1)) {
              Notify (\_SB.P100.RP00, 0xF)
            }
            If (LEqual (D101, 0x1)) {
              Notify (\_SB.P101.RP00, 0xF)
            }
            If (LEqual (D102, 0x1)) {
              Notify (\_SB.P102.RP00, 0xF)
            }
            If (LEqual (D103, 0x1)) {
              Notify (\_SB.P103.RP00, 0xF)
            }
            If (LEqual (D104, 0x1)) {
              Notify (\_SB.P104.RP00, 0xF)
            }
            If (LEqual (D105, 0x1)) {
              Notify (\_SB.P105.RP00, 0xF)
            }
            If (LEqual (D106, 0x1)) {
              Notify (\_SB.P106.RP00, 0xF)
            }
            If (LEqual (D107, 0x1)) {
              Notify (\_SB.P107.RP00, 0xF)
            }

            // Socket-1, SegmentCtlr-1
            If (LEqual (D110, 0x1)) {
              Notify (\_SB.P110.RP00, 0xF)
            }
            If (LEqual (D111, 0x1)) {
              Notify (\_SB.P111.RP00, 0xF)
            }
            If (LEqual (D112, 0x1)) {
              Notify (\_SB.P112.RP00, 0xF)
            }
            If (LEqual (D113, 0x1)) {
              Notify (\_SB.P113.RP00, 0xF)
            }
            If (LEqual (D114, 0x1)) {
              Notify (\_SB.P114.RP00, 0xF)
            }
            If (LEqual (D115, 0x1)) {
              Notify (\_SB.P115.RP00, 0xF)
            }
            If (LEqual (D116, 0x1)) {
              Notify (\_SB.P116.RP00, 0xF)
            }
            If (LEqual (D117, 0x1)) {
              Notify (\_SB.P117.RP00, 0xF)
            }

            // Socket-1, SegmentCtlr-2
            If (LEqual (D120, 0x1)) {
              Notify (\_SB.P120.RP00, 0xF)
            }
            If (LEqual (D121, 0x1)) {
              Notify (\_SB.P121.RP00, 0xF)
            }
            If (LEqual (D122, 0x1)) {
              Notify (\_SB.P122.RP00, 0xF)
            }
            If (LEqual (D123, 0x1)) {
              Notify (\_SB.P123.RP00, 0xF)
            }
            If (LEqual (D124, 0x1)) {
              Notify (\_SB.P124.RP00, 0xF)
            }
            If (LEqual (D125, 0x1)) {
              Notify (\_SB.P125.RP00, 0xF)
            }
            If (LEqual (D126, 0x1)) {
              Notify (\_SB.P126.RP00, 0xF)
            }
            If (LEqual (D127, 0x1)) {
              Notify (\_SB.P127.RP00, 0xF)
            }

            // Socket-1, SegmentCtlr-3
            If (LEqual (D130, 0x1)) {
              Notify (\_SB.P130.RP00, 0xF)
            }
            If (LEqual (D131, 0x1)) {
              Notify (\_SB.P131.RP00, 0xF)
            }
            If (LEqual (D132, 0x1)) {
              Notify (\_SB.P132.RP00, 0xF)
            }
            If (LEqual (D133, 0x1)) {
              Notify (\_SB.P133.RP00, 0xF)
            }
            If (LEqual (D134, 0x1)) {
              Notify (\_SB.P134.RP00, 0xF)
            }
            If (LEqual (D135, 0x1)) {
              Notify (\_SB.P135.RP00, 0xF)
            }
            If (LEqual (D136, 0x1)) {
              Notify (\_SB.P136.RP00, 0xF)
            }
            If (LEqual (D137, 0x1)) {
              Notify (\_SB.P137.RP00, 0xF)
            }

            // Socket-1, SegmentCtlr-4
            If (LEqual (D140, 0x1)) {
              Notify (\_SB.P140.RP00, 0xF)
            }
            If (LEqual (D141, 0x1)) {
              Notify (\_SB.P141.RP00, 0xF)
            }
            If (LEqual (D142, 0x1)) {
              Notify (\_SB.P142.RP00, 0xF)
            }
            If (LEqual (D143, 0x1)) {
              Notify (\_SB.P143.RP00, 0xF)
            }
            If (LEqual (D144, 0x1)) {
              Notify (\_SB.P144.RP00, 0xF)
            }
            If (LEqual (D145, 0x1)) {
              Notify (\_SB.P145.RP00, 0xF)
            }
            If (LEqual (D146, 0x1)) {
              Notify (\_SB.P146.RP00, 0xF)
            }
            If (LEqual (D147, 0x1)) {
              Notify (\_SB.P147.RP00, 0xF)
            }

            // Socket-1, SegmentCtlr-5
            If (LEqual (D150, 0x1)) {
              Notify (\_SB.P150.RP00, 0xF)
            }
            If (LEqual (D151, 0x1)) {
              Notify (\_SB.P151.RP00, 0xF)
            }
            If (LEqual (D152, 0x1)) {
              Notify (\_SB.P152.RP00, 0xF)
            }
            If (LEqual (D153, 0x1)) {
              Notify (\_SB.P153.RP00, 0xF)
            }
            If (LEqual (D154, 0x1)) {
              Notify (\_SB.P154.RP00, 0xF)
            }
            If (LEqual (D155, 0x1)) {
              Notify (\_SB.P155.RP00, 0xF)
            }
            If (LEqual (D156, 0x1)) {
              Notify (\_SB.P156.RP00, 0xF)
            }
            If (LEqual (D157, 0x1)) {
              Notify (\_SB.P157.RP00, 0xF)
            }

            Store (0x1, CLR)
           }
         }
       }
    }

    //---------------------------------------------------------------------
    // Standard error device
    //---------------------------------------------------------------------
    Device (\_SB.RASD)
    {
      Name (_HID, "PNP0C33") /* ACPI Error Device */
      Name (_UID, 0)

      Method (_STA) {
        Return (0xF)
      }
    }

    //---------------------------------------------------------------------
    // Compute EFUSE device
    //---------------------------------------------------------------------
    Device(FC00) {
      Name (_HID, "NVDA2030")
      Name (_UID, 0)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                  // ResourceUsage
          ,                                  // Decode
          ,                                  // IsMinFixed
          ,                                  // IsMaxFixed
          ,                                  // Cacheable
          ReadWrite,                         // ReadAndWrite
          0x0,                               // AddressGranularity
          T410_COMPUTE_FUSE_BASE_SOCKET_0,   // AddressMinimum
          T410_COMPUTE_FUSE_LIMIT_SOCKET_0,  // AddressMaximum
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
    Device(FS00) {
      Name (_HID, "NVDA2031")
      Name (_UID, 0)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                 // ResourceUsage
          ,                                 // Decode
          ,                                 // IsMinFixed
          ,                                 // IsMaxFixed
          ,                                 // Cacheable
          ReadWrite,                        // ReadAndWrite
          0x0,                              // AddressGranularity
          T410_SYSTEM_FUSE_BASE_SOCKET_0,   // AddressMinimum
          T410_SYSTEM_FUSE_LIMIT_SOCKET_0,  // AddressMaximum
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
    Device(FM00) {
      Name (_HID, "NVDA2032")
      Name (_UID, 0)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MEMORY_0_FUSE_BASE_SOCKET_0,   // AddressMinimum
          T410_MEMORY_0_FUSE_LIMIT_SOCKET_0,  // AddressMaximum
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
    Device(FM01) {
      Name (_HID, "NVDA2032")
      Name (_UID, 1)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MEMORY_1_FUSE_BASE_SOCKET_0,   // AddressMinimum
          T410_MEMORY_1_FUSE_LIMIT_SOCKET_0,  // AddressMaximum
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
    Device(FM02) {
      Name (_HID, "NVDA2032")
      Name (_UID, 2)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MEMORY_2_FUSE_BASE_SOCKET_0,   // AddressMinimum
          T410_MEMORY_2_FUSE_LIMIT_SOCKET_0,  // AddressMaximum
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
    Device(FM03) {
      Name (_HID, "NVDA2032")
      Name (_UID, 3)

      Name(_CRS, ResourceTemplate() {
        QWordMemory (
          ,                                   // ResourceUsage
          ,                                   // Decode
          ,                                   // IsMinFixed
          ,                                   // IsMaxFixed
          ,                                   // Cacheable
          ReadWrite,                          // ReadAndWrite
          0x0,                                // AddressGranularity
          T410_MEMORY_3_FUSE_BASE_SOCKET_0,   // AddressMinimum
          T410_MEMORY_3_FUSE_LIMIT_SOCKET_0,  // AddressMaximum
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

    Device (SSIF) {
      Name (_HID, "IPI0001")
      Name (_UID, 0)

      Name (_STR, Unicode("IPMI_SSIF"))

      // Return interface type
      Method (_IFT) {
        Return(0x04)
      }

      // Return the SSIF slave address
      Method (_ADR) {
        Return(0x10)
      }

      // Return interface specification version
      Method (_SRV) {
        Return(0x0200)
      }

      Method (_CRS) {
        If (LEqual (\_SB.SSBU, 2)) {
          Return (ResourceTemplate () {
                    I2cSerialBusV2 (
                      0x10,
                      ControllerInitiated,
                      400000,
                      AddressingMode7Bit,
                      "\\_SB.I202",
                      0,
                      ResourceConsumer
                    )
          })
        } Else {
          If (LEqual (\_SB.SSBU, 3)) {
            Return (ResourceTemplate () {
                      I2cSerialBusV2 (
                        0x10,
                        ControllerInitiated,
                        400000,
                        AddressingMode7Bit,
                        "\\_SB.I203",
                        0,
                        ResourceConsumer
                      )
            })
          } Else {
            Return (ResourceTemplate () {
            })
          }
        }
      }

      Method (_STA) {
        If (LOr (LEqual (\_SB.SSBU, 2), LEqual (\_SB.SSBU, 3))) {
          Return (0xF)
        } Else {
          Return (0x0)
        }
      }
    }

    //---------------------------------------------------------------------
    // QSPI0 Device
    //---------------------------------------------------------------------
    Device (QSP0)
    {
      Name (_HID, "NVDA1513")
      Name (_UID, 0)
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
          T410_QSPI0_BASE_SOCKET_0,   // AddressMinimum
          T410_QSPI0_LIMIT_SOCKET_0,  // AddressMaximum
          0x0,                        // AddressTranslation
          T410_QSPI0_SIZE             // RangeLength
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive           // Shared
        ) {
          T410_QSPI0_INTR_SOCKET_0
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
    Device (QSP1)
    {
      Name (_HID, "NVDA1513")
      Name (_UID, 1)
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
          T410_QSPI1_BASE_SOCKET_0,   // AddressMinimum
          T410_QSPI1_LIMIT_SOCKET_0,  // AddressMaximum
          0x0,                        // AddressTranslation
          T410_QSPI1_SIZE             // RangeLength
        ) // QWordMemory
        Interrupt (
          ResourceConsumer,   // ResourceUsage
          Level,              // EdgeLevel
          ActiveHigh,         // ActiveLevel
          Exclusive           // Shared
        ) {
          T410_QSPI1_INTR_SOCKET_0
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
  }
}
