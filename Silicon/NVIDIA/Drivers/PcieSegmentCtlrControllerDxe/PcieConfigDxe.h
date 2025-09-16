/** @file

  PCIe SegmentCtlr Controller Driver private structures

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __PCIE_CONFIG_DXE_H__
#define __PCIE_CONFIG_DXE_H__

#define MAX_PCIE_EXT_OFFSET  0x1000

//
// Define PCIe features to be set under a RP hierarchy
// In order due to implied dependency
//
typedef enum _PCIE_FEATURE_SETTINGS {
  PCIE_FEATURE_CMNCLK   = 0,
  PCIE_FEATURE_ASPM     = 1,
  PCIE_FEATURE_CTO      = 2,
  PCIE_FEATURE_MPS      = 3,
  PCIE_FEATURE_EXTTAG   = 4,
  PCIE_FEATURE_ATOMICOP = 5,
  PCIE_FEATURE_ARI      = 6,
  PCIE_FEATURE_LTR      = 7,
  PCIE_FEATURE_MRRS     = 8,
  PCIE_FEATURE_RO       = 9,
  PCIE_FEATURE_NoSNP    = 10,
  PCIE_FEATURE_EXTSYNC  = 11,
  PCIE_FEATURE_PTM      = 12,
  PCIE_FEATURE_10BITTAG = 13,
  PCIE_FEATURE_14BITTAG = 14,
  PCIE_FEATURE_MAX
} PCIE_FAETURE_SETTINGS;

typedef struct _PCIE_PARAMS_MPS {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    MaxPayload;
} PCIE_PARAMS_MPS;

typedef struct _PCIE_PARAMS_MRRS {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    MaxReadReqSize;
} PCIE_PARAMS_MRRS;

typedef struct _PCIE_PARAMS_RO {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    RelaxOrder;
} PCIE_PARAMS_RO;

typedef struct _PCIE_PARAMS_NoSNP {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    NoSnoop;
} PCIE_PARAMS_NoSNP;

typedef struct _PCIE_PARAMS_LTR {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    Ltr;
} PCIE_PARAMS_LTR;

typedef struct _PCIE_PARAMS_ATOMICOP {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    AtomicOpReqEnable;
} PCIE_PARAMS_ATOMICOP;

typedef struct _PCIE_PARAMS_EXTSYNC {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    ExtendedSync;
} PCIE_PARAMS_EXTSYNC;

typedef struct _PCIE_PARAMS_EXTTAG {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    ExtendedTagField;
  UINT8                    HasEndpoint;
} PCIE_PARAMS_EXTTAG;

typedef struct _PCIE_PARAMS_10BITTAG {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    TenBitTagSupport;
  UINT8                    HasEndpoint;
} PCIE_PARAMS_10BITTAG;

typedef struct _PCIE_PARAMS_14BITTAG {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    FourteenBitTagSupport;
  UINT8                    HasEndpoint;
} PCIE_PARAMS_14BITTAG;

typedef struct _PCIE_PARAMS_CTO {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    CompletionTimeoutValue;
} PCIE_PARAMS_CTO;

typedef struct _PCIE_PARAMS_CMNCLK {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT32                   ParentBdfAddr; // ((Bus << 20) | (Dev << 15) | (Func << 12))
} PCIE_PARAMS_CMNCLK;

typedef struct _PCIE_PARAMS_ARI {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    AriForwarding;
} PCIE_PARAMS_ARI;

typedef struct _PCIE_PARAMS_ASPM {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    Aspm;
  UINT8                    L0sExitLatency;
  UINT8                    L1ExitLatency;
} PCIE_PARAMS_ASPM;

typedef struct _PCIE_PARAMS_PTM {
  PCIE_FAETURE_SETTINGS    FeatureType;
  UINT8                    Ptm;
  UINT8                    EffectiveGranularity;
} PCIE_PARAMS_PTM;

//
// Define PCIe feature settings parameter
//
typedef union _PCIE_SETTINGS_PARAMS {
  PCIE_FAETURE_SETTINGS    FeatureType;
  union {
    PCIE_PARAMS_MPS         Mps;
    PCIE_PARAMS_MRRS        Mrrs;
    PCIE_PARAMS_RO          Ro;
    PCIE_PARAMS_NoSNP       NoSnp;
    PCIE_PARAMS_LTR         Ltr;
    PCIE_PARAMS_ATOMICOP    AtomicOp;
    PCIE_PARAMS_EXTSYNC     ExtSync;
    PCIE_PARAMS_EXTTAG      ExtTag;
    PCIE_PARAMS_10BITTAG    TenBitTag;
    PCIE_PARAMS_14BITTAG    FourteenBitTag;
    PCIE_PARAMS_CTO         Cto;
    PCIE_PARAMS_CMNCLK      Cmnclk;
    PCIE_PARAMS_ARI         Ari;
    PCIE_PARAMS_ASPM        Aspm;
    PCIE_PARAMS_PTM         Ptm;
  } Params;
} PCIE_SETTINGS_PARAMS;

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
  );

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
  );

/**
  Get phase of CTO feature settings

  @param[in] MmcfgBase - MMCFG base address of the root port
  @param[in] CtoFeatureSettings   - CTO feature settings struct
**/
VOID
PciTreeTraverseCtoFeaturePhase1 (
  UINT64                           MmcfgBase,
  PCI_REG_PCIE_DEVICE_CAPABILITY2  DevCap2,
  PCI_REG_PCIE_DEVICE_CONTROL2     DevCtrl2,
  UINT32                           PcieOff,
  PCIE_PARAMS_CTO                  *CtoFeatureSettings
  );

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
  );

/**
  Get phase of PTM feature settings

  @param[in] MmcfgBase - MMCFG base address of the root port
  @param[in] PtmFeatureSettings   - Ptm feature settings struct
**/
VOID
PciTreeTraversePtmFeaturePhase1 (
  UINT64                   MmcfgBase,
  PCI_REG_PCIE_CAPABILITY  PcieCap,
  PCIE_PARAMS_PTM          *PtmFeatureSettings
  );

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
  );

#endif
