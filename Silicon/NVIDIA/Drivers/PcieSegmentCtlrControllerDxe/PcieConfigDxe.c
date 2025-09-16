/** @file

  PCIe Controller Driver

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION. All rights reserved.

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
#include <IndustryStandard/PciExpress60.h>
#include "PcieConfigDxe.h"

/**
 * Init default pcie feature settings
 *
  @param[in] PCIE_SETTINGS_PARAMS  *FeatureSettings,
**/
VOID
PciInitFeatureSettings (
  PCIE_SETTINGS_PARAMS  *FeatureSettings
  )
{
  for (PCIE_FAETURE_SETTINGS FeatureType = PCIE_FEATURE_CMNCLK; FeatureType < PCIE_FEATURE_MAX; FeatureType++) {
    switch (FeatureType) {
      case PCIE_FEATURE_CMNCLK:
        FeatureSettings[FeatureType].FeatureType                 = PCIE_FEATURE_CMNCLK;
        FeatureSettings[FeatureType].Params.Cmnclk.ParentBdfAddr = 0xFFFFFFFF;
        break;
      case PCIE_FEATURE_ASPM:
        FeatureSettings[FeatureType].FeatureType                = PCIE_FEATURE_ASPM;
        FeatureSettings[FeatureType].Params.Aspm.Aspm           = 0;
        FeatureSettings[FeatureType].Params.Aspm.L0sExitLatency = 0;
        FeatureSettings[FeatureType].Params.Aspm.L1ExitLatency  = 0;
        break;
      case PCIE_FEATURE_CTO:
        FeatureSettings[FeatureType].FeatureType = PCIE_FEATURE_CTO;
        // Set to 260-900ms range
        FeatureSettings[FeatureType].Params.Cto.CompletionTimeoutValue = 9;
        break;
      case PCIE_FEATURE_MPS:
        FeatureSettings[FeatureType].FeatureType           = PCIE_FEATURE_MPS;
        FeatureSettings[FeatureType].Params.Mps.MaxPayload = 5;
        break;
      case PCIE_FEATURE_EXTTAG:
        FeatureSettings[FeatureType].FeatureType                    = PCIE_FEATURE_EXTTAG;
        FeatureSettings[FeatureType].Params.ExtTag.ExtendedTagField = 1;
        FeatureSettings[FeatureType].Params.ExtTag.HasEndpoint      = 0;
        break;
      case PCIE_FEATURE_ATOMICOP:
        FeatureSettings[FeatureType].FeatureType                       = PCIE_FEATURE_ATOMICOP;
        FeatureSettings[FeatureType].Params.AtomicOp.AtomicOpReqEnable = 1;
        DEBUG ((DEBUG_INFO, "%a: Init AtomicOp default policy = 1 (enable)\r\n", __FUNCTION__));
        break;
      case PCIE_FEATURE_ARI:
        FeatureSettings[FeatureType].FeatureType              = PCIE_FEATURE_ARI;
        FeatureSettings[FeatureType].Params.Ari.AriForwarding = 0;
        break;
      case PCIE_FEATURE_LTR:
        FeatureSettings[FeatureType].FeatureType = PCIE_FEATURE_LTR;
        /* Once a policy for LTR is set, it will be applied to all devices in the path */
        FeatureSettings[FeatureType].Params.Ltr.Ltr = 0;
        break;
      case PCIE_FEATURE_MRRS:
        FeatureSettings[FeatureType].FeatureType                = PCIE_FEATURE_MRRS;
        FeatureSettings[FeatureType].Params.Mrrs.MaxReadReqSize = 5;
        break;
      case PCIE_FEATURE_RO:
        FeatureSettings[FeatureType].FeatureType          = PCIE_FEATURE_RO;
        FeatureSettings[FeatureType].Params.Ro.RelaxOrder = 1;
        break;
      case PCIE_FEATURE_NoSNP:
        FeatureSettings[FeatureType].FeatureType          = PCIE_FEATURE_NoSNP;
        FeatureSettings[FeatureType].Params.NoSnp.NoSnoop = 0xFF;
        break;
      case PCIE_FEATURE_EXTSYNC:
        FeatureSettings[FeatureType].FeatureType                 = PCIE_FEATURE_EXTSYNC;
        FeatureSettings[FeatureType].Params.ExtSync.ExtendedSync = 0;
        break;
      case PCIE_FEATURE_PTM:
        FeatureSettings[FeatureType].FeatureType                     = PCIE_FEATURE_PTM;
        FeatureSettings[FeatureType].Params.Ptm.Ptm                  = 0;
        FeatureSettings[FeatureType].Params.Ptm.EffectiveGranularity = 0;
        break;
      case PCIE_FEATURE_10BITTAG:
        FeatureSettings[FeatureType].FeatureType                       = PCIE_FEATURE_10BITTAG;
        FeatureSettings[FeatureType].Params.TenBitTag.TenBitTagSupport = 1;
        FeatureSettings[FeatureType].Params.TenBitTag.HasEndpoint      = 0;
        break;
      case PCIE_FEATURE_14BITTAG:
        FeatureSettings[FeatureType].FeatureType                                 = PCIE_FEATURE_14BITTAG;
        FeatureSettings[FeatureType].Params.FourteenBitTag.FourteenBitTagSupport = 1;
        FeatureSettings[FeatureType].Params.FourteenBitTag.HasEndpoint           = 0;
        break;
      default:
        break;
    }
  }
}

