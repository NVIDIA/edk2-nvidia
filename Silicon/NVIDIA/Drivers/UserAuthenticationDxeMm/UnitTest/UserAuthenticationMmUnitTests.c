/** @file

  Host-based unit tests for UserAuthenticationMm.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <PiMm.h>
#include <Uefi.h>
#include <Guid/UserAuthentication.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <Library/UnitTestLib.h>
#include <Protocol/SmmVariable.h>

#include "../UserAuthenticationMm.h"

#define UNIT_TEST_NAME       "UserAuthenticationMm Unit Tests"
#define UNIT_TEST_VERSION    "1.0"
#define TEST_COMM_BUF_SIZE   256
#define TEST_MAX_VARIABLES   10
#define TEST_MAX_VAR_NAME    64
#define TEST_MAX_VAR_DATA    128
#define TEST_HANDLER_HANDLE  ((EFI_HANDLE)(UINTN)0x12345678)

typedef struct {
  BOOLEAN     InUse;
  CHAR16      Name[TEST_MAX_VAR_NAME];
  EFI_GUID    Guid;
  UINT32      Attributes;
  UINTN       DataSize;
  UINT8       Data[TEST_MAX_VAR_DATA];
} TEST_VARIABLE_ENTRY;

STATIC EFI_MM_SYSTEM_TABLE        mMmst;
EFI_MM_SYSTEM_TABLE               *gMmst;
STATIC EFI_SMM_VARIABLE_PROTOCOL  mSmmVariableProtocol;
STATIC TEST_VARIABLE_ENTRY        mVariableStore[TEST_MAX_VARIABLES];
STATIC UINTN                      mSmmGetVariableCallCount;
STATIC UINTN                      mSmmSetVariableCallCount;
STATIC UINTN                      mMmLocateProtocolCallCount;
STATIC UINTN                      mMmiHandlerRegisterCallCount;
STATIC EFI_STATUS                 mMmLocateProtocolStatus;
STATIC EFI_STATUS                 mMmiHandlerRegisterStatus;
STATIC EFI_STATUS                 mSmmSetVariableStatus;
STATIC BOOLEAN                    mPasswordCleared;
STATIC BOOLEAN                    mHashFailure;

STATIC
VOID
ComputeTestHash (
  IN  CONST UINT8  *Key,
  IN  UINTN        KeySize,
  IN  CONST UINT8  *Salt,
  IN  UINTN        SaltSize,
  OUT UINT8        *Hash,
  IN  UINTN        HashSize
  )
{
  UINT8  Accumulator;
  UINTN  Index;

  Accumulator = (UINT8)KeySize;
  for (Index = 0; Index < KeySize; Index++) {
    Accumulator = (UINT8)((Accumulator * 33) ^ Key[Index]);
  }

  for (Index = 0; Index < HashSize; Index++) {
    Hash[Index] = (UINT8)(Accumulator ^ Salt[Index % SaltSize] ^ (UINT8)Index);
  }
}

INTN
EFIAPI
KeyLibSlowCompareMem (
  IN CONST VOID  *DestinationBuffer,
  IN CONST VOID  *SourceBuffer,
  IN UINTN       Length
  )
{
  UINT8  Delta;
  UINTN  Index;

  Delta = 0;
  for (Index = 0; Index < Length; Index++) {
    Delta |= ((CONST UINT8 *)DestinationBuffer)[Index] ^ ((CONST UINT8 *)SourceBuffer)[Index];
  }

  return (Delta == 0) ? 0 : -1;
}

BOOLEAN
EFIAPI
KeyLibGenerateSalt (
  IN OUT UINT8  *SaltValue,
  IN UINTN      SaltSize
  )
{
  UINTN  Index;

  if (SaltValue == NULL) {
    return FALSE;
  }

  for (Index = 0; Index < SaltSize; Index++) {
    SaltValue[Index] = (UINT8)(0xA0 + Index);
  }

  return TRUE;
}

BOOLEAN
EFIAPI
KeyLibGeneratePBKDF2Hash (
  IN   UINT32  HashType,
  IN   VOID    *Key,
  IN   UINTN   KeySize,
  IN   UINT8   *SaltValue,
  IN   UINTN   SaltSize,
  OUT  UINT8   *KeyHash,
  IN   UINTN   KeyHashSize
  )
{
  if (mHashFailure ||
      (HashType != HASH_TYPE_SHA256) ||
      (Key == NULL) ||
      (SaltValue == NULL) ||
      (KeyHash == NULL))
  {
    return FALSE;
  }

  ComputeTestHash (Key, KeySize, SaltValue, SaltSize, KeyHash, KeyHashSize);
  return TRUE;
}

BOOLEAN
EFIAPI
IsPasswordCleared (
  VOID
  )
{
  return mPasswordCleared;
}

#include "../UserAuthenticationMm.c"

STATIC
TEST_VARIABLE_ENTRY *
FindVariable (
  IN CONST CHAR16    *Name,
  IN CONST EFI_GUID  *Guid
  )
{
  UINTN  Index;

  for (Index = 0; Index < ARRAY_SIZE (mVariableStore); Index++) {
    if (mVariableStore[Index].InUse &&
        (StrCmp (mVariableStore[Index].Name, Name) == 0) &&
        CompareGuid (&mVariableStore[Index].Guid, Guid))
    {
      return &mVariableStore[Index];
    }
  }

  return NULL;
}

STATIC
TEST_VARIABLE_ENTRY *
AllocateVariableEntry (
  VOID
  )
{
  UINTN  Index;

  for (Index = 0; Index < ARRAY_SIZE (mVariableStore); Index++) {
    if (!mVariableStore[Index].InUse) {
      return &mVariableStore[Index];
    }
  }

  return NULL;
}

STATIC
EFI_STATUS
StoreRawVariable (
  IN CONST CHAR16    *Name,
  IN CONST EFI_GUID  *Guid,
  IN UINT32          Attributes,
  IN CONST VOID      *Data,
  IN UINTN           DataSize
  )
{
  TEST_VARIABLE_ENTRY  *Entry;

  if (DataSize > TEST_MAX_VAR_DATA) {
    return EFI_INVALID_PARAMETER;
  }

  Entry = FindVariable (Name, Guid);
  if (DataSize == 0) {
    if (Entry != NULL) {
      ZeroMem (Entry, sizeof (*Entry));
    }

    return EFI_SUCCESS;
  }

  if (Entry == NULL) {
    Entry = AllocateVariableEntry ();
    if (Entry == NULL) {
      return EFI_OUT_OF_RESOURCES;
    }
  }

  Entry->InUse      = TRUE;
  Entry->Attributes = Attributes;
  Entry->DataSize   = DataSize;
  CopyGuid (&Entry->Guid, Guid);
  StrCpyS (Entry->Name, ARRAY_SIZE (Entry->Name), Name);
  CopyMem (Entry->Data, Data, DataSize);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
StorePassword (
  IN CONST CHAR16  *Name,
  IN CONST CHAR8   *Password
  )
{
  USER_PASSWORD_VAR_STRUCT  PasswordVar;
  UINTN                     Index;
  UINTN                     PasswordSize;

  for (Index = 0; Index < sizeof (PasswordVar.PasswordSalt); Index++) {
    PasswordVar.PasswordSalt[Index] = (UINT8)(0x20 + Index);
  }

  PasswordSize = AsciiStrSize (Password);
  ComputeTestHash (
    (CONST UINT8 *)Password,
    PasswordSize,
    PasswordVar.PasswordSalt,
    sizeof (PasswordVar.PasswordSalt),
    PasswordVar.PasswordHash,
    sizeof (PasswordVar.PasswordHash)
    );
  return StoreRawVariable (
           Name,
           &gUserAuthenticationGuid,
           EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_NON_VOLATILE,
           &PasswordVar,
           sizeof (PasswordVar)
           );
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
  TEST_VARIABLE_ENTRY  *Entry;

  mSmmGetVariableCallCount++;
  Entry = FindVariable (VariableName, VendorGuid);
  if (Entry == NULL) {
    return EFI_NOT_FOUND;
  }

  if (*DataSize < Entry->DataSize) {
    *DataSize = Entry->DataSize;
    return EFI_BUFFER_TOO_SMALL;
  }

  if (Attributes != NULL) {
    *Attributes = Entry->Attributes;
  }

  *DataSize = Entry->DataSize;
  if ((Data != NULL) && (Entry->DataSize != 0)) {
    CopyMem (Data, Entry->Data, Entry->DataSize);
  }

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
  mSmmSetVariableCallCount++;
  if (EFI_ERROR (mSmmSetVariableStatus)) {
    return mSmmSetVariableStatus;
  }

  return StoreRawVariable (VariableName, VendorGuid, Attributes, Data, DataSize);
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
  return EFI_NOT_FOUND;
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
  UT_ASSERT_TRUE (CompareGuid (Protocol, &gEfiSmmVariableProtocolGuid));

  if (EFI_ERROR (mMmLocateProtocolStatus)) {
    return mMmLocateProtocolStatus;
  }

  *Interface = &mSmmVariableProtocol;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestMmiHandlerRegister (
  IN  EFI_MM_HANDLER_ENTRY_POINT  Handler,
  IN  CONST EFI_GUID              *HandlerType OPTIONAL,
  OUT EFI_HANDLE                  *DispatchHandle
  )
{
  mMmiHandlerRegisterCallCount++;
  UT_ASSERT_TRUE (Handler == MmPasswordHandler);
  UT_ASSERT_TRUE (CompareGuid (HandlerType, &gUserAuthenticationGuid));

  if (EFI_ERROR (mMmiHandlerRegisterStatus)) {
    return mMmiHandlerRegisterStatus;
  }

  *DispatchHandle = TEST_HANDLER_HANDLE;
  return EFI_SUCCESS;
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mMmst, sizeof (mMmst));
  ZeroMem (&mSmmVariableProtocol, sizeof (mSmmVariableProtocol));
  ZeroMem (mVariableStore, sizeof (mVariableStore));

  gMmst                                       = &mMmst;
  mMmst.MmLocateProtocol                      = UnitTestMmLocateProtocol;
  mMmst.MmiHandlerRegister                    = UnitTestMmiHandlerRegister;
  mSmmVariableProtocol.SmmGetVariable         = UnitTestSmmGetVariable;
  mSmmVariableProtocol.SmmSetVariable         = UnitTestSmmSetVariable;
  mSmmVariableProtocol.SmmGetNextVariableName = UnitTestSmmGetNextVariableName;

  mSmmVariable                 = &mSmmVariableProtocol;
  mAdminPasswordTryCount       = 0;
  mNeedReVerify                = TRUE;
  mPasswordVerified            = FALSE;
  mHandle                      = NULL;
  mSmmGetVariableCallCount     = 0;
  mSmmSetVariableCallCount     = 0;
  mMmLocateProtocolCallCount   = 0;
  mMmiHandlerRegisterCallCount = 0;
  mMmLocateProtocolStatus      = EFI_SUCCESS;
  mMmiHandlerRegisterStatus    = EFI_SUCCESS;
  mSmmSetVariableStatus        = EFI_SUCCESS;
  mPasswordCleared             = FALSE;
  mHashFailure                 = FALSE;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  return UNIT_TEST_PASSED;
}

STATIC
MM_PASSWORD_COMMUNICATE_HEADER *
BuildMessage (
  OUT UINT8  *Buffer,
  IN  UINTN  Function,
  IN  UINTN  PayloadSize,
  OUT UINTN  *CommBufferSize
  )
{
  MM_PASSWORD_COMMUNICATE_HEADER  *Header;

  ZeroMem (Buffer, TEST_COMM_BUF_SIZE);
  Header               = (MM_PASSWORD_COMMUNICATE_HEADER *)Buffer;
  Header->Function     = Function;
  Header->ReturnStatus = EFI_NOT_READY;
  *CommBufferSize      = sizeof (*Header) + PayloadSize;

  return Header;
}

STATIC
EFI_STATUS
RunHandler (
  IN OUT UINT8  *Buffer,
  IN     UINTN  CommBufferSize
  )
{
  EFI_STATUS                      Status;
  UINTN                           Size;
  MM_PASSWORD_COMMUNICATE_HEADER  *Header;

  Size   = CommBufferSize;
  Status = MmPasswordHandler (NULL, NULL, Buffer, &Size);
  UT_ASSERT_NOT_EFI_ERROR (Status);

  Header = (MM_PASSWORD_COMMUNICATE_HEADER *)Buffer;
  return Header->ReturnStatus;
}

STATIC
EFI_STATUS
RunPayload (
  IN UINTN  Function,
  IN UINTN  PayloadSize
  )
{
  UINT8  Buffer[TEST_COMM_BUF_SIZE];
  UINTN  Size;

  BuildMessage (Buffer, Function, PayloadSize, &Size);
  return RunHandler (Buffer, Size);
}

STATIC
EFI_STATUS
HandlerSetPassword (
  IN CONST CHAR8  *NewPassword,
  IN CONST CHAR8  *OldPassword
  )
{
  UINT8                                 Buffer[TEST_COMM_BUF_SIZE];
  UINTN                                 Size;
  MM_PASSWORD_COMMUNICATE_HEADER        *Header;
  MM_PASSWORD_COMMUNICATE_SET_PASSWORD  *Payload;

  Header  = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_SET_PASSWORD, sizeof (*Payload), &Size);
  Payload = (MM_PASSWORD_COMMUNICATE_SET_PASSWORD *)(Header + 1);
  if (NewPassword != NULL) {
    AsciiStrCpyS (Payload->NewPassword, sizeof (Payload->NewPassword), NewPassword);
  }

  if (OldPassword != NULL) {
    AsciiStrCpyS (Payload->OldPassword, sizeof (Payload->OldPassword), OldPassword);
  }

  return RunHandler (Buffer, Size);
}

STATIC
EFI_STATUS
HandlerVerifyPassword (
  IN CONST CHAR8  *Password
  )
{
  UINT8                                    Buffer[TEST_COMM_BUF_SIZE];
  UINTN                                    Size;
  MM_PASSWORD_COMMUNICATE_HEADER           *Header;
  MM_PASSWORD_COMMUNICATE_VERIFY_PASSWORD  *Payload;

  Header  = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_VERIFY_PASSWORD, sizeof (*Payload), &Size);
  Payload = (MM_PASSWORD_COMMUNICATE_VERIFY_PASSWORD *)(Header + 1);
  AsciiStrCpyS (Payload->Password, sizeof (Payload->Password), Password);

  return RunHandler (Buffer, Size);
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPasswordStrengthRequiresLengthAndCharacterClasses (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_FALSE (IsPasswordStrong ("Aa1!short", AsciiStrSize ("Aa1!short")));
  UT_ASSERT_FALSE (IsPasswordStrong ("STRONGPASS123!", AsciiStrSize ("STRONGPASS123!")));
  UT_ASSERT_FALSE (IsPasswordStrong ("strongpass123!", AsciiStrSize ("strongpass123!")));
  UT_ASSERT_FALSE (IsPasswordStrong ("StrongPassword!", AsciiStrSize ("StrongPassword!")));
  UT_ASSERT_FALSE (IsPasswordStrong ("StrongPass1234", AsciiStrSize ("StrongPass1234")));
  UT_ASSERT_TRUE (IsPasswordStrong ("StrongPass123!", AsciiStrSize ("StrongPass123!")));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsInvalidBuffersWithoutCrashing (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Buffer[sizeof (MM_PASSWORD_COMMUNICATE_HEADER)];
  UINTN  Size;

  Size = sizeof (MM_PASSWORD_COMMUNICATE_HEADER);
  UT_ASSERT_NOT_EFI_ERROR (MmPasswordHandler (NULL, NULL, NULL, &Size));
  UT_ASSERT_NOT_EFI_ERROR (MmPasswordHandler (NULL, NULL, Buffer, NULL));

  Size = sizeof (MM_PASSWORD_COMMUNICATE_HEADER) - 1;
  UT_ASSERT_NOT_EFI_ERROR (MmPasswordHandler (NULL, NULL, Buffer, &Size));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsInvalidPayloadSizesAndUnknownFunction (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8  Buffer[TEST_COMM_BUF_SIZE];
  UINTN  Size;

  UT_ASSERT_STATUS_EQUAL (RunPayload (MM_PASSWORD_FUNCTION_IS_PASSWORD_SET, 1), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (RunPayload (MM_PASSWORD_FUNCTION_SET_PASSWORD, 0), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (RunPayload (MM_PASSWORD_FUNCTION_VERIFY_PASSWORD, 0), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (RunPayload (MM_PASSWORD_FUNCTION_SET_VERIFY_POLICY, 0), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (RunPayload (MM_PASSWORD_FUNCTION_GET_VERIFY_POLICY, 0), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (RunPayload (MM_PASSWORD_FUNCTION_WAS_PASSWORD_VERIFIED, 1), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (RunPayload (MM_PASSWORD_FUNCTION_GET_PASSWORD_HASH, 0), EFI_INVALID_PARAMETER);
  UT_ASSERT_STATUS_EQUAL (RunPayload (MM_PASSWORD_FUNCTION_SET_PASSWORD_HASH, 0), EFI_INVALID_PARAMETER);

  BuildMessage (Buffer, MM_PASSWORD_FUNCTION_SET_PASSWORD_HASH + 1, 0, &Size);
  UT_ASSERT_STATUS_EQUAL (RunHandler (Buffer, Size), EFI_UNSUPPORTED);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerRejectsMissingTerminatorsAndSetPasswordLockout (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8                                    Buffer[TEST_COMM_BUF_SIZE];
  UINTN                                    Size;
  MM_PASSWORD_COMMUNICATE_HEADER           *Header;
  MM_PASSWORD_COMMUNICATE_SET_PASSWORD     *SetPayload;
  MM_PASSWORD_COMMUNICATE_VERIFY_PASSWORD  *VerifyPayload;

  mAdminPasswordTryCount = PASSWORD_MAX_TRY_COUNT;
  UT_ASSERT_STATUS_EQUAL (HandlerSetPassword ("StrongPass123!", ""), EFI_ACCESS_DENIED);

  ResetTestState ();
  Header     = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_SET_PASSWORD, sizeof (*SetPayload), &Size);
  SetPayload = (MM_PASSWORD_COMMUNICATE_SET_PASSWORD *)(Header + 1);
  SetMem (SetPayload->OldPassword, sizeof (SetPayload->OldPassword), 'A');
  UT_ASSERT_STATUS_EQUAL (RunHandler (Buffer, Size), EFI_INVALID_PARAMETER);

  Header     = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_SET_PASSWORD, sizeof (*SetPayload), &Size);
  SetPayload = (MM_PASSWORD_COMMUNICATE_SET_PASSWORD *)(Header + 1);
  SetMem (SetPayload->NewPassword, sizeof (SetPayload->NewPassword), 'B');
  UT_ASSERT_STATUS_EQUAL (RunHandler (Buffer, Size), EFI_INVALID_PARAMETER);

  Header        = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_VERIFY_PASSWORD, sizeof (*VerifyPayload), &Size);
  VerifyPayload = (MM_PASSWORD_COMMUNICATE_VERIFY_PASSWORD *)(Header + 1);
  SetMem (VerifyPayload->Password, sizeof (VerifyPayload->Password), 'C');
  UT_ASSERT_STATUS_EQUAL (RunHandler (Buffer, Size), EFI_INVALID_PARAMETER);

  ResetTestState ();
  UT_ASSERT_NOT_EFI_ERROR (StorePassword (USER_AUTHENTICATION_VAR_NAME, "OldStrong123!"));
  mAdminPasswordTryCount = PASSWORD_MAX_TRY_COUNT - 1;
  UT_ASSERT_STATUS_EQUAL (
    HandlerSetPassword ("NewStrong123!", "WrongPass123!"),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mAdminPasswordTryCount, PASSWORD_MAX_TRY_COUNT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandlerReportsMissingPasswordAndZeroesMissingHash (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8                                  Buffer[TEST_COMM_BUF_SIZE];
  UINTN                                  Size;
  MM_PASSWORD_COMMUNICATE_HEADER         *Header;
  MM_PASSWORD_COMMUNICATE_PASSWORD_HASH  *HashPayload;
  UINT8                                  ZeroSalt[PASSWORD_SALT_SIZE];
  UINT8                                  ZeroHash[PASSWORD_HASH_SIZE];

  Header = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_IS_PASSWORD_SET, 0, &Size);
  UT_ASSERT_STATUS_EQUAL (RunHandler (Buffer, Size), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mSmmGetVariableCallCount, 1);

  ZeroMem (ZeroSalt, sizeof (ZeroSalt));
  ZeroMem (ZeroHash, sizeof (ZeroHash));
  Header      = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_GET_PASSWORD_HASH, sizeof (*HashPayload), &Size);
  HashPayload = (MM_PASSWORD_COMMUNICATE_PASSWORD_HASH *)(Header + 1);
  SetMem (HashPayload->PasswordSalt, sizeof (HashPayload->PasswordSalt), 0xFF);
  SetMem (HashPayload->PasswordHash, sizeof (HashPayload->PasswordHash), 0xFF);

  UT_ASSERT_STATUS_EQUAL (RunHandler (Buffer, Size), EFI_NOT_FOUND);
  UT_ASSERT_MEM_EQUAL (HashPayload->PasswordSalt, ZeroSalt, sizeof (HashPayload->PasswordSalt));
  UT_ASSERT_MEM_EQUAL (HashPayload->PasswordHash, ZeroHash, sizeof (HashPayload->PasswordHash));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetPasswordCoversSetClearAndSaveFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHashFailure = TRUE;
  UT_ASSERT_STATUS_EQUAL (HandlerSetPassword ("StrongPass123!", ""), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mSmmSetVariableCallCount, 0);

  ResetTestState ();
  mSmmSetVariableStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (HandlerSetPassword ("StrongPass123!", ""), EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (mSmmSetVariableCallCount, 1);

  ResetTestState ();
  UT_ASSERT_NOT_EFI_ERROR (StorePassword (USER_AUTHENTICATION_VAR_NAME, "OldStrong123!"));
  UT_ASSERT_NOT_EFI_ERROR (HandlerSetPassword ("", "OldStrong123!"));
  UT_ASSERT_TRUE (FindVariable (USER_AUTHENTICATION_VAR_NAME, &gUserAuthenticationGuid) == NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetPasswordRejectsWeakThenSavesStrongPasswordAndHistory (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  TEST_VARIABLE_ENTRY  *CurrentPassword;
  TEST_VARIABLE_ENTRY  *HistoryPassword;
  TEST_VARIABLE_ENTRY  *LastIndex;
  UINT32               WrappedLastIndex;
  UINT8                Buffer[TEST_COMM_BUF_SIZE];
  UINTN                Size;

  UT_ASSERT_STATUS_EQUAL (HandlerSetPassword ("weak", ""), EFI_UNSUPPORTED);
  UT_ASSERT_EQUAL (mSmmSetVariableCallCount, 0);

  WrappedLastIndex = PASSWORD_HISTORY_CHECK_COUNT;
  UT_ASSERT_NOT_EFI_ERROR (
    StoreRawVariable (
      USER_AUTHENTICATION_HISTORY_LAST_VAR_NAME,
      &gUserAuthenticationGuid,
      EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_NON_VOLATILE,
      &WrappedLastIndex,
      sizeof (WrappedLastIndex)
      )
    );
  UT_ASSERT_NOT_EFI_ERROR (HandlerSetPassword ("StrongPass123!", ""));
  CurrentPassword = FindVariable (USER_AUTHENTICATION_VAR_NAME, &gUserAuthenticationGuid);
  HistoryPassword = FindVariable (L"Password0001", &gUserAuthenticationGuid);
  LastIndex       = FindVariable (USER_AUTHENTICATION_HISTORY_LAST_VAR_NAME, &gUserAuthenticationGuid);

  UT_ASSERT_NOT_NULL (CurrentPassword);
  UT_ASSERT_NOT_NULL (HistoryPassword);
  UT_ASSERT_NOT_NULL (LastIndex);
  UT_ASSERT_EQUAL (*(UINT32 *)LastIndex->Data, 1);
  UT_ASSERT_EQUAL (CurrentPassword->DataSize, sizeof (USER_PASSWORD_VAR_STRUCT));
  UT_ASSERT_EQUAL (HistoryPassword->DataSize, sizeof (USER_PASSWORD_VAR_STRUCT));
  UT_ASSERT_MEM_EQUAL (CurrentPassword->Data, HistoryPassword->Data, sizeof (USER_PASSWORD_VAR_STRUCT));

  BuildMessage (Buffer, MM_PASSWORD_FUNCTION_IS_PASSWORD_SET, 0, &Size);
  UT_ASSERT_NOT_EFI_ERROR (RunHandler (Buffer, Size));

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestVerifyPasswordTracksFailuresAccessDeniedAndSuccessReset (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINTN  Index;

  UT_ASSERT_NOT_EFI_ERROR (StorePassword (USER_AUTHENTICATION_VAR_NAME, "StrongPass123!"));

  UT_ASSERT_FALSE (IsPasswordVerified (&gUserAuthenticationGuid, "", AsciiStrSize ("")));
  UT_ASSERT_EQUAL (mAdminPasswordTryCount, 0);

  UT_ASSERT_STATUS_EQUAL (HandlerVerifyPassword ("WrongPass123!"), EFI_SECURITY_VIOLATION);
  UT_ASSERT_EQUAL (mAdminPasswordTryCount, 1);

  UT_ASSERT_NOT_EFI_ERROR (HandlerVerifyPassword ("StrongPass123!"));
  UT_ASSERT_EQUAL (mAdminPasswordTryCount, 0);
  UT_ASSERT_TRUE (mPasswordVerified);

  for (Index = 1; Index < PASSWORD_MAX_TRY_COUNT; Index++) {
    UT_ASSERT_STATUS_EQUAL (HandlerVerifyPassword ("WrongPass123!"), EFI_SECURITY_VIOLATION);
    UT_ASSERT_EQUAL (mAdminPasswordTryCount, Index);
  }

  UT_ASSERT_STATUS_EQUAL (HandlerVerifyPassword ("WrongPass123!"), EFI_ACCESS_DENIED);
  UT_ASSERT_EQUAL (mAdminPasswordTryCount, PASSWORD_MAX_TRY_COUNT);
  UT_ASSERT_STATUS_EQUAL (HandlerVerifyPassword ("StrongPass123!"), EFI_ACCESS_DENIED);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetPasswordRejectsOldPasswordMismatchAndHistoryReuse (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (StorePassword (USER_AUTHENTICATION_VAR_NAME, "OldStrong123!"));
  UT_ASSERT_NOT_EFI_ERROR (StorePassword (L"Password0001", "HistoryPass123!"));

  UT_ASSERT_STATUS_EQUAL (
    HandlerSetPassword ("NewStrong123!", "WrongPass123!"),
    EFI_SECURITY_VIOLATION
    );
  UT_ASSERT_EQUAL (mAdminPasswordTryCount, 1);

  mAdminPasswordTryCount = 0;
  UT_ASSERT_STATUS_EQUAL (
    HandlerSetPassword ("HistoryPass123!", "OldStrong123!"),
    EFI_ALREADY_STARTED
    );
  UT_ASSERT_EQUAL (mAdminPasswordTryCount, 0);
  UT_ASSERT_FALSE (
    IsPasswordInHistory (
      &gUserAuthenticationGuid,
      "OtherStrong123!",
      AsciiStrSize ("OtherStrong123!")
      )
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestVerificationPolicyAndWasVerifiedStatus (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8                                  Buffer[TEST_COMM_BUF_SIZE];
  UINTN                                  Size;
  MM_PASSWORD_COMMUNICATE_HEADER         *Header;
  MM_PASSWORD_COMMUNICATE_VERIFY_POLICY  *Policy;

  Header = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_WAS_PASSWORD_VERIFIED, 0, &Size);
  UT_ASSERT_STATUS_EQUAL (RunHandler (Buffer, Size), EFI_NOT_STARTED);

  Header = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_GET_VERIFY_POLICY, sizeof (*Policy), &Size);
  Policy = (MM_PASSWORD_COMMUNICATE_VERIFY_POLICY *)(Header + 1);
  UT_ASSERT_NOT_EFI_ERROR (RunHandler (Buffer, Size));
  UT_ASSERT_TRUE (Policy->NeedReVerify);

  Header               = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_SET_VERIFY_POLICY, sizeof (*Policy), &Size);
  Policy               = (MM_PASSWORD_COMMUNICATE_VERIFY_POLICY *)(Header + 1);
  Policy->NeedReVerify = FALSE;
  UT_ASSERT_NOT_EFI_ERROR (RunHandler (Buffer, Size));
  UT_ASSERT_FALSE (mNeedReVerify);

  Header = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_GET_VERIFY_POLICY, sizeof (*Policy), &Size);
  Policy = (MM_PASSWORD_COMMUNICATE_VERIFY_POLICY *)(Header + 1);
  UT_ASSERT_NOT_EFI_ERROR (RunHandler (Buffer, Size));
  UT_ASSERT_FALSE (Policy->NeedReVerify);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSetGetAndClearPasswordHash (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UINT8                                  Buffer[TEST_COMM_BUF_SIZE];
  UINTN                                  Size;
  UINTN                                  Index;
  MM_PASSWORD_COMMUNICATE_HEADER         *Header;
  MM_PASSWORD_COMMUNICATE_PASSWORD_HASH  *HashPayload;
  UINT8                                  ExpectedSalt[PASSWORD_SALT_SIZE];
  UINT8                                  ExpectedHash[PASSWORD_HASH_SIZE];

  for (Index = 0; Index < sizeof (ExpectedSalt); Index++) {
    ExpectedSalt[Index] = (UINT8)(0x30 + Index);
  }

  for (Index = 0; Index < sizeof (ExpectedHash); Index++) {
    ExpectedHash[Index] = (UINT8)(0x70 + Index);
  }

  Header      = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_SET_PASSWORD_HASH, sizeof (*HashPayload), &Size);
  HashPayload = (MM_PASSWORD_COMMUNICATE_PASSWORD_HASH *)(Header + 1);
  CopyMem (HashPayload->PasswordSalt, ExpectedSalt, sizeof (ExpectedSalt));
  CopyMem (HashPayload->PasswordHash, ExpectedHash, sizeof (ExpectedHash));
  UT_ASSERT_NOT_EFI_ERROR (RunHandler (Buffer, Size));

  Header      = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_GET_PASSWORD_HASH, sizeof (*HashPayload), &Size);
  HashPayload = (MM_PASSWORD_COMMUNICATE_PASSWORD_HASH *)(Header + 1);
  UT_ASSERT_NOT_EFI_ERROR (RunHandler (Buffer, Size));
  UT_ASSERT_MEM_EQUAL (HashPayload->PasswordSalt, ExpectedSalt, sizeof (ExpectedSalt));
  UT_ASSERT_MEM_EQUAL (HashPayload->PasswordHash, ExpectedHash, sizeof (ExpectedHash));

  Header                     = BuildMessage (Buffer, MM_PASSWORD_FUNCTION_SET_PASSWORD_HASH, sizeof (*HashPayload), &Size);
  HashPayload                = (MM_PASSWORD_COMMUNICATE_PASSWORD_HASH *)(Header + 1);
  HashPayload->ClearPassword = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (RunHandler (Buffer, Size));
  UT_ASSERT_TRUE (FindVariable (USER_AUTHENTICATION_VAR_NAME, &gUserAuthenticationGuid) == NULL);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestPasswordMmInitRegistersHandlerAndAssertsOnMissingVariableProtocol (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_NOT_EFI_ERROR (PasswordMmInit (NULL, &mMmst));
  UT_ASSERT_EQUAL (mMmLocateProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mMmiHandlerRegisterCallCount, 1);
  UT_ASSERT_TRUE (mHandle == TEST_HANDLER_HANDLE);

  ResetTestState ();
  UT_ASSERT_NOT_EFI_ERROR (StorePassword (USER_AUTHENTICATION_VAR_NAME, "OldStrong123!"));
  mPasswordCleared = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (PasswordMmInit (NULL, &mMmst));
  UT_ASSERT_TRUE (FindVariable (USER_AUTHENTICATION_VAR_NAME, &gUserAuthenticationGuid) == NULL);

  ResetTestState ();
  mMmLocateProtocolStatus = EFI_NOT_FOUND;
  UT_EXPECT_ASSERT_FAILURE (PasswordMmInit (NULL, &mMmst), NULL);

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
             "MM password handler security decisions",
             "UserAuthenticationMm",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "Require strong password length and character classes", "PasswordStrength", TestPasswordStrengthRequiresLengthAndCharacterClasses, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Ignore invalid MM handler buffers", "InvalidBuffers", TestHandlerRejectsInvalidBuffersWithoutCrashing, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reject invalid payload sizes and unknown functions", "InvalidPayloads", TestHandlerRejectsInvalidPayloadSizesAndUnknownFunction, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reject missing password terminators and set-password lockout", "PasswordTerminators", TestHandlerRejectsMissingTerminatorsAndSetPasswordLockout, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Report missing password and zero missing hash payloads", "MissingPassword", TestHandlerReportsMissingPasswordAndZeroesMissingHash, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Cover set-password clear and save failures", "SetPasswordFailures", TestSetPasswordCoversSetClearAndSaveFailures, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reject weak password then save strong password and history", "SetStrongPassword", TestSetPasswordRejectsWeakThenSavesStrongPasswordAndHistory, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Track verification failures and reset try count on success", "VerifyTryCount", TestVerifyPasswordTracksFailuresAccessDeniedAndSuccessReset, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Reject old-password mismatch and password history reuse", "SetPasswordHistory", TestSetPasswordRejectsOldPasswordMismatchAndHistoryReuse, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Get and set verification policy state", "VerifyPolicy", TestVerificationPolicyAndWasVerifiedStatus, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Set, get, and clear password hash payloads", "SetGetClearHash", TestSetGetAndClearPasswordHash, TestSetup, NULL, NULL);
  AddTestCase (Suite, "Initialize handler and assert on missing SMM variable protocol", "PasswordMmInit", TestPasswordMmInitRegistersHandlerAndAssertsOnMissingVariableProtocol, TestSetup, NULL, NULL);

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
