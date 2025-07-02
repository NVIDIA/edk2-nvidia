/** @file

  Routines for dumping CXL Entity Protocol data

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Base.h>
#include <PiDxe.h>
#include <Library/CxlProtocolLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/UefiBootServicesTableLib.h>

#include <Protocol/CxlEntityProtocol.h>
#include <Protocol/CxlMemoryRegion.h>
#include <Protocol/DevicePath.h>

#define MAX_INDENT  100

/**
  Prints the list of CXL Entity Protocols in the system.

  @param[in] Verbosity          The verbosity level to use.

**/
VOID
CxlProtocolLibDumpHierarchy (
  IN UINTN  Verbosity
  )
{
  EFI_STATUS           Status;
  UINTN                CxlEntityCount;
  EFI_HANDLE           *CxlEntityHandles;
  UINTN                CxlEntityIndex;
  CXL_ENTITY_PROTOCOL  *CxlEntityProtocol;

  CxlEntityHandles = NULL;

  // Get all the CXL entity handles
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gNVIDIACxlEntityProtocolGuid,
                  NULL,
                  &CxlEntityCount,
                  &CxlEntityHandles
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol handles - %r\n", __FUNCTION__, Status));
    return;
  }

  // Print the Device Path and the type
  for (CxlEntityIndex = 0; CxlEntityIndex < CxlEntityCount; CxlEntityIndex++) {
    Status = gBS->HandleProtocol (
                    CxlEntityHandles[CxlEntityIndex],
                    &gNVIDIACxlEntityProtocolGuid,
                    (VOID **)&CxlEntityProtocol
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Entity Protocol - %r\n", __FUNCTION__, Status));
      return;
    }

    DEBUG ((Verbosity, "%a: CxlEntityProtocol: 0x%p Name: %s Type: 0x%08x Path:%s\n", __FUNCTION__, CxlEntityProtocol, CxlEntityProtocol->Name, CxlEntityProtocol->Type, ConvertDevicePathToText (DevicePathFromHandle (CxlEntityHandles[CxlEntityIndex]), FALSE, FALSE)));
  }
}