/**
  Walk root port and downstream devices hierachy to get various pcie settings in the hierachy,
  some features that are path dependent, from the root port down to the device, instead full root port topology dependent
  are set in this phase.

  In this phase, temperary bus numbers are assigned so that all the devices downstream of the root port topology are enumerated
  with features support checked.

  @param[in] RootBridgeCfgIo - The root port config io protocol instance
  @param[in] Bus       - The bus number of this device
  @param[in] Dev       - The device number of this device
  @param[in] Func      - The function number of this device
  @param[in,out] *FeatureSettings  - This records various pcie settings of the topology
  @param[in,out] *NextBus     - Next bus used by this topology starting from the root port
  @param[in] MaxBusNumber     - Max bus number of the root port
**/
VOID
PciTreeTraverseFeaturePhase1 (
  NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  *RootBridgeCfgIo,
  UINT8                                             Bus,
  UINT8                                             Dev,
  UINT8                                             Func,
  PCIE_SETTINGS_PARAMS                              *FeatureSettings,
  UINT8                                             *NextBus,
  UINT8                                             MaxBusNumber
  )
{
  EFI_STATUS                       Status;
  UINT64                           CfgBase;
  UINT32                           Data32;
  UINT32                           PcieOff = 0;
  UINT8                            PcieDev;
  UINT8                            PcieFunc;
  UINT8                            SecBus;
  BOOLEAN                          DeviceFound = FALSE;
  PCI_REG_PCIE_DEVICE_CAPABILITY   DevCap;
  PCI_REG_PCIE_CAPABILITY          PcieCap;
  PCI_REG_PCIE_DEVICE_CAPABILITY2  DevCap2;
  PCI_REG_PCIE_DEVICE_CONTROL2     DevCtrl2;
  PCI_REG_PCIE_LINK_CAPABILITY     LinkCap;
  PCI_REG_PCIE_LINK_CONTROL        LinkCtrl;
  PCIE_SETTINGS_PARAMS             FeatureSettingsCopy[PCIE_FEATURE_MAX];

  CfgBase = RootBridgeCfgIo->EcamBase + PCI_ECAM_ADDRESS (Bus, Dev, Func, 0);
  // Read DIDVID
  Data32 =  MmioRead32 (CfgBase);
  // Device not present, return
  if ((Data32 == 0) || (Data32 == 0xFFFFFFFF)) {
    return;
  }

  // Get pcie offset
  Status = PcieLibLocatePciCapabilityViaConfig (CfgBase, EFI_PCI_CAPABILITY_ID_PCIEXP, (UINT8 *)&PcieOff, NULL);
  // Not a PCIe device, return
  if (EFI_ERROR (Status) || !PcieOff) {
    return;
  }

  DEBUG ((DEBUG_INFO, "%a: Bus:Dev:Func %02X:%02X:%02X\r\n", __FUNCTION__, Bus, Dev, Func));

  // Read device capability register
  DevCap.Uint32  = MmioRead32 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceCapability));
  PcieCap.Uint16 = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, Capability));
  DevCap2.Uint32 = MmioRead32 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceCapability2));
  LinkCap.Uint32 = MmioRead32 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkCapability));

  DEBUG ((DEBUG_INFO, "%a:CfgBase=0x%016lx Bus:Dev:Func %02X:%02X:%02X\r\n", __FUNCTION__, CfgBase, Bus, Dev, Func));
  for (PCIE_FAETURE_SETTINGS FeatureType = PCIE_FEATURE_CMNCLK; FeatureType < PCIE_FEATURE_MAX; FeatureType++) {
    switch (FeatureSettings[FeatureType].FeatureType) {
      case PCIE_FEATURE_CMNCLK:
        DevCtrl2.Uint16 = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2));
        LinkCtrl.Uint16 = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl));
        PciTreeTraverseCmnClkFeaturePhase1 (RootBridgeCfgIo->EcamBase, PcieCap, DevCtrl2, PcieOff, LinkCtrl, Bus, Dev, Func, &FeatureSettings[FeatureType].Params.Cmnclk);
        break;
      case PCIE_FEATURE_MPS:
        FeatureSettings[FeatureType].Params.Mps.MaxPayload = MIN (FeatureSettings[FeatureType].Params.Mps.MaxPayload, DevCap.Bits.MaxPayloadSize);
        DEBUG ((DEBUG_INFO, "%a: MaxPayload %02X\r\n", __FUNCTION__, FeatureSettings[FeatureType].Params.Mps.MaxPayload));
        break;
      case PCIE_FEATURE_LTR:
        // Only function zero controls LTR
        if (Func > 0) {
          break;
        }

        if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_ROOT_PORT) ||
            (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_UPSTREAM_PORT) ||
            (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_DOWNSTREAM_PORT) ||
            (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_PCIE_ENDPOINT))
        {
          // Check ltr capability2 register bit 11, set based on policy and support for the path from the root port
          FeatureSettings[FeatureType].Params.Ltr.Ltr &= DevCap2.Bits.LtrMechanism;
          DevCtrl2.Uint16                              = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2));
          DevCtrl2.Bits.LtrMechanism                   = FeatureSettings[FeatureType].Params.Ltr.Ltr;
          DEBUG ((DEBUG_INFO, "%a: set LTR bit 10 devicecontrol2 %02X\r\n", __FUNCTION__, DevCtrl2.Bits.LtrMechanism));
          MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2), DevCtrl2.Uint16);
        }

        break;
      case PCIE_FEATURE_ATOMICOP:
        if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_ROOT_PORT) ||
            (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_UPSTREAM_PORT) ||
            (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_DOWNSTREAM_PORT))
        {
          // Enable only when RP, DSP or USP supports atomic routing for the root port hierachy
          DEBUG ((
            DEBUG_INFO,
            "%a: Phase1 Bus:%02X Dev:%02X Func:%02X DevCap2.AtomicOpRouting=%d Before=%d\r\n",
            __FUNCTION__,
            Bus,
            Dev,
            Func,
            DevCap2.Bits.AtomicOpRouting,
            FeatureSettings[FeatureType].Params.AtomicOp.AtomicOpReqEnable
            ));
          FeatureSettings[FeatureType].Params.AtomicOp.AtomicOpReqEnable &= DevCap2.Bits.AtomicOpRouting;
          DEBUG ((DEBUG_INFO, "%a: AtomicOpReqEnable After=%d\r\n", __FUNCTION__, FeatureSettings[FeatureType].Params.AtomicOp.AtomicOpReqEnable));
        }

        break;
      case PCIE_FEATURE_EXTTAG:
        // Check extended Tag cap on bit 5
        FeatureSettings[FeatureType].Params.ExtTag.ExtendedTagField &= DevCap.Bits.ExtendedTagField;
        DEBUG ((DEBUG_INFO, "%a: ExtendedTagField %02X\r\n", __FUNCTION__, FeatureSettings[FeatureType].Params.ExtTag.ExtendedTagField));
        if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_PCIE_ENDPOINT) || (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_LEGACY_PCIE_ENDPOINT)) {
          // Detect endpoint to apply safe settings for hot plug support
          FeatureSettings[FeatureType].Params.ExtTag.HasEndpoint = 1;
          DEBUG ((DEBUG_INFO, "%a: ENDPOINT\r\n", __FUNCTION__));
        }

        break;
      case PCIE_FEATURE_10BITTAG:
        // 10 bit tag completer support topology wide of the root port, including switch supporting 10bit completer in error handling flow
        FeatureSettings[FeatureType].Params.TenBitTag.TenBitTagSupport &= DevCap2.Bits.TenBitTagCompleterSupported;
        DEBUG ((DEBUG_INFO, "%a: TenBitTagSupport %02X\r\n", __FUNCTION__, FeatureSettings[FeatureType].Params.TenBitTag.TenBitTagSupport));
        if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_PCIE_ENDPOINT) || (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_LEGACY_PCIE_ENDPOINT)) {
          FeatureSettings[FeatureType].Params.TenBitTag.HasEndpoint = 1;
          DEBUG ((DEBUG_INFO, "%a: ENDPOINT\r\n", __FUNCTION__));
        }

        break;
      case PCIE_FEATURE_14BITTAG:
      {
        UINT32                           Device3Offset = 0;
        EFI_STATUS                       Status;
        PCI_REG_PCIE_DEVICE_CAPABILITY3  DevCap3;
        PCI_REG_PCIE_LINK_STATUS2        LnkSta2;

        // Find Device3 extended capability
        Status = PcieLibLocatePciExpressCapabilityViaConfig (CfgBase, PCI_EXPRESS_EXTENDED_CAPABILITY_DEVICE3_ID, &Device3Offset);
        if (!EFI_ERROR (Status)) {
          // Read Device3 Capability register
          DevCap3.Uint32 = MmioRead32 (CfgBase + Device3Offset + EFI_PCIE_CAPABILITY_DEVICE_CAPABILITIES_3_OFFSET);
          // 14 bit tag completer support topology wide of the root port, including switch supporting 14bit completer in error handling flow
          FeatureSettings[FeatureType].Params.FourteenBitTag.FourteenBitTagSupport &= DevCap3.Bits.FourteenBitTagCompleter;
          if (FeatureSettings[FeatureType].Params.FourteenBitTag.FourteenBitTagSupport) {
            // Read Link Status 2 Register
            LnkSta2.Uint16 = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkStatus2));
            if (!LnkSta2.Bits.FlitModeStatus) {
              FeatureSettings[FeatureType].Params.FourteenBitTag.FourteenBitTagSupport = 0;
              DEBUG ((DEBUG_INFO, "%a: FlitModeStatus is not set, disabling 14-bit tag support\r\n", __FUNCTION__));
            }
          }

          DEBUG ((DEBUG_INFO, "%a: FourteenBitTagSupport %02X\r\n", __FUNCTION__, FeatureSettings[FeatureType].Params.FourteenBitTag.FourteenBitTagSupport));
        } else {
          // Device3 capability not found, disable 14-bit tag support
          FeatureSettings[FeatureType].Params.FourteenBitTag.FourteenBitTagSupport = 0;
          DEBUG ((DEBUG_INFO, "%a: Device3 capability not found, disabling 14-bit tag support\r\n", __FUNCTION__));
        }

        // Detect endpoint to apply safe settings for hot plug support
        if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_PCIE_ENDPOINT) || (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_LEGACY_PCIE_ENDPOINT)) {
          FeatureSettings[FeatureType].Params.FourteenBitTag.HasEndpoint = 1;
          DEBUG ((DEBUG_INFO, "%a: ENDPOINT\r\n", __FUNCTION__));
        }

        break;
      }
      case PCIE_FEATURE_CTO:
        // Set CTO based on range support, if range C support, use range C, else range B else range A
        PciTreeTraverseCtoFeaturePhase1 (CfgBase, DevCap2, DevCtrl2, PcieOff, &FeatureSettings[FeatureType].Params.Cto);
        break;
      case PCIE_FEATURE_ARI:
        // ARI forwarding needs to be supported in the hierachy to enable the feature
        if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_ROOT_PORT) ||
            (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_DOWNSTREAM_PORT))
        {
          DEBUG ((DEBUG_INFO, "%a: AriForwarding support %02X\r\n", __FUNCTION__, DevCap2.Bits.AriForwarding));
          FeatureSettings[FeatureType].Params.Ari.AriForwarding &= DevCap2.Bits.AriForwarding;
        }

        break;
      case PCIE_FEATURE_ASPM:
        PciTreeTraverseAspmFeaturePhase1 (LinkCap, DevCap, PcieCap, &FeatureSettings[FeatureType].Params.Aspm);
        // Save exit latency collected so far to be used in next recursive call
        FeatureSettingsCopy[PCIE_FEATURE_ASPM].FeatureType                = PCIE_FEATURE_ASPM;
        FeatureSettingsCopy[PCIE_FEATURE_ASPM].Params.Aspm.Aspm           = FeatureSettings[PCIE_FEATURE_ASPM].Params.Aspm.Aspm;
        FeatureSettingsCopy[PCIE_FEATURE_ASPM].Params.Aspm.L0sExitLatency = FeatureSettings[PCIE_FEATURE_ASPM].Params.Aspm.L0sExitLatency;
        FeatureSettingsCopy[PCIE_FEATURE_ASPM].Params.Aspm.L1ExitLatency  = FeatureSettings[PCIE_FEATURE_ASPM].Params.Aspm.L1ExitLatency;
        break;
      case PCIE_FEATURE_PTM:
        // Set PTM for the path from the root port down
        PciTreeTraversePtmFeaturePhase1 (CfgBase, PcieCap, &FeatureSettings[FeatureType].Params.Ptm);
        // Save PTM settings collected so far to be used in next recursive call
        FeatureSettingsCopy[PCIE_FEATURE_PTM].FeatureType                     = PCIE_FEATURE_PTM;
        FeatureSettingsCopy[PCIE_FEATURE_PTM].Params.Ptm.Ptm                  = FeatureSettings[PCIE_FEATURE_PTM].Params.Ptm.Ptm;
        FeatureSettingsCopy[PCIE_FEATURE_PTM].Params.Ptm.EffectiveGranularity = FeatureSettings[PCIE_FEATURE_PTM].Params.Ptm.EffectiveGranularity;
        break;
      default:
        break;
    }
  }

  // Is this bridge device?
  if (!(MmioRead8 (CfgBase + PCI_HEADER_TYPE_OFFSET) & 0x7F)) {
    return;
  }

  // Assign secondary and subordinate bus numbers to start enumeration at the secondary bus.
  *NextBus = *NextBus+1;
  if (*NextBus > MaxBusNumber) {
    DEBUG ((DEBUG_ERROR, "%d: *NextBus = 0x%02x, MaxBusNumber = 0x%02x\n", __LINE__, *NextBus, MaxBusNumber));
    return;
  }

  MmioWrite8 (CfgBase + PCI_BRIDGE_PRIMARY_BUS_REGISTER_OFFSET, Bus);
  MmioWrite8 (CfgBase + PCI_BRIDGE_SECONDARY_BUS_REGISTER_OFFSET, *NextBus);
  MmioWrite8 (CfgBase + PCI_BRIDGE_SUBORDINATE_BUS_REGISTER_OFFSET, MaxBusNumber);
  SecBus = *NextBus;

  for (PcieDev = 0; PcieDev <= PCI_MAX_DEVICE; PcieDev++) {
    for (PcieFunc = 0; PcieFunc <= PCI_MAX_FUNC; PcieFunc++) {
      UINT64  CfgBaseLocal;
      CfgBaseLocal = RootBridgeCfgIo->EcamBase + PCI_ECAM_ADDRESS (SecBus, PcieDev, PcieFunc, 0);
      // Read DIDVID
      Data32 =  MmioRead32 (CfgBaseLocal);
      // Device not present, return
      if ((Data32 == 0) || (Data32 == 0xFFFFFFFF)) {
        if (PcieFunc != 0) {
          continue; // go to next function
        } else {
          break;    // if no function 0 then go to next device
        }
      }

      DeviceFound = TRUE;
      PciTreeTraverseFeaturePhase1 (RootBridgeCfgIo, SecBus, PcieDev, PcieFunc, FeatureSettings, NextBus, MaxBusNumber);

      // Restore settings at the bridge
      FeatureSettings[PCIE_FEATURE_PTM].FeatureType                     = PCIE_FEATURE_PTM;
      FeatureSettings[PCIE_FEATURE_PTM].Params.Ptm.Ptm                  = FeatureSettingsCopy[PCIE_FEATURE_PTM].Params.Ptm.Ptm;
      FeatureSettings[PCIE_FEATURE_PTM].Params.Ptm.EffectiveGranularity = FeatureSettingsCopy[PCIE_FEATURE_PTM].Params.Ptm.EffectiveGranularity;

      FeatureSettings[PCIE_FEATURE_ASPM].FeatureType                = PCIE_FEATURE_ASPM;
      FeatureSettings[PCIE_FEATURE_ASPM].Params.Aspm.Aspm           = FeatureSettingsCopy[PCIE_FEATURE_ASPM].Params.Aspm.Aspm;
      FeatureSettings[PCIE_FEATURE_ASPM].Params.Aspm.L0sExitLatency = FeatureSettingsCopy[PCIE_FEATURE_ASPM].Params.Aspm.L0sExitLatency;
      FeatureSettings[PCIE_FEATURE_ASPM].Params.Aspm.L1ExitLatency  = FeatureSettingsCopy[PCIE_FEATURE_ASPM].Params.Aspm.L1ExitLatency;

      // Not multi function device, go to next dev
      if ((PcieFunc == 0) && !(MmioRead8 (CfgBaseLocal + PCI_HEADER_TYPE_OFFSET) & HEADER_TYPE_MULTI_FUNCTION)) {
        break;
      }
    }
  }

  // Ensure the bridge consumes at least its secondary bus number, even if empty
  // This prevents sibling devices from reusing the secondary bus number
  if (*NextBus < SecBus) {
    *NextBus = SecBus;
  }

  // Set the subordinate bus for this device to the next bus to continue enumeration
  MmioWrite8 (CfgBase + PCI_BRIDGE_SUBORDINATE_BUS_REGISTER_OFFSET, *NextBus);

  return;
}

