/** @file

  Host-based unit tests for AmlPatchDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <IndustryStandard/Acpi10.h>
#include <IndustryStandard/AcpiAml.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/AmlPatchProtocol.h>

#include "../AmlPatchDxePrivate.h"

#define UNIT_TEST_NAME     "AmlPatchDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define MAX_TEST_ALLOCATIONS  16

#pragma pack(1)
typedef PACKED struct {
  EFI_ACPI_DESCRIPTION_HEADER                Header;
  CHAR8                                      ByteName[AML_NAME_LENGTH];
  UINT8                                      ByteOpcode;
  UINT8                                      ByteValue;
  CHAR8                                      DwordName[AML_NAME_LENGTH];
  UINT8                                      DwordOpcode;
  UINT32                                     DwordValue;
  CHAR8                                      IoName[AML_NAME_LENGTH];
  EFI_ACPI_IO_PORT_DESCRIPTOR                IoDescriptor;
  CHAR8                                      DwordAddressName[AML_NAME_LENGTH];
  EFI_ACPI_DWORD_ADDRESS_SPACE_DESCRIPTOR    DwordAddressDescriptor;
  CHAR8                                      InterruptName[AML_NAME_LENGTH];
  EFI_ACPI_EXTENDED_INTERRUPT_DESCRIPTOR     InterruptDescriptor;
  CHAR8                                      UnsupportedName[AML_NAME_LENGTH];
  UINT8                                      UnsupportedValue;
} TEST_AML_TABLE;
#pragma pack()

enum {
  ByteEntryIndex,
  DwordEntryIndex,
  IoEntryIndex,
  DwordAddressEntryIndex,
  InterruptEntryIndex,
  UnsupportedEntryIndex,
  TerminatorEntryIndex
};

STATIC TEST_AML_TABLE          mAmlTable;
STATIC TEST_AML_TABLE          mSecondAmlTable;
STATIC AML_OFFSET_TABLE_ENTRY  mAmlOffsetTable[TerminatorEntryIndex + 1];
STATIC AML_OFFSET_TABLE_ENTRY  mSecondAmlOffsetTable[2];
STATIC VOID                    *mAllocatedPoolBuffers[MAX_TEST_ALLOCATIONS];
STATIC UINTN                   mAllocatedPoolBufferCount;
STATIC UINTN                   mAllocatePoolCallCount;
STATIC UINTN                   mAllocatePoolFailureCall;
STATIC UINTN                   mAllocatePoolReturnNullCall;

#include "../AmlPatchDxe.c"

STATIC
VOID
FreeTrackedPoolBuffers (
  VOID
  )
{
  UINTN  Index;

  for (Index = 0; Index < mAllocatedPoolBufferCount; Index++) {
    if (mAllocatedPoolBuffers[Index] != NULL) {
      FreePool (mAllocatedPoolBuffers[Index]);
      mAllocatedPoolBuffers[Index] = NULL;
    }
  }

  mAllocatedPoolBufferCount = 0;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestAllocatePool (
  IN EFI_MEMORY_TYPE  PoolType,
  IN UINTN            Size,
  OUT VOID            **Buffer
  )
{
  VOID  *Allocation;

  mAllocatePoolCallCount++;
  assert_non_null (Buffer);

  if (mAllocatePoolFailureCall == mAllocatePoolCallCount) {
    *Buffer = NULL;
    return EFI_OUT_OF_RESOURCES;
  }

  if (mAllocatePoolReturnNullCall == mAllocatePoolCallCount) {
    *Buffer = NULL;
    return EFI_SUCCESS;
  }

  Allocation = AllocateZeroPool (Size);
  if (Allocation == NULL) {
    *Buffer = NULL;
    return EFI_OUT_OF_RESOURCES;
  }

  assert_true (mAllocatedPoolBufferCount < MAX_TEST_ALLOCATIONS);
  mAllocatedPoolBuffers[mAllocatedPoolBufferCount++] = Allocation;
  *Buffer                                            = Allocation;

  return EFI_SUCCESS;
}

STATIC
VOID
InitializeFakeAmlTable (
  OUT TEST_AML_TABLE  *Table
  )
{
  ZeroMem (Table, sizeof (*Table));

  Table->Header.Signature = SIGNATURE_32 ('D', 'S', 'D', 'T');
  Table->Header.Length    = sizeof (*Table);

  CopyMem (Table->ByteName, "BYT0", AML_NAME_LENGTH);
  Table->ByteOpcode = AML_BYTE_PREFIX;
  Table->ByteValue  = 0x5A;

  CopyMem (Table->DwordName, "DW0_", AML_NAME_LENGTH);
  Table->DwordOpcode = AML_DWORD_PREFIX;
  Table->DwordValue  = 0x11223344;

  CopyMem (Table->IoName, "IO0_", AML_NAME_LENGTH);
  Table->IoDescriptor.Header.Byte    = ACPI_IO_PORT_DESCRIPTOR;
  Table->IoDescriptor.Information    = 1;
  Table->IoDescriptor.BaseAddressMin = 0x3000;
  Table->IoDescriptor.BaseAddressMax = 0x30FF;
  Table->IoDescriptor.Alignment      = 1;
  Table->IoDescriptor.Length         = 0x20;

  CopyMem (Table->DwordAddressName, "ADR0", AML_NAME_LENGTH);
  Table->DwordAddressDescriptor.Header.Header.Byte = ACPI_DWORD_ADDRESS_SPACE_DESCRIPTOR;
  Table->DwordAddressDescriptor.Header.Length      =
    sizeof (Table->DwordAddressDescriptor) - sizeof (ACPI_LARGE_RESOURCE_HEADER);
  Table->DwordAddressDescriptor.ResType = ACPI_ADDRESS_SPACE_TYPE_MEM;
  Table->DwordAddressDescriptor.AddrLen = 0x1000;

  CopyMem (Table->InterruptName, "IRQ0", AML_NAME_LENGTH);
  Table->InterruptDescriptor.Header.Header.Byte = ACPI_EXTENDED_INTERRUPT_DESCRIPTOR;
  Table->InterruptDescriptor.Header.Length      =
    sizeof (Table->InterruptDescriptor) - sizeof (ACPI_LARGE_RESOURCE_HEADER);
  Table->InterruptDescriptor.InterruptVectorFlags = 0;
  Table->InterruptDescriptor.InterruptTableLength = 1;
  Table->InterruptDescriptor.InterruptNumber[0]   = 42;

  CopyMem (Table->UnsupportedName, "UNS0", AML_NAME_LENGTH);
  Table->UnsupportedValue = 0xA5;
}

STATIC
VOID
InitializeOffsetTables (
  VOID
  )
{
  ZeroMem (mAmlOffsetTable, sizeof (mAmlOffsetTable));
  ZeroMem (mSecondAmlOffsetTable, sizeof (mSecondAmlOffsetTable));

  mAmlOffsetTable[ByteEntryIndex].Pathname      = "\\_SB.BYT0";
  mAmlOffsetTable[ByteEntryIndex].ParentOpcode  = AML_NAME_OP;
  mAmlOffsetTable[ByteEntryIndex].NamesegOffset = OFFSET_OF (TEST_AML_TABLE, ByteName);
  mAmlOffsetTable[ByteEntryIndex].Opcode        = AML_BYTE_PREFIX;
  mAmlOffsetTable[ByteEntryIndex].Offset        = OFFSET_OF (TEST_AML_TABLE, ByteValue);
  mAmlOffsetTable[ByteEntryIndex].Value         = mAmlTable.ByteValue;

  mAmlOffsetTable[DwordEntryIndex].Pathname      = "\\_SB.DW0_";
  mAmlOffsetTable[DwordEntryIndex].ParentOpcode  = AML_NAME_OP;
  mAmlOffsetTable[DwordEntryIndex].NamesegOffset = OFFSET_OF (TEST_AML_TABLE, DwordName);
  mAmlOffsetTable[DwordEntryIndex].Opcode        = AML_DWORD_PREFIX;
  mAmlOffsetTable[DwordEntryIndex].Offset        = OFFSET_OF (TEST_AML_TABLE, DwordValue);
  mAmlOffsetTable[DwordEntryIndex].Value         = mAmlTable.DwordValue;

  mAmlOffsetTable[IoEntryIndex].Pathname      = "\\_SB.IO0_";
  mAmlOffsetTable[IoEntryIndex].ParentOpcode  = AML_NAME_OP;
  mAmlOffsetTable[IoEntryIndex].NamesegOffset = OFFSET_OF (TEST_AML_TABLE, IoName);
  mAmlOffsetTable[IoEntryIndex].Opcode        = ACPI_IO_PORT_DESCRIPTOR;
  mAmlOffsetTable[IoEntryIndex].Offset        = OFFSET_OF (TEST_AML_TABLE, IoDescriptor);

  mAmlOffsetTable[DwordAddressEntryIndex].Pathname      = "\\_SB.ADR0";
  mAmlOffsetTable[DwordAddressEntryIndex].ParentOpcode  = AML_NAME_OP;
  mAmlOffsetTable[DwordAddressEntryIndex].NamesegOffset =
    OFFSET_OF (TEST_AML_TABLE, DwordAddressName);
  mAmlOffsetTable[DwordAddressEntryIndex].Opcode = ACPI_DWORD_ADDRESS_SPACE_DESCRIPTOR;
  mAmlOffsetTable[DwordAddressEntryIndex].Offset = OFFSET_OF (
                                                     TEST_AML_TABLE,
                                                     DwordAddressDescriptor
                                                     );

  mAmlOffsetTable[InterruptEntryIndex].Pathname      = "\\_SB.IRQ0";
  mAmlOffsetTable[InterruptEntryIndex].ParentOpcode  = AML_NAME_OP;
  mAmlOffsetTable[InterruptEntryIndex].NamesegOffset =
    OFFSET_OF (TEST_AML_TABLE, InterruptName);
  mAmlOffsetTable[InterruptEntryIndex].Opcode = ACPI_EXTENDED_INTERRUPT_DESCRIPTOR;
  mAmlOffsetTable[InterruptEntryIndex].Offset = OFFSET_OF (
                                                  TEST_AML_TABLE,
                                                  InterruptDescriptor
                                                  );

  mAmlOffsetTable[UnsupportedEntryIndex].Pathname      = "\\_SB.UNS0";
  mAmlOffsetTable[UnsupportedEntryIndex].ParentOpcode  = AML_NAME_OP;
  mAmlOffsetTable[UnsupportedEntryIndex].NamesegOffset =
    OFFSET_OF (TEST_AML_TABLE, UnsupportedName);
  mAmlOffsetTable[UnsupportedEntryIndex].Opcode = AML_STRING_PREFIX;
  mAmlOffsetTable[UnsupportedEntryIndex].Offset = OFFSET_OF (
                                                    TEST_AML_TABLE,
                                                    UnsupportedValue
                                                    );

  mSecondAmlOffsetTable[0].Pathname      = "\\_SB.SEC0";
  mSecondAmlOffsetTable[0].ParentOpcode  = AML_NAME_OP;
  mSecondAmlOffsetTable[0].NamesegOffset = OFFSET_OF (TEST_AML_TABLE, DwordName);
  mSecondAmlOffsetTable[0].Opcode        = AML_DWORD_PREFIX;
  mSecondAmlOffsetTable[0].Offset        = OFFSET_OF (TEST_AML_TABLE, DwordValue);
  mSecondAmlOffsetTable[0].Value         = mSecondAmlTable.DwordValue;
}

STATIC
VOID
InitializeTestAml (
  VOID
  )
{
  InitializeFakeAmlTable (&mAmlTable);
  InitializeFakeAmlTable (&mSecondAmlTable);
  mSecondAmlTable.DwordValue = 0x55667788;
  InitializeOffsetTables ();
}

STATIC
VOID
InitializePrivateData (
  OUT NVIDIA_AML_PATCH_PRIVATE_DATA  *Private
  )
{
  ZeroMem (Private, sizeof (*Private));

  Private->Signature                          = NVIDIA_AML_PATCH_SIGNATURE;
  Private->AmlPatchProtocol.RegisterAmlTables = RegisterAmlTables;
  Private->AmlPatchProtocol.FindNode          = FindNode;
  Private->AmlPatchProtocol.GetNodeData       = GetNodeData;
  Private->AmlPatchProtocol.SetNodeData       = SetNodeData;
  Private->AmlPatchProtocol.UpdateNodeName    = UpdateNodeName;
}

STATIC
EFI_STATUS
RegisterTestTables (
  IN OUT NVIDIA_AML_PATCH_PRIVATE_DATA  *Private
  )
{
  EFI_ACPI_DESCRIPTION_HEADER  *AmlTables[2];
  AML_OFFSET_TABLE_ENTRY       *OffsetTables[2];

  AmlTables[0]    = &mAmlTable.Header;
  AmlTables[1]    = &mSecondAmlTable.Header;
  OffsetTables[0] = mAmlOffsetTable;
  OffsetTables[1] = mSecondAmlOffsetTable;

  return RegisterAmlTables (
           &Private->AmlPatchProtocol,
           AmlTables,
           OffsetTables,
           2
           );
}

STATIC
EFI_STATUS
InitializeNodeInfo (
  IN  AML_OFFSET_TABLE_ENTRY  *OffsetEntry,
  OUT NVIDIA_AML_NODE_INFO    *NodeInfo
  )
{
  ZeroMem (NodeInfo, sizeof (*NodeInfo));

  NodeInfo->AmlTable       = &mAmlTable.Header;
  NodeInfo->AmlOffsetEntry = OffsetEntry;

  return GetAmlNodeSize (NodeInfo, &NodeInfo->Size);
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mAllocatePoolCallCount      = 0;
  mAllocatePoolFailureCall    = 0;
  mAllocatePoolReturnNullCall = 0;

  InitializeTestAml ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
AmlPatchUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FreeTrackedPoolBuffers ();
  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->AllocatePool = UnitTestAllocatePool;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
AmlPatchUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  FreeTrackedPoolBuffers ();
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRegisterRejectsInvalidInputs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_AML_PATCH_PRIVATE_DATA  Private;
  EFI_ACPI_DESCRIPTION_HEADER    *AmlTables[1];
  AML_OFFSET_TABLE_ENTRY         *OffsetTables[1];

  InitializePrivateData (&Private);
  AmlTables[0]    = &mAmlTable.Header;
  OffsetTables[0] = mAmlOffsetTable;

  UT_ASSERT_STATUS_EQUAL (
    RegisterAmlTables (&Private.AmlPatchProtocol, NULL, OffsetTables, 1),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegisterAmlTables (&Private.AmlPatchProtocol, AmlTables, NULL, 1),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RegisterAmlTables (&Private.AmlPatchProtocol, AmlTables, OffsetTables, 0),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRegisterCopiesTables (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                     Status;
  NVIDIA_AML_PATCH_PRIVATE_DATA  Private;

  InitializePrivateData (&Private);

  Status = RegisterTestTables (&Private);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (Private.NumAmlTables, 2);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 2);
  UT_ASSERT_NOT_NULL (Private.RegisteredAmlTables);
  UT_ASSERT_NOT_NULL (Private.RegisteredOffsetTables);
  UT_ASSERT_EQUAL (Private.RegisteredAmlTables[0], &mAmlTable.Header);
  UT_ASSERT_EQUAL (Private.RegisteredAmlTables[1], &mSecondAmlTable.Header);
  UT_ASSERT_EQUAL (Private.RegisteredOffsetTables[0], mAmlOffsetTable);
  UT_ASSERT_EQUAL (Private.RegisteredOffsetTables[1], mSecondAmlOffsetTable);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRegisterHandlesAllocationFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                     Status;
  NVIDIA_AML_PATCH_PRIVATE_DATA  Private;

  InitializePrivateData (&Private);
  mAllocatePoolFailureCall = 1;

  Status = RegisterTestTables (&Private);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 1);
  UT_ASSERT_EQUAL (Private.NumAmlTables, 0);
  UT_ASSERT_EQUAL (Private.RegisteredAmlTables, NULL);

  InitializePrivateData (&Private);
  mAllocatePoolCallCount   = 0;
  mAllocatePoolFailureCall = 2;

  Status = RegisterTestTables (&Private);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 2);
  UT_ASSERT_EQUAL (Private.NumAmlTables, 0);
  UT_ASSERT_EQUAL (Private.RegisteredAmlTables, NULL);
  UT_ASSERT_EQUAL (Private.RegisteredOffsetTables, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFindNodeRejectsInvalidInputsAndNotReady (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_AML_PATCH_PRIVATE_DATA  Private;
  NVIDIA_AML_NODE_INFO           NodeInfo;

  InitializePrivateData (&Private);

  UT_ASSERT_STATUS_EQUAL (FindNode (NULL, "\\_SB.BYT0", &NodeInfo), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    FindNode (&Private.AmlPatchProtocol, NULL, &NodeInfo),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    FindNode (&Private.AmlPatchProtocol, "\\_SB.BYT0", NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    FindNode (&Private.AmlPatchProtocol, "\\_SB.BYT0", &NodeInfo),
    EFI_NOT_READY
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFindNodeSearchesRegisteredTables (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                     Status;
  NVIDIA_AML_PATCH_PRIVATE_DATA  Private;
  NVIDIA_AML_NODE_INFO           NodeInfo;

  InitializePrivateData (&Private);
  UT_ASSERT_NOT_EFI_ERROR (RegisterTestTables (&Private));

  Status = FindNode (&Private.AmlPatchProtocol, "\\_SB.SEC0", &NodeInfo);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (NodeInfo.AmlTable, &mSecondAmlTable.Header);
  UT_ASSERT_EQUAL (NodeInfo.AmlOffsetEntry, &mSecondAmlOffsetTable[0]);
  UT_ASSERT_EQUAL (NodeInfo.Size, sizeof (UINT32));

  Status = FindNode (&Private.AmlPatchProtocol, "\\_SB.MISS", &NodeInfo);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFindNodeReturnsUnsupportedNodeInfoForNameOnlyPatches (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                     Status;
  NVIDIA_AML_PATCH_PRIVATE_DATA  Private;
  NVIDIA_AML_NODE_INFO           NodeInfo;

  InitializePrivateData (&Private);
  UT_ASSERT_NOT_EFI_ERROR (RegisterTestTables (&Private));

  Status = FindNode (&Private.AmlPatchProtocol, "\\_SB.UNS0", &NodeInfo);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_EQUAL (NodeInfo.AmlTable, &mAmlTable.Header);
  UT_ASSERT_EQUAL (NodeInfo.AmlOffsetEntry, &mAmlOffsetTable[UnsupportedEntryIndex]);
  UT_ASSERT_EQUAL (NodeInfo.Size, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetNodeDataReadsIntegerAndDescriptors (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_AML_PATCH_PRIVATE_DATA            Private;
  NVIDIA_AML_NODE_INFO                     NodeInfo;
  UINT8                                    ByteData;
  UINT32                                   DwordData;
  EFI_ACPI_IO_PORT_DESCRIPTOR              IoDescriptor;
  EFI_ACPI_DWORD_ADDRESS_SPACE_DESCRIPTOR  DwordAddressDescriptor;

  InitializePrivateData (&Private);

  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[ByteEntryIndex], &NodeInfo)
    );
  ByteData = 0;
  UT_ASSERT_NOT_EFI_ERROR (
    GetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &ByteData, sizeof (ByteData))
    );
  UT_ASSERT_EQUAL (ByteData, mAmlTable.ByteValue);

  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[DwordEntryIndex], &NodeInfo)
    );
  DwordData = 0;
  UT_ASSERT_NOT_EFI_ERROR (
    GetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &DwordData, sizeof (DwordData))
    );
  UT_ASSERT_EQUAL (DwordData, mAmlTable.DwordValue);

  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[IoEntryIndex], &NodeInfo)
    );
  ZeroMem (&IoDescriptor, sizeof (IoDescriptor));
  UT_ASSERT_NOT_EFI_ERROR (
    GetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &IoDescriptor, sizeof (IoDescriptor))
    );
  UT_ASSERT_MEM_EQUAL (&IoDescriptor, &mAmlTable.IoDescriptor, sizeof (IoDescriptor));

  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[DwordAddressEntryIndex], &NodeInfo)
    );
  ZeroMem (&DwordAddressDescriptor, sizeof (DwordAddressDescriptor));
  UT_ASSERT_NOT_EFI_ERROR (
    GetNodeData (
      &Private.AmlPatchProtocol,
      &NodeInfo,
      &DwordAddressDescriptor,
      sizeof (DwordAddressDescriptor)
      )
    );
  UT_ASSERT_MEM_EQUAL (
    &DwordAddressDescriptor,
    &mAmlTable.DwordAddressDescriptor,
    sizeof (DwordAddressDescriptor)
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetNodeDataRejectsSizeAndOpcodeFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_AML_PATCH_PRIVATE_DATA  Private;
  NVIDIA_AML_NODE_INFO           NodeInfo;
  UINT32                         DwordData;
  UINT8                          ByteData;

  InitializePrivateData (&Private);

  UT_ASSERT_STATUS_EQUAL (
    GetNodeData (NULL, &NodeInfo, &ByteData, sizeof (ByteData)),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[ByteEntryIndex], &NodeInfo)
    );
  UT_ASSERT_STATUS_EQUAL (
    GetNodeData (&Private.AmlPatchProtocol, &NodeInfo, NULL, sizeof (ByteData)),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    GetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &ByteData, 0),
    EFI_BUFFER_TOO_SMALL
    );

  NodeInfo.Size++;
  UT_ASSERT_STATUS_EQUAL (
    GetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &ByteData, sizeof (ByteData)),
    EFI_BAD_BUFFER_SIZE
    );

  InitializeTestAml ();
  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[DwordEntryIndex], &NodeInfo)
    );
  mAmlTable.DwordOpcode = AML_QWORD_PREFIX;
  DwordData             = 0;
  UT_ASSERT_STATUS_EQUAL (
    GetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &DwordData, sizeof (DwordData)),
    EFI_INVALID_PARAMETER
    );

  InitializeTestAml ();
  ZeroMem (&NodeInfo, sizeof (NodeInfo));
  NodeInfo.AmlTable       = &mAmlTable.Header;
  NodeInfo.AmlOffsetEntry = &mAmlOffsetTable[UnsupportedEntryIndex];
  UT_ASSERT_STATUS_EQUAL (
    GetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &ByteData, sizeof (ByteData)),
    EFI_UNSUPPORTED
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetNodeDataUpdatesIntegerAndDescriptor (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_AML_PATCH_PRIVATE_DATA  Private;
  NVIDIA_AML_NODE_INFO           NodeInfo;
  UINT32                         NewDwordValue;
  EFI_ACPI_IO_PORT_DESCRIPTOR    NewIoDescriptor;

  InitializePrivateData (&Private);

  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[DwordEntryIndex], &NodeInfo)
    );
  NewDwordValue = 0xAABBCCDD;
  UT_ASSERT_NOT_EFI_ERROR (
    SetNodeData (
      &Private.AmlPatchProtocol,
      &NodeInfo,
      &NewDwordValue,
      sizeof (NewDwordValue)
      )
    );
  UT_ASSERT_EQUAL (mAmlTable.DwordOpcode, AML_DWORD_PREFIX);
  UT_ASSERT_EQUAL (mAmlTable.DwordValue, NewDwordValue);

  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[IoEntryIndex], &NodeInfo)
    );
  CopyMem (&NewIoDescriptor, &mAmlTable.IoDescriptor, sizeof (NewIoDescriptor));
  NewIoDescriptor.BaseAddressMin = 0x4000;
  NewIoDescriptor.BaseAddressMax = 0x40FF;
  UT_ASSERT_NOT_EFI_ERROR (
    SetNodeData (
      &Private.AmlPatchProtocol,
      &NodeInfo,
      &NewIoDescriptor,
      sizeof (NewIoDescriptor)
      )
    );
  UT_ASSERT_MEM_EQUAL (
    &mAmlTable.IoDescriptor,
    &NewIoDescriptor,
    sizeof (NewIoDescriptor)
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetNodeDataRejectsInvalidReplacements (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_AML_PATCH_PRIVATE_DATA            Private;
  NVIDIA_AML_NODE_INFO                     NodeInfo;
  UINT32                                   NewDwordValue;
  EFI_ACPI_IO_PORT_DESCRIPTOR              NewIoDescriptor;
  EFI_ACPI_DWORD_ADDRESS_SPACE_DESCRIPTOR  NewDwordAddressDescriptor;
  EFI_ACPI_EXTENDED_INTERRUPT_DESCRIPTOR   NewInterruptDescriptor;

  InitializePrivateData (&Private);
  NewDwordValue = 0x12345678;

  UT_ASSERT_STATUS_EQUAL (
    SetNodeData (NULL, &NodeInfo, &NewDwordValue, sizeof (NewDwordValue)),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[DwordEntryIndex], &NodeInfo)
    );
  UT_ASSERT_STATUS_EQUAL (
    SetNodeData (&Private.AmlPatchProtocol, &NodeInfo, NULL, sizeof (NewDwordValue)),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    SetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &NewDwordValue, sizeof (UINT16)),
    EFI_BAD_BUFFER_SIZE
    );

  NodeInfo.Size++;
  UT_ASSERT_STATUS_EQUAL (
    SetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &NewDwordValue, sizeof (NewDwordValue)),
    EFI_BAD_BUFFER_SIZE
    );

  InitializeTestAml ();
  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[DwordEntryIndex], &NodeInfo)
    );
  mAmlTable.DwordOpcode = AML_QWORD_PREFIX;
  UT_ASSERT_STATUS_EQUAL (
    SetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &NewDwordValue, sizeof (NewDwordValue)),
    EFI_INVALID_PARAMETER
    );

  InitializeTestAml ();
  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[IoEntryIndex], &NodeInfo)
    );
  CopyMem (&NewIoDescriptor, &mAmlTable.IoDescriptor, sizeof (NewIoDescriptor));
  NewIoDescriptor.Header.Byte = ACPI_FIXED_LOCATION_IO_PORT_DESCRIPTOR;
  UT_ASSERT_STATUS_EQUAL (
    SetNodeData (&Private.AmlPatchProtocol, &NodeInfo, &NewIoDescriptor, sizeof (NewIoDescriptor)),
    EFI_INVALID_PARAMETER
    );

  InitializeTestAml ();
  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[DwordAddressEntryIndex], &NodeInfo)
    );
  CopyMem (
    &NewDwordAddressDescriptor,
    &mAmlTable.DwordAddressDescriptor,
    sizeof (NewDwordAddressDescriptor)
    );
  NewDwordAddressDescriptor.Header.Length++;
  UT_ASSERT_STATUS_EQUAL (
    SetNodeData (
      &Private.AmlPatchProtocol,
      &NodeInfo,
      &NewDwordAddressDescriptor,
      sizeof (NewDwordAddressDescriptor)
      ),
    EFI_INVALID_PARAMETER
    );

  InitializeTestAml ();
  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[InterruptEntryIndex], &NodeInfo)
    );
  CopyMem (
    &NewInterruptDescriptor,
    &mAmlTable.InterruptDescriptor,
    sizeof (NewInterruptDescriptor)
    );
  NewInterruptDescriptor.InterruptTableLength = 2;
  UT_ASSERT_STATUS_EQUAL (
    SetNodeData (
      &Private.AmlPatchProtocol,
      &NodeInfo,
      &NewInterruptDescriptor,
      sizeof (NewInterruptDescriptor)
      ),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUpdateNodeNamePadsAndValidatesNames (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  NVIDIA_AML_PATCH_PRIVATE_DATA  Private;
  NVIDIA_AML_NODE_INFO           NodeInfo;

  InitializePrivateData (&Private);
  UT_ASSERT_NOT_EFI_ERROR (
    InitializeNodeInfo (&mAmlOffsetTable[ByteEntryIndex], &NodeInfo)
    );

  UT_ASSERT_STATUS_EQUAL (
    UpdateNodeName (NULL, &NodeInfo, "CPU"),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    UpdateNodeName (&Private.AmlPatchProtocol, NULL, "CPU"),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    UpdateNodeName (&Private.AmlPatchProtocol, &NodeInfo, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    UpdateNodeName (&Private.AmlPatchProtocol, &NodeInfo, ""),
    EFI_BAD_BUFFER_SIZE
    );
  UT_ASSERT_STATUS_EQUAL (
    UpdateNodeName (&Private.AmlPatchProtocol, &NodeInfo, "ABCDE"),
    EFI_BAD_BUFFER_SIZE
    );
  UT_ASSERT_STATUS_EQUAL (
    UpdateNodeName (&Private.AmlPatchProtocol, &NodeInfo, "1ABC"),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    UpdateNodeName (&Private.AmlPatchProtocol, &NodeInfo, "A-b"),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_NOT_EFI_ERROR (
    UpdateNodeName (&Private.AmlPatchProtocol, &NodeInfo, "CPU")
    );
  UT_ASSERT_MEM_EQUAL (mAmlTable.ByteName, "CPU_", AML_NAME_LENGTH);

  UT_ASSERT_NOT_EFI_ERROR (
    UpdateNodeName (&Private.AmlPatchProtocol, &NodeInfo, "_A9")
    );
  UT_ASSERT_MEM_EQUAL (mAmlTable.ByteName, "_A9_", AML_NAME_LENGTH);

  UT_ASSERT_NOT_EFI_ERROR (
    UpdateNodeName (&Private.AmlPatchProtocol, &NodeInfo, "AB12")
    );
  UT_ASSERT_MEM_EQUAL (mAmlTable.ByteName, "AB12", AML_NAME_LENGTH);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointInstallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                     Status;
  EFI_HANDLE                     ImageHandle;
  NVIDIA_AML_PATCH_PROTOCOL      *InstalledProtocol;
  NVIDIA_AML_PATCH_PRIVATE_DATA  *Private;

  ImageHandle       = (EFI_HANDLE)(UINTN)0x12345678;
  InstalledProtocol = NULL;

  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAAmlPatchProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  Status = AmlPatchDxeEntryPoint (ImageHandle, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (InstalledProtocol);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 1);

  Private = NVIDIA_AML_PATCH_PRIVATE_DATA_FROM_PROTOCOL (InstalledProtocol);
  UT_ASSERT_EQUAL (Private->Signature, NVIDIA_AML_PATCH_SIGNATURE);
  UT_ASSERT_EQUAL (InstalledProtocol->RegisterAmlTables, RegisterAmlTables);
  UT_ASSERT_EQUAL (InstalledProtocol->FindNode, FindNode);
  UT_ASSERT_EQUAL (InstalledProtocol->GetNodeData, GetNodeData);
  UT_ASSERT_EQUAL (InstalledProtocol->SetNodeData, SetNodeData);
  UT_ASSERT_EQUAL (InstalledProtocol->UpdateNodeName, UpdateNodeName);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsAllocationFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mAllocatePoolFailureCall = 1;
  Status                   = AmlPatchDxeEntryPoint (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 1);

  ResetTestState ();
  mAllocatePoolReturnNullCall = 1;
  Status                      = AmlPatchDxeEntryPoint (NULL, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_OUT_OF_RESOURCES);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                 Status;
  EFI_HANDLE                 ImageHandle;
  NVIDIA_AML_PATCH_PROTOCOL  *InstalledProtocol;

  ImageHandle       = (EFI_HANDLE)(UINTN)0x12345678;
  InstalledProtocol = NULL;

  MockInstallMultipleProtocolInterfaces (
    EFI_DEVICE_ERROR,
    &gNVIDIAAmlPatchProtocolGuid,
    &InstalledProtocol,
    NULL
    );

  Status = AmlPatchDxeEntryPoint (ImageHandle, NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (InstalledProtocol, NULL);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 1);

  return UNIT_TEST_PASSED;
}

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
             "AML Patch DXE",
             "AmlPatchDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Reject invalid RegisterAmlTables inputs",
    "RegisterInvalidInputs",
    TestRegisterRejectsInvalidInputs,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Copy registered AML and offset table arrays",
    "RegisterCopiesTables",
    TestRegisterCopiesTables,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reset registration state on allocation failures",
    "RegisterAllocationFailures",
    TestRegisterHandlesAllocationFailures,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid FindNode inputs and unregistered state",
    "FindInvalidInputs",
    TestFindNodeRejectsInvalidInputsAndNotReady,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Search registered tables for AML node offsets",
    "FindRegisteredTables",
    TestFindNodeSearchesRegisteredTables,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return unsupported nodes for name-only AML patches",
    "FindUnsupportedNode",
    TestFindNodeReturnsUnsupportedNodeInfoForNameOnlyPatches,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Read integer and resource descriptor node data",
    "GetNodeDataSuccess",
    TestGetNodeDataReadsIntegerAndDescriptors,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject GetNodeData size, opcode, and unsupported paths",
    "GetNodeDataFailures",
    TestGetNodeDataRejectsSizeAndOpcodeFailures,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Set integer and resource descriptor node data",
    "SetNodeDataSuccess",
    TestSetNodeDataUpdatesIntegerAndDescriptor,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid SetNodeData replacements",
    "SetNodeDataFailures",
    TestSetNodeDataRejectsInvalidReplacements,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Pad and validate AML nameseg updates",
    "UpdateNodeName",
    TestUpdateNodeNamePadsAndValidatesNames,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Install AML patch protocol at entry",
    "EntryInstallsProtocol",
    TestEntryPointInstallsProtocol,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return allocation failures from entry",
    "EntryAllocationFailures",
    TestEntryPointReturnsAllocationFailures,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Return protocol install failure from entry",
    "EntryInstallFailure",
    TestEntryPointReturnsInstallFailure,
    AmlPatchUnitTestSetup,
    AmlPatchUnitTestTeardown,
    NULL
    );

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
