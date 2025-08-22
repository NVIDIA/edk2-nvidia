/** @file
  PMU info parser.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "../ConfigurationManagerDataRepoLib.h"
#include "../ResourceTokenUtility.h"

#include <Library/AmlLib/AmlLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/ConfigurationManagerDataLib.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/MpCoreInfoLib.h>
#include <Library/NvCmObjectDescUtility.h>
#include <Library/NVIDIADebugLib.h>
#include <Library/PcdLib.h>
#include <Library/PrintLib.h>
#include <Server/T410/T410Definitions.h>

typedef struct {
  CONST CHAR8    **Compatible;
  CONST CHAR8    *DeviceNameFormat;
  CONST CHAR8    *Hid;
} PMU_DEVICE_INFO;

// generic PMU devices
STATIC CONST CHAR8  *mNvDlinkCompatible[] = { "nvidia,t410-pmu-nv-dlink", NULL };
STATIC CONST CHAR8  *mMsnCompatible[]     = { "nvidia,t410-pmu-msn", NULL };
STATIC CONST CHAR8  *mNvClinkCompatible[] = { "nvidia,t410-pmu-nv-clink", NULL };

STATIC PMU_DEVICE_INFO  mPmuGenericDeviceInfo[] = {
  { mNvDlinkCompatible, "PML%u", "NVDA2020" },
  { mMsnCompatible,     "PMM%u", "NVDA2021" },
  { mNvClinkCompatible, "PMP%u", "NVDA2022" },
};

// PCIe PMU devices
STATIC CONST CHAR8  *mPcieSrcCompatible[]    = { "nvidia,t410-pmu-pcie-src", NULL };
STATIC CONST CHAR8  *mPcieTgtCompatible[]    = { "nvidia,t410-pmu-pcie-tgt", NULL };
STATIC CONST CHAR8  *mPcieSrcTgtCompatible[] = {
  "nvidia,t410-pmu-pcie-src",
  "nvidia,t410-pmu-pcie-tgt",
  NULL
};

STATIC CONST PMU_DEVICE_INFO  mPcieSrcDeviceInfo = { mPcieSrcCompatible, "PMS%x", "NVDA2024" };
STATIC CONST PMU_DEVICE_INFO  mPcieTgtDeviceInfo = { mPcieTgtCompatible, "PMT%x", "NVDA2025" };

/**
  Add generic PMU devices.

  @param [in]  ParserHandle    A handle to the parser instance.
  @param [in]  MaxSocket       Maximum number of sockets.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval others                  An error occurred.

**/
STATIC
EFI_STATUS
EFIAPI
PmuAddGenericDevices (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN  UINT32                       MaxSocket
  )
{
  EFI_STATUS                  Status;
  INT32                       NodeOffset;
  CM_ARM_GENERIC_DEVICE_INFO  DeviceInfo;
  CM_OBJ_DESCRIPTOR           *CmObjDesc = NULL;
  CM_STD_OBJ_ACPI_TABLE_INFO  AcpiTableHeader;
  UINT32                      SocketId;
  BOOLEAN                     DeviceAdded;
  CONST PMU_DEVICE_INFO       *PmuDevice;
  UINTN                       Index;

  Status = NvCreateCmObjDesc (
             CREATE_CM_ARM_OBJECT_ID (EArmObjGenericDeviceInfo),
             1,
             &DeviceInfo,
             sizeof (DeviceInfo),
             &CmObjDesc
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  PmuDevice = mPmuGenericDeviceInfo;
  for (Index = 0; Index < ARRAY_SIZE (mPmuGenericDeviceInfo); Index++, PmuDevice++) {
    ZeroMem (&DeviceInfo, sizeof (DeviceInfo));

    DeviceInfo.CidValid = FALSE;
    DeviceInfo.HrvValid = FALSE;
    DeviceInfo.Cca      = TRUE;
    CopyMem (DeviceInfo.Hid, PmuDevice->Hid, sizeof (DeviceInfo.Hid));

    DeviceAdded = FALSE;
    NodeOffset  = -1;
    do {
      Status = DeviceTreeGetNextCompatibleNode (PmuDevice->Compatible, &NodeOffset);
      if (EFI_ERROR (Status)) {
        if (Status == EFI_NOT_FOUND) {
          Status = EFI_SUCCESS;
        }

        break;
      }

      Status = DeviceTreeGetNodePropertyValue32 (NodeOffset, "nvidia,hw-instance-id", &SocketId);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: instance-id %a failed: %r\n", __func__, DeviceTreeGetNodeName (NodeOffset), Status));
        break;
      }

      if (SocketId > MaxSocket) {
        DEBUG ((DEBUG_ERROR, "%a: bad socket %u > %u %a\n", __func__, SocketId, MaxSocket, DeviceTreeGetNodeName (NodeOffset)));
        Status = EFI_DEVICE_ERROR;
        break;
      }

      DeviceInfo.Uid = SocketId;
      AsciiSPrint (DeviceInfo.Name, sizeof (DeviceInfo.Name), PmuDevice->DeviceNameFormat, SocketId);

      DEBUG ((DEBUG_INFO, "%a: SocketId %u device %a\n", __func__, SocketId, DeviceInfo.Name));

      Status = CreateMemoryRangesObject (
                 ParserHandle,
                 NodeOffset,
                 0,
                 NULL,
                 NULL,
                 &DeviceInfo.AddressResourceToken
                 );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: %a memory ranges failed: %r\n", __func__, DeviceInfo.Name, Status));
        break;
      }

      Status = NvExtendCmObj (ParserHandle, CmObjDesc, CM_NULL_TOKEN, NULL);
      if (Status == EFI_NOT_FOUND) {
        Status = NvAddMultipleCmObjGetTokens (ParserHandle, CmObjDesc, NULL, NULL);
      }

      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: object extend failed: %r\n", __func__, Status));
        break;
      }

      DeviceAdded = TRUE;
    } while (!EFI_ERROR (Status));
  }

  if (!EFI_ERROR (Status) && DeviceAdded) {
    AcpiTableHeader.AcpiTableSignature = EFI_ACPI_6_6_SECONDARY_SYSTEM_DESCRIPTION_TABLE_SIGNATURE;
    AcpiTableHeader.AcpiTableRevision  = EFI_ACPI_6_6_SECONDARY_SYSTEM_DESCRIPTION_TABLE_REVISION;
    AcpiTableHeader.TableGeneratorId   = CREATE_STD_ACPI_TABLE_GEN_ID (EStdAcpiTableIdSsdtGenericDevice);
    AcpiTableHeader.AcpiTableData      = NULL;
    AcpiTableHeader.OemTableId         = 0;
    AcpiTableHeader.OemRevision        = FixedPcdGet64 (PcdAcpiDefaultOemRevision);
    AcpiTableHeader.MinorRevision      = 0;

    Status = NvAddAcpiTableGenerator (ParserHandle, &AcpiTableHeader);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: add SSDT failed: %r\n", __func__, Status));
      goto CleanupAndReturn;
    }
  }

