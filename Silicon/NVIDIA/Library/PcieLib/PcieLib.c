/** @file

  Common routines for working with PCI & PCIE

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include "Uefi/UefiBaseType.h"
#include <IndustryStandard/Pci.h>

#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/PcieLib.h>
#include <Library/CxlLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/TimerLib.h>

#define PCIE_CONFIG_POLL_INTERVAL_US  (1000 * 100) // 0.1 seconds
#define US_TO_100NS(us)  ((us) * 10)
#define MS_TO_100NS(ms)  ((ms) * 1000 * 10)
#define S_TO_100NS(s)    ((s) * 1000 * 1000 * 10)

/**
  Poll an MMIO register. Returns when either the
  polling exit criteria is satisfied or after a defined duration.

  This function provides a standard way to poll a MMIO register. A MMIO
  read operation is performed at the MMIO address specified by Address for
  the width specified by Width.
  The result of this MMIO read operation is stored in Result. This MMIO
  read operation is repeated until either a timeout of Delay 100 ns units has
  expired, or (Result & Mask) is equal to Value.

  @param[in] Width     Width of the MMIO read operations, in bits. Valid values are 8, 16, 32, and 64.
  @param[in] Address   The base address of the MMIO read operations. The caller is
                       responsible for aligning Address if required.
  @param[in] Mask      Mask used for the polling criteria. Bytes above Width in
                       Mask are ignored. The bits in the bytes below Width
                       which are zero in Mask are ignored when polling the MMIO
                       address.
  @param[in] Value     The comparison value used for the polling exit criteria.
  @param[in] Delay     The number of 100 ns units to poll. Note that timer
                       available may be of poorer granularity.
  @param[out] Result   Pointer to the last value read from the MMIO location.

  @retval EFI_SUCCESS            The last data returned from the access matched
                                 the poll exit criteria.
  @retval EFI_INVALID_PARAMETER  Width is invalid.
  @retval EFI_INVALID_PARAMETER  Result is NULL.
  @retval EFI_TIMEOUT            Delay expired before a match occurred.
  @retval EFI_OUT_OF_RESOURCES   The request could not be completed due to a
                                 lack of resources.
**/
STATIC
EFI_STATUS
EFIAPI
PollMmio (
  IN  UINT8   Width,
  IN  UINT64  Address,
  IN  UINT64  Mask,
  IN  UINT64  Value,
  IN  UINT64  Delay,
  OUT VOID    *Result
  )
{
  UINT64  TotalDelay100ns = 0;

  if (Result == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  //
  // No matter what, always do a single poll.
  //

  do {
    switch (Width) {
      case 8:
        *(UINT8 *)Result = MmioRead8 (Address);
        if ((*(UINT8 *)Result & (UINT8)Mask) == (UINT8)Value) {
          return EFI_SUCCESS;
        }

        break;
      case 16:
        *(UINT16 *)Result = MmioRead16 (Address);
        if ((*(UINT16 *)Result & (UINT16)Mask) == (UINT16)Value) {
          return EFI_SUCCESS;
        }

        break;
      case 32:
        *(UINT32 *)Result = MmioRead32 (Address);
        if ((*(UINT32 *)Result & (UINT32)Mask) == (UINT32)Value) {
          return EFI_SUCCESS;
        }

        break;
      case 64:
        *(UINT64 *)Result = MmioRead64 (Address);
        if ((*(UINT64 *)Result & (UINT64)Mask) == (UINT64)Value) {
          return EFI_SUCCESS;
        }

        break;
      default:
        return EFI_INVALID_PARAMETER;
    }

    DEBUG ((DEBUG_VERBOSE, "%a: Result = 0x%lx, Mask = 0x%lx, Value = 0x%lx\n", __FUNCTION__, *(UINT64 *)Result, Mask, Value));
    DEBUG ((DEBUG_VERBOSE, "%a: Delay = %d, TotalDelay100ns = %d\n", __FUNCTION__, Delay, TotalDelay100ns));
    if (Delay == 0) {
      return EFI_SUCCESS;
    } else {
      if (TotalDelay100ns >= Delay) {
        return EFI_TIMEOUT;
      }

      MicroSecondDelay (PCIE_CONFIG_POLL_INTERVAL_US);
      TotalDelay100ns += US_TO_100NS (PCIE_CONFIG_POLL_INTERVAL_US);
    }
  } while (TRUE);

  ASSERT (FALSE && "Should be unreachable");
  return EFI_DEVICE_ERROR;
}

//
// Functions that deal with PCI
//

/**
  Read the PCI header type field.

  @param[in] PciIo        Pci Io Protocol.
  @param[out] HeaderType  The header type.

  @retval EFI_SUCCESS            The header type was read successfully.
  @retval EFI_INVALID_PARAMETER  PciIo or HeaderType is NULL.
  @retval Other                  The header type could not be read.

**/
EFI_STATUS
EFIAPI
PcieLibGetHeaderType (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT UINT8               *HeaderType
  )
{
  EFI_STATUS  Status;
  UINT8       PciHeaderType;

  if (PciIo == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (HeaderType == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  // Check if this is a device
  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint8,
                        PCI_HEADER_TYPE_OFFSET,
                        1,
                        &PciHeaderType
                        );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PCI Header Type read failed with error %r\n", __FUNCTION__, Status));
    return Status;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: PCI Header Type is 0x%x\n", __FUNCTION__, PciHeaderType));
  *HeaderType = PciHeaderType;
  return EFI_SUCCESS;
}

/**
  Check if the PCI header type matches the given type.

  @param[in] PciIo       Pci Io Protocol.
  @param[in] HeaderType  The header type to check for.

  @retval TRUE   Header is of the given type.
  @retval FALSE  Header is not of the given type, or could not be read.

**/
BOOLEAN
PcieLibIsHeaderType (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT8                HeaderType
  )
{
  EFI_STATUS  Status;
  UINT8       PciHeaderType;

  if (PciIo == NULL) {
    return FALSE;
  }

  // Check if this is a device
  Status = PcieLibGetHeaderType (PciIo, &PciHeaderType);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PCI Header Type read failed with error %r\n", __FUNCTION__, Status));
    return FALSE;
  }

  PciHeaderType &= HEADER_LAYOUT_CODE;
  if (PciHeaderType == HeaderType) {
    return TRUE;
  } else {
    return FALSE;
  }
}

/**
  Read the PCI header BARs.

  Pass in an array of 6 UINT64s to hold the BARs.
  Indexes into the array correspond to the BAR at 0x10, 0x14, 0x18, 0x1C, 0x20, 0x24.
  Each index will be populated with one of:
  - PCIE_UNUSED_BAR
  - The 32-bit BAR at that offset
  - The 64-bit BAR at that offset, with the next index populated with PCIE_UNUSED_BAR
    because that offset was used for the upper bits of the previous BAR.

  The IsIoBar buffer will be populated with TRUE if the BAR at that index is in IO space, FALSE otherwise.

  @param[in] PciIo     Pci Io Protocol.
  @param[in] MaxBars   On input, pointer to the number of BARs to read. On output,
                       the number of BARs read.
  @param[out] Bars     The Buffer to hold the BAR addresses.
  @param[out] IsIoBar  The Buffer to hold indicator for whether the BAR is in IO space.

  @retval EFI_SUCCESS            The bars were read successfully.
  @retval EFI_INVALID_PARAMETER  PciIo or (Bars and IsIoBar) are NULL.
  @retval Other                  The bars could not be read.

**/
EFI_STATUS
EFIAPI
PcieLibReadBars (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               *MaxBars,
  OUT UINT64              *Bars OPTIONAL,
  OUT BOOLEAN             *IsIoBar OPTIONAL
  )
{
  EFI_STATUS         Status;
  UINT32             BarIndex;
  PCIE_BAR_REGISTER  BarRegister;
  BOOLEAN            Is64BitBar;
  UINT32             LocalMaxBars;

  if ((PciIo == NULL) || (MaxBars == NULL) || ((Bars == NULL) && (IsIoBar == NULL))) {
    return EFI_INVALID_PARAMETER;
  }

  LocalMaxBars = MIN (*MaxBars, PcieLibIsHeaderType (PciIo, 0) ? PCIE_MAX_TYPE0_BARS : PCIE_MAX_TYPE1_BARS);

  // Read the Bars
  Is64BitBar = FALSE;
  for (BarIndex = 0; BarIndex < LocalMaxBars; BarIndex++) {
    Status = PciIo->Pci.Read (
                          PciIo,
                          EfiPciIoWidthUint32,
                          PCI_BASE_ADDRESSREG_OFFSET + sizeof (UINT32) * BarIndex,
                          1,
                          &BarRegister
                          );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: PCI BAR at index %u read failed with error %r\n", __FUNCTION__, BarIndex, Status));
      return Status;
    }

    DEBUG ((DEBUG_VERBOSE, "%a: PCI BAR at index %u: 0x%lx\n", __FUNCTION__, BarIndex, BarRegister.Uint32));

    if (Is64BitBar) {
      ASSERT (BarIndex > 0);
      if (Bars != NULL) {
        Bars[BarIndex-1] += ((UINT64)BarRegister.Uint32) << 32;
        Bars[BarIndex]    = PCIE_UNUSED_BAR;
      }

      if (IsIoBar != NULL) {
        IsIoBar[BarIndex] = IsIoBar[BarIndex-1];
      }

      Is64BitBar = FALSE;
    } else if (BarRegister.IoBits.IoSpaceIndicator == PCIE_BAR_SPACE_INDICATOR_IO) {
      // IO Bars are always 32 bit, and have IoSpaceIndicator set
      if (Bars != NULL) {
        Bars[BarIndex] = (UINT64)BarRegister.IoBits.Addr31_2 << PCIE_BAR_SPACE_IO_SHIFT;
      }

      if (IsIoBar != NULL) {
        IsIoBar[BarIndex] = TRUE;
      }
    } else if (BarRegister.MemBits.MemoryType == PCIE_BAR_MEMORY_TYPE_32BIT) {
      if (Bars != NULL) {
        Bars[BarIndex] = ((UINT64)BarRegister.MemBits.Addr31_4) << PCIE_BAR_SPACE_MEMORY_SHIFT;
      }

      if (IsIoBar != NULL) {
        IsIoBar[BarIndex] = FALSE;
      }
    } else if (BarRegister.MemBits.MemoryType == PCIE_BAR_MEMORY_TYPE_64BIT) {
      if (Bars != NULL) {
        Bars[BarIndex] = ((UINT64)BarRegister.MemBits.Addr31_4) << PCIE_BAR_SPACE_MEMORY_SHIFT;
      }

      if (IsIoBar != NULL) {
        IsIoBar[BarIndex] = FALSE;
      }

      Is64BitBar = TRUE;
    } else {
      DEBUG ((DEBUG_ERROR, "%a: Unknown PCIE BAR memory type %x at index %u\n", __FUNCTION__, BarRegister.MemBits.MemoryType, BarIndex));
      return EFI_DEVICE_ERROR;
    }
  }

  ASSERT (!Is64BitBar);

  for (BarIndex = 0; BarIndex < LocalMaxBars; BarIndex++) {
    if (Bars != NULL) {
      DEBUG ((DEBUG_VERBOSE, "%a: BAR %u: 0x%lx\n", __FUNCTION__, BarIndex, Bars[BarIndex]));
    }

    if (IsIoBar != NULL) {
      DEBUG ((DEBUG_VERBOSE, "%a: IsIoBar %u: %d\n", __FUNCTION__, BarIndex, IsIoBar[BarIndex]));
    }
  }

  *MaxBars = LocalMaxBars;
  return EFI_SUCCESS;
}

