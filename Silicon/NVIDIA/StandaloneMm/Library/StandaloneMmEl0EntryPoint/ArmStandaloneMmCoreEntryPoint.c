/** @file
  Entry point to the Standalone MM Foundation when initialized during the SEC
  phase on ARM platforms

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  Copyright (c) 2017 - 2024, Arm Ltd. All rights reserved.<BR>

  SPDX-License-Identifier: BSD-2-Clause-Patent

  @par Glossary:
    - SpmMM - An implementation where the Secure Partition Manager resides at EL3
              with management services running from an isolated Secure Partitions
              at S-EL0, and the communication protocol is the Management Mode(MM)
              interface.
    - FF-A - Firmware Framework for Arm A-profile

  @par Reference(s):
    - Secure Partition Manager
        [https://trustedfirmware-a.readthedocs.io/en/latest/components/secure-partition-manager-mm.html]
    - Arm Firmware Framework for Arm A-Profile
        [https://developer.arm.com/documentation/den0077/latest]

**/

#include "Base.h"
#include <PiMm.h>

#include <PiPei.h>
#include <Guid/MmramMemoryReserve.h>

#include <Library/ArmLib.h>
#include <Library/ArmStandaloneMmCoreEntryPoint.h>
#include <Library/ArmSvcLib.h>
#include <Library/ArmFfaLib.h>
#include <Library/ArmTransferListLib.h>
#include <Library/DebugLib.h>
#include <Library/HobLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/SerialPortLib.h>
#include <Library/StandaloneMmMmuLib.h>
#include <Library/SafeIntLib.h>
#include <Library/PcdLib.h>

#include <IndustryStandard/ArmStdSmc.h>
#include <IndustryStandard/ArmMmSvc.h>
#include <IndustryStandard/ArmFfaSvc.h>
#include <IndustryStandard/ArmFfaBootInfo.h>

#include <Guid/Tpm2ServiceFfa.h>

#include <Protocol/PiMmCpuDriverEp.h>
#include <Protocol/MmCommunication.h>
#include <Protocol/MmCommunication2.h>
#include <Protocol/MmCommunication3.h>
#include <Protocol/StmmSecureInterrupt.h>

#include "FdtBoot.h"
#include <Protocol/LfaSaveRestore.h>

extern EFI_MM_SYSTEM_TABLE  gMmCoreMmst;

extern VOID  *gHobList;

STATIC MISC_MM_COMMUNICATE_BUFFER  *mMiscMmCommunicateBuffer = NULL;
STATIC EFI_MMRAM_DESCRIPTOR        *mNsCommBuffer            = NULL;
STATIC EFI_MMRAM_DESCRIPTOR        *mSCommBuffer             = NULL;
STATIC COMM_PROTOCOL               mCommProtocol             = CommProtocolFfa;
STATIC UINTN                       mLfaStoreBase             = 0;
STATIC UINTN                       mLfaStoreSize             = 0;

#define MAX_LFA_HANDLERS  8

// FF-A Boot Reason (FF-A SP Lifecycle)
#define FFA_BOOT_REASON_NONE      0x00
#define FFA_BOOT_REASON_LIVE_ACT  0x01

// FF-A Stop Reason
#define FFA_STOP_REASON_NONE      0x00
#define FFA_STOP_REASON_LIVE_ACT  0x01

// FF-A SP Lifecycle framework message helpers
#define FFA_FWK_FLAG(s)  ((1u << 31) | (0xFF & (s)))
#define FFA_SPLC_STOP  0x0A
#define FFA_SPLC_RESP  0x0B

/**
  Get communication ABI protocol.

  @param  [out]   CommProtocol       Communication protocol.

  @retval         EFI_SUCCESS
  @retval         EFI_UNSUPPORTED    Not supported

**/
STATIC
EFI_STATUS
EFIAPI
GetCommProtocol (
  OUT COMM_PROTOCOL  *CommProtocol
  )
{
  EFI_STATUS    Status;
  UINT16        RequestMajorVersion;
  UINT16        RequestMinorVersion;
  UINT16        CurrentMajorVersion;
  UINT16        CurrentMinorVersion;
  ARM_SVC_ARGS  SvcArgs;

  RequestMajorVersion = ARM_FFA_MAJOR_VERSION;
  RequestMinorVersion = ARM_FFA_MINOR_VERSION;

  Status = ArmFfaLibGetVersion (
             RequestMajorVersion,
             RequestMinorVersion,
             &CurrentMajorVersion,
             &CurrentMinorVersion
             );
  if (!EFI_ERROR (Status)) {
    *CommProtocol = CommProtocolFfa;
  } else {
    ZeroMem (&SvcArgs, sizeof (ARM_SVC_ARGS));
    SvcArgs.Arg0 = ARM_FID_SPM_MM_VERSION_AARCH32;

    ArmCallSvc (&SvcArgs);

    if (SvcArgs.Arg0 == ARM_SPM_MM_RET_NOT_SUPPORTED) {
      *CommProtocol = CommProtocolUnknown;
      return EFI_UNSUPPORTED;
    }

    *CommProtocol       = CommProtocolSpmMm;
    RequestMajorVersion = ARM_SPM_MM_SUPPORT_MAJOR_VERSION;
    RequestMinorVersion = ARM_SPM_MM_SUPPORT_MINOR_VERSION;
    CurrentMajorVersion =
      ((SvcArgs.Arg0 >> ARM_SPM_MM_MAJOR_VERSION_SHIFT) & ARM_SPM_MM_VERSION_MASK);
    CurrentMinorVersion =
      ((SvcArgs.Arg0 >> ARM_SPM_MM_MINOR_VERSION_SHIFT) & ARM_SPM_MM_VERSION_MASK);
  }

  // Different major revision values indicate possibly incompatible functions.
  // For two revisions, A and B, for which the major revision values are
  // identical, if the minor revision value of revision B is greater than
  // the minor revision value of revision A, then every function in
  // revision A must work in a compatible way with revision B.
  // However, it is possible for revision B to have a higher
  // function count than revision A
  if ((RequestMajorVersion != CurrentMajorVersion) ||
      (RequestMinorVersion > CurrentMinorVersion))
  {
    DEBUG ((
      DEBUG_INFO,
      "Incompatible %s Versions.\n" \
      "Request Version: Major=0x%x, Minor>=0x%x.\n" \
      "Current Version: Major=0x%x, Minor=0x%x.\n",
      (*CommProtocol == CommProtocolFfa) ? L"FF-A" : L"SPM_MM",
      RequestMajorVersion,
      RequestMinorVersion,
      CurrentMajorVersion,
      CurrentMinorVersion
      ));

    return EFI_UNSUPPORTED;
  }

  DEBUG ((
    DEBUG_INFO,
    "%s Version: Major=0x%x, Minor=0x%x\n",
    (*CommProtocol == CommProtocolFfa) ? L"FF-A" : L"SPM_MM",
    CurrentMajorVersion,
    CurrentMinorVersion
    ));

  return EFI_SUCCESS;
}

/**
  Validate Boot information when using SpmMm.
  It should use Transfer list according to firmware handoff specification.

  @param  [in]  Arg0                 Should be 0x00 because we don't use device tree
  @param  [in]  Fields               Signature and register convention version
  @param  [in]  Arg2                 Should be 0x00 because we don't use device tree
  @param  [in]  TransferListAddress  Address of transfer list

  @retval EFI_SUCCESS             Valid boot information
  @retval EFI_INVALID_PARAMETER   Invalid boot information

**/
STATIC
EFI_STATUS
EFIAPI
ValidateSpmMmBootInfo (
  IN UINTN   Arg0,
  IN UINT64  Fields,
  IN UINTN   Arg2,
  IN UINTN   TransferListAddress
  )
{
  UINT64  RegVersion;

  /*
   * The signature value in x1's [23:0] bits is the same regardless of
   * architecture when using Transfer list.
   * That's why it need to check signature value in x1 again with [31:0] bits
   * to discern 32 or 64 bits architecture after checking x1 value in [23:0].
   * Please see:
   *     https://github.com/FirmwareHandoff/firmware_handoff/blob/main/source/register_conventions.rst
   */
  if ((Fields & TRANSFER_LIST_SIGNATURE_MASK_64) == TRANSFER_LIST_SIGNATURE_64) {
    RegVersion = (Fields >> REGISTER_CONVENTION_VERSION_SHIFT_64) &
                 REGISTER_CONVENTION_VERSION_MASK;
    if ((RegVersion != 1) || (Arg2 != 0x00) || (TransferListAddress == 0x00)) {
      return EFI_INVALID_PARAMETER;
    }
  } else {
    // ARM32 is not supported
    return EFI_INVALID_PARAMETER;
  }

  return EFI_SUCCESS;
}