CleanupAndReturn:
  FREE_NON_NULL (CmObjDesc);

  return Status;
}

/**
  Create a PMU device and return the device node.
  Optionally, a _DSD package node can be created and returned.

  @param [in]  PmuDevice        PMU device info.
  @param [in]  DeviceId         Device ID.
  @param [in]  RegNodeOffset    DTB Node offset for register retrieval.
                                -1 to skip _CRS generation.
  @param [out] DeviceNodePtr    Device node pointer.
  @param [out] PackageNodePtr   Package node pointer [OPTIONAL].

  @retval EFI_SUCCESS             The function completed successfully.
  @retval others                  An error occurred.

**/
STATIC
EFI_STATUS
EFIAPI
PmuCreateDevice (
  IN  CONST PMU_DEVICE_INFO   *PmuDevice,
  IN  UINT32                  DeviceId,
  IN  INT32                   RegNodeOffset,
  OUT AML_OBJECT_NODE_HANDLE  *DeviceNodePtr   OPTIONAL,
  OUT AML_OBJECT_NODE_HANDLE  *PackageNodePtr  OPTIONAL
  )
{
  EFI_STATUS                        Status;
  UINT32                            RegisterCount;
  NVIDIA_DEVICE_TREE_REGISTER_DATA  *RegisterArray;
  CHAR8                             DeviceName[16];
  AML_OBJECT_NODE_HANDLE            DeviceNode = NULL;
  AML_OBJECT_NODE_HANDLE            ResourceNode;
  AML_OBJECT_NODE_HANDLE            DsdNode;
  UINTN                             Index;
  UINT64                            BaseAddress;
  UINT64                            Size;

  RegisterCount = 0;
  RegisterArray = NULL;
  if (RegNodeOffset != -1) {
    Status = DeviceTreeGetRegisters (RegNodeOffset, RegisterArray, &RegisterCount);
    if (Status == EFI_BUFFER_TOO_SMALL) {
      RegisterArray = (NVIDIA_DEVICE_TREE_REGISTER_DATA *)AllocateZeroPool (RegisterCount * sizeof (*RegisterArray));
      if (RegisterArray == NULL) {
        DEBUG ((DEBUG_ERROR, "%a: reg alloc failed: %r\n", __func__, Status));
        return EFI_OUT_OF_RESOURCES;
      }

      Status = DeviceTreeGetRegisters (RegNodeOffset, RegisterArray, &RegisterCount);
    }

    if (EFI_ERROR (Status) && (Status != EFI_NOT_FOUND)) {
      DEBUG ((DEBUG_ERROR, "%a:  %a registers=%u failed: %r\n", __func__, DeviceTreeGetNodeName (RegNodeOffset), RegisterCount, Status));
      goto Done;
    }
  }

  AsciiSPrint (DeviceName, sizeof (DeviceName), PmuDevice->DeviceNameFormat, DeviceId);
  Status = AmlCodeGenDevice (DeviceName, NULL, &DeviceNode);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: device node %a failed: %r\n", __func__, DeviceName, Status));
    goto Done;
  }

  Status = AmlCodeGenNameString ("_HID", PmuDevice->Hid, DeviceNode, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: HID %a failed: %r\n", __func__, DeviceName, Status));
    goto Done;
  }

  Status = AmlCodeGenNameInteger ("_UID", DeviceId, DeviceNode, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: UID %a failed: %r\n", __func__, DeviceName, Status));
    goto Done;
  }

  if (RegisterCount > 0) {
    Status = AmlCodeGenNameResourceTemplate ("_CRS", DeviceNode, &ResourceNode);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: _CRS node %a failed: %r\n", __func__, DeviceName, Status));
      goto Done;
    }

    for (Index = 0; Index < RegisterCount; Index++) {
      BaseAddress = RegisterArray[Index].BaseAddress;
      Size        = RegisterArray[Index].Size;
      Status      = AmlCodeGenRdQWordMemory (
                      TRUE,
                      TRUE,
                      TRUE,
                      TRUE,
                      0,
                      TRUE,
                      0,
                      BaseAddress,
                      BaseAddress + Size - 1,
                      0,
                      Size,
                      0,
                      NULL,
                      0,
                      TRUE,
                      ResourceNode,
                      NULL
                      );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: memory resource %a node 0x%llx failed: %r\n", __func__, DeviceName, BaseAddress, Status));
        goto Done;
      }
    }
  }

  if (PackageNodePtr != NULL) {
    // Name (_DSD, Package () {
    //     ToUUID("daffd814-6eba-4d8c-8a91-bc9bbf4aa301"),
    //     Package () {
    Status = AmlCodeGenNamePackage ("_DSD", DeviceNode, &DsdNode);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: _DSD node %a failed: %r\n", __func__, DeviceName, Status));
      goto Done;
    }

    Status = AmlAddDeviceDataDescriptorPackage (&gDsdDevicePropertyGuid, DsdNode, PackageNodePtr);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: package node %a failed: %r\n", __func__, DeviceName, Status));
      goto Done;
    }
  }

