/** @file
*
*  SPDX-FileCopyrightText: Copyright (c) 2020-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
*
*  SPDX-License-Identifier: BSD-2-Clause-Patent
*
**/

#ifndef __PLATFORM_RESOURCE_LIB_H__
#define __PLATFORM_RESOURCE_LIB_H__

#include <Uefi/UefiBaseType.h>
#include <Library/DramCarveoutLib.h>
#include <NVIDIABoardConfiguration.h>

/**
 * @ingroup TEGRA_UART_TYPE
 * @name Tegra UART TYPE
 * These are the UARTs available on the Tegra platform
 */
#define TEGRA_UART_TYPE_TCU   0x00
#define TEGRA_UART_TYPE_SBSA  0x01
#define TEGRA_UART_TYPE_UTC   0x02
#define TEGRA_UART_TYPE_NONE  0xFF

#define BIT(x)  (1 << (x))

#define MAX_EEPROM_DATA_SIZE                 256
#define TEGRABL_VARIABLE_IMAGE_INDEX         (25U)
#define TEGRABL_FTW_IMAGE_INDEX              (26U)
#define TEGRABL_RAS_ERROR_LOGS               (24U)
#define TEGRABL_EARLY_BOOT_VARS              (16U)
#define TEGRABL_CMET                         (17U)
#define TEGRABL_OEM                          (28U)
#define TEGRABL_ERST                         (29U)
#define TEGRAUEFI_CAPSULE                    64
#define DEVICE_CS_MASK                       (0xFF00)
#define DEVICE_CS_SHIFT                      (8)
#define MAX_SUPPORTED_CORES                  1024U
#define MAX_SUPPORTED_SOCKETS                4
#define MAX_SUPPORTED_PG_PER_SOCKET          25
#define MAX_SUPPORTED_PG                     (MAX_SUPPORTED_SOCKETS * MAX_SUPPORTED_PG_PER_SOCKET)
#define UID_NUM_DWORDS                       4
#define UEFI_VAR_PARTITION_NAME              "uefi_var"
#define UEFI_FTW_PARTITION_NAME              "uefi_ftw"
#define UEFI_RAS_ERROR_LOGS_PARTITION_NAME   "ras_logs"
#define UEFI_EARLY_BOOT_VARS_PARTITION_NAME  "early_uefi_var"
#define UEFI_CMET_PARTITION_NAME             "cmet"
#define UEFI_OEM_PARTITION_NAME              "oem"
#define UEFI_ERST_PARTITION_NAME             "erst"

typedef enum {
  TegrablBootInvalid,
  TegrablBootColdBoot,
  TegrablBootRcm,
  TegrablBootBootwrapperBoot,
  TegrablBootTypeMax,
} TEGRA_BOOT_TYPE;

typedef struct {
  NVDA_MEMORY_REGION    *DramRegions;
  UINTN                 DramRegionsCount;
  UINTN                 UefiDramRegionIndex;
  NVDA_MEMORY_REGION    *InputCarveoutRegions;
  NVDA_MEMORY_REGION    *CarveoutRegions;
  UINTN                 CarveoutRegionsCount;
  NVDA_MEMORY_REGION    *UsableCarveoutRegions;
  UINTN                 UsableCarveoutRegionsCount;
  //
  // Carveouts published to the OS as reclaimable system memory (allocated as
  // boot-services data during boot) instead of as reserved regions. Like the
  // usable carveouts they stay carved out of general DRAM, but the OS reclaims
  // them after ExitBootServices. Add entries here to expose more carveouts.
  //
  NVDA_MEMORY_REGION    *ReclaimableCarveoutRegions;
  UINTN                 ReclaimableCarveoutRegionsCount;
  //
  // Carveouts published to the OS as reserved regions that the CPU must not
  // access, because the memory controller rejects CPU accesses to them. They
  // are installed without cacheable attributes, so PrePi maps them as device
  // memory, which the CPU never accesses speculatively.
  //
  NVDA_MEMORY_REGION    *NoCpuAccessCarveoutRegions;
  UINTN                 NoCpuAccessCarveoutRegionsCount;
  UINTN                 DtbLoadAddress;
  NVDA_MEMORY_REGION    RamOopsRegion;
  NVDA_MEMORY_REGION    *BpmpIpcRegions;
  NVDA_MEMORY_REGION    XusbRegion;
  NVDA_MEMORY_REGION    FdtCarveoutRegion;
} TEGRA_RESOURCE_INFO;