/**
  Validate Boot information when using FF-A.

  @param  [in]  FfaBootInfoHeaderAddr       Address of FF-A boot information

  @retval EFI_SUCCESS             Valid boot information
  @retval EFI_INVALID_PARAMETER   Invalid boot information

**/
STATIC
EFI_STATUS
EFIAPI
ValidateFfaBootInfo (
  IN UINTN  FfaBootInfoHeaderAddr
  )
{
  EFI_FFA_BOOT_INFO_HEADER  *FfaBootInfoHeader;

  FfaBootInfoHeader = (EFI_FFA_BOOT_INFO_HEADER *)FfaBootInfoHeaderAddr;
  if (FfaBootInfoHeader == NULL) {
    DEBUG ((DEBUG_ERROR, "Error: No FF-A boot information...\n"));
    return EFI_INVALID_PARAMETER;
  }

  if ((FfaBootInfoHeader->Magic != FFA_BOOT_INFO_SIGNATURE) ||
      (ARM_FFA_MAJOR_VERSION_GET (FfaBootInfoHeader->Version) <
       ARM_FFA_MAJOR_VERSION) ||
      (ARM_FFA_MINOR_VERSION_GET (FfaBootInfoHeader->Version) <
       ARM_FFA_MINOR_VERSION))
  {
    DEBUG ((DEBUG_ERROR, "Error: Invalid FF-A boot information...\n"));
    return EFI_INVALID_PARAMETER;
  }

  return EFI_SUCCESS;
}

/**
  Validate Boot information.

  @param  [in]  CommProtocol  Communication ABI protocol
  @param  [in]  Arg0          In case of FF-A, address of FF-A boot information
                              In case of SPM_MM, 0x00
  @param  [in]  Arg1          In case of FF-A, 0x00
                              In case of SPM_MM, Signature and register convention version
  @param  [in]  Arg2          should be 0x00
  @param  [in]  Arg3          In case of FF-A, it's 0x00
                              In case of SPM_MM, address of transfer list

  @retval EFI_SUCCESS             Valid boot information
  @retval EFI_INVALID_PARAMETER   Invalid boot information

**/
STATIC
EFI_STATUS
EFIAPI
ValidateBootInfo (
  IN COMM_PROTOCOL  CommProtocol,
  IN UINTN          Arg0,
  IN UINTN          Arg1,
  IN UINTN          Arg2,
  IN UINTN          Arg3
  )
{
  EFI_STATUS  Status;

  Status = EFI_INVALID_PARAMETER;

  if (CommProtocol == CommProtocolSpmMm) {
    Status = ValidateSpmMmBootInfo (Arg0, Arg1, Arg2, Arg3);
  } else if (CommProtocol == CommProtocolFfa) {
    /*
     * In case of FF-A, Arg0 is set as FFA_BOOT_INFO address.
     */
    Status = ValidateFfaBootInfo (Arg0);
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Error: Failed to validate boot information!\n"));
  }

  return Status;
}

/**
  Get PHIT hob information from firmware handoff transfer list protocol.

  @param [in]   TransferListHeader        Pointer to the Transfer List Header.

  @retval         NULL                    Failed to get PHIT hob
  @retval         Address                 PHIT hob address

**/
STATIC
VOID *
EFIAPI
GetPhitHobFromTransferList (
  IN UINTN  TransferListAddress
  )
{
  TRANSFER_LIST_HEADER   *TransferList;
  TRANSFER_ENTRY_HEADER  *Entry;
  VOID                   *HobStart;

  TransferList = (TRANSFER_LIST_HEADER *)TransferListAddress;

  Entry = TransferListFindFirstEntry (TransferList, TRANSFER_ENTRY_TAG_ID_HOB_LIST);
  if (Entry == NULL) {
    DEBUG ((DEBUG_ERROR, "Error: No Phit hob is present in transfer list...\n"));

    return NULL;
  }

  HobStart = TransferListGetEntryData (Entry);

  return HobStart;
}

/**
  Get PHIT hob information from FF-A boot information.

  @param[in]      FfaBootInfoHeaderAddr   FF-A boot information header address

  @retval         NULL                    Failed to get PHIT hob
  @retval         Address                 PHIT hob address

**/
STATIC
VOID *
EFIAPI
GetPhitHobFromFfaBootInfo (
  IN UINTN  FfaBootInfoHeaderAddr
  )
{
  EFI_FFA_BOOT_INFO_HEADER  *FfaBootInfoHeader;
  EFI_FFA_BOOT_INFO_DESC    *FfaBootInfoDesc;
  UINT32                    Idx;

  FfaBootInfoHeader = (EFI_FFA_BOOT_INFO_HEADER *)FfaBootInfoHeaderAddr;

  for (Idx = 0; Idx  < FfaBootInfoHeader->CountBootInfoDesc; Idx++) {
    FfaBootInfoDesc = (EFI_FFA_BOOT_INFO_DESC *)((FfaBootInfoHeaderAddr +
                                                  FfaBootInfoHeader->OffsetBootInfoDesc) +
                                                 (Idx * FfaBootInfoHeader->SizeBootInfoDesc));

    if ((FFA_BOOT_INFO_TYPE (FfaBootInfoDesc->Type) != FFA_BOOT_INFO_TYPE_STD) ||
        (FFA_BOOT_INFO_TYPE_ID (FfaBootInfoDesc->Type) != FFA_BOOT_INFO_TYPE_ID_HOB) ||
        (FFA_BOOT_INFO_FLAG_CONTENT (FfaBootInfoDesc->Flags) != FFA_BOOT_INFO_FLAG_CONTENT_ADDR))
    {
      continue;
    }

    return (VOID *)(UINTN)FfaBootInfoDesc->Content;
  }

  DEBUG ((DEBUG_ERROR, "Error: No Phit hob is present in FfaBootInfo...\n"));

  return NULL;
}

/**
  Get PHIT Hob from Boot information.

  @param  [in]  CommProtocol  Communication ABI protocol
  @param  [in]  Arg0          In case of FF-A, address of FF-A boot information
                              In case of SPM_MM, 0x00 because we don't use device tree.
  @param  [in]  Arg1          In case of FF-A, 0x00
                              In case of SPM_MM, Signature and register convention version
  @param  [in]  Arg2          Should be 0x00 because we don't use device tree.
  @param  [in]  Arg3          In case of FF-A, it's 0x00
                              In case of SPM_MM, address of transfer list

  @retval         NULL                    Failed to get PHIT hob
  @retval         Address                 PHIT hob address

**/
STATIC
VOID *
EFIAPI
GetPhitHobFromBootInfo (
  IN COMM_PROTOCOL  CommProtocol,
  IN UINTN          Arg0,
  IN UINTN          Arg1,
  IN UINTN          Arg2,
  IN UINTN          Arg3
  )
{
  EFI_STATUS  Status;
  VOID        *HobStart;

  Status = ValidateBootInfo (CommProtocol, Arg0, Arg1, Arg2, Arg3);
  if (EFI_ERROR (Status)) {
    return NULL;
  }

  if (CommProtocol == CommProtocolFfa) {
    HobStart = GetPhitHobFromFfaBootInfo (Arg0);
  } else {
    HobStart = GetPhitHobFromTransferList (Arg3);
  }

  return HobStart;
}

/**
  Get service type.
  When using FF-A ABI, there're ways to request service to StandaloneMm
      - FF-A with MmCommunication protocol.
      - FF-A service with each specification.
   MmCommunication Protocol can use FFA_MSG_SEND_DIRECT_REQ or REQ2,
   Other FF-A services should use FFA_MSG_SEND_DIRECT_REQ2.
   In case of FF-A with MmCommunication protocol via FFA_MSG_SEND_DIRECT_REQ,
   register x3 saves Communication Buffer with gEfiMmCommunication2ProtocolGuid.
   In case of FF-A with MmCommunication protocol via FFA_MSG_SEND_DIRECT_REQ2,
   register x2/x3 save gEfiMmCommunication2ProtocolGuid and
   register x4 saves Communication Buffer with Service Guid.

   Other FF-A services (ServiceTypeMisc) delivers register values according to
   there own service specification.
   That means it doesn't use MmCommunication Buffer with MmCommunication Header
   format.
   (i.e) Tpm service via FF-A or Firmware Update service via FF-A.
   To support latter services by StandaloneMm, it defines SERVICE_TYPE_MISC.
   So that StandaloneMmEntryPointCore.c generates MmCommunication Header
   with delivered register values to dispatch service provided StandaloneMmCore.
   So that service handler can get proper information from delivered register.

   In case of SPM_MM Abi, it only supports MmCommunication service.


  @param[in]      ServiceGuid                   Service Guid

  @retval         ServiceTypeMmCommunication    Mm communication service
  @retval         ServiceTypeMisc               Service via implemented defined
                                                register ABI.
                                                This will generate internal
                                                MmCommunication Header
                                                to dispatch service implemented
                                                in standaloneMm
  @retval         ServiceTypeUnknown            Not supported service.

**/
STATIC
SERVICE_TYPE
EFIAPI
GetServiceType (
  IN EFI_GUID  *ServiceGuid
  )
{
  if (CompareGuid (ServiceGuid, &gEfiMmCommunication2ProtocolGuid) ||
      CompareGuid (ServiceGuid, &gEfiMmCommunication3ProtocolGuid))
  {
    return ServiceTypeMmCommunication;
  }

  return ServiceTypeMisc;
}

