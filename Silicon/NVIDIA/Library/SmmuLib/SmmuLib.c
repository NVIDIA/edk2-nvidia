/** @file

  This driver implements supporting functions for SMMU client driver

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <PiDxe.h>
#include <Library/DebugLib.h>
#include <Library/BaseLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/FloorSweepingLib.h>
#include <Library/SmmuLib.h>
#include <Library/DevicePathLib.h>
#include <Library/UefiLib.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/FdtLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Protocol/PciRootBridgeConfigurationIo.h>
#include <Protocol/PciIo.h>
#include <Protocol/DevicePath.h>

#define UEFI_FW_DTB_PATH              "/firmware/uefi"
#define MAX_CACHED_BYPASS_INFO_COUNT  64

typedef struct {
  EFI_HANDLE    Handle;
  BOOLEAN       BypassNeeded;
} BYPASS_INFO;

STATIC UINT16       *mBypassVendorIds;
STATIC UINT32       mBypassVendorIdCount;
STATIC BYPASS_INFO  mBypassInfo[MAX_CACHED_BYPASS_INFO_COUNT];
STATIC UINT32       mBypassInfoCount = 0;
STATIC BOOLEAN      mBypassInfoCacheFullLogged;
STATIC BOOLEAN      mBypassVendorIdsInitialized;
STATIC BOOLEAN      mBypassVendorIdsAllocFailureLogged;
STATIC BOOLEAN      mBypassVendorIdsDtbErrorLogged;
STATIC BOOLEAN      mBypassVendorIdsPropertyErrorLogged;

STATIC
EFI_STATUS
AllocateZeroPoolArray (
  IN  UINT32  Count,
  IN  UINTN   ElementSize,
  OUT VOID    **Buffer
  )
{
  UINTN  AllocationSize;

  if ((Buffer == NULL) || (ElementSize == 0)) {
    return EFI_INVALID_PARAMETER;
  }

  *Buffer = NULL;

  if ((UINTN)Count > (MAX_UINTN / ElementSize)) {
    return EFI_OUT_OF_RESOURCES;
  }

  AllocationSize = (UINTN)Count * ElementSize;
  if (AllocationSize == 0) {
    return EFI_SUCCESS;
  }

  *Buffer = AllocateZeroPool (AllocationSize);
  if (*Buffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
InitBypassVendorIdFromDtb (
  VOID
  )
{
  EFI_STATUS  Status;
  INT32       NodeOffset;
  CONST VOID  *PropertyData;
  UINT32      PropertySize;
  UINT32      Index;
  UINT32      Value;
  UINT16      *VendorIds;
  UINT32      VendorIdCount;

  NodeOffset = -1;

  if (mBypassVendorIdsInitialized) {
    return EFI_SUCCESS;
  }

  // Get vendor IDs from DTB
  Status = DeviceTreeGetNodeByPath (UEFI_FW_DTB_PATH, &NodeOffset);
  if (Status == EFI_NOT_FOUND) {
    mBypassVendorIdsInitialized = TRUE;
    Status                      = EFI_SUCCESS;
    goto Exit;
  } else if (EFI_ERROR (Status)) {
    if (!mBypassVendorIdsDtbErrorLogged) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to read bypass vendor ID from DTB. Got %r trying to check for %a; will retry on next call\n", __FUNCTION__, Status, UEFI_FW_DTB_PATH));
      mBypassVendorIdsDtbErrorLogged = TRUE;
    }

    Status = EFI_SUCCESS;
    goto Exit;
  } else if (NodeOffset >= 0) {
    Status = DeviceTreeGetNodeProperty (NodeOffset, "skip-smmu-vid", &PropertyData, &PropertySize);
    if (Status == EFI_NOT_FOUND) {
      DEBUG ((DEBUG_INFO, "%a: skip-smmu-vid not found: %r; SMMU bypass lookup disabled\n", __FUNCTION__, Status));
      mBypassVendorIdsInitialized = TRUE;
      Status                      = EFI_SUCCESS;
      goto Exit;
    } else if (EFI_ERROR (Status)) {
      if (!mBypassVendorIdsPropertyErrorLogged) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to read skip-smmu-vid property: %r; will retry on next call\n", __FUNCTION__, Status));
        mBypassVendorIdsPropertyErrorLogged = TRUE;
      }

      Status = EFI_SUCCESS;
      goto Exit;
    }

    if ((PropertyData == NULL) ||
        (PropertySize == 0) ||
        ((PropertySize % sizeof (UINT32)) != 0))
    {
      DEBUG ((DEBUG_ERROR, "%a: skip-smmu-vid size %u is not a valid cell array\n", __FUNCTION__, PropertySize));
      mBypassVendorIdsInitialized = TRUE;
      Status                      = EFI_SUCCESS;
      goto Exit;
    }

    Status = AllocateZeroPoolArray (
               PropertySize / sizeof (UINT32),
               sizeof (*VendorIds),
               (VOID **)&VendorIds
               );
    if (EFI_ERROR (Status)) {
      if (!mBypassVendorIdsAllocFailureLogged) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to allocate skip-smmu-vid cache: %r; will retry on next call\n", __FUNCTION__, Status));
        mBypassVendorIdsAllocFailureLogged = TRUE;
      }

      goto Exit;
    }

    mBypassVendorIdsAllocFailureLogged  = FALSE;
    mBypassVendorIdsDtbErrorLogged      = FALSE;
    mBypassVendorIdsPropertyErrorLogged = FALSE;

    VendorIdCount = 0;
    for (Index = 0; Index < (PropertySize / sizeof (UINT32)); Index++) {
      Value = Fdt32ToCpu (ReadUnaligned32 ((CONST UINT32 *)((CONST UINT8 *)PropertyData + (Index * sizeof (UINT32)))));
      if (Value > MAX_UINT16) {
        DEBUG ((
          DEBUG_ERROR,
          "%a: skip-smmu-vid[%u] value 0x%x exceeds UINT16 range, ignoring\n",
          __FUNCTION__,
          Index,
          Value
          ));
        continue;
      }

      if (Value == 0) {
        continue;
      }

      VendorIds[VendorIdCount++] = (UINT16)Value;
    }

    if (VendorIdCount == 0) {
      DEBUG ((DEBUG_INFO, "%a: skip-smmu-vid has no valid vendor IDs; SMMU bypass lookup disabled\n", __FUNCTION__));
      FreePool (VendorIds);
      mBypassVendorIdsInitialized = TRUE;
      Status                      = EFI_SUCCESS;
      goto Exit;
    }

    mBypassVendorIds            = VendorIds;
    mBypassVendorIdCount        = VendorIdCount;
    mBypassVendorIdsInitialized = TRUE;
    Status                      = EFI_SUCCESS;

    DEBUG ((DEBUG_INFO, "%a: Found %u bypass vendor ID(s) in skip-smmu-vid\n", __FUNCTION__, mBypassVendorIdCount));
    for (Index = 0; Index < mBypassVendorIdCount; Index++) {
      DEBUG ((DEBUG_INFO, "%a: Bypass vendor ID[%u] = 0x%04x\n", __FUNCTION__, Index, mBypassVendorIds[Index]));
    }
  }

Exit:
  return Status;
}

STATIC
BOOLEAN
IsBypassVendorId (
  IN UINT16  VendorId
  )
{
  UINT32  Index;

  for (Index = 0; Index < mBypassVendorIdCount; Index++) {
    if (VendorId == mBypassVendorIds[Index]) {
      return TRUE;
    }
  }

  return FALSE;
}

STATIC
BOOLEAN
CheckForBypassVendorId (
  IN EFI_HANDLE  Handle
  )
{
  EFI_STATUS                Status;
  EFI_DEVICE_PATH_PROTOCOL  *DevicePath;
  EFI_DEVICE_PATH_PROTOCOL  *TempDevicePath;
  EFI_DEVICE_PATH_PROTOCOL  *SubPath;
  EFI_DEVICE_PATH_PROTOCOL  *SubPathTrack;
  EFI_DEVICE_PATH_PROTOCOL  *EndNode;
  EFI_HANDLE                CurrentHandle;
  EFI_PCI_IO_PROTOCOL       *PciIo;
  UINT16                    VendorId;
  BOOLEAN                   BypassNeeded;
  UINTN                     Size;
  UINT32                    Idx;

  for (Idx = 0; Idx < mBypassInfoCount; Idx++) {
    if (mBypassInfo[Idx].Handle == Handle) {
      return mBypassInfo[Idx].BypassNeeded;
    }
  }

  BypassNeeded = FALSE;
  DevicePath   = NULL;
  SubPath      = NULL;

  Status = gBS->HandleProtocol (
                  Handle,
                  &gEfiDevicePathProtocolGuid,
                  (VOID **)&DevicePath
                  );
  if (EFI_ERROR (Status)) {
    return FALSE;
  }

  TempDevicePath = DevicePath;

  while (!IsDevicePathEnd (TempDevicePath)) {
    Size = (UINTN)NextDevicePathNode (TempDevicePath) - (UINTN)DevicePath;

    SubPath = AllocateCopyPool (Size + END_DEVICE_PATH_LENGTH, DevicePath);
    if (SubPath == NULL) {
      break;
    }

    EndNode = (EFI_DEVICE_PATH_PROTOCOL *)((UINTN)SubPath + Size);
    SetDevicePathEndNode (EndNode);

    SubPathTrack = SubPath;
    Status       = gBS->LocateDevicePath (
                          &gEfiPciIoProtocolGuid,
                          &SubPathTrack,
                          &CurrentHandle
                          );

    if (!EFI_ERROR (Status)) {
      Status = gBS->HandleProtocol (
                      CurrentHandle,
                      &gEfiPciIoProtocolGuid,
                      (VOID **)&PciIo
                      );
      if (!EFI_ERROR (Status)) {
        Status = PciIo->Pci.Read (
                              PciIo,
                              EfiPciIoWidthUint16,
                              0,
                              1,
                              &VendorId
                              );
        if (!EFI_ERROR (Status)) {
          if (IsBypassVendorId (VendorId)) {
            BypassNeeded = TRUE;
            FreePool (SubPath);
            SubPath = NULL;
            break;
          }
        }
      }
    }

    FreePool (SubPath);
    SubPath        = NULL;
    TempDevicePath = NextDevicePathNode (TempDevicePath);
  }

  if (mBypassInfoCount >= ARRAY_SIZE (mBypassInfo)) {
    if (!mBypassInfoCacheFullLogged) {
      DEBUG ((DEBUG_WARN, "%a: Bypass info cache full (%u entries), returning uncached results\n", __FUNCTION__, mBypassInfoCount));
      mBypassInfoCacheFullLogged = TRUE;
    }

    return BypassNeeded;
  }

  DEBUG ((
    DEBUG_INFO,
    "%a: Caching bypass info Handle %p BypassNeeded %d\n",
    __FUNCTION__,
    Handle,
    (UINTN)BypassNeeded
    ));
  mBypassInfo[mBypassInfoCount].Handle       = Handle;
  mBypassInfo[mBypassInfoCount].BypassNeeded = BypassNeeded;
  mBypassInfoCount++;

  return BypassNeeded;
}

/**
  Convert the PciHandle to SourceId.
**/
EFI_STATUS
EFIAPI
GetSourceIdFromPciHandle (
  IN EFI_HANDLE                 PciHandle,
  OUT SOURCE_ID                 *SourceId,
  OUT SMMU_V3_TRANSLATION_MODE  *TranslationMode
  )
{
  EFI_STATUS           Status;
  EFI_PCI_IO_PROTOCOL  *PciIo;
  UINTN                Segment;
  UINTN                Bus;
  UINTN                Device;
  UINTN                Function;
  UINT32               SmmuV3pHandle;
  UINT16               Rid;
  UINT32               StreamId;
  UINT32               StreamIdBase;
  EFI_HANDLE           *Handles = NULL;
  UINTN                NumberOfHandles;
  UINTN                HandleIdx;

  if ((PciHandle       == NULL) ||
      (SourceId        == NULL) ||
      (TranslationMode == NULL))
  {
    return EFI_INVALID_PARAMETER;
  }

  SmmuV3pHandle    = 0;
  StreamId         = 0;
  *TranslationMode = SMMU_V3_TRANSLATE;

  Status = gBS->HandleProtocol (
                  PciHandle,
                  &gEfiPciIoProtocolGuid,
                  (VOID **)&PciIo
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a Cannot locate Pci IO protocol ", __FUNCTION__));
    goto CleanupAndReturn;
  }

  Status = PciIo->GetLocation (
                    PciIo,
                    &Segment,
                    &Bus,
                    &Device,
                    &Function
                    );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a Cannot find Segment and BDF ", __FUNCTION__));
    goto CleanupAndReturn;
  }

  DEBUG ((
    DEBUG_VERBOSE,
    "%a: Device Info - Segment: %02x Bus: 0x%02x Device: 0x%02x Function: 0x%02x\n",
    __FUNCTION__,
    Segment,
    Bus,
    Device,
    Function
    ));

  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid,
                  NULL,
                  &NumberOfHandles,
                  &Handles
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to locate root bridge protocols, %r.\r\n", __FUNCTION__, NumberOfHandles));
    goto CleanupAndReturn;
  }

  for (HandleIdx = 0; HandleIdx < NumberOfHandles; HandleIdx++) {
    NVIDIA_PCI_ROOT_BRIDGE_CONFIGURATION_IO_PROTOCOL  *PciRbCfg = NULL;
    Status = gBS->HandleProtocol (
                    Handles[HandleIdx],
                    &gNVIDIAPciRootBridgeConfigurationIoProtocolGuid,
                    (VOID **)&PciRbCfg
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((
        DEBUG_ERROR,
        "%a: Failed to get protocol for handle %p, %r.\r\n",
        __FUNCTION__,
        Handles[HandleIdx],
        Status
        ));
      goto CleanupAndReturn;
    }

    // now compare the segment Id of each handle
    if (PciRbCfg->SegmentNumber == Segment) {
      // Extract the SmmuV3pHandle of this same matched PciRbprotocol
      SmmuV3pHandle = PciRbCfg->SmmuV3pHandle;
      DEBUG ((DEBUG_VERBOSE, "%a:SmmuV3pHandle = 0x%X\r\n", __FUNCTION__, SmmuV3pHandle));

      // a RID is formatted such that:
      // Bits [15:8] are the Bus number.
      // Bits [7:3] are the Device number.
      // Bits [2:0] are the Function number.
      Rid = (UINT16)((Bus << 8) | (Device << 3) | Function);

      StreamIdBase = PciRbCfg->StreamIdBase;
      StreamId     =  StreamIdBase + Rid;
      break;
    }
  }

  if (HandleIdx == NumberOfHandles) {
    DEBUG ((DEBUG_ERROR, "%a: PCI Handle not found for Segment number %lu\r\n", __FUNCTION__, Segment));
    Status = EFI_NOT_FOUND;
    goto CleanupAndReturn;
  }

  SourceId->StreamId      = StreamId;
  SourceId->SmmuV3pHandle = SmmuV3pHandle;

  if (TegraGetPlatform () == TEGRA_PLATFORM_SILICON) {
    if (!mBypassVendorIdsInitialized) {
      Status = InitBypassVendorIdFromDtb ();
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_WARN, "%a: Failed to initialize bypass vendor IDs: %r; using translate mode\n", __FUNCTION__, Status));
        Status = EFI_SUCCESS;
      }
    }

    if (mBypassVendorIdCount == 0) {
      // No bypass vendor ID in DTB, use translate mode
      *TranslationMode = SMMU_V3_TRANSLATE;
      DEBUG ((DEBUG_VERBOSE, "%a: Setting TRANSLATE mode (no bypass VID in DTB)\n", __FUNCTION__));
    } else if (CheckForBypassVendorId (PciHandle)) {
      // Found matching vendor ID, use bypass mode
      *TranslationMode = SMMU_V3_BYPASS;
      DEBUG ((DEBUG_VERBOSE, "%a: Setting BYPASS mode due to skip-smmu-vid match\n", __FUNCTION__));
    } else {
      // No match found, use translate mode
      *TranslationMode = SMMU_V3_TRANSLATE;
      DEBUG ((DEBUG_VERBOSE, "%a: Setting TRANSLATE mode\n", __FUNCTION__));
    }
  }

CleanupAndReturn:
  if (Handles != NULL) {
    gBS->FreePool (Handles);
  }

  return Status;
}

EFI_STATUS
EFIAPI
SmmuLibConstructor (
  VOID
  )
{
  (VOID)InitBypassVendorIdFromDtb ();
  return EFI_SUCCESS;
}
