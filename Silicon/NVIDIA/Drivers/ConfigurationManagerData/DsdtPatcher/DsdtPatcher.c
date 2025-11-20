/** @file
  Patches to the DSDT

  SPDX-FileCopyrightText: Copyright (c) 2019-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  Copyright (c) 2017 - 2018, ARM Limited. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "DsdtPatcher.h"
#include "../ConfigurationManagerDataRepoLib.h"

#include <Library/UefiLib.h>
#include <Library/ConfigurationManagerDataLib.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/NVIDIADebugLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/DtPlatformDtbLoaderLib.h>
#include <Library/FdtLib.h>

#include <Protocol/RasNsCommPcieDpcDataProtocol.h>

STATIC
EFI_STATUS
EFIAPI
UpdateGedInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  );

/** patch PLAT data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdatePlatInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol,
  IN TEGRA_PLATFORM_TYPE        PlatformType
  )
{
  EFI_STATUS            Status;
  NVIDIA_AML_NODE_INFO  AcpiNodeInfo;

  Status = PatchProtocol->FindNode (PatchProtocol, ACPI_PLAT_INFO, &AcpiNodeInfo);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PLAT node is not found for patching %a - %r\r\n", __FUNCTION__, ACPI_PLAT_INFO, Status));
    goto ErrorExit;
  }

  Status = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &PlatformType, AcpiNodeInfo.Size);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\r\n", __FUNCTION__, ACPI_PLAT_INFO, Status));
  }

ErrorExit:
  return (Status == EFI_NOT_FOUND) ? EFI_SUCCESS : Status;
}

/** patch MODS data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdateModsInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  )
{
  EFI_STATUS            Status;
  NVIDIA_AML_NODE_INFO  AcpiNodeInfo;
  UINT32                Mods;
  INT32                 NodeOffset;

  // Check DTB for enable-mods-mode property
  Mods   = 0;
  Status = DeviceTreeGetNodeByPath ("/firmware/uefi", &NodeOffset);
  if (Status == EFI_NOT_FOUND) {
    DEBUG ((DEBUG_VERBOSE, "%a: /firmware/uefi node not found\r\n", __FUNCTION__));
  } else if (!EFI_ERROR (Status)) {
    Status = DeviceTreeGetNodeProperty (NodeOffset, "enable-mods-mode", NULL, NULL);
    if (Status == EFI_SUCCESS) {
      // Property exists, enable MODS
      Mods = 1;
      DEBUG ((DEBUG_INFO, "%a: enable-mods-mode property found, MODS enabled\r\n", __FUNCTION__));
    }
  }

  Status = PatchProtocol->FindNode (PatchProtocol, ACPI_MODS_INFO, &AcpiNodeInfo);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: MODS node is not found for patching %a - %r\r\n", __FUNCTION__, ACPI_MODS_INFO, Status));
    goto ErrorExit;
  }

  Status = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &Mods, AcpiNodeInfo.Size);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\r\n", __FUNCTION__, ACPI_MODS_INFO, Status));
  }

ErrorExit:
  return (Status == EFI_NOT_FOUND) ? EFI_SUCCESS : Status;
}

/** patch PBTN data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdatePwrBtnInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  )
{
  EFI_STATUS            Status;
  NVIDIA_AML_NODE_INFO  AcpiNodeInfo;
  UINT8                 PowerButtonPolicy;
  VOID                  *DeviceTreeBase;
  UINTN                 DeviceTreeSize;
  INT32                 NodeOffset;
  CONST VOID            *Property;
  INT32                 Length;

  PowerButtonPolicy = 0x00;
  DeviceTreeBase    = NULL;
  DeviceTreeSize    = 0;
  Property          = NULL;
  Length            = 0;

  //
  // Get acpi-power-button-policy setting from Dtb
  //
  Status = DtPlatformLoadDtb (&DeviceTreeBase, &DeviceTreeSize);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to load device tree: %r\n", __FUNCTION__, Status));
    return EFI_DEVICE_ERROR;
  }

  NodeOffset = FdtPathOffset (DeviceTreeBase, UEFI_FDT_NODE_STR);
  if (NodeOffset < 0) {
    DEBUG ((DEBUG_INFO, "%a: Device tree node for %a not found.\n", __FUNCTION__, UEFI_FDT_NODE_STR));
    return EFI_SUCCESS;
  }

  Property = FdtGetProp (DeviceTreeBase, NodeOffset, PWR_BTN_FDT_STR, &Length);
  if ((Property == NULL) || (Length == 0)) {
    DEBUG ((DEBUG_INFO, "%a: Device tree node for %a not found.\n", __FUNCTION__, PWR_BTN_FDT_STR));
    return EFI_SUCCESS;
  }

  //
  // 0x00: ACPI graceful shutdown support
  // 0x01: ACPI power button support
  //
  PowerButtonPolicy = (UINT8)SwapBytes32 (*(CONST UINT32 *)Property);
  DEBUG ((DEBUG_INFO, "%a: %a/%a= 0x%x\n", __FUNCTION__, UEFI_FDT_NODE_STR, PWR_BTN_FDT_STR, PowerButtonPolicy));

  Status = PatchProtocol->FindNode (PatchProtocol, ACPI_PWR_BTN_INFO, &AcpiNodeInfo);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PBTN node is not found for patching %a - %r\n", __FUNCTION__, ACPI_PWR_BTN_INFO, Status));
    return EFI_NOT_FOUND;
  }

  Status = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &PowerButtonPolicy, AcpiNodeInfo.Size);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\n", __FUNCTION__, ACPI_PLAT_INFO, Status));
  }

  return Status;
}

/**
  Required gNVIDIARasNsCommPcieDpcDataProtocolGuid install
  event notify callback for DSDT GED data patch.

  @param[in]   Event                  Event structure
  @param[in]   Context                Notification context

**/
VOID
EFIAPI
OnRequiredProtocolReady (
  IN  EFI_EVENT  Event,
  IN  VOID       *Context
  )
{
  gBS->CloseEvent (Event);
  UpdateGedInfo ((NVIDIA_AML_PATCH_PROTOCOL *)Context);
}

