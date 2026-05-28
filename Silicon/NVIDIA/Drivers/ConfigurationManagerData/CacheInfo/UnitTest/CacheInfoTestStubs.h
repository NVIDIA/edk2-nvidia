/** @file
  Shared programmable stub control API for the CacheInfoParser host tests.

  This header exposes:
    - A queue-driven control API for the MpCoreInfoLib stubs (each call to
      MpCoreInfoGetPlatformInfo / MpCoreInfoGetProcessorIdFromIndex /
      MpCoreInfoGetProcessorLocation pops its return values via cmocka
      will_return()).
    - A registry API for synthetic DTB cache nodes and CPU nodes; the
      DeviceTreeHelperLib stubs walk this registry instead of a real FDT.
    - A capture API for the NvCmObjectDescUtility stubs so tests can assert
      what CmObj got registered (CacheInfo / CmRef / Metadata) and what
      tokens were emitted.
    - A chip-id override for TegraGetChipID().
    - A reset helper to clear all queued / registered / captured state
      between tests.

  All structures are intentionally simple POD: tests fill them inline
  during Arrange, and the stubs read them during Act.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef CACHE_INFO_TEST_STUBS_H_
#define CACHE_INFO_TEST_STUBS_H_

#include <Uefi.h>
#include <ConfigurationManagerObject.h>
#include <Library/DeviceTreeHelperLib.h>

//
// Sizing for the in-memory registries and capture buffers. Sized generously
// to cover the topology + capture needs of every vector in the suite
// (largest is the 4-CPU node-name independence test plus per-CPU L1/L2 plus
// shared L3 = ~16 cache nodes, ~12 CmObj registrations, ~10 MpCoreInfo
// queue entries).
//
#define CACHEINFO_TEST_MAX_CACHE_NODES   32
#define CACHEINFO_TEST_MAX_CPU_NODES     16
#define CACHEINFO_TEST_MAX_CM_RECORDS    64
#define CACHEINFO_TEST_MAX_TOKEN_ALLOCS  16

//
// Synthetic DTB cache-node descriptor consumed by the
// DeviceTreeHelperLib stubs. Mirrors the subset of
// NVIDIA_DEVICE_TREE_CACHE_DATA the parser reads.
//
typedef struct CacheInfoTestDtbCacheNode {
  INT32                            NodeOffset;    // unique synthetic offset
  UINT32                           Phandle;
  NVIDIA_DEVICE_TREE_CACHE_TYPE    Type;
  UINT32                           CacheLevel;
  UINT32                           CacheSize;
  UINT32                           CacheSets;
  UINT32                           CacheBlockSize;
  UINT32                           CacheLineSize;
  UINT32                           NextLevelPhandle; // 0 == terminator
  BOOLEAN                          Present;          // FALSE => slot empty
} CACHEINFO_TEST_DTB_CACHE_NODE;

//
// Synthetic DTB CPU-node descriptor consumed by the
// DeviceTreeHelperLib stubs.
//
typedef struct CacheInfoTestDtbCpuNode {
  INT32      NodeOffset;
  UINT64     Reg;            // value returned for the "reg" property
  BOOLEAN    RegMissing;     // TRUE => DeviceTreeGetNodePropertyValue64("reg") returns EFI_NOT_FOUND
  UINT32     L1CachePhandle; // optional next-level-cache from CPU node
  BOOLEAN    Present;
} CACHEINFO_TEST_DTB_CPU_NODE;

//
// One MpCoreInfo platform-info reply queued by a test.
//
typedef struct CacheInfoTestMpPlatformInfo {
  UINT32        NumEnabledCores;
  UINT32        MaxSocket;
  UINT32        MaxCluster;
  UINT32        MaxCore;
  UINT32        MaxThread;
  EFI_STATUS    Status;
} CACHEINFO_TEST_MP_PLATFORM_INFO;

//
// One MpCoreInfo per-core mapping queued by a test.
//
typedef struct CacheInfoTestMpCoreMapping {
  UINT32    Index;
  UINT64    ProcessorId;
  UINT32    Socket;
  UINT32    Cluster;
  UINT32    Core;
  UINT32    Thread;
} CACHEINFO_TEST_MP_CORE_MAPPING;

//
// CmObj registration capture record.
//
typedef struct CacheInfoTestCmRecord {
  CM_OBJECT_ID    ObjectId;
  CONST VOID      *Data;        // pointer captured AS-IS; not deep-copied
  UINT32          Size;
  UINT32          Count;        // 1 for AddSingle, N for AddMultiple*
  BOOLEAN         TokenMapNull; // TRUE if WithTokens called with NULL map
  BOOLEAN         IsAddSingle;
  BOOLEAN         IsAddMultipleWithTokens;
  BOOLEAN         IsAddMultipleGetTokens;
} CACHEINFO_TEST_CM_RECORD;

//
// =========================================================================
// Reset
// =========================================================================
//

/**
  Reset all stub queues, registries, captures, and overrides to a clean
  baseline. Call from each test's prerequisite hook.
**/
VOID
CacheInfoTestStubs_Reset (
  VOID
  );