/**
  Read the PCI class code field into the supplied array.

  @param[in] PciIo   Pci Io Protocol.
  @param[out] Class  Pointer to the class code array to populate.

  @retval EFI_SUCCESS  The header type was read successfully.
  @retval Other        The header type could not be read.

**/
EFI_STATUS
EFIAPI
PcieLibGetClassCode (
  IN  EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT UINT8 (*Class)[3]
  )
{
  EFI_STATUS  Status;
  UINT8       ClassCode[3];

  // Read the PCIE Header Class Code
  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint8,
                        PCI_CLASSCODE_OFFSET,
                        sizeof (ClassCode),
                        ClassCode
                        );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to read PCIE Header Class Code: %r\n", __FUNCTION__, Status));
    return Status;
  }

  CopyMem (Class, ClassCode, sizeof (ClassCode));
  return EFI_SUCCESS;
}

/**
  Check if the PCI class code matches the given class code.

  @param[in] PciIo  Pci Io Protocol.
  @param[in] Class  Pointer to the class code array to check against.

  @retval TRUE   Class code matches.
  @retval FALSE  Class code does not match, could not be read, or an input is NULL.

**/
BOOLEAN
PcieLibIsClassCode (
  IN  EFI_PCI_IO_PROTOCOL  *PciIo,
  IN  CONST UINT8 (*Class)[3]
  )
{
  EFI_STATUS  Status;
  UINT8       ClassCode[3];

  if (PciIo == NULL) {
    return FALSE;
  }

  if (Class == NULL) {
    return FALSE;
  }

  // Read the PCIE Header Class Code
  Status = PcieLibGetClassCode (PciIo, &ClassCode);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get PCIE Header Class Code: %r\n", __FUNCTION__, Status));
    return FALSE;
  }

  DEBUG ((DEBUG_INFO, "%a: Checking PCIE Class Code: %02x:%02x:%02x\n", __FUNCTION__, ClassCode[2], ClassCode[1], ClassCode[0]));
  return (CompareMem (ClassCode, Class, sizeof (ClassCode)) == 0);
}

/**
 * Adapted from PciCommand.c
  Check if capability is supported.

  @param[in] PciIo  Pci Io Protocol

  @retval TRUE   Capability supported.
  @retval FALSE  Capability not supported or could not be read.

**/
BOOLEAN
PcieLibCapabilitySupport (
  IN EFI_PCI_IO_PROTOCOL  *PciIo
  )
{
  EFI_STATUS  Status;
  UINT8       Capability;

  if (PciIo == NULL) {
    return FALSE;
  }

  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint8,
                        PCI_PRIMARY_STATUS_OFFSET,
                        1,
                        &Capability
                        );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PCI Primary Status (Capability) read failed with error %r\n", __FUNCTION__, Status));
    return FALSE;
  }

  if ((Capability & EFI_PCI_STATUS_CAPABILITY) != 0) {
    return TRUE;
  }

  return FALSE;
}

