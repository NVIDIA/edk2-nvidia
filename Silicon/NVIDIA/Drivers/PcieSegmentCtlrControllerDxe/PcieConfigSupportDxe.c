/** @file

  PCIe Controller Driver

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <IndustryStandard/Pci.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcieLib.h>
#include <Library/PciHostBridgeLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/PciHostBridgeResourceAllocation.h>
#include <Protocol/PciRootBridgeConfigurationIo.h>
#include <Protocol/PciRootBridgeIo.h>
#include <Protocol/PciIo.h>
#include <Library/TimerLib.h>
#include "PcieConfigDxe.h"

/**
  Search next pcie capability pointer from current capability offset

  @param[in] CfgBase              device cfg base address
  @param[in] CapPtr               current cap offset
  @param[in] Cap                  cap id searching for

  @retval 0                       CAPID not found, this includes situation where device doesn't exist
  @retval Other                   CAPID found, Offset of desired CAPID
**/
STATIC
UINT8
PCIeFindNextCap (
  UINT64  CfgBase,
  UINT8   CapPtr,
  UINT8   Cap
  )
{
  UINT8   CapId, NextCapPtr;
  UINT16  reg;

  if (!CapPtr) {
    return 0;
  }

  reg   = MmioRead16 (CfgBase + CapPtr);
  CapId = (reg & 0x00ff);
  if (CapId > 0x14) {
    return 0;
  }

  if (CapId == Cap) {
    return CapPtr;
  }

  // DW align capability offset
  NextCapPtr = (reg & 0xfc00) >> 8;
  // Sanity check to make sure NextCapPtr greater than previous one
  // to avoid circle back into an infinite loop
  if (NextCapPtr <= CapPtr) {
    return 0;
  }

  return PCIeFindNextCap (CfgBase, NextCapPtr, Cap);
}

/**
  Search pcie capability offset from pcie legacy config space

  @param[in] CfgBase              device cfg base address
  @param[in] Cap                  cap id searching for

  @retval 0                       CAPID not found, this includes situation where device doesn't exist
  @retval Other                   CAPID found, Offset of desired CAPID
**/
STATIC
UINT8
PCIeFindCap (
  UINT64  CfgBase,
  UINT8   Cap
  )
{
  UINT8   NextCapPtr;
  UINT16  reg;

  reg = MmioRead16 (CfgBase + PCI_CAPBILITY_POINTER_OFFSET);
  // DW align capability pointer/offset
  NextCapPtr = (reg & 0x00fc);
  return PCIeFindNextCap (CfgBase, NextCapPtr, Cap);
}

/**
  Search and return the offset of desired Pci Express Extended Capability ID

  @param[in] DeviceBase           device base address
  @param[in] CapId                Extended CAPID to search for

  @retval 0                       CAPID not found, this includes situation where device doesn't exist
  @retval Other                   CAPID found, Offset of desired CAPID
**/
STATIC
UINT16
PcieBaseFindExtendedCapId (
  IN UINT64  DeviceBase,
  IN UINT16  CapId
  )
{
  UINT16  CapHeaderOffset;
  UINT16  CapHeaderId;
  UINT16  PrevCapHeaderOffset;

  ///
  /// Start to search at Offset 0x100
  /// Get Capability Header, A pointer value of 00h is used to indicate the last capability in the list.
  ///
  CapHeaderId     = 0;
  CapHeaderOffset = EFI_PCIE_CAPABILITY_BASE_OFFSET;
  while (CapHeaderOffset != 0 && CapHeaderId < MAX_PCIE_EXT_OFFSET) {
    PrevCapHeaderOffset = CapHeaderOffset;
    CapHeaderId         = MmioRead16 (DeviceBase + CapHeaderOffset);
    if (CapHeaderId == CapId) {
      return CapHeaderOffset;
    }

    ///
    /// Each capability must be DWORD aligned.
    /// The bottom two bits of all pointers are reserved and must be implemented as 00b
    /// although software must mask them to allow for future uses of these bits.
    ///
    CapHeaderOffset = (MmioRead16 (DeviceBase + CapHeaderOffset + 2) >> 4) & ((UINT16) ~(BIT0 | BIT1));
    // make sure new CapHeaderOffset is incrementing
    if ( !(CapHeaderOffset > PrevCapHeaderOffset)) {
      break;
    }
  }

  return 0;
}