/**
  Perform bounds check for the Ns and Secure Communication buffer.

  NOTE: We do not need to validate the Misc Communication buffer as
  we are initialising that in StandaloneMm.

  @param  [in] CommBufferAddr   Address of the common buffer.

  @retval   EFI_SUCCESS             Success.
  @retval   EFI_ACCESS_DENIED       Access not permitted.
**/
STATIC
EFI_STATUS
ValidateMmCommBufferAddr (
  IN UINTN  CommBufferAddr
  )
{
  UINT64                        NsCommBufferEnd;
  UINT64                        SCommBufferEnd;
  UINT64                        CommBufferEnd;
  UINT64                        CommBufferRange;
  UINT64                        BufferSize;
  UINT64                        BufferEnd;
  EFI_MM_COMMUNICATE_HEADER_V3  *CommBufferHeaderV3;
  EFI_STATUS                    Status;

  NsCommBufferEnd = mNsCommBuffer->PhysicalStart + mNsCommBuffer->PhysicalSize;
  SCommBufferEnd  = mSCommBuffer->PhysicalStart + mSCommBuffer->PhysicalSize;

  if ((CommBufferAddr >= mNsCommBuffer->PhysicalStart) &&
      (CommBufferAddr < NsCommBufferEnd))
  {
    CommBufferEnd = NsCommBufferEnd;
  } else if ((CommBufferAddr >= mSCommBuffer->PhysicalStart) &&
             (CommBufferAddr < SCommBufferEnd))
  {
    CommBufferEnd = SCommBufferEnd;
  } else {
    return EFI_ACCESS_DENIED;
  }

  CommBufferRange = CommBufferEnd - CommBufferAddr;

  if (CommBufferRange < sizeof (EFI_MM_COMMUNICATE_HEADER)) {
    return EFI_ACCESS_DENIED;
  }

  if (CompareGuid (
        &((EFI_MM_COMMUNICATE_HEADER *)CommBufferAddr)->HeaderGuid,
        &gEfiMmCommunicateHeaderV3Guid
        ))
  {
    CommBufferHeaderV3 = (EFI_MM_COMMUNICATE_HEADER_V3 *)CommBufferAddr;
    Status             = SafeUint64Add (
                           CommBufferHeaderV3->MessageSize,
                           sizeof (EFI_MM_COMMUNICATE_HEADER_V3),
                           &BufferSize
                           );
    if (EFI_ERROR (Status)) {
      return EFI_ACCESS_DENIED;
    }
  } else {
    BufferSize = ((EFI_MM_COMMUNICATE_HEADER *)CommBufferAddr)->MessageLength +
                 OFFSET_OF (EFI_MM_COMMUNICATE_HEADER, Data);
  }

  Status = SafeUint64Add (
             CommBufferAddr,
             BufferSize,
             &BufferEnd
             );
  if (EFI_ERROR (Status)) {
    return EFI_ACCESS_DENIED;
  }

  // perform bounds check.
  if (BufferEnd > CommBufferEnd) {
    return EFI_ACCESS_DENIED;
  }

  return EFI_SUCCESS;
}

/**
  Dump mmram descriptor.

  @param[in]      Name                Name
  @param[in]      MmramDesc           Mmram descriptor

**/
STATIC
VOID
EFIAPI
DumpMmramDescriptor (
  IN CHAR16                *Name,
  IN EFI_MMRAM_DESCRIPTOR  *MmramDesc
  )
{
  if (MmramDesc == NULL) {
    return;
  }

  if (Name == NULL) {
    Name = L"Unknown";
  }

  DEBUG ((
    DEBUG_INFO,
    "MmramDescriptor[%s]: PhysicalStart - 0x%lx\n",
    Name,
    MmramDesc->PhysicalStart
    ));
  DEBUG ((
    DEBUG_INFO,
    "MmramDescriptors[%s]: CpuStart - 0x%lx\n",
    Name,
    MmramDesc->CpuStart
    ));
  DEBUG ((
    DEBUG_INFO,
    "MmramDescriptors[%s]: PhysicalSize - %ld\n",
    Name,
    MmramDesc->PhysicalSize
    ));
  DEBUG ((
    DEBUG_INFO,
    "MmramDescriptors[%s]: RegionState - 0x%lx\n",
    Name,
    MmramDesc->RegionState
    ));
}

/**
  Dump PHIT hob information.

  @param[in]      HobStart            PHIT hob start address.

**/
STATIC
VOID
EFIAPI
DumpPhitHob (
  IN VOID  *HobStart
  )
{
  EFI_HOB_FIRMWARE_VOLUME         *FvHob;
  EFI_HOB_GUID_TYPE               *GuidHob;
  EFI_MMRAM_HOB_DESCRIPTOR_BLOCK  *MmramRangesHobData;
  EFI_MMRAM_DESCRIPTOR            *MmramDesc;
  UINTN                           Idx;

  FvHob = GetNextHob (EFI_HOB_TYPE_FV, HobStart);
  if (FvHob == NULL) {
    DEBUG ((DEBUG_ERROR, "Error: No Firmware Volume Hob is present.\n"));
    return;
  }

  DEBUG ((DEBUG_INFO, "FvHob: BaseAddress - 0x%lx\n", FvHob->BaseAddress));
  DEBUG ((DEBUG_INFO, "FvHob: Length - %ld\n", FvHob->Length));

  GuidHob = GetNextGuidHob (&gEfiStandaloneMmNonSecureBufferGuid, HobStart);
  if (GuidHob == NULL) {
    DEBUG ((DEBUG_ERROR, "Error: No Ns Buffer Guid Hob is present.\n"));
    return;
  }

  DumpMmramDescriptor (L"NsBuffer", GET_GUID_HOB_DATA (GuidHob));

  GuidHob = GetNextGuidHob (&gEfiMmPeiMmramMemoryReserveGuid, HobStart);
  if (GuidHob == NULL) {
    DEBUG ((DEBUG_ERROR, "Error: No Pei Mmram Memory Reserved Guid Hob is present.\n"));
    return;
  }

  MmramRangesHobData = GET_GUID_HOB_DATA (GuidHob);
  if ((MmramRangesHobData == NULL) ||
      (MmramRangesHobData->NumberOfMmReservedRegions == 0))
  {
    DEBUG ((DEBUG_ERROR, "Error: No Pei Mmram Memory Reserved information is present.\n"));
    return;
  }

  for (Idx = 0; Idx < MmramRangesHobData->NumberOfMmReservedRegions; Idx++) {
    MmramDesc = &MmramRangesHobData->Descriptor[Idx];
    DumpMmramDescriptor (L"PeiMemReserved", MmramDesc);
  }
}

/**
  Convert EFI_STATUS to MM SPM return code.

  @param [in] Status          edk2 status code.

  @retval ARM_SPM_MM_RET_*    return value correspond to EFI_STATUS.

**/
STATIC
UINTN
EFIAPI
EfiStatusToSpmMmStatus (
  IN EFI_STATUS  Status
  )
{
  switch (Status) {
    case EFI_SUCCESS:
      return ARM_SPM_MM_RET_SUCCESS;
    case EFI_INVALID_PARAMETER:
      return ARM_SPM_MM_RET_INVALID_PARAMS;
    case EFI_ACCESS_DENIED:
      return ARM_SPM_MM_RET_DENIED;
    case EFI_OUT_OF_RESOURCES:
      return ARM_SPM_MM_RET_NO_MEMORY;
    default:
      return ARM_SPM_MM_RET_NOT_SUPPORTED;
  }
}

