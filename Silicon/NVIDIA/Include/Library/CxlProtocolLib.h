/** @file

  CXL Protocol Library header

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __CXL_PROTOCOL_LIB_H__
#define __CXL_PROTOCOL_LIB_H__

#include <Uefi.h>

#include <Library/CxlLib.h>

#include <Protocol/CxlEntityProtocol.h>
#include <Protocol/CxlMemoryRegion.h>
#include <Protocol/PciIo.h>

#define FREE_NON_NULL(a) \
  if ((a) != NULL) { \
    FreePool ((a));  \
    (a) = NULL;      \
  }

#define CXL_HDM_DECODER_PROGRAMMING_INFO_SOFTWARE_VERSION_2  0x02

/**
  Remove the connection between a child and parent CXL entity.

  @param[in] CxlChildEntity    The child CXL entity.

  @retval EFI_SUCCESS            Successfully removed the connection.
  @retval EFI_NOT_FOUND          The child entity is not connected to a parent.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibRemoveChildFromParent (
  IN  CXL_ENTITY_PROTOCOL  *CxlChildEntity
  );

/**
  Complete the connection between a child and parent CXL entity.
  Also populates the child's socket field based on the parent's.

  @param[in] CxlChildEntity    The child CXL entity.
  @param[in] CxlParentHandle   The handle of the child entity's parent.

  @retval EFI_SUCCESS            Successfully connected the child and parent entities.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibConnectChildToParent (
  IN  CXL_ENTITY_PROTOCOL  *CxlChildEntity,
  IN  EFI_HANDLE           CxlParentHandle
  );

/**
  Grow, shrink, or allocate a pool buffer by adjusting the entry count by Increment.

  When *Buffer is NULL, allocates a new buffer of EntrySize * Increment bytes
  (Increment must be at least 1) and sets *EntryCount to Increment.

  When *Buffer is non-NULL, the new entry count is *EntryCount + Increment.
  If that value is negative, returns EFI_INVALID_PARAMETER. If it is zero, frees
  the buffer, sets *Buffer to NULL and *EntryCount to 0, and returns EFI_SUCCESS.
  Otherwise reallocates the buffer to the new entry count.

  @param[in,out] Buffer      On input, pointer to the buffer pointer, or NULL if none.
                             On success, updated to the reallocated buffer or NULL
                             when the new entry count is zero.
  @param[in,out] EntryCount  On input, number of entries; on success, updated count.
  @param[in]     EntrySize   Size in bytes of each entry.
  @param[in]     Increment   Delta applied to the entry count (may be negative).

  @retval EFI_SUCCESS            Buffer allocated, reallocated, or freed as described.
  @retval EFI_INVALID_PARAMETER  A parameter is NULL or inconsistent, or Increment
                                  would make the new entry count negative.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory on a grow path.

**/
EFI_STATUS
EFIAPI
IncrementBufferSize (
  IN OUT VOID    **Buffer,
  IN OUT UINT32  *EntryCount,
  IN UINTN       EntrySize,
  IN INTN        Increment
  );

/**
  Parse the RegisterLocator Blocks into an offset structure.

  @param[in] PciIo             Pci Io Protocol.
  @param[in] BlockCount        The number of blocks to parse.
  @param[in] Blocks            Pointer to Block array.
  @param[out] RegisterOffsets  The offset structure to populate.

  @retval EFI_SUCCESS            Successfully parsed the Register locator blocks.
  @retval EFI_INVALID_PARAMETER  PciIo or Blocks or RegisterOffsets is NULL or BlockCount is 0.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibParseRegisterLocator (
  IN EFI_PCI_IO_PROTOCOL                        *PciIo,
  IN UINT32                                     BlockCount,
  IN CXL_DVSEC_REGISTER_LOCATOR_REGISTER_BLOCK  *Blocks,
  OUT CXL_REGISTER_OFFSETS                      *RegisterOffsets
  );

/**
  Gather the RegisterLocator offsets for the protocol.

  @param[in] CxlEntityProtocol  The protocol whose offsets to gather.
  @param[in] PciIo              The PCI I/O protocol.

  @retval EFI_SUCCESS            Successfully gathered the offsets.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol is NULL.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGatherRegisterOffsets (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN EFI_PCI_IO_PROTOCOL  *PciIo
  );

/**
  Gather the Memory Info for the protocol.

  @param[in] CxlEntityProtocol  The protocol whose memory info to gather.
  @param[in] PciIo              The PCI I/O protocol.

  @retval EFI_SUCCESS            Successfully gathered the memory info.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol is NULL.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGatherMemoryInfo (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN EFI_PCI_IO_PROTOCOL  *PciIo
  );

/**
  Free the memory used by the CxlEntityProtocol and its subfields.

  @param[in] CxlEntityProtocol  The protocol to free.

**/
VOID
CxlProtocolLibFree (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol
  );