/**
  Set common clock feature settings

  @param[in] MmcfgBase - MMCFG base address of the root port
  @param[in] Bus       - The bus number of this device
  @param[in] Dev       - The device number of this device
  @param[in] Func      - The function number of this device
  @param[in] CmnClkFeatureSettings   - Common clock feature settings struct
**/
VOID
PciTreeTraverseCmnClkFeaturePhase1 (
  UINT64                        MmcfgBase,
  PCI_REG_PCIE_CAPABILITY       PcieCap,
  PCI_REG_PCIE_DEVICE_CONTROL2  DevCtrl2,
  UINT32                        PcieOff,
  PCI_REG_PCIE_LINK_CONTROL     LinkCtrl,
  UINT8                         Bus,
  UINT8                         Dev,
  UINT8                         Func,
  PCIE_PARAMS_CMNCLK            *CmnClkFeatureSettings
  )
{
  // Store parent (rp or dsp) bridge bus device func address
  PCI_REG_PCIE_LINK_STATUS   LinkStatusParent;
  UINT32                     PcieOffParent;
  PCI_REG_PCIE_LINK_CONTROL  LinkCtrlParent;
  PCI_REG_PCIE_LINK_STATUS   LinkStsParent;
  PCI_REG_PCIE_LINK_STATUS   LinkStatus;
  UINT32                     WaitLoop;

  // Only function zero controls common clock setting
  if (Func > 0) {
    return;
  }

  // No DSP or root port has been recorded yet to start
  if (CmnClkFeatureSettings->ParentBdfAddr == 0xFFFFFFFF) {
    if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_ROOT_PORT) || (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_DOWNSTREAM_PORT)) {
      // This is a root port or downstream port on top, set ParentBdfAddr to start
      CmnClkFeatureSettings->ParentBdfAddr = (Bus << 20) | (Dev << 15) | (Func << 12);
      DEBUG ((DEBUG_INFO, "%a: ParentBdfAddr=0x%08X\r\n", __FUNCTION__, CmnClkFeatureSettings->ParentBdfAddr));
    }

    return;
  }

  // Read recorded parent bdf pcie capability
  PcieOffParent = PCIeFindCap (MmcfgBase+CmnClkFeatureSettings->ParentBdfAddr, EFI_PCI_CAPABILITY_ID_PCIEXP);
  if (!PcieOffParent) {
    // Invalid parent bdf record
    DEBUG ((DEBUG_INFO, "%a: Failed to find PcieOffParent for ParentBdfAddr=0x%08X\r\n", __FUNCTION__, CmnClkFeatureSettings->ParentBdfAddr));
    if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_ROOT_PORT) || (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_DOWNSTREAM_PORT)) {
      // This is root port or downstream port, set ParentBdfAddr points to last DSP or RP always
      CmnClkFeatureSettings->ParentBdfAddr = (Bus << 20) | (Dev << 15) | (Func << 12);
      DEBUG ((DEBUG_INFO, "%a: ParentBdfAddr=0x%08X\r\n", __FUNCTION__, CmnClkFeatureSettings->ParentBdfAddr));
    }

    return;
  }

  // Valid parent rp or dsp recorded, read DevCtrl2 of the parent device
  DevCtrl2.Uint16 = MmioRead16 (MmcfgBase+CmnClkFeatureSettings->ParentBdfAddr + PcieOffParent + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2));
  // ARI forwarding only Dev 0 is for the physical device other bits are for extended functions
  if (DevCtrl2.Bits.AriForwarding && (Dev > 0)) {
    DEBUG ((DEBUG_INFO, "%a: ARI forwaring enabled with dev more than 0\r\n", __FUNCTION__));
    return;
  }

  // Only do this for USP or endpoint devices
  if ((PcieCap.Bits.DevicePortType != PCIE_DEVICE_PORT_TYPE_UPSTREAM_PORT) && (PcieCap.Bits.DevicePortType != PCIE_DEVICE_PORT_TYPE_PCIE_ENDPOINT) && (PcieCap.Bits.DevicePortType != PCIE_DEVICE_PORT_TYPE_LEGACY_PCIE_ENDPOINT)) {
    DEBUG ((DEBUG_INFO, "%a: Not endpoint or USP port\r\n", __FUNCTION__));
    if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_ROOT_PORT) || (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_DOWNSTREAM_PORT)) {
      // This is another root port or downstream port, set ParentBdfAddr points to this latest one as start
      CmnClkFeatureSettings->ParentBdfAddr = (Bus << 20) | (Dev << 15) | (Func << 12);
      DEBUG ((DEBUG_INFO, "%a: ParentBdfAddr=0x%08X\r\n", __FUNCTION__, CmnClkFeatureSettings->ParentBdfAddr));
    }

    return;
  }

  // link status of both upstream and this device
  DEBUG ((DEBUG_INFO, "%a: Check link status of both DSP and this device\r\n", __FUNCTION__));
  LinkStatusParent.Uint16 = MmioRead16 (MmcfgBase+CmnClkFeatureSettings->ParentBdfAddr + PcieOffParent + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkStatus));
  LinkStatus.Uint16       = MmioRead16 (MmcfgBase + ((Bus << 20) | (Dev << 15) | (Func << 12)) + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkStatus));
  // Check that the component uses same ref clock on connnector hwinit
  if (!LinkStatusParent.Bits.SlotClockConfiguration || !LinkStatus.Bits.SlotClockConfiguration) {
    // This link is not using common clocking
    DEBUG ((DEBUG_INFO, "%a: Either the DSP : or this device slotclockconfig not set 0x%02x:0x%02x\r\n", __FUNCTION__, LinkStatusParent.Bits.SlotClockConfiguration, LinkStatus.Bits.SlotClockConfiguration));
    return;
  }

  DEBUG ((DEBUG_INFO, "%a: Set common clock for BUS:DEV:FUNC 0x%02X:0x%02X:0x%02X\r\n", __FUNCTION__, Bus, Dev, Func));
  // Set common clock on both upstream parent and this device in this get phase, no need a round trip to set
  DEBUG ((DEBUG_INFO, "%a: Link control at 0x%016LX\r\n", __FUNCTION__, MmcfgBase+CmnClkFeatureSettings->ParentBdfAddr + PcieOffParent + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl)));
  LinkCtrlParent.Uint16                        = MmioRead16 (MmcfgBase+CmnClkFeatureSettings->ParentBdfAddr + PcieOffParent + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl));
  LinkCtrl.Uint16                              = MmioRead16 (MmcfgBase + ((Bus << 20) | (Dev << 15) | (Func << 12)) + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl));
  LinkCtrl.Bits.CommonClockConfiguration       = 1;
  LinkCtrlParent.Bits.CommonClockConfiguration = 1;
  MmioWrite16 (MmcfgBase + ((Bus << 20) | (Dev << 15) | (Func << 12)) + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl), LinkCtrl.Uint16);
  MmioWrite16 (MmcfgBase+CmnClkFeatureSettings->ParentBdfAddr + PcieOffParent + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl), LinkCtrlParent.Uint16);
  // Set all device function common clock to 1
  for (UINT8 DevFunc = 0; DevFunc < 8; DevFunc++) {
    UINT32                     PcieOffFun;
    UINT64                     CfgBaseFunc;
    UINT32                     DidVid;
    PCI_REG_PCIE_LINK_CONTROL  LinkCtrlFunc;

    CfgBaseFunc = MmcfgBase + ((Bus << 20) | (Dev << 15) | (DevFunc << 12));
    DidVid      = MmioRead32 (CfgBaseFunc);
    if ((DidVid == 0) || (DidVid == 0xFFFFFFFF)) {
      // No function 0 then break out unexpected though
      if (DevFunc == 0) {
        break;
      } else {
        continue;
      }
    }

    PcieOffFun = PCIeFindCap (CfgBaseFunc, EFI_PCI_CAPABILITY_ID_PCIEXP);
    // Not a PCIe device NA
    if (!PcieOffFun) {
      break;
    }

    DEBUG ((DEBUG_INFO, "%a: Func set common clock Link control at 0x%016LX\r\n", __FUNCTION__, CfgBaseFunc + PcieOffFun + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl)));
    LinkCtrlFunc.Uint16                        = MmioRead16 (CfgBaseFunc + PcieOffFun + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl));
    LinkCtrlFunc.Bits.CommonClockConfiguration = 1;
    MmioWrite16 (CfgBaseFunc + PcieOffFun + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl), LinkCtrlFunc.Uint16);
  }

  // Retrain the link
  DEBUG ((DEBUG_INFO, "%a: retrain link BUS:DEV:FUNC 0x%02X:0x%02X:0x%02X\r\n", __FUNCTION__, Bus, Dev, Func));
  LinkCtrlParent.Bits.RetrainLink = 1;
  MmioWrite16 (MmcfgBase+CmnClkFeatureSettings->ParentBdfAddr + PcieOffParent + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl), LinkCtrlParent.Uint16);
  // Wait 100ms for training to complete
  MicroSecondDelay (100000);
  // Polling link training status till it is 0. Max wait 30 seconds
  for (WaitLoop = 0; WaitLoop < 30000; WaitLoop++) {
    LinkStsParent.Uint16 = MmioRead16 (MmcfgBase+CmnClkFeatureSettings->ParentBdfAddr + PcieOffParent + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkStatus));
    if (!LinkStsParent.Bits.LinkTraining) {
      break;
    }

    // Wait for 1ms
    MicroSecondDelay (1000);
  }

  if (WaitLoop >= 30000) {
    DEBUG ((DEBUG_INFO, "%a: common clock retrain failed\r\n", __FUNCTION__));
  }

  // This link is set, look for next DSP or RP to start
  CmnClkFeatureSettings->ParentBdfAddr = 0xFFFFFFFF;
  DEBUG ((DEBUG_INFO, "%a: ParentBdfAddr=0x%08X\r\n", __FUNCTION__, CmnClkFeatureSettings->ParentBdfAddr));

  return;
}

