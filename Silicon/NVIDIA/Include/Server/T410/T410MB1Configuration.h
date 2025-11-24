/** @file
*
*  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#ifndef T410_MB1_CONFIGURATION_H__
#define T410_MB1_CONFIGURATION_H__

#include <T410/T410Definitions.h>
#include <Library/TegraPlatformInfoLib.h>

/**
 * @brief MB1 Early Boot Variables Version
 */
#define T410_MB1_EARLY_BOOT_VAR_VERSION  0x1U

/**
 * @brief The maximum size of PSC-BCT Hash.
 */
#define T410_PSCBCT_HASH_MAX_SIZE  48U

/**
 * @brief The maximum size of MB1-BCT Hash.
 */
#define T410_MB1BCT_HASH_MAX_SIZE  48U

/**
 * @brief The maximum size of early boot vars data header.
 */
#define T410_EARLY_BOOT_VARS_DATA_HEADER_MAX_SIZE  8U

/**
 * @brief The maximum size of early boot vars.
 */
#define T410_EARLY_BOOT_VARS_MAX_SIZE  (8U * 1024U)

/**
 * @brief The maximum size of PSC early boot vars.
 */
#define T410_PSC_FMC_EARLY_BOOT_VARS_MAX_SIZE  1024U

/**
 * @brief The maximum size of MB1 early boot vars.
 */
#define T410_MB1_EARLY_BOOT_VARS_MAX_SIZE  (T410_EARLY_BOOT_VARS_MAX_SIZE -              \
                                                             T410_PSC_FMC_EARLY_BOOT_VARS_MAX_SIZE - \
                                                             T410_EARLY_BOOT_VARS_DATA_HEADER_MAX_SIZE - \
                                                             24U)

/**
 * @brief CCPLEX - Perf version to boot with default settings
 */
#define PERF_SETTINGS_VER_NONE  0U

/**
 * @brief CCPLEX - Perf version to apply c1-ncm configuraiton along with default settings
 */
#define PERF_SETTINGS_VER_1  0x1U

#pragma pack(1)

/**
 * @brief Early vars data header.
 */
typedef struct {
  /** Flags for active page*/
  UINT8     Flags;
  /** Reserved */
  UINT8     Reserved[2];
  /** Checksum for entire early boot vars starting from size */
  UINT8     Checksum;
  /** Size of early boot vars */
  UINT32    Size;
} T410_EARLY_BOOT_VARS_DATA_HEADER;

/**
 * @brief PSC EBV
 */
typedef struct {
  union {
    /** Byte representation of PSC EBV */
    UINT8    ByteArray[T410_PSC_FMC_EARLY_BOOT_VARS_MAX_SIZE];
    struct {
      /** PSC_FMC_EARLY_BOOT_VAR_VERSION */
      UINT32    Version;
      /** SHA384 of PSC-BCT */
      UINT8     PscBctHash[T410_PSCBCT_HASH_MAX_SIZE];
      /** Padding to ensure 8-byte alignment of PscFeatureFields (required with #pragma pack(1)) */
      UINT8     PscFeatureFieldsPadding[4];
      UEFI_DECLARE_ALIGNED (
        union {
        UINT64    FeatureFields;
        struct {
          /** UART verbosity */
          UINT64    DefaultUartVerbosity: 3;
          /* Disable CCA (skip GPT table setup, disable GPC checks for CPUs/SMMUs) */
          UINT64    DisableCca: 1;
          /* Disable load of RMM (refer Bug 5278937) */
          UINT64    DisableRmmLoad: 1;
          /* Disable encryption for non-GSC DRAM memory assigned to non-secure PAS */
          UINT64    DisableNonsecureDramEncryption: 1;
          /* Disable encryption for non-GSC DRAM memory assigned to secure PAS */
          UINT64    DisableSecureDramEncryption: 1;
          /* Enables CSWP */
          UINT64    EnableCswp: 1;
          /** Unused psc_bct feature fields */
          UINT64    UnusedFeatureFields: 56;
        };
      } PscFeatureFields,
        8
        );
      /** Baud rate of UART0 (8-bit) */
      UINT8    UartBaudRate;
      /** UTC init configuration input (8-bit) */
      UINT8    DefaultUtcRxClient;
    };
  };
} T410_PSC_FMC_EBV;

//
// Build-time check: Verify that PscFeatureFields union is 8-byte aligned
//
STATIC_ASSERT (
  (OFFSET_OF (T410_PSC_FMC_EBV, PscFeatureFields) % 8) == 0,
  "PscFeatureFields union must be 8-byte aligned"
  );

/**
 * @brief PCIE RP Early Boot Variables structure
 */