/**
  Get the offset of the next PCI capability matching the given capability ID.

  When searching for multiple capabilities of the same ID, pass in the NextCap
  offset from the previous call as the starting offset.

  @param[in] PciIo      Pci Io Protocol.
  @param[in] CapId      The capability ID to locate.
  @param[inout] Offset  Starting offset on entry, found offset on success.
  @param[out] NextCap   Offset to the next capability.

  @retval EFI_SUCCESS            Successfully located capability register block.
  @retval EFI_UNSUPPORTED        Pci device does not support capability.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or Offset is NULL
  @retval EFI_NOT_FOUND          Pci device support but can not find capability register block.

**/
EFI_STATUS
PcieLibLocatePciCapability (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT8                CapId,
  IN OUT UINT8            *Offset,
  OUT UINT8               *NextCap OPTIONAL
  )
{
  EFI_STATUS              Status;
  UINT8                   CapabilityOffset;
  EFI_PCI_CAPABILITY_HDR  CapabilityEntry;

  if (PciIo == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (Offset == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (!PcieLibCapabilitySupport (PciIo)) {
    DEBUG ((DEBUG_ERROR, "%a: Capability not supported\n", __FUNCTION__));
    return EFI_UNSUPPORTED;
  }

  if (*Offset != 0) {
    CapabilityOffset = *Offset;
  } else {
    CapabilityOffset = 0;
    Status           = PciIo->Pci.Read (
                                    PciIo,
                                    EfiPciIoWidthUint8,
                                    PCI_CAPBILITY_POINTER_OFFSET,
                                    1,
                                    &CapabilityOffset
                                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: PCI Capability Pointer read failed with error %r\n", __FUNCTION__, Status));
      return Status;
    }
  }

  while ((CapabilityOffset >= 0x40) && ((CapabilityOffset & 0x03) == 0x00)) {
    PciIo->Pci.Read (
                 PciIo,
                 EfiPciIoWidthUint16,
                 CapabilityOffset,
                 1,
                 &CapabilityEntry
                 );

    if (CapabilityEntry.CapabilityID == CapId) {
      *Offset = CapabilityOffset;
      if (NextCap != NULL) {
        *NextCap = CapabilityEntry.NextItemPtr;
      }

      return EFI_SUCCESS;
    }

    /*
     * Certain PCI device may incorrectly have capability pointing to itself,
     * break to avoid dead loop.
     */
    if (CapabilityOffset == CapabilityEntry.NextItemPtr) {
      break;
    }

    CapabilityOffset = CapabilityEntry.NextItemPtr;
  }

  return EFI_NOT_FOUND;
}

/**
  Get the offset of the next PCI capability matching the given capability ID,
  using Cfg space MMIO rather than PciIo protocol.

  When searching for multiple capabilities of the same ID, pass in the NextCap
  offset from the previous call as the starting offset.

  @param[in] CfgBase    Config space base address.
  @param[in] CapId      The capability ID to locate.
  @param[inout] Offset  Starting offset on entry, found offset on success.
  @param[out] NextCap   Offset to the next capability.

  @retval EFI_SUCCESS            Successfully located capability register block.
  @retval EFI_UNSUPPORTED        Pci device does not support capability.
  @retval EFI_INVALID_PARAMETER  CfgBase is 0 or Offset is NULL
  @retval EFI_NOT_FOUND          Pci device support but can not find capability register block.

**/
EFI_STATUS
PcieLibLocatePciCapabilityViaConfig (
  IN UINT64     CfgBase,
  IN UINT8      CapId,
  IN OUT UINT8  *Offset,
  OUT UINT8     *NextCap OPTIONAL
  )
{
  UINT8  CapabilityOffset;
  volatile union {
    EFI_PCI_CAPABILITY_HDR    Entry;
    UINT16                    Entry16;
  } Capability;

  if (CfgBase == 0) {
    DEBUG ((DEBUG_ERROR, "%a: CfgBase is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Offset == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Offset is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: CfgBase 0x%lx, Offset 0x%x\n", __FUNCTION__, CfgBase, *Offset));
  if (*Offset != 0) {
    CapabilityOffset = *Offset;
  } else {
    CapabilityOffset = MmioRead16 (CfgBase + PCI_CAPBILITY_POINTER_OFFSET) & 0x00FF;
  }

  Capability.Entry16 = 0;
  while ((CapabilityOffset >= 0x40) && ((CapabilityOffset & 0x03) == 0x00)) {
    Capability.Entry16 = MmioRead16 (CfgBase + CapabilityOffset);
    DEBUG ((DEBUG_VERBOSE, "%a: Offset 0x%x Capability %02x: ID 0x%x Next 0x%x\n", __FUNCTION__, CapabilityOffset, Capability.Entry16, Capability.Entry.CapabilityID, Capability.Entry.NextItemPtr));

    if (Capability.Entry.CapabilityID == CapId) {
      *Offset = CapabilityOffset;
      if (NextCap != NULL) {
        *NextCap = Capability.Entry.NextItemPtr;
      }

      return EFI_SUCCESS;
    }

    /*
     * Certain PCI device may incorrectly have capability pointing to itself,
     * break to avoid dead loop.
     */
    if (CapabilityOffset == Capability.Entry.NextItemPtr) {
      break;
    }

    CapabilityOffset = Capability.Entry.NextItemPtr;
  }

  return EFI_NOT_FOUND;
}

/**
  Get the offset of the next PCI Express Extended Capability matching the given capability ID,
  using Cfg space MMIO rather than PciIo protocol.

  This function follows the same pattern as PcieLibLocatePciExpressCapability
  but works directly with config base address instead of PciIo protocol.

  @param[in] CfgBase    Config space base address.
  @param[in] CapId      Extended capability ID to locate.
  @param[inout] Offset  Starting offset on entry, found offset on success.

  @retval EFI_SUCCESS            Successfully located capability register block.
  @retval EFI_INVALID_PARAMETER  CfgBase is 0 or Offset is NULL.
  @retval EFI_NOT_FOUND          Capability not found.

**/
EFI_STATUS
PcieLibLocatePciExpressCapabilityViaConfig (
  IN     UINT64  CfgBase,
  IN     UINT16  CapId,
  IN OUT UINT32  *Offset
  )
{
  UINT32  CapabilityOffset;
  volatile union {
    PCI_EXPRESS_EXTENDED_CAPABILITIES_HEADER    Entry;
    UINT32                                      Uint32;
  } CapabilityEntry;

  if ((CfgBase == 0) || (Offset == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (*Offset != 0) {
    CapabilityOffset = *Offset;
  } else {
    CapabilityOffset = EFI_PCIE_CAPABILITY_BASE_OFFSET;
  }

  while (CapabilityOffset != 0) {
    // Mask it to DWORD alignment per PCI spec
    CapabilityOffset      &= 0xFFC;
    CapabilityEntry.Uint32 = MmioRead32 (CfgBase + CapabilityOffset);

    if (CapabilityEntry.Uint32 == MAX_UINT32) {
      break;
    }

    if (CapabilityEntry.Entry.CapabilityId == CapId) {
      *Offset = CapabilityOffset;
      return EFI_SUCCESS;
    }

    CapabilityOffset = CapabilityEntry.Entry.NextCapabilityOffset;
  }

  return EFI_NOT_FOUND;
}

/**
  Get the Device Port Type of the Pcie device.

  @param[in] PciIo            Pci Io Protocol.
  @param[out] DevicePortType  The Device Port Type.

  @retval EFI_SUCCESS            Successfully read Device Port Type.
  @retval EFI_UNSUPPORTED        Pci device does not support capability.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or DevicePortType is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
PcieLibGetDevicePortType (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT UINT8               *DevicePortType
  )
{
  EFI_STATUS             Status;
  UINT8                  CapabilityOffset;
  PCI_CAPABILITY_PCIEXP  CapabilityBlock;

  if (PciIo == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (DevicePortType == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  CapabilityOffset = 0;
  Status           = PcieLibLocatePciCapability (
                       PciIo,
                       EFI_PCI_CAPABILITY_ID_PCIEXP,
                       &CapabilityOffset,
                       NULL
                       );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint16,
                        CapabilityOffset + OFFSET_OF (PCI_CAPABILITY_PCIEXP, Capability),
                        1,
                        &CapabilityBlock.Capability
                        );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: DevicePortType is 0x%x\n", __FUNCTION__, CapabilityBlock.Capability.Bits.DevicePortType));

  *DevicePortType = CapabilityBlock.Capability.Bits.DevicePortType;
  return EFI_SUCCESS;
}

/**
  Get the Link Port Number of the Pcie device.

  @param[in] PciIo            Pci Io Protocol.
  @param[out] LinkPortNumber  The Link Port Number.

  @retval EFI_SUCCESS            Successfully read Link Port Number.
  @retval EFI_UNSUPPORTED        Pci device does not support capability.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or LinkPortNumber is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
PcieLibGetLinkPortNumber (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT UINT8               *LinkPortNumber
  )
{
  EFI_STATUS             Status;
  UINT8                  CapabilityOffset;
  PCI_CAPABILITY_PCIEXP  CapabilityBlock;

  if (PciIo == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (LinkPortNumber == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  CapabilityOffset = 0;
  Status           = PcieLibLocatePciCapability (
                       PciIo,
                       EFI_PCI_CAPABILITY_ID_PCIEXP,
                       &CapabilityOffset,
                       NULL
                       );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint32,
                        CapabilityOffset + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkCapability),
                        1,
                        &CapabilityBlock.LinkCapability
                        );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: LinkPortNumber is 0x%x\n", __FUNCTION__, CapabilityBlock.LinkCapability.Bits.PortNumber));

  *LinkPortNumber = CapabilityBlock.LinkCapability.Bits.PortNumber;
  return EFI_SUCCESS;
}

/**
  Set the enable bits in the command register.

  @param[in] PciIo        Pci Io Protocol.
  @param[in] EnableMask   The mask of the enable bits to set.

  @retval EFI_SUCCESS            The enable bits were set successfully.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or EnableMask is 0.
  @retval Other                  The enable bits could not be set.

**/
EFI_STATUS
EFIAPI
PcieLibSetCommandRegister (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT16               EnableMask
  )
{
  EFI_STATUS  Status;
  UINT16      PciCommand;

  if (PciIo == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (EnableMask == 0) {
    return EFI_INVALID_PARAMETER;
  }

  // Check if this is a device
  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint16,
                        PCI_COMMAND_OFFSET,
                        1,
                        &PciCommand
                        );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PCI Command read failed with error %r\n", __FUNCTION__, Status));
    return Status;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: PCI Command was 0x%x, enabling 0x%x\n", __FUNCTION__, PciCommand, EnableMask));
  PciCommand |= EnableMask;
  Status      = PciIo->Pci.Write (
                             PciIo,
                             EfiPciIoWidthUint16,
                             PCI_COMMAND_OFFSET,
                             1,
                             &PciCommand
                             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PCI Command write failed with error %r\n", __FUNCTION__, Status));
    return Status;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: PCI Command is set to 0x%x\n", __FUNCTION__, PciCommand));

  return EFI_SUCCESS;
}

//
// Functions that deal with PCIE
//

/**
  Get the offset of the next PCIE capability matching the given capability ID.

  When searching for multiple capabilities of the same ID, pass in the NextCap
  offset from the previous call as the starting offset.

  @param[in] PciIo      Pci Io Protocol.
  @param[in] CapId      The capability ID to locate.
  @param[inout] Offset  Starting offset on entry, found offset on success.
  @param[out] Version   Version of the capability.
  @param[out] NextCap   Offset to the next capability.

  @retval EFI_SUCCESS            Successfully located capability register block.
  @retval EFI_UNSUPPORTED        Pcie device does not support capability.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND          Pcie device support but can not find register block.

**/
EFI_STATUS
EFIAPI
PcieLibLocatePciExpressCapability (
  IN     EFI_PCI_IO_PROTOCOL  *PciIo,
  IN     UINT16               CapId,
  IN OUT UINT32               *Offset,
  OUT UINT8                   *Version OPTIONAL,
  OUT UINT32                  *NextCap OPTIONAL
  )
{
  EFI_STATUS                                Status;
  UINT32                                    CapabilityOffset;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_HEADER  CapabilityEntry;
  UINTN                                     Segment, Bus, Device, Function;

  if (PciIo == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (Offset == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (*Offset != 0) {
    CapabilityOffset = *Offset;
  } else {
    CapabilityOffset = EFI_PCIE_CAPABILITY_BASE_OFFSET;
  }

  while (CapabilityOffset != 0) {
    /* Mask it to DWORD alignment per PCI spec */
    CapabilityOffset &= 0xFFC;
    Status            = PciIo->Pci.Read (
                                     PciIo,
                                     EfiPciIoWidthUint32,
                                     CapabilityOffset,
                                     1,
                                     &CapabilityEntry
                                     );
    if (EFI_ERROR (Status)) {
      break;
    }

    if (*(UINT32 *)(&CapabilityEntry) == MAX_UINT32) {
      Status = PciIo->GetLocation (PciIo, &Segment, &Bus, &Device, &Function);
      ASSERT_EFI_ERROR (Status);
      DEBUG ((
        DEBUG_WARN,
        "%a: [%04x:%02x:%02x.%x] failed to access config space at offset 0x%x\n",
        __FUNCTION__,
        Segment,
        Bus,
        Device,
        Function,
        CapabilityOffset
        ));
      break;
    }

    if (CapabilityEntry.CapabilityId == CapId) {
      *Offset = CapabilityOffset;
      if (NextCap != NULL) {
        *NextCap = CapabilityEntry.NextCapabilityOffset;
      }

      if (Version != NULL) {
        *Version = CapabilityEntry.CapabilityVersion;
      }

      return EFI_SUCCESS;
    }

    CapabilityOffset = CapabilityEntry.NextCapabilityOffset;
  }

  return EFI_NOT_FOUND;
}

/**
  Search for an Mcap header. McapType and VendorId are
  only relevant for some Mcap IDs.

  @param[in] PciIo                     Pci Io Protocol if McapType needs to be inferred.
  @param[in] RegisterBlockAddress      Base address of the Register Block.
  @param[in] McapId                    The Mcap ID to locate.
  @param[in] McapType                  The Mcap Type to locate.
  @param[in] VendorId                  The Vendor ID to locate.
  @param[out] CapabilityHeaderAddress  Address of the capability's header.
  @param[out] CapabilityVersion        Version of the capability.

  @retval EFI_SUCCESS            Successfully located Mcap header.
  @retval EFI_INVALID_PARAMETER  RegisterBlockAddress is 0 or McapType is invalid.
  @retval EFI_NOT_FOUND          Mcap ID not found.
  @retval EFI_DEVICE_ERROR       Unable to locate Mcap header.
  @retval EFI_UNSUPPORTED        Mcap Type or Device version not supported.

**/
EFI_STATUS
EFIAPI
PcieLibLocateMcapHeader (
  IN EFI_PCI_IO_PROTOCOL  *PciIo OPTIONAL,
  IN UINT64               RegisterBlockAddress,
  IN UINT16               McapId,
  IN UINT8                McapType,
  IN UINT16               VendorId,
  OUT UINT64              *CapabilityHeaderAddress OPTIONAL,
  OUT INT8                *CapabilityVersion OPTIONAL
  )
{
  UINT64                     HeaderAddress = RegisterBlockAddress;
  PCIE_MCAP_ARRAY_REGISTER   McapArrayRegister;
  PCIE_MCAP_HEADER_REGISTER  McapHeaderRegister;
  UINT32                     NumCapabilities;
  UINT32                     CapabilityIndex;

  DEBUG ((DEBUG_VERBOSE, "%a: RegisterBlockAddress = 0x%lx\n", __FUNCTION__, RegisterBlockAddress));

  if (RegisterBlockAddress == 0) {
    return EFI_INVALID_PARAMETER;
  }

  if ((McapId >= PCIE_MCAP_TYPED_ID_MIN) && (McapId <= PCIE_MCAP_TYPED_ID_MAX)) {
    if ((McapType != PCIE_MCAP_ARRAY_REGISTER_TYPE_INFERRED) &&
        !((VendorId == PCIE_CXL_VENDOR_ID) || (VendorId == PCIE_CXL_LEGACY_VENDOR_ID)))
    {
      DEBUG ((DEBUG_ERROR, "%a: PCIE Mcap type invalid. PCIE Mcap type %d not supported for non-CXL vendor ID 0x%x\n", __FUNCTION__, McapType, VendorId));
      return EFI_INVALID_PARAMETER;
    }
  }

  MmioReadBuffer32 (HeaderAddress, sizeof (PCIE_MCAP_ARRAY_REGISTER), &McapArrayRegister.Uint32[0]);

  DEBUG_CODE_BEGIN ();
  {
    DEBUG ((DEBUG_VERBOSE, "%a: HeaderAddress = 0x%lx\n", __FUNCTION__, HeaderAddress));
    DEBUG ((DEBUG_VERBOSE, "%a: McapArrayRegister.Bits.McapId = 0x%x\n", __FUNCTION__, McapArrayRegister.Bits.McapId));
    DEBUG ((DEBUG_VERBOSE, "%a: McapArrayRegister.Bits.McapArrayVersion = 0x%x\n", __FUNCTION__, McapArrayRegister.Bits.McapArrayVersion));
    DEBUG ((DEBUG_VERBOSE, "%a: McapArrayRegister.Bits.McapCount = 0x%x\n", __FUNCTION__, McapArrayRegister.Bits.McapCount));
    DEBUG ((DEBUG_VERBOSE, "%a: McapArrayRegister.Bits.McapType = 0x%x\n", __FUNCTION__, McapArrayRegister.Bits.McapType));
    DEBUG ((DEBUG_VERBOSE, "%a: McapArrayRegister.Uint32[0] = 0x%x\n", __FUNCTION__, McapArrayRegister.Uint32[0]));
    DEBUG ((DEBUG_VERBOSE, "%a: McapArrayRegister.Uint32[1] = 0x%x\n", __FUNCTION__, McapArrayRegister.Uint32[1]));
  }
  DEBUG_CODE_END ();

  if (McapArrayRegister.Bits.McapId != PCIE_MCAP_ARRAY_REGISTER_ID) {
    DEBUG ((DEBUG_ERROR, "%a: Mcap Array Register not found\n", __FUNCTION__));
    DEBUG ((DEBUG_ERROR, "%a: PCIE Mcap Array Register address 0x%lx, Mcap Array Register Value 0x%08x %08x\n", __FUNCTION__, HeaderAddress, McapArrayRegister.Uint32[0], McapArrayRegister.Uint32[1]));
    return EFI_DEVICE_ERROR;
  }

  if (McapArrayRegister.Bits.McapArrayVersion < PCIE_MCAP_ARRAY_REGISTER_VERSION_1) {
    DEBUG ((DEBUG_ERROR, "%a: PCIE Mcap version not supported. Found PCIE Mcap version %u\n", __FUNCTION__, McapArrayRegister.Bits.McapArrayVersion));
    return EFI_UNSUPPORTED;
  }

  if ((McapId >= PCIE_MCAP_TYPED_ID_MIN) && (McapId <= PCIE_MCAP_TYPED_ID_MAX)) {
    // Infer the type if necessary
    if (McapArrayRegister.Bits.McapType == PCIE_MCAP_ARRAY_REGISTER_TYPE_INFERRED) {
      if (PciIo == NULL) {
        DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL and we need it to infer the Mcap type\n", __FUNCTION__));
        return EFI_INVALID_PARAMETER;
      }

      if (PcieLibIsClassCode (PciIo, &mCxlType3ClassCode)) {
        McapArrayRegister.Bits.McapType = PCIE_MCAP_ARRAY_REGISTER_TYPE_MEMORY_DEVICE_CAPABILITY;
      } else if (PcieLibIsClassCode (PciIo, &mCxlFmSwitchClassCode)) {
        McapArrayRegister.Bits.McapType = PCIE_MCAP_ARRAY_REGISTER_TYPE_FM_MAILBOX_CCI_CAPABILITY;
      } else {
        DEBUG ((DEBUG_ERROR, "%a: PCIE Mcap type can't be inferred from the class code. Requested PCIE Mcap type %u ID 0x%x\n", __FUNCTION__, McapType, McapId));
        return EFI_UNSUPPORTED;
      }
    }

    if (McapArrayRegister.Bits.McapType != McapType) {
      DEBUG ((DEBUG_ERROR, "%a: PCIE Mcap type not supported. Requested PCIE Mcap type %u, found or inferred PCIE Mcap type %u\n", __FUNCTION__, McapType, McapArrayRegister.Bits.McapType));
      return EFI_NOT_FOUND;
    }
  }

  // Don't need to search if asking for the header itself
  if (McapId == PCIE_MCAP_ARRAY_REGISTER_ID) {
    if (CapabilityHeaderAddress != NULL) {
      *CapabilityHeaderAddress = HeaderAddress;
    }

    if (CapabilityVersion != NULL) {
      *CapabilityVersion = McapArrayRegister.Bits.McapArrayVersion;
    }

    return EFI_SUCCESS;
  }

  NumCapabilities = McapArrayRegister.Bits.McapCount;

  ASSERT (sizeof (PCIE_MCAP_ARRAY_REGISTER) == sizeof (PCIE_MCAP_HEADER_REGISTER));
  for (CapabilityIndex = 1; CapabilityIndex <= NumCapabilities; CapabilityIndex++) {
    HeaderAddress = RegisterBlockAddress + (CapabilityIndex * sizeof (PCIE_MCAP_HEADER_REGISTER));
    MmioReadBuffer32 (HeaderAddress, sizeof (PCIE_MCAP_HEADER_REGISTER), &McapHeaderRegister.Uint32[0]);
    if (McapHeaderRegister.Bits.McapId == McapId) {
      if ((VendorId == McapHeaderRegister.Bits.McapVendorId) ||
          (IS_CXL_VENDOR_ID (McapHeaderRegister.Bits.McapVendorId) &&
           IS_CXL_VENDOR_ID (VendorId)))
      {
        break;
      }
    }
  }

  if (CapabilityIndex > NumCapabilities) {
    return EFI_NOT_FOUND;
  }

  if (CapabilityHeaderAddress != NULL) {
    *CapabilityHeaderAddress = HeaderAddress;
  }

  if (CapabilityVersion != NULL) {
    *CapabilityVersion = McapHeaderRegister.Bits.McapVersion;
  }

  return EFI_SUCCESS;
}

/**
  Search for a MMIO Register Block.

  @param[in] PciIo                  Pci Io Protocol.
  @param[in] RegisterBlockId        The Register Block ID to locate.
  @param[out] RegisterBlockAddress  Address of the Register Block.

  @retval EFI_SUCCESS            Successfully located Register Block.
  @retval EFI_INVALID_PARAMETER  PciIo or RegisterBlockAddress is NULL or RegisterBlockId is invalid.
  @retval EFI_NOT_FOUND          Register Block not found.
  @retval EFI_DEVICE_ERROR       Register Block points to invalid BAR.
  @retval EFI_UNSUPPORTED        Register Block version not supported.

**/
EFI_STATUS
EFIAPI
PcieLibLocateMmioRegisterBlock (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT16               RegisterBlockId,
  OUT UINT64              *RegisterBlockAddress
  )
{
  EFI_STATUS                              Status;
  UINT32                                  CapabilityOffset;
  UINT8                                   Version;
  PCI_EXPRESS_MRBL_CAPABILITIES_REGISTER  Capabilities;
  UINT32                                  BlockCount;
  UINT64                                  BlockOffset;
  UINT32                                  BlockIndex;
  PCI_EXPRESS_MRBL_LOCATOR_REGISTER       BlockLocator;
  UINT64                                  Bars[MAX (PCIE_MAX_TYPE0_BARS, PCIE_MAX_TYPE1_BARS)];
  UINT32                                  NumBars;

  if (PciIo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (RegisterBlockAddress == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: RegisterBlockAddress is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  CapabilityOffset = 0;

  // Locate the MRBL capability
  Status = PcieLibLocatePciExpressCapability (
             PciIo,
             PCI_EXPRESS_EXTENDED_CAPABILITY_MRBL_ID,
             &CapabilityOffset,
             &Version,
             NULL // There should be only one MRBL per device
             );

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate MRBL capability - %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (Version < PCI_EXPRESS_EXTENDED_CAPABILITY_MRBL_VERSION) {
    DEBUG ((DEBUG_ERROR, "%a: PCIE MRBL version not supported. Found PCIE MRBL version %u\n", __FUNCTION__, Version));
    return EFI_UNSUPPORTED;
  }

  // Get the number of blocks in the MRBL
  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint32,
                        CapabilityOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_MRBL, Capabilities),
                        1,
                        &Capabilities.Uint32
                        );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to read MRBL capabilities - %r\n", __FUNCTION__, Status));
    return Status;
  }

  BlockCount = (Capabilities.Bits.MrblStructureLength - OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_MRBL, Locator[0])) / sizeof (PCI_EXPRESS_MRBL_LOCATOR_REGISTER);
  DEBUG ((DEBUG_INFO, "%a: Structure length is %u, BlockCount is %u\n", __FUNCTION__, Capabilities.Bits.MrblStructureLength, BlockCount));

  // Find the register block id
  for (BlockIndex = 0; BlockIndex < BlockCount; BlockIndex++) {
    BlockOffset = CapabilityOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_MRBL, Locator[BlockIndex]);
    Status      = PciIo->Pci.Read (
                               PciIo,
                               EfiPciIoWidthUint64,
                               BlockOffset,
                               1,
                               &BlockLocator.Uint64
                               );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to read MRBL locator register - %r\n", __FUNCTION__, Status));
      return Status;
    }

    DEBUG ((DEBUG_VERBOSE, "%a: Block %u, RegisterBlockId is 0x%x\n", __FUNCTION__, BlockIndex, BlockLocator.Bits.RegisterBlockId));
    if (BlockLocator.Bits.RegisterBlockId == RegisterBlockId) {
      break;
    }
  }

  if (BlockIndex >= BlockCount) {
    return EFI_NOT_FOUND;
  }

  // Read the PCI header BARs
  NumBars = ARRAY_SIZE (Bars);
  Status  = PcieLibReadBars (PciIo, &NumBars, Bars, NULL);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (Bars[BlockLocator.Bits.RegisterBir] == PCIE_UNUSED_BAR) {
    DEBUG ((DEBUG_ERROR, "%a: Block index %u (ID %u) points to invalid bar index %u.\n", __FUNCTION__, BlockIndex, BlockLocator.Bits.RegisterBlockId, BlockLocator.Bits.RegisterBir));
    return EFI_DEVICE_ERROR;
  }

  // Calculate the address of the register block
  *RegisterBlockAddress = Bars[BlockLocator.Bits.RegisterBir] + (BlockLocator.Uint64 & PCI_EXPRESS_MRBL_LOCATOR_REGISTER_OFFSET_MASK);
  DEBUG ((DEBUG_VERBOSE, "%a: Register block address for RegisterBlockId 0x%x is 0x%lx\n", __FUNCTION__, RegisterBlockId, *RegisterBlockAddress));
  return EFI_SUCCESS;
}

/**
  Wait for the MMB to be read

  Also requests attention if supported

  @param[in]    MmbBaseAddress    Base address of the MMB.
  @param[in]    SupportsReadyBit  Whether the MMB supports the Ready bit.
  @param[inout] MailboxRegisters  Pointer to the mailbox registers contents to preserve.

  @retval EFI_SUCCESS            Successfully waited until the MMB is ready.
  @retval EFI_TIMEOUT            The MMB timed out.
  @retval EFI_INVALID_PARAMETER  MmbBaseAddress is 0 or MailboxRegisters is NULL.
  @retval Others                 Other errors.
*/
EFI_STATUS
EFIAPI
PcieLibWaitUntilMmbReady (
  IN UINT64                     MmbBaseAddress,
  IN BOOLEAN                    SupportsReadyBit,
  IN OUT MMB_MAILBOX_REGISTERS  *MailboxRegisters
  )
{
  EFI_STATUS                  Status;
  CONST MMB_STATUS_REGISTER   StatusRegisterReadyMask       = { .Bits.Ready = 1 };
  CONST MMB_CONTROL_REGISTER  ControlRegisterDoorbellMask   = { .Bits.Doorbell = 1 };
  CONST MMB_STATUS_REGISTER   StatusRegisterAtAttentionMask = { .Bits.AtAttention = 1 };

  if (MmbBaseAddress == 0) {
    DEBUG ((DEBUG_ERROR, "%a: MmbBaseAddress is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (MailboxRegisters == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: MailboxRegisters is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  // Make sure MMB is ready
  if (SupportsReadyBit) {
    Status = PollMmio (64, MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Status), StatusRegisterReadyMask.Uint64, StatusRegisterReadyMask.Uint64, S_TO_100NS (MMB_COMMAND_TIMEOUT_SECONDS), &MailboxRegisters->Status.Uint64);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: PollMmio for MailboxRegisters->Status.Bits.Ready to be set failed: %r\n", __FUNCTION__, Status));
      return Status;
    }
  }

  // Request Attention (if supported)
  if (MailboxRegisters->Capabilities.Bits.AttentionMechanismCapable) {
    MailboxRegisters->Status.Uint64 = MmioRead64 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Status));
    if (!MailboxRegisters->Status.Bits.AtAttention) {
      MailboxRegisters->Control.Bits.AttentionNotNeeded = 0;
      MmioWrite32 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Control), MailboxRegisters->Control.Uint32);
      // Wait for AtAttention to be set
      Status = PollMmio (64, MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Status), StatusRegisterAtAttentionMask.Uint64, StatusRegisterAtAttentionMask.Uint64, MS_TO_100NS (MMB_ATTENTION_TIMEOUT_MS), &MailboxRegisters->Status.Uint64);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: PollMmio for MailboxRegisters->Status.Bits.AtAttention to be set while preparing for command failed: %r\n", __FUNCTION__, Status));
        return Status;
      }
    }
  }

  // Wait for doorbell to be clear
  Status = PollMmio (32, MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Control), ControlRegisterDoorbellMask.Uint32, 0, S_TO_100NS (MMB_COMMAND_TIMEOUT_SECONDS), &MailboxRegisters->Control.Uint32);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PollMmio for MailboxRegisters->Control.Bits.Doorbell to be cleared while preparing for command failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  return Status;
}