/**
  Get phase of MPS feature settings

  @param[in] MmcfgBase - MMCFG base address of the root port
  @param[in] MpsFeatureSettings   - Mps feature settings struct
**/
VOID
PciTreeTraverseMpsFeaturePhase1 (
  NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  *RootBridgeCfgIo,
  PCI_REG_PCIE_DEVICE_CAPABILITY                    DevCap,
  PCIE_PARAMS_MPS                                   *MpsFeatureSettings
  )
{
  EFI_STATUS  Status;
  UINT8       MaxPayload = PCIE_MAX_PAYLOAD_SIZE_4096B;
  UINT32      Socket;
  UINT32      Ctrl;
  UINTN       BufferSize;
  UINT32      *MaxPayloadSize;

  MpsFeatureSettings->MaxPayload = MIN (MpsFeatureSettings->MaxPayload, DevCap.Bits.MaxPayloadSize);
  DEBUG ((DEBUG_INFO, "%a: MaxPayload %02X\r\n", __FUNCTION__, MpsFeatureSettings->MaxPayload));
  // Get pcie mps setup variable size.
  BufferSize = 0;
  Status     = gRT->GetVariable (L"PcieMaxPayloadSize", &gNVIDIAPublicVariableGuid, NULL, &BufferSize, NULL);
  if (Status == EFI_BUFFER_TOO_SMALL) {
    MaxPayloadSize = (UINT32 *)AllocateZeroPool (BufferSize);
    if (MaxPayloadSize != NULL) {
      // Get pcie mps setup variable.
      Status = gRT->GetVariable (L"PcieMaxPayloadSize", &gNVIDIAPublicVariableGuid, NULL, &BufferSize, MaxPayloadSize);
      if (!EFI_ERROR (Status)) {
        Socket = RootBridgeCfgIo->SocketID;
        Ctrl   = RootBridgeCfgIo->ControllerID;
        // According to setup variable to map actual MaxPayload setting.
        if (Socket < PcdGet32 (PcdTegraMaxSockets)) {
          switch ((MaxPayloadSize[Socket] >> (Ctrl * 3)) & 7ULL) {
            case 1:
              MaxPayload = (MaxPayload > PCIE_MAX_PAYLOAD_SIZE_128B) ? PCIE_MAX_PAYLOAD_SIZE_128B : MaxPayload;
              break;
            case 2:
              MaxPayload = (MaxPayload > PCIE_MAX_PAYLOAD_SIZE_256B) ? PCIE_MAX_PAYLOAD_SIZE_256B : MaxPayload;
              break;
            case 3:
              MaxPayload = (MaxPayload > PCIE_MAX_PAYLOAD_SIZE_512B) ? PCIE_MAX_PAYLOAD_SIZE_512B : MaxPayload;
              break;
            case 4:
              MaxPayload = (MaxPayload > PCIE_MAX_PAYLOAD_SIZE_1024B) ? PCIE_MAX_PAYLOAD_SIZE_1024B : MaxPayload;
              break;
            case 5:
              MaxPayload = (MaxPayload > PCIE_MAX_PAYLOAD_SIZE_2048B) ? PCIE_MAX_PAYLOAD_SIZE_2048B : MaxPayload;
              break;
            case 6:
              MaxPayload = (MaxPayload > PCIE_MAX_PAYLOAD_SIZE_4096B) ? PCIE_MAX_PAYLOAD_SIZE_4096B : MaxPayload;
              break;
            default:
            case 0:
              // The default of MaxPayloadSize HII setting is Auto, which means
              // the DevCtrl.Mps will be set to NVIDIA recommended configuration.
              break;
          }
        }
      }

      FreePool (MaxPayloadSize);
    }
  }

  MpsFeatureSettings->MaxPayload = MIN (MpsFeatureSettings->MaxPayload, MaxPayload);
  DEBUG ((DEBUG_INFO, "%a: MaxPayload %02X\r\n", __FUNCTION__, MpsFeatureSettings->MaxPayload));
}