/**
  Get the amount of memory requested by the Protocol and its children.

  @param[in] CxlEntityProtocol  The protocol whose memory requested to get.
  @param[out] RequestedT2MemorySize  The amount of T2 memory requested.
  @param[out] RequestedT3VolatileMemorySize  The amount of T3 volatile memory requested.
  @param[out] RequestedT3NonVolatileMemorySize  The amount of T3 non-volatile memory requested.

  @retval EFI_SUCCESS            Successfully gathered the memory requested.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGetRequestedMemorySize (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  OUT UINTN               *RequestedT2MemorySize OPTIONAL,
  OUT UINTN               *RequestedT3VolatileMemorySize OPTIONAL,
  OUT UINTN               *RequestedT3NonVolatileMemorySize OPTIONAL
  );

/**
  Add the name to the CXL Entity Protocol.

  @param[in] CxlEntityProtocol  The CXL entity protocol.

**/
VOID
CxlProtocolLibAddName (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol
  );

/**
  Get the Memory Device Status register.

  @param[in] CxlEntityProtocol    The protocol whose Memory Device Status register to get.
  @param[in] PciIo                The PCI I/O protocol.
  @param[out] MemoryDeviceStatus  The Memory Device Status register.

  @retval EFI_SUCCESS            Successfully gathered the Memory Device Status register.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol and PciIo are NULL or MemoryDeviceStatus is NULL.
  @retval EFI_DEVICE_ERROR       Failed to read the Memory Device Status register.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGetMemoryDeviceStatus (
  IN CXL_ENTITY_PROTOCOL                 *CxlEntityProtocol OPTIONAL,
  IN EFI_PCI_IO_PROTOCOL                 *PciIo OPTIONAL,
  OUT CXL_MEMORY_DEVICE_STATUS_REGISTER  *MemoryDeviceStatus
  );

/**
  Read the CDAT structure for the given device.

  @param[in] PciIo           Pointer to the PCI I/O protocol instance.
  @param[out] Cdat           Pointer to where to put the allocated CDAT structure.

  @retval EFI_SUCCESS            Successfully read the CDAT structure.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL.
  @retval EFI_INVALID_PARAMETER  Cdat is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibReadCdat (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  OUT CDAT_HEADER         **Cdat
  );

/**
  Gather the CDAT for the protocol.

  @param[in] CxlEntityProtocol  The protocol whose CDAT to gather.
  @param[in] PciIo              The PCI I/O protocol.

  @retval EFI_SUCCESS            Successfully gathered the CDAT.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGatherCdat (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN EFI_PCI_IO_PROTOCOL  *PciIo
  );

/**
  Check the port status of a CXL port and its parents

  @param[in] PciIo  The PCI I/O protocol
  @param[in] FlexBusPortOffset  The offset of the port to check
  @param[in] ExpectedPortStatus  The expected port status
  @param[in] PortStatusMask  The mask of the port status
  @param[in] CxlParentHandle  The handle of the CXL parent

  @retval EFI_SUCCESS  The port status is as expected
  @retval EFI_DEVICE_ERROR  The port status is not as expected
  @retval EFI_UNSUPPORTED  A parent port status is not as expected
  @retval Others  Other error
*/
EFI_STATUS
EFIAPI
CxlProtocolLibCheckPortStatus (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT32               FlexBusPortOffset,
  IN UINT16               ExpectedPortStatus,
  IN UINT16               PortStatusMask,
  IN EFI_HANDLE           CxlParentHandle OPTIONAL
  );

