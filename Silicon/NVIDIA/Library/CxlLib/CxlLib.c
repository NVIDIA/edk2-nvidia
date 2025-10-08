/** @file

  Common routines for working with CXL

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include "Uefi/UefiBaseType.h"
#include <IndustryStandard/Pci.h>
#include <IndustryStandard/Cxl.h>

#include <Library/BaseMemoryLib.h>
#include <Library/CxlLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcieLib.h>
#include <Library/TimerLib.h>

// Convert milliseconds to microseconds
#define MS_TO_US(x)  ((x) * 1000)

#define FREE_NON_NULL(a) \
  if ((a) != NULL) { \
    FreePool ((a));  \
    (a) = NULL;      \
  }

// Create a constant for parsers to compare against
// CXL Type 3 has Base Class Code (Memory controller 0x05), Sub Class Code (CXL memory device 0x02) and Programming Interface (0x10)
CONST UINT8  mCxlType3ClassCode[3] = {
  [2] = PCI_CLASS_MEMORY_CONTROLLER,
  [1] = PCI_CLASS_MEMORY_CXL,
  [0] = PCI_IF_MEMORY_CXL
};

// CXL FM Switch has Base Class Code (Serial controller 0x0C), Sub Class Code (CXL Switch 0x0B) and Programming Interface (0x00)
CONST UINT8  mCxlFmSwitchClassCode[3] = {
  [2] = PCI_CLASS_SERIAL,
  [1] = PCI_CLASS_SERIAL_CXL,
  [0] = PCI_IF_CXL_SWITCH
};

typedef union {
  struct {
    UINT32    CxlCapabilityId      : 16;                              // bit 0..15
    UINT32    CxlCapabilityVersion :  4;                              // bit 16..19
    UINT32    CxlCapabilityPointer : 12;                              // bit 20..31
  } Bits;
  UINT32    Uint32;
} CXL_GENERIC_CAPABILITY_HEADER;

/**
  Get the offset of the next DVSEC capability matching the CXL Vendor ID.

  When searching for multiple capabilities, pass in the NextCap
  offset from the previous call as the starting offset to continue the search.

  @param[in] PciIo      Pci Io Protocol.
  @param[inout] Offset  Starting offset on entry, found offset on success.
  @param[out] NextCap   Offset to the next capability.

  @retval EFI_SUCCESS            Successfully located a CXL DVSEC register block.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND          CXL DVSEC register block not found.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlDvsec (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN OUT UINT32           *Offset,
  OUT UINT32              *NextCap OPTIONAL
  )
{
  EFI_STATUS                                                    Status;
  UINT32                                                        DvsecOffset;
  UINT8                                                         Version;
  UINT32                                                        NextCapOffset;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_DESIGNATED_VENDOR_SPECIFIC  DvsecHeader;

  if ((PciIo == NULL) || (Offset == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  DvsecOffset = *Offset;

  do {
    //
    // Mask it to DWORD alignment per PCI spec
    //
    DvsecOffset &= 0xFFC;

    // Find the next DVSEC capability
    Status = PcieLibLocatePciExpressCapability (
               PciIo,
               PCI_EXPRESS_EXTENDED_CAPABILITY_DESIGNATED_VENDOR_SPECIFIC_ID,
               &DvsecOffset,
               &Version,
               &NextCapOffset
               );
    if (EFI_ERROR (Status)) {
      break;
    }

    if (Version == 0) {
      DEBUG ((DEBUG_INFO, "DVSEC version 0 is not supported by PCIE spec, but ignoring that issue\r\n"));
      Version = PCI_EXPRESS_EXTENDED_CAPABILITY_DESIGNATED_VENDOR_SPECIFIC_VER1;
    }

    if (Version < PCI_EXPRESS_EXTENDED_CAPABILITY_DESIGNATED_VENDOR_SPECIFIC_VER1) {
      DEBUG ((DEBUG_INFO, "CXL DVSEC version %u not supported\r\n", Version));
      break;
    }

    // Check if it is for CXL vendor type
    Status = PciIo->Pci.Read (
                          PciIo,
                          EfiPciIoWidthUint32,
                          DvsecOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DESIGNATED_VENDOR_SPECIFIC, DesignatedVendorSpecificHeader1),
                          1,
                          &DvsecHeader.DesignatedVendorSpecificHeader1
                          );
    if (EFI_ERROR (Status)) {
      break;
    }

    if (DvsecHeader.DesignatedVendorSpecificHeader1.Bits.DvsecVendorId == CXL_DVSEC_VENDOR_ID) {
      *Offset = DvsecOffset;
      if (NextCap != NULL) {
        *NextCap = NextCapOffset;
      }

      return EFI_SUCCESS;
    }

    DvsecOffset = NextCapOffset;
  } while (NextCapOffset != 0);

  return EFI_NOT_FOUND;
}

/**
  Read the DVSEC ID from the CXL DVSEC capability that starts at the
  given offset.

  @param[in] PciIo        Pci Io Protocol.
  @param[in] Offset       Offset to the CXL DVSEC capability.
  @param[out] CxlDvsecId  The CXL DVSEC ID.

  @retval EFI_SUCCESS            Successfully read the CXL DVSEC ID.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or CxlDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibGetCxlDvsecId (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               CxlDvsecOffset,
  OUT UINT16              *CxlDvsecId
  )
{
  EFI_STATUS                                                    Status;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_DESIGNATED_VENDOR_SPECIFIC  DvsecHeader;

  if ((PciIo == NULL) || (CxlDvsecId == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  // Read the CXL DVSEC ID
  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint16,
                        CxlDvsecOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DESIGNATED_VENDOR_SPECIFIC, DesignatedVendorSpecificHeader2),
                        1,
                        &DvsecHeader.DesignatedVendorSpecificHeader2
                        );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  *CxlDvsecId = DvsecHeader.DesignatedVendorSpecificHeader2.Bits.DvsecId;
  return EFI_SUCCESS;
}

/**
  Read the DVSEC Revision from the CXL DVSEC capability that starts at the
  given offset.

  @param[in] PciIo              Pci Io Protocol.
  @param[in] Offset             Offset to the CXL DVSEC capability.
  @param[out] CxlDvsecRevision  The CXL DVSEC Revision.

  @retval EFI_SUCCESS            Successfully read the CXL DVSEC Revision.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or CxlDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibGetCxlDvsecRevision (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               CxlDvsecOffset,
  OUT INT8                *CxlDvsecRevision
  )
{
  EFI_STATUS                                                    Status;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_DESIGNATED_VENDOR_SPECIFIC  DvsecHeader;

  if ((PciIo == NULL) || (CxlDvsecRevision == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  // Read the CXL DVSEC Revision
  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint32,
                        CxlDvsecOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DESIGNATED_VENDOR_SPECIFIC, DesignatedVendorSpecificHeader1),
                        1,
                        &DvsecHeader.DesignatedVendorSpecificHeader1
                        );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  *CxlDvsecRevision = DvsecHeader.DesignatedVendorSpecificHeader1.Bits.DvsecRevision;
  return EFI_SUCCESS;
}

/**
  Search for a CXL DVSEC capability with the given CXL DVSEC ID starting at
  the given capability offset.

  When searching for multiple capabilities, pass in the NextCap
  offset from the previous call as the starting offset to continue the search.

  @param[in] PciIo       Pci Io Protocol.
  @param[in] CxlDvsecId  The CXL DVSEC ID to locate.
  @param[in] Offset      Starting offset on entry, found offset on success.
  @param[out] NextCap    Offset to the next capability.

  @retval EFI_SUCCESS            Successfully read the CXL DVSEC ID.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or Offset is NULL.
  @retval EFI_NOT_FOUND          CXL DVSEC ID not found.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlDvsecId (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT16               CxlDvsecId,
  IN OUT UINT32           *Offset,
  OUT UINT32              *NextCap OPTIONAL
  )
{
  EFI_STATUS  Status;
  UINT32      DvsecOffset;
  UINT32      NextCapOffset;
  UINT16      DvsecId;

  if ((PciIo == NULL) || (Offset == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  DvsecOffset = *Offset;

  do {
    //
    // Mask it to DWORD alignment per PCI spec
    //
    DvsecOffset &= 0xFFC;

    // Find the next CXL DVSEC capability

    Status = CxlLibLocateCxlDvsec (
               PciIo,
               &DvsecOffset,
               &NextCapOffset
               );
    if (EFI_ERROR (Status)) {
      break;
    }

    Status = CxlLibGetCxlDvsecId (
               PciIo,
               DvsecOffset,
               &DvsecId
               );
    if (EFI_ERROR (Status)) {
      break;
    }

    if (DvsecId == CxlDvsecId) {
      *Offset = DvsecOffset;
      if (NextCap != NULL) {
        *NextCap = NextCapOffset;
      }

      return EFI_SUCCESS;
    }

    DvsecOffset = NextCapOffset;
  } while (NextCapOffset != 0);

  return EFI_NOT_FOUND;
}

/**
  Search for CXL DVSEC capabilities with the given CXL DVSEC IDs starting at
  the given capability offset.

  Note: if multiple capabilities with the same CXL DVSEC ID are found, only
  the last one will be returned.

  Note: if a CXL DVSEC ID is specified multiple times in the list, only the
  first one will be used.

  Note: if an ID is not found, the offset for that ID will be unmodified.

  @param[in] PciIo       Pci Io Protocol.
  @param[in] Count       The number of different CXL DVSEC IDs to locate.
  @param[in] CxlDvsecId  The list of CXL DVSEC IDs to locate.
  @param[out] Offsets    The list of CXL DVSEC IDs offsets found.
  @param[out] Revisions  The list of CXL DVSEC ID Revisions found. Set to -1
                         if there was an error getting the revision.

  @retval EFI_SUCCESS            Successfully found at least one requested CXL DVSEC ID.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL, CxlDvsecIds is NULL or Count is 0.
  @retval EFI_NOT_FOUND          None of the requested CXL DVSEC IDs was found.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibFindCxlDvsecIds (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               Count,
  IN UINT16               *CxlDvsecIds,
  OUT UINT32              *Offsets OPTIONAL,
  OUT INT8                *Revisions OPTIONAL
  )
{
  EFI_STATUS  Status;
  UINT32      DvsecOffset;
  UINT32      NextCapOffset;
  UINT16      DvsecId;
  UINT32      IdsIndex;
  BOOLEAN     Found = FALSE;
  INT8        Revision;

  if (Count == 0) {
    return EFI_INVALID_PARAMETER;
  }

  if ((PciIo == NULL) || (CxlDvsecIds == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  DvsecOffset = 0;

  do {
    //
    // Mask it to DWORD alignment per PCI spec
    //
    DvsecOffset &= 0xFFC;

    // Find the next CXL DVSEC capability

    Status = CxlLibLocateCxlDvsec (
               PciIo,
               &DvsecOffset,
               &NextCapOffset
               );
    if (EFI_ERROR (Status)) {
      break;
    }

    Status = CxlLibGetCxlDvsecId (
               PciIo,
               DvsecOffset,
               &DvsecId
               );
    if (EFI_ERROR (Status)) {
      break;
    }

    for (IdsIndex = 0; IdsIndex < Count; IdsIndex++) {
      if (DvsecId == CxlDvsecIds[IdsIndex]) {
        DEBUG ((DEBUG_VERBOSE, "%a: Found CXL DVSEC ID %u for DVSEC at offset 0x%x\n", __FUNCTION__, CxlDvsecIds[IdsIndex], DvsecOffset));
        Found = TRUE;
        if (Offsets != NULL) {
          Offsets[IdsIndex] = DvsecOffset;
        }

        if (Revisions != NULL) {
          Status = CxlLibGetCxlDvsecRevision (
                     PciIo,
                     DvsecOffset,
                     &Revision
                     );
          if (EFI_ERROR (Status)) {
            DEBUG ((DEBUG_ERROR, "%a: Error getting CXL DVSEC revision for ID %u: %r\n", __FUNCTION__, DvsecId, Status));
            Revisions[IdsIndex] = -1;
          } else {
            Revisions[IdsIndex] = Revision;
          }
        }
      }
    }

    DvsecOffset = NextCapOffset;
  } while (NextCapOffset != 0);

  return Found ? EFI_SUCCESS : EFI_NOT_FOUND;
}

/**
  Read the Port Status for the Flex Bus Port capability at the given offset.

  @param[in] PciIo                   Pci Io Protocol.
  @param[in] FlexBusPortDvsecOffset  Offset to the Flex Bus Port capability.
  @param[out] PortStatus             The Flex Bus Port Status.

  @retval EFI_SUCCESS            Successfully read the Flex Bus Port Status.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or FlexBusPortDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibGetPortStatus (
  IN EFI_PCI_IO_PROTOCOL                  *PciIo,
  IN UINT32                               FlexBusPortDvsecOffset,
  OUT CXL_3_2_DVSEC_FLEX_BUS_PORT_STATUS  *PortStatus
  )
{
  EFI_STATUS                   Status;
  CXL_1_1_DVSEC_FLEX_BUS_PORT  FlexBusPortDvsec;

  if ((PciIo == NULL) || (FlexBusPortDvsecOffset == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  // Read the Flex Bus Port Status
  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint16,
                        FlexBusPortDvsecOffset + OFFSET_OF (CXL_1_1_DVSEC_FLEX_BUS_PORT, PortStatus),
                        1,
                        &FlexBusPortDvsec.PortStatus
                        );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  PortStatus->Uint16 = FlexBusPortDvsec.PortStatus.Uint16;
  return EFI_SUCCESS;
}

/**
  Read the Device Control for the CXL Device capability at the given offset.

  @param[in] PciIo                   Pci Io Protocol.
  @param[in] DeviceDvsecOffset       Offset to the CXL Device capability.
  @param[out] DeviceControl          The CXL Device Control.

  @retval EFI_SUCCESS            Successfully read the CXL Device Control.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or DeviceDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibGetDeviceControl (
  IN EFI_PCI_IO_PROTOCOL                 *PciIo,
  IN UINT32                              DeviceDvsecOffset,
  OUT CXL_DVSEC_FLEX_BUS_DEVICE_CONTROL  *DeviceControl
  )
{
  EFI_STATUS                     Status;
  CXL_1_1_DVSEC_FLEX_BUS_DEVICE  DeviceDvsec;

  if ((PciIo == NULL) || (DeviceDvsecOffset == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  // Read the CXL Device Control
  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint16,
                        DeviceDvsecOffset + OFFSET_OF (CXL_1_1_DVSEC_FLEX_BUS_DEVICE, DeviceControl),
                        1,
                        &DeviceDvsec.DeviceControl
                        );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  DeviceControl->Uint16 = DeviceDvsec.DeviceControl.Uint16;
  return EFI_SUCCESS;
}

/**
  Write the Device Control for the CXL Device capability at the given offset.

  Note: Caller should do a get-modify-write to avoid corrupting RsvdP bits.

  @param[in] PciIo                   Pci Io Protocol.
  @param[in] DeviceDvsecOffset       Offset to the CXL Device capability.
  @param[in] DeviceControl           The CXL Device Control.

  @retval EFI_SUCCESS            Successfully wrote the CXL Device Control.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL or DeviceDvsecOffset is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibWriteDeviceControl (
  IN EFI_PCI_IO_PROTOCOL                *PciIo,
  IN UINT32                             DeviceDvsecOffset,
  IN CXL_DVSEC_FLEX_BUS_DEVICE_CONTROL  *DeviceControl
  )
{
  EFI_STATUS  Status;

  if ((PciIo == NULL) || (DeviceDvsecOffset == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  // Write the CXL Device Control
  Status = PciIo->Pci.Write (
                        PciIo,
                        EfiPciIoWidthUint16,
                        DeviceDvsecOffset + OFFSET_OF (CXL_1_1_DVSEC_FLEX_BUS_DEVICE, DeviceControl),
                        1,
                        DeviceControl
                        );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return EFI_SUCCESS;
}

/**
  Read the Register locator capability at the given offset.

  @param[in] PciIo                       Pci Io Protocol.
  @param[in] RegisterLocatorDvsecOffset  Offset to the Register locator capability.
  @param[inout] BlockCount               Pointer to the number of blocks. On exit, populated
                                         with the number of blocks in the Register locator.
  @param[out] Blocks                     Pointer to the memory to populate with the blocks.
                                         Set to NULL to retrieve the block count only.

  @retval EFI_SUCCESS            Successfully read the Register locator blocks.
  @retval EFI_INVALID_PARAMETER  PciIo or BlockCount is NULL or RegisterLocatorDvsecOffset is 0.
  @retval EFI_BUFFER_TOO_SMALL   The buffer is too small to hold the blocks.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibReadRegisterLocator (
  IN EFI_PCI_IO_PROTOCOL                         *PciIo,
  IN UINT32                                      RegisterLocatorDvsecOffset,
  IN OUT UINT32                                  *BlockCount,
  OUT CXL_DVSEC_REGISTER_LOCATOR_REGISTER_BLOCK  *Blocks OPTIONAL
  )
{
  EFI_STATUS                  Status;
  CXL_DVSEC_REGISTER_LOCATOR  RegisterLocatorDvsec;
  UINT32                      Count;

  if ((PciIo == NULL) || (RegisterLocatorDvsecOffset == 0) || (BlockCount == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  // Read the Register locator header
  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint32,
                        RegisterLocatorDvsecOffset + OFFSET_OF (CXL_DVSEC_REGISTER_LOCATOR, DvsecHeader1),
                        1,
                        &RegisterLocatorDvsec.DvsecHeader1
                        );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: Register locator header: 0x%x\n", __FUNCTION__, RegisterLocatorDvsec.DvsecHeader1.Uint32));
  DEBUG ((DEBUG_VERBOSE, "%a: Register locator length: 0x%x, revision: 0x%x, vendorid: 0x%x\n", __FUNCTION__, RegisterLocatorDvsec.DvsecHeader1.Bits.DvsecLength, RegisterLocatorDvsec.DvsecHeader1.Bits.DvsecRevision, RegisterLocatorDvsec.DvsecHeader1.Bits.DvsecVendorId));

  Count = (RegisterLocatorDvsec.DvsecHeader1.Bits.DvsecLength - OFFSET_OF (CXL_DVSEC_REGISTER_LOCATOR, RegisterBlock)) / sizeof (CXL_DVSEC_REGISTER_LOCATOR_REGISTER_BLOCK);
  DEBUG ((DEBUG_VERBOSE, "%a: Register locator count: %u\n", __FUNCTION__, Count));
  if ((*BlockCount == 0) || (Blocks == NULL)) {
    *BlockCount = Count;
    return EFI_SUCCESS;
  } else if (*BlockCount < Count) {
    *BlockCount = Count;
    return EFI_BUFFER_TOO_SMALL;
  } else {
    *BlockCount = Count;
  }

  Status = PciIo->Pci.Read (
                        PciIo,
                        EfiPciIoWidthUint32,
                        RegisterLocatorDvsecOffset + OFFSET_OF (CXL_DVSEC_REGISTER_LOCATOR, RegisterBlock),
                        Count * (sizeof (CXL_DVSEC_REGISTER_LOCATOR_REGISTER_BLOCK) / sizeof (UINT32)),
                        Blocks
                        );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return EFI_SUCCESS;
}

/**
  Search for a CXL Cachemem capability with the given CXL Capability ID
  within the specified 4KB region of Component Register space.

  @param[in] RegionBase          Base address of the 4KB component register space.
  @param[in] CxlCapabilityId     The CXL Capability ID to locate.
  @param[out] CapabilityAddress  Address of the capability's registers.
  @param[out] Version            Version of the capability.

  @retval EFI_SUCCESS            Successfully located CXL Cachemem capability.
  @retval EFI_INVALID_PARAMETER  RegionBase is 0.
  @retval EFI_NOT_FOUND          CXL Capability ID not found.
  @retval EFI_DEVICE_ERROR       Unable to locate CXL Cachemem capabilities for the region.
  @retval EFI_UNSUPPORTED        CXL Capability or Cachemem version not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlCachememCapabilityInRegion (
  IN UINT64   RegionBase,
  IN UINT16   CxlCapabilityId,
  OUT UINT64  *CapabilityAddress OPTIONAL,
  OUT INT8    *Version OPTIONAL
  )
{
  UINT64                         HeaderAddress = RegionBase;
  CXL_CAPABILITY_HEADER          CxlCapabilityHeader;
  CXL_GENERIC_CAPABILITY_HEADER  Capability;
  UINT32                         NumCapabilities;
  UINT32                         CapabilityIndex;

  if ((RegionBase == 0) || (RegionBase & (SIZE_4KB - 1))) {
    DEBUG ((DEBUG_ERROR, "%a: CXL Cachemem region base 0x%lx is zero or not 4KB aligned\n", __FUNCTION__, RegionBase));
    return EFI_INVALID_PARAMETER;
  }

  // Read the header
  CxlCapabilityHeader.Uint32 = MmioRead32 (HeaderAddress);

  if (CxlCapabilityHeader.Bits.CxlCapabilityId != CXL_CACHE_MEM_CAPABILITY_ID_CXL) {
    DEBUG ((DEBUG_ERROR, "%a: CXL Cachemem capability header not found\n", __FUNCTION__));
    return EFI_DEVICE_ERROR;
  }

  if ((CxlCapabilityHeader.Bits.CxlCapabilityVersion < 1) || (CxlCapabilityHeader.Bits.CxlCacheMemVersion < 1)) {
    DEBUG ((DEBUG_ERROR, "CXL Capability or Cachemem version not supported\n"));
    return EFI_UNSUPPORTED;
  }

  NumCapabilities = CxlCapabilityHeader.Bits.ArraySize;

  DEBUG ((DEBUG_VERBOSE, "%a: NumCapabilities = %u\n", __FUNCTION__, NumCapabilities));
  for (CapabilityIndex = 1; CapabilityIndex <= NumCapabilities; CapabilityIndex++) {
    HeaderAddress     = RegionBase + (CapabilityIndex * sizeof (CXL_GENERIC_CAPABILITY_HEADER));
    Capability.Uint32 = MmioRead32 (HeaderAddress);
    DEBUG ((DEBUG_VERBOSE, "%a: Capability %u: 0x%x\n", __FUNCTION__, CapabilityIndex, Capability.Uint32));
    DEBUG ((DEBUG_VERBOSE, "%a: Id = 0x%x, Version = 0x%x, Pointer = 0x%x\n", __FUNCTION__, Capability.Bits.CxlCapabilityId, Capability.Bits.CxlCapabilityVersion, Capability.Bits.CxlCapabilityPointer));
    if (Capability.Bits.CxlCapabilityId == CxlCapabilityId) {
      break;
    }
  }

  if (CapabilityIndex > NumCapabilities) {
    return EFI_NOT_FOUND;
  }

  if (CapabilityAddress != NULL) {
    *CapabilityAddress = RegionBase + Capability.Bits.CxlCapabilityPointer;
  }

  if (Version != NULL) {
    *Version = Capability.Bits.CxlCapabilityVersion;
  }

  return EFI_SUCCESS;
}

/**
  Search for a CXL Cachemem capability with the given CXL Capability ID.

  @param[in] ComponentBase       Base address of the component registers.
  @param[in] CxlCapabilityId     The CXL Capability ID to locate.
  @param[out] CapabilityAddress  Address of the capability's registers.
  @param[out] Version            Version of the capability.

  @retval EFI_SUCCESS            Successfully located CXL Cachemem capability.
  @retval EFI_INVALID_PARAMETER  ComponentBase is 0.
  @retval EFI_NOT_FOUND          CXL Capability ID not found.
  @retval EFI_DEVICE_ERROR       Unable to locate CXL Cachemem capabilities.
  @retval EFI_UNSUPPORTED        CXL Capability or Cachemem version not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlCachememCapability (
  IN UINT64   ComponentBase,
  IN UINT16   CxlCapabilityId,
  OUT UINT64  *CapabilityAddress OPTIONAL,
  OUT INT8    *Version OPTIONAL
  )
{
  EFI_STATUS                           Status;
  UINT64                               HeaderAddress = ComponentBase + CXL_COMPONENT_REGISTER_RANGE_OFFSET_CACHE_MEM + CXL_CAPABILITY_HEADER_OFFSET;
  UINT64                               LocalCapabilityAddress;
  CXL_CAPABILITY_HEADER                CxlCapabilityHeader;
  UINT16                               CxlExtendedCapabilityId;
  CXL_CM_EXTENTED_REGISTER_CAPABILITY  CxlExtendedCapability;
  UINT32                               ExtendedCapabilityRegionIndex;

  if (ComponentBase == 0) {
    return EFI_INVALID_PARAMETER;
  }

  // Read the header
  CxlCapabilityHeader.Uint32 = MmioRead32 (HeaderAddress);

  if (CxlCapabilityHeader.Bits.CxlCapabilityId != CXL_CACHE_MEM_CAPABILITY_ID_CXL) {
    DEBUG ((DEBUG_ERROR, "%a: CXL Cachemem capability header not found\n", __FUNCTION__));
    DEBUG ((DEBUG_ERROR, "%a: CXL Cachemem capability Header address 0x%lx, Header Value 0x%x\n", __FUNCTION__, HeaderAddress, CxlCapabilityHeader.Uint32));
    return EFI_DEVICE_ERROR;
  }

  if ((CxlCapabilityHeader.Bits.CxlCapabilityVersion < 1) || (CxlCapabilityHeader.Bits.CxlCacheMemVersion < 1)) {
    DEBUG ((DEBUG_ERROR, "%a: CXL Capability or Cachemem version not supported. Found CXL Capability version %d and Cachemem version %d\n", __FUNCTION__, CxlCapabilityHeader.Bits.CxlCapabilityVersion, CxlCapabilityHeader.Bits.CxlCacheMemVersion));
    return EFI_UNSUPPORTED;
  }

  // Don't need to search if asking for the header itself
  if (CxlCapabilityId == CXL_CACHE_MEM_CAPABILITY_ID_CXL) {
    if (CapabilityAddress != NULL) {
      *CapabilityAddress = HeaderAddress;
    }

    if (Version != NULL) {
      *Version = CxlCapabilityHeader.Bits.CxlCapabilityVersion;
    }

    return EFI_SUCCESS;
  }

  if (CxlCapabilityId > CXL_CACHE_MEM_CAPABILITY_ID_EXTENDED) {
    CxlExtendedCapabilityId = CxlCapabilityId;
    CxlCapabilityId         = CXL_CACHE_MEM_CAPABILITY_ID_EXTENDED;
  } else {
    CxlExtendedCapabilityId = 0;
  }

  Status = CxlLibLocateCxlCachememCapabilityInRegion (HeaderAddress, CxlCapabilityId, &LocalCapabilityAddress, Version);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Error locating CXL Cachemem capability ID 0x%u region: %r\n", __FUNCTION__, CxlCapabilityId, Status));
    return Status;
  }

  // Search the extended capabilities if needed
  if (CxlExtendedCapabilityId != 0) {
    CxlExtendedCapability.Uint32 = MmioRead32 (LocalCapabilityAddress);
    if (CxlExtendedCapability.Bits.ExtendedRangesBitmap & CXL_CM_EXTENTED_RANGES_BITMAP) {
      // Bits 0, 1, and 14 are reserved
      for (ExtendedCapabilityRegionIndex = 2; ExtendedCapabilityRegionIndex < (SIZE_64KB/SIZE_4KB); ExtendedCapabilityRegionIndex++) {
        if (ExtendedCapabilityRegionIndex == 14) {
          continue;
        }

        if (CxlExtendedCapability.Bits.ExtendedRangesBitmap & (1 << ExtendedCapabilityRegionIndex)) {
          Status = CxlLibLocateCxlCachememCapabilityInRegion (ComponentBase + (SIZE_4KB * ExtendedCapabilityRegionIndex), CxlExtendedCapabilityId, &LocalCapabilityAddress, Version);
          if (EFI_ERROR (Status) && (Status != EFI_NOT_FOUND)) {
            DEBUG ((DEBUG_ERROR, "%a: Error reading CXL Cachemem extended capability region %u: %r\n", __FUNCTION__, ExtendedCapabilityRegionIndex, Status));
            return Status;
          } else if (!EFI_ERROR (Status)) {
            break;
          }
        }
      }
    }
  }

  if (CapabilityAddress != NULL) {
    *CapabilityAddress = LocalCapabilityAddress;
  }

  return EFI_SUCCESS;
}

/**
  Search for a CXL Device capability header with the given CXL Capability ID.

  @param[in] PciIo                     Pci Io Protocol if McapType needs to be inferred.
  @param[in] DeviceBase                Base address of the Device Registers.
  @param[in] McapId                    The Mcap ID to locate.
  @param[in] McapType                  The Mcap Type to locate.
  @param[out] CapabilityHeaderAddress  Address of the capability's header.
  @param[out] Version                  Version of the capability.

  @retval EFI_SUCCESS            Successfully located CXL Device capability header.
  @retval EFI_INVALID_PARAMETER  DeviceBase is 0.
  @retval EFI_NOT_FOUND          Mcap ID not found.
  @retval EFI_DEVICE_ERROR       Unable to locate Mcap header.
  @retval EFI_UNSUPPORTED        Mcap Type or Device version not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibLocateCxlDeviceCapabilityHeader (
  IN EFI_PCI_IO_PROTOCOL  *PciIo OPTIONAL,
  IN UINT64               DeviceBase,
  IN UINT16               McapId,
  IN UINT8                McapType,
  OUT UINT64              *CapabilityHeaderAddress OPTIONAL,
  OUT INT8                *Version OPTIONAL
  )
{
  EFI_STATUS  Status;

  DEBUG ((DEBUG_VERBOSE, "%a: DeviceBase = 0x%lx\n", __FUNCTION__, DeviceBase));

  if (DeviceBase == 0) {
    return EFI_INVALID_PARAMETER;
  }

  Status = PcieLibLocateMcapHeader (PciIo, DeviceBase, McapId, McapType, PCIE_CXL_VENDOR_ID, CapabilityHeaderAddress, Version);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return EFI_SUCCESS;
}

/** Decode Hdm Decoder Count

  @param[in] EncodedHdmDecoderCount  Encoded number of HDM decoders.
  @param[out] HdmDecoderCount        Decoded number of HDM decoders.

  @retval EFI_SUCCESS            Successfully decoded HDM decoder count.
  @retval EFI_INVALID_PARAMETER  HdmDecoderCount is 0.
  @retval EFI_UNSUPPORTED        HDM decoder count is not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibDecodeHdmDecoderCount (
  IN UINT8   EncodedHdmDecoderCount,
  OUT UINT8  *HdmDecoderCount
  )
{
  if (HdmDecoderCount == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: HdmDecoderCount pointer is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  switch (EncodedHdmDecoderCount) {
    case 0x0:
      *HdmDecoderCount = 1;
      break;
    case 0x1:
      *HdmDecoderCount = 2;
      break;
    case 0x2:
      *HdmDecoderCount = 4;
      break;
    case 0x3:
      *HdmDecoderCount = 6;
      break;
    case 0x4:
      *HdmDecoderCount = 8;
      break;
    case 0x5:
      *HdmDecoderCount = 10;
      break;
    case 0x6:
      *HdmDecoderCount = 12;
      break;
    case 0x7:
      *HdmDecoderCount = 14;
      break;
    case 0x8:
      *HdmDecoderCount = 16;
      break;
    case 0x9:
      *HdmDecoderCount = 20;
      break;
    case 0xA:
      *HdmDecoderCount = 24;
      break;
    case 0xB:
      *HdmDecoderCount = 28;
      break;
    case 0xC:
      *HdmDecoderCount = 32;
      break;

    default:
      return EFI_UNSUPPORTED;
  }

  return EFI_SUCCESS;
}

/**
  Read HDM decoder count from the HDM capability registers.

  @param[in] HdmCapabilityBase   Base address of the HDM capability registers.
  @param[out] HdmDecoderCount    Number of HDM decoders.

  @retval EFI_SUCCESS            Successfully read HDM decoder count.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0.
  @retval EFI_UNSUPPORTED        HDM decoder count is not supported.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibReadHdmDecoderCount (
  IN UINT64  HdmCapabilityBase,
  OUT UINT8  *HdmDecoderCount
  )
{
  CXL_HDM_DECODER_CAPABILITY_REGISTER  HdmDecoderCapability;

  if (HdmCapabilityBase == 0) {
    return EFI_INVALID_PARAMETER;
  }

  HdmDecoderCapability.Uint32 = MmioRead32 (HdmCapabilityBase + CXL_HDM_DECODER_CAPABILITY_OFFSET);

  return CxlLibDecodeHdmDecoderCount (HdmDecoderCapability.Bits.DecoderCount, HdmDecoderCount);
}

/**
  Read CXL HDM Decoder Capability Register.

  @param[in] HdmCapabilityBase      Base address of the HDM capability registers.
  @param[out] HdmDecoderCapability  Contents of the HDM Decoder Capability register.

  @retval EFI_SUCCESS            Successfully read HDM decoder capability register.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderCapability is NULL.

**/
EFI_STATUS
EFIAPI
CxlLibReadHdmDecoderCapability (
  IN UINT64                                HdmCapabilityBase,
  OUT CXL_HDM_DECODER_CAPABILITY_REGISTER  *HdmDecoderCapability
  )
{
  if ((HdmCapabilityBase == 0) || (HdmDecoderCapability == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  (*HdmDecoderCapability).Uint32 = MmioRead32 (HdmCapabilityBase + CXL_HDM_DECODER_CAPABILITY_OFFSET);
  return EFI_SUCCESS;
}

/**
  Read CXL HDM Decoder Global Control Register.

  @param[in] HdmCapabilityBase         Base address of the HDM capability registers.
  @param[out] HdmDecoderGlobalControl  Contents of the HDM Decoder Global Control register.

  @retval EFI_SUCCESS            Successfully read HDM decoder global control register.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderGlobalControl is NULL.

**/
EFI_STATUS
EFIAPI
CxlLibReadHdmDecoderGlobalControl (
  IN UINT64                                    HdmCapabilityBase,
  OUT CXL_HDM_DECODER_GLOBAL_CONTROL_REGISTER  *HdmDecoderGlobalControl
  )
{
  if ((HdmCapabilityBase == 0) || (HdmDecoderGlobalControl == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  (*HdmDecoderGlobalControl).Uint32 = MmioRead32 (HdmCapabilityBase + CXL_HDM_DECODER_GLOBAL_CONTROL_OFFSET);
  return EFI_SUCCESS;
}

/**
  Write CXL HDM Decoder Global Control Register.

  Note: Caller should do a read-modify-write to avoid corrupting RsvdP bits.

  @param[in] HdmCapabilityBase        Base address of the HDM capability registers.
  @param[in] HdmDecoderGlobalControl  Contents of the HDM Decoder Global Control register.

  @retval EFI_SUCCESS            Successfully wrote HDM decoder global control register.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderGlobalControl is NULL.

**/
EFI_STATUS
EFIAPI
CxlLibWriteHdmDecoderGlobalControl (
  IN UINT64                                   HdmCapabilityBase,
  IN CXL_HDM_DECODER_GLOBAL_CONTROL_REGISTER  *HdmDecoderGlobalControl
  )
{
  if ((HdmCapabilityBase == 0) || (HdmDecoderGlobalControl == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  MmioWrite32 (HdmCapabilityBase + CXL_HDM_DECODER_GLOBAL_CONTROL_OFFSET, HdmDecoderGlobalControl->Uint32);
  return EFI_SUCCESS;
}

/**
  Read CXL HDM Decoder N registers.

  @param[in] HdmCapabilityBase     Base address of the HDM capability registers.
  @param[in] HdmDecoderIndex       Which decoder registers to read.
  @param[out] HdmDecoderRegisters  Contents of the Decoder N registers.

  @retval EFI_SUCCESS            Successfully read HDM decoder N registers.
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderRegisters is NULL or HdmDecoderIndex is invalid.

**/
EFI_STATUS
EFIAPI
CxlLibReadHdmDecoderRegisters (
  IN UINT64            HdmCapabilityBase,
  IN UINT8             HdmDecoderIndex,
  OUT CXL_HDM_DECODER  *HdmDecoderRegisters
  )
{
  EFI_STATUS  Status;
  UINT8       HdmDecoderCount;

  if ((HdmCapabilityBase == 0) || (HdmDecoderRegisters == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = CxlLibReadHdmDecoderCount (HdmCapabilityBase, &HdmDecoderCount);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (HdmDecoderIndex >= HdmDecoderCount) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid HdmDecoderIndex %u (count is %u)\n", __FUNCTION__, HdmDecoderIndex, HdmDecoderCount));
    return EFI_INVALID_PARAMETER;
  }

  // Read Decoder N registers
  DEBUG ((DEBUG_VERBOSE, "%a: Reading CXL HDM decoder N=%u registers\n", __FUNCTION__, HdmDecoderIndex));
  DEBUG ((DEBUG_VERBOSE, "%a: StartAddress = 0x%lx, Length = 0x%lx, BufferAddress = 0x%lx\n", __FUNCTION__, HdmCapabilityBase + CXL_HDM_DECODER_N_REGS_OFFSET (HdmDecoderIndex), OFFSET_OF (CXL_HDM_DECODER, Reserved), (UINT32 *)HdmDecoderRegisters));
  MmioReadBuffer32 (HdmCapabilityBase + CXL_HDM_DECODER_N_REGS_OFFSET (HdmDecoderIndex), OFFSET_OF (CXL_HDM_DECODER, Reserved), (UINT32 *)HdmDecoderRegisters);

  return EFI_SUCCESS;
}

/**
  Write CXL HDM Decoder N registers.

  Note: Caller should do a read-modify-write to avoid corrupting RsvdP bits.

  Note: if the Commit bit is set, this bit will be set last and an error will be return if the commit failed.

  @param[in] HdmCapabilityBase    Base address of the HDM capability registers.
  @param[in] HdmDecoderIndex      Which decoder registers to write.
  @param[in] HdmDecoderRegisters  Contents of the Decoder N registers.

  @retval EFI_SUCCESS            Successfully wrote HDM decoder N registers (and possibly committed them).
  @retval EFI_INVALID_PARAMETER  HdmCapabilityBase is 0 or HdmDecoderRegisters is NULL or HdmDecoderIndex is invalid.
  @retval EFI_DEVICE_ERROR       Failed to commit HDM decoder N registers.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlLibWriteHdmDecoderRegisters (
  IN UINT64           HdmCapabilityBase,
  IN UINT8            HdmDecoderIndex,
  IN CXL_HDM_DECODER  *HdmDecoderRegisters
  )
{
  EFI_STATUS                        Status;
  UINT8                             HdmDecoderCount;
  UINT64                            HdmDecoderBase;
  CXL_HDM_DECODER_CONTROL_REGISTER  HdmDecoderControl;
  UINT32                            MillisecondDelayCounter;

  if ((HdmCapabilityBase == 0) || (HdmDecoderRegisters == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  Status = CxlLibReadHdmDecoderCount (HdmCapabilityBase, &HdmDecoderCount);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (HdmDecoderIndex >= HdmDecoderCount) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid HdmDecoderIndex %u (count is %u)\n", __FUNCTION__, HdmDecoderIndex, HdmDecoderCount));
    return EFI_INVALID_PARAMETER;
  }

  // Save off the control before we clear the commit bit
  HdmDecoderControl.Uint32 = HdmDecoderRegisters->DecoderControl.Uint32;
  if (HdmDecoderRegisters->DecoderControl.Bits.Commit) {
    HdmDecoderRegisters->DecoderControl.Bits.Commit = 0;
  }

  // Write Decoder N registers
  HdmDecoderBase = HdmCapabilityBase + CXL_HDM_DECODER_N_REGS_OFFSET (HdmDecoderIndex);
  // Make sure we only write up to but not including the reserved region
  MmioWriteBuffer32 (HdmDecoderBase, OFFSET_OF (CXL_HDM_DECODER, Reserved), (UINT32 *)HdmDecoderRegisters);

  if (HdmDecoderControl.Bits.Commit) {
    // Restore the control register
    HdmDecoderRegisters->DecoderControl.Uint32 = HdmDecoderControl.Uint32;

    // Commit the changes
    MmioWrite32 (HdmDecoderBase + OFFSET_OF (CXL_HDM_DECODER, DecoderControl), HdmDecoderControl.Uint32);

    // Wait for the commit to complete
    MillisecondDelayCounter = 0;
    while (MillisecondDelayCounter < CXL_HDM_DECODER_COMMIT_TIMEOUT_MS) {
      HdmDecoderControl.Uint32 = MmioRead32 (HdmDecoderBase + OFFSET_OF (CXL_HDM_DECODER, DecoderControl));
      if (HdmDecoderControl.Bits.Committed) {
        DEBUG ((
          DEBUG_VERBOSE,
          "%a: HDM decoder N=%u registers committed, LockOnCommit: %u, BaseAddress: 0x%lx, Size: 0x%lx\n",
          __FUNCTION__,
          HdmDecoderIndex,
          HdmDecoderRegisters->DecoderControl.Bits.LockOnCommit,
          HDM_DECODER_BASE_FROM_BASE_HIGH_AND_BASE_LOW (HdmDecoderRegisters->DecoderBaseHigh.Bits.MemoryBaseHigh, HdmDecoderRegisters->DecoderBaseLow.Bits.MemoryBaseLow),
          HDM_DECODER_SIZE_FROM_SIZE_HIGH_AND_SIZE_LOW (HdmDecoderRegisters->DecoderSizeHigh.Bits.MemorySizeHigh, HdmDecoderRegisters->DecoderSizeLow.Bits.MemorySizeLow)
          ));
        return EFI_SUCCESS;
      } else if (HdmDecoderControl.Bits.ErrorNotCommitted) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to commit HDM decoder N=%u registers due to error\n", __FUNCTION__, HdmDecoderIndex));
        return EFI_DEVICE_ERROR;
      }

      MicroSecondDelay (MS_TO_US (1));
      MillisecondDelayCounter++;
    }

    DEBUG ((DEBUG_ERROR, "%a: Failed to commit HDM decoder N=%u registers and also didn't see a commit error within %d ms\n", __FUNCTION__, HdmDecoderIndex, CXL_HDM_DECODER_COMMIT_TIMEOUT_MS));

    DEBUG_CODE_BEGIN ();
    {
      CXL_HDM_DECODER  DebugHdmDecoderRegisters;
      Status = CxlLibReadHdmDecoderRegisters (HdmCapabilityBase, HdmDecoderIndex, &DebugHdmDecoderRegisters);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to read CXL HDM decoder registers after commit timed out: %r\n", __FUNCTION__, Status));
        return Status;
      }

      DEBUG ((DEBUG_VERBOSE, "%a: HDM decoder register DecoderBaseLow was read as 0x%x after commit timed out\n", __FUNCTION__, DebugHdmDecoderRegisters.DecoderBaseLow.Uint32));
      DEBUG ((DEBUG_VERBOSE, "%a: HDM decoder register DecoderBaseHigh was read as 0x%x after commit timed out\n", __FUNCTION__, DebugHdmDecoderRegisters.DecoderBaseHigh.Uint32));
      DEBUG ((DEBUG_VERBOSE, "%a: HDM decoder register DecoderSizeLow was read as 0x%x after commit timed out\n", __FUNCTION__, DebugHdmDecoderRegisters.DecoderSizeLow.Uint32));
      DEBUG ((DEBUG_VERBOSE, "%a: HDM decoder register DecoderSizeHigh was read as 0x%x after commit timed out\n", __FUNCTION__, DebugHdmDecoderRegisters.DecoderSizeHigh.Uint32));
      DEBUG ((DEBUG_VERBOSE, "%a: HDM decoder register DecoderControl was read as 0x%x after commit timed out\n", __FUNCTION__, DebugHdmDecoderRegisters.DecoderControl.Uint32));
      DEBUG ((DEBUG_VERBOSE, "%a: HDM decoder register DecoderTargetListDpaSkipLow was read as 0x%x after commit timed out\n", __FUNCTION__, DebugHdmDecoderRegisters.DecoderTargetListDpaSkipLow.TargetListLow.Uint32));
      DEBUG ((DEBUG_VERBOSE, "%a: HDM decoder register DecoderTargetListDpaSkipHigh was read as 0x%x after commit timed out\n", __FUNCTION__, DebugHdmDecoderRegisters.DecoderTargetListDpaSkipHigh.TargetListHigh.Uint32));
    }
    DEBUG_CODE_END ();
    return EFI_DEVICE_ERROR;
  }

  return EFI_SUCCESS;
}

/**
  Decode the interleave granularity from the CXL HDM Decoder Control register.

  @param[in] EncodedInterleaveGranularity The encoded interleave granularity.
  @param[out] InterleaveGranularity       The decoded interleave granularity.

  @retval EFI_SUCCESS            Successfully decoded the interleave granularity.
  @retval EFI_INVALID_PARAMETER  EncodedInterleaveGranularity is not supported.
**/
EFI_STATUS
EFIAPI
CxlLibDecodeHdmDecoderInterleaveGranularity (
  IN UINT8    EncodedInterleaveGranularity,
  OUT UINT16  *InterleaveGranularity
  )
{
  switch (EncodedInterleaveGranularity) {
    case CXL_HDM_DECODER_INTERLEAVE_GRANULE_256:
      *InterleaveGranularity = 256;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_GRANULE_512:
      *InterleaveGranularity = 512;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_GRANULE_1024:
      *InterleaveGranularity = 1024;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_GRANULE_2048:
      *InterleaveGranularity = 2048;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_GRANULE_4096:
      *InterleaveGranularity = 4096;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_GRANULE_8192:
      *InterleaveGranularity = 8192;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_GRANULE_16384:
      *InterleaveGranularity = 16384;
      break;
    default:
      return EFI_INVALID_PARAMETER;
  }

  return EFI_SUCCESS;
}

/**
  Encode the interleave granularity into the CXL HDM Decoder Control register.

  @param[in] InterleaveGranularity The interleave granularity.
  @param[out] EncodedInterleaveGranularity The encoded interleave granularity.

  @retval EFI_SUCCESS            Successfully encoded the interleave granularity.
  @retval EFI_INVALID_PARAMETER  InterleaveGranularity is not supported.
**/
EFI_STATUS
EFIAPI
CxlLibEncodeHdmDecoderInterleaveGranularity (
  IN UINT16  InterleaveGranularity,
  OUT UINT8  *EncodedInterleaveGranularity
  )
{
  switch (InterleaveGranularity) {
    case 256:
      *EncodedInterleaveGranularity = CXL_HDM_DECODER_INTERLEAVE_GRANULE_256;
      break;
    case 512:
      *EncodedInterleaveGranularity = CXL_HDM_DECODER_INTERLEAVE_GRANULE_512;
      break;
    case 1024:
      *EncodedInterleaveGranularity = CXL_HDM_DECODER_INTERLEAVE_GRANULE_1024;
      break;
    case 2048:
      *EncodedInterleaveGranularity = CXL_HDM_DECODER_INTERLEAVE_GRANULE_2048;
      break;
    case 4096:
      *EncodedInterleaveGranularity = CXL_HDM_DECODER_INTERLEAVE_GRANULE_4096;
      break;
    case 8192:
      *EncodedInterleaveGranularity = CXL_HDM_DECODER_INTERLEAVE_GRANULE_8192;
      break;
    case 16384:
      *EncodedInterleaveGranularity = CXL_HDM_DECODER_INTERLEAVE_GRANULE_16384;
      break;
    default:
      return EFI_INVALID_PARAMETER;
  }

  return EFI_SUCCESS;
}

/**
  Decode the interleave ways from the CXL HDM Decoder Control register.

  @param[in] EncodedInterleaveWays The encoded interleave ways.
  @param[out] InterleaveWays       The decoded interleave ways.

  @retval EFI_SUCCESS            Successfully decoded the interleave ways.
  @retval EFI_INVALID_PARAMETER  EncodedInterleaveWays is not supported.

**/
EFI_STATUS
EFIAPI
CxlLibDecodeHdmDecoderInterleaveWays (
  IN UINT8   EncodedInterleaveWays,
  OUT UINT8  *InterleaveWays
  )
{
  switch (EncodedInterleaveWays) {
    case CXL_HDM_DECODER_INTERLEAVE_WAYS_1:
      *InterleaveWays = 1;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_WAYS_2:
      *InterleaveWays = 2;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_WAYS_3:
      *InterleaveWays = 3;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_WAYS_4:
      *InterleaveWays = 4;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_WAYS_6:
      *InterleaveWays = 6;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_WAYS_8:
      *InterleaveWays = 8;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_WAYS_12:
      *InterleaveWays = 12;
      break;
    case CXL_HDM_DECODER_INTERLEAVE_WAYS_16:
      *InterleaveWays = 16;
      break;
    default:
      return EFI_INVALID_PARAMETER;
  }

  return EFI_SUCCESS;
}

/**
  Encode the interleave ways into the CXL HDM Decoder Control register.

  @param[in] InterleaveWays         The number of interleave ways.
  @param[out] EncodedInterleaveWays The encoded interleave ways.

  @retval EFI_SUCCESS            Successfully encoded the interleave ways.
  @retval EFI_INVALID_PARAMETER  InterleaveWays is not supported.

**/
EFI_STATUS
EFIAPI
CxlLibEncodeHdmDecoderInterleaveWays (
  IN UINT8   InterleaveWays,
  OUT UINT8  *EncodedInterleaveWays
  )
{
  switch (InterleaveWays) {
    case 1:
      *EncodedInterleaveWays = CXL_HDM_DECODER_INTERLEAVE_WAYS_1;
      break;
    case 2:
      *EncodedInterleaveWays = CXL_HDM_DECODER_INTERLEAVE_WAYS_2;
      break;
    case 3:
      *EncodedInterleaveWays = CXL_HDM_DECODER_INTERLEAVE_WAYS_3;
      break;
    case 4:
      *EncodedInterleaveWays = CXL_HDM_DECODER_INTERLEAVE_WAYS_4;
      break;
    case 6:
      *EncodedInterleaveWays = CXL_HDM_DECODER_INTERLEAVE_WAYS_6;
      break;
    case 8:
      *EncodedInterleaveWays = CXL_HDM_DECODER_INTERLEAVE_WAYS_8;
      break;
    case 12:
      *EncodedInterleaveWays = CXL_HDM_DECODER_INTERLEAVE_WAYS_12;
      break;
    case 16:
      *EncodedInterleaveWays = CXL_HDM_DECODER_INTERLEAVE_WAYS_16;
      break;
    default:
      return EFI_INVALID_PARAMETER;
  }

  return EFI_SUCCESS;
}

/**
  Program the HDM decoders for a given component.

  @param[in] ComponentRegistersBase The base address of the component registers for the device or HB/Switch.
  @param[in] IsDevice               TRUE if the component is a device, FALSE if it is a HB/Switch.
  @param[in] PoisonOnDecodeError    TRUE to enable poison on decode errors, FALSE to disable.
  @param[in] SwVersion              The HDM Decoder Capability version of the software that is calling this API.
  @param[in] HdmDecoderInfoCount    The number of HDM decoder information structures.
  @param[in] HdmDecoderInfo         An array of HDM decoder information structures. The array must be sorted by Base address.

  @retval EFI_SUCCESS            Successfully programmed the HDM decoders.
  @retval EFI_INVALID_PARAMETER  HdmDecoderInfoCount is greater than the number of decoders supported by the component.
  @retval EFI_UNSUPPORTED        The HDM decoder capability is not supported by the component.

**/
EFI_STATUS
EFIAPI
CxlLibProgramHdmDecoders (
  IN UINT64                ComponentRegistersBase,
  IN BOOLEAN               IsDevice,
  IN BOOLEAN               PoisonOnDecodeError,
  IN UINT8                 SwVersion,
  IN UINT8                 HdmDecoderInfoCount,
  IN CXL_HDM_DECODER_INFO  *HdmDecoderInfo
  )
{
  EFI_STATUS                               Status;
  UINT64                                   HdmCapabilityBase;
  CXL_HDM_DECODER_CAPABILITY_REGISTER_V3   HdmDecoderCapability;
  INT8                                     HdmDecoderCapabilityVersion;
  UINT8                                    HdmDecoderIndex;
  CXL_HDM_DECODER                          HdmDecoderRegisters;
  CXL_HDM_DECODER_CONTROL_REGISTER_V3      *HdmDecoderControl;
  CXL_HDM_DECODER_GLOBAL_CONTROL_REGISTER  HdmDecoderGlobalControl;
  UINT8                                    HdmDecoderCount;
  UINT8                                    UioDecoderCount;
  UINT32                                   TargetIndex;
  UINT32                                   TargetIndex2;
  UINT8                                    EncodedValue;

  Status = CxlLibLocateCxlCachememCapability (ComponentRegistersBase, CXL_CACHE_MEM_CAPABILITY_ID_HDM_DECODER, &HdmCapabilityBase, &HdmDecoderCapabilityVersion);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate CXL Cachemem capability: %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (SwVersion > HdmDecoderCapabilityVersion) {
    DEBUG ((DEBUG_WARN, "%a: SwVersion %u is greater than HdmDecoderCapabilityVersion %u. Some features may be ignored during programming.\n", __FUNCTION__, SwVersion, HdmDecoderCapabilityVersion));
  } else if (SwVersion < HdmDecoderCapabilityVersion) {
    DEBUG ((DEBUG_INFO, "%a: SwVersion %u is less than HdmDecoderCapabilityVersion %u.\n", __FUNCTION__, SwVersion, HdmDecoderCapabilityVersion));
    // Don't modify fields that SW doesn't know about
    HdmDecoderCapabilityVersion = SwVersion;
  }

  // Check what version this library supports
  if (HdmDecoderCapabilityVersion > CXL_LIB_HDM_DECODER_CAPABILITY_SUPPORTED_VERSION) {
    DEBUG ((DEBUG_WARN, "%a: HdmDecoderCapabilityVersion %u is greater than CXL_LIB_HDM_DECODER_CAPABILITY_SUPPORTED_VERSION %u. Some features may be ignored during programming.\n", __FUNCTION__, HdmDecoderCapabilityVersion, CXL_LIB_HDM_DECODER_CAPABILITY_SUPPORTED_VERSION));
    HdmDecoderCapabilityVersion = CXL_LIB_HDM_DECODER_CAPABILITY_SUPPORTED_VERSION;
  }

  // Get the Capability Register
  Status = CxlLibReadHdmDecoderCapability (HdmCapabilityBase, (CXL_HDM_DECODER_CAPABILITY_REGISTER *)&HdmDecoderCapability);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to read CXL HDM decoder capability: %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Check number of decoders
  Status = CxlLibDecodeHdmDecoderCount (HdmDecoderCapability.Bits.DecoderCount, &HdmDecoderCount);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to decode CXL HDM decoder count: %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (HdmDecoderCount < HdmDecoderInfoCount) {
    DEBUG ((DEBUG_ERROR, "%a: HdmDecoderCount %u is less than HdmDecoderInfoCount %u\n", __FUNCTION__, HdmDecoderCount, HdmDecoderInfoCount));
    return EFI_UNSUPPORTED;
  }

  // Check PoisonOnDecodeError Capability
  if (PoisonOnDecodeError && !HdmDecoderCapability.Bits.PoisonOnDecodeErrorCapability) {
    DEBUG ((DEBUG_WARN, "%a: WARNING: PoisonOnDecodeError is requested but PoisonOnDecodeError capability is not set\n", __FUNCTION__));
  }

  UioDecoderCount = 0;
  for (HdmDecoderIndex = 0; HdmDecoderIndex < HdmDecoderInfoCount; HdmDecoderIndex++) {
    // Check Interleave Way capability
    if (((HdmDecoderInfo[HdmDecoderIndex].InterleaveWays == 16) && (!IsDevice || (HdmDecoderCapabilityVersion < 2) || (!HdmDecoderCapability.Bits.InterleaveWays16_Capable))) ||
        (((HdmDecoderInfo[HdmDecoderIndex].InterleaveWays == 12) || (HdmDecoderInfo[HdmDecoderIndex].InterleaveWays == 6) || (HdmDecoderInfo[HdmDecoderIndex].InterleaveWays == 3)) &&
         (!IsDevice || (HdmDecoderCapabilityVersion < 2) || (!HdmDecoderCapability.Bits.InterleaveWays3_6_12_Capable))))
    {
      DEBUG ((DEBUG_ERROR, "%a: InterleaveWays %u is not supported for decoder index %u\n", __FUNCTION__, HdmDecoderInfo[HdmDecoderIndex].InterleaveWays, HdmDecoderIndex));
      return EFI_UNSUPPORTED;
    }

    // Check for non-overlapping decoders
    if ((HdmDecoderIndex < (HdmDecoderInfoCount - 1)) && (HdmDecoderInfo[HdmDecoderIndex].Base + HdmDecoderInfo[HdmDecoderIndex].Size > HdmDecoderInfo[HdmDecoderIndex + 1].Base)) {
      DEBUG ((DEBUG_ERROR, "%a: Decoders overlap. Hdm[%u] = 0x%lx - 0x%lx, Hdm[%u] = 0x%lx - 0x%lx\n", __FUNCTION__, HdmDecoderIndex, HdmDecoderInfo[HdmDecoderIndex].Base, HdmDecoderInfo[HdmDecoderIndex].Base + HdmDecoderInfo[HdmDecoderIndex].Size, HdmDecoderIndex + 1, HdmDecoderInfo[HdmDecoderIndex + 1].Base, HdmDecoderInfo[HdmDecoderIndex + 1].Base + HdmDecoderInfo[HdmDecoderIndex + 1].Size));
      return EFI_UNSUPPORTED;
    }

    // Check UIO capability
    if (HdmDecoderInfo[HdmDecoderIndex].UIO) {
      UioDecoderCount++;
      if ((HdmDecoderCapabilityVersion < 3) || (!HdmDecoderCapability.Bits.UioCapable)) {
        DEBUG ((DEBUG_ERROR, "%a: UIO is requested but UIO capability is not set for decoder index %u\n", __FUNCTION__, HdmDecoderIndex));
        return EFI_UNSUPPORTED;
      }
    }

    // Check target count and uniqueness on non-devices
    if (!IsDevice) {
      if (HdmDecoderInfo[HdmDecoderIndex].InterleaveWays > HdmDecoderCapability.Bits.TargetCount) {
        DEBUG ((DEBUG_ERROR, "%a: InterleaveWays %u is greater than TargetCount %u for decoder index %u\n", __FUNCTION__, HdmDecoderInfo[HdmDecoderIndex].InterleaveWays, HdmDecoderCapability.Bits.TargetCount, HdmDecoderIndex));
        return EFI_UNSUPPORTED;
      }

      for (TargetIndex = 0; TargetIndex < HdmDecoderInfo[HdmDecoderIndex].InterleaveWays; TargetIndex++) {
        for (TargetIndex2 = TargetIndex + 1; TargetIndex2 < HdmDecoderInfo[HdmDecoderIndex].InterleaveWays; TargetIndex2++) {
          if (HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex] == HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex2]) {
            DEBUG ((DEBUG_ERROR, "%a: TargetList contents are not unique for decoder index %u. TargetList[%u] = 0x%x, TargetList[%u] = 0x%x\n", __FUNCTION__, HdmDecoderIndex, TargetIndex, HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex], TargetIndex2, HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex2]));
            return EFI_UNSUPPORTED;
          }
        }
      }
    } else if (HdmDecoderCapabilityVersion >= 3) {
      // Check coherency model on devices
      if ((HdmDecoderCapability.Bits.SupportedCoherencyModels == CXL_HDM_DECODER_COHERENCY_MODEL_HOST_ONLY_COHERENT) && (!HdmDecoderInfo[HdmDecoderIndex].HostOnlyCoherent)) {
        DEBUG ((DEBUG_ERROR, "%a: Only HostOnlyCoherent is supported but HostOnlyCoherent is not set for decoder index %u\n", __FUNCTION__, HdmDecoderIndex));
        return EFI_UNSUPPORTED;
      } else if ((HdmDecoderCapability.Bits.SupportedCoherencyModels == CXL_HDM_DECODER_COHERENCY_MODEL_DEVICE_COHERENT) && (HdmDecoderInfo[HdmDecoderIndex].HostOnlyCoherent)) {
        DEBUG ((DEBUG_ERROR, "%a: Only DeviceCoherent is supported but HostOnlyCoherent is set for decoder index %u\n", __FUNCTION__, HdmDecoderIndex));
        return EFI_UNSUPPORTED;
      }
    }
  }

  // Check UIO decoder count
  if ((HdmDecoderCapabilityVersion >= 3) && HdmDecoderCapability.Bits.UioCapable && (UioDecoderCount > HdmDecoderCapability.Bits.UioCapableDecoderCount)) {
    DEBUG ((DEBUG_ERROR, "%a: UioDecoderCount %u is greater than UioCapableDecoderCount %u\n", __FUNCTION__, UioDecoderCount, HdmDecoderCapability.Bits.UioCapableDecoderCount));
    return EFI_UNSUPPORTED;
  }

  // Checks are done, now enable HDM
  Status = CxlLibReadHdmDecoderGlobalControl (HdmCapabilityBase, &HdmDecoderGlobalControl);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to read CXL HDM decoder global control: %r\n", __FUNCTION__, Status));
    return Status;
  }

  if (IsDevice) {
    HdmDecoderGlobalControl.Bits.HdmDecoderEnable = 1;
  }

  HdmDecoderGlobalControl.Bits.PoisonOnDecodeErrorEnable = (PoisonOnDecodeError) ? 1 : 0;

  Status = CxlLibWriteHdmDecoderGlobalControl (HdmCapabilityBase, &HdmDecoderGlobalControl);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to write CXL HDM decoder global control: %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Program the decoders
  for (HdmDecoderIndex = 0; HdmDecoderIndex < HdmDecoderInfoCount; HdmDecoderIndex++) {
    // Read modify write is required to preserve the reserved bits
    Status = CxlLibReadHdmDecoderRegisters (HdmCapabilityBase, HdmDecoderIndex, &HdmDecoderRegisters);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to read CXL HDM decoder registers: %r\n", __FUNCTION__, Status));
      return Status;
    }

    // DecoderBase, DecoderSize
    HdmDecoderRegisters.DecoderBaseLow.Bits.MemoryBaseLow   = HDM_DECODER_BASE_LOW_FROM_BASE (HdmDecoderInfo[HdmDecoderIndex].Base);
    HdmDecoderRegisters.DecoderBaseHigh.Bits.MemoryBaseHigh = HDM_DECODER_BASE_HIGH_FROM_BASE (HdmDecoderInfo[HdmDecoderIndex].Base);
    HdmDecoderRegisters.DecoderSizeLow.Bits.MemorySizeLow   = HDM_DECODER_SIZE_LOW_FROM_SIZE (HdmDecoderInfo[HdmDecoderIndex].Size);
    HdmDecoderRegisters.DecoderSizeHigh.Bits.MemorySizeHigh = HDM_DECODER_SIZE_HIGH_FROM_SIZE (HdmDecoderInfo[HdmDecoderIndex].Size);

    // DecoderControl
    HdmDecoderControl = (CXL_HDM_DECODER_CONTROL_REGISTER_V3 *)&HdmDecoderRegisters.DecoderControl;
    Status            = CxlLibEncodeHdmDecoderInterleaveGranularity (HdmDecoderInfo[HdmDecoderIndex].InterleaveGranularity, &EncodedValue);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to encode CXL HDM decoder interleave granularity: %r\n", __FUNCTION__, Status));
      return Status;
    }

    HdmDecoderControl->Bits.InterleaveGranularity = EncodedValue;
    Status                                        = CxlLibEncodeHdmDecoderInterleaveWays (HdmDecoderInfo[HdmDecoderIndex].InterleaveWays, &EncodedValue);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to encode CXL HDM decoder interleave ways: %r\n", __FUNCTION__, Status));
      return Status;
    }

    HdmDecoderControl->Bits.InterleaveWays  = EncodedValue;
    HdmDecoderControl->Bits.LockOnCommit    = HdmDecoderInfo[HdmDecoderIndex].LockOnCommit;
    HdmDecoderControl->Bits.Commit          = 1;
    HdmDecoderControl->Bits.TargetRangeType = (HdmDecoderInfo[HdmDecoderIndex].HostOnlyCoherent) ? 1 : 0;
    if (HdmDecoderCapabilityVersion >= 3) {
      HdmDecoderControl->Bits.BI = HdmDecoderInfo[HdmDecoderIndex].BIPermitted;
      if (HdmDecoderCapability.Bits.UioCapable) {
        HdmDecoderControl->Bits.UIO = HdmDecoderInfo[HdmDecoderIndex].UIO;
        if (!IsDevice) {
          Status = CxlLibEncodeHdmDecoderInterleaveGranularity (HdmDecoderInfo[HdmDecoderIndex].UpstreamInterleaveGranularity, &EncodedValue);
          if (EFI_ERROR (Status)) {
            DEBUG ((DEBUG_ERROR, "%a: Failed to encode CXL HDM decoder upstream interleave granularity: %r\n", __FUNCTION__, Status));
            return Status;
          }

          HdmDecoderControl->Bits.UpstreamInterleaveGranularity = EncodedValue;
          Status                                                = CxlLibEncodeHdmDecoderInterleaveWays (HdmDecoderInfo[HdmDecoderIndex].UpstreamInterleaveWays, &EncodedValue);
          if (EFI_ERROR (Status)) {
            DEBUG ((DEBUG_ERROR, "%a: Failed to encode CXL HDM decoder upstream interleave ways: %r\n", __FUNCTION__, Status));
            return Status;
          }

          HdmDecoderControl->Bits.UpstreamInterleaveWays = EncodedValue;
          HdmDecoderControl->Bits.InterleaveSetPosition  = HdmDecoderInfo[HdmDecoderIndex].InterleaveSetPosition;
        }
      } else if (IsDevice && HdmDecoderControl->Bits.BI) {
        HdmDecoderControl->Bits.InterleaveSetPosition = HdmDecoderInfo[HdmDecoderIndex].InterleaveSetPosition;
      }
    }

    // TargetList or DpaSkip
    if (IsDevice) {
      HdmDecoderRegisters.DecoderTargetListDpaSkipLow.DpaSkipLow.Bits.DpaSkipLow    = HDM_DECODER_DPA_SKIP_LOW_FROM_DPA_SKIP (HdmDecoderInfo[HdmDecoderIndex].DpaSkip);
      HdmDecoderRegisters.DecoderTargetListDpaSkipHigh.DpaSkipHigh.Bits.DpaSkipHigh = HDM_DECODER_DPA_SKIP_HIGH_FROM_DPA_SKIP (HdmDecoderInfo[HdmDecoderIndex].DpaSkip);
    } else {
      for (TargetIndex = 0; TargetIndex < HdmDecoderInfo[HdmDecoderIndex].InterleaveWays; TargetIndex++) {
        switch (TargetIndex) {
          case 0:
            HdmDecoderRegisters.DecoderTargetListDpaSkipLow.TargetListLow.Bits.TargetPortIdentiferWay0 = HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex];
            break;
          case 1:
            HdmDecoderRegisters.DecoderTargetListDpaSkipLow.TargetListLow.Bits.TargetPortIdentiferWay1 = HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex];
            break;
          case 2:
            HdmDecoderRegisters.DecoderTargetListDpaSkipLow.TargetListLow.Bits.TargetPortIdentiferWay2 = HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex];
            break;
          case 3:
            HdmDecoderRegisters.DecoderTargetListDpaSkipLow.TargetListLow.Bits.TargetPortIdentiferWay3 = HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex];
            break;
          case 4:
            HdmDecoderRegisters.DecoderTargetListDpaSkipHigh.TargetListHigh.Bits.TargetPortIdentiferWay4 = HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex];
            break;
          case 5:
            HdmDecoderRegisters.DecoderTargetListDpaSkipHigh.TargetListHigh.Bits.TargetPortIdentiferWay5 = HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex];
            break;
          case 6:
            HdmDecoderRegisters.DecoderTargetListDpaSkipHigh.TargetListHigh.Bits.TargetPortIdentiferWay6 = HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex];
            break;
          case 7:
            HdmDecoderRegisters.DecoderTargetListDpaSkipHigh.TargetListHigh.Bits.TargetPortIdentiferWay7 = HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex];
            break;
          default:
            DEBUG ((DEBUG_ERROR, "%a: Invalid target index %u for decoder index %u\n", __FUNCTION__, TargetIndex, HdmDecoderIndex));
            return EFI_UNSUPPORTED;
        }

        DEBUG ((DEBUG_VERBOSE, "%a: Decoder[%u] TargetList[%u] = 0x%x\n", __FUNCTION__, HdmDecoderIndex, TargetIndex, HdmDecoderInfo[HdmDecoderIndex].TargetList[TargetIndex]));
      }
    }

    Status = CxlLibWriteHdmDecoderRegisters (HdmCapabilityBase, HdmDecoderIndex, &HdmDecoderRegisters);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to write CXL HDM decoder registers for decoder index %u: %r\n", __FUNCTION__, HdmDecoderIndex, Status));
      return Status;
    }
  }

  return EFI_SUCCESS;
}

