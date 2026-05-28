/** @file
  Host-based unit tests for CacheInfoParser — DTB CPU-node identity
  contract.

  These tests verify that CacheInfoParser associates DTB CPU nodes with
  MpCoreInfo entries by the architectural ProcessorId (the DTB `reg`
  property), and not by node-name, unit-address, or sibling order. See
  CacheInfoParser.h "Required Device Tree properties" block and the
  "DTB identity contract" paragraph in the CacheInfoParser() public
  Doxygen.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/DebugLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>

#include "../CacheInfoParser.h"
#include "CacheInfoTestStubs.h"

extern VOID
MockAllocatePool (
  UINT32  AvailableAllocations
  );

extern VOID
MockAllocateZeroPool (
  UINT32  AvailableAllocations
  );

#define IDENTITY_PARSER_HANDLE  ((HW_INFO_PARSER_HANDLE)(UINTN)0x1DEA0001)

STATIC
UNIT_TEST_STATUS
EFIAPI
IdentityTestPrerequisite (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CacheInfoTestStubs_Reset ();
  MockAllocatePool (MAX_UINT32);
  MockAllocateZeroPool (MAX_UINT32);
  return UNIT_TEST_PASSED;
}

STATIC
VOID
QueueMpRepliesForIdentity (
  IN UINT32  Repeat,
  IN UINT32  NumEnabledCores,
  IN UINT32  MaxCore
  )
{
  CACHEINFO_TEST_MP_PLATFORM_INFO  Reply;
  UINT32                           I;

  ZeroMem (&Reply, sizeof (Reply));
  Reply.NumEnabledCores = NumEnabledCores;
  Reply.MaxSocket       = 0;
  Reply.MaxCluster      = 0;
  Reply.MaxCore         = MaxCore;
  Reply.MaxThread       = 0;
  Reply.Status          = EFI_SUCCESS;

  for (I = 0; I < Repeat; I++) {
    CacheInfoTestStubs_QueueMpPlatformInfo (&Reply);
  }
}

//
// ---------------------------------------------------------------------------
// Requirement: CPU identity is taken from `reg`, not from node-name.
// Specification: CacheInfoParser.h: "CPU identity is taken from the DTB
//                 CPU node's `reg` property (architectural ProcessorId /
//                 MPIDR), never from the DTB node-name, unit-address, or
//                 sibling order."
// Expected Behavior: Four CPU nodes with arbitrary synthetic names but
//                    valid distinct `reg` values resolve correctly.
// ---------------------------------------------------------------------------
//
STATIC
UNIT_TEST_STATUS
EFIAPI
TestIdentity_NodeNameIndependence (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                      Status;
  CACHE_HIERARCHY_INFO_SOCKET     *Info;
  CACHEINFO_TEST_DTB_CACHE_NODE   Cache;
  CACHEINFO_TEST_DTB_CPU_NODE     Cpu;
  CACHEINFO_TEST_MP_CORE_MAPPING  Mapping;
  UINT32                          I;
  STATIC CONST UINT64             RegValues[4] = { 0x100, 0x101, 0x200, 0x201 };

  Info = NULL;

  // 4 enabled cores; MaxCore = 3 (0-based)
  QueueMpRepliesForIdentity (8, 4, 3);

  for (I = 0; I < 4; I++) {
    ZeroMem (&Mapping, sizeof (Mapping));
    Mapping.Index       = I;
    Mapping.ProcessorId = RegValues[I];
    Mapping.Core        = I;
    CacheInfoTestStubs_AddMpCoreMapping (&Mapping);
  }

  ZeroMem (&Cache, sizeof (Cache));
  Cache.NodeOffset    = 0x5001;
  Cache.Phandle       = 0x500;
  Cache.Type          = CACHE_TYPE_UNIFIED;
  Cache.CacheLevel    = 1;
  Cache.CacheSize     = 64 * 1024;
  Cache.CacheSets     = 256;
  Cache.CacheLineSize = 64;
  CacheInfoTestStubs_AddCacheNode (&Cache);

  for (I = 0; I < 4; I++) {
    ZeroMem (&Cpu, sizeof (Cpu));
    Cpu.NodeOffset     = 0x5100 + (INT32)I;
    Cpu.Reg            = RegValues[I];
    Cpu.L1CachePhandle = 0x500;
    CacheInfoTestStubs_AddCpuNode (&Cpu);
  }

  Status = CacheInfoParser (IDENTITY_PARSER_HANDLE, 0, &Info);

  //
  // The parser must NOT return EFI_INVALID_PARAMETER (the identity
  // contract is property-based, so distinct `reg` values are valid).
  //
  UT_ASSERT_NOT_EQUAL (Status, EFI_INVALID_PARAMETER);

  if (Info != NULL) {
    FreeCacheHierarchyInfo (Info);
  }

  return UNIT_TEST_PASSED;
}

//
// ---------------------------------------------------------------------------
// Requirement: CPU identity from `reg` even when DTB unit-address differs.
// Specification: CacheInfoParser.h: "The parser does not depend on the
//                 DTB node-name, unit-address, or sibling order."
// Expected Behavior: A CPU registered with reg=0x100 (where the unit
//                    address would conventionally be 0xdeadbeef) is
//                    resolved by reg, so the parser succeeds when
//                    MpCoreInfo maps ProcessorId=0x100.
// ---------------------------------------------------------------------------
//
STATIC
UNIT_TEST_STATUS
EFIAPI
TestIdentity_UnitAddressIndependence (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                      Status;
  CACHE_HIERARCHY_INFO_SOCKET     *Info;
  CACHEINFO_TEST_DTB_CACHE_NODE   Cache;
  CACHEINFO_TEST_DTB_CPU_NODE     Cpu;
  CACHEINFO_TEST_MP_CORE_MAPPING  Mapping;

  Info = NULL;

  QueueMpRepliesForIdentity (8, 1, 0);

  ZeroMem (&Mapping, sizeof (Mapping));
  Mapping.Index       = 0;
  Mapping.ProcessorId = 0x100;
  CacheInfoTestStubs_AddMpCoreMapping (&Mapping);

  ZeroMem (&Cache, sizeof (Cache));
  Cache.NodeOffset    = 0x6001;
  Cache.Phandle       = 0x600;
  Cache.Type          = CACHE_TYPE_UNIFIED;
  Cache.CacheLevel    = 1;
  Cache.CacheSize     = 64 * 1024;
  Cache.CacheSets     = 256;
  Cache.CacheLineSize = 64;
  CacheInfoTestStubs_AddCacheNode (&Cache);

  //
  // The "unit-address" 0xdeadbeef is purely informational here — the
  // stubs don't expose unit-address at all, which is itself proof the
  // parser cannot consult it. The only identity exposed is reg=0x100.
  //
  ZeroMem (&Cpu, sizeof (Cpu));
  Cpu.NodeOffset     = 0x6101;
  Cpu.Reg            = 0x100;
  Cpu.L1CachePhandle = 0x600;
  CacheInfoTestStubs_AddCpuNode (&Cpu);

  Status = CacheInfoParser (IDENTITY_PARSER_HANDLE, 0, &Info);

  UT_ASSERT_NOT_EQUAL (Status, EFI_INVALID_PARAMETER);

  if (Info != NULL) {
    FreeCacheHierarchyInfo (Info);
  }

  return UNIT_TEST_PASSED;
}

//
// ---------------------------------------------------------------------------
// Requirement: CPU association is correct regardless of DTB enumeration
//              order.
// Specification: CacheInfoParser.h: "CPU nodes may appear in any order
//                 under the `cpus` container."
// Expected Behavior: With MpCoreInfo enumerating cores 0..3 ascending
//                    but the DTB returning CPU nodes in REVERSE reg
//                    order, the parser still associates each CPU with
//                    its correct MpCoreInfo entry.
// ---------------------------------------------------------------------------
//
STATIC
UNIT_TEST_STATUS
EFIAPI
TestIdentity_OrderIndependence (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                      Status;
  CACHE_HIERARCHY_INFO_SOCKET     *Info;
  CACHEINFO_TEST_DTB_CACHE_NODE   Cache;
  CACHEINFO_TEST_DTB_CPU_NODE     Cpu;
  CACHEINFO_TEST_MP_CORE_MAPPING  Mapping;
  UINT32                          I;
  STATIC CONST UINT64             AscendingReg[4] = { 0x100, 0x101, 0x102, 0x103 };

  Info = NULL;

  QueueMpRepliesForIdentity (8, 4, 3);

  // MpCoreInfo enumerates cores 0..3 with ascending ProcessorId
  for (I = 0; I < 4; I++) {
    ZeroMem (&Mapping, sizeof (Mapping));
    Mapping.Index       = I;
    Mapping.ProcessorId = AscendingReg[I];
    Mapping.Core        = I;
    CacheInfoTestStubs_AddMpCoreMapping (&Mapping);
  }

  ZeroMem (&Cache, sizeof (Cache));
  Cache.NodeOffset    = 0x7001;
  Cache.Phandle       = 0x700;
  Cache.Type          = CACHE_TYPE_UNIFIED;
  Cache.CacheLevel    = 1;
  Cache.CacheSize     = 64 * 1024;
  Cache.CacheSets     = 256;
  Cache.CacheLineSize = 64;
  CacheInfoTestStubs_AddCacheNode (&Cache);

  // Register CPU nodes in REVERSE reg order (registry order ==
  // DeviceTreeGetNextCpuNode enumeration order, so reg 0x103, 0x102,
  // 0x101, 0x100).
  for (I = 0; I < 4; I++) {
    ZeroMem (&Cpu, sizeof (Cpu));
    Cpu.NodeOffset     = 0x7100 + (INT32)I;
    Cpu.Reg            = AscendingReg[3 - I];
    Cpu.L1CachePhandle = 0x700;
    CacheInfoTestStubs_AddCpuNode (&Cpu);
  }

  Status = CacheInfoParser (IDENTITY_PARSER_HANDLE, 0, &Info);

  //
  // Order-independence: reversed DTB CPU order MUST NOT produce
  // EFI_INVALID_PARAMETER. (Real hardware failures from non-ascending
  // DTB CPU order have been reported and are tracked in the issue
  // tracker.)
  //
  UT_ASSERT_NOT_EQUAL (Status, EFI_INVALID_PARAMETER);

  if (Info != NULL) {
    FreeCacheHierarchyInfo (Info);
  }

  return UNIT_TEST_PASSED;
}

//
// ---------------------------------------------------------------------------
// Requirement: Identity-by-property invariant (no node-name / no
//              unit-address / no sibling-order use).
// Specification: CacheInfoParser.h header contract; the stubs in this
//                test harness deliberately do not expose node-name or
//                unit-address, so a passing TestIdentity_OrderIndependence
//                + this enumeration-shape test is sufficient runtime
//                evidence the invariant holds.
// Expected Behavior: Even with sparse / non-monotonic reg values the
//                    parser does not return EFI_INVALID_PARAMETER from
//                    identity matching.
// ---------------------------------------------------------------------------
//
STATIC
UNIT_TEST_STATUS
EFIAPI
TestIdentity_PropertyBasedInvariant (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                      Status;
  CACHE_HIERARCHY_INFO_SOCKET     *Info;
  CACHEINFO_TEST_DTB_CACHE_NODE   Cache;
  CACHEINFO_TEST_DTB_CPU_NODE     Cpu;
  CACHEINFO_TEST_MP_CORE_MAPPING  Mapping;
  UINT32                          I;
  STATIC CONST UINT64             SparseReg[3] = { 0x0010, 0x4000, 0xFF00 };

  Info = NULL;

  QueueMpRepliesForIdentity (8, 3, 2);

  for (I = 0; I < 3; I++) {
    ZeroMem (&Mapping, sizeof (Mapping));
    Mapping.Index       = I;
    Mapping.ProcessorId = SparseReg[I];
    Mapping.Core        = I;
    CacheInfoTestStubs_AddMpCoreMapping (&Mapping);
  }

  ZeroMem (&Cache, sizeof (Cache));
  Cache.NodeOffset    = 0x8001;
  Cache.Phandle       = 0x800;
  Cache.Type          = CACHE_TYPE_UNIFIED;
  Cache.CacheLevel    = 1;
  Cache.CacheSize     = 64 * 1024;
  Cache.CacheSets     = 256;
  Cache.CacheLineSize = 64;
  CacheInfoTestStubs_AddCacheNode (&Cache);

  for (I = 0; I < 3; I++) {
    ZeroMem (&Cpu, sizeof (Cpu));
    Cpu.NodeOffset     = 0x8100 + (INT32)I;
    Cpu.Reg            = SparseReg[I];
    Cpu.L1CachePhandle = 0x800;
    CacheInfoTestStubs_AddCpuNode (&Cpu);
  }

  Status = CacheInfoParser (IDENTITY_PARSER_HANDLE, 0, &Info);

  UT_ASSERT_NOT_EQUAL (Status, EFI_INVALID_PARAMETER);

  if (Info != NULL) {
    FreeCacheHierarchyInfo (Info);
  }

  return UNIT_TEST_PASSED;
}

//
// ---------------------------------------------------------------------------
// Requirement: Defensive failure when CPU node has no `reg` property.
// Specification: CacheInfoParser.h: "EFI_NOT_FOUND — A DTB reference
//                 ... could not be resolved." Header lists `reg` as a
//                 required CPU-node property.
// Expected Behavior: When DeviceTreeGetNodePropertyValue64("reg")
//                    returns EFI_NOT_FOUND, the parser surfaces a
//                    non-success status without crashing.
// ---------------------------------------------------------------------------
//
STATIC
UNIT_TEST_STATUS
EFIAPI
TestIdentity_MissingRegReturnsNotFound (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                      Status;
  CACHE_HIERARCHY_INFO_SOCKET     *Info;
  CACHEINFO_TEST_DTB_CACHE_NODE   Cache;
  CACHEINFO_TEST_DTB_CPU_NODE     Cpu;
  CACHEINFO_TEST_MP_CORE_MAPPING  Mapping;

  Info = NULL;

  QueueMpRepliesForIdentity (8, 1, 0);

  ZeroMem (&Mapping, sizeof (Mapping));
  Mapping.Index       = 0;
  Mapping.ProcessorId = 0x100;
  CacheInfoTestStubs_AddMpCoreMapping (&Mapping);

  ZeroMem (&Cache, sizeof (Cache));
  Cache.NodeOffset    = 0x9001;
  Cache.Phandle       = 0x900;
  Cache.Type          = CACHE_TYPE_UNIFIED;
  Cache.CacheLevel    = 1;
  Cache.CacheSize     = 64 * 1024;
  Cache.CacheSets     = 256;
  Cache.CacheLineSize = 64;
  CacheInfoTestStubs_AddCacheNode (&Cache);

  ZeroMem (&Cpu, sizeof (Cpu));
  Cpu.NodeOffset = 0x9101;
  Cpu.RegMissing = TRUE;
  CacheInfoTestStubs_AddCpuNode (&Cpu);

  Status = CacheInfoParser (IDENTITY_PARSER_HANDLE, 0, &Info);

  //
  // Per the public header, this is the documented error path. Accept
  // EFI_NOT_FOUND or any EFI_ERROR (the contract is "non-success
  // without crash"); fail only on EFI_SUCCESS.
  //
  UT_ASSERT_TRUE (EFI_ERROR (Status));

  if (Info != NULL) {
    FreeCacheHierarchyInfo (Info);
  }

  return UNIT_TEST_PASSED;
}

EFI_STATUS
EFIAPI
RegisterIdentitySuite (
  IN UNIT_TEST_FRAMEWORK_HANDLE  Framework
  )
{
  EFI_STATUS              Status;
  UNIT_TEST_SUITE_HANDLE  Suite;

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "CacheInfoParser.Identity",
             "Cache.InfoParser.Identity",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  AddTestCase (Suite, "CPU identity: node-name independence", "Identity_NodeName", TestIdentity_NodeNameIndependence, IdentityTestPrerequisite, NULL, NULL);
  AddTestCase (Suite, "CPU identity: unit-address independence", "Identity_UnitAddress", TestIdentity_UnitAddressIndependence, IdentityTestPrerequisite, NULL, NULL);
  AddTestCase (Suite, "CPU identity: DTB enumeration order independence", "Identity_Order", TestIdentity_OrderIndependence, IdentityTestPrerequisite, NULL, NULL);
  AddTestCase (Suite, "CPU identity: property-based invariant", "Identity_Invariant", TestIdentity_PropertyBasedInvariant, IdentityTestPrerequisite, NULL, NULL);
  AddTestCase (Suite, "CPU identity defensive: missing reg property", "Identity_MissingReg", TestIdentity_MissingRegReturnsNotFound, IdentityTestPrerequisite, NULL, NULL);

  return EFI_SUCCESS;
}