/** patch GED data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdateGedInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  )
{
  EFI_STATUS                  Status;
  NVIDIA_AML_NODE_INFO        AcpiNodeInfo;
  RAS_PCIE_DPC_COMM_BUF_INFO  *DpcCommBuf = NULL;
  VOID                        *Registration;

  Status = gBS->LocateProtocol (
                  &gNVIDIARasNsCommPcieDpcDataProtocolGuid,
                  NULL,
                  (VOID **)&DpcCommBuf
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((
      DEBUG_ERROR,
      "%a: Couldn't get gNVIDIARasNsCommPcieDpcDataProtocolGuid protocol: %r\n",
      __FUNCTION__,
      Status
      ));
    if (Status == EFI_NOT_FOUND) {
      Status = EfiNamedEventListen (
                 &gNVIDIARasNsCommPcieDpcDataProtocolGuid,
                 TPL_NOTIFY,
                 OnRequiredProtocolReady,
                 PatchProtocol,
                 &Registration
                 );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Failed to initialize event for gNVIDIARasNsCommPcieDpcDataProtocolGuid\n", __FUNCTION__));
      }
    }
  }

  if (DpcCommBuf == NULL) {
    // Protocol installed NULL interface. Skip using it.
    return EFI_SUCCESS;
  }

  Status = PatchProtocol->FindNode (PatchProtocol, ACPI_GED1_SMR1, &AcpiNodeInfo);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: GED node is not found for patching %a - %r\r\n", __FUNCTION__, ACPI_GED1_SMR1, Status));
    goto ErrorExit;
  }

  Status = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &DpcCommBuf->PcieBase, 8);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\r\n", __FUNCTION__, ACPI_GED1_SMR1, Status));
  }

ErrorExit:
  return (Status == EFI_NOT_FOUND) ? EFI_SUCCESS : Status;
}

STATIC CONST CHAR8  *QspiCompatibleInfo[] = {
  "nvidia,tegra186-qspi",
  NULL
};

/** patch QSPI1 data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdateQspiInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  )
{
  EFI_STATUS            Status;
  INT32                 NodeOffset;
  NVIDIA_AML_NODE_INFO  AcpiNodeInfo;
  UINT8                 QspiStatus;

  NodeOffset = -1;
  Status     = DeviceTreeGetNextCompatibleNode (QspiCompatibleInfo, &NodeOffset);
  while (EFI_SUCCESS == Status) {
    Status = DeviceTreeGetNodeProperty (NodeOffset, "nvidia,secure-qspi-controller", NULL, NULL);
    if (Status == EFI_NOT_FOUND) {
      Status = PatchProtocol->FindNode (PatchProtocol, ACPI_QSPI1_STA, &AcpiNodeInfo);
      if (EFI_ERROR (Status)) {
        goto ErrorExit;
      }

      if (AcpiNodeInfo.Size > sizeof (QspiStatus)) {
        Status = EFI_DEVICE_ERROR;
        goto ErrorExit;
      }

      QspiStatus = 0xF;
      Status     = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &QspiStatus, sizeof (QspiStatus));
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\r\n", __FUNCTION__, ACPI_QSPI1_STA, Status));
      }
    }

    Status = DeviceTreeGetNextCompatibleNode (QspiCompatibleInfo, &NodeOffset);
  }

ErrorExit:
  return (Status == EFI_NOT_FOUND) ? EFI_SUCCESS : Status;
}

STATIC CONST CHAR8  *I2CCompatibleInfo[] = {
  "nvidia,tegra234-i2c",
  NULL
};

/** patch I2C3 and SSIF data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdateSSIFInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  )
{
  EFI_STATUS            Status;
  INT32                 NodeOffset;
  INT32                 SubNodeOffset;
  NVIDIA_AML_NODE_INFO  AcpiNodeInfo;
  UINT8                 I2CStatus;
  UINT8                 SSIFStatus;

  NodeOffset = -1;
  Status     = DeviceTreeGetNextCompatibleNode (I2CCompatibleInfo, &NodeOffset);
  while (EFI_SUCCESS == Status) {
    Status = DeviceTreeGetNamedSubnode ("bmc-ssif", NodeOffset, &SubNodeOffset);
    if (!EFI_ERROR (Status)) {
      /* Update I2C3 Status */
      Status = PatchProtocol->FindNode (PatchProtocol, ACPI_I2C3_STA, &AcpiNodeInfo);
      if (EFI_ERROR (Status)) {
        goto ErrorExit;
      }

      if (AcpiNodeInfo.Size > sizeof (I2CStatus)) {
        Status = EFI_DEVICE_ERROR;
        goto ErrorExit;
      }

      I2CStatus = 0xF;
      Status    = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &I2CStatus, sizeof (I2CStatus));
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\r\n", __FUNCTION__, ACPI_I2C3_STA, Status));
        goto ErrorExit;
      }

      /* Update SSIF Status */
      Status = PatchProtocol->FindNode (PatchProtocol, ACPI_SSIF_STA, &AcpiNodeInfo);
      if (EFI_ERROR (Status)) {
        goto ErrorExit;
      }

      if (AcpiNodeInfo.Size > sizeof (SSIFStatus)) {
        Status = EFI_DEVICE_ERROR;
        goto ErrorExit;
      }

      SSIFStatus = 0xF;
      Status     = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &SSIFStatus, sizeof (SSIFStatus));
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\r\n", __FUNCTION__, ACPI_SSIF_STA, Status));
      }
    }

    Status = DeviceTreeGetNextCompatibleNode (I2CCompatibleInfo, &NodeOffset);
  }