/**
  Walk root port and downstream devices to set various pcie settings.
  In this phase, the features support for all devices downstream of the root port are already checked with temp bus assigned.
  Some features that are root port topology wide are set in this phase.

  @param[in] RootBridgeCfgIo - The root port config io protocol instance
  @param[in] Bus       - The bus number of this device
  @param[in] Dev       - The device number of this device
  @param[in] Func      - The function number of this device
  @param[in] FeatureSettings  - The pcie feature settings array for all supported pcie features of this root port
  @param[in] MaxBusNumber    - Max bus number of the root port
**/
VOID
PciTreeTraverseFeaturePhase2 (
  NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  *RootBridgeCfgIo,
  UINT8                                             Bus,
  UINT8                                             Dev,
  UINT8                                             Func,
  PCIE_SETTINGS_PARAMS                              *FeatureSettings,
  UINT8                                             MaxBusNumber
  )
{
  EFI_STATUS                       Status;
  UINT8                            SecBus;
  UINT32                           Data32;
  UINT64                           CfgBase;
  UINT32                           PcieOff = 0;
  UINT8                            PcieDev;
  UINT8                            PcieFunc;
  PCI_REG_PCIE_DEVICE_CAPABILITY   DevCap;
  PCI_REG_PCIE_CAPABILITY          PcieCap;
  PCI_REG_PCIE_DEVICE_CAPABILITY2  DevCap2;
  PCI_REG_PCIE_DEVICE_CONTROL2     DevCtrl2;
  PCI_REG_PCIE_DEVICE_CONTROL      DevCtrl;
  PCI_REG_PCIE_LINK_CONTROL        LinkCtrl;

  CfgBase = RootBridgeCfgIo->EcamBase + PCI_ECAM_ADDRESS (Bus, Dev, Func, 0);
  // Read DIDVID
  Data32 =  MmioRead32 (CfgBase);
  // Device not present, return
  if ((Data32 == 0) || (Data32 == 0xFFFFFFFF)) {
    return;
  }

  // Get pcie offset
  Status = PcieLibLocatePciCapabilityViaConfig (CfgBase, EFI_PCI_CAPABILITY_ID_PCIEXP, (UINT8 *)&PcieOff, NULL);
  // Not a PCIe device, return
  if (EFI_ERROR (Status) || !PcieOff) {
    return;
  }

  DevCap.Uint32  = MmioRead32 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceCapability));
  PcieCap.Uint16 = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, Capability));
  DevCap2.Uint32 = MmioRead32 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceCapability2));
  DEBUG ((DEBUG_INFO, "%a: CfgBase=0x%016lx Bus:Dev:Func %02X:%02X:%02X\r\n", __FUNCTION__, CfgBase, Bus, Dev, Func));

  for (PCIE_FAETURE_SETTINGS FeatureType = PCIE_FEATURE_CMNCLK; FeatureType < PCIE_FEATURE_MAX; FeatureType++) {
    switch (FeatureSettings[FeatureType].FeatureType) {
      case PCIE_FEATURE_MPS:
        DevCtrl.Uint16              = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl));
        DevCtrl.Bits.MaxPayloadSize = FeatureSettings[FeatureType].Params.Mps.MaxPayload;
        // Write back
        DEBUG ((DEBUG_INFO, "%a: Set MaxPayload bit 7:5 device control %02X\r\n", __FUNCTION__, DevCtrl.Bits.MaxPayloadSize));
        MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl), DevCtrl.Uint16);
        break;
      case PCIE_FEATURE_MRRS:
        DevCtrl.Uint16                  = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl));
        DevCtrl.Bits.MaxReadRequestSize = FeatureSettings[FeatureType].Params.Mrrs.MaxReadReqSize;
        DEBUG ((DEBUG_INFO, "%a: Set MaxReadReqSize bit 14:12 devicecontrol %02X\r\n", __FUNCTION__, DevCtrl.Bits.MaxReadRequestSize));
        // Write back
        MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl), DevCtrl.Uint16);
        break;
      case PCIE_FEATURE_RO:
        DevCtrl.Uint16               = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl));
        DevCtrl.Bits.RelaxedOrdering = FeatureSettings[FeatureType].Params.Ro.RelaxOrder;
        // Write back
        DEBUG ((DEBUG_INFO, "%a: Set RelaxOrder bit 4 devicecontrol %02X\r\n", __FUNCTION__, DevCtrl.Bits.RelaxedOrdering));
        MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl), DevCtrl.Uint16);
        break;
      case PCIE_FEATURE_NoSNP:
        // Set NoSNP only for endpoint device
        if (((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_PCIE_ENDPOINT) || (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_LEGACY_PCIE_ENDPOINT)) && (FeatureSettings[FeatureType].Params.NoSnp.NoSnoop != 0xFF)) {
          // Set NoSNP bit 11
          DevCtrl.Uint16       = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl));
          DevCtrl.Bits.NoSnoop = FeatureSettings[FeatureType].Params.NoSnp.NoSnoop;
          DEBUG ((DEBUG_INFO, "%a: Set NoSnoop bit 11 device control %02X\r\n", __FUNCTION__, DevCtrl.Bits.NoSnoop));
          // Write back
          MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl), DevCtrl.Uint16);
        }

        break;
      case PCIE_FEATURE_ATOMICOP:
        DEBUG ((
          DEBUG_INFO,
          "%a: Phase2 ATOMICOP case - Bus:%02X Dev:%02X Func:%02X DevicePortType=%d\r\n",
          __FUNCTION__,
          Bus,
          Dev,
          Func,
          PcieCap.Bits.DevicePortType
          ));
        if ((PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_ROOT_PORT) ||
            (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_UPSTREAM_PORT) ||
            (PcieCap.Bits.DevicePortType == PCIE_DEVICE_PORT_TYPE_DOWNSTREAM_PORT))
        {
          // Set atomic op register bit 6 one bit if not enable egress blocking bit 7 set also
          DevCtrl2.Uint16 = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2));
          DEBUG ((
            DEBUG_INFO,
            "%a: Phase2 AtomicOpReqEnable=%d DevCtrl2Before=0x%04X\r\n",
            __FUNCTION__,
            FeatureSettings[FeatureType].Params.AtomicOp.AtomicOpReqEnable,
            DevCtrl2.Uint16
            ));
          if (!FeatureSettings[FeatureType].Params.AtomicOp.AtomicOpReqEnable) {
            DevCtrl2.Bits.AtomicOpRequester      = 0;
            DevCtrl2.Bits.AtomicOpEgressBlocking = 1;
            DEBUG ((DEBUG_INFO, "%a: Clear AtomicOpReqEnable bit 6 and egress block set bit 7 devicecontrol2\r\n", __FUNCTION__));
          } else {
            DEBUG ((DEBUG_INFO, "%a: Set AtomicOpReqEnable bit 6 devicecontrol2\r\n", __FUNCTION__));
            DevCtrl2.Bits.AtomicOpRequester      = 1;
            DevCtrl2.Bits.AtomicOpEgressBlocking = 0;
          }

          MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2), DevCtrl2.Uint16);
          DEBUG ((
            DEBUG_INFO,
            "%a: Phase2 DevCtrl2After=0x%04X (written to 0x%016lX)\r\n",
            __FUNCTION__,
            DevCtrl2.Uint16,
            CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2)
            ));
        } else {
          DEBUG ((DEBUG_INFO, "%a: Phase2 ATOMICOP case SKIP - Not RP/USP/DSP\r\n", __FUNCTION__));
        }

        break;
      case PCIE_FEATURE_EXTSYNC:
        // Extended sync at bit 7
        LinkCtrl.Uint16             = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl));
        LinkCtrl.Bits.ExtendedSynch = FeatureSettings[FeatureType].Params.ExtSync.ExtendedSync;
        DEBUG ((DEBUG_INFO, "%a: ExtendedSync bit 7 linkcontrol %02X\r\n", __FUNCTION__, LinkCtrl.Bits.ExtendedSynch));
        MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl), LinkCtrl.Uint16);
        break;
      case PCIE_FEATURE_EXTTAG:
        // Only overwrite when there is endpoint to avoid hot plug mis-match value programmed
        if (FeatureSettings[FeatureType].Params.ExtTag.HasEndpoint) {
          // Extended tag field enable at bit 8
          DevCtrl.Uint16                = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl));
          DevCtrl.Bits.ExtendedTagField = FeatureSettings[FeatureType].Params.ExtTag.ExtendedTagField;
          DEBUG ((DEBUG_INFO, "%a: ExtendedTagField bit 8 devicecontrol %02X\r\n", __FUNCTION__, DevCtrl.Bits.ExtendedTagField));
          MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl), DevCtrl.Uint16);
        }

        break;
      case PCIE_FEATURE_10BITTAG:
        // Only overwrite when there is endpoint to avoid hot plug mis-match value programmed
        if ((DevCap2.Bits.TenBitTagRequesterSupported) && (FeatureSettings[FeatureType].Params.TenBitTag.HasEndpoint)) {
          // 10 bit tag requester enable on bit 12
          DevCtrl2.Uint16                        = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2));
          DevCtrl2.Bits.TenBitTagRequesterEnable = FeatureSettings[FeatureType].Params.TenBitTag.TenBitTagSupport;
          DEBUG ((DEBUG_INFO, "%a: TenBitTagSupport bit 12 devicecontrol2 %02X\r\n", __FUNCTION__, DevCtrl2.Bits.TenBitTagRequesterEnable));
          MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, DeviceControl2), DevCtrl2.Uint16);
        }

        break;
      case PCIE_FEATURE_14BITTAG:
      {
        UINT32                           Device3Offset = 0;
        EFI_STATUS                       Status;
        PCI_REG_PCIE_DEVICE_CAPABILITY3  DevCap3;
        PCI_REG_PCIE_DEVICE_CONTROL3     DevCtrl3;

        // Find Device3 extended capability
        Status = PcieLibLocatePciExpressCapabilityViaConfig (CfgBase, PCI_EXPRESS_EXTENDED_CAPABILITY_DEVICE3_ID, &Device3Offset);
        if (!EFI_ERROR (Status)) {
          // Read Device3 Capability register
          DevCap3.Uint32 = MmioRead32 (CfgBase + Device3Offset + EFI_PCIE_CAPABILITY_DEVICE_CAPABILITIES_3_OFFSET);
          // Only overwrite when there is endpoint to avoid hot plug mis-match value programmed
          if ((DevCap3.Bits.FourteenBitTagRequester) && (FeatureSettings[FeatureType].Params.FourteenBitTag.HasEndpoint)) {
            // 14 bit tag requester enable on bit 2 of DeviceControl3
            DevCtrl3.Uint32                             = MmioRead32 (CfgBase + Device3Offset + EFI_PCIE_CAPABILITY_DEVICE_CONTROL_3_OFFSET);
            DevCtrl3.Bits.FourteenBitTagRequesterEnable = FeatureSettings[FeatureType].Params.FourteenBitTag.FourteenBitTagSupport;
            DEBUG ((DEBUG_INFO, "%a: FourteenBitTagRequesterEnable bit 2 devicecontrol3 %02X\r\n", __FUNCTION__, DevCtrl3.Bits.FourteenBitTagRequesterEnable));
            MmioWrite32 (CfgBase + Device3Offset + EFI_PCIE_CAPABILITY_DEVICE_CONTROL_3_OFFSET, DevCtrl3.Uint32);
          }
        } else {
          DEBUG ((DEBUG_INFO, "%a: Device3 capability not found, skipping 14-bit tag requester enable\r\n", __FUNCTION__));
        }

        break;
      }
      case PCIE_FEATURE_ARI:
        PciTreeTraverseAriFeaturePhase2 (CfgBase, PcieCap, PcieOff, DevCtrl2, &FeatureSettings[FeatureType].Params.Ari);
        break;
      case PCIE_FEATURE_ASPM:
        LinkCtrl.Uint16           = MmioRead16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl));
        LinkCtrl.Bits.AspmControl = FeatureSettings[FeatureType].Params.Aspm.Aspm;
        DEBUG ((DEBUG_INFO, "%a: PCIE_FEATURE_ASPM LinkCtrl AspmControl=0x%02X\r\n", __FUNCTION__, LinkCtrl.Bits.AspmControl));
        MmioWrite16 (CfgBase + PcieOff + OFFSET_OF (PCI_CAPABILITY_PCIEXP, LinkControl), LinkCtrl.Uint16);
        break;
      default:
        break;
    }
  }

  // Is this bridge device?
  if (!(MmioRead8 (CfgBase + PCI_HEADER_TYPE_OFFSET) & 0x7F)) {
    return;
  }

  SecBus = MmioRead8 (CfgBase+PCI_BRIDGE_SECONDARY_BUS_REGISTER_OFFSET);
  if (!((SecBus > Bus) && (SecBus < MaxBusNumber))) {
    return;
  }

  for (PcieDev = 0; PcieDev <= PCI_MAX_DEVICE; PcieDev++) {
    for (PcieFunc = 0; PcieFunc <= PCI_MAX_FUNC; PcieFunc++) {
      UINT64  CfgBaseLocal;
      CfgBaseLocal = RootBridgeCfgIo->EcamBase + PCI_ECAM_ADDRESS (SecBus, PcieDev, PcieFunc, 0);
      // Read DIDVID
      Data32 =  MmioRead32 (CfgBaseLocal);
      // Device not present, return
      if ((Data32 == 0) || (Data32 == 0xFFFFFFFF)) {
        if (PcieFunc != 0) {
          continue; // go to next function
        } else {
          break;    // if no function 0 then go to next device
        }
      }

      PciTreeTraverseFeaturePhase2 (RootBridgeCfgIo, SecBus, PcieDev, PcieFunc, FeatureSettings, MaxBusNumber);

      // Not multi function device, go to next dev
      if ((PcieFunc == 0) && !(MmioRead8 (CfgBaseLocal + PCI_HEADER_TYPE_OFFSET) & HEADER_TYPE_MULTI_FUNCTION)) {
        break;
      }
    }
  }

  return;
}