typedef struct {
  /* Enable/disable different features */
  union {
    UINT64    RpEbvConfig0;
    struct {
      /* disable further Bifurcation */
      UINT64    DisableBifurcation                 : 1;
      /* max allowed link width*/
      UINT64    MaxBifurcationLaneWidth            : 5;
      /* max advertised link width*/
      UINT64    MaxAdvertisedLaneWidth             : 5;
      /* Disable GRS GPU VCXL APN */
      UINT64    DisableGrsGpuVcxl                  : 1;
      /* ASPM L1 support */
      UINT64    AdvertiseAspmL1                    : 1;
      /* ASPM L1.1 support */
      UINT64    AdvertiseAspmL11                   : 1;
      /* ASPM L1.2 support */
      UINT64    AdvertiseAspmL12                   : 1;
      /* L0p support */
      UINT64    AdvertiseL0p                       : 1;
      /* Availability of CLKREQ signal from RP to EP */
      UINT64    SupportsClkreq                     : 1;
      /* Disable DLFE */
      UINT64    DisableDlfe                        : 1;
      /* Enable ECRC */
      UINT64    EnableEcrc                         : 1;
      /* Disable DPC at RP */
      UINT64    DisableDpcAtRp                     : 1;
      /* Disable LTSSM link auto training */
      UINT64    DisableLtssmAutoTrain              : 1;
      /* Mask Unsupported Request (UR) */
      UINT64    MaskUnsupportedRequest             : 1;
      /* Mask Completer Abort (CA) */
      UINT64    MaskCompleterAbort                 : 1;
      /* Support for PRSNT# connection */
      UINT64    SupportsPrsnt                      : 1;
      /* Access Control Services */
      UINT64    AdvertiseAcs                       : 1;
      /* Enable OS native AER handling */
      UINT64    EnableOsNativeAer                  : 1;
      /* Disable PME transition during warm reset */
      UINT64    DisableL23AtWarmReset              : 1;
      /* Downstream Port Containment */
      UINT64    AdvertiseDpc                       : 1;
      /* HotPlug Capable */
      UINT64    AdvertiseHpCapable                 : 1;
      /* HotPlug Surprise */
      UINT64    AdvertiseHpSurprise                : 1;
      /* ARI Fowarding */
      UINT64    AdvertiseAriForward                : 1;
      /* Latency Tolerance Reporting */
      UINT64    AdvertiseLtr                       : 1;
      /* Equalization Bypass to Maximum Speed */
      UINT64    EnableEqualizationBypassToMaxSpeed : 1;
      /* End-to-End CRC */
      UINT64    AdvertiseEcrc                      : 1;
      /* Precoding */
      UINT64    EnableGen5Precoding                : 1;
      /* Precoding */
      UINT64    EnableGen6Precoding                : 1;
      /* Clock Gating */
      UINT64    EnableClockGating                  : 1;
      /* Skip Phase-2&3 equalization for Gen-3,4,5 speeds */
      UINT64    SkipPhase23Equalization            : 4;
      /* Disable L23_Ready Timeout */
      UINT64    DisableL23ReadyTimeout             : 1;
      /* Completion Timeout (updated in DevCap2 register) */
      UINT64    CompletionTimeout                  : 4;
      /* Maximum speed advertised by the root port */
      UINT64    MaxAdvertisedSpeed                 : 3;
      /* Max Payload size */
      UINT64    Mps                                : 3;
      /* Reserved */
      UINT64    RpEbvConfig0Reserved               : 12;
    };
  };

  union {
    UINT64    RpEbvConfig1;
    struct {
      /* Slot Power */
      UINT64    SlotPowerValue       : 8;
      /* Slot Power Scale */
      UINT64    SlotPowerScale       : 2;
      /* Physical slot type */
      UINT64    SlotType             : 8;
      /* L23 Ready Timeout Value */
      UINT64    L23ReadyTimeoutVal   : 32;
      /* Physical Slot Number */
      UINT64    SlotNum              : 13;
      /* Reserved */
      UINT64    RpEbvConfig1Reserved : 1;
    };
  };

  /* 64-bit aperture size in log2*/
  UINT8    ApertureSize64bitLog2;

  /* 32-bit aperture size in log2 */
  UINT8    ApertureSize32bitLog2;

  /* reserved to align the structure for 64-bit boundary */
  UINT8    AlignReserved[14];
} T410_MB1BCT_PCIE_RP_EARLY_BOOT_VARS;

/**
 * @brief PCIE Config Data structure
 */
