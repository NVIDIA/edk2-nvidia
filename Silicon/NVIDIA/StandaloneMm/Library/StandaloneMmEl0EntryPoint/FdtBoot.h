/** @file
  Internal header for FdtBoot.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef FDT_BOOT_H_
#define FDT_BOOT_H_

#include <PiMm.h>

#include <PiPei.h>
#include <StandaloneMm/LfaStore.h>

/**
  Use the boot information passed by privileged firmware to populate a HOB list
  suitable for consumption by the MM Core and drivers.

  On LFA re-entry (BootReason != 0) the function derives the LFA state store
  location from the psc_cputz_buffer memory region in the manifest DTB
  (GSC carveout 17, filled by MB2), reads the gLfaRegionMapGuid entry to
  substitute real NS/Secure buffer addresses in place of the manifest dummy
  addresses, and emits an LFA_BOOT_HOB carrying the boot reason and store
  location.

  @param  [in]  TotalSPMemorySize    Total SP memory size.
  @param  [in]  DTBAddress           Address of the partition manifest.
  @param  [in]  BootReason           FF-A boot reason (FFA_BOOT_REASON_LIVE_ACT
                                     or similar); 0 on cold boot.

**/
VOID *
CreateHobListFromBootInfo (
  IN  UINT64  TotalSPMemorySize,
  IN  VOID    *DTBAddress,
  IN  UINT8   BootReason
  );

/**
  Return the LFA state store base and usable size cached by
  CreateHobListFromBootInfo from the psc_cputz_buffer memory region.

  Must be called after CreateHobListFromBootInfo.

  @param  [out] StoreBase   Base address of the LFA state store.
  @param  [out] StoreSize   Usable bytes in the LFA state store.

  @retval EFI_SUCCESS    Store location available (both base and size non-zero).
  @retval EFI_NOT_FOUND  psc_cputz_buffer was absent or empty.
**/
EFI_STATUS
GetLfaStoreInfo (
  OUT UINTN  *StoreBase,
  OUT UINTN  *StoreSize
  );

/**
  Write the platform region map (NS mailbox, TPM CRB, Secure mailbox) into
  DataBuf.  The caller is responsible for writing the surrounding
  LFA_STORE_ENTRY header.

  Addresses are derived from what was parsed in CreateHobListFromBootInfo,
  with real values substituted on LFA re-entry.

  @param  [out] DataBuf   Destination for the LFA_REGION_MAP payload.
  @param  [in]  BufSize   Bytes available at DataBuf.
  @param  [out] DataSize  Bytes written (sizeof LFA_REGION_MAP).

  @retval EFI_SUCCESS          Payload written successfully.
  @retval EFI_NOT_READY        Region addresses not yet initialized.
  @retval EFI_BUFFER_TOO_SMALL Insufficient space in BufSize.
**/
EFI_STATUS
LfaPlatformSave (
  OUT VOID   *DataBuf,
  IN  UINTN  BufSize,
  OUT UINTN  *DataSize
  );

/*
 * From the runtime package base and entrypoint-offset, find the base address of
 * the SP code.
 *
 * @param  [in] DtbAddress           Address of the partition manifest.
 */
UINT64
GetSpImageBase (
  IN VOID  *DtbAddress
  );

#endif