Done:
  FREE_NON_NULL (RegisterArray);
  if (DeviceNodePtr != NULL) {
    *DeviceNodePtr = DeviceNode;
  }

  return Status;
}

/**
  Add PMU PCIe SRC and TGT devices to the PMU SSDT.

  @param [in]  ParentNode         Parent node.
  @param [in]  MaxSocket          Maximum number of sockets.

  @retval EFI_SUCCESS             The function completed successfully.
  @retval other                   An error occurred.

**/
STATIC
EFI_STATUS
EFIAPI
PmuAddPcieDevices (
  IN  AML_OBJECT_NODE_HANDLE  ParentNode,
  IN  UINT32                  MaxSocket
  )
{
  EFI_STATUS              Status;
  AML_OBJECT_NODE_HANDLE  DeviceNode;
  AML_OBJECT_NODE_HANDLE  PackageNode;
  UINT32                  SocketId;
  UINT32                  InstanceId;
  UINT32                  Uid;
  INT32                   NodeOffset;
  UINTN                   DeviceCount;
  CONST PMU_DEVICE_INFO   *PcieDeviceInfo;
  CONST CHAR8             *Hid;
  UINT32                  StatusNodePhandle;
  INT32                   StatusNodeOffset;

  Status      = EFI_SUCCESS;
  DeviceCount = 0;
  NodeOffset  = -1;
  do {
    DeviceNode = NULL;
    Status     = DeviceTreeGetNextCompatibleNode (mPcieSrcTgtCompatible, &NodeOffset);
    if (EFI_ERROR (Status)) {
      if (Status == EFI_NOT_FOUND) {
        Status = EFI_SUCCESS;
      }

      break;
    }

    // check apmu-status-dev node status, if present
    Status = DeviceTreeGetNodePropertyValue32 (NodeOffset, "nvidia,apmu-status-dev", &StatusNodePhandle);
    if (!EFI_ERROR (Status)) {
      Status = DeviceTreeGetNodeByPHandle (StatusNodePhandle, &StatusNodeOffset);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: %a status node 0x%x not found\n", __FUNCTION__, DeviceTreeGetNodeName (NodeOffset), StatusNodePhandle));
        Status = EFI_SUCCESS;
        continue;
      }

      Status = DeviceTreeNodeIsEnabled (StatusNodeOffset);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_INFO, "%a: %a status node not enabled: %r\n", __FUNCTION__, DeviceTreeGetNodeName (NodeOffset), Status));
        Status = EFI_SUCCESS;
        continue;
      }
    }

    Status = DeviceTreeCheckNodeCompatibility (mPcieSrcCompatible, NodeOffset);
    if (!EFI_ERROR (Status)) {
      PcieDeviceInfo = &mPcieSrcDeviceInfo;
    } else {
      PcieDeviceInfo = &mPcieTgtDeviceInfo;
      ASSERT (!EFI_ERROR (DeviceTreeCheckNodeCompatibility (mPcieTgtCompatible, NodeOffset)));
    }

    Status = DeviceTreeGetNodePropertyValue32 (NodeOffset, "nvidia,socket-id", &SocketId);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: socket-id %a failed: %r\n", __func__, DeviceTreeGetNodeName (NodeOffset), Status));
      break;
    }

    if (SocketId > MaxSocket) {
      DEBUG ((DEBUG_ERROR, "%a: bad socket %u > %u\n", __func__, SocketId, MaxSocket));
      break;
    }

    Status = DeviceTreeGetNodePropertyValue32 (NodeOffset, "nvidia,instance-id", &InstanceId);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: instance-id %a failed: %r\n", __func__, DeviceTreeGetNodeName (NodeOffset), Status));
      break;
    }

    Status = DeviceTreeGetNodePropertyValue32 (NodeOffset, "nvidia,uid", &Uid);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: uid %a failed: %r\n", __func__, DeviceTreeGetNodeName (NodeOffset), Status));
      break;
    }

    Status = DeviceTreeGetNodeProperty (NodeOffset, "nvidia,hid", (CONST VOID **)&Hid, NULL);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: hid %a failed: %r\n", __func__, DeviceTreeGetNodeName (NodeOffset), Status));
      break;
    }

    if (AsciiStrCmp (Hid, PcieDeviceInfo->Hid) != 0) {
      DEBUG ((DEBUG_ERROR, "%a: DTB hid %a != %a\n", __func__, Hid, PcieDeviceInfo->Hid));
      break;
    }

    Status = PmuCreateDevice (
               PcieDeviceInfo,
               Uid,
               NodeOffset,
               &DeviceNode,
               &PackageNode
               );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: create %a device %u failed: %r\n", __func__, DeviceTreeGetNodeName (NodeOffset), Uid, Status));
      break;
    }

    //         Package {"socket_id", SocketId},
    //         Package {"instance_id", InstanceId},
    Status = AmlAddNameIntegerPackage ("socket_id", SocketId, PackageNode);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: %u socket_id %u failed: %r\n", __func__, Uid, SocketId, Status));
      break;
    }

    Status = AmlAddNameIntegerPackage ("instance_id", InstanceId, PackageNode);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: %u instance_id %u failed: %r\n", __func__, Uid, InstanceId, Status));
      break;
    }

    Status = AmlAttachNode (ParentNode, DeviceNode);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: attach %u failed: %r\n", __func__, Uid, Status));
      break;
    }

    DEBUG ((DEBUG_INFO, "%a: added %a %u\n", __func__, DeviceTreeGetNodeName (NodeOffset), Uid));
    DeviceCount++;
  } while (!EFI_ERROR (Status));

  if (EFI_ERROR (Status) && (DeviceNode != NULL)) {
    AmlDeleteTree (DeviceNode);
  }

  if (DeviceCount == 0) {
    DEBUG ((DEBUG_ERROR, "%a: No pcie devices\n", __func__));
    Status = EFI_NOT_FOUND;
  }

  return Status;
}