//
// =========================================================================
// TegraPlatformInfoLib
// =========================================================================
//

/**
  Override the value returned by TegraGetChipID(). Default is 0xFFFF
  (non-TH500, matches the existing inline stub).
**/
VOID
CacheInfoTestStubs_SetChipId (
  UINT32  ChipId
  );

//
// =========================================================================
// MpCoreInfoLib
// =========================================================================
//

/**
  Queue one reply for MpCoreInfoGetPlatformInfo. Each call pops the next
  queued reply in FIFO order. If the queue is empty, the stub returns the
  default Status (EFI_DEVICE_ERROR by default; see
  CacheInfoTestStubs_SetMpDefaultPlatformInfoStatus).
**/
VOID
CacheInfoTestStubs_QueueMpPlatformInfo (
  CONST CACHEINFO_TEST_MP_PLATFORM_INFO  *Reply
  );

/**
  Set the default MpCoreInfoGetPlatformInfo return status used when the
  queue is empty. The default is EFI_DEVICE_ERROR so that the
  pre-existing TestCacheInfo_MpCoreInfoFails regression keeps passing
  without any per-test setup.
**/
VOID
CacheInfoTestStubs_SetMpDefaultPlatformInfoStatus (
  EFI_STATUS  Status
  );

/**
  Add one (Index -> ProcessorId, Socket, Cluster, Core, Thread) mapping
  that MpCoreInfoGetProcessorIdFromIndex and
  MpCoreInfoGetProcessorLocation will use.
**/
VOID
CacheInfoTestStubs_AddMpCoreMapping (
  CONST CACHEINFO_TEST_MP_CORE_MAPPING  *Mapping
  );

//
// =========================================================================
// DeviceTreeHelperLib
// =========================================================================
//

/**
  Register a synthetic DTB cache node. The DeviceTreeHelperLib stubs will
  surface this node via DeviceTreeGetCacheData / DeviceTreeGetNodeByPHandle
  / DeviceTreeGetNodePHandle.
**/
VOID
CacheInfoTestStubs_AddCacheNode (
  CONST CACHEINFO_TEST_DTB_CACHE_NODE  *Node
  );

/**
  Register a synthetic DTB CPU node. The DeviceTreeHelperLib stubs will
  surface this CPU via DeviceTreeGetNextCpuNode and
  DeviceTreeGetNodePropertyValue64("reg").
**/
VOID
CacheInfoTestStubs_AddCpuNode (
  CONST CACHEINFO_TEST_DTB_CPU_NODE  *Node
  );

/**
  Override the value DeviceTreeGetCompatibleNodeCount returns for
  CompatibleInfo == cache-compatible. Defaults to the count of registered
  cache nodes.
**/
VOID
CacheInfoTestStubs_SetCompatibleCacheNodeCount (
  UINT32      Count,
  EFI_STATUS  Status
  );

//
// =========================================================================
// NvCmObjectDescUtility — capture + injectable returns
// =========================================================================
//

/**
  Push one EFI_STATUS that NvAddSingleCmObj will return on its next
  invocation, in FIFO order. When the queue is empty, the stub returns
  EFI_SUCCESS.
**/
VOID
CacheInfoTestStubs_QueueNvAddSingleStatus (
  EFI_STATUS  Status
  );

/**
  Push one EFI_STATUS that NvAllocateCmTokens will return on its next
  invocation. When the queue is empty, the stub returns EFI_SUCCESS and
  produces a deterministic per-call token map.
**/
VOID
CacheInfoTestStubs_QueueNvAllocateTokensStatus (
  EFI_STATUS  Status
  );

/**
  Get the number of capture records currently held.
**/
UINT32
CacheInfoTestStubs_GetCmRecordCount (
  VOID
  );

/**
  Get a pointer to a specific capture record by index. Returns NULL when
  Index is out of range.
**/
CONST CACHEINFO_TEST_CM_RECORD *
CacheInfoTestStubs_GetCmRecord (
  UINT32  Index
  );

/**
  Count how many capture records have a given ObjectId.
**/
UINT32
CacheInfoTestStubs_CountCmRecordsByObjectId (
  CM_OBJECT_ID  ObjectId
  );

/**
  Sum the Count field across all capture records that match the given
  ObjectId. Use this when the parser registers multiple instances via a
  single NvAddMultipleCmObj* call (Desc.Count = N) — counting record
  entries would undercount; this helper returns the total instance count
  visible to downstream consumers.
**/
UINT32
CacheInfoTestStubs_SumCmRecordCountByObjectId (
  CM_OBJECT_ID  ObjectId
  );

/**
  Count how many NvAddMultipleCmObjWithTokens calls were made with a NULL
  ElementTokenMap argument. Used by the token-map allocation-failure
  bug-verification test.
**/
UINT32
CacheInfoTestStubs_CountNullTokenMapCalls (
  VOID
  );

/**
  Count how many NvAllocateCmTokens calls happened.
**/
UINT32
CacheInfoTestStubs_GetNvAllocateTokensCallCount (
  VOID
  );

#endif // CACHE_INFO_TEST_STUBS_H_