/**
  Set svc arguments to report initialization status of StandaloneMm.

  @param[in]      CommProtocol              ABI Protocol.
  @param[in]      Status                    Result of initializing StandaloneMm.
  @param[out]     EventCompleteSvcArgs      Args structure.

**/
STATIC
VOID
ReturnInitStatusToSpmc (
  IN COMM_PROTOCOL  CommProtocol,
  IN EFI_STATUS     Status,
  OUT ARM_SVC_ARGS  *EventCompleteSvcArgs
  )
{
  ZeroMem (EventCompleteSvcArgs, sizeof (ARM_SVC_ARGS));

  if (CommProtocol == CommProtocolFfa) {
    if (EFI_ERROR (Status)) {
      EventCompleteSvcArgs->Arg0 = ARM_FID_FFA_ERROR;

      /*
       * In case SvcConduit, this must be zero.
       */
      EventCompleteSvcArgs->Arg1 = 0x00;
      EventCompleteSvcArgs->Arg2 = EfiStatusToFfaStatus (Status);
    } else {
      /*
       * For completion of initialization, It should use FFA_MSG_WAIT.
       * See FF-A specification 5.5 Protocol for completing execution context
       * initialization
       */
      EventCompleteSvcArgs->Arg0 = ARM_FID_FFA_WAIT;
    }
  } else if (CommProtocol == CommProtocolSpmMm) {
    EventCompleteSvcArgs->Arg0 = ARM_FID_SPM_MM_SP_EVENT_COMPLETE;
    EventCompleteSvcArgs->Arg1 = EfiStatusToSpmMmStatus (Status);
  } else {
    /*
     * We don't know what communication abi protocol is using.
     * Set Arg0 as MAX_UINTN to make SPMC know it's error situation.
     */
    EventCompleteSvcArgs->Arg0 = MAX_UINTN;
  }
}

/**
  Set Event Complete arguments to be returned via SVC call.

  @param[in]      CommProtocol              Communication Protocol.
  @param[in]      CommData                  Communication Abi specific data.
  @param[in]      Status                    Result of StandaloneMm service.
  @param[out]     EventCompleteSvcArgs      Args structure.

**/
STATIC
VOID
SetEventCompleteSvcArgs (
  IN COMM_PROTOCOL  CommProtocol,
  IN VOID           *CommData,
  IN EFI_STATUS     Status,
  OUT ARM_SVC_ARGS  *EventCompleteSvcArgs
  )
{
  FFA_MSG_INFO  *FfaMsgInfo;

  ZeroMem (EventCompleteSvcArgs, sizeof (ARM_SVC_ARGS));

  if (CommProtocol == CommProtocolFfa) {
    FfaMsgInfo = CommData;

    if (EFI_ERROR (Status)) {
      EventCompleteSvcArgs->Arg0 = ARM_FID_FFA_ERROR;

      /*
       * StandaloneMm is secure instance. So set as 0x00.
       */
      EventCompleteSvcArgs->Arg1 = 0x00;
      EventCompleteSvcArgs->Arg2 = EfiStatusToFfaStatus (Status);
    } else {
      if (FfaMsgInfo->DirectMsgVersion == DirectMsgV1) {
        EventCompleteSvcArgs->Arg0 = ARM_FID_FFA_MSG_SEND_DIRECT_RESP;
        EventCompleteSvcArgs->Arg3 = ARM_FID_SPM_MM_SP_EVENT_COMPLETE;
      } else {
        EventCompleteSvcArgs->Arg0 = ARM_FID_FFA_MSG_SEND_DIRECT_RESP2;
      }

      if (FfaMsgInfo->ServiceType == ServiceTypeMisc) {
        EventCompleteSvcArgs->Arg4  = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg0;
        EventCompleteSvcArgs->Arg5  = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg1;
        EventCompleteSvcArgs->Arg6  = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg2;
        EventCompleteSvcArgs->Arg7  = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg3;
        EventCompleteSvcArgs->Arg8  = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg4;
        EventCompleteSvcArgs->Arg9  = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg5;
        EventCompleteSvcArgs->Arg10 = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg6;
        EventCompleteSvcArgs->Arg11 = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg7;
        EventCompleteSvcArgs->Arg12 = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg8;
        EventCompleteSvcArgs->Arg13 = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg9;
        EventCompleteSvcArgs->Arg14 = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg10;
        EventCompleteSvcArgs->Arg15 = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg11;
        EventCompleteSvcArgs->Arg16 = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg12;
        EventCompleteSvcArgs->Arg17 = mMiscMmCommunicateBuffer->DirectMsgArgs.Arg13;
      }

      /*
       * Swap source & dest partition id.
       */
      EventCompleteSvcArgs->Arg1 = PACK_PARTITION_ID_INFO (
                                     FfaMsgInfo->DestPartId,
                                     FfaMsgInfo->SourcePartId
                                     );
    }
  } else {
    EventCompleteSvcArgs->Arg0 = ARM_FID_SPM_MM_SP_EVENT_COMPLETE;
    EventCompleteSvcArgs->Arg1 = EfiStatusToSpmMmStatus (Status);
  }
}

/**
  Wrap Misc service buffer with MmCommunication Header to
  patch event handler via MmCommunication protocol.

  @param[in]      EventSvcArgs              Passed arguments
  @param[in]      ServiceGuid               Service Guid
  @param[out]     Buffer                    Misc service data
                                            wrapped with MmCommunication Header.

**/
STATIC
VOID
InitializeMiscMmCommunicateBuffer (
  IN ARM_SVC_ARGS                 *EventSvcArgs,
  IN EFI_GUID                     *ServiceGuid,
  OUT MISC_MM_COMMUNICATE_BUFFER  *Buffer
  )
{
  ZeroMem (Buffer, sizeof (MISC_MM_COMMUNICATE_BUFFER));

  Buffer->MessageLength       = sizeof (DIRECT_MSG_ARGS);
  Buffer->DirectMsgArgs.Arg0  = EventSvcArgs->Arg4;
  Buffer->DirectMsgArgs.Arg1  = EventSvcArgs->Arg5;
  Buffer->DirectMsgArgs.Arg2  = EventSvcArgs->Arg6;
  Buffer->DirectMsgArgs.Arg3  = EventSvcArgs->Arg7;
  Buffer->DirectMsgArgs.Arg4  = EventSvcArgs->Arg8;
  Buffer->DirectMsgArgs.Arg5  = EventSvcArgs->Arg9;
  Buffer->DirectMsgArgs.Arg6  = EventSvcArgs->Arg10;
  Buffer->DirectMsgArgs.Arg7  = EventSvcArgs->Arg11;
  Buffer->DirectMsgArgs.Arg8  = EventSvcArgs->Arg12;
  Buffer->DirectMsgArgs.Arg9  = EventSvcArgs->Arg13;
  Buffer->DirectMsgArgs.Arg10 = EventSvcArgs->Arg14;
  Buffer->DirectMsgArgs.Arg11 = EventSvcArgs->Arg15;
  Buffer->DirectMsgArgs.Arg12 = EventSvcArgs->Arg16;
  Buffer->DirectMsgArgs.Arg13 = EventSvcArgs->Arg17;

  CopyGuid (&Buffer->HeaderGuid, ServiceGuid);
}

/**
  Check if the given FID is a TPM FID.

  @param  [in] Fid        Function ID to check.

  @retval TRUE            FID is a TPM FID.
  @retval FALSE           FID is not a TPM FID.
**/
STATIC
BOOLEAN
EFIAPI
IsTpmFid (
  IN UINTN  Fid
  )
{
  switch (Fid) {
    case TPM2_FFA_GET_INTERFACE_VERSION:
    case TPM2_FFA_GET_FEATURE_INFO:
    case TPM2_FFA_START:
    case TPM2_FFA_REGISTER_FOR_NOTIFICATION:
    case TPM2_FFA_UNREGISTER_FROM_NOTIFICATION:
    case TPM2_FFA_FINISH_NOTIFIED:
      return TRUE;
    default:
      return FALSE;
  }
}

STATIC
BOOLEAN
LfaIsSupported (
  VOID
  )
{
  return (mCommProtocol == CommProtocolFfa) &&
         (mLfaStoreBase > 0UL) &&
         (mLfaStoreSize > 0UL);
}

