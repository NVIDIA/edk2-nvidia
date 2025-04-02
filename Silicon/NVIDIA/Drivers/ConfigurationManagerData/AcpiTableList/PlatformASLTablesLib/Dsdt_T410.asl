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

DefinitionBlock ("dsdt_t410.aml", "DSDT", 2, "NVIDIA", "T410", 0x00000001)
{
  Scope(_SB)
  {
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
    // SMMU0_CMDQV @ 0xfe1506000000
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
  }
}