/**
  Get phase of CTO feature settings

  @param[in] DeviceBase - Device config base address (BDF already added)
  @param[in] CtoFeatureSettings   - CTO feature settings struct
**/
VOID
PciTreeTraverseCtoFeaturePhase1 (
  UINT64                           DeviceBase,
  PCI_REG_PCIE_DEVICE_CAPABILITY2  DevCap2,
  PCI_REG_PCIE_DEVICE_CONTROL2     DevCtrl2,
  UINT32                           PcieOff,
  PCIE_PARAMS_CTO                  *CtoFeatureSettings
  )
{
  // Range A B
  if (DevCap2.Bits.CompletionTimeoutRanges < 6) {
    // Support range B
    if (DevCap2.Bits.CompletionTimeoutRanges & BIT1) {
      DEBUG ((DEBUG_INFO, "%a: Set CTO range B bit 3:0 devicecontrol2\r\n", __FUNCTION__));
      DevCtrl2.Bits.CompletionTimeoutValue = 6;
      // Set to 0110 - 65ms - 210ms range B
    } else if (DevCap2.Bits.CompletionTimeoutRanges & BIT0) {
      // set to 0010 - 1ms - 10ms range A
      DEBUG ((DEBUG_INFO, "%a: Set CTO range A bit 3:0 devicecontrol2\r\n", __FUNCTION__));
      DevCtrl2.Bits.CompletionTimeoutValue = 2;
    }

    // Range C default
  } else {
    // set to default expect 260-900ms range c
    DEBUG ((DEBUG_INFO, "%a: Set CTO range C default  bit 3:0 devicecontrol2\r\n", __FUNCTION__));
    DevCtrl2.Bits.CompletionTimeoutValue = CtoFeatureSettings->CompletionTimeoutValue;
  }

  MmioWrite16 (DeviceBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2), DevCtrl2.Uint16);
}