typedef struct {
  EFI_PHYSICAL_ADDRESS    Base;
  UINTN                   Size;
} TEGRA_MMIO_INFO;

typedef struct {
  CHAR8     *Name;
  UINT32    Offset;
  UINT32    Value;
} TEGRA_FUSE_INFO;

typedef struct {
  UINT8     Socket;
  UINT64    SerialNumber;
  UINT16    TotalWidth;
  UINT16    DataWidth;
  UINT16    ManufacturerId;
  UINT8     FormFactor;
  UINT8     Rank;
  UINT64    Size;
  UINT32    SpeedKhz;
  UINT8     Attribute;
  UINT8     PartNumber[30];
} TEGRA_DRAM_DEVICE_INFO;

typedef struct {
  UINTN              FuseBaseAddr;
  TEGRA_FUSE_INFO    *FuseList;
  UINTN              FuseCount;
  CHAR8              CvmProductId[TEGRA_PRODUCT_ID_LEN + 1];
  CHAR8              CvbProductId[TEGRA_PRODUCT_ID_LEN + 1];
  CHAR8              SerialNumber[TEGRA_SERIAL_NUM_LEN];
  UINT8              MacAddr[6];
  UINT8              NumMacs;
} TEGRA_BOARD_INFO;

#pragma pack(1)
typedef struct  {
  UINT8     CvmEepromData[MAX_EEPROM_DATA_SIZE];
  UINT8     CvbEepromData[MAX_EEPROM_DATA_SIZE];
  UINT32    CvmEepromDataSize;
  UINT32    CvbEepromDataSize;
} TEGRABL_EEPROM_DATA;
#pragma pack()

typedef struct {
  CHAR8     *GicCompatString;
  CHAR8     *ItsCompatString;
  UINT32    Version;
} TEGRA_GIC_INFO;

typedef struct {
  UINTN    Base;
  UINTN    Size;
} TEGRA_BASE_AND_SIZE_INFO;

typedef struct {
  UINT32    BpmpPhandle;
  UINT32    PgId;
  UINT32    Votes;
} TEGRA_BPMP_PG_VOTES;

typedef struct {
  TEGRA_BPMP_PG_VOTES    BpmpPgVotes[MAX_SUPPORTED_PG];
  UINT32                 NumEntries;
} TEGRA_BPMP_PG_VOTES_TACKER;

typedef struct {
  CONST CHAR8    *IpName;
  CONST CHAR8    **CompatibilityList;
  CONST CHAR8    *IdProperty;
  UINT32         *DisableReg;
} TEGRA_FLOOR_SWEEPING_IP_ENTRY;

typedef struct {
  UINT32    MaxScfCacheCountPerSocket;
  UINT32    ScfDisableWords;
  UINT64    *ScfDisableSocketBase;
  UINT32    *ScfDisableOffset;
  UINT32    *ScfDisableMask;
  UINT32    *ScfDisableShift;
  UINT32    ScfSliceSize;
  UINT32    ScfSliceSets;
} TEGRA_FLOOR_SWEEPING_SCF_CACHE;