STATIC
EFI_STATUS
StatefulRebootSaveData (
  VOID
  )
{
  LFA_STORE_HEADER           *Header;
  LFA_STORE_ENTRY            *Entry;
  UINTN                      WriteCursor;
  UINTN                      StoreAvail;
  UINTN                      EntryCount;
  UINTN                      DataSize;
  EFI_HANDLE                 Handles[MAX_LFA_HANDLERS];
  UINTN                      BufferSize;
  UINTN                      HandleCount;
  LFA_SAVE_RESTORE_PROTOCOL  *Protocol;
  EFI_STATUS                 Status;
  UINTN                      Idx;
  UINTN                      ReportedSize[MAX_LFA_HANDLERS];
  UINTN                      TotalNeeded;

  if (!LfaIsSupported ()) {
    return EFI_NOT_READY;
  }

  Header      = (LFA_STORE_HEADER *)mLfaStoreBase;
  WriteCursor = mLfaStoreBase + sizeof (LFA_STORE_HEADER);
  StoreAvail  = mLfaStoreSize - sizeof (LFA_STORE_HEADER);
  EntryCount  = 0;

  if (StoreAvail < sizeof (LFA_STORE_ENTRY)) {
    goto InvalidateStore;
  }

  Status = LfaPlatformSave (
             (VOID *)(WriteCursor + sizeof (LFA_STORE_ENTRY)),
             StoreAvail - sizeof (LFA_STORE_ENTRY),
             &DataSize
             );
  if (EFI_ERROR (Status)) {
    goto InvalidateStore;
  }

  Entry = (LFA_STORE_ENTRY *)WriteCursor;
  CopyGuid (&Entry->EntryGuid, &gLfaRegionMapGuid);
  Entry->DataSize = (UINT32)DataSize;
  Entry->Pad      = 0;
  WriteCursor    += LFA_STORE_ENTRY_TOTAL_SIZE (DataSize);
  StoreAvail     -= LFA_STORE_ENTRY_TOTAL_SIZE (DataSize);
  EntryCount++;

  BufferSize = sizeof (Handles);
  Status     = gMmCoreMmst.MmLocateHandle (
                             ByProtocol,
                             &gLfaSaveRestoreProtocolGuid,
                             NULL,
                             &BufferSize,
                             Handles
                             );
  if (!EFI_ERROR (Status)) {
    HandleCount = BufferSize / sizeof (EFI_HANDLE);

    //
    // Pass 1: query each driver's required size and reject the cycle
    // if the cumulative request would overflow the store.
    //
    TotalNeeded = 0;
    for (Idx = 0; Idx < HandleCount; Idx++) {
      ReportedSize[Idx] = 0;
      Status            = gMmCoreMmst.MmHandleProtocol (
                                        Handles[Idx],
                                        &gLfaSaveRestoreProtocolGuid,
                                        (VOID **)&Protocol
                                        );
      if (EFI_ERROR (Status) || (Protocol->GetSaveSize == NULL)) {
        continue;
      }

      Status = Protocol->GetSaveSize (Protocol, &ReportedSize[Idx]);
      if (EFI_ERROR (Status)) {
        DEBUG ((
          DEBUG_WARN,
          "LFA store: GetSaveSize for %g failed: %r - skipping driver\r\n",
          &Protocol->DriverGuid,
          Status
          ));
        ReportedSize[Idx] = 0;
        continue;
      }

      TotalNeeded += sizeof (LFA_STORE_ENTRY)
                     + ALIGN_VALUE (ReportedSize[Idx], LFA_STORE_ENTRY_ALIGN);
    }

    if (TotalNeeded > StoreAvail) {
      DEBUG ((
        DEBUG_ERROR,
        "LFA store: drivers overcommit %u > %u available\r\n",
        (UINT32)TotalNeeded,
        (UINT32)StoreAvail
        ));
      goto InvalidateStore;
    }

    //
    // Pass 2: Save each driver into its reported budget. Failures are
    // logged and skipped so other drivers' entries are preserved.
    //
    for (Idx = 0; Idx < HandleCount; Idx++) {
      if (ReportedSize[Idx] == 0) {
        continue;
      }

      Status = gMmCoreMmst.MmHandleProtocol (
                             Handles[Idx],
                             &gLfaSaveRestoreProtocolGuid,
                             (VOID **)&Protocol
                             );
      if (EFI_ERROR (Status)) {
        continue;
      }

      if (StoreAvail < sizeof (LFA_STORE_ENTRY) + ReportedSize[Idx]) {
        DEBUG ((
          DEBUG_ERROR,
          "LFA store: ran out of room before %g - skipping\r\n",
          &Protocol->DriverGuid
          ));
        continue;
      }

      Status = Protocol->Save (
                           Protocol,
                           (VOID *)(WriteCursor + sizeof (LFA_STORE_ENTRY)),
                           ReportedSize[Idx],
                           &DataSize
                           );
      if (EFI_ERROR (Status)) {
        DEBUG ((
          DEBUG_ERROR,
          "LFA store: Save for %g failed: %r - skipping\r\n",
          &Protocol->DriverGuid,
          Status
          ));
        continue;
      }

      Entry = (LFA_STORE_ENTRY *)WriteCursor;
      CopyGuid (&Entry->EntryGuid, &Protocol->DriverGuid);
      Entry->DataSize = (UINT32)DataSize;
      Entry->Pad      = 0;
      WriteCursor    += LFA_STORE_ENTRY_TOTAL_SIZE (DataSize);
      StoreAvail     -= LFA_STORE_ENTRY_TOTAL_SIZE (DataSize);
      EntryCount++;
    }
  }

  Header->Magic      = LFA_STORE_MAGIC;
  Header->Version    = LFA_STORE_VERSION;
  Header->EntryCount = (UINT32)EntryCount;
  Header->TotalSize  = (UINT32)(WriteCursor - mLfaStoreBase);
  DEBUG ((DEBUG_INFO, "LFA store saved: %u entries %u bytes\r\n", EntryCount, Header->TotalSize));
  return EFI_SUCCESS;

InvalidateStore:
  ZeroMem ((VOID *)mLfaStoreBase, sizeof (LFA_STORE_HEADER));
  return EFI_ABORTED;
}

STATIC
VOID
StatefulRebootHandler (
  IN UINT8  BootReason
  )
{
  LFA_STORE_HEADER           Header;
  LFA_STORE_ENTRY            Entry;
  EFI_HANDLE                 Handles[MAX_LFA_HANDLERS];
  UINTN                      BufferSize;
  UINTN                      HandleCount;
  LFA_SAVE_RESTORE_PROTOCOL  *Protocol;
  EFI_STATUS                 Status;
  UINTN                      HIdx;
  UINT32                     EIdx;
  UINTN                      Offset;

  if (!LfaIsSupported () || (BootReason != FFA_BOOT_REASON_LIVE_ACT)) {
    return;
  }

  CopyMem (&Header, (VOID *)mLfaStoreBase, sizeof (Header));
  if ((Header.Magic != LFA_STORE_MAGIC) || (Header.Version != LFA_STORE_VERSION)) {
    DEBUG ((DEBUG_WARN, "LFA re-entry: store header invalid\r\n"));
    return;
  }

  if (Header.TotalSize > mLfaStoreSize) {
    DEBUG ((
      DEBUG_ERROR,
      "LFA re-entry: header TotalSize %u exceeds store size %lx\r\n",
      Header.TotalSize,
      (unsigned long)mLfaStoreSize
      ));
    return;
  }

  BufferSize = sizeof (Handles);
  Status     = gMmCoreMmst.MmLocateHandle (
                             ByProtocol,
                             &gLfaSaveRestoreProtocolGuid,
                             NULL,
                             &BufferSize,
                             Handles
                             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "LFA re-entry: no LFA_SAVE_RESTORE_PROTOCOL instances\r\n"));
    return;
  }

  HandleCount = BufferSize / sizeof (EFI_HANDLE);
  for (HIdx = 0; HIdx < HandleCount; HIdx++) {
    Status = gMmCoreMmst.MmHandleProtocol (
                           Handles[HIdx],
                           &gLfaSaveRestoreProtocolGuid,
                           (VOID **)&Protocol
                           );
    if (EFI_ERROR (Status)) {
      continue;
    }

    Offset = sizeof (LFA_STORE_HEADER);
    for (EIdx = 0; EIdx < Header.EntryCount; EIdx++) {
      if ((Offset + sizeof (LFA_STORE_ENTRY)) > Header.TotalSize) {
        break;
      }

      CopyMem (&Entry, (VOID *)(mLfaStoreBase + Offset), sizeof (Entry));
      if (CompareGuid (&Entry.EntryGuid, &Protocol->DriverGuid)) {
        if ((Offset + sizeof (LFA_STORE_ENTRY) + Entry.DataSize) > Header.TotalSize) {
          DEBUG ((
            DEBUG_ERROR,
            "LFA re-entry: entry payload %u overruns store (offset=%lx total=%u)\r\n",
            Entry.DataSize,
            (unsigned long)Offset,
            Header.TotalSize
            ));
          break;
        }

        Status = Protocol->Restore (
                             Protocol,
                             (VOID *)(mLfaStoreBase + Offset + sizeof (LFA_STORE_ENTRY)),
                             Entry.DataSize
                             );
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "LFA re-entry: Restore callback failed: %r\r\n", Status));
        }

        break;
      }

      Offset += LFA_STORE_ENTRY_TOTAL_SIZE (Entry.DataSize);
    }
  }
}