typedef struct {
  UEFI_DECLARE_ALIGNED (
    T410_MB1BCT_PCIE_RP_EARLY_BOOT_VARS RpEarlyBootVars[T410_MAX_RP_PER_SEGMENT_CTLR],
    8
    );

  /* CXL 64-bit aperture size */
  UINT64    CxlApertureSize;

  /* Enable/disable different features */
  union {
    UINT32    EbvConfig0;
    struct {
      /* Segment number */
      UINT32    Segment              : 8;
      /* PCIe Connectivity Mode */
      UINT32    PcieConnectivityMode : 4;
      /* Reserved */
      UINT32    EbvConfig0Reserved   : 20;
    };
  };

  /* reserved to align the structure for 64-bit boundary and ensure array elements are 8-byte aligned */
  UINT8    AlignReserved[20];
} T410_MB1BCT_PCIE_EARLY_BOOT_VARS;

//
// Build-time checks: Verify that aligned fields are properly aligned
//
STATIC_ASSERT (
  (OFFSET_OF (T410_MB1BCT_PCIE_EARLY_BOOT_VARS, RpEarlyBootVars) % 8) == 0,
  "RpEarlyBootVars array must be 8-byte aligned"
  );

/**
 * @brief MB1 EBV
 */
typedef struct {
  union {
    /** Byte representaton of MB1 EBV */
    UINT8    ByteArray[T410_MB1_EARLY_BOOT_VARS_MAX_SIZE];
    struct {
      /** MB1_EARLY_BOOT_VAR_VERSION */
      UINT32    Version;
      /** SHA384 of MB1-BCT */
      UINT8     Mb1BctHash[T410_MB1BCT_HASH_MAX_SIZE];
      /** Padding to ensure 8-byte alignment of PcieConfig (required with #pragma pack(1)) */
      UINT8     PcieConfigPadding[4];
      /** MB1-BCT specific fields */
      /** PCIE Config Data */
      UEFI_DECLARE_ALIGNED (
        T410_MB1BCT_PCIE_EARLY_BOOT_VARS PcieConfig[T410_MAX_SOCKETS][T410_MAX_SEGMENT_CTLR_PER_SOCKET],
        8
        );
      UEFI_DECLARE_ALIGNED (
        union {
        UINT64    NvLinkC2cFeatureFields;
        struct {
          /** NvLink-C2C Loopback mode */
          UINT64    NvLinkC2cLoopbackMode: 3;
          /** Unused NvLink-C2C feature fields */
          UINT64    NvLinkC2cUnusedFeatureFields: 61;
        };
      } NvLinkC2cFeatureFields,
        8
        );
      UEFI_DECLARE_ALIGNED (
        union {
        UINT64    MpamFeatureFields;
        struct {
          /* Memory System Component mapping */
          /* 0: NONE, 1: CXL, 2: R_CMEM, 3: R_GMEM, 4: GMEM0, 5: GMEM1, 6: GMEM2, 7: GMEM3 */
          UINT64    MpamMscMapping: 3;
          /* Number of Realm MPAM PartIDs 1-47 */
          UINT64    MpamNumRealmPartids: 6;
          /* Number of Realm BW Monitors 1-9 */
          UINT64    MpamNumRealmBwMonitors: 4;
          /* Work conservation level for local DRAM 0-7 */
          UINT64    MpamLocalDramWorkConservationSetting: 3;
          /* Work conservation level for MSC1–4 0-7 */
          UINT64    MpamOtherWorkConservationSetting: 3;
          /* Behavior when exceeding max with HARDLIM=1 0: Retry, 1: Throttle only */
          UINT64    MpamHardLim1Behavior: 1;
          /* MPAM ID used for SLC eviction 0: Request ID, 1: Stored ID, 2: Conditional */
          UINT64    MpamSlcEvictionMpamId: 2;
          /* Count dataless requests as 32B BW 0: Yes, 1: No */
          UINT64    MpamCountDatalessReqAs32b: 1;
          /* Balance between BW and latency for DRAM 0: High BW/Latency, 1: Med BW/Latency */
          UINT64    MpamLocalDramLoadedBwVsLatency: 1;
          /* Reserved Non-Secure PartIDs 0-46 */
          UINT64    MpamNumRsvdNsPartids: 6;
          /* MPAM ID for non-CPU requesters 0: SMMU lookup, 1: Max NS PartID, 2: SOC_HUB & GPU_GRS */
          UINT64    MpamNonCpuMpamIds: 2;
          /* Throttling strength when HARDLIM=1 0: Normal, 1: Stronger */
          UINT64    MpamHardlimStrength: 1;
          /* NRDY reset time (in update intervals) 4-4095 */
          UINT64    MpamMsmonMbwuNrdyTime: 12;

          /* Unused mpam feature fields */
          UINT64    MpamFeatureFieldsReserved: 19;
        };
      } MpamFeatureFields,
        8
        );
      UEFI_DECLARE_ALIGNED (
        union {
        UINT64    GenericFeatureFields;
        struct {
          /** Disables Simultaneous Multithreading (SMT) for cores */
          UINT64    DisableSmt: 1;
          /** Enforce strict thread isolation (applicable when SMT enabled) */
          UINT64    EnableThreadStrictPartitioning: 1;
          /** Enables the MODS Secure Partitioning */
          UINT64    EnableModsSp: 1;
          /** Unused generic feature fields */
          UINT64    GenericUnusedFeatureFields: 61;
        };
      } GenericFeatureFields,
        8
        );
      UEFI_DECLARE_ALIGNED (
        union {
        UINT64    AtfFeatureFields;
        struct {
          /* Disables access to generic cryptographic instructions */
          UINT64    GenericCryptoInstrnDisable: 1;
          /* Disables hardware cryptographic instructions (like AES, SHA) for the Sec Monitor(EL3) */
          UINT64    SmCryptoInstrnDisable: 1;
          /* Enables the NVIDIA Reserved Feature 1 */
          UINT64    NvidiaReservedFeature1: 1;
          /* Enforces a memory model where writes appear in the same order to all cores */
          UINT64    TotalStoreOrdering: 2;
          /* SMT threads get full bandwidth; maximizes parallel throughput */
          UINT64    VxSmtFullBwModeEnable: 1;
          /* A 4-bit field in NVCPUACTLR_EL1 that controls when full-bandwidth SMT is enabled */
          UINT64    VxSmtFullBwModeThreshold: 4;
          /** Unused ATF feature fields */
          UINT64    AtfUnusedFeatureFields: 54;
        };
      } AtfFeatureFields,
        8
        );
      UEFI_DECLARE_ALIGNED (
        union {
        UINT64    DebugFeatureFields;
        struct {
          /** Disable use of UART1 and enable use of UTC by CCPLEX */
          UINT64    EnableCcplexUtc: 1;
          /** Unused debug feature fields */
          UINT64    DebugUnusedFeatureFields: 63;
        };
      } DebugFeatureFields,
        8
        );
      /** NVBCT specific fields */
      /** MEM-BCT specific fields */
      /** Specifies the value for GPU C2C ATS Timeout seconds (1-5)*/
      UINT32    GpuC2CAtsTimeoutSeconds;
      /** Specifies the value for GPU C2C RW Timeout in tenths of a second (1-5 for 0.1s-0.5s) */
      UINT32    GpuC2CRWTimeoutTenths;
      /** Specifies the value for GPU C2C Poison Disable */
      UINT32    GpuC2CPoisonDisable;
      /** Padding bytes to align the structure to 8 bytes */
      UINT8     MemBctPadding[4];
    };
  };
} T410_MB1_EBV;