/**
  Get the MMB results

  @param[in]  MmbBaseAddress                   Base address of the MMB.
  @param[out] MmbReturnCode                    Pointer to the MMB return code.
  @param[out] MmbVendorSpecificExtendedStatus  Pointer to the MMB vendor specific extended status.
  @param[out] MmbPayloadOutPtr                 Pointer to the MMB payload output pointer. Will be allocated if needed.
  @param[out] MmbPayloadOutSize                Pointer to the size of the MMB payload output, in bytes.

  @retval EFI_SUCCESS            Successfully got the MMB results.
  @retval EFI_INVALID_PARAMETER  MmbBaseAddress is 0
  @retval EFI_BUFFER_TOO_SMALL   MMB payload output size is less than the payload length.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate pool for MMB payload output.
  @retval Others                 Other errors.
**/
EFI_STATUS
EFIAPI
PcieLibGetMmbResults (
  IN UINT64   MmbBaseAddress,
  OUT UINT16  *MmbReturnCode OPTIONAL,
  OUT UINT16  *MmbVendorSpecificExtendedStatus OPTIONAL,
  OUT UINT8   **MmbPayloadOutPtr OPTIONAL,
  OUT UINTN   *MmbPayloadOutSize OPTIONAL
  )
{
  EFI_STATUS            Status = EFI_SUCCESS;
  MMB_STATUS_REGISTER   StatusRegister;
  MMB_COMMAND_REGISTER  CommandRegister;
  UINT32                PayloadLength;

  if (MmbBaseAddress == 0) {
    DEBUG ((DEBUG_ERROR, "%a: MmbBaseAddress is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  // Parse Status register
  StatusRegister.Uint64 = MmioRead64 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Status));
  DEBUG ((DEBUG_VERBOSE, "%a: StatusRegister.Uint64 = 0x%lx\n", __FUNCTION__, StatusRegister.Uint64));
  DEBUG ((DEBUG_VERBOSE, "%a: StatusRegister.Bits.BackgroundOperation = %u\n", __FUNCTION__, StatusRegister.Bits.BackgroundOperation));
  DEBUG ((DEBUG_VERBOSE, "%a: StatusRegister.Bits.Ready = %u\n", __FUNCTION__, StatusRegister.Bits.Ready));
  DEBUG ((DEBUG_VERBOSE, "%a: StatusRegister.Bits.AtAttention = %u\n", __FUNCTION__, StatusRegister.Bits.AtAttention));
  DEBUG ((DEBUG_VERBOSE, "%a: StatusRegister.Bits.ReturnCode = 0x%x\n", __FUNCTION__, StatusRegister.Bits.ReturnCode));
  DEBUG ((DEBUG_VERBOSE, "%a: StatusRegister.Bits.VendorSpecificExtendedStatus = 0x%x\n", __FUNCTION__, StatusRegister.Bits.VendorSpecificExtendedStatus));

  if (MmbReturnCode != NULL) {
    *MmbReturnCode = StatusRegister.Bits.ReturnCode;
  }

  if (MmbVendorSpecificExtendedStatus != NULL) {
    *MmbVendorSpecificExtendedStatus = StatusRegister.Bits.VendorSpecificExtendedStatus;
  }

  // Parse Command register & Payload registers
  CommandRegister.Uint64 = MmioRead64 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Command));
  DEBUG ((DEBUG_VERBOSE, "%a: CommandRegister.Uint64 = 0x%lx\n", __FUNCTION__, CommandRegister.Uint64));
  DEBUG ((DEBUG_VERBOSE, "%a: CommandRegister.Bits.CommandOpcode = 0x%x\n", __FUNCTION__, CommandRegister.Bits.CommandOpcode));
  DEBUG ((DEBUG_VERBOSE, "%a: CommandRegister.Bits.PayloadLength = %u\n", __FUNCTION__, CommandRegister.Bits.PayloadLength));
  DEBUG ((DEBUG_VERBOSE, "%a: CommandRegister.Bits.CommandOpcodeVendorId = 0x%x\n", __FUNCTION__, CommandRegister.Bits.CommandOpcodeVendorId));

  PayloadLength = CommandRegister.Bits.PayloadLength;

  if (PayloadLength > 0) {
    if (MmbPayloadOutPtr != NULL) {
      // Allocate a new payload output buffer if needed
      if (*MmbPayloadOutPtr == NULL) {
        *MmbPayloadOutPtr = AllocatePool (PayloadLength);
        if (*MmbPayloadOutPtr == NULL) {
          DEBUG ((DEBUG_ERROR, "%a: Failed to allocate pool for MMB payload output\n", __FUNCTION__));
          Status = EFI_OUT_OF_RESOURCES;
          goto CleanupAndReturn;
        }

        if (MmbPayloadOutSize != NULL) {
          *MmbPayloadOutSize = PayloadLength;
        }
      } else {
        // Make sure the existing payload output buffer is large enough
        if ((MmbPayloadOutSize != NULL) && (*MmbPayloadOutSize < PayloadLength)) {
          DEBUG ((DEBUG_ERROR, "%a: MMB payload output size is less than the payload length. MMB payload output size is %u, payload length is %u\n", __FUNCTION__, *MmbPayloadOutSize, PayloadLength));
          Status = EFI_BUFFER_TOO_SMALL;
          goto CleanupAndReturn;
        }
      }

      MmioReadBuffer8 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, PayloadRegisters), PayloadLength, *MmbPayloadOutPtr);
    }
  }