/**
  Program the Extended Security Capability for Host Bridges that have Type 2 Devices attached.

  @param[in] SecurityLevel  The security level to program.

  @retval EFI_SUCCESS            Successfully programmed the Extended Security Capability.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibProgramType2DeviceExtendedSecurityCapability (
  IN CXL_SECURITY_DEVICE_TRUST_LEVEL  SecurityLevel
  );

/**
  Program the DVSEC for devices to set the range bases

  This function looks through the memory regions for the device and sets the
  Device DVSEC range register bases to the lowest HPA of the volatile memory
  region and the lowest HPA of the non-volatile memory region, if they exist.

  If LockEverything is TRUE, or if a region has
  Attributes.Bits.FixedDeviceConfiguration set, the DVSEC will also be locked.

  @param[in] CxlEntityProtocol  The CXL entity protocol.
  @param[in] LockEverything     Set to TRUE to always lock the DVSEC RWL bits.

  @retval EFI_SUCCESS            Successfully wrote the DVSEC range bases.
  @retval EFI_INVALID_PARAMETER  The CxlEntityProtocol is NULL.
  @retval EFI_DEVICE_ERROR       Failed to get the PciIo protocol.
 */
EFI_STATUS
EFIAPI
CxlProtocolLibProgramDvsecRangeBases (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN BOOLEAN              LockEverything
  );

/**
  Generate HDM Decoder programming info for the CXL entity

  This function uses the CxlMemoryRange information for the entity to
  generate the HDM Decoder programming info. The output buffer is allocated
  by this function and must be freed by the caller. It contains HdmDecoderInfoCount
  entries, and is sorted by the memory region's host physical address.

  @param[in] CxlEntityProtocol  The CXL entity protocol.
  @param[in] LockEverything     Set to TRUE to lock ALL HDM decoders on commit.
  @param[out] HdmDecoderInfo    The HDM Decoder programming info.
  @param[out] HdmDecoderInfoCount The number of HDM Decoder programming info entries.
  @param[out] SoftwareVersion   The software version of the HDM Decoder programming info.

  @retval EFI_SUCCESS            Successfully generated the HDM Decoder programming info.
  @retval EFI_INVALID_PARAMETER  The CxlEntityProtocol is NULL.
  @retval EFI_DEVICE_ERROR       Failed to get the PciIo protocol.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate the output buffer.
 */
EFI_STATUS
EFIAPI
CxlProtocolLibGenerateHdmDecoderProgrammingInfo (
  IN CXL_ENTITY_PROTOCOL    *CxlEntityProtocol,
  IN BOOLEAN                LockEverything,
  OUT CXL_HDM_DECODER_INFO  **HdmDecoderInfo,
  OUT UINT8                 *HdmDecoderInfoCount,
  OUT UINT8                 *SoftwareVersion OPTIONAL
  );

/**
  Program a memory region into the memory map

  @param[in] CxlMemoryRegion  The CXL memory region to program.
  @return EFI_SUCCESS if the memory region was programmed successfully.
 */
EFI_STATUS
EFIAPI
CxlProtocolLibProgramMemoryRegion (
  IN CXL_MEMORY_REGION  *CxlMemoryRegion
  );

/**
  Program the top level regions into the memory map

  @return EFI_SUCCESS if the top level regions were programmed successfully.
 */
EFI_STATUS
EFIAPI
CxlProtocolLibProgramTopLevelRegions (
  VOID
  );

/**
  Assign addresses to the fixed Type2 memory region and its children

  Also sanity checks the addresses and sizes of the memory regions to ensure they are valid.

  @param[in] CxlMemoryRegion  The CXL memory region to assign addresses to.

  @return EFI_SUCCESS if the addresses were assigned successfully.
  @return EFI_INVALID_PARAMETER if the parameters are invalid.
*/
EFI_STATUS
EFIAPI
CxlProtocolLibAssignFixedType2Addresses (
  IN CXL_MEMORY_REGION  *CxlMemoryRegion
  );