/**
  Get phase of ASPM feature settings

  @param[in] MmcfgBase - MMCFG base address of the root port
  @param[in] AspmFeatureSettings   - Aspm feature settings struct
**/
VOID
PciTreeTraverseAspmFeaturePhase1 (
  PCI_REG_PCIE_LINK_CAPABILITY    LinkCap,
  PCI_REG_PCIE_DEVICE_CAPABILITY  DevCap,
  PCI_REG_PCIE_CAPABILITY         PcieCap,
  PCIE_PARAMS_ASPM                *AspmFeatureSettings
  )
{
  DEBUG ((DEBUG_INFO, "%a: ASPM LinkCap support %02X\r\n", __FUNCTION__, LinkCap.Bits.Aspm));
  AspmFeatureSettings->Aspm &= LinkCap.Bits.Aspm;
  // L0s enable
  if (AspmFeatureSettings->Aspm & BIT0) {
    if (AspmFeatureSettings->L0sExitLatency < LinkCap.Bits.L0sExitLatency ) {
      DEBUG ((DEBUG_INFO, "%a: ASPM LinkCap L0sExitLatency %02X\r\n", __FUNCTION__, LinkCap.Bits.L0sExitLatency));
      AspmFeatureSettings->L0sExitLatency = LinkCap.Bits.L0sExitLatency;
    }
  }

  // L1 enable
  if (AspmFeatureSettings->Aspm & BIT1) {
    if (AspmFeatureSettings->L1ExitLatency < LinkCap.Bits.L1ExitLatency) {
      DEBUG ((DEBUG_INFO, "%a: ASPM LinkCap L1ExitLatency %02X\r\n", __FUNCTION__, LinkCap.Bits.L1ExitLatency));
      AspmFeatureSettings->L1ExitLatency = LinkCap.Bits.L1ExitLatency;
    }
  }

  if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_LEGACY_PCIE_ENDPOINT) || (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_PCIE_ENDPOINT)) {
    // Longest L0s latency in the path from the root port exceeded endpoint acceptable l0s exit latency, disable l0s
    if (AspmFeatureSettings->L0sExitLatency > DevCap.Bits.EndpointL0sAcceptableLatency) {
      DEBUG ((DEBUG_INFO, "%a: ASPM EndpointL0sAcceptableLatency less disable L0s\r\n", __FUNCTION__));
      AspmFeatureSettings->Aspm &= ~BIT0;
    }

    // Longest L1 latency in the path from the root port exceeded endpoint acceptable L1 exit latency, disable L1
    if ( AspmFeatureSettings->L1ExitLatency > DevCap.Bits.EndpointL1AcceptableLatency) {
      DEBUG ((DEBUG_INFO, "%a: ASPM EndpointL1AcceptableLatency less disable L1\r\n", __FUNCTION__));
      AspmFeatureSettings->Aspm &= ~BIT1;
    }
  }
}

