/** @file

  Common routines for working with CXL

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <IndustryStandard/Pci.h>
#include <IndustryStandard/Cxl.h>

#include <Library/CxlLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/PcieLib.h>
#include <Library/TimerLib.h>

// Convert milliseconds to microseconds
#define MS_TO_US(x)  ((x) * 1000)

// Create a constant for parsers to compare against
// CXL Type 3 has Base Class Code (Memory controller 0x05), Sub Class Code (CXL memory device 0x02) and Programming Interface (0x10)
CONST UINT8  mCxlType3ClassCode[3] = {
  [2] = PCI_CLASS_MEMORY_CONTROLLER,
  [1] = PCI_CLASS_MEMORY_CXL,
  [0] = PCI_IF_MEMORY_CXL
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
  IN UINT64   DeviceBase,
  IN UINT16   McapId,
  IN UINT8    McapType,
  OUT UINT64  *CapabilityHeaderAddress OPTIONAL,
  OUT INT8    *Version OPTIONAL
  )
{
  EFI_STATUS  Status;

  if (DeviceBase == 0) {
    return EFI_INVALID_PARAMETER;
  }

  Status = PcieLibLocateMcapHeader (DeviceBase, McapId, McapType, PCIE_CXL_VENDOR_ID, CapabilityHeaderAddress, Version);
  if (EFI_ERROR (Status)) {
    return Status;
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
  switch (HdmDecoderCapability.Bits.DecoderCount) {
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
  Read CXL HDM Decoder Capability Register.

  @param[in] HdmCapabilityBase      Base address of the HDM capability registers.
  @param[out] HdmDecoderCapability  Contents of the Global Control register.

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
  @param[out] HdmDecoderGlobalControl  Contents of the Global Control register.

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

  @param[in] HdmCapabilityBase        Base address of the HDM capability registers.
  @param[in] HdmDecoderGlobalControl  Contents of the Global Control register.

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
        return EFI_SUCCESS;
      } else if (HdmDecoderControl.Bits.ErrorNotCommitted) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to commit HDM decoder N=%u registers due to error\n", __FUNCTION__, HdmDecoderIndex));
        return EFI_DEVICE_ERROR;
      }

      MicroSecondDelay (MS_TO_US (1));
      MillisecondDelayCounter++;
    }

    DEBUG ((DEBUG_ERROR, "%a: Failed to commit HDM decoder N=%u registers and also didn't see a commit error within %d ms\n", __FUNCTION__, HdmDecoderIndex, CXL_HDM_DECODER_COMMIT_TIMEOUT_MS));
    return EFI_DEVICE_ERROR;
  }

  return EFI_SUCCESS;
}