typedef struct {
  UINT64                            SocketAddressMask;
  UINT8                             AddressToSocketShift;
  CONST CHAR8                       *PcieEpCompatibility;
  UINT32                            *PcieDisableRegArray;
  CONST CHAR8                       *PcieParentNameFormat;
  UINT8                             PcieNumParentNodes;
  TEGRA_FLOOR_SWEEPING_SCF_CACHE    *ScfCacheInfo;
  TEGRA_FLOOR_SWEEPING_IP_ENTRY     *IpTable;
  BOOLEAN                           HasGlobalThermals;
} TEGRA_FLOOR_SWEEPING_INFO;

typedef struct {
  UINT32                        SocketMask;
  UINT32                        MaxPossibleSockets;
  UINT32                        ActiveBootChain;
  BOOLEAN                       BrBctUpdateFlag;
  TEGRA_RESOURCE_INFO           *ResourceInfo;
  TEGRA_MMIO_INFO               *MmioInfo;
  TEGRABL_EEPROM_DATA           *EepromData;
  TEGRA_BOARD_INFO              *BoardInfo;
  TEGRA_BASE_AND_SIZE_INFO      GrOutputInfo;
  TEGRA_BASE_AND_SIZE_INFO      FsiNsInfo;
  TEGRA_BASE_AND_SIZE_INFO      RamdiskOSInfo;
  TEGRA_BASE_AND_SIZE_INFO      RcmBlobInfo;
  TEGRA_BASE_AND_SIZE_INFO      PvaFwInfo;
  TEGRA_BASE_AND_SIZE_INFO      FrameBufferInfo;
  TEGRA_BASE_AND_SIZE_INFO      ProfilerInfo;
  TEGRA_BASE_AND_SIZE_INFO      CpublCoInfo;
  TEGRA_BASE_AND_SIZE_INFO      SpecialPurposeMemoryInfo;
  TEGRA_BASE_AND_SIZE_INFO      *VprInfo;
  TEGRA_BOOT_TYPE               BootType;
  BOOLEAN                       HypervisorMode;
  TEGRA_BASE_AND_SIZE_INFO      *EgmMemoryInfo;
  UINT64                        PhysicalDramSize;
  UINT8                         NumModules[MAX_SUPPORTED_SOCKETS];
  TEGRA_DRAM_DEVICE_INFO        *DramDeviceInfo;
  UINT8                         *C2cMode;
  UINT32                        UniqueId[MAX_SUPPORTED_SOCKETS][UID_NUM_DWORDS];
  TEGRA_BASE_AND_SIZE_INFO      *EgmRetiredPages;
  TEGRA_BPMP_PG_VOTES_TACKER    BpmpPgVotesTracker;
  UINT8                         PcieAddressBits;
  TEGRA_FLOOR_SWEEPING_INFO     *FloorSweepingInfo;
  UINT8                         CpuSlcSnoopOutstandingLocal;
  UINT8                         CpuSlcSnoopOutstandingRemote;
  BOOLEAN                       IsSMTAvailable;
} TEGRA_PLATFORM_RESOURCE_INFO;

/**
  Retrieve CPU BL Address

**/
UINTN
EFIAPI
GetCPUBLBaseAddress (
  VOID
  );

/**
  Set Tegra UART Base Address

  @param[in]    UART base address

**/
VOID
EFIAPI
SetTegraUARTBaseAddress (
  IN EFI_PHYSICAL_ADDRESS  UartBaseAddress
  );

/**
  Retrieve chip specific info for GIC

**/
BOOLEAN
EFIAPI
GetGicInfo (
  OUT TEGRA_GIC_INFO  *GicInfo
  );

/**
  Retrieve Dram Page Blacklist Info Address

**/
NVDA_MEMORY_REGION *
EFIAPI
GetDramPageBlacklistInfoAddress (
  VOID
  );

/**
  Retrieve DTB Address

**/
UINT64
EFIAPI
GetDTBBaseAddress (
  VOID
  );

/**
  Retrieve GR Blob Address

**/
UINT64
EFIAPI
GetGRBlobBaseAddress (
  VOID
  );

