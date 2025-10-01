/** @file
 *  Golden Register Dxe
 *
 *  SPDX-FileCopyrightText: Copyright (c) 2021-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.
 *
 *  SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 **/

#include <PiDxe.h>

#include <Library/DebugLib.h>
#include <Library/HobLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiRuntimeServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/PlatformResourceLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/PrintLib.h>
#include <Library/GoldenRegisterLib.h>

#include <Protocol/KernelCmdLineUpdate.h>

STATIC
CHAR16  mGrNewCommandLineArgument[GR_CMD_MAX_LEN];
STATIC
NVIDIA_KERNEL_CMD_LINE_UPDATE_PROTOCOL  mGrCmdLine;

STATIC
VOID
EFIAPI
OnExitBootServices (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  GOLDEN_REGISTER_PRIVATE_DATA  *Private;
  GR_DATA_HEADER                *DataHeader;
  UINT32                        Count;
  GR_DATA                       *GrData;

  gBS->CloseEvent (Event);

  Private = (GOLDEN_REGISTER_PRIVATE_DATA *)Context;
  DEBUG ((DEBUG_INFO, "%a: GrOutBase=0x%lx GrOutSize=0x%lx NumberOfAddresses=%u\r\n", __FUNCTION__, Private->GrOutBase, Private->GrOutSize, Private->NumberOfAddresses));

  DataHeader = (GR_DATA_HEADER *)Private->GrOutBase;

  if (Private->GrOutSize < (sizeof (GR_DATA_HEADER) + DataHeader->Mb1Size + DataHeader->Mb2Size)) {
    DEBUG ((DEBUG_ERROR, "%a: GR output buffer is likely corrupted! GrOutSize=0x%lx required=0x%x\r\n", __FUNCTION__, Private->GrOutSize, (UINT32)(sizeof (GR_DATA_HEADER) + DataHeader->Mb1Size + DataHeader->Mb2Size)));
    return;
  }

  if ((Private->NumberOfAddresses * sizeof (GR_DATA)) > (Private->GrOutSize - (sizeof (GR_DATA_HEADER) + DataHeader->Mb1Size + DataHeader->Mb2Size))) {
    DEBUG ((DEBUG_ERROR, "%a: Too many addresses to read, %d elements can't fit in %d bytes!\r\n", __FUNCTION__, Private->NumberOfAddresses, Private->GrOutSize));
    return;
  }

  GrData = (GR_DATA *)(Private->GrOutBase + sizeof (GR_DATA_HEADER) + DataHeader->Mb1Size + DataHeader->Mb2Size);

  for (Count = 0; Count < Private->NumberOfAddresses; Count++) {
    GrData->Address = Private->Address[Count];
    GrData->Data    = *(UINT32 *)(UINTN)(Private->Address[Count]);
    DEBUG ((DEBUG_ERROR, "UEFI GR Dump: Address: 0x%x Data: 0x%x\n", GrData->Address, GrData->Data));
    GrData++;
  }

  DataHeader->UefiOffset = DataHeader->Mb2Offset + DataHeader->Mb2Size;
  DataHeader->UefiSize   = Private->NumberOfAddresses * sizeof (GR_DATA);

  return;
}