/**
  Dump the contents of the CXL Entity Protocol.

  @param[in] CxlEntityProtocol  The protocol to dump.
  @param[in] Verbosity          The verbosity level to use.

**/
VOID
CxlProtocolLibDump (
  IN CXL_ENTITY_PROTOCOL  *CxlEntityProtocol,
  IN UINTN                Verbosity
  )
{
  EFI_STATUS         Status;
  CXL_MEMORY_REGION  *CxlMemoryRegion;

  if (CxlEntityProtocol != NULL) {
    DEBUG ((Verbosity, "CxlEntityProtocol: 0x%p\n", CxlEntityProtocol));
    DEBUG ((Verbosity, "  Handle: 0x%p\n", CxlEntityProtocol->Handle));
    DEBUG ((Verbosity, "  Type: %d\n", CxlEntityProtocol->Type));
    DEBUG ((Verbosity, "    Socket: %u\n", CxlEntityProtocol->Socket));
    DEBUG ((Verbosity, "    Segment: %u\n", CxlEntityProtocol->Segment));
    DEBUG ((Verbosity, "    Bus: %u\n", CxlEntityProtocol->Bus));
    DEBUG ((Verbosity, "    Device: %u\n", CxlEntityProtocol->Device));
    DEBUG ((Verbosity, "    Function: %u\n", CxlEntityProtocol->Function));

    DEBUG ((Verbosity, "  Parent: 0x%p\n", CxlEntityProtocol->Parent));
    DEBUG ((Verbosity, "  ParentPortNumber: 0x%p\n", CxlEntityProtocol->ParentPortNumber));
    DEBUG ((Verbosity, "  ChildCount: %u\n", CxlEntityProtocol->ChildCount));
    for (int i = 0; i < CxlEntityProtocol->ChildCount; i++) {
      DEBUG ((Verbosity, "  Child %d: 0x%p\n", i, CxlEntityProtocol->Children[i]));
    }

    DEBUG ((Verbosity, "  DvsecOffsets:\n"));
    DEBUG ((Verbosity, "    Devices: 0x%p\n", CxlEntityProtocol->DvsecOffsets.Devices));
    DEBUG ((Verbosity, "    NonCxlFunctions: 0x%p\n", CxlEntityProtocol->DvsecOffsets.NonCxlFunctions));
    DEBUG ((Verbosity, "    ExtensionsForPorts: 0x%p\n", CxlEntityProtocol->DvsecOffsets.ExtensionsForPorts));
    DEBUG ((Verbosity, "    GpfForPorts: 0x%p\n", CxlEntityProtocol->DvsecOffsets.GpfForPorts));
    DEBUG ((Verbosity, "    GpfForDevices: 0x%p\n", CxlEntityProtocol->DvsecOffsets.GpfForDevices));
    DEBUG ((Verbosity, "    FlexBus: 0x%p\n", CxlEntityProtocol->DvsecOffsets.FlexBus));
    DEBUG ((Verbosity, "    RegisterLocator: 0x%p\n", CxlEntityProtocol->DvsecOffsets.RegisterLocator));
    DEBUG ((Verbosity, "    MLD: 0x%p\n", CxlEntityProtocol->DvsecOffsets.MLD));
    DEBUG ((Verbosity, "    TestCapability: 0x%p\n", CxlEntityProtocol->DvsecOffsets.TestCapability));

    DEBUG ((Verbosity, "  RegisterOffsets:\n"));
    DEBUG ((Verbosity, "    ComponentRegisters: 0x%p\n", CxlEntityProtocol->RegisterOffsets.ComponentRegisters));
    DEBUG ((Verbosity, "    VirtualizationAclRegisters: 0x%p\n", CxlEntityProtocol->RegisterOffsets.VirtualizationAclRegisters));
    DEBUG ((Verbosity, "    DeviceRegisters: 0x%p\n", CxlEntityProtocol->RegisterOffsets.DeviceRegisters));
    DEBUG ((Verbosity, "    CpmuRegistersCount: %u\n", CxlEntityProtocol->RegisterOffsets.CpmuRegistersCount));
    DEBUG ((Verbosity, "    CpmuRegisters: 0x%p\n", CxlEntityProtocol->RegisterOffsets.CpmuRegisters));
    DEBUG ((Verbosity, "    ChmuRegistersCount: %u\n", CxlEntityProtocol->RegisterOffsets.ChmuRegistersCount));
    DEBUG ((Verbosity, "    ChmuRegisters: 0x%p\n", CxlEntityProtocol->RegisterOffsets.ChmuRegisters));
    DEBUG ((Verbosity, "    DesignatedVendorSpecificRegistersCount: %u\n", CxlEntityProtocol->RegisterOffsets.DesignatedVendorSpecificRegistersCount));
    DEBUG ((Verbosity, "    DesignatedVendorSpecificRegisters: 0x%p\n", CxlEntityProtocol->RegisterOffsets.DesignatedVendorSpecificRegisters));

    DEBUG ((Verbosity, "  ProximityDomainValid: %u\n", CxlEntityProtocol->ProximityDomainValid));
    DEBUG ((Verbosity, "  ProximityDomain: %u\n", CxlEntityProtocol->ProximityDomain));

    DEBUG ((Verbosity, "  Cdat: 0x%p\n", CxlEntityProtocol->Cdat));
    DEBUG ((Verbosity, "  HdmDecoderCount: %u\n", CxlEntityProtocol->HdmDecoderCount));
    DEBUG ((Verbosity, "  RangeCount: %u\n", CxlEntityProtocol->RangeCount));
    DEBUG ((Verbosity, "  RangeInfo: 0x%p\n", CxlEntityProtocol->RangeInfo));
    for (int i = 0; i < CxlEntityProtocol->RangeCount; i++) {
      DEBUG ((Verbosity, "    RangeInfo[%d]: 0x%p\n", i, CxlEntityProtocol->RangeInfo[i]));
      DEBUG ((Verbosity, "      Attributes: 0x%p\n", CxlEntityProtocol->RangeInfo[i].Attributes.Uint32 & 0x0FFFFFFF));
      DEBUG ((Verbosity, "      DesiredSize: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DesiredSize));
      DEBUG ((Verbosity, "      DesiredInterleaveGranularity: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DesiredInterleaveGranularity));
      DEBUG ((Verbosity, "      DsmasCount: %u\n", CxlEntityProtocol->RangeInfo[i].DsmasCount));
      DEBUG ((Verbosity, "      DsmasInfo: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo));
      for (int j = 0; j < CxlEntityProtocol->RangeInfo[i].DsmasCount; j++) {
        DEBUG ((Verbosity, "        Dsmas: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas));
        DEBUG ((Verbosity, "          DsmadHandle: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas->DsmadHandle));
        DEBUG ((Verbosity, "          Flags: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas->Flags.Uint8));
        DEBUG ((Verbosity, "            NonVolatile: %u\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas->Flags.Bits.NonVolatile));
        DEBUG ((Verbosity, "            Sharable: %u\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas->Flags.Bits.Sharable));
        DEBUG ((Verbosity, "            HardwareManagedCoherency: %u\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas->Flags.Bits.HardwareManagedCoherency));
        DEBUG ((Verbosity, "            InterconnectSpecificDynamicCapacityManagement: %u\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas->Flags.Bits.InterconnectSpecificDynamicCapacityManagement));
        DEBUG ((Verbosity, "            ReadOnly: %u\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas->Flags.Bits.ReadOnly));
        DEBUG ((Verbosity, "          DpaBase: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas->DpaBase));
        DEBUG ((Verbosity, "          DpaLength: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsmas->DpaLength));
        DEBUG ((Verbosity, "        DsemtsCount: %u\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].DsemtsCount));
        for (int k = 0; k < CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].DsemtsCount; k++) {
          DEBUG ((Verbosity, "          Dsemts: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsemts[k]));
          DEBUG ((Verbosity, "            EfiMemoryType: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsemts[k].EfiMemoryType));
          DEBUG ((Verbosity, "            EfiMemoryAttributes: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsemts[k].EfiMemoryAttributes));
          DEBUG ((Verbosity, "            MemorySize: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsemts[k].MemorySize));
          DEBUG ((Verbosity, "            DpaOffsetFromDsmas: 0x%p\n", CxlEntityProtocol->RangeInfo[i].DsmasInfo[j].Dsemts[k].DpaOffsetFromDsmas));
        }
      }

      DEBUG ((Verbosity, "        MemoryInfoValid: %u\n", CxlEntityProtocol->RangeInfo[i].Attributes.Bits.MemoryInfoValid));
      DEBUG ((Verbosity, "        MemoryActive: %u\n", CxlEntityProtocol->RangeInfo[i].Attributes.Bits.MemoryActive));
      DEBUG ((Verbosity, "        MediaType: %u\n", CxlEntityProtocol->RangeInfo[i].Attributes.Bits.MediaType));
      DEBUG ((Verbosity, "        MemoryClass: %u\n", CxlEntityProtocol->RangeInfo[i].Attributes.Bits.MemoryClass));
      DEBUG ((Verbosity, "        DesiredInterleave: %u\n", CxlEntityProtocol->RangeInfo[i].Attributes.Bits.DesiredInterleave));
      DEBUG ((Verbosity, "        MemoryActiveTimeout: %u\n", CxlEntityProtocol->RangeInfo[i].Attributes.Bits.MemoryActiveTimeout));
      DEBUG ((Verbosity, "      HostPhysicalAddress: 0x%p\n", CxlEntityProtocol->RangeInfo[i].HostPhysicalAddress));
    }

    DEBUG ((Verbosity, "  MemoryRegionCount: %u\n", CxlEntityProtocol->MemoryRegionCount));
    DEBUG ((Verbosity, "  MemoryRegionHandles: 0x%p\n", CxlEntityProtocol->MemoryRegionHandles));
    for (int i = 0; i < CxlEntityProtocol->MemoryRegionCount; i++) {
      DEBUG ((Verbosity, "    MemoryRegion %d: 0x%p\n", i, CxlEntityProtocol->MemoryRegionHandles[i]));
      Status = gBS->HandleProtocol (
                      CxlEntityProtocol->MemoryRegionHandles[i],
                      &gNVIDIACxlMemoryRegionProtocolGuid,
                      (VOID **)&CxlMemoryRegion
                      );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to get Cxl Memory Region Protocol - %r\n", __FUNCTION__, Status));
        continue;
      }

      CxlProtocolLibDumpMemoryRegion (CxlMemoryRegion, Verbosity, 6);
    }
  } else {
    DEBUG ((DEBUG_ERROR, "%a: CxlEntityProtocol is NULL\n", __FUNCTION__));
  }
}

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
  )
{
  if (Indent > MAX_INDENT) {
    DEBUG ((DEBUG_ERROR, "%a: Indent %lu is too large\n", __FUNCTION__, Indent));
    return;
  }

  if (CxlMemoryRegion != NULL) {
    CHAR8  Prefix[MAX_INDENT + 1];
    for (int i = 0; i < Indent; i++) {
      Prefix[i] = ' ';
    }

    Prefix[Indent] = '\0';

    DEBUG ((Verbosity, "%a:%aCxlMemoryRegion: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion));
    DEBUG ((Verbosity, "%a:%a  SelfHandle: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion->SelfHandle));
    DEBUG ((Verbosity, "%a:%a  AssociatedCxlEntityHandle: 0x%p\n\n", __FUNCTION__, Prefix, CxlMemoryRegion->AssociatedCxlEntityHandle));
    DEBUG ((Verbosity, "%a:%a  ParentRegion: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion->ParentRegion));
    DEBUG ((Verbosity, "%a:%a  ChildRegionCount: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->ChildRegionCount));
    for (int i = 0; i < CxlMemoryRegion->ChildRegionCount; i++) {
      DEBUG ((Verbosity, "%a:%a  ChildRegion %d: 0x%p\n", __FUNCTION__, Prefix, i, CxlMemoryRegion->ChildRegions[i]));
      CxlProtocolLibDumpMemoryRegion (CxlMemoryRegion->ChildRegions[i], Verbosity, Indent + 2);
    }

    DEBUG ((Verbosity, "%a:%a  HostPhysicalAddress: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion->HostPhysicalAddress));
    DEBUG ((Verbosity, "%a:%a  Size: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion->Size));
    DEBUG ((Verbosity, "%a:%a  InterleaveGranule: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion->InterleaveGranule));
    DEBUG ((Verbosity, "%a:%a  InterleaveWays: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion->InterleaveWays));
    DEBUG ((Verbosity, "%a:%a  UpstreamInterleaveWays: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion->UpstreamInterleaveWays));
    DEBUG ((Verbosity, "%a:%a  UpstreamInterleavePosition: 0x%p\n\n", __FUNCTION__, Prefix, CxlMemoryRegion->UpstreamInterleavePosition));
    DEBUG ((Verbosity, "%a:%a  Attributes: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Uint16));
    DEBUG ((Verbosity, "%a:%a    DeviceCoherent: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Bits.DeviceCoherent));
    DEBUG ((Verbosity, "%a:%a    HostOnlyCoherent: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Bits.HostOnlyCoherent));
    DEBUG ((Verbosity, "%a:%a    Volatile: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Bits.Volatile));
    DEBUG ((Verbosity, "%a:%a    Persistent: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Bits.Persistent));
    DEBUG ((Verbosity, "%a:%a    FixedDeviceConfiguration: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Bits.FixedDeviceConfiguration));
    DEBUG ((Verbosity, "%a:%a    BI: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Bits.BI));
    DEBUG ((Verbosity, "%a:%a    Reserved: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Bits.Reserved));
    DEBUG ((Verbosity, "%a:%a    HasType2Memory: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Bits.HasType2Memory));
    DEBUG ((Verbosity, "%a:%a    ReadOnly: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->Attributes.Bits.ReadOnly));
    DEBUG ((Verbosity, "%a:%a  EfiMemoryAttributes: 0x%p\n\n", __FUNCTION__, Prefix, CxlMemoryRegion->EfiMemoryAttributes));
    DEBUG ((Verbosity, "%a:%a  NumaDistanceBases: 0x%p\n", __FUNCTION__, Prefix, CxlMemoryRegion->NumaDistanceBases));
    DEBUG ((Verbosity, "%a:%a  NumaDistances: 0x%p\n\n", __FUNCTION__, Prefix, CxlMemoryRegion->NumaDistances));
    DEBUG ((Verbosity, "%a:%a  ProximityDomainValid: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->ProximityDomainValid));
    DEBUG ((Verbosity, "%a:%a  ProximityDomain: %u\n", __FUNCTION__, Prefix, CxlMemoryRegion->ProximityDomain));
    DEBUG ((Verbosity, "%a:%a  DpaOffset: 0x%p\n\n", __FUNCTION__, Prefix, CxlMemoryRegion->DpaOffset));
  }
}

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
  )
{
  CXL_3_2_DVSEC_FLEX_BUS_PORT_STATUS  PortStatus     = { .Uint16 = Status };
  CXL_3_2_DVSEC_FLEX_BUS_PORT_STATUS  PortStatusMask = { .Uint16 = StatusMask };

  if (Message != NULL) {
    DEBUG ((Verbosity, "%a: %a: 0x%x\n", __FUNCTION__, Message, PortStatus.Uint16));
  } else {
    DEBUG ((Verbosity, "%a: 0x%x\n", __FUNCTION__, PortStatus.Uint16));
  }

  if (PortStatusMask.Bits.CacheEnabled) {
    DEBUG ((Verbosity, "%a: CacheEnabled: %u\n", __FUNCTION__, PortStatus.Bits.CacheEnabled));
  }

  if (PortStatusMask.Bits.IoEnabled) {
    DEBUG ((Verbosity, "%a: IoEnabled: %u\n", __FUNCTION__, PortStatus.Bits.IoEnabled));
  }

  if (PortStatusMask.Bits.MemEnabled) {
    DEBUG ((Verbosity, "%a: MemEnabled: %u\n", __FUNCTION__, PortStatus.Bits.MemEnabled));
  }

  if (PortStatusMask.Bits.CxlSyncHdrBypassEnabled) {
    DEBUG ((Verbosity, "%a: CxlSyncHdrBypassEnabled: %u\n", __FUNCTION__, PortStatus.Bits.CxlSyncHdrBypassEnabled));
  }

  if (PortStatusMask.Bits.DriftBufferEnabled) {
    DEBUG ((Verbosity, "%a: DriftBufferEnabled: %u\n", __FUNCTION__, PortStatus.Bits.DriftBufferEnabled));
  }

  if (PortStatusMask.Bits.Cxl68bFlitAndVhEnabled) {
    DEBUG ((Verbosity, "%a: Cxl68bFlitAndVhEnabled: %u\n", __FUNCTION__, PortStatus.Bits.Cxl68bFlitAndVhEnabled));
  }

  if (PortStatusMask.Bits.CxlMultiLogicalDeviceEnabled) {
    DEBUG ((Verbosity, "%a: CxlMultiLogicalDeviceEnabled: %u\n", __FUNCTION__, PortStatus.Bits.CxlMultiLogicalDeviceEnabled));
  }

  if (PortStatusMask.Bits.EvenHalfFailed) {
    DEBUG ((Verbosity, "%a: EvenHalfFailed: %u\n", __FUNCTION__, PortStatus.Bits.EvenHalfFailed));
  }

  if (PortStatusMask.Bits.CxlCorrectableProtocolIdFramingError) {
    DEBUG ((Verbosity, "%a: CxlCorrectableProtocolIdFramingError: %u\n", __FUNCTION__, PortStatus.Bits.CxlCorrectableProtocolIdFramingError));
  }

  if (PortStatusMask.Bits.CxlUncorrectableProtocolIdFramingError) {
    DEBUG ((Verbosity, "%a: CxlUncorrectableProtocolIdFramingError: %u\n", __FUNCTION__, PortStatus.Bits.CxlUncorrectableProtocolIdFramingError));
  }

  if (PortStatusMask.Bits.CxlUnexpectedProtocolIdDropped) {
    DEBUG ((Verbosity, "%a: CxlUnexpectedProtocolIdDropped: %u\n", __FUNCTION__, PortStatus.Bits.CxlUnexpectedProtocolIdDropped));
  }

  if (PortStatusMask.Bits.CxlRetimersPresentMismatched) {
    DEBUG ((Verbosity, "%a: CxlRetimersPresentMismatched: %u\n", __FUNCTION__, PortStatus.Bits.CxlRetimersPresentMismatched));
  }

  if (PortStatusMask.Bits.FlexBusEnableBitsPhase2Mismatch) {
    DEBUG ((Verbosity, "%a: FlexBusEnableBitsPhase2Mismatch: %u\n", __FUNCTION__, PortStatus.Bits.FlexBusEnableBitsPhase2Mismatch));
  }

  if (PortStatusMask.Bits.CxlLatencyOptimized256bFlitEnabled) {
    DEBUG ((Verbosity, "%a: CxlLatencyOptimized256bFlitEnabled: %u\n", __FUNCTION__, PortStatus.Bits.CxlLatencyOptimized256bFlitEnabled));
  }

  if (PortStatusMask.Bits.CxlPbrFlitEnabled) {
    DEBUG ((Verbosity, "%a: CxlPbrFlitEnabled: %u\n", __FUNCTION__, PortStatus.Bits.CxlPbrFlitEnabled));
  }

  if (PortStatusMask.Bits.CxlIoThrottleRequiredAt64Gtps) {
    DEBUG ((Verbosity, "%a: CxlIoThrottleRequiredAt64Gtps: %u\n", __FUNCTION__, PortStatus.Bits.CxlIoThrottleRequiredAt64Gtps));
  }
}