/**
  Validate Active Boot Chain

**/
VOID
EFIAPI
ValidateActiveBootChain (
  VOID
  );

/**
  InValidate Active Boot Chain

**/
EFI_STATUS
EFIAPI
InValidateActiveBootChain (
  VOID
  );

/**
  Check if boot chain is failed

  @param[in]  BootChain     Boot chain

  @retval TRUE              Boot chain is failed
  @retval FALSE             Boot chain is not failed

**/
BOOLEAN
EFIAPI
BootChainIsFailed (
  IN UINT32  BootChain
  );

/**
  Set inactive boot chain status

  @param[in]  SetGoodStatus     If TRUE, set good status, otherwise set failed status

  @retval EFI_SUCCESS           Operation successful
  @retval EFI_INVALID_PARAMETER Invalid boot chain

**/
EFI_STATUS
EFIAPI
SetInactiveBootChainStatus (
  IN BOOLEAN  SetGoodStatus
  );

/**
  Update boot chain scratch register to boot given boot chain on next reset

  @param[in]  BootChain             Boot chain

  @retval EFI_SUCCESS           Operation successful
  @retval others                Error occurred

**/
EFI_STATUS
EFIAPI
SetNextBootChain (
  IN  UINT32  BootChain
  );

/**
  Clear UpdateBrBct flag

  @retval none

**/
VOID
EFIAPI
ClearUpdateBrBctFlag (
  VOID
  );

/**
  Get Platform Resource Information
  Does not update the CPU info structures.

**/
EFI_STATUS
EFIAPI
GetPlatformResourceInformation (
  IN TEGRA_PLATFORM_RESOURCE_INFO  *PlatformResourceInfo
  );

EFI_STATUS
EFIAPI
GetCcplexInterworldCarveoutInfo (
  OUT EFI_PHYSICAL_ADDRESS  *Base,
  OUT UINT64                *Size
  );

/**
  Update info in Platform Resource Information

**/
EFI_STATUS
EFIAPI
UpdatePlatformResourceInformation (
  VOID
  );

/**
  Get Rootfs Status Register Value

**/
EFI_STATUS
EFIAPI
GetRootfsStatusReg (
  IN UINT32  *RegisterValue
  );

/**
  Set Rootfs Status Register

**/
EFI_STATUS
EFIAPI
SetRootfsStatusReg (
  IN UINT32  RegisterValue
  );

/**
  Get Platform Resource Information in StMM image

**/
EFI_STATUS
EFIAPI
GetPlatformResourceInformationStandaloneMm (
  IN TEGRA_PLATFORM_RESOURCE_INFO  *PlatformResourceInfo,
  IN PHYSICAL_ADDRESS              CpuBootloaderAddress
  );

/**
 * Get Partition Info in Dxe.
 *
 * @param[in] PartitionIndex        Index into the Partition info array, usually
 *                                  defined by the early BLs..
 * @param[out] DeviceInstance       Value that conveys the device/CS for the
 *                                  partition..
 * @param[out] PartitionStartByte   Start byte offset for the partition..
 * @param[out] PartitionSizeBytes   Size of the partition in bytes.
 *
 * @retval  EFI_SUCCESS             Success in looking up partition.
 * @retval  EFI_INVALID_PARAMETER   Invalid partition Index.
**/
EFI_STATUS
EFIAPI
GetPartitionInfo (
  IN  UINT32  PartitionIndex,
  OUT UINT16  *DeviceInstance,
  OUT UINT64  *PartitionStartByte,
  OUT UINT64  *PartitionSizeBytes
  );