/**
  Read CXL Extended Security Capability.

  If the ExtendedSecurityCapability pointer points to NULL, then a buffer will be allocated and the Extended Security Capability will be read into the buffer.
  Otherwise, the Extended Security Capability will be read into the buffer pointed to by the ExtendedSecurityCapability pointer using the RootPortCount field in the
  existing buffer's EntryCountRegister field to determine the size of the passed in buffer.

  @param[in] ExtendedSecurityCapabilityBase     Base address of the Extended Security Capability.
  @param[out] ExtendedSecurityCapabilityBuffer  Buffer to store the Extended Security Capability.

  @retval EFI_SUCCESS            Successfully read Extended Security Capability.
  @retval EFI_OUT_OF_RESOURCES   Not enough memory to allocate the buffer.
  @retval EFI_INVALID_PARAMETER  ExtendedSecurityCapabilityBase is 0 or ExtendedSecurityCapabilityBuffer is NULL.

**/
EFI_STATUS
EFIAPI
CxlLibReadExtendedSecurityCapability (
  IN UINT64                             ExtendedSecurityCapabilityBase,
  OUT CXL_EXTENDED_SECURITY_CAPABILITY  **ExtendedSecurityCapabilityBuffer
  )
{
  UINT8                             RootPortCount;
  CXL_EXTENDED_SECURITY_CAPABILITY  *ExtendedSecurityCapability;

  if ((ExtendedSecurityCapabilityBase == 0) || (ExtendedSecurityCapabilityBuffer == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  if (*ExtendedSecurityCapabilityBuffer == NULL) {
    ExtendedSecurityCapability = AllocateZeroPool (CXL_EXTENDED_SECURITY_CAPABILITY_SIZE (0));
    if (ExtendedSecurityCapability == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to allocate buffer for Extended Security Capability\n", __FUNCTION__));
      return EFI_OUT_OF_RESOURCES;
    }

    ExtendedSecurityCapability->EntryCountRegister.Uint32 = MmioRead32 (ExtendedSecurityCapabilityBase + OFFSET_OF (CXL_EXTENDED_SECURITY_CAPABILITY, EntryCountRegister));
    RootPortCount                                         = ExtendedSecurityCapability->EntryCountRegister.Bits.RootPortCount;

    if (RootPortCount > 0) {
      ExtendedSecurityCapability = ReallocatePool (CXL_EXTENDED_SECURITY_CAPABILITY_SIZE (0), CXL_EXTENDED_SECURITY_CAPABILITY_SIZE (RootPortCount), ExtendedSecurityCapability);
      if (ExtendedSecurityCapability == NULL) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to reallocate buffer for Extended Security Capability\n", __FUNCTION__));
        return EFI_OUT_OF_RESOURCES;
      }
    }
  } else {
    ExtendedSecurityCapability = *ExtendedSecurityCapabilityBuffer;
    RootPortCount              = ExtendedSecurityCapability->EntryCountRegister.Bits.RootPortCount;
  }

  // Read the Root Port Security Policy and ID registers
  if (RootPortCount > 0) {
    MmioReadBuffer32 (
      ExtendedSecurityCapabilityBase + OFFSET_OF (CXL_EXTENDED_SECURITY_CAPABILITY, RootPortEntry[0]),
      RootPortCount * sizeof (CXL_EXTENDED_SECURITY_ROOT_PORT_ENTRY),
      (UINT32 *)&ExtendedSecurityCapability->RootPortEntry[0]
      );
  }

  *ExtendedSecurityCapabilityBuffer = ExtendedSecurityCapability;

  DEBUG_CODE_BEGIN ();
  {
    DEBUG ((DEBUG_VERBOSE, "%a: Extended Security Capability:\n", __FUNCTION__));
    DEBUG ((DEBUG_VERBOSE, "%a: RootPortCount = %u\n", __FUNCTION__, ExtendedSecurityCapability->EntryCountRegister.Bits.RootPortCount));
    for (UINT8 RootPortIndex = 0; RootPortIndex < RootPortCount; RootPortIndex++) {
      DEBUG ((DEBUG_VERBOSE, "%a: RootPortEntry[%u].TrustLevel = %u\n", __FUNCTION__, RootPortIndex, ExtendedSecurityCapability->RootPortEntry[RootPortIndex].SecurityPolicyRegister.Bits.TrustLevel));
      DEBUG ((DEBUG_VERBOSE, "%a: RootPortEntry[%u].PortIdentifier = %u\n", __FUNCTION__, RootPortIndex, ExtendedSecurityCapability->RootPortEntry[RootPortIndex].PortIdRegister.Bits.PortIdentifier));
    }
  }
  DEBUG_CODE_END ();
  return EFI_SUCCESS;
}

/**
  Write CXL Extended Security Capability Trust Level.

  @param[in] ExtendedSecurityCapabilityBase     Base address of the Extended Security Capability.
  @param[in] RootPortId                         Id of the Root Port to write the Trust Level for.
  @param[in] TrustLevel                         Trust Level to write.
  @param[in] ExtendedSecurityCapabilityBuffer   Pointer to the Extended Security Capability buffer.
                                                If it points to NULL, then a buffer will be allocated and the Extended Security Capability will be read into the buffer.
                                                Otherwise, it will be assumed that the buffer is correct.

  @retval EFI_SUCCESS            Successfully wrote Extended Security Capability Trust Level.
  @retval EFI_INVALID_PARAMETER  ExtendedSecurityCapabilityBase is 0 or RootPortId is invalid.
  @retval EFI_OUT_OF_RESOURCES   Not enough memory to allocate the buffer.

**/
EFI_STATUS
EFIAPI
CxlLibWriteExtendedSecurityCapabilityTrustLevel (
  IN UINT64                            ExtendedSecurityCapabilityBase,
  IN UINT8                             RootPortId,
  IN CXL_SECURITY_DEVICE_TRUST_LEVEL   TrustLevel,
  IN CXL_EXTENDED_SECURITY_CAPABILITY  **ExtendedSecurityCapabilityBuffer OPTIONAL
  )
{
  EFI_STATUS                        Status;
  CXL_EXTENDED_SECURITY_CAPABILITY  *ExtendedSecurityCapability = NULL;

  if (ExtendedSecurityCapabilityBase == 0) {
    DEBUG ((DEBUG_ERROR, "%a: ExtendedSecurityCapabilityBase is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if ((ExtendedSecurityCapabilityBuffer == NULL) || (*ExtendedSecurityCapabilityBuffer == NULL)) {
    Status = CxlLibReadExtendedSecurityCapability (ExtendedSecurityCapabilityBase, &ExtendedSecurityCapability);
    if (EFI_ERROR (Status)) {
      return Status;
    }

    if (ExtendedSecurityCapabilityBuffer != NULL) {
      *ExtendedSecurityCapabilityBuffer = ExtendedSecurityCapability;
    }
  } else {
    ExtendedSecurityCapability = *ExtendedSecurityCapabilityBuffer;
  }

  for (UINT8 RootPortIndex = 0; RootPortIndex < ExtendedSecurityCapability->EntryCountRegister.Bits.RootPortCount; RootPortIndex++) {
    if (ExtendedSecurityCapability->RootPortEntry[RootPortIndex].PortIdRegister.Bits.PortIdentifier == RootPortId) {
      ExtendedSecurityCapability->RootPortEntry[RootPortIndex].SecurityPolicyRegister.Bits.TrustLevel = TrustLevel;
      MmioWrite32 (ExtendedSecurityCapabilityBase + RootPortIndex * sizeof (CXL_EXTENDED_SECURITY_ROOT_PORT_ENTRY) + OFFSET_OF (CXL_EXTENDED_SECURITY_CAPABILITY, RootPortEntry[0]) + OFFSET_OF (CXL_EXTENDED_SECURITY_ROOT_PORT_ENTRY, SecurityPolicyRegister), ExtendedSecurityCapability->RootPortEntry[RootPortIndex].SecurityPolicyRegister.Uint32);
      Status = EFI_SUCCESS;
      goto CleanupAndReturn;
    }
  }

  DEBUG ((DEBUG_ERROR, "%a: RootPortId %u not found in Extended Security Capability\n", __FUNCTION__, RootPortId));
  Status = EFI_NOT_FOUND;

CleanupAndReturn:
  // Free the buffer if we allocated it and the caller didn't provide a buffer pointer
  if ((ExtendedSecurityCapabilityBuffer == NULL) && (ExtendedSecurityCapability != NULL)) {
    FreePool (ExtendedSecurityCapability);
  }

  return Status;
}

/**
  Set the Event Log Interrupt Policy.

  Note: Payload size is calculated based on the DeviceStatusRegistersVersion parameter.

  @param[in] MailboxRegistersBase             Base address of the Mailbox registers to use.
  @param[in] DeviceStatusRegistersVersion     Version of the Device Status Registers.
                                              This is used to calculate the payload size of the Event Interrupt Policy.
  @param[in] EventInterruptPolicy             The Event Interrupt Policy to set.

  @retval EFI_SUCCESS            Successfully set the Event Log Interrupt Policy.
  @retval EFI_UNSUPPORTED        DeviceStatusRegistersVersion is greater than what this code supports.
  @retval EFI_INVALID_PARAMETER  MailboxRegistersBase is 0 or EventInterruptPolicy is NULL.
  @retval Others                 Other error.
**/
EFI_STATUS
EFIAPI
CxlLibSetEventLogInterruptPolicy (
  IN UINT64                                    MailboxRegistersBase,
  IN INT8                                      DeviceStatusRegistersVersion,
  IN CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD  *EventInterruptPolicy
  )
{
  EFI_STATUS      Status;
  UINTN           PayloadLength;
  UINT16          ReturnCode;
  BOOLEAN         SupportsReadyBit;
  BOOLEAN         WaitForResponse = TRUE;
  STATIC BOOLEAN  AllowRetry      = TRUE;

  if (MailboxRegistersBase == 0) {
    DEBUG ((DEBUG_ERROR, "%a: MailboxRegistersBase is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (EventInterruptPolicy == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: EventInterruptPolicy is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  switch (DeviceStatusRegistersVersion) {
    case 1:
      PayloadLength    = CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD_SIZE_VERSION_1;
      SupportsReadyBit = FALSE;
      break;
    case 2:
      PayloadLength    = CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD_SIZE_VERSION_2;
      SupportsReadyBit = TRUE;
      break;
    default:
      DEBUG ((DEBUG_ERROR, "%a: DeviceStatusRegistersVersion %u is greater than what this code supports (%u)\n", __FUNCTION__, DeviceStatusRegistersVersion, CXL_LIB_DEVICE_STATUS_REGISTERS_SUPPORTED_VERSION));
      return EFI_UNSUPPORTED;
  }

  Status = PcieLibDoMmbOperation (MailboxRegistersBase, MMB_CXL_COMMAND_OPCODE_SET_EVENT_INTERRUPT_POLICY, PCIE_CXL_VENDOR_ID, (UINT8 *)EventInterruptPolicy, PayloadLength, SupportsReadyBit, WaitForResponse, &ReturnCode, NULL, NULL, NULL);
  if ((Status == EFI_TIMEOUT) && (DeviceStatusRegistersVersion == 2)) {
    // Some versions of DeviceStatusRegistersVersion 2 don't support the Ready bit, so try again without support
    DEBUG ((DEBUG_WARN, "%a: Timed out accessing the mailbox.\n", __FUNCTION__));
    DEBUG ((DEBUG_WARN, "%a: Some versions of DeviceStatusRegistersVersion 2 don't support the Ready bit, so trying again without ReadyBit support\n", __FUNCTION__));
    Status = PcieLibDoMmbOperation (MailboxRegistersBase, MMB_CXL_COMMAND_OPCODE_SET_EVENT_INTERRUPT_POLICY, PCIE_CXL_VENDOR_ID, (UINT8 *)EventInterruptPolicy, PayloadLength, FALSE, WaitForResponse, &ReturnCode, NULL, NULL, NULL);
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PcieLibDoMmbOperation failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  switch (ReturnCode) {
    case MMB_CXL_RETURN_CODE_SUCCESS:
      DEBUG ((DEBUG_VERBOSE, "%a: Successfully set Event Log Interrupt Policy\n", __FUNCTION__));
      return EFI_SUCCESS;

    case MMB_CXL_RETURN_CODE_INVALID_INPUT:
      DEBUG ((DEBUG_ERROR, "%a: Invalid input for Event Log Interrupt Policy\n", __FUNCTION__));
      return EFI_INVALID_PARAMETER;

    case MMB_CXL_RETURN_CODE_INTERNAL_ERROR:
      DEBUG ((DEBUG_ERROR, "%a: Internal error for Event Log Interrupt Policy\n", __FUNCTION__));
      return EFI_DEVICE_ERROR;

    case MMB_CXL_RETURN_CODE_RETRY_REQUIRED:
      DEBUG ((DEBUG_ERROR, "%a: Retry requested for Event Log Interrupt Policy. Retrying...\n", __FUNCTION__));
      if (AllowRetry) {
        AllowRetry = FALSE;
        Status     = CxlLibSetEventLogInterruptPolicy (MailboxRegistersBase, DeviceStatusRegistersVersion, EventInterruptPolicy);
        AllowRetry = TRUE;
        return Status;
      } else {
        DEBUG ((DEBUG_ERROR, "%a: Retry failed for Event Log Interrupt Policy. Giving up and returning error\n", __FUNCTION__));
        return EFI_DEVICE_ERROR;
      }

    case MMB_CXL_RETURN_CODE_INVALID_PAYLOAD_LENGTH:
      DEBUG ((DEBUG_ERROR, "%a: Invalid payload length for Event Log Interrupt Policy. Payload length used was %u\n", __FUNCTION__, PayloadLength));
      return EFI_INVALID_PARAMETER;

    case MMB_CXL_RETURN_CODE_UNSUPPORTED:
      DEBUG ((DEBUG_ERROR, "%a: Setting Event Log Interrupt Policy is not supported by the device\n", __FUNCTION__));
      return EFI_UNSUPPORTED;

    case MMB_CXL_RETURN_CODE_UNSUPPORTED_MAILBOX_OR_CCI:
      DEBUG ((DEBUG_ERROR, "%a: Setting Event Log Interrupt Policy is not supported by the mailbox at the base address: 0x%lx\n", __FUNCTION__, MailboxRegistersBase));
      return EFI_UNSUPPORTED;

    default:
      DEBUG ((DEBUG_ERROR, "%a: Failed to set Event Log Interrupt Policy, got unexpected return code: %u\n", __FUNCTION__, ReturnCode));
      return EFI_DEVICE_ERROR;
  }
}

/**
  Get the Event Log Interrupt Policy.

  Note: Payload size is calculated based on the DeviceStatusRegistersVersion parameter.

  @param[in] MailboxRegistersBase             Base address of the Mailbox registers to use.
  @param[in] DeviceStatusRegistersVersion     Version of the Device Status Registers.
                                              This is used to calculate the payload size of the Event Interrupt Policy.
  @param[out] EventInterruptPolicy            The Event Interrupt Policy to populate.

  @retval EFI_SUCCESS            Successfully got the Event Log Interrupt Policy.
  @retval EFI_UNSUPPORTED        DeviceStatusRegistersVersion is greater than what this code supports.
  @retval EFI_INVALID_PARAMETER  MailboxRegistersBase is 0 or EventInterruptPolicy is NULL.
  @retval Others                 Other error.
**/
EFI_STATUS
EFIAPI
CxlLibGetEventLogInterruptPolicy (
  IN UINT64                                     MailboxRegistersBase,
  IN INT8                                       DeviceStatusRegistersVersion,
  OUT CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD  *EventInterruptPolicy
  )
{
  EFI_STATUS      Status;
  UINTN           PayloadLength = 0;
  UINTN           ExpectedPayloadLength;
  UINT16          ReturnCode;
  BOOLEAN         SupportsReadyBit;
  BOOLEAN         WaitForResponse = TRUE;
  STATIC BOOLEAN  AllowRetry      = TRUE;
  UINT8           *PayloadOut     = NULL;

  if (MailboxRegistersBase == 0) {
    DEBUG ((DEBUG_ERROR, "%a: MailboxRegistersBase is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (EventInterruptPolicy == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: EventInterruptPolicy is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  switch (DeviceStatusRegistersVersion) {
    case 1:
      ExpectedPayloadLength = CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD_SIZE_VERSION_1;
      SupportsReadyBit      = FALSE;
      break;
    case 2:
      ExpectedPayloadLength = CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD_SIZE_VERSION_2;
      SupportsReadyBit      = TRUE;
      break;
    default:
      DEBUG ((DEBUG_ERROR, "%a: DeviceStatusRegistersVersion %u is greater than what this code supports (%u)\n", __FUNCTION__, DeviceStatusRegistersVersion, CXL_LIB_DEVICE_STATUS_REGISTERS_SUPPORTED_VERSION));
      return EFI_UNSUPPORTED;
  }

RetryOperation:
  Status = PcieLibDoMmbOperation (MailboxRegistersBase, MMB_CXL_COMMAND_OPCODE_GET_EVENT_INTERRUPT_POLICY, PCIE_CXL_VENDOR_ID, NULL, 0, SupportsReadyBit, WaitForResponse, &ReturnCode, NULL, &PayloadOut, &PayloadLength);
  if ((Status == EFI_TIMEOUT) && (DeviceStatusRegistersVersion == 2)) {
    // Some versions of DeviceStatusRegistersVersion 2 don't support the Ready bit, so try again without support
    DEBUG ((DEBUG_WARN, "%a: Timed out accessing the mailbox.\n", __FUNCTION__));
    DEBUG ((DEBUG_WARN, "%a: Some versions of DeviceStatusRegistersVersion 2 don't support the Ready bit, so trying again without ReadyBit support\n", __FUNCTION__));
    SupportsReadyBit = FALSE;
    goto RetryOperation;
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PcieLibDoMmbOperation failed: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  switch (ReturnCode) {
    case MMB_CXL_RETURN_CODE_SUCCESS:
      DEBUG ((DEBUG_VERBOSE, "%a: Successfully got Event Log Interrupt Policy\n", __FUNCTION__));
      Status = EFI_SUCCESS;
      goto CleanupAndReturn;

    case MMB_CXL_RETURN_CODE_INVALID_INPUT:
      DEBUG ((DEBUG_ERROR, "%a: Invalid input for Event Log Interrupt Policy\n", __FUNCTION__));
      Status = EFI_INVALID_PARAMETER;
      goto CleanupAndReturn;

    case MMB_CXL_RETURN_CODE_INTERNAL_ERROR:
      DEBUG ((DEBUG_ERROR, "%a: Internal error for Event Log Interrupt Policy\n", __FUNCTION__));
      Status = EFI_DEVICE_ERROR;
      goto CleanupAndReturn;

    case MMB_CXL_RETURN_CODE_RETRY_REQUIRED:
      DEBUG ((DEBUG_ERROR, "%a: Retry requested for Event Log Interrupt Policy. Retrying...\n", __FUNCTION__));
      if (AllowRetry) {
        AllowRetry = FALSE;
        Status     = CxlLibGetEventLogInterruptPolicy (MailboxRegistersBase, DeviceStatusRegistersVersion, EventInterruptPolicy);
        AllowRetry = TRUE;
        goto CleanupAndReturn;
      } else {
        DEBUG ((DEBUG_ERROR, "%a: Retry failed for Event Log Interrupt Policy. Giving up and returning error\n", __FUNCTION__));
        Status = EFI_DEVICE_ERROR;
        goto CleanupAndReturn;
      }

    case MMB_CXL_RETURN_CODE_INVALID_PAYLOAD_LENGTH:
      DEBUG ((DEBUG_ERROR, "%a: Invalid payload length for Event Log Interrupt Policy. Payload length used was %u\n", __FUNCTION__, PayloadLength));
      Status = EFI_INVALID_PARAMETER;
      goto CleanupAndReturn;

    case MMB_CXL_RETURN_CODE_UNSUPPORTED:
      DEBUG ((DEBUG_ERROR, "%a: Getting Event Log Interrupt Policy is not supported by the device\n", __FUNCTION__));
      Status = EFI_UNSUPPORTED;
      goto CleanupAndReturn;

    case MMB_CXL_RETURN_CODE_UNSUPPORTED_MAILBOX_OR_CCI:
      DEBUG ((DEBUG_ERROR, "%a: Getting Event Log Interrupt Policy is not supported by the mailbox\n", __FUNCTION__));
      Status = EFI_UNSUPPORTED;
      goto CleanupAndReturn;

    default:
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Event Log Interrupt Policy, got unexpected return code: %u\n", __FUNCTION__, ReturnCode));
      Status = EFI_DEVICE_ERROR;
      goto CleanupAndReturn;
  }

CleanupAndReturn:
  if (Status == EFI_SUCCESS) {
    ASSERT (ExpectedPayloadLength <= sizeof (*EventInterruptPolicy));
    if (ExpectedPayloadLength <= PayloadLength) {
      CopyMem (EventInterruptPolicy, PayloadOut, ExpectedPayloadLength);
    } else {
      DEBUG ((DEBUG_WARN, "%a: Expected payload length %u is greater than the actual payload length %u\n", __FUNCTION__, ExpectedPayloadLength, PayloadLength));
      CopyMem (EventInterruptPolicy, PayloadOut, PayloadLength);
    }
  }

  FREE_NON_NULL (PayloadOut);

  return Status;
}
