/** @file

  Host-based unit tests for PlatformRedfishBootDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/JsonLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>

#include "../PlatformRedfishBootDxe.h"

#define UNIT_TEST_NAME            "PlatformRedfishBootDxe Unit Tests"
#define UNIT_TEST_VERSION         "1.0"
#define TEST_IMAGE_HANDLE         ((EFI_HANDLE)(UINTN)0xB0070001)
#define TEST_HII_HANDLE           ((EFI_HII_HANDLE)(UINTN)0xB0070002)
#define TEST_EVENT                ((EFI_EVENT)(UINTN)0xB0070003)
#define STR_BOOT_ORDER_LIST       1
#define STR_BOOT_ORDER_LIST_HELP  2

STATIC EFI_STATUS                                  mSetVariableStatus;
STATIC UINTN                                       mSetVariableCallCount;
STATIC UINT32                                      mSetVariableAttributes;
STATIC UINTN                                       mSetVariableSize;
STATIC UINT16                                      mSetVariableData[8];
STATIC BOOLEAN                                     mBootOrderPresent;
STATIC UINT16                                      mBootOrder[8];
STATIC UINTN                                       mBootOrderSize;
STATIC EFI_STATUS                                  mInstallMultipleStatus;
STATIC EFI_STATUS                                  mInstallProtocolStatus;
STATIC EFI_STATUS                                  mUninstallProtocolStatus;
STATIC UINTN                                       mInstallMultipleCallCount;
STATIC UINTN                                       mInstallProtocolCallCount;
STATIC UINTN                                       mUninstallProtocolCallCount;
STATIC UINTN                                       mCloseEventCallCount;
STATIC UINTN                                       mHiiAddPackagesCallCount;
STATIC UINTN                                       mHiiRemovePackagesCallCount;
STATIC EFI_HII_HANDLE                              mHiiAddPackagesReturn;
STATIC UINTN                                       mCreateEventCallCount;
STATIC EFI_STATUS                                  mCreateEventStatus;
STATIC EFI_EVENT_NOTIFY                            mCreateEventNotify;
STATIC VOID                                        *mCreateEventContext;
STATIC VOID                                        *mInstalledAddendumInterface;
STATIC VOID                                        *mUninstalledAddendumInterface;
STATIC UINTN                                       mHiiSetStringCallCount;
STATIC EFI_HII_HANDLE                              mHiiSetStringHandle;
STATIC EFI_STRING_ID                               mHiiSetStringId;
STATIC EFI_STRING_ID                               mHiiSetStringReturn;
STATIC CHAR16                                      mHiiSetStringValues[4][CONFIG_LANGUAGE_SIZE];
STATIC CHAR8                                       mHiiSetStringLanguages[4][SCHEMA_STRING_SIZE];
STATIC BOOLEAN                                     mHiiConfigHdrMatch;
STATIC UINTN                                       mBlockToConfigCallCount;
STATIC UINTN                                       mConfigToBlockCallCount;
STATIC EFI_STATUS                                  mBlockToConfigStatus;
STATIC EFI_STATUS                                  mConfigToBlockStatus;
STATIC EFI_STRING                                  mBlockToConfigResults;
STATIC PLATFORM_REDFISH_BOOT_OPTION_VARSTORE_DATA  mConfigToBlockData;
STATIC UINTN                                       mGetLoadOptionsCallCount;
STATIC UINTN                                       mFreeLoadOptionsCallCount;
STATIC UINTN                                       mRefreshAllBootOptionCallCount;
STATIC UINTN                                       mHiiUpdateFormCallCount;
STATIC UINTN                                       mOneOfOptionCallCount;
STATIC UINTN                                       mOrderedListCallCount;
STATIC BOOLEAN                                     mBootManagerLoadOptionsPresent;
STATIC EFI_BOOT_MANAGER_LOAD_OPTION                mBootManagerLoadOptions[4];
STATIC UINTN                                       mBootManagerLoadOptionCount;
STATIC VENDOR_DEVICE_PATH                          mEfiDevicePath;
STATIC BBS_BBS_DEVICE_PATH                         mLegacyDevicePath;
STATIC EFI_HII_CONFIG_ROUTING_PROTOCOL             mConfigRouting;
STATIC EFI_RUNTIME_SERVICES                        mRuntimeServices;
STATIC EFI_BOOT_SERVICES                           mBootServices;
STATIC BOOLEAN                                     mFailNextJsonClone;
STATIC BOOLEAN                                     mFailNextJsonObjectInit;
STATIC EFI_STATUS                                  mJsonObjectClearStatus;
STATIC CONST CHAR8                                 *mJsonObjectSetValueFailKey;

EFI_RUNTIME_SERVICES             *gRT               = &mRuntimeServices;
EFI_BOOT_SERVICES                *gBS               = &mBootServices;
EFI_HII_CONFIG_ROUTING_PROTOCOL  *gHiiConfigRouting = NULL;

UINT8  PlatformRedfishBootVfrBin[1];
UINT8  PlatformRedfishBootDxeStrings[1];

STATIC
EFI_STATUS
EFIAPI
UnitTestSetVariable (
  IN CHAR16    *Name,
  IN EFI_GUID  *Guid,
  IN UINT32    Attributes,
  IN UINTN     Size,
  IN VOID      *Data
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallProtocolInterface (
  IN OUT EFI_HANDLE      *Handle,
  IN EFI_GUID            *Protocol,
  IN EFI_INTERFACE_TYPE  InterfaceType,
  IN VOID                *Interface
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestUninstallProtocolInterface (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *Protocol,
  IN VOID        *Interface
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseEvent (
  IN EFI_EVENT  Event
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestBlockToConfig (
  IN CONST  EFI_HII_CONFIG_ROUTING_PROTOCOL  *This,
  IN CONST  EFI_STRING                       ConfigRequest,
  IN CONST  UINT8                            *Block,
  IN CONST  UINTN                            BlockSize,
  OUT       EFI_STRING                       *Config,
  OUT       EFI_STRING                       *Progress
  );

STATIC
EFI_STATUS
EFIAPI
UnitTestConfigToBlock (
  IN CONST  EFI_HII_CONFIG_ROUTING_PROTOCOL  *This,
  IN CONST  EFI_STRING                       ConfigResp,
  IN OUT    UINT8                            *Block,
  IN OUT    UINTN                            *BlockSize,
  OUT       EFI_STRING                       *Progress
  );

#include "../PlatformRedfishBootDxe.c"

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (mSetVariableData, sizeof (mSetVariableData));
  ZeroMem (mBootOrder, sizeof (mBootOrder));
  ZeroMem (mHiiSetStringValues, sizeof (mHiiSetStringValues));
  ZeroMem (mHiiSetStringLanguages, sizeof (mHiiSetStringLanguages));
  ZeroMem (&mConfigToBlockData, sizeof (mConfigToBlockData));
  ZeroMem (mBootManagerLoadOptions, sizeof (mBootManagerLoadOptions));
  ZeroMem (&mEfiDevicePath, sizeof (mEfiDevicePath));
  ZeroMem (&mLegacyDevicePath, sizeof (mLegacyDevicePath));
  ZeroMem (&mConfigRouting, sizeof (mConfigRouting));
  ZeroMem (&mRuntimeServices, sizeof (mRuntimeServices));
  ZeroMem (&mBootServices, sizeof (mBootServices));

  mSetVariableStatus             = EFI_SUCCESS;
  mSetVariableCallCount          = 0;
  mSetVariableAttributes         = 0;
  mSetVariableSize               = 0;
  mBootOrderPresent              = FALSE;
  mBootOrderSize                 = 0;
  mInstallMultipleStatus         = EFI_SUCCESS;
  mInstallProtocolStatus         = EFI_SUCCESS;
  mUninstallProtocolStatus       = EFI_SUCCESS;
  mInstallMultipleCallCount      = 0;
  mInstallProtocolCallCount      = 0;
  mUninstallProtocolCallCount    = 0;
  mCloseEventCallCount           = 0;
  mHiiAddPackagesCallCount       = 0;
  mHiiRemovePackagesCallCount    = 0;
  mHiiAddPackagesReturn          = TEST_HII_HANDLE;
  mCreateEventCallCount          = 0;
  mCreateEventStatus             = EFI_SUCCESS;
  mCreateEventNotify             = NULL;
  mCreateEventContext            = NULL;
  mInstalledAddendumInterface    = NULL;
  mUninstalledAddendumInterface  = NULL;
  mHiiSetStringCallCount         = 0;
  mHiiSetStringHandle            = NULL;
  mHiiSetStringId                = 0;
  mHiiSetStringReturn            = 1;
  mHiiConfigHdrMatch             = FALSE;
  mBlockToConfigCallCount        = 0;
  mConfigToBlockCallCount        = 0;
  mBlockToConfigStatus           = EFI_SUCCESS;
  mConfigToBlockStatus           = EFI_SUCCESS;
  mBlockToConfigResults          = NULL;
  mGetLoadOptionsCallCount       = 0;
  mFreeLoadOptionsCallCount      = 0;
  mRefreshAllBootOptionCallCount = 0;
  mHiiUpdateFormCallCount        = 0;
  mOneOfOptionCallCount          = 0;
  mOrderedListCallCount          = 0;
  mBootManagerLoadOptionsPresent = FALSE;
  mBootManagerLoadOptionCount    = 0;
  mFailNextJsonClone             = FALSE;
  mFailNextJsonObjectInit        = FALSE;
  mJsonObjectClearStatus         = EFI_SUCCESS;
  mJsonObjectSetValueFailKey     = NULL;
  mHiiHandle                     = NULL;
  mDriverHandle                  = NULL;
  mEvent                         = NULL;

  mConfigRouting.BlockToConfig = UnitTestBlockToConfig;
  mConfigRouting.ConfigToBlock = UnitTestConfigToBlock;
  gHiiConfigRouting            = &mConfigRouting;

  mEfiDevicePath.Header.Type      = HARDWARE_DEVICE_PATH;
  mEfiDevicePath.Header.SubType   = HW_VENDOR_DP;
  mEfiDevicePath.Header.Length[0] = (UINT8)sizeof (VENDOR_DEVICE_PATH);
  mEfiDevicePath.Header.Length[1] = (UINT8)(sizeof (VENDOR_DEVICE_PATH) >> 8);
  mEfiDevicePath.Guid             = gPlatformRedfishBootFormsetGuid;

  mLegacyDevicePath.Header.Type      = BBS_DEVICE_PATH;
  mLegacyDevicePath.Header.SubType   = BBS_BBS_DP;
  mLegacyDevicePath.Header.Length[0] = (UINT8)sizeof (BBS_BBS_DEVICE_PATH);
  mLegacyDevicePath.Header.Length[1] = (UINT8)(sizeof (BBS_BBS_DEVICE_PATH) >> 8);
  mLegacyDevicePath.DeviceType       = BBS_TYPE_HARDDRIVE;
  mLegacyDevicePath.StatusFlag       = 0;
  mLegacyDevicePath.String[0]        = '\0';

  mRuntimeServices.SetVariable = UnitTestSetVariable;

  mBootServices.InstallMultipleProtocolInterfaces =
    UnitTestInstallMultipleProtocolInterfaces;
  mBootServices.InstallProtocolInterface   = UnitTestInstallProtocolInterface;
  mBootServices.UninstallProtocolInterface = UnitTestUninstallProtocolInterface;
  mBootServices.CloseEvent                 = UnitTestCloseEvent;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
UnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  return UNIT_TEST_PASSED;
}

EFI_STATUS
EFIAPI
GetEfiGlobalVariable2 (
  IN CONST CHAR16  *Name,
  OUT VOID         **Value,
  OUT UINTN        *Size OPTIONAL
  )
{
  if ((Name == NULL) || (Value == NULL)) {
    return EFI_INVALID_PARAMETER;
  }

  *Value = NULL;
  if (Size != NULL) {
    *Size = 0;
  }

  if (!mBootOrderPresent) {
    return EFI_NOT_FOUND;
  }

  *Value = AllocateCopyPool (mBootOrderSize, mBootOrder);
  if (*Value == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  if (Size != NULL) {
    *Size = mBootOrderSize;
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestSetVariable (
  IN CHAR16    *Name,
  IN EFI_GUID  *Guid,
  IN UINT32    Attributes,
  IN UINTN     Size,
  IN VOID      *Data
  )
{
  mSetVariableCallCount++;
  mSetVariableAttributes = Attributes;
  mSetVariableSize       = Size;

  if ((Data != NULL) && (Size <= sizeof (mSetVariableData))) {
    CopyMem (mSetVariableData, Data, Size);
  }

  return mSetVariableStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallMultipleProtocolInterfaces (
  IN OUT EFI_HANDLE  *Handle,
  ...
  )
{
  mInstallMultipleCallCount++;
  if (!EFI_ERROR (mInstallMultipleStatus) && (Handle != NULL) &&
      (*Handle == NULL))
  {
    *Handle = TEST_IMAGE_HANDLE;
  }

  return mInstallMultipleStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallProtocolInterface (
  IN OUT EFI_HANDLE      *Handle,
  IN EFI_GUID            *Protocol,
  IN EFI_INTERFACE_TYPE  InterfaceType,
  IN VOID                *Interface
  )
{
  mInstallProtocolCallCount++;
  mInstalledAddendumInterface = Interface;
  return mInstallProtocolStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestUninstallProtocolInterface (
  IN EFI_HANDLE  Handle,
  IN EFI_GUID    *Protocol,
  IN VOID        *Interface
  )
{
  mUninstallProtocolCallCount++;
  mUninstalledAddendumInterface = Interface;
  return mUninstallProtocolStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestCloseEvent (
  IN EFI_EVENT  Event
  )
{
  mCloseEventCallCount++;
  return EFI_SUCCESS;
}

EFI_HII_HANDLE
EFIAPI
HiiAddPackages (
  IN CONST EFI_GUID    *PackageListGuid,
  IN       EFI_HANDLE  DeviceHandle OPTIONAL,
  ...
  )
{
  mHiiAddPackagesCallCount++;
  return mHiiAddPackagesReturn;
}

VOID
EFIAPI
HiiRemovePackages (
  IN EFI_HII_HANDLE  HiiHandle
  )
{
  mHiiRemovePackagesCallCount++;
}

EFI_STRING_ID
EFIAPI
HiiSetString (
  IN EFI_HII_HANDLE    HiiHandle,
  IN EFI_STRING_ID     StringId OPTIONAL,
  IN CONST EFI_STRING  String,
  IN CONST CHAR8       *SupportedLanguages OPTIONAL
  )
{
  UINTN  Index;

  Index = mHiiSetStringCallCount++;
  if (Index < ARRAY_SIZE (mHiiSetStringValues)) {
    StrnCpyS (
      mHiiSetStringValues[Index],
      ARRAY_SIZE (mHiiSetStringValues[Index]),
      String,
      ARRAY_SIZE (mHiiSetStringValues[Index]) - 1
      );
    if (SupportedLanguages != NULL) {
      AsciiStrnCpyS (
        mHiiSetStringLanguages[Index],
        ARRAY_SIZE (mHiiSetStringLanguages[Index]),
        SupportedLanguages,
        ARRAY_SIZE (mHiiSetStringLanguages[Index]) - 1
        );
    }
  }

  mHiiSetStringHandle = HiiHandle;
  mHiiSetStringId     = StringId;

  return mHiiSetStringReturn;
}

BOOLEAN
EFIAPI
HiiIsConfigHdrMatch (
  IN CONST EFI_STRING  ConfigHdr,
  IN CONST EFI_GUID    *Guid OPTIONAL,
  IN CONST CHAR16      *Name OPTIONAL
  )
{
  return mHiiConfigHdrMatch;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestBlockToConfig (
  IN CONST  EFI_HII_CONFIG_ROUTING_PROTOCOL  *This,
  IN CONST  EFI_STRING                       ConfigRequest,
  IN CONST  UINT8                            *Block,
  IN CONST  UINTN                            BlockSize,
  OUT       EFI_STRING                       *Config,
  OUT       EFI_STRING                       *Progress
  )
{
  mBlockToConfigCallCount++;

  if (Config != NULL) {
    *Config = mBlockToConfigResults;
  }

  if (Progress != NULL) {
    *Progress = (EFI_STRING)ConfigRequest;
  }

  return mBlockToConfigStatus;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestConfigToBlock (
  IN CONST  EFI_HII_CONFIG_ROUTING_PROTOCOL  *This,
  IN CONST  EFI_STRING                       ConfigResp,
  IN OUT    UINT8                            *Block,
  IN OUT    UINTN                            *BlockSize,
  OUT       EFI_STRING                       *Progress
  )
{
  UINTN  CopySize;

  mConfigToBlockCallCount++;

  if ((Block != NULL) && (BlockSize != NULL)) {
    CopySize = MIN (*BlockSize, sizeof (mConfigToBlockData));
    CopyMem (Block, &mConfigToBlockData, CopySize);
    *BlockSize = CopySize;
  }

  if (Progress != NULL) {
    *Progress = (EFI_STRING)ConfigResp;
  }

  return mConfigToBlockStatus;
}

VOID *
EFIAPI
HiiAllocateOpCodeHandle (
  VOID
  )
{
  return AllocateZeroPool (1);
}

VOID
EFIAPI
HiiFreeOpCodeHandle (
  IN VOID  *OpCodeHandle
  )
{
  FreePool (OpCodeHandle);
}

UINT8 *
EFIAPI
HiiCreateGuidOpCode (
  IN VOID            *OpCodeHandle,
  IN CONST EFI_GUID  *Guid,
  IN CONST VOID      *GuidOpCode OPTIONAL,
  IN UINTN           OpCodeSize
  )
{
  return AllocateZeroPool (OpCodeSize);
}

UINT8 *
EFIAPI
HiiCreateOneOfOptionOpCode (
  IN VOID    *OpCodeHandle,
  IN UINT16  StringId,
  IN UINT8   Flags,
  IN UINT8   Type,
  IN UINT64  Value
  )
{
  mOneOfOptionCallCount++;
  return (UINT8 *)OpCodeHandle;
}

UINT8 *
EFIAPI
HiiCreateOrderedListOpCode (
  IN VOID             *OpCodeHandle,
  IN EFI_QUESTION_ID  QuestionId,
  IN EFI_VARSTORE_ID  VarStoreId,
  IN UINT16           VarOffset,
  IN EFI_STRING_ID    Prompt,
  IN EFI_STRING_ID    Help,
  IN UINT8            QuestionFlags,
  IN UINT8            OrderedListFlags,
  IN UINT8            DataType,
  IN UINT8            MaxContainers,
  IN VOID             *OptionsOpCodeHandle,
  IN VOID             *DefaultsOpCodeHandle OPTIONAL
  )
{
  mOrderedListCallCount++;
  return (UINT8 *)OpCodeHandle;
}

EFI_STATUS
EFIAPI
HiiUpdateForm (
  IN EFI_HII_HANDLE  HiiHandle,
  IN EFI_GUID        *FormSetGuid OPTIONAL,
  IN EFI_FORM_ID     FormId,
  IN VOID            *StartOpCodeHandle,
  IN VOID            *EndOpCodeHandle OPTIONAL
  )
{
  mHiiUpdateFormCallCount++;
  return EFI_SUCCESS;
}

EFI_BOOT_MANAGER_LOAD_OPTION *
EFIAPI
EfiBootManagerGetLoadOptions (
  OUT UINTN                             *LoadOptionCount,
  IN EFI_BOOT_MANAGER_LOAD_OPTION_TYPE  LoadOptionType
  )
{
  mGetLoadOptionsCallCount++;

  if (LoadOptionCount != NULL) {
    *LoadOptionCount = mBootManagerLoadOptionsPresent ?
                       mBootManagerLoadOptionCount :
                       0;
  }

  return mBootManagerLoadOptionsPresent ? mBootManagerLoadOptions : NULL;
}

EFI_STATUS
EFIAPI
EfiBootManagerFreeLoadOptions (
  IN EFI_BOOT_MANAGER_LOAD_OPTION  *LoadOptions,
  IN UINTN                         LoadOptionCount
  )
{
  mFreeLoadOptionsCallCount++;
  return EFI_SUCCESS;
}

VOID
EFIAPI
EfiBootManagerRefreshAllBootOption (
  VOID
  )
{
  mRefreshAllBootOptionCallCount++;
}

EFI_STATUS
EFIAPI
CreateReadyToProvisioningEvent (
  IN  EFI_EVENT_NOTIFY  NotifyFunction OPTIONAL,
  IN  VOID              *NotifyContext OPTIONAL,
  OUT EFI_EVENT         *ReadyToProvisioningEvent
  )
{
  mCreateEventCallCount++;
  mCreateEventNotify  = NotifyFunction;
  mCreateEventContext = NotifyContext;

  if (EFI_ERROR (mCreateEventStatus)) {
    return mCreateEventStatus;
  }

  *ReadyToProvisioningEvent = TEST_EVENT;
  return EFI_SUCCESS;
}

EFI_STATUS
DumpJsonValue (
  IN UINTN             ErrorLevel,
  IN EDKII_JSON_VALUE  JsonValue
  )
{
  return EFI_SUCCESS;
}

typedef struct JSON_NODE JSON_NODE;

typedef struct {
  CHAR8        *Key;
  JSON_NODE    *Value;
} JSON_OBJECT_ENTRY;

struct JSON_NODE {
  EDKII_JSON_TYPE    Type;
  UINTN              RefCount;
  union {
    CHAR8    *String;
    struct {
      JSON_OBJECT_ENTRY    *Entries;
      UINTN                Count;
    } Object;
    struct {
      JSON_NODE    **Items;
      UINTN        Count;
    } Array;
  } Data;
};

STATIC
CHAR8 *
DuplicateAsciiString (
  IN CONST CHAR8  *String
  )
{
  return AllocateCopyPool (AsciiStrSize (String), String);
}

STATIC
JSON_NODE *
JsonNodeAllocate (
  IN EDKII_JSON_TYPE  Type
  )
{
  JSON_NODE  *Node;

  Node = AllocateZeroPool (sizeof (*Node));
  if (Node != NULL) {
    Node->Type     = Type;
    Node->RefCount = 1;
  }

  return Node;
}

STATIC
VOID
JsonValueRetain (
  IN EDKII_JSON_VALUE  Json
  )
{
  JSON_NODE  *Node;

  Node = (JSON_NODE *)Json;
  if (Node != NULL) {
    Node->RefCount++;
  }
}

VOID
EFIAPI
JsonValueFree (
  IN EDKII_JSON_VALUE  Json
  )
{
  JSON_NODE  *Node;
  UINTN      Index;

  Node = (JSON_NODE *)Json;
  if (Node == NULL) {
    return;
  }

  if (Node->RefCount > 1) {
    Node->RefCount--;
    return;
  }

  if (Node->Type == EdkiiJsonTypeObject) {
    for (Index = 0; Index < Node->Data.Object.Count; Index++) {
      FreePool (Node->Data.Object.Entries[Index].Key);
      JsonValueFree (Node->Data.Object.Entries[Index].Value);
    }

    FreePool (Node->Data.Object.Entries);
  } else if (Node->Type == EdkiiJsonTypeArray) {
    for (Index = 0; Index < Node->Data.Array.Count; Index++) {
      JsonValueFree (Node->Data.Array.Items[Index]);
    }

    FreePool (Node->Data.Array.Items);
  } else if (Node->Type == EdkiiJsonTypeString) {
    FreePool (Node->Data.String);
  }

  FreePool (Node);
}

EDKII_JSON_VALUE
EFIAPI
JsonValueInitObject (
  VOID
  )
{
  if (mFailNextJsonObjectInit) {
    mFailNextJsonObjectInit = FALSE;
    return NULL;
  }

  return JsonNodeAllocate (EdkiiJsonTypeObject);
}

EDKII_JSON_VALUE
EFIAPI
JsonValueInitArray (
  VOID
  )
{
  return JsonNodeAllocate (EdkiiJsonTypeArray);
}

EDKII_JSON_VALUE
EFIAPI
JsonValueInitAsciiString (
  IN CONST CHAR8  *String
  )
{
  JSON_NODE  *Node;

  Node = JsonNodeAllocate (EdkiiJsonTypeString);
  if (Node == NULL) {
    return NULL;
  }

  Node->Data.String = DuplicateAsciiString (String);
  if (Node->Data.String == NULL) {
    FreePool (Node);
    return NULL;
  }

  return Node;
}

EDKII_JSON_VALUE
EFIAPI
JsonValueClone (
  IN EDKII_JSON_VALUE  Json
  )
{
  JSON_NODE         *Node;
  EDKII_JSON_VALUE  Clone;
  EDKII_JSON_VALUE  Child;
  UINTN             Index;

  if (mFailNextJsonClone) {
    mFailNextJsonClone = FALSE;
    return NULL;
  }

  Node = (JSON_NODE *)Json;
  if (Node == NULL) {
    return NULL;
  }

  if (Node->Type == EdkiiJsonTypeString) {
    return JsonValueInitAsciiString (Node->Data.String);
  }

  Clone = JsonNodeAllocate (Node->Type);
  if (Clone == NULL) {
    return NULL;
  }

  if (Node->Type == EdkiiJsonTypeObject) {
    for (Index = 0; Index < Node->Data.Object.Count; Index++) {
      Child = JsonValueClone (Node->Data.Object.Entries[Index].Value);
      if (Child == NULL) {
        JsonValueFree (Clone);
        return NULL;
      }

      JsonObjectSetValue (
        JsonValueGetObject (Clone),
        Node->Data.Object.Entries[Index].Key,
        Child
        );
      JsonValueFree (Child);
    }
  } else if (Node->Type == EdkiiJsonTypeArray) {
    for (Index = 0; Index < Node->Data.Array.Count; Index++) {
      Child = JsonValueClone (Node->Data.Array.Items[Index]);
      if (Child == NULL) {
        JsonValueFree (Clone);
        return NULL;
      }

      JsonArrayAppendValue (JsonValueGetArray (Clone), Child);
      JsonValueFree (Child);
    }
  }

  return Clone;
}

BOOLEAN
EFIAPI
JsonValueIsObject (
  IN EDKII_JSON_VALUE  Json
  )
{
  return (((JSON_NODE *)Json) != NULL) &&
         (((JSON_NODE *)Json)->Type == EdkiiJsonTypeObject);
}

BOOLEAN
EFIAPI
JsonValueIsArray (
  IN EDKII_JSON_VALUE  Json
  )
{
  return (((JSON_NODE *)Json) != NULL) &&
         (((JSON_NODE *)Json)->Type == EdkiiJsonTypeArray);
}

BOOLEAN
EFIAPI
JsonValueIsString (
  IN EDKII_JSON_VALUE  Json
  )
{
  return (((JSON_NODE *)Json) != NULL) &&
         (((JSON_NODE *)Json)->Type == EdkiiJsonTypeString);
}

EDKII_JSON_OBJECT
EFIAPI
JsonValueGetObject (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsObject (Json) ? Json : NULL;
}

EDKII_JSON_ARRAY
EFIAPI
JsonValueGetArray (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsArray (Json) ? Json : NULL;
}

CONST CHAR8 *
EFIAPI
JsonValueGetAsciiString (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsString (Json) ? ((JSON_NODE *)Json)->Data.String : NULL;
}

EFI_STATUS
EFIAPI
JsonObjectSetValue (
  IN EDKII_JSON_OBJECT  JsonObj,
  IN CONST CHAR8        *Key,
  IN EDKII_JSON_VALUE   Json
  )
{
  JSON_NODE          *Node;
  JSON_OBJECT_ENTRY  *Entries;
  UINTN              Index;

  Node = (JSON_NODE *)JsonObj;
  if (!JsonValueIsObject (Node) || (Key == NULL)) {
    return EFI_ABORTED;
  }

  if ((mJsonObjectSetValueFailKey != NULL) &&
      (AsciiStrCmp (mJsonObjectSetValueFailKey, Key) == 0))
  {
    return EFI_ABORTED;
  }

  for (Index = 0; Index < Node->Data.Object.Count; Index++) {
    if (AsciiStrCmp (Node->Data.Object.Entries[Index].Key, Key) == 0) {
      JsonValueRetain (Json);
      JsonValueFree (Node->Data.Object.Entries[Index].Value);
      Node->Data.Object.Entries[Index].Value = Json;
      return EFI_SUCCESS;
    }
  }

  Entries = AllocateZeroPool (
              sizeof (*Entries) * (Node->Data.Object.Count + 1)
              );
  if (Entries == NULL) {
    return EFI_ABORTED;
  }

  if (Node->Data.Object.Count > 0) {
    CopyMem (
      Entries,
      Node->Data.Object.Entries,
      sizeof (*Entries) * Node->Data.Object.Count
      );
    FreePool (Node->Data.Object.Entries);
  }

  Entries[Node->Data.Object.Count].Key = DuplicateAsciiString (Key);
  if (Entries[Node->Data.Object.Count].Key == NULL) {
    FreePool (Entries);
    return EFI_ABORTED;
  }

  JsonValueRetain (Json);
  Entries[Node->Data.Object.Count].Value = Json;
  Node->Data.Object.Entries              = Entries;
  Node->Data.Object.Count++;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
JsonObjectClear (
  IN EDKII_JSON_OBJECT  JsonObject
  )
{
  JSON_NODE  *Node;
  UINTN      Index;

  Node = (JSON_NODE *)JsonObject;
  if (!JsonValueIsObject (Node)) {
    return EFI_ABORTED;
  }

  if (EFI_ERROR (mJsonObjectClearStatus)) {
    return mJsonObjectClearStatus;
  }

  for (Index = 0; Index < Node->Data.Object.Count; Index++) {
    FreePool (Node->Data.Object.Entries[Index].Key);
    JsonValueFree (Node->Data.Object.Entries[Index].Value);
  }

  FreePool (Node->Data.Object.Entries);
  Node->Data.Object.Entries = NULL;
  Node->Data.Object.Count   = 0;

  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
JsonArrayAppendValue (
  IN EDKII_JSON_ARRAY  JsonArray,
  IN EDKII_JSON_VALUE  Json
  )
{
  JSON_NODE  *Node;
  JSON_NODE  **Items;

  Node = (JSON_NODE *)JsonArray;
  if (!JsonValueIsArray (Node)) {
    return EFI_ABORTED;
  }

  Items = AllocateZeroPool (sizeof (*Items) * (Node->Data.Array.Count + 1));
  if (Items == NULL) {
    return EFI_ABORTED;
  }

  if (Node->Data.Array.Count > 0) {
    CopyMem (
      Items,
      Node->Data.Array.Items,
      sizeof (*Items) * Node->Data.Array.Count
      );
    FreePool (Node->Data.Array.Items);
  }

  JsonValueRetain (Json);
  Items[Node->Data.Array.Count] = Json;
  Node->Data.Array.Items        = Items;
  Node->Data.Array.Count++;

  return EFI_SUCCESS;
}

UINTN
EFIAPI
JsonArrayCount (
  IN EDKII_JSON_ARRAY  JsonArray
  )
{
  return JsonValueIsArray (JsonArray) ?
         ((JSON_NODE *)JsonArray)->Data.Array.Count :
         0;
}

EDKII_JSON_VALUE
EFIAPI
JsonArrayGetValue (
  IN EDKII_JSON_ARRAY  JsonArray,
  IN UINTN             Index
  )
{
  JSON_NODE  *Node;

  Node = (JSON_NODE *)JsonArray;
  if (!JsonValueIsArray (Node) || (Index >= Node->Data.Array.Count)) {
    return NULL;
  }

  return Node->Data.Array.Items[Index];
}

VOID *
EFIAPI
JsonObjectIterator (
  IN EDKII_JSON_VALUE  JsonValue
  )
{
  JSON_NODE  *Node;

  Node = (JSON_NODE *)JsonValue;
  if (!JsonValueIsObject (Node) || (Node->Data.Object.Count == 0)) {
    return NULL;
  }

  return &Node->Data.Object.Entries[0];
}

EDKII_JSON_VALUE
EFIAPI
JsonObjectIteratorValue (
  IN VOID  *Iterator
  )
{
  return (Iterator == NULL) ? NULL : ((JSON_OBJECT_ENTRY *)Iterator)->Value;
}

VOID *
EFIAPI
JsonObjectIteratorNext (
  IN EDKII_JSON_VALUE  JsonValue,
  IN VOID              *Iterator
  )
{
  JSON_NODE          *Node;
  JSON_OBJECT_ENTRY  *Entry;
  UINTN              Index;

  Node  = (JSON_NODE *)JsonValue;
  Entry = (JSON_OBJECT_ENTRY *)Iterator;
  if (!JsonValueIsObject (Node) || (Entry == NULL)) {
    return NULL;
  }

  Index = (UINTN)(Entry - Node->Data.Object.Entries) + 1;
  if (Index >= Node->Data.Object.Count) {
    return NULL;
  }

  return &Node->Data.Object.Entries[Index];
}

CHAR8 *
EFIAPI
JsonObjectIteratorKey (
  IN VOID  *Iterator
  )
{
  return (Iterator == NULL) ? NULL : ((JSON_OBJECT_ENTRY *)Iterator)->Key;
}

STATIC
EDKII_JSON_VALUE
GetObjectValue (
  IN EDKII_JSON_VALUE  Json,
  IN CONST CHAR8       *Key
  )
{
  return JsonObjectFind (JsonValueGetObject (Json), (CHAR8 *)Key);
}

STATIC
UINTN
GetObjectCount (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsObject (Json) ?
         ((JSON_NODE *)Json)->Data.Object.Count :
         0;
}

STATIC
EDKII_JSON_VALUE
BuildBootOrderRoot (
  VOID
  )
{
  EDKII_JSON_VALUE  Root;
  EDKII_JSON_VALUE  Boot;
  EDKII_JSON_VALUE  BootOrder;
  EDKII_JSON_VALUE  BootOption;

  Root      = JsonValueInitObject ();
  Boot      = JsonValueInitObject ();
  BootOrder = JsonValueInitArray ();
  assert_non_null (Root);
  assert_non_null (Boot);
  assert_non_null (BootOrder);

  BootOption = JsonValueInitAsciiString ("Boot0001");
  assert_non_null (BootOption);
  assert_int_equal (
    JsonArrayAppendValue (JsonValueGetArray (BootOrder), BootOption),
    EFI_SUCCESS
    );
  JsonValueFree (BootOption);

  assert_int_equal (
    JsonObjectSetValue (
      JsonValueGetObject (Boot),
      REDFISH_BOOTORDER_OBJECT_NAME,
      BootOrder
      ),
    EFI_SUCCESS
    );
  assert_int_equal (
    JsonObjectSetValue (
      JsonValueGetObject (Root),
      REDFISH_BOOT_OBJECT_NAME,
      Boot
      ),
    EFI_SUCCESS
    );

  JsonValueFree (Boot);
  JsonValueFree (BootOrder);

  return Root;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedSchemaMatching (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_SCHEMA_INFO  SchemaInfo;
  CHAR8                         *OriginalUri;

  SchemaInfo.Uri     = "/redfish/v1/Systems/System.Embedded.1";
  SchemaInfo.Schema  = "ComputerSystem";
  SchemaInfo.Version = "v1_17_0";

  UT_ASSERT_TRUE (IsSupportedComputerSystemSchema (&SchemaInfo));

  SchemaInfo.Version = "v1_22_0";
  UT_ASSERT_TRUE (IsSupportedComputerSystemSchema (&SchemaInfo));

  SchemaInfo.Version = "v1_18_0";
  UT_ASSERT_FALSE (IsSupportedComputerSystemSchema (&SchemaInfo));

  SchemaInfo.Schema  = "Bios";
  SchemaInfo.Version = "v1_17_0";
  UT_ASSERT_FALSE (IsSupportedComputerSystemSchema (&SchemaInfo));

  UT_ASSERT_FALSE (IsSupportedComputerSystemSchema (NULL));

  OriginalUri                         = mSupportComputerSystemSchema[0].Uri;
  mSupportComputerSystemSchema[0].Uri = "/redfish/v1/Managers/BMC";
  SchemaInfo.Schema                   = "ComputerSystem";
  SchemaInfo.Version                  = "v1_17_0";
  UT_ASSERT_FALSE (IsSupportedComputerSystemSchema (&SchemaInfo));
  mSupportComputerSystemSchema[0].Uri = OriginalUri;

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestJsonObjectFind (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_JSON_VALUE  Root;
  EDKII_JSON_VALUE  Boot;

  Root = JsonValueInitObject ();
  Boot = JsonValueInitObject ();
  UT_ASSERT_NOT_NULL (Root);
  UT_ASSERT_NOT_NULL (Boot);

  UT_ASSERT_NOT_EFI_ERROR (
    JsonObjectSetValue (
      JsonValueGetObject (Root),
      REDFISH_BOOT_OBJECT_NAME,
      Boot
      )
    );

  UT_ASSERT_EQUAL (
    JsonObjectFind (JsonValueGetObject (Root), REDFISH_BOOT_OBJECT_NAME),
    Boot
    );
  UT_ASSERT_EQUAL (JsonObjectFind (JsonValueGetObject (Root), "Missing"), NULL);
  UT_ASSERT_EQUAL (JsonObjectFind (JsonValueGetObject (Boot), NULL), NULL);
  UT_ASSERT_EQUAL (JsonObjectFind (JsonValueGetArray (Boot), "Missing"), NULL);

  JsonValueFree (Root);
  JsonValueFree (Boot);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBootAddendumKeepsOnlyBootOrder (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_SCHEMA_INFO  SchemaInfo;
  EDKII_JSON_VALUE              Root;
  EDKII_JSON_VALUE              Boot;
  EDKII_JSON_VALUE              BootOrder;
  EDKII_JSON_VALUE              NewBoot;
  EDKII_JSON_VALUE              NewBootOrder;

  SchemaInfo.Uri     = "/redfish/v1/Systems/System.Embedded.1";
  SchemaInfo.Schema  = "ComputerSystem";
  SchemaInfo.Version = "v1_22_0";
  Root               = JsonValueInitObject ();
  Boot               = JsonValueInitObject ();
  BootOrder          = JsonValueInitArray ();

  UT_ASSERT_NOT_NULL (Root);
  UT_ASSERT_NOT_NULL (Boot);
  UT_ASSERT_NOT_NULL (BootOrder);

  JsonArrayAppendValue (
    JsonValueGetArray (BootOrder),
    JsonValueInitAsciiString ("Boot0003")
    );
  JsonArrayAppendValue (
    JsonValueGetArray (BootOrder),
    JsonValueInitAsciiString ("Boot0001")
    );
  JsonObjectSetValue (
    JsonValueGetObject (Boot),
    REDFISH_BOOTORDER_OBJECT_NAME,
    BootOrder
    );
  JsonObjectSetValue (
    JsonValueGetObject (Boot),
    "BootSourceOverrideEnabled",
    JsonValueInitAsciiString ("Once")
    );
  JsonObjectSetValue (
    JsonValueGetObject (Root),
    REDFISH_BOOT_OBJECT_NAME,
    Boot
    );
  JsonObjectSetValue (
    JsonValueGetObject (Root),
    "Extra",
    JsonValueInitAsciiString ("Drop")
    );

  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      )
    );

  UT_ASSERT_EQUAL (GetObjectCount (Root), 1);
  NewBoot = GetObjectValue (Root, REDFISH_BOOT_OBJECT_NAME);
  UT_ASSERT_TRUE (JsonValueIsObject (NewBoot));
  UT_ASSERT_EQUAL (GetObjectCount (NewBoot), 1);
  UT_ASSERT_EQUAL (GetObjectValue (NewBoot, "BootSourceOverrideEnabled"), NULL);

  NewBootOrder = GetObjectValue (NewBoot, REDFISH_BOOTORDER_OBJECT_NAME);
  UT_ASSERT_TRUE (JsonValueIsArray (NewBootOrder));
  UT_ASSERT_EQUAL (JsonArrayCount (JsonValueGetArray (NewBootOrder)), 2);
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (
        JsonArrayGetValue (JsonValueGetArray (NewBootOrder), 0)
        ),
      "Boot0003"
      ),
    0
    );

  JsonValueFree (Root);
  JsonValueFree (Boot);
  JsonValueFree (BootOrder);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBootAddendumRejectsInvalidInput (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_SCHEMA_INFO  SchemaInfo;
  EDKII_JSON_VALUE              Root;
  EDKII_JSON_VALUE              Boot;

  SchemaInfo.Uri     = "/redfish/v1/Systems/System.Embedded.1";
  SchemaInfo.Schema  = "ComputerSystem";
  SchemaInfo.Version = "v1_22_0";

  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (NULL, &SchemaInfo, JsonValueInitObject ()),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (&mRedfishResourceAddendum, NULL, NULL),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      JsonValueInitAsciiString ("not-object")
      ),
    EFI_INVALID_PARAMETER
    );

  Root = JsonValueInitObject ();
  UT_ASSERT_NOT_NULL (Root);

  SchemaInfo.Version = "v1_18_0";
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_UNSUPPORTED
    );

  SchemaInfo.Version = "v1_22_0";
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_NOT_FOUND
    );

  Boot = JsonValueInitObject ();
  UT_ASSERT_NOT_NULL (Boot);
  JsonObjectSetValue (JsonValueGetObject (Root), REDFISH_BOOT_OBJECT_NAME, Boot);
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_NOT_FOUND
    );

  JsonObjectSetValue (
    JsonValueGetObject (Boot),
    REDFISH_BOOTORDER_OBJECT_NAME,
    JsonValueInitAsciiString ("Boot0001")
    );
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_NOT_FOUND
    );

  JsonValueFree (Root);
  JsonValueFree (Boot);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUpdateBootOrderListReordersSubset (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PLATFORM_REDFISH_BOOT_OPTION_VARSTORE_DATA  BootOptionVar;
  UINT16                                      Expected[] = { 3, 1, 2, 4 };

  mBootOrderPresent = TRUE;
  mBootOrder[0]     = 1;
  mBootOrder[1]     = 2;
  mBootOrder[2]     = 3;
  mBootOrder[3]     = 4;
  mBootOrderSize    = sizeof (Expected);

  ZeroMem (&BootOptionVar, sizeof (BootOptionVar));
  BootOptionVar.BootOptionOrder[0] = 3;
  BootOptionVar.BootOptionOrder[1] = 1;

  UT_ASSERT_NOT_EFI_ERROR (UpdateBootOrderList (&BootOptionVar));
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mSetVariableSize, sizeof (Expected));
  UT_ASSERT_MEM_EQUAL (mSetVariableData, Expected, sizeof (Expected));
  UT_ASSERT_EQUAL (
    mSetVariableAttributes,
    EFI_VARIABLE_BOOTSERVICE_ACCESS |
    EFI_VARIABLE_RUNTIME_ACCESS |
    EFI_VARIABLE_NON_VOLATILE
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestUpdateBootOrderListHandlesErrors (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  PLATFORM_REDFISH_BOOT_OPTION_VARSTORE_DATA  BootOptionVar;
  UINT16                                      Existing[] = { 1, 2, 3 };

  ZeroMem (&BootOptionVar, sizeof (BootOptionVar));

  UT_ASSERT_STATUS_EQUAL (
    UpdateBootOrderList (NULL),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_STATUS_EQUAL (
    UpdateBootOrderList (&BootOptionVar),
    EFI_OUT_OF_RESOURCES
    );

  mBootOrderPresent                = TRUE;
  mBootOrderSize                   = sizeof (Existing);
  mBootOrder[0]                    = Existing[0];
  mBootOrder[1]                    = Existing[1];
  mBootOrder[2]                    = Existing[2];
  mSetVariableStatus               = EFI_DEVICE_ERROR;
  BootOptionVar.BootOptionOrder[0] = 2;

  UT_ASSERT_STATUS_EQUAL (
    UpdateBootOrderList (&BootOptionVar),
    EFI_DEVICE_ERROR
    );
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestConfigLanguageGeneration (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_BOOT_MANAGER_LOAD_OPTION  BootOption;

  ZeroMem (&BootOption, sizeof (BootOption));
  BootOption.OptionNumber = 0x123;

  UT_ASSERT_STATUS_EQUAL (
    UpdateConfigLanguageToValues (NULL, 1, 0, &BootOption),
    EFI_INVALID_LANGUAGE
    );
  UT_ASSERT_STATUS_EQUAL (
    UpdateConfigLanguageToValues (TEST_HII_HANDLE, 0, 0, &BootOption),
    EFI_INVALID_LANGUAGE
    );
  UT_ASSERT_STATUS_EQUAL (
    UpdateConfigLanguageToValues (TEST_HII_HANDLE, 1, 0, NULL),
    EFI_INVALID_LANGUAGE
    );

  UT_ASSERT_NOT_EFI_ERROR (
    UpdateConfigLanguageToValues (TEST_HII_HANDLE, 7, 0, &BootOption)
    );

  UT_ASSERT_EQUAL (mHiiSetStringCallCount, 2);
  UT_ASSERT_EQUAL (mHiiSetStringHandle, TEST_HII_HANDLE);
  UT_ASSERT_EQUAL (mHiiSetStringId, 7);
  UT_ASSERT_EQUAL (StrCmp (mHiiSetStringValues[0], L"Boot0123"), 0);
  UT_ASSERT_EQUAL (StrCmp (mHiiSetStringValues[1], L"Boot0123"), 0);
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      mHiiSetStringLanguages[0],
      "x-UEFI-redfish-ComputerSystem.v1_17_0"
      ),
    0
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      mHiiSetStringLanguages[1],
      "x-UEFI-redfish-ComputerSystem.v1_22_0"
      ),
    0
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestInitialHiiVariableZerosBootOrder (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mBootOptionsVarData.BootOptionOrder[0] = 3;
  mBootOptionsVarData.BootOptionOrder[1] = 1;

  UT_ASSERT_NOT_EFI_ERROR (InitialHiiVariable ());
  UT_ASSERT_EQUAL (mBootOptionsVarData.BootOptionOrder[0], 0);
  UT_ASSERT_EQUAL (mBootOptionsVarData.BootOptionOrder[1], 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBootAddendumHandlesInternalFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_SCHEMA_INFO  SchemaInfo;
  EDKII_JSON_VALUE              Root;

  SchemaInfo.Uri     = "/redfish/v1/Systems/System.Embedded.1";
  SchemaInfo.Schema  = "ComputerSystem";
  SchemaInfo.Version = "v1_22_0";

  Root               = BuildBootOrderRoot ();
  mFailNextJsonClone = TRUE;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_OUT_OF_RESOURCES
    );
  JsonValueFree (Root);

  Root                   = BuildBootOrderRoot ();
  mJsonObjectClearStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_DEVICE_ERROR
    );
  mJsonObjectClearStatus = EFI_SUCCESS;
  JsonValueFree (Root);

  Root                    = BuildBootOrderRoot ();
  mFailNextJsonObjectInit = TRUE;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_OUT_OF_RESOURCES
    );
  JsonValueFree (Root);

  Root                       = BuildBootOrderRoot ();
  mJsonObjectSetValueFailKey = REDFISH_BOOTORDER_OBJECT_NAME;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_DEVICE_ERROR
    );
  mJsonObjectSetValueFailKey = NULL;
  JsonValueFree (Root);

  Root                       = BuildBootOrderRoot ();
  mJsonObjectSetValueFailKey = REDFISH_BOOT_OBJECT_NAME;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_DEVICE_ERROR
    );
  mJsonObjectSetValueFailKey = NULL;
  JsonValueFree (Root);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRefreshBootOrderListNoOptions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_STATUS_EQUAL (RefreshBootOrderList (), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mGetLoadOptionsCallCount, 2);
  UT_ASSERT_EQUAL (mRefreshAllBootOptionCallCount, 1);
  UT_ASSERT_EQUAL (mFreeLoadOptionsCallCount, 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRefreshBootOrderListFreesEmptySnapshot (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mBootManagerLoadOptionsPresent = TRUE;
  mBootManagerLoadOptionCount    = 0;

  UT_ASSERT_STATUS_EQUAL (RefreshBootOrderList (), EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (mGetLoadOptionsCallCount, 2);
  UT_ASSERT_EQUAL (mRefreshAllBootOptionCallCount, 1);
  UT_ASSERT_EQUAL (mFreeLoadOptionsCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRefreshBootOrderListFiltersOptions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHiiHandle                     = TEST_HII_HANDLE;
  mBootManagerLoadOptionsPresent = TRUE;
  mBootManagerLoadOptionCount    = 3;

  mBootManagerLoadOptions[0].Attributes   = LOAD_OPTION_HIDDEN;
  mBootManagerLoadOptions[0].OptionNumber = 1;
  mBootManagerLoadOptions[0].Description  = L"Hidden";
  mBootManagerLoadOptions[0].FilePath     =
    (EFI_DEVICE_PATH_PROTOCOL *)&mEfiDevicePath;

  mBootManagerLoadOptions[1].Attributes   = LOAD_OPTION_ACTIVE;
  mBootManagerLoadOptions[1].OptionNumber = 2;
  mBootManagerLoadOptions[1].Description  = L"Legacy";
  mBootManagerLoadOptions[1].FilePath     =
    (EFI_DEVICE_PATH_PROTOCOL *)&mLegacyDevicePath;

  mBootManagerLoadOptions[2].Attributes   = LOAD_OPTION_ACTIVE;
  mBootManagerLoadOptions[2].OptionNumber = 4;
  mBootManagerLoadOptions[2].Description  = L"UEFI HTTP";
  mBootManagerLoadOptions[2].FilePath     =
    (EFI_DEVICE_PATH_PROTOCOL *)&mEfiDevicePath;

  UT_ASSERT_NOT_EFI_ERROR (RefreshBootOrderList ());
  UT_ASSERT_EQUAL (mGetLoadOptionsCallCount, 1);
  UT_ASSERT_EQUAL (mRefreshAllBootOptionCallCount, 0);
  UT_ASSERT_EQUAL (mFreeLoadOptionsCallCount, 1);
  UT_ASSERT_EQUAL (mOneOfOptionCallCount, 1);
  UT_ASSERT_EQUAL (mOrderedListCallCount, 1);
  UT_ASSERT_EQUAL (mHiiUpdateFormCallCount, 1);
  UT_ASSERT_EQUAL (mBootOptionsVarData.BootOptionOrder[0], 4);
  UT_ASSERT_EQUAL (mBootOptionsVarData.BootOptionOrder[1], 0);
  UT_ASSERT_EQUAL (mHiiSetStringCallCount, 3);
  UT_ASSERT_EQUAL (StrCmp (mHiiSetStringValues[0], L"UEFI HTTP"), 0);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestExtractConfigMatchedHeader (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Request;
  EFI_STRING  Progress;
  EFI_STRING  Results;

  Request               = L"GUID=boot&NAME=PlatformRedfishBootOptionVar";
  Progress              = NULL;
  Results               = NULL;
  mHiiConfigHdrMatch    = TRUE;
  mBlockToConfigResults = L"RESULT";

  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootExtractConfig (
      &mHii2RedfishConfigAccess,
      NULL,
      &Progress,
      &Results
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootExtractConfig (
      &mHii2RedfishConfigAccess,
      Request,
      NULL,
      &Results
      ),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishBootExtractConfig (
      &mHii2RedfishConfigAccess,
      Request,
      &Progress,
      &Results
      )
    );
  UT_ASSERT_EQUAL (mBlockToConfigCallCount, 1);
  UT_ASSERT_EQUAL (Results, mBlockToConfigResults);
  UT_ASSERT_EQUAL (Progress, Request + StrLen (Request));

  mHiiConfigHdrMatch = FALSE;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootExtractConfig (
      &mHii2RedfishConfigAccess,
      Request,
      &Progress,
      &Results
      ),
    EFI_NOT_FOUND
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRouteConfigMatchedHeader (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STRING  Configuration;
  EFI_STRING  Progress;

  Configuration = L"GUID=boot&NAME=PlatformRedfishBootOptionVar";
  Progress      = NULL;

  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootRouteConfig (
      &mHii2RedfishConfigAccess,
      NULL,
      &Progress
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootRouteConfig (
      &mHii2RedfishConfigAccess,
      Configuration,
      &Progress
      ),
    EFI_NOT_FOUND
    );

  mHiiConfigHdrMatch                     = TRUE;
  mBootOrderPresent                      = TRUE;
  mBootOrder[0]                          = 1;
  mBootOrder[1]                          = 2;
  mBootOrder[2]                          = 3;
  mBootOrderSize                         = 3 * sizeof (UINT16);
  mBootOptionsVarData.BootOptionOrder[0] = 1;
  mConfigToBlockData.BootOptionOrder[0]  = 3;

  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishBootRouteConfig (
      &mHii2RedfishConfigAccess,
      Configuration,
      &Progress
      )
    );
  UT_ASSERT_EQUAL (mConfigToBlockCallCount, 1);
  UT_ASSERT_EQUAL (mSetVariableCallCount, 1);
  UT_ASSERT_EQUAL (mBootOptionsVarData.BootOptionOrder[0], 3);
  UT_ASSERT_EQUAL (Progress, Configuration);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRefreshCallbacks (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_BROWSER_ACTION_REQUEST  ActionRequest;

  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishBootDriverCallback (
      &mHii2RedfishConfigAccess,
      EFI_BROWSER_ACTION_FORM_OPEN,
      BOOT_ORDER_LIST,
      EFI_IFR_TYPE_NUM_SIZE_32,
      NULL,
      &ActionRequest
      )
    );
  UT_ASSERT_EQUAL (mRefreshAllBootOptionCallCount, 1);

  ResetTestState ();
  PlatformRedfishBootReadyToProvisioning (TEST_EVENT, NULL);
  UT_ASSERT_EQUAL (mRefreshAllBootOptionCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDriverEntryInstallsAddendum (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  ImageHandle;

  ImageHandle = TEST_IMAGE_HANDLE;

  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishBootDxeDriverEntryPoint (ImageHandle, NULL)
    );
  UT_ASSERT_EQUAL (mInstallMultipleCallCount, 1);
  UT_ASSERT_EQUAL (mHiiAddPackagesCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mCreateEventNotify, PlatformRedfishBootReadyToProvisioning);
  UT_ASSERT_EQUAL (mCreateEventContext, NULL);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledAddendumInterface, &mRedfishResourceAddendum);
  UT_ASSERT_EQUAL (mHiiHandle, TEST_HII_HANDLE);
  UT_ASSERT_EQUAL (mEvent, TEST_EVENT);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDriverEntryHandlesFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_HANDLE  ImageHandle;

  ImageHandle           = TEST_IMAGE_HANDLE;
  mHiiAddPackagesReturn = NULL;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootDxeDriverEntryPoint (ImageHandle, NULL),
    EFI_OUT_OF_RESOURCES
    );
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);

  ResetTestState ();
  ImageHandle            = TEST_IMAGE_HANDLE;
  mCreateEventStatus     = EFI_DEVICE_ERROR;
  mInstallProtocolStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootDxeDriverEntryPoint (ImageHandle, NULL),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mCreateEventCallCount, 1);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDriverUnloadRemovesResources (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mHiiHandle = TEST_HII_HANDLE;
  mEvent     = TEST_EVENT;

  UT_ASSERT_NOT_EFI_ERROR (PlatformRedfishBootDxeDriverUnload (TEST_IMAGE_HANDLE));
  UT_ASSERT_EQUAL (mHiiRemovePackagesCallCount, 1);
  UT_ASSERT_EQUAL (mCloseEventCallCount, 1);
  UT_ASSERT_EQUAL (mUninstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstalledAddendumInterface, &mRedfishResourceAddendum);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestDriverUnloadToleratesUninstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mUninstallProtocolStatus = EFI_DEVICE_ERROR;

  UT_ASSERT_NOT_EFI_ERROR (PlatformRedfishBootDxeDriverUnload (TEST_IMAGE_HANDLE));
  UT_ASSERT_EQUAL (mUninstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstalledAddendumInterface, &mRedfishResourceAddendum);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestProtocolCallbacks (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_BROWSER_ACTION_REQUEST  ActionRequest;

  UT_ASSERT_EQUAL (mRedfishResourceAddendum.Revision, ADDENDUM_PROTOCOL_VERSION);
  UT_ASSERT_EQUAL (
    mRedfishResourceAddendum.GetData,
    PlatformRedfishBootAddendumData
    );
  UT_ASSERT_EQUAL (
    mRedfishResourceAddendum.GetOemData,
    PlatformRedfishBootOemData
    );
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootOemData (&mRedfishResourceAddendum, NULL, NULL),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBootDriverCallback (
      &mHii2RedfishConfigAccess,
      EFI_BROWSER_ACTION_CHANGING,
      BOOT_ORDER_LIST,
      EFI_IFR_TYPE_NUM_SIZE_32,
      NULL,
      &ActionRequest
      ),
    EFI_UNSUPPORTED
    );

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
  Suite     = NULL;

  Status = InitUnitTestFramework (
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
             "Platform Redfish Boot Tests",
             "PlatformRedfishBootDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto EXIT;
  }

  AddTestCase (
    Suite,
    "matches supported ComputerSystem schemas",
    "SupportedSchema",
    TestSupportedSchemaMatching,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "finds JSON object members",
    "JsonObjectFind",
    TestJsonObjectFind,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "keeps only Boot.BootOrder in addendum payload",
    "BootAddendumSuccess",
    TestBootAddendumKeepsOnlyBootOrder,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "rejects invalid addendum requests",
    "BootAddendumInvalid",
    TestBootAddendumRejectsInvalidInput,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "handles addendum JSON mutation failures",
    "BootAddendumInternalFailures",
    TestBootAddendumHandlesInternalFailures,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "updates BootOrder from Redfish order subset",
    "UpdateBootOrder",
    TestUpdateBootOrderListReordersSubset,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "handles BootOrder update errors",
    "UpdateBootOrderErrors",
    TestUpdateBootOrderListHandlesErrors,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "generates config language strings",
    "ConfigLanguage",
    TestConfigLanguageGeneration,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "initializes HII variable storage",
    "InitialHiiVariable",
    TestInitialHiiVariableZerosBootOrder,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "reports missing boot options during refresh",
    "RefreshNoOptions",
    TestRefreshBootOrderListNoOptions,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "frees empty boot option snapshots during refresh",
    "RefreshEmptySnapshot",
    TestRefreshBootOrderListFreesEmptySnapshot,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "filters hidden and legacy boot options during refresh",
    "RefreshFilters",
    TestRefreshBootOrderListFiltersOptions,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "extracts config for matching HII header",
    "ExtractConfig",
    TestExtractConfigMatchedHeader,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "routes config for matching HII header",
    "RouteConfig",
    TestRouteConfigMatchedHeader,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "refreshes boot order from callbacks",
    "RefreshCallbacks",
    TestRefreshCallbacks,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "installs addendum protocol on entry",
    "DriverEntry",
    TestDriverEntryInstallsAddendum,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "handles entry failures",
    "DriverEntryFailures",
    TestDriverEntryHandlesFailures,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "unloads HII, event, and addendum resources",
    "DriverUnload",
    TestDriverUnloadRemovesResources,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "tolerates addendum uninstall failures",
    "DriverUnloadFailure",
    TestDriverUnloadToleratesUninstallFailure,
    UnitTestSetup,
    NULL,
    NULL
    );
  AddTestCase (
    Suite,
    "exposes protocol callbacks",
    "ProtocolCallbacks",
    TestProtocolCallbacks,
    UnitTestSetup,
    NULL,
    NULL
    );

  Status = RunAllTestSuites (Framework);

EXIT:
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