/**
 * Get Partition Info in Standalone MM image.
 *
 * @param[in] CpuBlAddress          Address of the CPU BL params.
 * @param[in] PartitionIndex        Index into the Partition info array, usually
 *                                  defined by the early BLs..
 * @param[out] DeviceInstance       Value that conveys the device/CS for the
 *                                  partition..
 * @param[out] PartitionStartByte   Start byte offset for the partition..
 * @param[out] PartitionSizeBytes   Size of the partition in bytes.
 *
 * @retval  EFI_SUCCESS             Success in looking up partition.
 * @retval  EFI_INVALID_PARAMETER   Invalid partition Index.
**/
EFI_STATUS
EFIAPI
GetPartitionInfoStMm (
  IN  UINTN   CpuBlAddress,
  IN  UINT32  PartitionIndex,
  OUT UINT16  *DeviceInstance,
  OUT UINT64  *PartitionStartByte,
  OUT UINT64  *PartitionSizeBytes
  );

/**
 * Get the sockets Enabled Bit Mask.
 *
 * @param[in] CpuBlAddress          Address of the CPU BL params.
 *
 * @retval  Bitmask of enabled sockets (0x1 if CPUBL is 0).
**/
UINT32
EFIAPI
GetSocketMaskStMm (
  IN UINTN  CpuBlAddress
  );

/**
 * Check if socket is enabled in the CPU BL Params's socket mask.
 * This API is usually only called from StMM.
 *
 * @param[in] CpuBlAddress          Address of the CPU BL params.
 * @param[in] SocketNum             Socket to check..
 *
 * @retval  TRUE                    Socket is enabled.
 * @retval  FALSE                   Socket is not enabled.
**/
BOOLEAN
EFIAPI
IsSocketEnabledStMm (
  IN UINTN   CpuBlAddress,
  IN UINT32  SocketNum
  );

/**
 * Check if TPM is requested to be enabled.
 *
 * @retval  TRUE      TPM is enabled.
 * @retval  FALSE     TPM is disabled.
**/
BOOLEAN
EFIAPI
IsTpmToBeEnabled (
  VOID
  );

/**
  Set next boot into recovery

**/
VOID
EFIAPI
SetNextBootRecovery (
  IN  VOID
  );

/**
  Retrieve Active Boot Chain Information for StMm.

  @param[in]  ScratchBase           Base address of scratch register space.
  @param[out] BootChain             Active boot chain (0=A, 1=B).
 *
 * @retval  EFI_SUCCESS             Boot chain retrieved successfully.
 * @retval  others                  Error retrieving boot chain.
**/
EFI_STATUS
EFIAPI
GetActiveBootChainStMm (
  IN  UINTN   ScratchBase,
  OUT UINT32  *BootChain
  );

/**
 * Retrieves if the systems supports software core disable
 *
 * @param[in]  Socket           Socket Id
 * @param[out] TotalCoreCount   Total Core Count
 *
 * @retval  EFI_SUCCESS             System supports software core disable and returns the total core count
 * @retval  EFI_INVALID_PARAMETER   Invalid socket id.
 * @retval  EFI_INVALID_PARAMETER   TotalCoreCount is NULL
 * @retval  EFI_UNSUPPORTED         Unsupported feature
**/
EFI_STATUS
EFIAPI
SupportsSoftwareCoreDisable (
  IN UINT32   Socket,
  OUT UINT32  *TotalCoreCount
  );

/**
  Return PCIe interface number from ID

  @param[in]  PcieId                PCIe ID

  @retval  UINT32                  PCIe interface number

**/
UINT32
EFIAPI
PcieIdToInterface (
  IN UINT32  PcieId
  );

/**
  Return socket from PCIe ID

  @param[in]  PcieId                Pcie ID

  @retval  UINT32                   Socket of PCIe interface

**/
UINT32
EFIAPI
PcieIdToSocket (
  IN UINT32  PcieId
  );

/**
Return socket from DRAM Addr

@param[in]  DramAddr              DRAM Address

@retval  UINT32                   Socket indicated by DRAM Address

**/
UINT32
EFIAPI
DramAddrToSocket (
  IN EFI_PHYSICAL_ADDRESS  DramAddr
  );

#endif //__PLATFORM_RESOURCE_LIB_H__