/**
  Get phase of PTM feature settings

  @param[in] DeviceBase - Device config base address (BDF already added)
  @param[in] PtmFeatureSettings   - Ptm feature settings struct
**/
VOID
PciTreeTraversePtmFeaturePhase1 (
  UINT64                   DeviceBase,
  PCI_REG_PCIE_CAPABILITY  PcieCap,
  PCIE_PARAMS_PTM          *PtmFeatureSettings
  )
{
  UINT32                                 PtmOffset = 0;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_PTM  PtmCap;

  PtmOffset = PcieBaseFindExtendedCapId (DeviceBase, PCI_EXPRESS_EXTENDED_CAPABILITY_PTM_ID);
  if (!PtmOffset) {
    DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM not supported\r\n", __FUNCTION__));
    return;
  }

  MmioReadBuffer8 (DeviceBase + PtmOffset, sizeof (PtmCap), (UINT8 *)&PtmCap);
  switch (PcieCap.Bits.DevicePortType) {
    case PCIE_DEVICE_PORT_TYPE_ROOT_PORT:
      DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM root port\r\n", __FUNCTION__));
      if (!PtmCap.Capability.Bits.PTMRootCapable || !PtmCap.Capability.Bits.PTMResponderCapable) {
        DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM root port not support PTM\r\n", __FUNCTION__));
        PtmCap.Control.Bits.PTMEnable = 0;
        PtmFeatureSettings->Ptm       = 0;
        break;
      }

      PtmCap.Control.Bits.PTMEnable            = 1;
      PtmCap.Control.Bits.RootSelect           = 1;
      PtmCap.Control.Bits.EffectiveGranularity = PtmCap.Capability.Bits.LocalClockGranularity;
      PtmFeatureSettings->EffectiveGranularity = PtmCap.Control.Bits.EffectiveGranularity;
      break;
    case PCIE_DEVICE_PORT_TYPE_UPSTREAM_PORT:
      DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM USP\r\n", __FUNCTION__));
      if (!PtmCap.Capability.Bits.PTMRequesterCapable) {
        DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM USP not support PTM\r\n", __FUNCTION__));
        PtmCap.Control.Bits.PTMEnable            = 0;
        PtmFeatureSettings->Ptm                  = 0;
        PtmFeatureSettings->EffectiveGranularity = 0;
        break;
      }

      PtmCap.Control.Bits.PTMEnable = 1;
      if (PtmCap.Capability.Bits.PTMRootCapable && PtmFeatureSettings->EffectiveGranularity) {
        if ((PtmCap.Capability.Bits.LocalClockGranularity == 0) || (PtmFeatureSettings->EffectiveGranularity < PtmCap.Capability.Bits.LocalClockGranularity)) {
          PtmFeatureSettings->EffectiveGranularity = PtmCap.Capability.Bits.LocalClockGranularity;
          DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM ptm EffectiveGranularity at USP=0x%0x\r\n", __FUNCTION__, PtmFeatureSettings->EffectiveGranularity));
        }
      }

      PtmCap.Control.Bits.EffectiveGranularity = PtmFeatureSettings->EffectiveGranularity;
      break;
    case PCIE_DEVICE_PORT_TYPE_DOWNSTREAM_PORT:
      DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM DSP\r\n", __FUNCTION__));
      if (!PtmCap.Capability.Bits.PTMResponderCapable) {
        DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM DSP not support PTM\r\n", __FUNCTION__));
        PtmCap.Control.Bits.PTMEnable            = 0;
        PtmFeatureSettings->Ptm                  = 0;
        PtmFeatureSettings->EffectiveGranularity = 0;
        break;
      }

      PtmCap.Control.Bits.PTMEnable = 1;
      if (PtmCap.Capability.Bits.PTMRootCapable && PtmFeatureSettings->EffectiveGranularity) {
        if ((PtmCap.Capability.Bits.LocalClockGranularity == 0) || (PtmFeatureSettings->EffectiveGranularity < PtmCap.Capability.Bits.LocalClockGranularity)) {
          PtmFeatureSettings->EffectiveGranularity = PtmCap.Capability.Bits.LocalClockGranularity;
          DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM PTM EffectiveGranularity at DSP=0x%0x\r\n", __FUNCTION__, PtmFeatureSettings->EffectiveGranularity));
        }
      }

      PtmCap.Control.Bits.EffectiveGranularity = PtmFeatureSettings->EffectiveGranularity;
      break;
    case PCIE_DEVICE_PORT_TYPE_PCIE_ENDPOINT:
    case PCIE_DEVICE_PORT_TYPE_LEGACY_PCIE_ENDPOINT:
      DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM endpoint\r\n", __FUNCTION__));
      if (!PtmCap.Capability.Bits.PTMRequesterCapable) {
        DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_PTM endpoint PTM not supported\r\n", __FUNCTION__));
        PtmCap.Control.Bits.PTMEnable = 0;
      }

      PtmCap.Control.Bits.PTMEnable            = 1;
      PtmCap.Control.Bits.EffectiveGranularity = PtmFeatureSettings->EffectiveGranularity;
      break;
    default:
      break;
  }

  MmioWrite32 (DeviceBase + PtmOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_PTM, Control), PtmCap.Control.Uint32);
}