/**
  Walk root port and downstream devices to clear all temp bus assigned to a bridge

  @param[in] MmcfgBase - MMCFG base address of the root port
  @param[in] Bus       - The bus number of this device
  @param[in] Dev       - The device number of this device
  @param[in] Func      - The function number of this device
  @param[in] MaxBusNumber    - Max bus number of the root port
**/
VOID
PciTreeTraverseResetBus (
  UINT64  MmcfgBase,
  UINT8   Bus,
  UINT8   Dev,
  UINT8   Func,
  UINT8   MaxBusNumber
  )
{
  UINT8   SecBus;
  UINT32  Data32;
  UINT64  CfgBase;
  UINT8   PcieDev;
  UINT8   PcieFunc;

  CfgBase = MmcfgBase + PCI_ECAM_ADDRESS (Bus, Dev, Func, 0);
  // Read DIDVID
  Data32 =  MmioRead32 (CfgBase);
  // Device not present, return
  if ((Data32 == 0) || (Data32 == 0xFFFFFFFF)) {
    return;
  }

  // Is this bridge device?
  if (!(MmioRead8 (CfgBase + PCI_HEADER_TYPE_OFFSET) & 0x7F)) {
    return;
  }

  SecBus = MmioRead8 (CfgBase+PCI_BRIDGE_SECONDARY_BUS_REGISTER_OFFSET);
  if (!((SecBus > Bus) && (SecBus < MaxBusNumber))) {
    return;
  }

  for (PcieDev = 0; PcieDev <= PCI_MAX_DEVICE; PcieDev++) {
    for (PcieFunc = 0; PcieFunc <= PCI_MAX_FUNC; PcieFunc++) {
      UINT64  CfgBaseLocal;
      CfgBaseLocal = MmcfgBase + PCI_ECAM_ADDRESS (SecBus, PcieDev, PcieFunc, 0);
      // Read DIDVID
      Data32 =  MmioRead32 (CfgBaseLocal);
      // Device not present, return
      if ((Data32 == 0) || (Data32 == 0xFFFFFFFF)) {
        if (PcieFunc != 0) {
          continue; // go to next function
        } else {
          break;    // if no function 0 then go to next device
        }
      }

      PciTreeTraverseResetBus (MmcfgBase, SecBus, PcieDev, PcieFunc, MaxBusNumber);

      // Not multi function device, go to next dev
      if ((PcieFunc == 0) && !(MmioRead8 (CfgBaseLocal + PCI_HEADER_TYPE_OFFSET) & HEADER_TYPE_MULTI_FUNCTION)) {
        break;
      }
    }
  }

  MmioWrite8 (CfgBase + PCI_BRIDGE_PRIMARY_BUS_REGISTER_OFFSET, Bus);
  MmioWrite8 (CfgBase + PCI_BRIDGE_SECONDARY_BUS_REGISTER_OFFSET, Bus + 1);
  MmioWrite8 (CfgBase + PCI_BRIDGE_SUBORDINATE_BUS_REGISTER_OFFSET, MaxBusNumber);

  return;
}

