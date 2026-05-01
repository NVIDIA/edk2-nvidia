/** @file

  Host-based unit tests for SmbiosParser().

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/MemoryAllocationLib.h>
#include <Library/UnitTestLib.h>
#include <Protocol/PciIo.h>

#include "../SmbiosParserPrivate.h"
#include "../SmbiosParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"
#include "../ConfigurationSmbiosType0/SmbiosType0Parser.h"
#include "../ConfigurationSmbiosType1/SmbiosType1Parser.h"
#include "../ConfigurationSmbiosType2/SmbiosType2Parser.h"
#include "../ConfigurationSmbiosType3/SmbiosType3Parser.h"
#include "../ConfigurationSmbiosProcSub/SmbiosProcSubParser.h"
#include "../ConfigurationSmbiosType8/SmbiosType8Parser.h"
#include "../ConfigurationSmbiosType9/SmbiosType9Parser.h"
#include "../ConfigurationSmbiosType11/SmbiosType11Parser.h"
#include "../ConfigurationSmbiosType13/SmbiosType13Parser.h"
#include "../ConfigurationSmbiosMem/SmbiosMemParser.h"
#include "../ConfigurationSmbiosType32/SmbiosType32Parser.h"
#include "../ConfigurationSmbiosType38/SmbiosType38Parser.h"
#include "../ConfigurationSmbiosType39/SmbiosType39Parser.h"
#include "../ConfigurationSmbiosType41/SmbiosType41Parser.h"
#include "../ConfigurationSmbiosType43/SmbiosType43Parser.h"
#include "../ConfigurationSmbiosType45/SmbiosType45Parser.h"

#define UNIT_TEST_NAME     "SmbiosParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_MAX_FDT_NODES      16
#define TEST_MAX_FDT_PROPS      64
#define TEST_MAX_PCI_DEVICES    4
#define TEST_MAX_CAPTURED_OBJS  8
#define TEST_PCIE_SBDF(s, b, d, f)  (((s) << 16) | ((b) << 8) | ((d) << 3) | (f))

typedef struct {
  CONST CHAR8    *Path;
  INT32          Offset;
  INT32          ParentOffset;
  CONST CHAR8    *Name;
} TEST_FDT_NODE;

typedef struct {
  INT32          NodeOffset;
  CONST CHAR8    *Name;
  CONST VOID     *Data;
  INT32          Length;
} TEST_FDT_PROPERTY;

typedef struct {
  EFI_HANDLE             Handle;
  EFI_PCI_IO_PROTOCOL    PciIo;
  UINTN                  Segment;
  UINTN                  Bus;
  UINTN                  Device;
  UINTN                  Function;
  UINT32                 ReadValue;
  EFI_STATUS             ReadStatus;
  EFI_STATUS             GetLocationStatus;
} TEST_PCI_DEVICE;

// ---------------------------------------------------------------------------
// Production Type 41 parser under test.
// ---------------------------------------------------------------------------

#include "../ConfigurationSmbiosType41/SmbiosType41Parser.c"

// ---------------------------------------------------------------------------
// Global stubs for symbols that SmbiosParser.c references externally.
// ---------------------------------------------------------------------------

static EFI_BOOT_SERVICES  mBootServices;
EFI_BOOT_SERVICES         *gBS = &mBootServices;

EFI_GUID  gEfiPciIoProtocolGuid = {
  0x4cf5b200, 0x68b8, 0x4ca5,
  { 0x9e,     0xec,   0xb2,  0x3e,0x3f, 0x50, 0x02, 0x9a }
};

// ---------------------------------------------------------------------------
// Configurable test state.
// ---------------------------------------------------------------------------

static EFI_STATUS                              mDtbLoadStatus = EFI_NOT_FOUND;
static UINT8                                   mDummyDtb[64]  = { 0 };
static TEST_FDT_NODE                           mFdtNodes[TEST_MAX_FDT_NODES];
static UINTN                                   mFdtNodeCount;
static TEST_FDT_PROPERTY                       mFdtProperties[TEST_MAX_FDT_PROPS];
static UINTN                                   mFdtPropertyCount;
static UINT32                                  mMmioReadValue;
static UINTN                                   mLastMmioReadAddress;
static EFI_STATUS                              mReadAllFrusStatus;
static FRU_DEVICE_INFO                         **mReadAllFrusInfo;
static UINT8                                   mReadAllFrusCount;
static UINTN                                   mReadAllFrusCallCount;
static EFI_STATUS                              mFreeAllFruRecordsStatus;
static UINTN                                   mFreeAllFruRecordsCallCount;
static TEST_PCI_DEVICE                         mPciDevices[TEST_MAX_PCI_DEVICES];
static UINTN                                   mPciDeviceCount;
static EFI_STATUS                              mLocateHandleBufferStatus;
static EFI_STATUS                              mHandleProtocolStatus;
static UINTN                                   mLocateHandleBufferCallCount;
static UINTN                                   mHandleProtocolCallCount;
static UINT32                                  mLastPciReadOffset;
static EFI_STATUS                              mNvAllocateCmTokensStatus;
static EFI_STATUS                              mNvAddMultipleCmObjWithTokensStatus;
static EFI_STATUS                              mNvAddMultipleCmObjGetTokensStatus;
static UINTN                                   mNvAllocateCmTokensCallCount;
static UINTN                                   mNvAddMultipleCmObjWithTokensCallCount;
static UINTN                                   mNvAddMultipleCmObjGetTokensCallCount;
static UINTN                                   mLastWithTokensCount;
static UINTN                                   mLastWithTokensSize;
static UINT32                                  mLastWithTokensObjectId;
static CM_OBJECT_TOKEN                         mLastWithTokensTokenMap[TEST_MAX_CAPTURED_OBJS];
static UINTN                                   mLastType41Count;
static CM_SMBIOS_ONBOARD_DEVICE_EXTENDED_INFO  mLastType41Info[TEST_MAX_CAPTURED_OBJS];
static UINTN                                   mLastTableListCount;
static CM_STD_OBJ_SMBIOS_TABLE_INFO            mLastTableList[TEST_MAX_CAPTURED_OBJS];

// Dummy parser handle (HW_INFO_PARSER_HANDLE is VOID *).
static UINTN  mHandleSentinel = 0x3077ABF8;

static
VOID
SetupBootServices (
  VOID
  );

static
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mFdtNodes, sizeof (mFdtNodes));
  ZeroMem (mFdtProperties, sizeof (mFdtProperties));
  ZeroMem (mPciDevices, sizeof (mPciDevices));
  ZeroMem (mLastWithTokensTokenMap, sizeof (mLastWithTokensTokenMap));
  ZeroMem (mLastType41Info, sizeof (mLastType41Info));
  ZeroMem (mLastTableList, sizeof (mLastTableList));

  mDtbLoadStatus                         = EFI_NOT_FOUND;
  mFdtNodeCount                          = 0;
  mFdtPropertyCount                      = 0;
  mMmioReadValue                         = 0;
  mLastMmioReadAddress                   = MAX_UINTN;
  mReadAllFrusStatus                     = EFI_NOT_FOUND;
  mReadAllFrusInfo                       = NULL;
  mReadAllFrusCount                      = 0;
  mReadAllFrusCallCount                  = 0;
  mFreeAllFruRecordsStatus               = EFI_SUCCESS;
  mFreeAllFruRecordsCallCount            = 0;
  mPciDeviceCount                        = 0;
  mLocateHandleBufferStatus              = EFI_SUCCESS;
  mHandleProtocolStatus                  = EFI_SUCCESS;
  mLocateHandleBufferCallCount           = 0;
  mHandleProtocolCallCount               = 0;
  mLastPciReadOffset                     = MAX_UINT32;
  mNvAllocateCmTokensStatus              = EFI_SUCCESS;
  mNvAddMultipleCmObjWithTokensStatus    = EFI_SUCCESS;
  mNvAddMultipleCmObjGetTokensStatus     = EFI_SUCCESS;
  mNvAllocateCmTokensCallCount           = 0;
  mNvAddMultipleCmObjWithTokensCallCount = 0;
  mNvAddMultipleCmObjGetTokensCallCount  = 0;
  mLastWithTokensCount                   = 0;
  mLastWithTokensSize                    = 0;
  mLastWithTokensObjectId                = 0;
  mLastType41Count                       = 0;
  mLastTableListCount                    = 0;

  SetupBootServices ();
}

static
VOID
AddFdtPath (
  IN CONST CHAR8  *Path,
  IN INT32        Offset
  )
{
  if (mFdtNodeCount >= TEST_MAX_FDT_NODES) {
    return;
  }

  mFdtNodes[mFdtNodeCount].Path   = Path;
  mFdtNodes[mFdtNodeCount].Offset = Offset;
  mFdtNodeCount++;
}

static
VOID
AddFdtSubnode (
  IN INT32        ParentOffset,
  IN CONST CHAR8  *Name,
  IN INT32        Offset
  )
{
  if (mFdtNodeCount >= TEST_MAX_FDT_NODES) {
    return;
  }

  mFdtNodes[mFdtNodeCount].ParentOffset = ParentOffset;
  mFdtNodes[mFdtNodeCount].Name         = Name;
  mFdtNodes[mFdtNodeCount].Offset       = Offset;
  mFdtNodeCount++;
}

static
VOID
AddFdtProperty (
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN CONST VOID   *Data,
  IN INT32        Length
  )
{
  if (mFdtPropertyCount >= TEST_MAX_FDT_PROPS) {
    return;
  }

  mFdtProperties[mFdtPropertyCount].NodeOffset = NodeOffset;
  mFdtProperties[mFdtPropertyCount].Name       = Name;
  mFdtProperties[mFdtPropertyCount].Data       = Data;
  mFdtProperties[mFdtPropertyCount].Length     = Length;
  mFdtPropertyCount++;
}

static
VOID
AddFdtStringProperty (
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN CONST CHAR8  *Value
  )
{
  AddFdtProperty (NodeOffset, Name, Value, (INT32)AsciiStrSize (Value));
}

static
VOID
AddFdtU32Property (
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN UINT32       *Value
  )
{
  AddFdtProperty (NodeOffset, Name, Value, sizeof (*Value));
}

static
VOID
ConfigurePciDevice (
  IN UINTN   Index,
  IN UINTN   Segment,
  IN UINTN   Bus,
  IN UINTN   Device,
  IN UINTN   Function,
  IN UINT32  ReadValue
  )
{
  if (Index >= TEST_MAX_PCI_DEVICES) {
    return;
  }

  mPciDevices[Index].Handle            = (EFI_HANDLE)(UINTN)(Index + 1);
  mPciDevices[Index].Segment           = Segment;
  mPciDevices[Index].Bus               = Bus;
  mPciDevices[Index].Device            = Device;
  mPciDevices[Index].Function          = Function;
  mPciDevices[Index].ReadValue         = ReadValue;
  mPciDevices[Index].ReadStatus        = EFI_SUCCESS;
  mPciDevices[Index].GetLocationStatus = EFI_SUCCESS;
  mPciDevices[Index].PciIo.Pci.Read    = NULL;
  mPciDevices[Index].PciIo.GetLocation = NULL;

  if (mPciDeviceCount <= Index) {
    mPciDeviceCount = Index + 1;
  }
}

// ---------------------------------------------------------------------------
// Boot service and PCI protocol stubs.
// ---------------------------------------------------------------------------

static
EFI_STATUS
EFIAPI
StubPciGetLocation (
  IN  EFI_PCI_IO_PROTOCOL  *This,
  OUT UINTN                *SegmentNumber,
  OUT UINTN                *BusNumber,
  OUT UINTN                *DeviceNumber,
  OUT UINTN                *FunctionNumber
  )
{
  UINTN  Index;

  for (Index = 0; Index < mPciDeviceCount; Index++) {
    if (This == &mPciDevices[Index].PciIo) {
      if (EFI_ERROR (mPciDevices[Index].GetLocationStatus)) {
        return mPciDevices[Index].GetLocationStatus;
      }

      *SegmentNumber  = mPciDevices[Index].Segment;
      *BusNumber      = mPciDevices[Index].Bus;
      *DeviceNumber   = mPciDevices[Index].Device;
      *FunctionNumber = mPciDevices[Index].Function;
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

static
EFI_STATUS
EFIAPI
StubPciConfigRead (
  IN     EFI_PCI_IO_PROTOCOL        *This,
  IN     EFI_PCI_IO_PROTOCOL_WIDTH  Width,
  IN     UINT32                     Offset,
  IN     UINTN                      Count,
  IN OUT VOID                       *Buffer
  )
{
  UINTN  Index;

  if ((Width != EfiPciIoWidthUint32) || (Count != 1) || (Buffer == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  for (Index = 0; Index < mPciDeviceCount; Index++) {
    if (This == &mPciDevices[Index].PciIo) {
      if (EFI_ERROR (mPciDevices[Index].ReadStatus)) {
        return mPciDevices[Index].ReadStatus;
      }

      mLastPciReadOffset = Offset;
      *(UINT32 *)Buffer  = mPciDevices[Index].ReadValue;
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

static
EFI_STATUS
EFIAPI
StubLocateHandleBuffer (
  IN  EFI_LOCATE_SEARCH_TYPE  SearchType,
  IN  EFI_GUID                *Protocol OPTIONAL,
  IN  VOID                    *SearchKey OPTIONAL,
  OUT UINTN                   *NoHandles,
  OUT EFI_HANDLE              **Buffer
  )
{
  EFI_HANDLE  *HandleBuffer;
  UINTN       Index;

  mLocateHandleBufferCallCount++;

  if ((SearchType != ByProtocol) ||
      (Protocol == NULL) ||
      !CompareGuid (Protocol, &gEfiPciIoProtocolGuid))
  {
    return EFI_UNSUPPORTED;
  }

  if (EFI_ERROR (mLocateHandleBufferStatus)) {
    return mLocateHandleBufferStatus;
  }

  *NoHandles = mPciDeviceCount;
  if (mPciDeviceCount == 0) {
    *Buffer = NULL;
    return EFI_SUCCESS;
  }

  HandleBuffer = AllocateZeroPool (mPciDeviceCount * sizeof (EFI_HANDLE));
  if (HandleBuffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  for (Index = 0; Index < mPciDeviceCount; Index++) {
    HandleBuffer[Index] = mPciDevices[Index].Handle;
  }

  *Buffer = HandleBuffer;
  return EFI_SUCCESS;
}

static
EFI_STATUS
EFIAPI
StubHandleProtocol (
  IN  EFI_HANDLE  Handle,
  IN  EFI_GUID    *Protocol,
  OUT VOID        **Interface
  )
{
  UINTN  Index;

  mHandleProtocolCallCount++;

  if ((Protocol == NULL) ||
      !CompareGuid (Protocol, &gEfiPciIoProtocolGuid))
  {
    return EFI_UNSUPPORTED;
  }

  if (EFI_ERROR (mHandleProtocolStatus)) {
    return mHandleProtocolStatus;
  }

  for (Index = 0; Index < mPciDeviceCount; Index++) {
    if (Handle == mPciDevices[Index].Handle) {
      mPciDevices[Index].PciIo.Pci.Read    = StubPciConfigRead;
      mPciDevices[Index].PciIo.GetLocation = StubPciGetLocation;
      *Interface                           = &mPciDevices[Index].PciIo;
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

static
VOID
SetupBootServices (
  VOID
  )
{
  ZeroMem (&mBootServices, sizeof (mBootServices));
  mBootServices.LocateHandleBuffer = StubLocateHandleBuffer;
  mBootServices.HandleProtocol     = StubHandleProtocol;
  gBS                              = &mBootServices;
}

// ---------------------------------------------------------------------------
// Configurable stubs.
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
DtPlatformLoadDtb (
  OUT VOID   **Dtb,
  OUT UINTN  *DtbSize
  )
{
  if (EFI_ERROR (mDtbLoadStatus)) {
    return mDtbLoadStatus;
  }

  *Dtb     = mDummyDtb;
  *DtbSize = sizeof (mDummyDtb);
  return EFI_SUCCESS;
}

INT32
EFIAPI
FdtPathOffset (
  IN CONST VOID   *Fdt,
  IN CONST CHAR8  *Path
  )
{
  UINTN  Index;

  for (Index = 0; Index < mFdtNodeCount; Index++) {
    if ((mFdtNodes[Index].Path != NULL) &&
        (AsciiStrCmp (mFdtNodes[Index].Path, Path) == 0))
    {
      return mFdtNodes[Index].Offset;
    }
  }

  return -1;
}

INT32
EFIAPI
FdtSubnodeOffset (
  IN CONST VOID   *Fdt,
  IN INT32        ParentOffset,
  IN CONST CHAR8  *Name
  )
{
  UINTN  Index;

  for (Index = 0; Index < mFdtNodeCount; Index++) {
    if ((mFdtNodes[Index].Name != NULL) &&
        (mFdtNodes[Index].ParentOffset == ParentOffset) &&
        (AsciiStrCmp (mFdtNodes[Index].Name, Name) == 0))
    {
      return mFdtNodes[Index].Offset;
    }
  }

  return -1;
}

CONST VOID *
EFIAPI
FdtGetProp (
  IN CONST VOID   *Fdt,
  IN INT32        NodeOffset,
  IN CONST CHAR8  *Name,
  IN INT32        *Length
  )
{
  UINTN  Index;

  for (Index = 0; Index < mFdtPropertyCount; Index++) {
    if ((mFdtProperties[Index].NodeOffset == NodeOffset) &&
        (AsciiStrCmp (mFdtProperties[Index].Name, Name) == 0))
    {
      if (Length != NULL) {
        *Length = mFdtProperties[Index].Length;
      }

      return mFdtProperties[Index].Data;
    }
  }

  if (Length != NULL) {
    *Length = 0;
  }

  return NULL;
}

UINT32
EFIAPI
Fdt32ToCpu (
  IN UINT32  Value
  )
{
  return Value;
}

UINT64
EFIAPI
Fdt64ToCpu (
  IN UINT64  Value
  )
{
  return Value;
}

UINT32
EFIAPI
MmioRead32 (
  IN UINTN  Address
  )
{
  mLastMmioReadAddress = Address;
  return mMmioReadValue;
}

EFI_STATUS
ReadAllFrus (
  OUT FRU_DEVICE_INFO  ***FruInfo,
  OUT UINT8            *FruCount
  )
{
  mReadAllFrusCallCount++;

  if (EFI_ERROR (mReadAllFrusStatus)) {
    *FruCount = 0;
    return mReadAllFrusStatus;
  }

  *FruInfo  = mReadAllFrusInfo;
  *FruCount = mReadAllFrusCount;
  return EFI_SUCCESS;
}

EFI_STATUS
FreeAllFruRecords (
  VOID
  )
{
  mFreeAllFruRecordsCallCount++;
  return mFreeAllFruRecordsStatus;
}

EFI_STATUS
EFIAPI
NvAllocateCmTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN        UINT32                 Count,
  OUT       CM_OBJECT_TOKEN        **TokenMapPtr
  )
{
  UINT32  Index;

  mNvAllocateCmTokensCallCount++;

  if (EFI_ERROR (mNvAllocateCmTokensStatus)) {
    *TokenMapPtr = NULL;
    return mNvAllocateCmTokensStatus;
  }

  *TokenMapPtr = AllocateZeroPool (Count * sizeof (CM_OBJECT_TOKEN));
  if ((Count != 0) && (*TokenMapPtr == NULL)) {
    return EFI_OUT_OF_RESOURCES;
  }

  for (Index = 0; Index < Count; Index++) {
    (*TokenMapPtr)[Index] = (CM_OBJECT_TOKEN)(0x4100 + Index);
  }

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
NvAddMultipleCmObjWithTokens (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN  CONST CM_OBJ_DESCRIPTOR      *CmObjDesc,
  IN        CM_OBJECT_TOKEN        *ElementTokenMap,
  IN        CM_OBJECT_TOKEN        Token
  )
{
  UINTN  CopyCount;

  mNvAddMultipleCmObjWithTokensCallCount++;

  if (CmObjDesc != NULL) {
    mLastWithTokensObjectId = CmObjDesc->ObjectId;
    mLastWithTokensCount    = CmObjDesc->Count;
    mLastWithTokensSize     = CmObjDesc->Size;
    CopyCount               = CmObjDesc->Count;
    if (CopyCount > TEST_MAX_CAPTURED_OBJS) {
      CopyCount = TEST_MAX_CAPTURED_OBJS;
    }

    if (ElementTokenMap != NULL) {
      CopyMem (mLastWithTokensTokenMap, ElementTokenMap, CopyCount * sizeof (CM_OBJECT_TOKEN));
    }

    if ((CmObjDesc->Data != NULL) &&
        (CmObjDesc->ObjectId == CREATE_CM_SMBIOS_OBJECT_ID (ESmbiosObjOnboardDeviceExInfo)))
    {
      mLastType41Count = CopyCount;
      CopyMem (
        mLastType41Info,
        CmObjDesc->Data,
        CopyCount * sizeof (CM_SMBIOS_ONBOARD_DEVICE_EXTENDED_INFO)
        );
    }
  }

  return mNvAddMultipleCmObjWithTokensStatus;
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
  UINTN  CopyCount;

  mNvAddMultipleCmObjGetTokensCallCount++;

  if (CmObjDesc != NULL) {
    CopyCount = CmObjDesc->Count;
    if (CopyCount > TEST_MAX_CAPTURED_OBJS) {
      CopyCount = TEST_MAX_CAPTURED_OBJS;
    }

    if ((CmObjDesc->Data != NULL) &&
        (CmObjDesc->ObjectId == CREATE_CM_STD_OBJECT_ID (EStdObjSmbiosTableList)))
    {
      mLastTableListCount = CopyCount;
      CopyMem (
        mLastTableList,
        CmObjDesc->Data,
        CopyCount * sizeof (CM_STD_OBJ_SMBIOS_TABLE_INFO)
        );
    }
  }

  if (TokenMapPtr != NULL) {
    *TokenMapPtr = NULL;
  }

  if (TokenPtr != NULL) {
    *TokenPtr = CM_NULL_TOKEN;
  }

  return mNvAddMultipleCmObjGetTokensStatus;
}

// ---------------------------------------------------------------------------
// SMBIOS sub-parser stubs. Type 41 is linked from the production parser above.
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
InstallSmbiosType0Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType1Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType2Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType3Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosProcSubCm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType8Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType9Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType11Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType13Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosTypeMemCm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType32Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType38Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType39Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType43Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
InstallSmbiosType45Cm (
  IN  CONST HW_INFO_PARSER_HANDLE  ParserHandle,
  IN OUT CM_SMBIOS_PRIVATE_DATA    *Private
  )
{
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
ConfigManagerDataRepoRegisterParser (
  PARSER_INFO  *Parser,
  CHAR8        *ParserSkipString
  )
{
  return EFI_SUCCESS;
}

static
VOID
InitPrivateData (
  OUT CM_SMBIOS_PRIVATE_DATA  *Private
  )
{
  ZeroMem (Private, sizeof (*Private));
  Private->DtbBase = mDummyDtb;
  Private->DtbSize = sizeof (mDummyDtb);
}

static
VOID
AddFruConditionNode (
  IN INT32        ParentOffset,
  IN INT32        ConditionOffset,
  IN CONST CHAR8  *FruDesc,
  IN CONST CHAR8  *Pattern
  )
{
  AddFdtSubnode (ParentOffset, "condition", ConditionOffset);
  AddFdtStringProperty (ConditionOffset, "type", "fru-desc");
  AddFdtStringProperty (ConditionOffset, "value", FruDesc);
  AddFdtStringProperty (ConditionOffset, "pattern", Pattern);
}

static
VOID
AddPcieConditionNode (
  IN INT32   ParentOffset,
  IN INT32   ConditionOffset,
  IN UINT32  *Address,
  IN UINT32  *Value
  )
{
  AddFdtSubnode (ParentOffset, "condition", ConditionOffset);
  AddFdtStringProperty (ConditionOffset, "type", "pcie");
  AddFdtProperty (ConditionOffset, "address", Address, 2 * sizeof (UINT32));
  AddFdtProperty (ConditionOffset, "value", Value, 2 * sizeof (UINT32));
}

static
VOID
AddMmioConditionNode (
  IN INT32   ParentOffset,
  IN INT32   ConditionOffset,
  IN UINT64  *Address,
  IN UINT32  *Value
  )
{
  AddFdtSubnode (ParentOffset, "condition", ConditionOffset);
  AddFdtStringProperty (ConditionOffset, "type", "mmio");
  AddFdtProperty (ConditionOffset, "address", Address, sizeof (*Address));
  AddFdtProperty (ConditionOffset, "value", Value, 2 * sizeof (UINT32));
}

static
VOID
AddType41Node (
  IN UINTN        Index,
  IN INT32        Offset,
  IN UINT32       *DeviceType,
  IN UINT32       *Segment,
  IN UINT32       *Bus,
  IN UINT32       *DevFunc,
  IN CONST CHAR8  *ReferenceDesignation OPTIONAL
  )
{
  CHAR8  *Path;

  switch (Index) {
    case 0:
      Path = "/firmware/smbios/type41@0";
      break;
    case 1:
      Path = "/firmware/smbios/type41@1";
      break;
    default:
      Path = "/firmware/smbios/type41@2";
      break;
  }

  AddFdtPath (Path, Offset);
  AddFdtU32Property (Offset, "device-type", DeviceType);
  AddFdtU32Property (Offset, "segment-group-number", Segment);
  AddFdtU32Property (Offset, "bus-number", Bus);
  AddFdtU32Property (Offset, "device-function-number", DevFunc);

  if (ReferenceDesignation != NULL) {
    AddFdtStringProperty (Offset, "reference-designation", ReferenceDesignation);
  }
}

static
UNIT_TEST_STATUS
EFIAPI
SmbiosUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  return UNIT_TEST_PASSED;
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestSmbios_DtbLoadFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtbLoadStatus = EFI_NOT_FOUND;

  UT_ASSERT_NOT_EFI_ERROR (SmbiosParser (&mHandleSentinel, 0));
  UT_ASSERT_EQUAL (mReadAllFrusCallCount, 0);
  UT_ASSERT_EQUAL (mNvAddMultipleCmObjGetTokensCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestSmbios_DtbLoadSucceeds (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mDtbLoadStatus = EFI_SUCCESS;

  UT_ASSERT_NOT_EFI_ERROR (SmbiosParser (&mHandleSentinel, 0));
  UT_ASSERT_EQUAL (mReadAllFrusCallCount, 1);
  UT_ASSERT_EQUAL (mLocateHandleBufferCallCount, 1);
  UT_ASSERT_EQUAL (mNvAddMultipleCmObjWithTokensCallCount, 0);
  UT_ASSERT_EQUAL (mNvAddMultipleCmObjGetTokensCallCount, 0);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestFindFruByDescriptionMatchesWildcard (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CM_SMBIOS_PRIVATE_DATA  Private;
  FRU_DEVICE_INFO         Fru0;
  FRU_DEVICE_INFO         Fru1;
  FRU_DEVICE_INFO         *Frus[2];

  InitPrivateData (&Private);
  ZeroMem (&Fru0, sizeof (Fru0));
  ZeroMem (&Fru1, sizeof (Fru1));
  AsciiStrCpyS (Fru0.FruDeviceDescription, sizeof (Fru0.FruDeviceDescription), "PDU_FRU0");
  AsciiStrCpyS (Fru1.FruDeviceDescription, sizeof (Fru1.FruDeviceDescription), "GPU_FRU1");
  Frus[0]          = &Fru0;
  Frus[1]          = &Fru1;
  Private.FruInfo  = Frus;
  Private.FruCount = ARRAY_SIZE (Frus);

  UT_ASSERT_EQUAL (FindFruByDescription (&Private, "PDU_FRU?"), &Fru0);
  UT_ASSERT_EQUAL (FindFruByDescription (&Private, "GPU_FRU1"), &Fru1);
  UT_ASSERT_EQUAL (FindFruByDescription (&Private, "PDU_FRU1"), NULL);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestFruRecordSearchStrMatchesFieldsAndExtras (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FRU_DEVICE_INFO  Fru;

  ZeroMem (&Fru, sizeof (Fru));
  Fru.BoardExtra[0]   = "Revision: A02";
  Fru.ProductExtra[0] = "Asset: rack-12";
  Fru.BoardPartNum    = "PN-12345";

  UT_ASSERT_TRUE (FruRecordSearchStr (&Fru, "PN-123"));
  UT_ASSERT_TRUE (FruRecordSearchStr (&Fru, "rack-12"));
  UT_ASSERT_FALSE (FruRecordSearchStr (&Fru, "not-present"));
  UT_ASSERT_FALSE (FruRecordSearchStr (NULL, "PN-123"));
  UT_ASSERT_FALSE (FruRecordSearchStr (&Fru, NULL));
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestGetFruExtraStrCopiesPrefixValue (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CHAR8  *Extra[MAX_EXTRA_FRU_AREA_ENTRIES];
  CHAR8  *Value;

  ZeroMem (Extra, sizeof (Extra));
  Extra[0] = "Ignored: value";
  Extra[1] = "Version: 1.2.3";

  Value = GetFruExtraStr (Extra, "Version: ");
  UT_ASSERT_NOT_NULL (Value);
  UT_ASSERT_MEM_EQUAL (Value, "1.2.3", sizeof ("1.2.3"));
  FreePool (Value);

  UT_ASSERT_EQUAL (GetFruExtraStr (Extra, "Serial: "), NULL);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestEvaluateConditionFruDesc (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CM_SMBIOS_PRIVATE_DATA  Private;
  FRU_DEVICE_INFO         Fru;
  FRU_DEVICE_INFO         *Frus[1];
  UINT32                  Unexpected;

  InitPrivateData (&Private);
  ZeroMem (&Fru, sizeof (Fru));
  AsciiStrCpyS (Fru.FruDeviceDescription, sizeof (Fru.FruDeviceDescription), "PDU_FRU0");
  Fru.BoardPartNum = "PN-12345";
  Frus[0]          = &Fru;
  Private.FruInfo  = Frus;
  Private.FruCount = ARRAY_SIZE (Frus);

  AddFruConditionNode (100, 101, "PDU_FRU?", "PN-123");
  UT_ASSERT_EQUAL (EvaluateDtbNodeCondition (&Private, 100), EFI_SUCCESS);

  Unexpected = 1;
  AddFdtProperty (101, "unexpected", &Unexpected, sizeof (Unexpected));
  UT_ASSERT_EQUAL (EvaluateDtbNodeCondition (&Private, 100), EFI_UNSUPPORTED);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestEvaluateConditionPcie (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CM_SMBIOS_PRIVATE_DATA  Private;
  UINT32                  Address[2];
  UINT32                  Value[2];
  UINT32                  Unexpected;

  InitPrivateData (&Private);
  ConfigurePciDevice (0, 0, 3, 4, 1, 0x12345678);
  Address[0] = TEST_PCIE_SBDF (0, 3, 4, 1);
  Address[1] = 0x10;
  Value[0]   = 0x12340000;
  Value[1]   = 0xFFFF0000;
  AddPcieConditionNode (110, 111, Address, Value);

  UT_ASSERT_EQUAL (EvaluateDtbNodeCondition (&Private, 110), EFI_SUCCESS);
  UT_ASSERT_EQUAL (mLastPciReadOffset, 0x10);

  mPciDevices[0].ReadValue = 0xDEAD5678;
  UT_ASSERT_EQUAL (EvaluateDtbNodeCondition (&Private, 110), EFI_UNSUPPORTED);

  Unexpected = 1;
  AddFdtProperty (111, "unexpected", &Unexpected, sizeof (Unexpected));
  UT_ASSERT_EQUAL (EvaluateDtbNodeCondition (&Private, 110), EFI_SUCCESS);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestEvaluateConditionMmio (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CM_SMBIOS_PRIVATE_DATA  Private;
  UINT64                  Address;
  UINT32                  Value[2];

  InitPrivateData (&Private);
  Address        = 0x1000;
  Value[0]       = 0xA5A50000;
  Value[1]       = 0xFFFF0000;
  mMmioReadValue = 0xA5A51234;
  AddMmioConditionNode (120, 121, &Address, Value);

  UT_ASSERT_EQUAL (EvaluateDtbNodeCondition (&Private, 120), EFI_SUCCESS);
  UT_ASSERT_EQUAL (mLastMmioReadAddress, 0x1000);

  mMmioReadValue = 0x5A5A1234;
  UT_ASSERT_EQUAL (EvaluateDtbNodeCondition (&Private, 120), EFI_UNSUPPORTED);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestType41DeviceInstancesAndPciEnablement (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CM_SMBIOS_PRIVATE_DATA  Private;
  UINT32                  DeviceType0;
  UINT32                  DeviceType1;
  UINT32                  Segment0;
  UINT32                  Segment1;
  UINT32                  Bus0;
  UINT32                  Bus1;
  UINT32                  DevFunc0;
  UINT32                  DevFunc1;

  InitPrivateData (&Private);
  ConfigurePciDevice (0, 0, 2, 3, 0, 0x10DE1AD0);
  DeviceType0 = 0x03;
  DeviceType1 = 0x03;
  Segment0    = 0;
  Segment1    = 0;
  Bus0        = 2;
  Bus1        = 4;
  DevFunc0    = (3 << 3);
  DevFunc1    = (5 << 3);
  AddType41Node (0, 210, &DeviceType0, &Segment0, &Bus0, &DevFunc0, "NIC0");
  AddType41Node (1, 211, &DeviceType1, &Segment1, &Bus1, &DevFunc1, "NIC1");

  UT_ASSERT_NOT_EFI_ERROR (InstallSmbiosType41Cm (&mHandleSentinel, &Private));
  UT_ASSERT_EQUAL (Private.CmSmbiosTableCount, 1);
  UT_ASSERT_EQUAL (mNvAllocateCmTokensCallCount, 1);
  UT_ASSERT_EQUAL (mNvAddMultipleCmObjWithTokensCallCount, 1);
  UT_ASSERT_EQUAL (mLastType41Count, 2);
  UT_ASSERT_EQUAL (mLastType41Info[0].DeviceType, DeviceType0 | TYPE41_ONBOARD_DEVICE_ENABLED);
  UT_ASSERT_EQUAL (mLastType41Info[0].DeviceTypeInstance, 1);
  UT_ASSERT_EQUAL (mLastType41Info[0].BusNum, Bus0);
  UT_ASSERT_EQUAL (mLastType41Info[0].DevFuncNum, DevFunc0);
  UT_ASSERT_EQUAL (mLastType41Info[0].CmObjectToken, 0x4100);
  UT_ASSERT_EQUAL (mLastType41Info[1].DeviceType, DeviceType1);
  UT_ASSERT_EQUAL (mLastType41Info[1].DeviceTypeInstance, 2);
  UT_ASSERT_EQUAL (mLastType41Info[1].CmObjectToken, 0x4101);
  UT_ASSERT_EQUAL (mLastWithTokensCount, 2);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestType41InstanceHelper (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  DEVICE_TYPE_INSTANCE  *Instances;
  UINTN                 Count;

  Instances = NULL;
  Count     = 0;

  UT_ASSERT_EQUAL (GetOnboardDeviceInstance (0x03, &Instances, &Count), 1);
  UT_ASSERT_EQUAL (Count, 1);
  UT_ASSERT_EQUAL (GetOnboardDeviceInstance (0x03, &Instances, &Count), 2);
  UT_ASSERT_EQUAL (Count, 1);
  UT_ASSERT_EQUAL (GetOnboardDeviceInstance (0x04, &Instances, &Count), 1);
  UT_ASSERT_EQUAL (Count, 2);

  FreePool (Instances);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestSmbiosTableListAddedWhenType41InstallsTable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT32  DeviceType;
  UINT32  Segment;
  UINT32  Bus;
  UINT32  DevFunc;

  mDtbLoadStatus = EFI_SUCCESS;
  AddFdtPath ("/firmware/smbios", 200);
  ConfigurePciDevice (0, 0, 1, 2, 0, 0x10DE0001);
  DeviceType = 0x02;
  Segment    = 0;
  Bus        = 1;
  DevFunc    = (2 << 3);
  AddType41Node (0, 220, &DeviceType, &Segment, &Bus, &DevFunc, NULL);

  UT_ASSERT_NOT_EFI_ERROR (SmbiosParser (&mHandleSentinel, 0));
  UT_ASSERT_EQUAL (mNvAddMultipleCmObjWithTokensCallCount, 1);
  UT_ASSERT_EQUAL (mNvAddMultipleCmObjGetTokensCallCount, 1);
  UT_ASSERT_EQUAL (mLastTableListCount, 1);
  UT_ASSERT_EQUAL (mLastTableList[0].TableType, SMBIOS_TYPE_ONBOARD_DEVICES_EXTENDED_INFORMATION);
  UT_ASSERT_EQUAL (mLastTableList[0].TableGeneratorId, CREATE_STD_SMBIOS_TABLE_GEN_ID (EStdSmbiosTableIdType41));
  return UNIT_TEST_PASSED;
}

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

EFI_STATUS
EFIAPI
UefiTestMain (
  VOID
  )
{
  EFI_STATUS                  Status;
  UNIT_TEST_FRAMEWORK_HANDLE  Framework;
  UNIT_TEST_SUITE_HANDLE      Suite;

  Framework = NULL;
  Status    = InitUnitTestFramework (
                &Framework,
                UNIT_TEST_NAME,
                gEfiCallerBaseName,
                UNIT_TEST_VERSION
                );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "SmbiosParser",
             "Smbios.Parser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "DtPlatformLoadDtb failure still returns success", "DtbLoadFails", TestSmbios_DtbLoadFails, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "No SMBIOS DTB node and empty FRU returns success", "DtbLoadSucceeds", TestSmbios_DtbLoadSucceeds, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "Find FRU by exact and wildcard description", "FindFruWildcard", TestFindFruByDescriptionMatchesWildcard, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "Search FRU string fields and extras", "FruRecordSearch", TestFruRecordSearchStrMatchesFieldsAndExtras, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "Copy FRU extra value by prefix", "GetFruExtra", TestGetFruExtraStrCopiesPrefixValue, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "Evaluate FRU description condition", "ConditionFruDesc", TestEvaluateConditionFruDesc, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "Evaluate PCIe condition", "ConditionPcie", TestEvaluateConditionPcie, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "Evaluate MMIO condition", "ConditionMmio", TestEvaluateConditionMmio, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "Install Type 41 devices and instance numbers", "Type41Install", TestType41DeviceInstancesAndPciEnablement, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "Assign Type 41 device instances", "Type41InstanceHelper", TestType41InstanceHelper, SmbiosUnitTestSetup, NULL, NULL);
  AddTestCase (Suite, "Add SMBIOS table list when Type 41 installs", "TopLevelTableList", TestSmbiosTableListAddedWhenType41InstallsTable, SmbiosUnitTestSetup, NULL, NULL);

  Status = RunAllTestSuites (Framework);

Done:
  if (Framework != NULL) {
    FreeUnitTestFramework (Framework);
  }

  return Status;
}

int
main (
  int   argc,
  char  *argv[]
  )
{
  return UefiTestMain ();
}
