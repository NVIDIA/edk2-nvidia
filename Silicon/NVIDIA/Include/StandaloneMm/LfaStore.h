/** @file
  LFA state store types for StandaloneMM Live Firmware Activation support.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef LFA_STORE_H_
#define LFA_STORE_H_

#include <Uefi/UefiBaseType.h>

//
// LFA_STORE_HEADER — written at the start of the psc_cputz_buffer
// carveout (GSC carveout 17, SECURE_RW DRAM filled by MB2) on SPLC_STOP.
// Validated by the re-entering SP before reading any entries.
//
#define LFA_STORE_MAGIC    0x4C464153U  // "SAFL"
#define LFA_STORE_VERSION  1U

typedef struct {
  UINT32    Magic;       // LFA_STORE_MAGIC
  UINT32    Version;     // LFA_STORE_VERSION
  UINT32    EntryCount;  // number of LFA_STORE_ENTRY records following
  UINT32    TotalSize;   // bytes used from start of psc_cputz_buffer, including this header
} LFA_STORE_HEADER;

//
// LFA_STORE_ENTRY — one per driver, immediately following LFA_STORE_HEADER
// and each subsequent entry. Each entry is 8-byte aligned.
//
typedef struct {
  EFI_GUID    EntryGuid;  // identifies the owning driver
  UINT32      DataSize;   // payload size in bytes, excluding this header
  UINT32      Pad;        // reserved, zero
  // UINT8 Data[DataSize] follows, padded to next 8-byte boundary
} LFA_STORE_ENTRY;

#define LFA_STORE_ENTRY_ALIGN  8U
#define LFA_STORE_ENTRY_TOTAL_SIZE(DataSize) \
  (sizeof (LFA_STORE_ENTRY) + ALIGN_VALUE ((DataSize), LFA_STORE_ENTRY_ALIGN))

//
// LFA_REGION_MAP — payload of the gLfaRegionMapGuid store entry.
// Holds the real physical addresses of manifest-described memory regions
// whose DTB entries carry dummy addresses on LFA re-entry.
//
typedef struct {
  UINT64    NsMailboxBase;
  UINT64    NsMailboxSize;
  UINT64    TpmCrbBase;
  UINT64    TpmCrbSize;
  UINT64    SecureMailboxBase;
  UINT64    SecureMailboxSize;
} LFA_REGION_MAP;

//
// LFA_VOLATILE_VAR_ENTRY — one per volatile UEFI variable within the
// gLfaVolatileVarsGuid store entry payload. Each entry is
// 8-byte aligned within the payload.
//
typedef struct {
  UINT32      EntrySize;   // total size of this record including name/data and padding
  UINT32      Attributes;  // EFI variable attributes
  EFI_GUID    VendorGuid;
  UINT32      NameSize;    // bytes, includes null terminator
  UINT32      DataSize;    // bytes
  // CHAR16 Name[NameSize/2] follows
  // UINT8  Data[DataSize]   follows, padded to next 8-byte boundary
} LFA_VOLATILE_VAR_ENTRY;

//
// LFA_VAR_SUBSYS_HEADER — payload of the gLfaVariableSubsystemGuid store
// entry.  Combines the volatile-variable snapshot and the Variable Policy
// database into a single entry so the Restore callback can enforce the
// ordering invariant (variables first, then policies, then lock).
//
#define LFA_VAR_SUBSYS_MAGIC    0x4D53564CU  // "LVSM"
#define LFA_VAR_SUBSYS_VERSION  1U

typedef struct {
  UINT32    Magic;             // LFA_VAR_SUBSYS_MAGIC
  UINT32    Version;           // LFA_VAR_SUBSYS_VERSION
  UINT32    VarsSize;          // bytes of LFA_VOLATILE_VAR_ENTRY records following
  UINT32    PolicySize;        // bytes of packed VARIABLE_POLICY_ENTRY following vars
  UINT8     PolicyWasLocked;   // 1 if LOCK should be issued after replay
  UINT8     Reserved[7];
  // UINT8 Vars[VarsSize]    follows
  // UINT8 Policies[PolicySize] follows
} LFA_VAR_SUBSYS_HEADER;

//
// LFA_BOOT_HOB — emitted as a GUID HOB (gLfaBootHobGuid)
// by CreateHobListFromBootInfo when BootReason != FFA_BOOT_REASON_NONE.
// Drivers use StoreBase/StoreSize to locate their GUID-tagged entry.
//
typedef struct {
  UINT8    BootReason;    // FFA_BOOT_REASON_LIVE_ACT etc.
  UINT8    Reserved[7];   // padding
  UINTN    StoreBase;     // psc_cputz_buffer base address
  UINTN    StoreSize;     // usable bytes in store
} LFA_BOOT_HOB;

extern EFI_GUID  gLfaBootHobGuid;
extern EFI_GUID  gLfaRegionMapGuid;
extern EFI_GUID  gLfaVolatileVarsGuid;
extern EFI_GUID  gLfaVariableSubsystemGuid;

#endif // LFA_STORE_H_