/**
  Walk root port and downstream devices to dump all temp bus assigned to bridges

  @param[in] MmcfgBase - MMCFG base address of the root port
  @param[in] Bus       - The bus number of this device
  @param[in] Dev       - The device number of this device
  @param[in] Func      - The function number of this device
  @param[in] MaxBusNumber    - Max bus number of the root port
**/
VOID
PciTreeTraverseDumpBus (
  UINT64  MmcfgBase,
  UINT8   Bus,
  UINT8   Dev,
  UINT8   Func,
  UINT8   MaxBusNumber
  )
{
  UINT8   SecBus;
  UINT32  Data32;
  UINT64  CfgBase;
  UINT8   PcieDev;
  UINT8   PcieFunc;

  CfgBase = MmcfgBase + PCI_ECAM_ADDRESS (Bus, Dev, Func, 0);
  // Read DIDVID
  Data32 =  MmioRead32 (CfgBase);
  // Device not present, return
  if ((Data32 == 0) || (Data32 == 0xFFFFFFFF)) {
    return;
  }

  // Is this bridge device?
  if (!(MmioRead8 (CfgBase + PCI_HEADER_TYPE_OFFSET) & 0x7F)) {
    return;
  }

  SecBus = MmioRead8 (CfgBase+PCI_BRIDGE_SECONDARY_BUS_REGISTER_OFFSET);
  if (!((SecBus > Bus) && (SecBus < MaxBusNumber))) {
    return;
  }

  for (PcieDev = 0; PcieDev <= PCI_MAX_DEVICE; PcieDev++) {
    for (PcieFunc = 0; PcieFunc <= PCI_MAX_FUNC; PcieFunc++) {
      UINT64  CfgBaseLocal;
      CfgBaseLocal = MmcfgBase + PCI_ECAM_ADDRESS (SecBus, PcieDev, PcieFunc, 0);
      // Read DIDVID
      Data32 = MmioRead32 (CfgBaseLocal);
      // Device not present, return
      if ((Data32 == 0) || (Data32 == 0xFFFFFFFF)) {
        if (PcieFunc != 0) {
          continue; // go to next function
        } else {
          break;    // if no function 0 then go to next device
        }
      }

      PciTreeTraverseDumpBus (MmcfgBase, SecBus, PcieDev, PcieFunc, MaxBusNumber);

      // Not multi function device, go to next dev
      if ((PcieFunc == 0) && !(MmioRead8 (CfgBaseLocal + PCI_HEADER_TYPE_OFFSET) & HEADER_TYPE_MULTI_FUNCTION)) {
        break;
      }
    }
  }

  DEBUG ((DEBUG_INFO, "%a: Bus:Dev:Func %02X:%02X:%02X Dump Bus - ", __FUNCTION__, Bus, Dev, Func));
  DEBUG ((DEBUG_INFO, "pribus:secbus:subbus=0x%02X:0x%02X:0x%02X\n", MmioRead8 (CfgBase + PCI_BRIDGE_PRIMARY_BUS_REGISTER_OFFSET), MmioRead8 (CfgBase + PCI_BRIDGE_SECONDARY_BUS_REGISTER_OFFSET), MmioRead8 (CfgBase + PCI_BRIDGE_SUBORDINATE_BUS_REGISTER_OFFSET)));

  return;
}