//
// Build-time checks: Verify that aligned fields in T410_MB1_EBV are properly aligned
//
STATIC_ASSERT (
  (OFFSET_OF (T410_MB1_EBV, PcieConfig) % 8) == 0,
  "PcieConfig array must be 8-byte aligned"
  );
STATIC_ASSERT (
  (OFFSET_OF (T410_MB1_EBV, NvLinkC2cFeatureFields) % 8) == 0,
  "NvLinkC2cFeatureFields union must be 8-byte aligned"
  );
STATIC_ASSERT (
  (OFFSET_OF (T410_MB1_EBV, MpamFeatureFields) % 8) == 0,
  "MpamFeatureFields union must be 8-byte aligned"
  );
STATIC_ASSERT (
  (OFFSET_OF (T410_MB1_EBV, GenericFeatureFields) % 8) == 0,
  "GenericFeatureFields union must be 8-byte aligned"
  );
STATIC_ASSERT (
  (OFFSET_OF (T410_MB1_EBV, AtfFeatureFields) % 8) == 0,
  "AtfFeatureFields union must be 8-byte aligned"
  );
STATIC_ASSERT (
  (OFFSET_OF (T410_MB1_EBV, DebugFeatureFields) % 8) == 0,
  "DebugFeatureFields union must be 8-byte aligned"
  );

/**
 * @brief Early vars structure
 */
typedef struct {
  /** Data Header */
  T410_EARLY_BOOT_VARS_DATA_HEADER    DataHeader;
  /** EARLY_BOOT_VAR_VERSION */
  UINT32                              Version;
  /** Byte offset where psc_fmc_ebv starts */
  UINT32                              PscEbvOffset;
  /** Byte offset where mb1_ebv starts */
  UINT32                              Mb1EbvOffset;
  /** Reserved */
  UINT32                              Reserved[3];
  /** PSC FMC EBV */
  T410_PSC_FMC_EBV                    PscFmcEbv;
  /** MB1 EBV */
  T410_MB1_EBV                        Mb1Ebv;
} T410_EARLY_BOOT_VARIABLES;

#pragma pack()

#endif // T410_MB1_CONFIGURATION_H__
