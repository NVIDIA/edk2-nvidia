/** @file

  Service Processor Management Interface Table (SPMI) Parser

  SPDX-FileCopyrightText: Copyright (c) 2022-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "SpmiParser.h"
#include "../ConfigurationManagerDataRepoLib.h"

#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/PcdLib.h>

#include <ConfigurationManagerObject.h>
#include <IndustryStandard/Acpi.h>
#include <IndustryStandard/ServiceProcessorManagementInterfaceTable.h>

extern BOOLEAN  mIpmiDevCmInstalled;

EFI_STATUS
EFIAPI
SpmiParser (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        INT32                  FdtBranch
  )
{
  EFI_STATUS                          Status;
  CM_STD_OBJ_ACPI_TABLE_INFO          AcpiTableHeader;
  CM_ARCH_COMMON_SPMI_INTERFACE_INFO  SpmiInterfaceInfo;
  CM_OBJ_DESCRIPTOR                   *DescPtr;
  CM_SMBIOS_IPMI_DEVICE_INFO          *IpmiDeviceInfo;

  if (!mIpmiDevCmInstalled) {
    DEBUG ((DEBUG_INFO, "%a: No IPMI Device. Skip installing SPMI table.\n", __FUNCTION__));
    return EFI_SUCCESS;
  }

  Status = NvFindEntry (
             ParserHandle,
             CREATE_CM_SMBIOS_OBJECT_ID (ESmbiosObjIpmiDeviceInfo),
             CM_NULL_TOKEN,
             &DescPtr
             );
  if (EFI_ERROR (Status) || (DescPtr == NULL) || (DescPtr->Count == 0)) {
    DEBUG ((DEBUG_ERROR, "%a: No IpmiDeviceInfo found: %r\n", __FUNCTION__, Status));
    return EFI_SUCCESS;
  }

  IpmiDeviceInfo = (CM_SMBIOS_IPMI_DEVICE_INFO *)DescPtr->Data;

  //
  // Build EArchCommonObjSpmiInterfaceInfo for SpmiGenerator (DynamicTablesPkg
  // AcpiSpmiLib). SpmiGenerator requires exactly one CM object to generate the SPMI ACPI table.
  // Use the first IPMI device (e.g. SSIF BMC).
  //
  ZeroMem (&SpmiInterfaceInfo, sizeof (SpmiInterfaceInfo));
  if (IpmiDeviceInfo[0].IpmiIntfType == IPMIDeviceInfoInterfaceTypeSSIF) {
    SpmiInterfaceInfo.InterfaceType                 = EFI_ACPI_SPMI_INTERFACE_TYPE_SSIF;
    SpmiInterfaceInfo.BaseAddress.AddressSpaceId    = EFI_ACPI_6_6_SMBUS;
    SpmiInterfaceInfo.BaseAddress.RegisterBitWidth  = 8;
    SpmiInterfaceInfo.BaseAddress.RegisterBitOffset = 0;
    SpmiInterfaceInfo.BaseAddress.AccessSize        = EFI_ACPI_6_6_BYTE;
    SpmiInterfaceInfo.BaseAddress.Address           = IpmiDeviceInfo[0].IpmiBaseAddress;

    Status = NvAddSingleCmObj (
               ParserHandle,
               CREATE_CM_ARCH_COMMON_OBJECT_ID (EArchCommonObjSpmiInterfaceInfo),
               &SpmiInterfaceInfo,
               sizeof (CM_ARCH_COMMON_SPMI_INTERFACE_INFO),
               NULL
               );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to add SPMI interface info: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }
  } else {
    DEBUG ((DEBUG_ERROR, "%a: Unsupported IPMI interface type %u\n", __FUNCTION__, IpmiDeviceInfo[0].IpmiIntfType));
    Status = EFI_UNSUPPORTED;
    goto CleanupAndReturn;
  }

  AcpiTableHeader.AcpiTableSignature = EFI_ACPI_6_6_SERVER_PLATFORM_MANAGEMENT_INTERFACE_TABLE_SIGNATURE;
  AcpiTableHeader.AcpiTableRevision  = EFI_ACPI_SERVICE_PROCESSOR_MANAGEMENT_INTERFACE_5_TABLE_REVISION;
  AcpiTableHeader.TableGeneratorId   = CREATE_STD_ACPI_TABLE_GEN_ID (EStdAcpiTableIdSpmi);
  AcpiTableHeader.AcpiTableData      = NULL;
  AcpiTableHeader.OemTableId         = PcdGet64 (PcdAcpiDefaultOemTableId);
  AcpiTableHeader.OemRevision        = FixedPcdGet64 (PcdAcpiDefaultOemRevision);
  AcpiTableHeader.MinorRevision      = 0;

  Status = NvAddAcpiTableGenerator (ParserHandle, &AcpiTableHeader);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Got %r trying to add the SPMI table\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

CleanupAndReturn:
  return Status;
}

REGISTER_PARSER_FUNCTION (SpmiParser, "skip-spmi-table")