/**
  This routine will config varioius pcie features such as mps, mrrs, cto, cmnclk

  @param[in]  RootBridgeHandle           PCIE Root bridge Instance handle
**/
EFI_STATUS
RootPortConfigPcieCapability (
  EFI_HANDLE  RootBridgeHandle
  )
{
  NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  *RootBridgeCfgIo = NULL;
  EFI_STATUS                                        Status           = EFI_SUCCESS;
  UINT8                                             NextBus          = 0;
  PCIE_SETTINGS_PARAMS                              FeatureSettings[PCIE_FEATURE_MAX];

  Status = gBS->HandleProtocol (RootBridgeHandle, &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid, (VOID **)&RootBridgeCfgIo);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Error getting RootBridgeCfgIo protocol: %r\n", __FUNCTION__, Status));
    return EFI_UNSUPPORTED;
  }

  PciTreeTraverseDumpBus (RootBridgeCfgIo->EcamBase, RootBridgeCfgIo->MinBusNumber, 0, 0, RootBridgeCfgIo->MaxBusNumber);
  PciTreeTraverseResetBus (RootBridgeCfgIo->EcamBase, RootBridgeCfgIo->MinBusNumber, 0, 0, RootBridgeCfgIo->MaxBusNumber);
  PciTreeTraverseDumpBus (RootBridgeCfgIo->EcamBase, RootBridgeCfgIo->MinBusNumber, 0, 0, RootBridgeCfgIo->MaxBusNumber);
  NextBus = RootBridgeCfgIo->MinBusNumber;
  PciInitFeatureSettings (FeatureSettings);
  PciTreeTraverseFeaturePhase1 (RootBridgeCfgIo, RootBridgeCfgIo->MinBusNumber, 0, 0, FeatureSettings, &NextBus, RootBridgeCfgIo->MaxBusNumber);
  PciTreeTraverseFeaturePhase2 (RootBridgeCfgIo, RootBridgeCfgIo->MinBusNumber, 0, 0, FeatureSettings, RootBridgeCfgIo->MaxBusNumber);
  PciTreeTraverseResetBus (RootBridgeCfgIo->EcamBase, RootBridgeCfgIo->MinBusNumber, 0, 0, RootBridgeCfgIo->MaxBusNumber);
  PciTreeTraverseDumpBus (RootBridgeCfgIo->EcamBase, RootBridgeCfgIo->MinBusNumber, 0, 0, RootBridgeCfgIo->MaxBusNumber);

  return (Status);
}