ErrorExit:
  return (Status == EFI_NOT_FOUND) ? EFI_SUCCESS : Status;
}

/** patch SSBU data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdateSSIFBusInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  )
{
  EFI_STATUS            Status;
  INT32                 NodeOffset;
  INT32                 SubNodeOffset;
  NVIDIA_AML_NODE_INFO  AcpiNodeInfo;
  UINT32                HwInstanceId;

  NodeOffset = -1;
  Status     = DeviceTreeGetNextCompatibleNode (I2CCompatibleInfo, &NodeOffset);
  while (EFI_SUCCESS == Status) {
    Status = DeviceTreeGetNamedSubnode ("bmc-ssif", NodeOffset, &SubNodeOffset);
    if (!EFI_ERROR (Status)) {
      Status = DeviceTreeNodeIsEnabled (SubNodeOffset);
      if (!EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: node is enabled\n", __FUNCTION__));
        Status = DeviceTreeGetNodePropertyValue32 (
                   NodeOffset,
                   "nvidia,hw-instance-id",
                   &HwInstanceId
                   );
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: nvidia,hw-instance-id not found: %r\n", __FUNCTION__, Status));
          HwInstanceId = 0xFF;
        }

        Status = PatchProtocol->FindNode (PatchProtocol, ACPI_SSBU_INFO, &AcpiNodeInfo);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: SSBU node is not found for patching %a - %r\n", __FUNCTION__, ACPI_SSBU_INFO, Status));
          goto ErrorExit;
        }

        Status = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &HwInstanceId, AcpiNodeInfo.Size);
        if (EFI_ERROR (Status)) {
          DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\n", __FUNCTION__, ACPI_SSBU_INFO, Status));
          goto ErrorExit;
        }
      }
    }

    Status = DeviceTreeGetNextCompatibleNode (I2CCompatibleInfo, &NodeOffset);
  }

ErrorExit:
  return (Status == EFI_NOT_FOUND) ? EFI_SUCCESS : Status;
}

STATIC CONST CHAR8  *BpmpIpcCompatibleInfo[] = {
  "nvidia,tegra264-bpmp-shmem",
  NULL
};

STATIC CHAR8  *BpmpIpcResources[] = {
  ACPI_MRQ0_TX,
  ACPI_MRQ0_RX,
};

/** patch MRQ0 BPMP IPC TX/RX resource data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdateBpmpIpcInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  )
{
  EFI_STATUS                               Status;
  INT32                                    NodeOffset;
  NVIDIA_AML_NODE_INFO                     AcpiNodeInfo;
  EFI_ACPI_QWORD_ADDRESS_SPACE_DESCRIPTOR  Descriptor;
  NVIDIA_DEVICE_TREE_REGISTER_DATA         RegisterData;
  UINT32                                   NumRegisters;
  UINT64                                   BpmpShmemBase;
  UINTN                                    Index;

  NodeOffset = -1;
  Status     = DeviceTreeGetNextCompatibleNode (BpmpIpcCompatibleInfo, &NodeOffset);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_INFO, "%a: no compat DTB node: %r\n", __FUNCTION__, Status));
    if (Status == EFI_NOT_FOUND) {
      return EFI_SUCCESS;
    }

    goto ErrorExit;
  }

  NumRegisters = 1;
  Status       = DeviceTreeGetRegisters (NodeOffset, &RegisterData, &NumRegisters);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: get registers failed: %r\n", __FUNCTION__, Status));
    goto ErrorExit;
  }

  BpmpShmemBase = RegisterData.BaseAddress;

  for (Index = 0; Index < ARRAY_SIZE (BpmpIpcResources); Index++) {
    Status = PatchProtocol->FindNode (PatchProtocol, BpmpIpcResources[Index], &AcpiNodeInfo);
    if (EFI_ERROR (Status)) {
      if ((Index == 0) && (Status == EFI_NOT_FOUND)) {
        DEBUG ((DEBUG_INFO, "%a: %a not found, skipping\n", __FUNCTION__, BpmpIpcResources[Index]));
        return EFI_SUCCESS;
      }

      DEBUG ((DEBUG_ERROR, "%a: finding %a failed: %r\n", __FUNCTION__, BpmpIpcResources[Index], Status));
      goto ErrorExit;
    }

    Status = PatchProtocol->GetNodeData (PatchProtocol, &AcpiNodeInfo, &Descriptor, sizeof (Descriptor));
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: %a get data failed: %r\n", __FUNCTION__, BpmpIpcResources[Index], Status));
      goto ErrorExit;
    }

    DEBUG ((DEBUG_INFO, "%a: %a min/max=0x%llx/0x%llx: %r\n", __FUNCTION__, BpmpIpcResources[Index], Descriptor.AddrRangeMin, Descriptor.AddrRangeMax, Status));

    Descriptor.AddrRangeMin += BpmpShmemBase;
    Descriptor.AddrRangeMax += BpmpShmemBase;

    DEBUG ((DEBUG_INFO, "%a: setting %a min/max to 0x%llx/0x%llx\n", __FUNCTION__, BpmpIpcResources[Index], Descriptor.AddrRangeMin, Descriptor.AddrRangeMax));

    Status = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &Descriptor, sizeof (Descriptor));
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: %a set data failed: %r\n", __FUNCTION__, BpmpIpcResources[Index], Status));
      goto ErrorExit;
    }
  }

ErrorExit:
  return Status;
}

/** patch EEPROMs data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdateEepromInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  )
{
  EFI_STATUS            Status;
  INT32                 NodeOffset;
  INT32                 SubNodeOffset;
  NVIDIA_AML_NODE_INFO  AcpiNodeInfo;
  UINT8                 I2CStatus;
  UINT8                 EepromStatus;
  CONST CHAR8           *StatusString;

  NodeOffset = -1;
  Status     = DeviceTreeGetNextCompatibleNode (I2CCompatibleInfo, &NodeOffset);
  while (EFI_SUCCESS == Status) {
    Status = DeviceTreeGetNamedSubnode (
               "eeprom1",
               NodeOffset,
               &SubNodeOffset
               );
    if (!EFI_ERROR (Status)) {
      Status = DeviceTreeGetNodeProperty (
                 NodeOffset,
                 "status",
                 (CONST VOID **)&StatusString,
                 NULL
                 );
      if (!EFI_ERROR (Status) && (AsciiStrCmp (StatusString, "okay") == 0)) {
        // Find EEP1 node
        Status = PatchProtocol->FindNode (PatchProtocol, ACPI_EEP1_STA, &AcpiNodeInfo);
        if (!EFI_ERROR (Status) && (AcpiNodeInfo.Size == sizeof (EepromStatus))) {
          // Set EEP1 Status
          EepromStatus = 0xF;
          Status       = PatchProtocol->SetNodeData (
                                          PatchProtocol,
                                          &AcpiNodeInfo,
                                          &EepromStatus,
                                          sizeof (EepromStatus
                                                  )
                                          );
          if (EFI_ERROR (Status)) {
            DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\n", __FUNCTION__, ACPI_EEP1_STA, Status));
          }
        } else {
          DEBUG ((DEBUG_ERROR, "%a: Cannot find %a\n", __FUNCTION__, ACPI_EEP1_STA));
        }
      }
    }

    Status = DeviceTreeGetNamedSubnode (
               "eeprom2",
               NodeOffset,
               &SubNodeOffset
               );
    if (!EFI_ERROR (Status)) {
      Status = DeviceTreeGetNodeProperty (
                 NodeOffset,
                 "status",
                 (CONST VOID **)&StatusString,
                 NULL
                 );
      if (!EFI_ERROR (Status) && (AsciiStrCmp (StatusString, "okay") == 0)) {
        // Find I2CB node
        Status = PatchProtocol->FindNode (PatchProtocol, ACPI_I2CB_STA, &AcpiNodeInfo);
        if (!EFI_ERROR (Status) && (AcpiNodeInfo.Size == sizeof (I2CStatus))) {
          // Set I2CB Status
          I2CStatus = 0xF;
          Status    = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &I2CStatus, sizeof (I2CStatus));
          if (!EFI_ERROR (Status)) {
            // Find EEP2 node
            Status = PatchProtocol->FindNode (PatchProtocol, ACPI_EEP2_STA, &AcpiNodeInfo);
            if (!EFI_ERROR (Status) && (AcpiNodeInfo.Size == sizeof (EepromStatus))) {
              // Set EEP2 Status
              EepromStatus = 0xF;
              Status       = PatchProtocol->SetNodeData (
                                              PatchProtocol,
                                              &AcpiNodeInfo,
                                              &EepromStatus,
                                              sizeof (EepromStatus
                                                      )
                                              );
              if (EFI_ERROR (Status)) {
                DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\n", __FUNCTION__, ACPI_EEP2_STA, Status));
              }
            } else {
              DEBUG ((DEBUG_ERROR, "%a: Cannot find %a\n", __FUNCTION__, ACPI_EEP2_STA));
            }
          } else {
            DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\n", __FUNCTION__, ACPI_I2CB_STA, Status));
          }
        } else {
          DEBUG ((DEBUG_ERROR, "%a: Cannot find %a\n", __FUNCTION__, ACPI_I2CB_STA));
        }
      }
    }

    Status = DeviceTreeGetNextCompatibleNode (I2CCompatibleInfo, &NodeOffset);
  }

  return EFI_SUCCESS;
}

/** patch DPLL Clock data in DSDT.

  @retval EFI_SUCCESS   Success

**/
STATIC
EFI_STATUS
EFIAPI
UpdateDpllInfo (
  IN NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol
  )
{
  EFI_STATUS            Status;
  INT32                 NodeOffset;
  INT32                 SubNodeOffset;
  NVIDIA_AML_NODE_INFO  AcpiNodeInfo;
  UINT8                 I2CStatus;
  UINT8                 DpllStatus;
  CONST CHAR8           *StatusString;
  UINT32                PropLen;

  NodeOffset = -1;
  Status     = DeviceTreeGetNextCompatibleNode (I2CCompatibleInfo, &NodeOffset);
  while (EFI_SUCCESS == Status) {
    // Check I2C node status
    PropLen = 0;
    Status  = DeviceTreeGetNodeProperty (
                NodeOffset,
                "status",
                (CONST VOID **)&StatusString,
                &PropLen
                );
    // Per Device Tree spec, a node with NO status property is implicitly enabled
    if ((Status == EFI_NOT_FOUND) ||
        (!EFI_ERROR (Status) && (PropLen > 0) && (AsciiStrCmp (StatusString, "okay") == 0)))
    {
      NVIDIA_DEVICE_TREE_REGISTER_DATA  RegData;
      UINT32                            NumRegs = 1;

      // Check I2C node base address is 0xc240000(I2C2)
      Status = DeviceTreeGetRegisters (NodeOffset, &RegData, &NumRegs);
      if ((!EFI_ERROR (Status)) && (RegData.BaseAddress == 0xc240000ULL)) {
        // Find DPLL node
        Status = DeviceTreeGetNamedSubnode (
                   "dpll",
                   NodeOffset,
                   &SubNodeOffset
                   );
        if (!EFI_ERROR (Status)) {
          // Check DPLL node status
          PropLen = 0;
          Status  = DeviceTreeGetNodeProperty (
                      SubNodeOffset,
                      "status",
                      (CONST VOID **)&StatusString,
                      &PropLen
                      );
          if ((Status == EFI_NOT_FOUND) ||
              (!EFI_ERROR (Status) && (PropLen > 0) && (AsciiStrCmp (StatusString, "okay") == 0)))
          {
            // Update I2C2 Status
            Status = PatchProtocol->FindNode (PatchProtocol, ACPI_I2C2_STA, &AcpiNodeInfo);
            if (EFI_ERROR (Status)) {
              DEBUG ((DEBUG_ERROR, "%a: Find %a failed: %r\r\n", __FUNCTION__, ACPI_I2C2_STA, Status));
              goto ErrorExit;
            }

            if (AcpiNodeInfo.Size != sizeof (I2CStatus)) {
              Status = EFI_DEVICE_ERROR;
              DEBUG ((DEBUG_ERROR, "%a: %a size is not match: %u\r\n", __FUNCTION__, ACPI_I2C2_STA, AcpiNodeInfo.Size));
              goto ErrorExit;
            }

            I2CStatus = 0xF;
            Status    = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &I2CStatus, sizeof (I2CStatus));
            if (EFI_ERROR (Status)) {
              DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\r\n", __FUNCTION__, ACPI_I2C2_STA, Status));
              goto ErrorExit;
            }

            // Update DPLL Status
            Status = PatchProtocol->FindNode (PatchProtocol, ACPI_DPL1_STA, &AcpiNodeInfo);
            if (EFI_ERROR (Status)) {
              DEBUG ((DEBUG_ERROR, "%a: Find %a failed: %r\r\n", __FUNCTION__, ACPI_DPL1_STA, Status));
              goto ErrorExit;
            }

            if (AcpiNodeInfo.Size != sizeof (DpllStatus)) {
              Status = EFI_DEVICE_ERROR;
              DEBUG ((DEBUG_ERROR, "%a: %a size is not match: %u\r\n", __FUNCTION__, ACPI_DPL1_STA, AcpiNodeInfo.Size));
              goto ErrorExit;
            }

            DpllStatus = 0xF;
            Status     = PatchProtocol->SetNodeData (PatchProtocol, &AcpiNodeInfo, &DpllStatus, sizeof (DpllStatus));
            if (EFI_ERROR (Status)) {
              DEBUG ((DEBUG_ERROR, "%a: Error updating %a - %r\r\n", __FUNCTION__, ACPI_DPL1_STA, Status));
              goto ErrorExit;
            }
          }
        }

        // Reture SUCCESS since it only patches on I2C2
        return EFI_SUCCESS;
      }
    }

    Status = DeviceTreeGetNextCompatibleNode (I2CCompatibleInfo, &NodeOffset);
  }