STATIC
BOOLEAN
HandleCustomDirectRequest (
  IN OUT ARM_SVC_ARGS  *Args
  )
{
  UINTN   RespFuncId;
  UINT16  SendPartId;
  UINT16  RecvPartId;
  UINT32  StopStatus;
  UINTN   LiveBufferBase;
  UINTN   LiveBufferSize;

  switch (Args->Arg0) {
    case ARM_FID_FFA_MSG_SEND_DIRECT_REQ_AARCH32:
      RespFuncId = ARM_FID_FFA_MSG_SEND_DIRECT_RESP_AARCH32;
      break;
    case ARM_FID_FFA_MSG_SEND_DIRECT_REQ_AARCH64:
      RespFuncId = ARM_FID_FFA_MSG_SEND_DIRECT_RESP_AARCH64;
      break;
    default:
      return FALSE;
  }

  SendPartId     = Args->Arg1 >> 16;
  RecvPartId     = Args->Arg1 & 0xffff;
  StopStatus     = ARM_FFA_RET_SUCCESS;
  LiveBufferBase = 0;
  LiveBufferSize = 0;

  switch (Args->Arg2) {
    case 0x0:
      switch (Args->Arg3) {
        case 0x0:
          // Empty direct message, treat as a "ping"
          DEBUG ((DEBUG_INFO, "[PING] ack\n"));
          break;
        default:
          return FALSE;
      }

      break;

    case FFA_FWK_FLAG (FFA_SPLC_STOP):
      if (Args->Arg3 == FFA_STOP_REASON_LIVE_ACT) {
        if (!LfaIsSupported ()) {
          DEBUG ((DEBUG_ERROR, "[STOP] LFA store unavailable\n"));
          StopStatus = (UINT32)ARM_FFA_RET_DENIED;
        } else {
          EFI_STATUS  SaveStatus;

          DEBUG ((DEBUG_INFO, "[STOP] saving data\n"));
          SaveStatus = StatefulRebootSaveData ();
          if (EFI_ERROR (SaveStatus)) {
            DEBUG ((DEBUG_ERROR, "[STOP] save failed: %r - denying LFA\n", SaveStatus));
            StopStatus = (UINT32)ARM_FFA_RET_NOT_READY;
          } else {
            LiveBufferBase = mLfaStoreBase;
            LiveBufferSize = mLfaStoreSize;
          }
        }
      }

      DEBUG ((DEBUG_INFO, "[STOP] proceeding\n"));
      Args->Arg3 = StopStatus;
      Args->Arg4 = LiveBufferBase;
      Args->Arg5 = LiveBufferSize;
      Args->Arg2 = FFA_FWK_FLAG (FFA_SPLC_RESP);
      break;

    default:
      DEBUG ((DEBUG_ERROR, "[DREQ] unknown framework message %lx\n", Args->Arg2));
      return FALSE;
  }

  Args->Arg0 = RespFuncId;
  Args->Arg1 = (UINTN)RecvPartId << 16 | SendPartId;

  return TRUE;
}