/**
  Assign addresses to the child regions of a memory region
  @param[in] CxlMemoryRegion  The CXL memory region to assign addresses to.
  @return EFI_SUCCESS if the addresses were assigned successfully.
  */
EFI_STATUS
EFIAPI
CxlProtocolLibAssignChildAddresses (
  IN CXL_MEMORY_REGION  *CxlMemoryRegion
  );

/**
  Assign addresses to the CXL memory regions

  @return EFI_SUCCESS if the addresses were assigned successfully.

 */
EFI_STATUS
EFIAPI
CxlProtocolLibAssignAddressesToMemoryRegions (
  VOID
  );

/**
  Generate memory regions for the CXL entity

  @param[in] CxlEntityProtocol  The CXL entity protocol.

  @retval EFI_SUCCESS            Successfully generated memory regions.
  @retval EFI_INVALID_PARAMETER  The CxlEntityProtocol is NULL.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibGenerateMemoryRegions (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol
  );

/**
  Set the Event Interrupt Policy.

  @param[in] CxlEntityProtocol    The protocol whose Event Interrupt Policy to set.
  @param[in] PciIo                The PCI I/O protocol.
  @param[in] EventInterruptPolicy The Event Interrupt Policy to set.

  @retval EFI_SUCCESS            Successfully set the Event Interrupt Policy.
  @retval EFI_INVALID_PARAMETER  CxlEntityProtocol and PciIo are NULL or EventInterruptPolicy is invalid.
  @retval EFI_DEVICE_ERROR       Failed to set the Event Interrupt Policy.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
CxlProtocolLibSetEventInterruptPolicy (
  IN CXL_ENTITY_PROTOCOL                       *CxlEntityProtocol OPTIONAL,
  IN EFI_PCI_IO_PROTOCOL                       *PciIo OPTIONAL,
  IN CXL_EVENT_LOG_INTERRUPT_SETTINGS_PAYLOAD  *EventInterruptPolicy
  );

/**
  Update the fabric routing to allow for all the plugged devices to be routed

  @retval EFI_SUCCESS            Successfully updated the fabric routing.
  @retval Others                 Other error.
**/
EFI_STATUS
EFIAPI
CxlProtocolLibUpdateFabricRouting (
  VOID
  );

/**
  Prints the list of CXL Entity Protocols in the system.

  @param[in] Verbosity  The verbosity level to use.

**/
VOID
CxlProtocolLibDumpHierarchy (
  IN UINTN  Verbosity
  );

/**
  Dump the contents of the CxlEntityProtocol for debug.

  @param[in] CxlEntityProtocol  The protocol to dump.
  @param[in] Verbosity          The verbosity level to use.
**/
VOID
CxlProtocolLibDump (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN UINTN                Verbosity
  );

/**
  Dump the contents of the CxlMemoryRegion for debug.

  @param[in] CxlMemoryRegion  The memory region to dump.
  @param[in] Verbosity        The verbosity level to use.
  @param[in] Indent           The indent level to use.
  */
VOID
CxlProtocolLibDumpMemoryRegion (
  IN CXL_MEMORY_REGION  *CxlMemoryRegion,
  IN UINTN              Verbosity,
  IN UINTN              Indent
  );

/**
  Dump the masked contents of the CXL Port Status.

  @param[in] Verbosity  The debug level to use.
  @param[in] Message     The message to print.
  @param[in] Status      The status to dump.
  @param[in] StatusMask  The mask of bits to dump.
*/
VOID
CxlProtocolDumpLibDumpPortStatus (
  IN UINTN   Verbosity,
  IN CHAR8   *Message OPTIONAL,
  IN UINT16  Status,
  IN UINT16  StatusMask
  );

#endif // __CXL_PROTOCOL_LIB_H__
