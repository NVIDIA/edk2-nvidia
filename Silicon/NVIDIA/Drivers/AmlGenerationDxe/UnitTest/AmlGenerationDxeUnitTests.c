/** @file

  Host-based unit tests for AmlGenerationDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiDxe.h>
#include <Uefi.h>

#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <IndustryStandard/AcpiAml.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/AmlGenerationProtocol.h>

#include "../AmlGenerationDxePrivate.h"

#define UNIT_TEST_NAME     "AmlGenerationDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define TEST_TABLE_SIGNATURE   SIGNATURE_32('T','S','T','A')
#define TEST_TABLE_SIGNATURE2  SIGNATURE_32('T','S','T','B')
#define TEST_DEVICE_SIZE       7
#define MAX_TRACKED_ALLOCS     32

#pragma pack(1)
typedef PACKED struct {
  EFI_ACPI_DESCRIPTION_HEADER    Header;
  UINT8                          Device[TEST_DEVICE_SIZE];
} TEST_AML_DEVICE_TABLE;
#pragma pack()

STATIC NVIDIA_AML_GENERATION_PRIVATE_DATA  mPrivate;
STATIC VOID                                *mTrackedAllocations[MAX_TRACKED_ALLOCS];
STATIC UINTN                               mTrackedAllocationCount;
STATIC EFI_STATUS                          mAllocatePoolStatus;
STATIC EFI_STATUS                          mFreePoolStatus;
STATIC UINTN                               mAllocatePoolCallCount;
STATIC UINTN                               mFreePoolCallCount;
STATIC UINTN                               mAllocatePoolFailOnCall;
STATIC UINTN                               mAllocatePoolNullOnCall;
STATIC VOID                                *mLastFreedBuffer;

#undef STATIC
#define STATIC
#include "../AmlGenerationDxe.c"
#undef STATIC
#define STATIC  static

STATIC
VOID
TrackAllocation (
  IN VOID  *Buffer
  )
{
  assert_true (mTrackedAllocationCount < MAX_TRACKED_ALLOCS);
  mTrackedAllocations[mTrackedAllocationCount++] = Buffer;
}

STATIC
VOID
UntrackAllocation (
  IN VOID  *Buffer
  )
{
  UINTN  Index;

  for (Index = 0; Index < mTrackedAllocationCount; Index++) {
    if (mTrackedAllocations[Index] == Buffer) {
      mTrackedAllocationCount--;
      mTrackedAllocations[Index]                   = mTrackedAllocations[mTrackedAllocationCount];
      mTrackedAllocations[mTrackedAllocationCount] = NULL;
      return;
    }
  }

  assert_non_null (NULL);
}

STATIC
VOID
FreeTrackedAllocations (
  VOID
  )
{
  while (mTrackedAllocationCount > 0) {
    mTrackedAllocationCount--;
    FreePool (mTrackedAllocations[mTrackedAllocationCount]);
    mTrackedAllocations[mTrackedAllocationCount] = NULL;
  }
}

STATIC
EFI_STATUS
EFIAPI
UnitTestAllocatePool (
  IN  EFI_MEMORY_TYPE  PoolType,
  IN  UINTN            Size,
  OUT VOID             **Buffer
  )
{
  mAllocatePoolCallCount++;
  assert_non_null (Buffer);

  if (mAllocatePoolFailOnCall == mAllocatePoolCallCount) {
    *Buffer = NULL;
    return mAllocatePoolStatus;
  }

  if (mAllocatePoolNullOnCall == mAllocatePoolCallCount) {
    *Buffer = NULL;
    return EFI_SUCCESS;
  }

  *Buffer = AllocateZeroPool (Size);
  if (*Buffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  TrackAllocation (*Buffer);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestFreePool (
  IN VOID  *Buffer
  )
{
  mFreePoolCallCount++;
  mLastFreedBuffer = Buffer;

  if (EFI_ERROR (mFreePoolStatus)) {
    return mFreePoolStatus;
  }

  UntrackAllocation (Buffer);
  FreePool (Buffer);
  return EFI_SUCCESS;
}

STATIC
VOID
InitHeader (
  OUT EFI_ACPI_DESCRIPTION_HEADER  *Header,
  IN  UINT32                       Signature
  )
{
  ZeroMem (Header, sizeof (*Header));
  Header->Signature = Signature;
  Header->Length    = sizeof (*Header);
  Header->Revision  = 2;
}

STATIC
VOID
InitDeviceTable (
  OUT TEST_AML_DEVICE_TABLE  *Table,
  IN  CONST CHAR8            Name[AML_NAME_LENGTH]
  )
{
  InitHeader (&Table->Header, TEST_TABLE_SIGNATURE);
  Table->Header.Length = sizeof (*Table);

  Table->Device[0] = AML_EXT_OP;
  Table->Device[1] = AML_EXT_DEVICE_OP;
  Table->Device[2] = TEST_DEVICE_SIZE - 2;
  CopyMem (&Table->Device[3], Name, AML_NAME_LENGTH);
}

STATIC
VOID
InitMalformedDeviceTable (
  OUT TEST_AML_DEVICE_TABLE  *Table
  )
{
  InitDeviceTable (Table, "BAD0");
  Table->Device[1] = 0xFF;
}

STATIC
VOID
InitLengthMismatchDeviceTable (
  OUT TEST_AML_DEVICE_TABLE  *Table
  )
{
  InitDeviceTable (Table, "BAD1");
  Table->Header.Length--;
}

STATIC
VOID
InitPrivateData (
  VOID
  )
{
  ZeroMem (&mPrivate, sizeof (mPrivate));

  mPrivate.Signature                             = NVIDIA_AML_GENERATION_SIGNATURE;
  mPrivate.AmlGenerationProtocol.InitializeTable = InitializeTable;
  mPrivate.AmlGenerationProtocol.AppendDevice    = AppendDevice;
  mPrivate.AmlGenerationProtocol.GetTable        = GetTable;
  mPrivate.AmlGenerationProtocol.StartScope      = StartScope;
  mPrivate.AmlGenerationProtocol.EndScope        = EndScope;
  mPrivate.AmlGenerationProtocol.DeviceCount     = 0;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
AmlGenerationUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  if (gBS != NULL) {
    UefiBootServicesTableDeinit ();
  }

  UefiBootServicesTableInit ();
  gBS->AllocatePool = UnitTestAllocatePool;
  gBS->FreePool     = UnitTestFreePool;

  ZeroMem (mTrackedAllocations, sizeof (mTrackedAllocations));
  mTrackedAllocationCount = 0;
  mAllocatePoolStatus     = EFI_OUT_OF_RESOURCES;
  mFreePoolStatus         = EFI_SUCCESS;
  mAllocatePoolCallCount  = 0;
  mFreePoolCallCount      = 0;
  mAllocatePoolFailOnCall = 0;
  mAllocatePoolNullOnCall = 0;
  mLastFreedBuffer        = NULL;

  InitPrivateData ();
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
AmlGenerationUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mPrivate.CurrentTable = NULL;
  mPrivate.ScopeStart   = NULL;
  FreeTrackedAllocations ();
  UefiBootServicesTableDeinit ();
}

STATIC
EFI_STATUS
InitializeCurrentTable (
  IN UINT32  Signature
  )
{
  EFI_ACPI_DESCRIPTION_HEADER  Header;

  InitHeader (&Header, Signature);
  return InitializeTable (&mPrivate.AmlGenerationProtocol, &Header);
}

STATIC
UINT32
ReadScopeLength (
  IN AML_SCOPE_HEADER  *ScopeHeader
  )
{
  EFI_STATUS  Status;
  UINT32      Length;

  Length = 0;
  Status = GetScopePackageLength (ScopeHeader, &Length);
  UT_ASSERT_NOT_EFI_ERROR (Status);

  return Length;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeTableRejectsInvalidParameters (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_ACPI_DESCRIPTION_HEADER  Header;

  InitHeader (&Header, TEST_TABLE_SIGNATURE);

  UT_ASSERT_STATUS_EQUAL (InitializeTable (NULL, &Header), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    InitializeTable (&mPrivate.AmlGenerationProtocol, NULL),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeTableCopiesHeaderAndResetsScope (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_ACPI_DESCRIPTION_HEADER  Header;
  EFI_ACPI_DESCRIPTION_HEADER  Header2;
  EFI_ACPI_DESCRIPTION_HEADER  *FirstTable;
  EFI_ACPI_DESCRIPTION_HEADER  *ScopeTable;

  InitHeader (&Header, TEST_TABLE_SIGNATURE);
  Header.Length = 0x777;

  UT_ASSERT_NOT_EFI_ERROR (
    InitializeTable (&mPrivate.AmlGenerationProtocol, &Header)
    );
  FirstTable = mPrivate.CurrentTable;

  UT_ASSERT_NOT_NULL (FirstTable);
  UT_ASSERT_TRUE (FirstTable != &Header);
  UT_ASSERT_EQUAL (FirstTable->Signature, TEST_TABLE_SIGNATURE);
  UT_ASSERT_EQUAL (FirstTable->Length, sizeof (EFI_ACPI_DESCRIPTION_HEADER));

  UT_ASSERT_NOT_EFI_ERROR (
    StartScope (&mPrivate.AmlGenerationProtocol, "PCI")
    );
  ScopeTable = mPrivate.CurrentTable;

  UT_ASSERT_NOT_NULL (mPrivate.ScopeStart);
  UT_ASSERT_EQUAL (mLastFreedBuffer, FirstTable);

  InitHeader (&Header2, TEST_TABLE_SIGNATURE2);
  UT_ASSERT_NOT_EFI_ERROR (
    InitializeTable (&mPrivate.AmlGenerationProtocol, &Header2)
    );

  UT_ASSERT_EQUAL (mFreePoolCallCount, 2);
  UT_ASSERT_EQUAL (mLastFreedBuffer, ScopeTable);
  UT_ASSERT_NOT_NULL (mPrivate.CurrentTable);
  UT_ASSERT_EQUAL (mPrivate.CurrentTable->Signature, TEST_TABLE_SIGNATURE2);
  UT_ASSERT_EQUAL (
    mPrivate.CurrentTable->Length,
    sizeof (EFI_ACPI_DESCRIPTION_HEADER)
    );
  UT_ASSERT_EQUAL (mPrivate.ScopeStart, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeTableHandlesAllocationFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_ACPI_DESCRIPTION_HEADER  Header;

  InitHeader (&Header, TEST_TABLE_SIGNATURE);

  mAllocatePoolFailOnCall = 1;
  UT_ASSERT_STATUS_EQUAL (
    InitializeTable (&mPrivate.AmlGenerationProtocol, &Header),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mPrivate.CurrentTable, NULL);

  mAllocatePoolFailOnCall = 0;
  mAllocatePoolNullOnCall = 2;
  UT_ASSERT_STATUS_EQUAL (
    InitializeTable (&mPrivate.AmlGenerationProtocol, &Header),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mPrivate.CurrentTable, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitializeTablePropagatesFreeFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));

  mFreePoolStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    InitializeCurrentTable (TEST_TABLE_SIGNATURE2),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mPrivate.CurrentTable, NULL);
  UT_ASSERT_EQUAL (mFreePoolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetTableValidationAndSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_ACPI_DESCRIPTION_HEADER  *Table;

  Table = NULL;
  UT_ASSERT_STATUS_EQUAL (GetTable (NULL, &Table), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    GetTable (&mPrivate.AmlGenerationProtocol, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    GetTable (&mPrivate.AmlGenerationProtocol, &Table),
    EFI_NOT_READY
    );

  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));
  UT_ASSERT_NOT_EFI_ERROR (
    GetTable (&mPrivate.AmlGenerationProtocol, &Table)
    );
  UT_ASSERT_EQUAL (Table, mPrivate.CurrentTable);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendDeviceRejectsInvalidInputs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TEST_AML_DEVICE_TABLE  DeviceTable;

  InitDeviceTable (&DeviceTable, "DEV0");

  UT_ASSERT_STATUS_EQUAL (
    AppendDevice (NULL, &DeviceTable.Header),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    AppendDevice (&mPrivate.AmlGenerationProtocol, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    AppendDevice (&mPrivate.AmlGenerationProtocol, &DeviceTable.Header),
    EFI_NOT_READY
    );

  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));

  InitMalformedDeviceTable (&DeviceTable);
  UT_ASSERT_STATUS_EQUAL (
    AppendDevice (&mPrivate.AmlGenerationProtocol, &DeviceTable.Header),
    EFI_INVALID_PARAMETER
    );

  InitLengthMismatchDeviceTable (&DeviceTable);
  UT_ASSERT_STATUS_EQUAL (
    AppendDevice (&mPrivate.AmlGenerationProtocol, &DeviceTable.Header),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_EQUAL (mPrivate.AmlGenerationProtocol.DeviceCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendDeviceExtendsCurrentTable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TEST_AML_DEVICE_TABLE        DeviceTable;
  EFI_ACPI_DESCRIPTION_HEADER  *OriginalTable;
  UINT8                        *AppendedDevice;

  InitDeviceTable (&DeviceTable, "DEV0");
  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));
  OriginalTable = mPrivate.CurrentTable;

  UT_ASSERT_NOT_EFI_ERROR (
    AppendDevice (&mPrivate.AmlGenerationProtocol, &DeviceTable.Header)
    );

  UT_ASSERT_TRUE (mPrivate.CurrentTable != OriginalTable);
  UT_ASSERT_EQUAL (
    mPrivate.CurrentTable->Length,
    sizeof (EFI_ACPI_DESCRIPTION_HEADER) + TEST_DEVICE_SIZE
    );
  UT_ASSERT_EQUAL (mPrivate.AmlGenerationProtocol.DeviceCount, 1);

  AppendedDevice = (UINT8 *)mPrivate.CurrentTable +
                   sizeof (EFI_ACPI_DESCRIPTION_HEADER);
  UT_ASSERT_MEM_EQUAL (AppendedDevice, DeviceTable.Device, TEST_DEVICE_SIZE);
  UT_ASSERT_EQUAL (mLastFreedBuffer, OriginalTable);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendDeviceUpdatesActiveScope (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TEST_AML_DEVICE_TABLE  DeviceTable;
  AML_SCOPE_HEADER       *ScopeHeader;
  UINT8                  *AppendedDevice;
  UINTN                  ScopeOffset;

  InitDeviceTable (&DeviceTable, "GPU0");
  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));
  UT_ASSERT_NOT_EFI_ERROR (
    StartScope (&mPrivate.AmlGenerationProtocol, "_SB")
    );

  ScopeOffset = (UINT8 *)mPrivate.ScopeStart - (UINT8 *)mPrivate.CurrentTable;

  UT_ASSERT_NOT_EFI_ERROR (
    AppendDevice (&mPrivate.AmlGenerationProtocol, &DeviceTable.Header)
    );

  UT_ASSERT_EQUAL (
    mPrivate.ScopeStart,
    (UINT8 *)mPrivate.CurrentTable + ScopeOffset
    );

  ScopeHeader = (AML_SCOPE_HEADER *)mPrivate.ScopeStart;
  UT_ASSERT_EQUAL (
    ReadScopeLength (ScopeHeader),
    sizeof (AML_SCOPE_HEADER) - 1 + TEST_DEVICE_SIZE
    );
  UT_ASSERT_EQUAL (
    mPrivate.CurrentTable->Length,
    sizeof (EFI_ACPI_DESCRIPTION_HEADER) + sizeof (AML_SCOPE_HEADER) +
    TEST_DEVICE_SIZE
    );

  AppendedDevice = (UINT8 *)mPrivate.CurrentTable +
                   sizeof (EFI_ACPI_DESCRIPTION_HEADER) +
                   sizeof (AML_SCOPE_HEADER);
  UT_ASSERT_MEM_EQUAL (AppendedDevice, DeviceTable.Device, TEST_DEVICE_SIZE);
  UT_ASSERT_EQUAL (mPrivate.AmlGenerationProtocol.DeviceCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAppendDeviceHandlesAllocationFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TEST_AML_DEVICE_TABLE        DeviceTable;
  EFI_ACPI_DESCRIPTION_HEADER  *OriginalTable;

  InitDeviceTable (&DeviceTable, "DEV1");
  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));
  OriginalTable = mPrivate.CurrentTable;

  mAllocatePoolFailOnCall = mAllocatePoolCallCount + 1;
  UT_ASSERT_STATUS_EQUAL (
    AppendDevice (&mPrivate.AmlGenerationProtocol, &DeviceTable.Header),
    EFI_OUT_OF_RESOURCES
    );

  UT_ASSERT_EQUAL (mPrivate.CurrentTable, OriginalTable);
  UT_ASSERT_EQUAL (
    mPrivate.CurrentTable->Length,
    sizeof (EFI_ACPI_DESCRIPTION_HEADER)
    );
  UT_ASSERT_EQUAL (mPrivate.AmlGenerationProtocol.DeviceCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartScopeRejectsInvalidInputs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (StartScope (NULL, "PCI"), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (
    StartScope (&mPrivate.AmlGenerationProtocol, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    StartScope (&mPrivate.AmlGenerationProtocol, "PCI"),
    EFI_NOT_READY
    );

  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));

  UT_ASSERT_STATUS_EQUAL (
    StartScope (&mPrivate.AmlGenerationProtocol, ""),
    EFI_BAD_BUFFER_SIZE
    );
  UT_ASSERT_STATUS_EQUAL (
    StartScope (&mPrivate.AmlGenerationProtocol, "ABCDE"),
    EFI_BAD_BUFFER_SIZE
    );
  UT_ASSERT_STATUS_EQUAL (
    StartScope (&mPrivate.AmlGenerationProtocol, "pci"),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    StartScope (&mPrivate.AmlGenerationProtocol, "P@I"),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_NOT_EFI_ERROR (
    StartScope (&mPrivate.AmlGenerationProtocol, "PCI")
    );
  UT_ASSERT_STATUS_EQUAL (
    StartScope (&mPrivate.AmlGenerationProtocol, "CPU"),
    EFI_NOT_READY
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartScopeCreatesPaddedScope (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_ACPI_DESCRIPTION_HEADER  *OriginalTable;
  AML_SCOPE_HEADER             *ScopeHeader;

  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));
  OriginalTable = mPrivate.CurrentTable;

  UT_ASSERT_NOT_EFI_ERROR (
    StartScope (&mPrivate.AmlGenerationProtocol, "PCI")
    );

  UT_ASSERT_TRUE (mPrivate.CurrentTable != OriginalTable);
  UT_ASSERT_EQUAL (
    mPrivate.CurrentTable->Length,
    sizeof (EFI_ACPI_DESCRIPTION_HEADER) + sizeof (AML_SCOPE_HEADER)
    );

  ScopeHeader = (AML_SCOPE_HEADER *)((UINT8 *)mPrivate.CurrentTable +
                                     sizeof (EFI_ACPI_DESCRIPTION_HEADER));
  UT_ASSERT_EQUAL (mPrivate.ScopeStart, ScopeHeader);
  UT_ASSERT_EQUAL (ScopeHeader->OpCode, AML_SCOPE_OP);
  UT_ASSERT_MEM_EQUAL (ScopeHeader->Name, "PCI_", AML_NAME_LENGTH);
  UT_ASSERT_EQUAL (
    ReadScopeLength (ScopeHeader),
    sizeof (AML_SCOPE_HEADER) - 1
    );
  UT_ASSERT_EQUAL (mLastFreedBuffer, OriginalTable);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestStartScopeHandlesAllocationFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_ACPI_DESCRIPTION_HEADER  *OriginalTable;

  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));
  OriginalTable = mPrivate.CurrentTable;

  mAllocatePoolFailOnCall = mAllocatePoolCallCount + 1;
  UT_ASSERT_STATUS_EQUAL (
    StartScope (&mPrivate.AmlGenerationProtocol, "PCI"),
    EFI_OUT_OF_RESOURCES
    );

  UT_ASSERT_EQUAL (mPrivate.CurrentTable, OriginalTable);
  UT_ASSERT_EQUAL (mPrivate.ScopeStart, NULL);
  UT_ASSERT_EQUAL (
    mPrivate.CurrentTable->Length,
    sizeof (EFI_ACPI_DESCRIPTION_HEADER)
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEndScopeValidationAndSuccess (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (EndScope (NULL), EFI_INVALID_PARAMETER);

  UT_ASSERT_NOT_EFI_ERROR (InitializeCurrentTable (TEST_TABLE_SIGNATURE));
  UT_ASSERT_NOT_EFI_ERROR (
    StartScope (&mPrivate.AmlGenerationProtocol, "CPU0")
    );
  UT_ASSERT_NOT_NULL (mPrivate.ScopeStart);

  UT_ASSERT_NOT_EFI_ERROR (EndScope (&mPrivate.AmlGenerationProtocol));
  UT_ASSERT_EQUAL (mPrivate.ScopeStart, NULL);

  UT_ASSERT_NOT_EFI_ERROR (EndScope (&mPrivate.AmlGenerationProtocol));
  UT_ASSERT_EQUAL (mPrivate.ScopeStart, NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointInstallsProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE                          ImageHandle;
  EFI_STATUS                          Status;
  NVIDIA_AML_GENERATION_PROTOCOL      *Protocol;
  NVIDIA_AML_GENERATION_PRIVATE_DATA  *Private;

  ImageHandle = (EFI_HANDLE)0x1234;
  Protocol    = NULL;

  MockInstallMultipleProtocolInterfaces (
    EFI_SUCCESS,
    &gNVIDIAAmlGenerationProtocolGuid,
    &Protocol,
    NULL
    );

  Status = AmlGenerationDxeEntryPoint (ImageHandle, NULL);

  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_NOT_NULL (Protocol);

  Private = NVIDIA_AML_GENERATION_PRIVATE_DATA_FROM_PROTOCOL (Protocol);
  UT_ASSERT_EQUAL (Private->Signature, NVIDIA_AML_GENERATION_SIGNATURE);
  UT_ASSERT_EQUAL (Private->CurrentTable, NULL);
  UT_ASSERT_EQUAL (Private->ScopeStart, NULL);
  UT_ASSERT_EQUAL (Protocol->InitializeTable, InitializeTable);
  UT_ASSERT_EQUAL (Protocol->AppendDevice, AppendDevice);
  UT_ASSERT_EQUAL (Protocol->GetTable, GetTable);
  UT_ASSERT_EQUAL (Protocol->StartScope, StartScope);
  UT_ASSERT_EQUAL (Protocol->EndScope, EndScope);
  UT_ASSERT_EQUAL (Protocol->DeviceCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPointReturnsAllocationFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mAllocatePoolFailOnCall = 1;

  UT_ASSERT_STATUS_EQUAL (
    AmlGenerationDxeEntryPoint ((EFI_HANDLE)0x1234, NULL),
    EFI_OUT_OF_RESOURCES
    );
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
  NVIDIA_AML_GENERATION_PROTOCOL  *Protocol;

  Protocol = NULL;
  MockInstallMultipleProtocolInterfaces (
    EFI_DEVICE_ERROR,
    &gNVIDIAAmlGenerationProtocolGuid,
    &Protocol,
    NULL
    );

  UT_ASSERT_STATUS_EQUAL (
    AmlGenerationDxeEntryPoint ((EFI_HANDLE)0x1234, NULL),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (Protocol, NULL);
  UT_ASSERT_EQUAL (mAllocatePoolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
VOID
AddAmlGenerationDxeTests (
  IN UNIT_TEST_SUITE_HANDLE  Suite
  )
{
  AddTestCase (
    Suite,
    "InitializeTable rejects invalid parameters",
    "InitializeTable.InvalidParameters",
    TestInitializeTableRejectsInvalidParameters,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "InitializeTable copies header and resets scope",
    "InitializeTable.CopiesHeader",
    TestInitializeTableCopiesHeaderAndResetsScope,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "InitializeTable handles allocation failures",
    "InitializeTable.AllocationFailures",
    TestInitializeTableHandlesAllocationFailures,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "InitializeTable propagates FreePool failure",
    "InitializeTable.FreeFailure",
    TestInitializeTablePropagatesFreeFailure,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "GetTable validates state and returns table",
    "GetTable.Validation",
    TestGetTableValidationAndSuccess,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "AppendDevice rejects invalid inputs",
    "AppendDevice.InvalidInputs",
    TestAppendDeviceRejectsInvalidInputs,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "AppendDevice extends the current table",
    "AppendDevice.ExtendsTable",
    TestAppendDeviceExtendsCurrentTable,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "AppendDevice updates active scope length",
    "AppendDevice.ScopeLength",
    TestAppendDeviceUpdatesActiveScope,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "AppendDevice handles allocation failure",
    "AppendDevice.AllocationFailure",
    TestAppendDeviceHandlesAllocationFailure,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "StartScope rejects invalid inputs",
    "StartScope.InvalidInputs",
    TestStartScopeRejectsInvalidInputs,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "StartScope creates a padded scope header",
    "StartScope.CreatesScope",
    TestStartScopeCreatesPaddedScope,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "StartScope handles allocation failure",
    "StartScope.AllocationFailure",
    TestStartScopeHandlesAllocationFailure,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "EndScope validates input and clears scope",
    "EndScope.Validation",
    TestEndScopeValidationAndSuccess,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point installs AML generation protocol",
    "EntryPoint.Success",
    TestEntryPointInstallsProtocol,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point returns allocation failure",
    "EntryPoint.AllocationFailure",
    TestEntryPointReturnsAllocationFailure,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Entry point returns install failure",
    "EntryPoint.InstallFailure",
    TestEntryPointReturnsInstallFailure,
    AmlGenerationUnitTestSetup,
    AmlGenerationUnitTestTeardown,
    NULL
    );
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
             "AmlGenerationDxe",
             "Drivers.AmlGenerationDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddAmlGenerationDxeTests (Suite);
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
