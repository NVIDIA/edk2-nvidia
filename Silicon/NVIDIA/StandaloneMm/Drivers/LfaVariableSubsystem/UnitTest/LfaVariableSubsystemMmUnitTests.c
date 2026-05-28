/** @file

  Host-based unit tests for LfaVariableSubsystemMm.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <PiMm.h>
#include <HostBasedTestStubLib/MmServicesTableStubLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/SmmVariable.h>
#include <Protocol/MmCommunication.h>
#include <Protocol/LfaSaveRestore.h>
#include <Protocol/VariablePolicy.h>
#include <Guid/VarCheckPolicyMmi.h>
#include <StandaloneMm/LfaStore.h>

#define UNIT_TEST_NAME     "LfaVariableSubsystemMm Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

#define MAX_TEST_VARIABLES       6
#define MAX_TEST_VARIABLE_DATA   32
#define MAX_RESTORED_VARIABLES   4
#define TEST_POLICY_BUFFER_SIZE  256

typedef struct {
  CHAR16      Name[32];
  EFI_GUID    Guid;
  UINT32      Attributes;
  UINT8       Data[MAX_TEST_VARIABLE_DATA];
  UINTN       DataSize;
} TEST_VARIABLE;

typedef struct {
  CHAR16      Name[32];
  EFI_GUID    Guid;
  UINT32      Attributes;
  UINT8       Data[MAX_TEST_VARIABLE_DATA];
  UINTN       DataSize;
} RESTORED_VARIABLE;

STATIC EFI_MM_SYSTEM_TABLE        mMmSystemTable;
STATIC EFI_SMM_VARIABLE_PROTOCOL  mSmmVariable;
STATIC TEST_VARIABLE              mVariables[MAX_TEST_VARIABLES];
STATIC UINTN                      mVariableCount;
STATIC UINTN                      mVariableEnumIndex;
STATIC RESTORED_VARIABLE          mRestoredVariables[MAX_RESTORED_VARIABLES];
STATIC UINTN                      mRestoredVariableCount;
STATIC EFI_STATUS                 mMmLocateProtocolStatus;
STATIC UINTN                      mMmLocateProtocolCallCount;
STATIC EFI_STATUS                 mMmInstallProtocolStatus;
STATIC UINTN                      mMmInstallProtocolCallCount;
STATIC EFI_HANDLE                 mInstalledHandle;
STATIC VOID                       *mInstalledInterface;
STATIC UINT8                      mPolicyData[TEST_POLICY_BUFFER_SIZE];
STATIC UINT32                     mPolicyDataSize;
STATIC EFI_STATUS                 mMmiManageStatus;
STATIC EFI_STATUS                 mPolicyDumpResult;
STATIC EFI_STATUS                 mPolicyRegisterResult;
STATIC EFI_STATUS                 mPolicyLockResult;
STATIC UINTN                      mPolicyDumpCallCount;
STATIC UINTN                      mPolicyRegisterCallCount;
STATIC UINTN                      mPolicyLockCallCount;
STATIC VARIABLE_POLICY_ENTRY      mRegisteredPolicy;

#undef STATIC
#define STATIC
#include "../LfaVariableSubsystemMm.c"
#undef STATIC
#define STATIC  static

STATIC
BOOLEAN
GuidIsZero (
  IN CONST EFI_GUID  *Guid
  )
{
  return IsZeroGuid (Guid);
}

STATIC
VOID
AddTestVariable (
  IN CONST CHAR16  *Name,
  IN UINT32        Attributes,
  IN CONST VOID    *Data,
  IN UINTN         DataSize
  )
{
  TEST_VARIABLE  *Variable;

  assert_true (mVariableCount < ARRAY_SIZE (mVariables));
  assert_true (DataSize <= MAX_TEST_VARIABLE_DATA);

  Variable = &mVariables[mVariableCount++];
  StrCpyS (Variable->Name, ARRAY_SIZE (Variable->Name), Name);
  CopyGuid (&Variable->Guid, &gEfiCallerIdGuid);
  Variable->Attributes = Attributes;
  Variable->DataSize   = DataSize;
  CopyMem (Variable->Data, Data, DataSize);
}

STATIC
TEST_VARIABLE *
FindTestVariable (
  IN CHAR16    *Name,
  IN EFI_GUID  *Guid
  )
{
  UINTN  Index;

  for (Index = 0; Index < mVariableCount; Index++) {
    if ((StrCmp (Name, mVariables[Index].Name) == 0) &&
        CompareGuid (Guid, &mVariables[Index].Guid))
    {
      return &mVariables[Index];
    }
  }

  return NULL;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSmmGetNextVariableName (
  IN OUT UINTN     *VariableNameSize,
  IN OUT CHAR16    *VariableName,
  IN OUT EFI_GUID  *VendorGuid
  )
{
  TEST_VARIABLE  *Variable;
  UINTN          NameSize;

  assert_non_null (VariableNameSize);
  assert_non_null (VariableName);
  assert_non_null (VendorGuid);

  if ((VariableName[0] == L'\0') && GuidIsZero (VendorGuid)) {
    mVariableEnumIndex = 0;
  }

  if (mVariableEnumIndex >= mVariableCount) {
    return EFI_NOT_FOUND;
  }

  Variable = &mVariables[mVariableEnumIndex++];
  NameSize = StrSize (Variable->Name);
  if (*VariableNameSize < NameSize) {
    *VariableNameSize = NameSize;
    return EFI_BUFFER_TOO_SMALL;
  }

  CopyMem (VariableName, Variable->Name, NameSize);
  CopyGuid (VendorGuid, &Variable->Guid);
  *VariableNameSize = NameSize;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSmmGetVariable (
  IN     CHAR16    *VariableName,
  IN     EFI_GUID  *VendorGuid,
  OUT    UINT32    *Attributes OPTIONAL,
  IN OUT UINTN     *DataSize,
  OUT    VOID      *Data OPTIONAL
  )
{
  TEST_VARIABLE  *Variable;

  assert_non_null (VariableName);
  assert_non_null (VendorGuid);
  assert_non_null (DataSize);

  Variable = FindTestVariable (VariableName, VendorGuid);
  if (Variable == NULL) {
    return EFI_NOT_FOUND;
  }

  if (Attributes != NULL) {
    *Attributes = Variable->Attributes;
  }

  if ((Data == NULL) || (*DataSize < Variable->DataSize)) {
    *DataSize = Variable->DataSize;
    return EFI_BUFFER_TOO_SMALL;
  }

  CopyMem (Data, Variable->Data, Variable->DataSize);
  *DataSize = Variable->DataSize;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSmmSetVariable (
  IN CHAR16    *VariableName,
  IN EFI_GUID  *VendorGuid,
  IN UINT32    Attributes,
  IN UINTN     DataSize,
  IN VOID      *Data
  )
{
  RESTORED_VARIABLE  *Variable;

  assert_non_null (VariableName);
  assert_non_null (VendorGuid);
  assert_true (mRestoredVariableCount < ARRAY_SIZE (mRestoredVariables));
  assert_true (DataSize <= MAX_TEST_VARIABLE_DATA);

  Variable = &mRestoredVariables[mRestoredVariableCount++];
  StrCpyS (Variable->Name, ARRAY_SIZE (Variable->Name), VariableName);
  CopyGuid (&Variable->Guid, VendorGuid);
  Variable->Attributes = Attributes;
  Variable->DataSize   = DataSize;
  CopyMem (Variable->Data, Data, DataSize);

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmLocateProtocol (
  IN  EFI_GUID  *Protocol,
  IN  VOID      *Registration OPTIONAL,
  OUT VOID      **Interface
  )
{
  mMmLocateProtocolCallCount++;
  assert_true (CompareGuid (Protocol, &gEfiSmmVariableProtocolGuid));
  assert_non_null (Interface);

  if (EFI_ERROR (mMmLocateProtocolStatus)) {
    return mMmLocateProtocolStatus;
  }

  *Interface = &mSmmVariable;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmInstallProtocolInterface (
  IN OUT EFI_HANDLE      *UserHandle,
  IN EFI_GUID            *Protocol,
  IN EFI_INTERFACE_TYPE  InterfaceType,
  IN VOID                *Interface
  )
{
  mMmInstallProtocolCallCount++;
  assert_non_null (UserHandle);
  assert_true (CompareGuid (Protocol, &gLfaSaveRestoreProtocolGuid));
  assert_int_equal (InterfaceType, EFI_NATIVE_INTERFACE);
  assert_non_null (Interface);

  if (EFI_ERROR (mMmInstallProtocolStatus)) {
    return mMmInstallProtocolStatus;
  }

  mInstalledHandle    = (EFI_HANDLE)&mInstalledHandle;
  *UserHandle         = mInstalledHandle;
  mInstalledInterface = Interface;

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmiManage (
  IN CONST EFI_GUID  *HandlerType,
  IN CONST VOID      *Context OPTIONAL,
  IN OUT VOID        *CommBuffer OPTIONAL,
  IN OUT UINTN       *CommBufferSize OPTIONAL
  )
{
  VAR_CHECK_POLICY_COMM_HEADER       *Hdr;
  VAR_CHECK_POLICY_COMM_DUMP_PARAMS  *DumpParams;
  UINT8                              *PageData;

  assert_true (CompareGuid (HandlerType, &gVarCheckPolicyLibMmiHandlerGuid));
  assert_null (Context);
  assert_non_null (CommBuffer);
  assert_non_null (CommBufferSize);

  if (EFI_ERROR (mMmiManageStatus)) {
    return mMmiManageStatus;
  }

  Hdr = (VAR_CHECK_POLICY_COMM_HEADER *)CommBuffer;
  assert_int_equal (Hdr->Signature, VAR_CHECK_POLICY_COMM_SIG);
  assert_int_equal (Hdr->Revision, VAR_CHECK_POLICY_COMM_REVISION);

  switch (Hdr->Command) {
    case VAR_CHECK_POLICY_COMMAND_DUMP:
      mPolicyDumpCallCount++;
      Hdr->Result           = mPolicyDumpResult;
      DumpParams            = (VAR_CHECK_POLICY_COMM_DUMP_PARAMS *)(Hdr + 1);
      DumpParams->TotalSize = mPolicyDataSize;
      DumpParams->PageSize  = EFI_ERROR (mPolicyDumpResult) ? 0 : mPolicyDataSize;
      DumpParams->HasMore   = FALSE;
      PageData              = (UINT8 *)(DumpParams + 1);
      CopyMem (PageData, mPolicyData, mPolicyDataSize);
      break;

    case VAR_CHECK_POLICY_COMMAND_REGISTER:
      mPolicyRegisterCallCount++;
      Hdr->Result = mPolicyRegisterResult;
      CopyMem (&mRegisteredPolicy, Hdr + 1, sizeof (mRegisteredPolicy));
      break;

    case VAR_CHECK_POLICY_COMMAND_LOCK:
      mPolicyLockCallCount++;
      Hdr->Result = mPolicyLockResult;
      break;

    default:
      Hdr->Result = EFI_UNSUPPORTED;
      break;
  }

  return EFI_SUCCESS;
}

STATIC
VOID
BuildTestPolicy (
  VOID
  )
{
  VARIABLE_POLICY_ENTRY  Policy;

  ZeroMem (&Policy, sizeof (Policy));
  Policy.Version        = VARIABLE_POLICY_ENTRY_REVISION;
  Policy.Size           = sizeof (Policy);
  Policy.OffsetToName   = sizeof (Policy);
  Policy.MinSize        = VARIABLE_POLICY_NO_MIN_SIZE;
  Policy.MaxSize        = VARIABLE_POLICY_NO_MAX_SIZE;
  Policy.LockPolicyType = VARIABLE_POLICY_TYPE_LOCK_NOW;
  CopyGuid (&Policy.Namespace, &gEfiCallerIdGuid);

  CopyMem (mPolicyData, &Policy, sizeof (Policy));
  mPolicyDataSize = sizeof (Policy);
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mMmSystemTable, sizeof (mMmSystemTable));
  ZeroMem (&mSmmVariable, sizeof (mSmmVariable));
  ZeroMem (mVariables, sizeof (mVariables));
  ZeroMem (mRestoredVariables, sizeof (mRestoredVariables));
  ZeroMem (mPolicyData, sizeof (mPolicyData));
  ZeroMem (&mRegisteredPolicy, sizeof (mRegisteredPolicy));

  mSmmVariable.SmmGetVariable               = UnitTestSmmGetVariable;
  mSmmVariable.SmmGetNextVariableName       = UnitTestSmmGetNextVariableName;
  mSmmVariable.SmmSetVariable               = UnitTestSmmSetVariable;
  mMmSystemTable.MmLocateProtocol           = UnitTestMmLocateProtocol;
  mMmSystemTable.MmInstallProtocolInterface = UnitTestMmInstallProtocolInterface;
  mMmSystemTable.MmiManage                  = UnitTestMmiManage;
  gMmst                                     = &mMmSystemTable;

  mVariableCount              = 0;
  mVariableEnumIndex          = 0;
  mRestoredVariableCount      = 0;
  mMmLocateProtocolStatus     = EFI_SUCCESS;
  mMmLocateProtocolCallCount  = 0;
  mMmInstallProtocolStatus    = EFI_SUCCESS;
  mMmInstallProtocolCallCount = 0;
  mInstalledHandle            = NULL;
  mInstalledInterface         = NULL;
  mPolicyDataSize             = 0;
  mMmiManageStatus            = EFI_SUCCESS;
  mPolicyDumpResult           = EFI_SUCCESS;
  mPolicyRegisterResult       = EFI_SUCCESS;
  mPolicyLockResult           = EFI_SUCCESS;
  mPolicyDumpCallCount        = 0;
  mPolicyRegisterCallCount    = 0;
  mPolicyLockCallCount        = 0;
  mLfaHandle                  = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
LfaVariableSubsystemUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
LfaVariableSubsystemUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  gMmst = NULL;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestFiltersOnlyRuntimeVolatileUnauthenticatedVariables (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_FALSE (IsSaveableVariable (EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_RUNTIME_ACCESS));
  UT_ASSERT_FALSE (IsSaveableVariable (EFI_VARIABLE_BOOTSERVICE_ACCESS));
  UT_ASSERT_FALSE (IsSaveableVariable (EFI_VARIABLE_RUNTIME_ACCESS | EFI_VARIABLE_TIME_BASED_AUTHENTICATED_WRITE_ACCESS));
  UT_ASSERT_TRUE (IsSaveableVariable (EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSaveSerializesSaveableVariablesAndPolicies (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS              Status;
  UINT8                   SaveBuffer[512];
  UINT8                   RtData[]   = { 1, 2, 3, 4 };
  UINT8                   SkipData[] = { 0xAA };
  UINTN                   SaveSize;
  UINTN                   DataSize;
  LFA_VAR_SUBSYS_HEADER   *Hdr;
  LFA_VOLATILE_VAR_ENTRY  *Entry;
  CHAR16                  *Name;
  UINT8                   *Data;

  AddTestVariable (
    L"RtVol",
    EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
    RtData,
    sizeof (RtData)
    );
  AddTestVariable (
    L"NvVol",
    EFI_VARIABLE_NON_VOLATILE | EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
    SkipData,
    sizeof (SkipData)
    );
  AddTestVariable (
    L"BootOnly",
    EFI_VARIABLE_BOOTSERVICE_ACCESS,
    SkipData,
    sizeof (SkipData)
    );
  AddTestVariable (
    L"Auth",
    EFI_VARIABLE_BOOTSERVICE_ACCESS |
    EFI_VARIABLE_RUNTIME_ACCESS |
    EFI_VARIABLE_TIME_BASED_AUTHENTICATED_WRITE_ACCESS,
    SkipData,
    sizeof (SkipData)
    );
  BuildTestPolicy ();

  SaveSize = 0;
  Status   = LfaVarSubsysGetSaveSize (&mLfaProto, &SaveSize);
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_TRUE (SaveSize > sizeof (LFA_VAR_SUBSYS_HEADER));

  DataSize = 0;
  Status   = LfaVarSubsysSave (&mLfaProto, SaveBuffer, sizeof (SaveBuffer), &DataSize);
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (DataSize, SaveSize);
  UT_ASSERT_EQUAL (mPolicyDumpCallCount, 2);

  Hdr = (LFA_VAR_SUBSYS_HEADER *)SaveBuffer;
  UT_ASSERT_EQUAL (Hdr->Magic, LFA_VAR_SUBSYS_MAGIC);
  UT_ASSERT_EQUAL (Hdr->Version, LFA_VAR_SUBSYS_VERSION);
  UT_ASSERT_EQUAL (Hdr->PolicySize, mPolicyDataSize);
  UT_ASSERT_EQUAL (Hdr->PolicyWasLocked, 1);

  Entry = (LFA_VOLATILE_VAR_ENTRY *)(Hdr + 1);
  Name  = (CHAR16 *)((UINT8 *)Entry + sizeof (*Entry));
  Data  = (UINT8 *)Name + Entry->NameSize;
  UT_ASSERT_EQUAL (Hdr->VarsSize, Entry->EntrySize);
  UT_ASSERT_EQUAL (Entry->Attributes, EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS);
  UT_ASSERT_EQUAL (Entry->NameSize, StrSize (L"RtVol"));
  UT_ASSERT_EQUAL (Entry->DataSize, sizeof (RtData));
  UT_ASSERT_MEM_EQUAL (Name, L"RtVol", StrSize (L"RtVol"));
  UT_ASSERT_MEM_EQUAL (Data, RtData, sizeof (RtData));
  UT_ASSERT_MEM_EQUAL ((UINT8 *)(Hdr + 1) + Hdr->VarsSize, mPolicyData, mPolicyDataSize);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSaveContinuesWhenPolicyDumpIsUnavailable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS             Status;
  UINT8                  SaveBuffer[256];
  UINT8                  RtData[] = { 1, 2 };
  UINTN                  DataSize;
  LFA_VAR_SUBSYS_HEADER  *Hdr;

  AddTestVariable (
    L"RtVol",
    EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS,
    RtData,
    sizeof (RtData)
    );
  mPolicyDumpResult = EFI_NOT_READY;

  Status = LfaVarSubsysSave (&mLfaProto, SaveBuffer, sizeof (SaveBuffer), &DataSize);
  UT_ASSERT_NOT_EFI_ERROR (Status);

  Hdr = (LFA_VAR_SUBSYS_HEADER *)SaveBuffer;
  UT_ASSERT_TRUE (Hdr->VarsSize > 0);
  UT_ASSERT_EQUAL (Hdr->PolicySize, 0);
  UT_ASSERT_EQUAL (mPolicyDumpCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRestoreRejectsBadPayloads (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS             Status;
  LFA_VAR_SUBSYS_HEADER  Hdr;

  Status = LfaVarSubsysRestore (&mLfaProto, &Hdr, sizeof (Hdr) - 1);
  UT_ASSERT_EQUAL (Status, EFI_INVALID_PARAMETER);

  ZeroMem (&Hdr, sizeof (Hdr));
  Hdr.Magic   = LFA_VAR_SUBSYS_MAGIC;
  Hdr.Version = LFA_VAR_SUBSYS_VERSION + 1;
  Status      = LfaVarSubsysRestore (&mLfaProto, &Hdr, sizeof (Hdr));
  UT_ASSERT_EQUAL (Status, EFI_INVALID_PARAMETER);

  ZeroMem (&Hdr, sizeof (Hdr));
  Hdr.Magic      = LFA_VAR_SUBSYS_MAGIC;
  Hdr.Version    = LFA_VAR_SUBSYS_VERSION;
  Hdr.VarsSize   = 1;
  Hdr.PolicySize = 1;
  Status         = LfaVarSubsysRestore (&mLfaProto, &Hdr, sizeof (Hdr));
  UT_ASSERT_EQUAL (Status, EFI_INVALID_PARAMETER);

  UT_ASSERT_EQUAL (mRestoredVariableCount, 0);
  UT_ASSERT_EQUAL (mPolicyRegisterCallCount, 0);
  UT_ASSERT_EQUAL (mPolicyLockCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRestoreReplaysVariablesPoliciesAndLock (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS              Status;
  UINT8                   Buffer[512];
  UINT8                   RtData[] = { 9, 8, 7 };
  LFA_VAR_SUBSYS_HEADER   *Hdr;
  LFA_VOLATILE_VAR_ENTRY  *Entry;
  UINTN                   EntrySize;
  UINTN                   TotalSize;

  BuildTestPolicy ();
  ZeroMem (Buffer, sizeof (Buffer));

  Hdr          = (LFA_VAR_SUBSYS_HEADER *)Buffer;
  Hdr->Magic   = LFA_VAR_SUBSYS_MAGIC;
  Hdr->Version = LFA_VAR_SUBSYS_VERSION;

  Entry             = (LFA_VOLATILE_VAR_ENTRY *)(Hdr + 1);
  EntrySize         = ALIGN_VALUE (sizeof (*Entry) + StrSize (L"RtVol") + sizeof (RtData), LFA_STORE_ENTRY_ALIGN);
  Entry->EntrySize  = (UINT32)EntrySize;
  Entry->Attributes = EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS;
  Entry->NameSize   = (UINT32)StrSize (L"RtVol");
  Entry->DataSize   = sizeof (RtData);
  CopyGuid (&Entry->VendorGuid, &gEfiCallerIdGuid);
  CopyMem ((UINT8 *)Entry + sizeof (*Entry), L"RtVol", StrSize (L"RtVol"));
  CopyMem ((UINT8 *)Entry + sizeof (*Entry) + Entry->NameSize, RtData, sizeof (RtData));

  Hdr->VarsSize        = (UINT32)EntrySize;
  Hdr->PolicySize      = mPolicyDataSize;
  Hdr->PolicyWasLocked = 1;
  CopyMem ((UINT8 *)(Hdr + 1) + Hdr->VarsSize, mPolicyData, mPolicyDataSize);

  TotalSize = sizeof (*Hdr) + Hdr->VarsSize + Hdr->PolicySize;
  Status    = LfaVarSubsysRestore (&mLfaProto, Buffer, TotalSize);
  UT_ASSERT_NOT_EFI_ERROR (Status);

  UT_ASSERT_EQUAL (mRestoredVariableCount, 1);
  UT_ASSERT_MEM_EQUAL (mRestoredVariables[0].Name, L"RtVol", StrSize (L"RtVol"));
  UT_ASSERT_TRUE (CompareGuid (&mRestoredVariables[0].Guid, &gEfiCallerIdGuid));
  UT_ASSERT_EQUAL (mRestoredVariables[0].Attributes, EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_RUNTIME_ACCESS);
  UT_ASSERT_MEM_EQUAL (mRestoredVariables[0].Data, RtData, sizeof (RtData));
  UT_ASSERT_EQUAL (mPolicyRegisterCallCount, 1);
  UT_ASSERT_EQUAL (mPolicyLockCallCount, 1);
  UT_ASSERT_EQUAL (mRegisteredPolicy.Size, sizeof (VARIABLE_POLICY_ENTRY));
  UT_ASSERT_EQUAL (mRegisteredPolicy.LockPolicyType, VARIABLE_POLICY_TYPE_LOCK_NOW);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryInstallsLfaProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                 Status;
  LFA_SAVE_RESTORE_PROTOCOL  *Protocol;

  Status = LfaVariableSubsystemMmEntry (NULL, gMmst);
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_EQUAL (mMmInstallProtocolCallCount, 1);
  UT_ASSERT_TRUE (mInstalledInterface == &mLfaProto);

  Protocol = (LFA_SAVE_RESTORE_PROTOCOL *)mInstalledInterface;
  UT_ASSERT_TRUE (CompareGuid (&Protocol->DriverGuid, &gLfaVariableSubsystemGuid));
  UT_ASSERT_TRUE (Protocol->GetSaveSize == LfaVarSubsysGetSaveSize);
  UT_ASSERT_TRUE (Protocol->Save == LfaVarSubsysSave);
  UT_ASSERT_TRUE (Protocol->Restore == LfaVarSubsysRestore);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestEntryPropagatesInstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mMmInstallProtocolStatus = EFI_ACCESS_DENIED;

  Status = LfaVariableSubsystemMmEntry (NULL, gMmst);
  UT_ASSERT_EQUAL (Status, EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mMmInstallProtocolCallCount, 1);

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
             "LfaVariableSubsystemMm",
             "StandaloneMm.Drivers.LfaVariableSubsystemMm",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "filters only RT volatile unauthenticated variables", "FilterVars", TestFiltersOnlyRuntimeVolatileUnauthenticatedVariables, LfaVariableSubsystemUnitTestSetup, LfaVariableSubsystemUnitTestTeardown, NULL);
  AddTestCase (Suite, "save serializes saveable variables and policies", "SaveVarsPolicies", TestSaveSerializesSaveableVariablesAndPolicies, LfaVariableSubsystemUnitTestSetup, LfaVariableSubsystemUnitTestTeardown, NULL);
  AddTestCase (Suite, "save continues when policy dump is unavailable", "SavePolicyUnavailable", TestSaveContinuesWhenPolicyDumpIsUnavailable, LfaVariableSubsystemUnitTestSetup, LfaVariableSubsystemUnitTestTeardown, NULL);
  AddTestCase (Suite, "restore rejects bad payloads", "RestoreRejectsBad", TestRestoreRejectsBadPayloads, LfaVariableSubsystemUnitTestSetup, LfaVariableSubsystemUnitTestTeardown, NULL);
  AddTestCase (Suite, "restore replays variables policies and lock", "RestoreReplay", TestRestoreReplaysVariablesPoliciesAndLock, LfaVariableSubsystemUnitTestSetup, LfaVariableSubsystemUnitTestTeardown, NULL);
  AddTestCase (Suite, "entry installs LFA protocol", "EntryInstall", TestEntryInstallsLfaProtocol, LfaVariableSubsystemUnitTestSetup, LfaVariableSubsystemUnitTestTeardown, NULL);
  AddTestCase (Suite, "entry propagates install failure", "EntryInstallFail", TestEntryPropagatesInstallFailure, LfaVariableSubsystemUnitTestSetup, LfaVariableSubsystemUnitTestTeardown, NULL);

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
