/** @file
  Programmable stubs for the CacheInfoParser host tests.

  Provides linker-visible definitions for:
    - MpCoreInfoLib            (queue-driven)
    - DeviceTreeHelperLib      (registry-driven for cache/CPU nodes)
    - NvCmObjectDescUtility    (capture-driven + injectable returns)
    - TegraPlatformInfoLib     (single overridable chip id)

  The control surface is exported via CacheInfoTestStubs.h.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/MpCoreInfoLib.h>
#include <Library/NvCmObjectDescUtility.h>
#include <Library/TegraPlatformInfoLib.h>

#include "CacheInfoTestStubs.h"

//
// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
//

//
// TegraPlatformInfoLib
//
STATIC UINT32  mChipId = 0xFFFF;

//
// MpCoreInfoLib
//
STATIC CACHEINFO_TEST_MP_PLATFORM_INFO  mMpPlatformInfoQueue[CACHEINFO_TEST_MAX_CM_RECORDS];
STATIC UINT32                           mMpPlatformInfoQueueHead;
STATIC UINT32                           mMpPlatformInfoQueueTail;
STATIC EFI_STATUS                       mMpDefaultPlatformInfoStatus = EFI_DEVICE_ERROR;

STATIC CACHEINFO_TEST_MP_CORE_MAPPING  mMpCoreMappings[CACHEINFO_TEST_MAX_CPU_NODES];
STATIC UINT32                          mMpCoreMappingCount;

//
// DeviceTreeHelperLib
//
STATIC CACHEINFO_TEST_DTB_CACHE_NODE  mCacheNodes[CACHEINFO_TEST_MAX_CACHE_NODES];
STATIC UINT32                         mCacheNodeCount;

STATIC CACHEINFO_TEST_DTB_CPU_NODE  mCpuNodes[CACHEINFO_TEST_MAX_CPU_NODES];
STATIC UINT32                       mCpuNodeCount;

STATIC UINT32      mCompatibleCacheCount;
STATIC BOOLEAN     mCompatibleCacheCountOverridden;
STATIC EFI_STATUS  mCompatibleCacheCountStatus = EFI_SUCCESS;

//
// NvCmObjectDescUtility — capture + injection
//
STATIC CACHEINFO_TEST_CM_RECORD  mCmRecords[CACHEINFO_TEST_MAX_CM_RECORDS];
STATIC UINT32                    mCmRecordCount;

STATIC EFI_STATUS  mNvAddSingleStatusQueue[CACHEINFO_TEST_MAX_CM_RECORDS];
STATIC UINT32      mNvAddSingleQueueHead;
STATIC UINT32      mNvAddSingleQueueTail;

STATIC EFI_STATUS  mNvAllocateTokensStatusQueue[CACHEINFO_TEST_MAX_TOKEN_ALLOCS];
STATIC UINT32      mNvAllocateTokensQueueHead;
STATIC UINT32      mNvAllocateTokensQueueTail;
STATIC UINT32      mNvAllocateTokensCallCount;
STATIC UINT32      mNvAllocateTokensNextTokenSeed = 0x10000;

STATIC UINT32  mNullTokenMapCalls;

//
// ---------------------------------------------------------------------------
// Reset
// ---------------------------------------------------------------------------
//

VOID
CacheInfoTestStubs_Reset (
  VOID
  )
{
  mChipId = 0xFFFF;

  ZeroMem (mMpPlatformInfoQueue, sizeof (mMpPlatformInfoQueue));
  mMpPlatformInfoQueueHead     = 0;
  mMpPlatformInfoQueueTail     = 0;
  mMpDefaultPlatformInfoStatus = EFI_DEVICE_ERROR;

  ZeroMem (mMpCoreMappings, sizeof (mMpCoreMappings));
  mMpCoreMappingCount = 0;

  ZeroMem (mCacheNodes, sizeof (mCacheNodes));
  mCacheNodeCount = 0;

  ZeroMem (mCpuNodes, sizeof (mCpuNodes));
  mCpuNodeCount = 0;

  mCompatibleCacheCount           = 0;
  mCompatibleCacheCountOverridden = FALSE;
  mCompatibleCacheCountStatus     = EFI_SUCCESS;

  ZeroMem (mCmRecords, sizeof (mCmRecords));
  mCmRecordCount = 0;

  ZeroMem (mNvAddSingleStatusQueue, sizeof (mNvAddSingleStatusQueue));
  mNvAddSingleQueueHead = 0;
  mNvAddSingleQueueTail = 0;

  ZeroMem (mNvAllocateTokensStatusQueue, sizeof (mNvAllocateTokensStatusQueue));
  mNvAllocateTokensQueueHead     = 0;
  mNvAllocateTokensQueueTail     = 0;
  mNvAllocateTokensCallCount     = 0;
  mNvAllocateTokensNextTokenSeed = 0x10000;

  mNullTokenMapCalls = 0;
}

//
// ---------------------------------------------------------------------------
// TegraPlatformInfoLib
// ---------------------------------------------------------------------------
//

VOID
CacheInfoTestStubs_SetChipId (
  UINT32  ChipId
  )
{
  mChipId = ChipId;
}

UINT32
TegraGetChipID (
  VOID
  )
{
  return mChipId;
}

//
// ---------------------------------------------------------------------------
// MpCoreInfoLib
// ---------------------------------------------------------------------------
//

VOID
CacheInfoTestStubs_QueueMpPlatformInfo (
  CONST CACHEINFO_TEST_MP_PLATFORM_INFO  *Reply
  )
{
  if (Reply == NULL) {
    return;
  }

  if (mMpPlatformInfoQueueTail >= CACHEINFO_TEST_MAX_CM_RECORDS) {
    return;
  }

  CopyMem (
    &mMpPlatformInfoQueue[mMpPlatformInfoQueueTail],
    Reply,
    sizeof (*Reply)
    );
  mMpPlatformInfoQueueTail++;
}

VOID
CacheInfoTestStubs_SetMpDefaultPlatformInfoStatus (
  EFI_STATUS  Status
  )
{
  mMpDefaultPlatformInfoStatus = Status;
}

VOID
CacheInfoTestStubs_AddMpCoreMapping (
  CONST CACHEINFO_TEST_MP_CORE_MAPPING  *Mapping
  )
{
  if (Mapping == NULL) {
    return;
  }

  if (mMpCoreMappingCount >= CACHEINFO_TEST_MAX_CPU_NODES) {
    return;
  }

  CopyMem (
    &mMpCoreMappings[mMpCoreMappingCount],
    Mapping,
    sizeof (*Mapping)
    );
  mMpCoreMappingCount++;
}

EFI_STATUS
EFIAPI
MpCoreInfoGetPlatformInfo (
  OUT UINT32  *NumEnabledCores    OPTIONAL,
  OUT UINT32  *MaxSocket          OPTIONAL,
  OUT UINT32  *MaxCluster         OPTIONAL,
  OUT UINT32  *MaxCore            OPTIONAL,
  OUT UINT32  *MaxThread          OPTIONAL
  )
{
  CACHEINFO_TEST_MP_PLATFORM_INFO  Reply;

  if (mMpPlatformInfoQueueHead < mMpPlatformInfoQueueTail) {
    Reply = mMpPlatformInfoQueue[mMpPlatformInfoQueueHead];
    mMpPlatformInfoQueueHead++;
  } else {
    ZeroMem (&Reply, sizeof (Reply));
    Reply.Status = mMpDefaultPlatformInfoStatus;
  }

  if (NumEnabledCores != NULL) {
    *NumEnabledCores = Reply.NumEnabledCores;
  }

  if (MaxSocket != NULL) {
    *MaxSocket = Reply.MaxSocket;
  }

  if (MaxCluster != NULL) {
    *MaxCluster = Reply.MaxCluster;
  }

  if (MaxCore != NULL) {
    *MaxCore = Reply.MaxCore;
  }

  if (MaxThread != NULL) {
    *MaxThread = Reply.MaxThread;
  }

  return Reply.Status;
}

EFI_STATUS
EFIAPI
MpCoreInfoGetProcessorIdFromIndex (
  IN  UINT32  Index,
  OUT UINT64  *ProcessorId
  )
{
  UINT32  I;

  if (ProcessorId == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  for (I = 0; I < mMpCoreMappingCount; I++) {
    if (mMpCoreMappings[I].Index == Index) {
      *ProcessorId = mMpCoreMappings[I].ProcessorId;
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
MpCoreInfoGetProcessorLocation (
  IN  UINT64  ProcessorId,
  OUT UINT32  *Socket   OPTIONAL,
  OUT UINT32  *Cluster  OPTIONAL,
  OUT UINT32  *Core     OPTIONAL,
  OUT UINT32  *Thread   OPTIONAL
  )
{
  UINT32  I;

  for (I = 0; I < mMpCoreMappingCount; I++) {
    if (mMpCoreMappings[I].ProcessorId == ProcessorId) {
      if (Socket != NULL) {
        *Socket = mMpCoreMappings[I].Socket;
      }

      if (Cluster != NULL) {
        *Cluster = mMpCoreMappings[I].Cluster;
      }

      if (Core != NULL) {
        *Core = mMpCoreMappings[I].Core;
      }

      if (Thread != NULL) {
        *Thread = mMpCoreMappings[I].Thread;
      }

      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
MpCoreInfoIsProcessorEnabled (
  IN  UINT64  ProcessorId
  )
{
  UINT32  I;

  //
  // A processor is considered enabled if the test has registered a
  // mapping for it via CacheInfoTestStubs_AddMpCoreMapping. Tests that
  // want to model a registered-but-disabled processor can add a
  // dedicated flag to CACHEINFO_TEST_MP_CORE_MAPPING and gate this here;
  // no current vector needs that, so we keep the binary "known => enabled"
  // semantics.
  //
  for (I = 0; I < mMpCoreMappingCount; I++) {
    if (mMpCoreMappings[I].ProcessorId == ProcessorId) {
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

//
// ---------------------------------------------------------------------------
// DeviceTreeHelperLib
// ---------------------------------------------------------------------------
//

VOID
CacheInfoTestStubs_AddCacheNode (
  CONST CACHEINFO_TEST_DTB_CACHE_NODE  *Node
  )
{
  if (Node == NULL) {
    return;
  }

  if (mCacheNodeCount >= CACHEINFO_TEST_MAX_CACHE_NODES) {
    return;
  }

  CopyMem (&mCacheNodes[mCacheNodeCount], Node, sizeof (*Node));
  mCacheNodes[mCacheNodeCount].Present = TRUE;
  mCacheNodeCount++;
}

VOID
CacheInfoTestStubs_AddCpuNode (
  CONST CACHEINFO_TEST_DTB_CPU_NODE  *Node
  )
{
  if (Node == NULL) {
    return;
  }

  if (mCpuNodeCount >= CACHEINFO_TEST_MAX_CPU_NODES) {
    return;
  }

  CopyMem (&mCpuNodes[mCpuNodeCount], Node, sizeof (*Node));
  mCpuNodes[mCpuNodeCount].Present = TRUE;
  mCpuNodeCount++;
}

VOID
CacheInfoTestStubs_SetCompatibleCacheNodeCount (
  UINT32      Count,
  EFI_STATUS  Status
  )
{
  mCompatibleCacheCount           = Count;
  mCompatibleCacheCountOverridden = TRUE;
  mCompatibleCacheCountStatus     = Status;
}

EFI_STATUS
EFIAPI
DeviceTreeGetCompatibleNodeCount (
  IN      CONST CHAR8   **CompatibleInfo,
  OUT           UINT32  *NodeCount
  )
{
  if (NodeCount == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (mCompatibleCacheCountOverridden) {
    *NodeCount = mCompatibleCacheCount;
    return mCompatibleCacheCountStatus;
  }

  *NodeCount = mCacheNodeCount;
  return (mCacheNodeCount > 0) ? EFI_SUCCESS : EFI_NOT_FOUND;
}

//
// Iterate registered cache nodes in registration order.
//
EFI_STATUS
EFIAPI
DeviceTreeGetNextCompatibleNode (
  IN      CONST CHAR8  **CompatibleInfo,
  IN OUT        INT32  *NodeOffset
  )
{
  UINT32  I;

  if (NodeOffset == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (mCacheNodeCount == 0) {
    return EFI_NOT_FOUND;
  }

  //
  // *NodeOffset == -1 (initial sentinel used by the parser) means "start
  // from the first". Otherwise advance past the current.
  //
  if (*NodeOffset < 0) {
    *NodeOffset = mCacheNodes[0].NodeOffset;
    return EFI_SUCCESS;
  }

  for (I = 0; I < mCacheNodeCount; I++) {
    if (mCacheNodes[I].NodeOffset == *NodeOffset) {
      if ((I + 1) < mCacheNodeCount) {
        *NodeOffset = mCacheNodes[I + 1].NodeOffset;
        return EFI_SUCCESS;
      }

      return EFI_NOT_FOUND;
    }
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNextCpuNode (
  IN OUT INT32  *NodeOffset
  )
{
  UINT32  I;

  if (NodeOffset == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (mCpuNodeCount == 0) {
    return EFI_NOT_FOUND;
  }

  if (*NodeOffset < 0) {
    *NodeOffset = mCpuNodes[0].NodeOffset;
    return EFI_SUCCESS;
  }

  for (I = 0; I < mCpuNodeCount; I++) {
    if (mCpuNodes[I].NodeOffset == *NodeOffset) {
      if ((I + 1) < mCpuNodeCount) {
        *NodeOffset = mCpuNodes[I + 1].NodeOffset;
        return EFI_SUCCESS;
      }

      return EFI_NOT_FOUND;
    }
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodePropertyValue64 (
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Property,
  OUT UINT64       *PropertyValue
  )
{
  UINT32  I;

  if ((PropertyValue == NULL) || (Property == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  for (I = 0; I < mCpuNodeCount; I++) {
    if (mCpuNodes[I].NodeOffset != NodeOffset) {
      continue;
    }

    if ((Property[0] == 'r') && (Property[1] == 'e') && (Property[2] == 'g') && (Property[3] == '\0')) {
      if (mCpuNodes[I].RegMissing) {
        return EFI_NOT_FOUND;
      }

      *PropertyValue = mCpuNodes[I].Reg;
      return EFI_SUCCESS;
    }

    return EFI_NOT_FOUND;
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetCacheData (
  IN     INT32                          NodeOffset,
  IN OUT NVIDIA_DEVICE_TREE_CACHE_DATA  *CacheData
  )
{
  UINT32  I;
  UINT32  J;

  if (CacheData == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  //
  // First pass: NodeOffset names a registered cache node (compatible="cache").
  // This is the path used by GetCacheNodeData for the cache-compatible walk.
  //
  for (I = 0; I < mCacheNodeCount; I++) {
    if (mCacheNodes[I].NodeOffset != NodeOffset) {
      continue;
    }

    CacheData->Type           = mCacheNodes[I].Type;
    CacheData->CacheId        = mCacheNodes[I].Phandle;
    CacheData->CacheLevel     = mCacheNodes[I].CacheLevel;
    CacheData->CacheSize      = mCacheNodes[I].CacheSize;
    CacheData->CacheSets      = mCacheNodes[I].CacheSets;
    CacheData->CacheBlockSize = mCacheNodes[I].CacheBlockSize;
    CacheData->CacheLineSize  = mCacheNodes[I].CacheLineSize;
    CacheData->NextLevelCache = mCacheNodes[I].NextLevelPhandle;
    return EFI_SUCCESS;
  }

  //
  // Second pass: NodeOffset names a registered CPU node. The parser's
  // GetCpuCacheNodeData asks for cache geometry using a CPU node's offset
  // (modelling DTBs where I/D cache properties live on the CPU node or
  // its inline cache child). We follow L1CachePhandle to a registered
  // cache node and return that geometry. The caller pre-sets
  // CacheData->Type to ICACHE or DCACHE before calling — preserve it.
  //
  for (I = 0; I < mCpuNodeCount; I++) {
    if (mCpuNodes[I].NodeOffset != NodeOffset) {
      continue;
    }

    for (J = 0; J < mCacheNodeCount; J++) {
      if (mCacheNodes[J].Phandle != mCpuNodes[I].L1CachePhandle) {
        continue;
      }

      //
      // Preserve caller's Type (ICACHE/DCACHE pre-set in
      // CreateCacheNodeFromOffset).
      //
      CacheData->CacheId        = mCacheNodes[J].Phandle;
      CacheData->CacheLevel     = mCacheNodes[J].CacheLevel;
      CacheData->CacheSize      = mCacheNodes[J].CacheSize;
      CacheData->CacheSets      = mCacheNodes[J].CacheSets;
      CacheData->CacheBlockSize = mCacheNodes[J].CacheBlockSize;
      CacheData->CacheLineSize  = mCacheNodes[J].CacheLineSize;
      CacheData->NextLevelCache = mCacheNodes[J].NextLevelPhandle;
      return EFI_SUCCESS;
    }

    //
    // CPU node registered but L1CachePhandle does not resolve.
    //
    return EFI_NOT_FOUND;
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodeByPHandle (
  IN  UINT32  NodePHandle,
  OUT INT32   *NodeOffset
  )
{
  UINT32  I;

  if (NodeOffset == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  for (I = 0; I < mCacheNodeCount; I++) {
    if (mCacheNodes[I].Phandle == NodePHandle) {
      *NodeOffset = mCacheNodes[I].NodeOffset;
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodePHandle (
  IN  INT32   NodeOffset,
  OUT UINT32  *NodePHandle
  )
{
  UINT32  I;

  if (NodePHandle == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  for (I = 0; I < mCacheNodeCount; I++) {
    if (mCacheNodes[I].NodeOffset == NodeOffset) {
      *NodePHandle = mCacheNodes[I].Phandle;
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

//
// ---------------------------------------------------------------------------
// NvCmObjectDescUtility — capture + injectable returns
// ---------------------------------------------------------------------------
//

VOID
CacheInfoTestStubs_QueueNvAddSingleStatus (
  EFI_STATUS  Status
  )
{
  if (mNvAddSingleQueueTail >= CACHEINFO_TEST_MAX_CM_RECORDS) {
    return;
  }

  mNvAddSingleStatusQueue[mNvAddSingleQueueTail++] = Status;
}

VOID
CacheInfoTestStubs_QueueNvAllocateTokensStatus (
  EFI_STATUS  Status
  )
{
  if (mNvAllocateTokensQueueTail >= CACHEINFO_TEST_MAX_TOKEN_ALLOCS) {
    return;
  }

  mNvAllocateTokensStatusQueue[mNvAllocateTokensQueueTail++] = Status;
}

UINT32
CacheInfoTestStubs_GetCmRecordCount (
  VOID
  )
{
  return mCmRecordCount;
}

CONST CACHEINFO_TEST_CM_RECORD *
CacheInfoTestStubs_GetCmRecord (
  UINT32  Index
  )
{
  if (Index >= mCmRecordCount) {
    return NULL;
  }

  return &mCmRecords[Index];
}

UINT32
CacheInfoTestStubs_CountCmRecordsByObjectId (
  CM_OBJECT_ID  ObjectId
  )
{
  UINT32  I;
  UINT32  Count;

  Count = 0;
  for (I = 0; I < mCmRecordCount; I++) {
    if (mCmRecords[I].ObjectId == ObjectId) {
      Count++;
    }
  }

  return Count;
}

UINT32
CacheInfoTestStubs_SumCmRecordCountByObjectId (
  CM_OBJECT_ID  ObjectId
  )
{
  UINT32  I;
  UINT32  Sum;

  Sum = 0;
  for (I = 0; I < mCmRecordCount; I++) {
    if (mCmRecords[I].ObjectId == ObjectId) {
      Sum += mCmRecords[I].Count;
    }
  }

  return Sum;
}

UINT32
CacheInfoTestStubs_CountNullTokenMapCalls (
  VOID
  )
{
  return mNullTokenMapCalls;
}

UINT32
CacheInfoTestStubs_GetNvAllocateTokensCallCount (
  VOID
  )
{
  return mNvAllocateTokensCallCount;
}

EFI_STATUS
EFIAPI
NvAddSingleCmObj (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        CM_OBJECT_ID           ObjectId,
  IN        VOID                   *Data,
  IN        UINT32                 Size,
  OUT       CM_OBJECT_TOKEN        *Token    OPTIONAL
  )
{
  EFI_STATUS  Status;

  if (mCmRecordCount < CACHEINFO_TEST_MAX_CM_RECORDS) {
    mCmRecords[mCmRecordCount].ObjectId    = ObjectId;
    mCmRecords[mCmRecordCount].Data        = Data;
    mCmRecords[mCmRecordCount].Size        = Size;
    mCmRecords[mCmRecordCount].Count       = 1;
    mCmRecords[mCmRecordCount].IsAddSingle = TRUE;
    mCmRecordCount++;
  }

  if (mNvAddSingleQueueHead < mNvAddSingleQueueTail) {
    Status = mNvAddSingleStatusQueue[mNvAddSingleQueueHead++];
  } else {
    Status = EFI_SUCCESS;
  }

  if ((Token != NULL) && !EFI_ERROR (Status)) {
    *Token = (CM_OBJECT_TOKEN)(mCmRecordCount + 0x20000);
  }

  return Status;
}

EFI_STATUS
EFIAPI
NvAddMultipleCmObjGetTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN  CONST CM_OBJ_DESCRIPTOR      *CmObjDesc,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr OPTIONAL,
  OUT       CM_OBJECT_TOKEN        *TokenPtr OPTIONAL
  )
{
  if (mCmRecordCount < CACHEINFO_TEST_MAX_CM_RECORDS) {
    if (CmObjDesc != NULL) {
      mCmRecords[mCmRecordCount].ObjectId = CmObjDesc->ObjectId;
      mCmRecords[mCmRecordCount].Data     = CmObjDesc->Data;
      mCmRecords[mCmRecordCount].Size     = CmObjDesc->Size;
      mCmRecords[mCmRecordCount].Count    = CmObjDesc->Count;
    }

    mCmRecords[mCmRecordCount].IsAddMultipleGetTokens = TRUE;
    mCmRecordCount++;
  }

  if (TokenMapPtr != NULL) {
    *TokenMapPtr = NULL;
  }

  if (TokenPtr != NULL) {
    *TokenPtr = (CM_OBJECT_TOKEN)(mCmRecordCount + 0x30000);
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvAddMultipleCmObjWithTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN  CONST CM_OBJ_DESCRIPTOR      *CmObjDesc,
  IN        CM_OBJECT_TOKEN        *TokenMap,
  IN        CM_OBJECT_TOKEN        Token
  )
{
  if (mCmRecordCount < CACHEINFO_TEST_MAX_CM_RECORDS) {
    if (CmObjDesc != NULL) {
      mCmRecords[mCmRecordCount].ObjectId = CmObjDesc->ObjectId;
      mCmRecords[mCmRecordCount].Data     = CmObjDesc->Data;
      mCmRecords[mCmRecordCount].Size     = CmObjDesc->Size;
      mCmRecords[mCmRecordCount].Count    = CmObjDesc->Count;
    }

    mCmRecords[mCmRecordCount].IsAddMultipleWithTokens = TRUE;
    mCmRecords[mCmRecordCount].TokenMapNull            = (TokenMap == NULL);
    mCmRecordCount++;
  }

  if (TokenMap == NULL) {
    mNullTokenMapCalls++;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvAllocateCmTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        UINT32                 Count,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr
  )
{
  EFI_STATUS       Status;
  CM_OBJECT_TOKEN  *Map;
  UINT32           I;

  mNvAllocateTokensCallCount++;

  if (mNvAllocateTokensQueueHead < mNvAllocateTokensQueueTail) {
    Status = mNvAllocateTokensStatusQueue[mNvAllocateTokensQueueHead++];
  } else {
    Status = EFI_SUCCESS;
  }

  if (EFI_ERROR (Status)) {
    if (TokenMapPtr != NULL) {
      *TokenMapPtr = NULL;
    }

    return Status;
  }

  if ((TokenMapPtr == NULL) || (Count == 0)) {
    if (TokenMapPtr != NULL) {
      *TokenMapPtr = NULL;
    }

    return EFI_SUCCESS;
  }

  //
  // Allocate via AllocateZeroPool so that MemoryAllocationStubLib's
  // MockAllocatePool() failure-injection counter can reach this site too.
  //
  Map = AllocateZeroPool (Count * sizeof (CM_OBJECT_TOKEN));
  if (Map == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  for (I = 0; I < Count; I++) {
    Map[I] = (CM_OBJECT_TOKEN)(mNvAllocateTokensNextTokenSeed++);
  }

  *TokenMapPtr = Map;
  return EFI_SUCCESS;
}