EFI_STATUS
EFIAPI
GoldenRegisterDxeInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                    Status;
  EFI_EVENT                     ExitBootServicesEvent;
  UINT64                        GrBlobBase;
  UINT32                        Offset;
  UINT32                        Size;
  UINTN                         GrOutBase;
  UINTN                         GrOutSize;
  GOLDEN_REGISTER_PRIVATE_DATA  *Private;
  UINT32                        Count;
  EFI_HANDLE                    Handle;
  VOID                          *Hob;
  TEGRA_PLATFORM_RESOURCE_INFO  *PlatformResourceInfo;
  BOOLEAN                       HaveGrBlob;

  //
  // Get the GR carveout base and size from the HOB
  //
  Hob = GetFirstGuidHob (&gNVIDIAPlatformResourceDataGuid);
  if ((Hob == NULL) ||
      (GET_GUID_HOB_DATA_SIZE (Hob) != sizeof (TEGRA_PLATFORM_RESOURCE_INFO)))
  {
    DEBUG ((DEBUG_ERROR, "%a: No platform resource HOB for GR output (Hob=%p size=%x)\r\n", __FUNCTION__, Hob, Hob != NULL ? GET_GUID_HOB_DATA_SIZE (Hob) : 0));
    return EFI_SUCCESS;
  }

  PlatformResourceInfo = (TEGRA_PLATFORM_RESOURCE_INFO *)GET_GUID_HOB_DATA (Hob);
  GrOutBase            = PlatformResourceInfo->GrOutputInfo.Base;
  GrOutSize            = PlatformResourceInfo->GrOutputInfo.Size;
  DEBUG ((DEBUG_ERROR, "%a: HOB GrOutBase=0x%lx GrOutSize=0x%lx\r\n", __FUNCTION__, GrOutBase, GrOutSize));

  if ((GrOutBase == 0) || (GrOutSize == 0)) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid GR carveout base/size\r\n", __FUNCTION__));
    return EFI_SUCCESS;
  }

  Status = gRT->SetVariable (
                  L"GrOutBase",
                  &gNVIDIAPublicVariableGuid,
                  EFI_VARIABLE_BOOTSERVICE_ACCESS|EFI_VARIABLE_RUNTIME_ACCESS,
                  sizeof (GrOutBase),
                  &GrOutBase
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to set GrOutBase variable: %r\r\n", __FUNCTION__, Status));
    return Status;
  }

  Status = gRT->SetVariable (
                  L"GrOutSize",
                  &gNVIDIAPublicVariableGuid,
                  EFI_VARIABLE_BOOTSERVICE_ACCESS|EFI_VARIABLE_RUNTIME_ACCESS,
                  sizeof (GrOutSize),
                  &GrOutSize
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to set GrOutSize variable: %r\r\n", __FUNCTION__, Status));
    return Status;
  }

  DEBUG ((DEBUG_ERROR, "%a: GrOutBase/GrOutSize variables set successfully\r\n", __FUNCTION__));

  //
  // Dump data only if we have a GR blob with UEFI addresses to dump
  //
  GrBlobBase = GetGRBlobBaseAddress ();
  HaveGrBlob = (GrBlobBase != 0);

  if (HaveGrBlob) {
    Status = ValidateGrBlobHeader (GrBlobBase);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: GR blob header validation failed\r\n", __FUNCTION__));
      HaveGrBlob = FALSE;
    }
  }

  if (HaveGrBlob) {
    Offset = 0;
    Size   = 0;
    Status = LocateGrBlobBinary (GrBlobBase, &Offset, &Size);
    if (EFI_ERROR (Status) || (Size == 0)) {
      DEBUG ((DEBUG_ERROR, "%a: No UEFI GR blob binary or invalid size\r\n", __FUNCTION__));
      HaveGrBlob = FALSE;
    }
  }

  //
  // Allocate private data for carveout; used by Exit Boot Services
  //
  Private = NULL;
  Status  = gBS->AllocatePool (
                   EfiBootServicesData,
                   sizeof (GOLDEN_REGISTER_PRIVATE_DATA),
                   (VOID **)&Private
                   );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: AllocatePool private data failed: %r\r\n", __FUNCTION__, Status));
    return Status;
  }

  Private->GrOutBase         = GrOutBase;
  Private->GrOutSize         = GrOutSize;
  Private->Address           = NULL;
  Private->NumberOfAddresses = 0;
  Private->GrBlobBase        = 0;
  Private->Offset            = 0;
  Private->Size              = 0;

  if (HaveGrBlob) {
    //
    // UEFI GR blob present: load UEFI addresses
    //
    Private->GrBlobBase        = GrBlobBase;
    Private->Offset            = Offset;
    Private->Size              = Size;
    Private->NumberOfAddresses = Size / sizeof (UINT32);

    Status = gBS->AllocatePool (
                    EfiBootServicesData,
                    2 * Size,
                    (VOID **)&Private->Address
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: AllocatePool address array failed: %r\r\n", __FUNCTION__, Status));
      goto ErrorExit;
    }

    for (Count = 0; Count < Private->NumberOfAddresses; Count++) {
      Private->Address[Count] = *(UINT32 *)(Private->GrBlobBase + Private->Offset + (Count * sizeof (UINT32)));
      Status                  = gDS->AddMemorySpace (
                                       EfiGcdMemoryTypeMemoryMappedIo,
                                       (EFI_PHYSICAL_ADDRESS)Private->Address[Count] & ~EFI_PAGE_MASK,
                                       SIZE_4KB,
                                       EFI_MEMORY_UC | EFI_MEMORY_RO
                                       );
      if ((Status != EFI_ACCESS_DENIED) &&
          EFI_ERROR (Status))
      {
        DEBUG ((DEBUG_ERROR, "%a: [%u] Failed to add address 0x%x to memory space: %r\r\n", __FUNCTION__, Count, Private->Address[Count], Status));
        goto ErrorExit;
      }

      Status = gDS->SetMemorySpaceAttributes (
                      (EFI_PHYSICAL_ADDRESS)Private->Address[Count] & ~EFI_PAGE_MASK,
                      SIZE_4KB,
                      EFI_MEMORY_UC | EFI_MEMORY_RO
                      );
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "%a: [%u] Failed to set memory attributes for 0x%x: %r\r\n", __FUNCTION__, Count, Private->Address[Count], Status));
        goto ErrorExit;
      }
    }
  }

  Status = gBS->CreateEventEx (
                  EVT_NOTIFY_SIGNAL,
                  TPL_NOTIFY,
                  OnExitBootServices,
                  Private,
                  &gEfiEventExitBootServicesGuid,
                  &ExitBootServicesEvent
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: CreateEventEx ExitBootServices failed: %r\r\n", __FUNCTION__, Status));
    goto ErrorExit;
  }

  Handle                                 = NULL;
  mGrCmdLine.ExistingCommandLineArgument = NULL;
  UnicodeSPrintAsciiFormat (
    mGrNewCommandLineArgument,
    GR_CMD_MAX_LEN,
    "bl_debug_data=%lu@0x%lx",
    Private->GrOutSize,
    Private->GrOutBase
    );
  mGrCmdLine.NewCommandLineArgument = mGrNewCommandLineArgument;
  Status                            = gBS->InstallMultipleProtocolInterfaces (
                                             &Handle,
                                             &gNVIDIAKernelCmdLineUpdateGuid,
                                             &mGrCmdLine,
                                             NULL
                                             );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: InstallMultipleProtocolInterfaces failed: %r\r\n", __FUNCTION__, Status));
    goto ErrorExit;
  }

ErrorExit:
  if (EFI_ERROR (Status)) {
    if (Private != NULL) {
      if (Private->Address != NULL) {
        gBS->FreePool (Private->Address);
      }

      gBS->FreePool (Private);
    }
  }

  return Status;
}