ErrorExit:
  return (Status == EFI_NOT_FOUND) ? EFI_SUCCESS : Status;
}

/** DSDT patcher function.

  The DSDT table is potentially patched with the following information:
    "_SB_.PLAT"
    "_SB_.PBTN"
    "_SB_.GED1.SMR1"
    "_SB_.QSP1._STA"
    "_SB_.I2C2._STA"
    "_SB_.I2C3._STA"
    "_SB_.I2C3.SSIF._STA"
    "_SB_.I2CB._STA"
    "_SB_.I2C2.EEP1._STA"
    "_SB_.I2C2.DPL1._STA"
    "_SB_.I2CB.EEP2._STA"

  A parser parses a Device Tree to populate a specific CmObj type. None,
  one or many CmObj can be created by the parser.
  The created CmObj are then handed to the parser's caller through the
  HW_INFO_ADD_OBJECT interface.
  This can also be a dispatcher. I.e. a function that not parsing a
  Device Tree but calling other parsers.

  @param [in]  ParserHandle    A handle to the parser instance.
  @param [in]  FdtBranch       When searching for DT node name, restrict
                               the search to this Device Tree branch.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval EFI_ABORTED             An error occurred.
  @retval EFI_INVALID_PARAMETER   Invalid parameter.
  @retval EFI_NOT_FOUND           Not found.
  @retval EFI_UNSUPPORTED         Unsupported.
**/
EFI_STATUS
EFIAPI
DsdtPatcher (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        INT32                  FdtBranch
  )
{
  EFI_STATUS                 Status;
  NVIDIA_AML_PATCH_PROTOCOL  *PatchProtocol;
  TEGRA_PLATFORM_TYPE        PlatformType;

  if (ParserHandle == NULL) {
    ASSERT (0);
    return EFI_INVALID_PARAMETER;
  }

  Status = NvGetCmPatchProtocol (ParserHandle, &PatchProtocol);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  PlatformType = TegraGetPlatform ();
  Status       = UpdatePlatInfo (PatchProtocol, PlatformType);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateModsInfo (PatchProtocol);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateGedInfo (PatchProtocol);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateQspiInfo (PatchProtocol);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  DEBUG ((DEBUG_ERROR, "%a: PcdSupportsConfigurableSsifBus: %d\n", __FUNCTION__, PcdGetBool (PcdSupportsConfigurableSsifBus)));
  if (PcdGetBool (PcdSupportsConfigurableSsifBus)) {
    Status = UpdateSSIFBusInfo (PatchProtocol);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  } else {
    Status = UpdateSSIFInfo (PatchProtocol);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  Status = UpdateBpmpIpcInfo (PatchProtocol);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateEepromInfo (PatchProtocol);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdatePwrBtnInfo (PatchProtocol);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = UpdateDpllInfo (PatchProtocol);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  return Status;
}

REGISTER_PARSER_FUNCTION (DsdtPatcher, NULL)