/**
  PMU info parser function.

  The PMU SSDT is created and added to the CM ACPI table list.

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
PmuInfoParser (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        INT32                  FdtBranch
  )
{
  EFI_STATUS                   Status;
  AML_ROOT_NODE_HANDLE         RootNode;
  AML_OBJECT_NODE_HANDLE       ScopeNode;
  CM_STD_OBJ_ACPI_TABLE_INFO   NewAcpiTable;
  EFI_ACPI_DESCRIPTION_HEADER  *NewTable;
  UINT32                       MaxSocket;

  if (ParserHandle == NULL) {
    ASSERT (0);
    return EFI_INVALID_PARAMETER;
  }

  Status = MpCoreInfoGetPlatformInfo (NULL, &MaxSocket, NULL, NULL, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: MpCoreInfo failed: %r\n", __func__, Status));
    return Status;
  }

  Status = PmuAddGenericDevices (ParserHandle, MaxSocket);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: generic devices failed: %r\n", __func__, Status));
    return Status;
  }

  // create separate SSDT for remaining PMU devices
  Status = AmlCodeGenDefinitionBlock ("SSDT", "NVIDIA", "NVIDPMUT", 0x00000001, &RootNode);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Unable to create SSDT root node:%r\n", __func__, Status));
    return Status;
  }

  Status = AmlCodeGenScope ("_SB", RootNode, &ScopeNode);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Unable to create scope node: %r\n", __func__, Status));
    goto Done;
  }

  // add PCIe devices
  Status = PmuAddPcieDevices (ScopeNode, MaxSocket);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: PCIe devices failed: %r\n", __func__, Status));
    goto Done;
  }

  // Add SSDT to CM ACPI table list
  Status = AmlSerializeDefinitionBlock (RootNode, &NewTable);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Unable to serialize table:%r\n", __func__, Status));
    goto Done;
  }

  NewAcpiTable.AcpiTableSignature = NewTable->Signature;
  NewAcpiTable.AcpiTableRevision  = NewTable->Revision;
  NewAcpiTable.TableGeneratorId   = CREATE_STD_ACPI_TABLE_GEN_ID (EStdAcpiTableIdSsdt);
  NewAcpiTable.AcpiTableData      = (EFI_ACPI_DESCRIPTION_HEADER *)NewTable;
  NewAcpiTable.OemTableId         = NewTable->OemTableId;
  NewAcpiTable.OemRevision        = NewTable->OemRevision;
  NewAcpiTable.MinorRevision      = 0;

  Status = NvAddAcpiTableGenerator (ParserHandle, &NewAcpiTable);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to add PMU ACPI table: %r\n", __func__, Status));
    FreePool (NewTable);
    goto Done;
  }

Done:
  AmlDeleteTree (RootNode);

  return Status;
}

REGISTER_PARSER_FUNCTION (PmuInfoParser, NULL)