/**
  Get phase of MPS feature settings

  @param[in] MmcfgBase - MMCFG base address of the root port
  @param[in] MpsFeatureSettings   - Mps feature settings struct
**/
VOID
PciTreeTraverseAriFeaturePhase2 (
  UINT64                        CfgBase,
  PCI_REG_PCIE_CAPABILITY       PcieCap,
  UINT32                        PcieOff,
  PCI_REG_PCIE_DEVICE_CONTROL2  DevCtrl2,
  PCIE_PARAMS_ARI               *AriFeatureSettings
  )
{
  UINT32  SriovOffset;
  UINT32  AriOffset;
  UINT16  SriovCtrl;

  SriovOffset = PcieBaseFindExtendedCapId (CfgBase, EFI_PCIE_CAPABILITY_ID_SRIOV);
  AriOffset   = PcieBaseFindExtendedCapId (CfgBase, EFI_PCIE_CAPABILITY_ID_ARI);
  // Clear or set ARI forwarding in SRIOV control if sriov supported
  if (SriovOffset) {
    DEBUG ((DEBUG_INFO, "%a: ARI SriovOffset support\r\n", __FUNCTION__));
    // ARI device
    if (AriOffset) {
      DEBUG ((DEBUG_INFO, "%a: ARI device\r\n", __FUNCTION__));
      SriovOffset += EFI_PCIE_CAPABILITY_ID_SRIOV_CONTROL;
      SriovCtrl    = MmioRead16 (CfgBase + SriovOffset);
      // Clear bit 4
      SriovCtrl &= ~EFI_PCIE_CAPABILITY_ID_SRIOV_CONTROL_ARI_HIERARCHY;
      SriovCtrl |= AriFeatureSettings->AriForwarding ? EFI_PCIE_CAPABILITY_ID_SRIOV_CONTROL_ARI_HIERARCHY : 0;
      DEBUG ((DEBUG_INFO, "%a: ARI device SRIOV AriForwarding=0x%02X\r\n", __FUNCTION__, AriFeatureSettings->AriForwarding));
      MmioWrite16 (CfgBase + SriovOffset, SriovCtrl);
    }
  }

  // Set ARI forwarding in the hierchy
  if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_ROOT_PORT) || (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_DOWNSTREAM_PORT)) {
    DevCtrl2.Bits.AriForwarding = AriFeatureSettings->AriForwarding;
    DEBUG ((DEBUG_INFO, "%a: ARI bridge DevCtrl2=0x%04X AriForwarding=0x%02X\r\n", __FUNCTION__, DevCtrl2.Uint16, AriFeatureSettings->AriForwarding));
    MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2), DevCtrl2.Uint16);
  }
}