/**
  A loop to delegate events from SPMC.
  DelegatedEventLoop() calls ArmCallSvc() to exit to SPMC.
  When an event is delegated to StandaloneMm the SPMC returns control
  to StandaloneMm by returning from the SVC call.

  @param  [in] CommProtocol            Abi Protocol.
  @param  [in] CpuDriverEntryPoint    Entry point to handle request.
  @param  [in] EventCompleteSvcArgs   Pointer to the event completion arguments.

**/
STATIC
VOID
EFIAPI
DelegatedEventLoop (
  IN COMM_PROTOCOL                      CommProtocol,
  IN EDKII_PI_MM_CPU_DRIVER_ENTRYPOINT  CpuDriverEntryPoint,
  IN ARM_SVC_ARGS                       *EventCompleteSvcArgs
  )
{
  EFI_STATUS              Status;
  UINT64                  Uuid[2];
  VOID                    *CommData;
  ARM_MM_HANDLER_CONTEXT  MmHandlerContext;
  EFI_GUID                ServiceGuid;
  SERVICE_TYPE            ServiceType;
  UINTN                   CommBufferAddr;

  CommData = NULL;
  ZeroMem (&MmHandlerContext, sizeof (MmHandlerContext));

  while (TRUE) {
    // Exit to SPMC.
    ArmCallSvc (EventCompleteSvcArgs);
    // Enter from SPMC.

    DEBUG ((DEBUG_INFO, "Received delegated event\n"));
    DEBUG ((DEBUG_INFO, "X0 :  0x%x\n", (UINT32)EventCompleteSvcArgs->Arg0));
    DEBUG ((DEBUG_INFO, "X1 :  0x%x\n", (UINT32)EventCompleteSvcArgs->Arg1));
    DEBUG ((DEBUG_INFO, "X2 :  0x%x\n", (UINT32)EventCompleteSvcArgs->Arg2));
    DEBUG ((DEBUG_INFO, "X3 :  0x%x\n", (UINT32)EventCompleteSvcArgs->Arg3));
    DEBUG ((DEBUG_INFO, "X4 :  0x%x\n", (UINT32)EventCompleteSvcArgs->Arg4));
    DEBUG ((DEBUG_INFO, "X5 :  0x%x\n", (UINT32)EventCompleteSvcArgs->Arg5));
    DEBUG ((DEBUG_INFO, "X6 :  0x%x\n", (UINT32)EventCompleteSvcArgs->Arg6));
    DEBUG ((DEBUG_INFO, "X7 :  0x%x\n", (UINT32)EventCompleteSvcArgs->Arg7));

    if (HandleCustomDirectRequest (EventCompleteSvcArgs)) {
      continue;
    }

    MmHandlerContext.CommProtocol = CommProtocol;

    if (CommProtocol == CommProtocolFfa) {
      /*
       * FFA_INTERRUPT: SPMC is delivering a physical secure interrupt
       * that this SP claims via its manifest's `interrupts = <...>`
       * property.  Hand the INTID (in arg2 per FF-A v1.1 Table 12.10)
       * to the registry dispatcher, then reply FFA_WAIT so the SPMC
       * drops priority and EOIs at the GIC.
       */
      if (EventCompleteSvcArgs->Arg0 == ARM_FID_FFA_INTERRUPT) {
        STATIC STMM_SECURE_INTERRUPT_PROTOCOL  *IntrProto = NULL;

        if (IntrProto == NULL) {
          EFI_STATUS  IntrStatus;
          IntrStatus = gMmCoreMmst.MmLocateProtocol (
                                     &gStmmSecureInterruptProtocolGuid,
                                     NULL,
                                     (VOID **)&IntrProto
                                     );
          if (EFI_ERROR (IntrStatus)) {
            DEBUG ((
              DEBUG_WARN,
              "StmmSecureIntr: dispatcher proto not available: %r\n",
              IntrStatus
              ));
            IntrProto = NULL;
          }
        }

        if (IntrProto != NULL) {
          //
          // Per FF-A v1.1 Table 12.10, INTID is the low 32 bits of Arg2;
          // upper bits may carry vCPU index on multi-vCPU SPs.
          //
          IntrProto->Dispatch (IntrProto, (UINT32)EventCompleteSvcArgs->Arg2);
        }

        ZeroMem (EventCompleteSvcArgs, sizeof (ARM_SVC_ARGS));
        EventCompleteSvcArgs->Arg0 = ARM_FID_FFA_WAIT;
        continue;
      }

      /*
       * Register Convention for FF-A
       *   Arg0: ARM_FID_FFA_MSG_SEND_DIRECT_REQ/REQ2
       *   Arg1: Sender and Receiver endpoint IDs.
       *   Arg2: Message Flags for ARM_FID_FFA_MSG_SEND_DIRECT_REQ
       *         Low 8 bytes of UUID for ARM_FID_FFA_MSG_SEND_DIRECT_REQ2
       *   Arg3: Implementation Defined for ARM_FID_FFA_MSG_SEND_DIRECT_REQ
       *         High 8 bytes of UUID for ARM_FID_FFA_MSG_SEND_DIRECT_REQ2
       *   Others: Implementation Defined.
       *
       *   See Arm Firmware Framework for Arm A-Profile for detail.
       */
      MmHandlerContext.CtxData.FfaMsgInfo.SourcePartId = GET_SOURCE_PARTITION_ID (EventCompleteSvcArgs->Arg1);
      MmHandlerContext.CtxData.FfaMsgInfo.DestPartId   = GET_DEST_PARTITION_ID (EventCompleteSvcArgs->Arg1);
      CommData                                         = &MmHandlerContext.CtxData.FfaMsgInfo;

      if (EventCompleteSvcArgs->Arg0 == ARM_FID_FFA_MSG_SEND_DIRECT_REQ) {
        MmHandlerContext.CtxData.FfaMsgInfo.DirectMsgVersion = DirectMsgV1;
        ServiceType                                          = ServiceTypeMmCommunication;
        //
        // TPM CRB over FF-A does not use communication buffer, treat it as ServiceTypeMisc instead
        //
        if ((EventCompleteSvcArgs->Arg3 == 0) && IsTpmFid (EventCompleteSvcArgs->Arg4)) {
          ServiceType = ServiceTypeMisc;
          CopyGuid (&ServiceGuid, &gTpm2ServiceFfaGuid);
        }
      } else if (EventCompleteSvcArgs->Arg0 == ARM_FID_FFA_MSG_SEND_DIRECT_REQ2) {
        MmHandlerContext.CtxData.FfaMsgInfo.DirectMsgVersion = DirectMsgV2;
        Uuid[0]                                              = EventCompleteSvcArgs->Arg2;
        Uuid[1]                                              = EventCompleteSvcArgs->Arg3;
        ConvertUuidToGuid ((GUID *)Uuid, &ServiceGuid);
        ServiceType = GetServiceType (&ServiceGuid);
      } else {
        Status = EFI_INVALID_PARAMETER;
        DEBUG ((
          DEBUG_ERROR,
          "Error: Unrecognized FF-A Id: 0x%x\n",
          EventCompleteSvcArgs->Arg0
          ));
        goto ExitHandler;
      }

      MmHandlerContext.CtxData.FfaMsgInfo.ServiceType = ServiceType;

      if (ServiceType == ServiceTypeMmCommunication) {
        if (MmHandlerContext.CtxData.FfaMsgInfo.DirectMsgVersion == DirectMsgV1) {
          CommBufferAddr = EventCompleteSvcArgs->Arg3;
        } else {
          CommBufferAddr = EventCompleteSvcArgs->Arg4;
        }
      } else if (ServiceType == ServiceTypeMisc) {
        /*
         * In case of Misc service, generate mm communication header
         * to dispatch service via StandaloneMmCore.
         */
        InitializeMiscMmCommunicateBuffer (
          EventCompleteSvcArgs,
          &ServiceGuid,
          mMiscMmCommunicateBuffer
          );
        CommBufferAddr = (UINTN)mMiscMmCommunicateBuffer;
      } else {
        Status = EFI_INVALID_PARAMETER;
        DEBUG ((DEBUG_ERROR, "Error: Invalid FF-A Service...\n"));
        goto ExitHandler;
      }
    } else if (CommProtocol == CommProtocolSpmMm) {
      /*
       * Register Convention for SPM_MM
       *   Arg0: ARM_SMC_ID_MM_COMMUNICATE
       *   Arg1: Communication Buffer
       *   Arg2: Size of Communication Buffer
       *   Arg3: Cpu number where StandaloneMm running on.
       *
       *   See tf-a/services/std_svc/spm/spm_mm/spm_mm_main.c
       */
      if (EventCompleteSvcArgs->Arg0 != ARM_SMC_ID_MM_COMMUNICATE) {
        Status = EFI_INVALID_PARAMETER;
        DEBUG ((
          DEBUG_ERROR,
          "Error: Unrecognized SPM_MM Id: 0x%x\n",
          EventCompleteSvcArgs->Arg0
          ));
        goto ExitHandler;
      }

      if (mSCommBuffer == NULL) {
        Status = EFI_NOT_READY;
        DEBUG ((DEBUG_ERROR, "Error: Secure Communication Buffer not initialized...\n"));
        goto ExitHandler;
      }

      CommBufferAddr                                   = EventCompleteSvcArgs->Arg1;
      ServiceType                                      = ServiceTypeMmCommunication;
      MmHandlerContext.CtxData.SpmMmInfo.ServiceType   = ServiceTypeMmCommunication;
      MmHandlerContext.CtxData.SpmMmInfo.SecureRequest =
        (CommBufferAddr >= mSCommBuffer->PhysicalStart) &&
        (CommBufferAddr < (mSCommBuffer->PhysicalStart + mSCommBuffer->PhysicalSize));
    } else {
      Status = EFI_UNSUPPORTED;
      DEBUG ((
        DEBUG_ERROR,
        "Error: Unknown Communication ABI Protocol(%d)...\n",
        CommProtocol
        ));
      goto ExitHandler;
    }

    if (ServiceType == ServiceTypeMmCommunication) {
      Status = ValidateMmCommBufferAddr (CommBufferAddr);
      if (EFI_ERROR (Status)) {
        DEBUG ((
          DEBUG_ERROR,
          "Error: Failed to validate Communication Buffer address(0x%x)...\n",
          CommBufferAddr
          ));
        goto ExitHandler;
      }
    }

    Status = CpuDriverEntryPoint (&MmHandlerContext, CommBufferAddr);
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_ERROR,
        "Error: Failed delegated event 0x%x, Status 0x%x\n",
        CommBufferAddr,
        Status
        ));
    }

ExitHandler:
    SetEventCompleteSvcArgs (
      CommProtocol,
      CommData,
      Status,
      EventCompleteSvcArgs
      );
  } // while
}