CleanupAndReturn:
  if (MmbPayloadOutSize != NULL) {
    *MmbPayloadOutSize = PayloadLength;
  }

  return Status;
}

/**
  Do an MMB Operation

  NOTE: This function does not check if the MMB operation is supported by the device.
  It is the responsibility of the caller to check if the MMB operation is supported by the device.

  @param[in]  MmbBaseAddress                   Base address of the MMB.
  @param[in]  MmbCommandOpcode                 Command Opcode.
  @param[in]  MmbCommandOpcodeVendorId         Vendor ID of the Command Opcode.
  @param[in]  MmbPayloadIn                     Pointer to the MMB payload input.
  @param[in]  MmbPayloadInSize                 Size of the MMB payload input, in bytes.
  @param[in]  SupportsReadyBit                 Whether the MMB supports the Ready bit.
  @param[in]  WaitForResponse                  Whether to wait for the response.
  @param[out] MmbReturnCode                    Pointer to the MMB return code.
  @param[out] MmbVendorSpecificExtendedStatus  Pointer to the MMB vendor specific extended status.
  @param[out] MmbPayloadOutPtr                 Pointer to the MMB payload output pointer. Will be allocated if needed.
  @param[out] MmbPayloadOutSize                Pointer to the size of the MMB payload output, in bytes.

  @retval EFI_SUCCESS            Successfully did the MMB Operation.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or MmbAddress is 0 or MmbCommandOpcode is invalid or MmbPayloadIn is NULL or MmbPayloadInSize is 0 or MmbPayloadOut is NULL or MmbPayloadOutSize is 0 or MmbReturnCode is NULL.
  @retval EFI_UNSUPPORTED        MMB operation requires split payloads which isn't supported by this driver.
  @retval EFI_BUFFER_TOO_SMALL   MMB payload output size is less than the payload length.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate pool for MMB payload output.
  @retval Others                 Other errors.
**/
EFI_STATUS
EFIAPI
PcieLibDoMmbOperation (
  IN UINT64   MmbBaseAddress,
  IN UINT16   MmbCommandOpcode,
  IN UINT16   MmbCommandOpcodeVendorId,
  IN UINT8    *MmbPayloadIn OPTIONAL,
  IN UINTN    MmbPayloadInSize,
  IN BOOLEAN  SupportsReadyBit,
  IN BOOLEAN  WaitForResponse,
  OUT UINT16  *MmbReturnCode OPTIONAL,
  OUT UINT16  *MmbVendorSpecificExtendedStatus OPTIONAL,
  OUT UINT8   **MmbPayloadOutPtr OPTIONAL,
  OUT UINTN   *MmbPayloadOutSize OPTIONAL
  )
{
  EFI_STATUS                  Status;
  MMB_MAILBOX_REGISTERS       MailboxRegisters;
  CONST MMB_CONTROL_REGISTER  ControlRegisterDoorbellMask = { .Bits.Doorbell = 1 };

  if (MmbBaseAddress == 0) {
    DEBUG ((DEBUG_ERROR, "%a: MmbBaseAddress is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if ((MmbPayloadInSize == 0) && (MmbPayloadIn != NULL)) {
    DEBUG ((DEBUG_ERROR, "%a: MmbPayloadInSize is 0 and MmbPayloadIn is not NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (WaitForResponse) {
    if (MmbReturnCode == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: MmbReturnCode is NULL and WaitForResponse is TRUE\n", __FUNCTION__));
      return EFI_INVALID_PARAMETER;
    }

    if ((MmbPayloadOutPtr == NULL) && (MmbPayloadOutSize != NULL)) {
      DEBUG ((DEBUG_ERROR, "%a: MmbPayloadOutPtr is NULL and MmbPayloadOutSize is not NULL and WaitForResponse is TRUE\n", __FUNCTION__));
      return EFI_INVALID_PARAMETER;
    }

    if (MmbPayloadOutPtr != NULL) {
      if (MmbPayloadOutSize == NULL) {
        DEBUG ((DEBUG_ERROR, "%a: MmbPayloadOutPtr is not NULL and MmbPayloadOutSize is NULL and WaitForResponse is TRUE\n", __FUNCTION__));
        return EFI_INVALID_PARAMETER;
      }

      if ((*MmbPayloadOutPtr == NULL) && (*MmbPayloadOutSize != 0)) {
        DEBUG ((DEBUG_ERROR, "%a: MmbPayloadOutPtr points to NULL and MmbPayloadOutSize is not 0 and WaitForResponse is TRUE\n", __FUNCTION__));
        return EFI_INVALID_PARAMETER;
      }

      if ((*MmbPayloadOutPtr != NULL) && (*MmbPayloadOutSize == 0)) {
        DEBUG ((DEBUG_ERROR, "%a: MmbPayloadOutPtr points to not NULL and MmbPayloadOutSize is 0 and WaitForResponse is TRUE\n", __FUNCTION__));
        return EFI_INVALID_PARAMETER;
      }
    }
  }

  // Read Mailbox Capabilities, Control, and Command registers to allow for read-modify-write to preserve the RsvdP bits
  MailboxRegisters.Capabilities.Uint32 = MmioRead32 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Capabilities));

  if (MMB_PAYLOAD_REGISTERS_SIZE_IN_BYTES (MailboxRegisters.Capabilities.Bits.PayloadRegisterSize) < MmbPayloadInSize) {
    DEBUG ((DEBUG_ERROR, "%a: MMB Payload registers size is less than the payload input size. MMB Payload registers size is %u, payload input size is %u\n", __FUNCTION__, MMB_PAYLOAD_REGISTERS_SIZE_IN_BYTES (MailboxRegisters.Capabilities.Bits.PayloadRegisterSize), MmbPayloadInSize));
    DEBUG ((DEBUG_ERROR, "%a: This driver doesn't currently support splitting large payloads across multiple operations\n", __FUNCTION__));
    return EFI_UNSUPPORTED;
  }

  MailboxRegisters.Control.Uint32 = MmioRead32 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Control));
  MailboxRegisters.Command.Uint64 = MmioRead64 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Command));

  // Wait for the MMB to be ready
  Status = PcieLibWaitUntilMmbReady (MmbBaseAddress, SupportsReadyBit, &MailboxRegisters);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PcieLibWaitUntilMmbReady failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Write command register
  MailboxRegisters.Command.Bits.CommandOpcode         = MmbCommandOpcode;
  MailboxRegisters.Command.Bits.PayloadLength         = MmbPayloadInSize;
  MailboxRegisters.Command.Bits.CommandOpcodeVendorId = MmbCommandOpcodeVendorId;
  MmioWrite64 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Command), MailboxRegisters.Command.Uint64);

  // Write Payload registers
  if (MmbPayloadInSize > 0) {
    MmioWriteBuffer8 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, PayloadRegisters), MmbPayloadInSize, MmbPayloadIn);
  }

  // Set Doorbell
  MailboxRegisters.Control.Bits.Doorbell = 1;
  MmioWrite32 (MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Control), MailboxRegisters.Control.Uint32);

  if (WaitForResponse) {
    // Wait for doorbell to be cleared
    Status = PollMmio (32, MmbBaseAddress + OFFSET_OF (MMB_MAILBOX_REGISTERS, Control), ControlRegisterDoorbellMask.Uint32, 0, S_TO_100NS (MMB_COMMAND_TIMEOUT_SECONDS), &MailboxRegisters.Control.Uint32);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: PollMmio for Control.Bits.Doorbell to be cleared while waiting for response failed: %r\n", __FUNCTION__, Status));
      return Status;
    }

    // Get results
    Status = PcieLibGetMmbResults (MmbBaseAddress, MmbReturnCode, MmbVendorSpecificExtendedStatus, MmbPayloadOutPtr, MmbPayloadOutSize);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: PcieLibGetMmbResults failed: %r\n", __FUNCTION__, Status));
      return Status;
    }
  }

  return Status;
}