/**
  The handoff between the SPMC to StandaloneMM depends on the
  communication interface between the SPMC and StandaloneMM.
  When SpmMM is used, the handoff is implemented using the
  Firmware Handoff protocol. When FF-A is used the FF-A boot
  protocol is used.

  @param  [in]  Arg0        In case of FF-A, address of FF-A boot information
                            In case of SPM_MM, this parameter must be zero
  @param  [in]  Arg1        In case of FF-A, this parameter must be zero
                            In case of SPM_MM, Signature and register convention version
  @param  [in]  Arg2        Must be zero
  @param  [in]  Arg3        In case of FF-A, boot reason per FF-A SP Lifecycle spec (X3)
                            In case of SPM_MM, address of transfer list

**/
VOID
EFIAPI
CEntryPoint (
  IN UINTN  Arg0,
  IN UINTN  Arg1,
  IN UINTN  Arg2,
  IN UINTN  Arg3
  )
{
  PE_COFF_LOADER_IMAGE_CONTEXT        ImageContext;
  ARM_SVC_ARGS                        EventCompleteSvcArgs;
  EFI_STATUS                          Status;
  UINT32                              SectionHeaderOffset;
  UINT16                              NumberOfSections;
  COMM_PROTOCOL                       CommProtocol;
  VOID                                *HobStart;
  VOID                                *TeData;
  UINTN                               TeDataSize;
  EFI_PHYSICAL_ADDRESS                ImageBase;
  EDKII_PI_MM_CPU_DRIVER_EP_PROTOCOL  *PiMmCpuDriverEpProtocol;
  EDKII_PI_MM_CPU_DRIVER_ENTRYPOINT   CpuDriverEntryPoint;
  EFI_HOB_FIRMWARE_VOLUME             *FvHob;
  EFI_HOB_GUID_TYPE                   *GuidHob;
  EFI_CONFIGURATION_TABLE             *ConfigurationTable;
  UINTN                               Idx;
  EFI_MMRAM_HOB_DESCRIPTOR_BLOCK      *MmramRangesHob;
  UINTN                               FvBase;
  VOID                                *DTBAddress;
  UINT64                              TotalSPMemorySize;

  CpuDriverEntryPoint = NULL;

  DEBUG ((DEBUG_ERROR, "CEntryPoint Arg0: %lx\n", (unsigned long)Arg0));
  DEBUG ((DEBUG_ERROR, "CEntryPoint Arg1: %lx\n", (unsigned long)Arg1));
  DEBUG ((DEBUG_ERROR, "CEntryPoint Arg2: %lx\n", (unsigned long)Arg2));
  DEBUG ((DEBUG_ERROR, "CEntryPoint Arg3: %lx\n", (unsigned long)Arg3));
  Status = GetCommProtocol (&CommProtocol);
  if (EFI_ERROR (Status)) {
    goto finish;
  }

  if (Arg1 == 0) {
    HobStart = GetPhitHobFromBootInfo (CommProtocol, Arg0, Arg1, Arg2, Arg3);
    if (HobStart == NULL) {
      Status = EFI_UNSUPPORTED;
      goto finish;
    }

    DEBUG ((DEBUG_INFO, "Start Dump Hob: %p\n", HobStart));
    DumpPhitHob (HobStart);
    DEBUG ((DEBUG_INFO, "End Dump Hob: %p\n", HobStart));

    FvHob = GetNextHob (EFI_HOB_TYPE_FV, HobStart);
    if (FvHob == NULL) {
      DEBUG ((DEBUG_ERROR, "Error: No Firmware Volume Hob is present.\n"));
      Status = EFI_INVALID_PARAMETER;
      goto finish;
    }

    FvBase = FvHob->BaseAddress;
  } else {
    DTBAddress = (VOID *)Arg1;
    if (DTBAddress == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: DTBAddress is NULL\r\n", __FUNCTION__));
      Status = EFI_INVALID_PARAMETER;
      goto finish;
    }

    FvBase = GetSpImageBase (DTBAddress);
  }

  // Locate PE/COFF File information for the Standalone MM core module
  Status = LocateStandaloneMmCorePeCoffData (
             (EFI_FIRMWARE_VOLUME_HEADER *)(UINTN)FvBase,
             &TeData,
             &TeDataSize
             );

  if (EFI_ERROR (Status)) {
    goto finish;
  }

  // Obtain the PE/COFF Section information for the Standalone MM core module
  Status = GetStandaloneMmCorePeCoffSections (
             TeData,
             &ImageContext,
             &ImageBase,
             &SectionHeaderOffset,
             &NumberOfSections
             );

  if (EFI_ERROR (Status)) {
    goto finish;
  }

  //
  // ImageBase may deviate from ImageContext.ImageAddress if we are dealing
  // with a TE image, in which case the latter points to the actual offset
  // of the image, whereas ImageBase refers to the address where the image
  // would start if the stripped PE headers were still in place. In either
  // case, we need to fix up ImageBase so it refers to the actual current
  // load address.
  //
  ImageBase += (UINTN)TeData - ImageContext.ImageAddress;

  // Update the memory access permissions of individual sections in the
  // Standalone MM core module
  Status = UpdateMmFoundationPeCoffPermissions (
             &ImageContext,
             ImageBase,
             SectionHeaderOffset,
             NumberOfSections,
             ArmSetMemoryRegionNoExec,
             ArmSetMemoryRegionReadOnly,
             ArmClearMemoryRegionReadOnly
             );
  if (EFI_ERROR (Status)) {
    goto finish;
  }

  // .data is now writable; safe to store to globals
  mCommProtocol = CommProtocol;

  if (ImageContext.ImageAddress != (UINTN)TeData) {
    ImageContext.ImageAddress = (UINTN)TeData;
    ArmSetMemoryRegionNoExec (ImageBase, SIZE_4KB);
    ArmClearMemoryRegionReadOnly (ImageBase, SIZE_4KB);

    Status = PeCoffLoaderRelocateImage (&ImageContext);
    ASSERT_EFI_ERROR (Status);
  }

  if (Arg1 != 0) {
    TotalSPMemorySize = Arg0;
    HobStart          = CreateHobListFromBootInfo (TotalSPMemorySize, DTBAddress, (UINT8)Arg3);
    GetLfaStoreInfo (&mLfaStoreBase, &mLfaStoreSize);
    if (HobStart == NULL) {
      Status = EFI_UNSUPPORTED;
      goto finish;
    }
  }

  // Set the gHobList to point to the HOB list passed by TF-A.
  // This will be used by StandaloneMmCoreHobLib in early stage.
  gHobList = HobStart;

  DEBUG ((DEBUG_ERROR, "HobStart: %lx\n", (unsigned long)HobStart));
  //
  // Call the MM Core entry point
  //
  ProcessModuleEntryPointList (HobStart);

  // ProcessModuleEntryPointList() copies the HOB List passed
  // by TF-A, i.e. HobStart, in the ConfigurationTable[].
  // Therefore, find the HobList in the ConfigurationTable[] by
  // searching for the gEfiHobListGuid.
  // Also update the gHobList to point to the HobList in the
  // ConfigurationTable[] as the HobList passed by TF-A can
  // be overwritten by StMM after StMM Core is initialised, i.e.
  // after the MM Core entry point is called.
  Status             = EFI_NOT_FOUND;
  ConfigurationTable = gMmCoreMmst.MmConfigurationTable;
  for (Idx = 0; Idx < gMmCoreMmst.NumberOfTableEntries; Idx++) {
    if (CompareGuid (&gEfiHobListGuid, &ConfigurationTable[Idx].VendorGuid)) {
      Status = EFI_SUCCESS;
      break;
    }
  }

  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Error: Hoblist not found in MmConfigurationTable\n"));
    goto finish;
  }

  gHobList = ConfigurationTable[Idx].VendorTable;

  // Find the descriptor that contains the whereabouts of the buffer for
  // communication with the Normal world.
  GuidHob = GetNextGuidHob (&gEfiStandaloneMmNonSecureBufferGuid, gHobList);
  if (GuidHob == NULL) {
    Status = EFI_NOT_FOUND;
    DEBUG ((DEBUG_ERROR, "Error: No NsCommBuffer hob ...\n"));
    goto finish;
  }

  mNsCommBuffer = GET_GUID_HOB_DATA (GuidHob);
  if (mNsCommBuffer == NULL) {
    Status = EFI_NOT_FOUND;
    DEBUG ((DEBUG_ERROR, "Error: No NsCommBuffer hob data...\n"));
    goto finish;
  }

  //
  // The base and size of buffer shared with
  // privileged Secure world software is in PeiMmramMemoryReservedGuid Hob.
  //
  GuidHob = GetNextGuidHob (&gEfiMmPeiMmramMemoryReserveGuid, gHobList);
  if (GuidHob == NULL) {
    Status = EFI_NOT_FOUND;
    DEBUG ((DEBUG_ERROR, "Error: No PeiMmramMemoryReserved hob ...\n"));
    goto finish;
  }

  MmramRangesHob = GET_GUID_HOB_DATA (GuidHob);
  if ((MmramRangesHob == NULL) ||
      (MmramRangesHob->NumberOfMmReservedRegions < MMRAM_DESC_MIN_COUNT))
  {
    Status = EFI_NOT_FOUND;
    DEBUG ((DEBUG_ERROR, "Error: Failed to get shared comm buffer ...\n"));
    goto finish;
  }

  mSCommBuffer = &MmramRangesHob->Descriptor[MMRAM_DESC_IDX_SECURE_SHARED_BUFFER];

  //
  // Find out cpu driver entry point used in DelegatedEventLoop
  // to handle MMI request.
  //
  Status = gMmCoreMmst.MmLocateProtocol (
                         &gEdkiiPiMmCpuDriverEpProtocolGuid,
                         NULL,
                         (VOID **)&PiMmCpuDriverEpProtocol
                         );
  if (EFI_ERROR (Status)) {
    goto finish;
  }

  CpuDriverEntryPoint = PiMmCpuDriverEpProtocol->PiMmCpuDriverEntryPoint;

  DEBUG ((
    DEBUG_INFO,
    "Shared Cpu Driver EP %p\n",
    CpuDriverEntryPoint
    ));

  if (CommProtocol == CommProtocolFfa) {
    Status = gMmCoreMmst.MmAllocatePool (
                           EfiRuntimeServicesData,
                           sizeof (MISC_MM_COMMUNICATE_BUFFER),
                           (VOID **)&mMiscMmCommunicateBuffer
                           );
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_ERROR,
        "Error: Failed to allocate misc mm communication buffer...\n"
        ));
      goto finish;
    }
  }

finish:
  //
  // Only drive the LFA restore path when MM Core init completed; otherwise no
  // LFA_SAVE_RESTORE_PROTOCOL producers will have been dispatched and the call
  // would be a contract-violating no-op.
  //
  if (!EFI_ERROR (Status)) {
    StatefulRebootHandler ((UINT8)Arg3);
  }

  ReturnInitStatusToSpmc (CommProtocol, Status, &EventCompleteSvcArgs);

  // Call DelegateEventLoop(), this function never returns.
  DelegatedEventLoop (CommProtocol, CpuDriverEntryPoint, &EventCompleteSvcArgs);
}
