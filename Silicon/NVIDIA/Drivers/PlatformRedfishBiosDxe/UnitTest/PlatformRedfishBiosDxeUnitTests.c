/** @file

  Host-based unit tests for PlatformRedfishBiosDxe.

  SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/JsonLib.h>
#include <Library/MemoryAllocationLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/EdkIIRedfishPlatformConfig.h>

#define UNIT_TEST_NAME     "PlatformRedfishBiosDxe Unit Tests"
#define UNIT_TEST_VERSION  "1.0"
#define TEST_IMAGE_HANDLE  ((EFI_HANDLE)(UINTN)0xB1050001)

STATIC EFI_STATUS                     mGetAttributeStatus;
STATIC EFI_STATUS                     mGetDefaultValueStatus;
STATIC EDKII_REDFISH_ATTRIBUTE_TYPES  mAttributeType;
STATIC EDKII_REDFISH_VALUE_TYPES      mDefaultValueType;
STATIC UINTN                          mGetAttributeCallCount;
STATIC UINTN                          mGetDefaultValueCallCount;
STATIC UINTN                          mInstallProtocolCallCount;
STATIC UINTN                          mUninstallProtocolCallCount;
STATIC EFI_STATUS                     mInstallProtocolStatus;
STATIC EFI_STATUS                     mUninstallProtocolStatus;
STATIC BOOLEAN                        mAttributeReadOnly;
STATIC VOID                           *mInstalledProtocolInterface;
STATIC VOID                           *mUninstalledProtocolInterface;
STATIC UINTN                          mJsonAllocFailCountdown;
STATIC EFI_STATUS                     mJsonObjectClearStatus;
STATIC EDKII_REDFISH_ATTRIBUTE_VALUE  mEnumValues[2];

#include "../PlatformRedfishBiosDxe.c"

STATIC
CHAR8 *
DuplicateAsciiString (
  IN CONST CHAR8  *String
  )
{
  return AllocateCopyPool (AsciiStrSize (String), String);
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
    CHAR8      *String;
    INT64      Integer;
    BOOLEAN    Boolean;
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
JSON_NODE *
JsonNodeAllocate (
  IN EDKII_JSON_TYPE  Type
  )
{
  JSON_NODE  *Node;

  if (mJsonAllocFailCountdown > 0) {
    mJsonAllocFailCountdown--;
    if (mJsonAllocFailCountdown == 0) {
      return NULL;
    }
  }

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
JsonValueInitInteger (
  IN INT64  Value
  )
{
  JSON_NODE  *Node;

  Node = JsonNodeAllocate (EdkiiJsonTypeInteger);
  if (Node != NULL) {
    Node->Data.Integer = Value;
  }

  return Node;
}

EDKII_JSON_VALUE
EFIAPI
JsonValueInitBoolean (
  IN BOOLEAN  Value
  )
{
  JSON_NODE  *Node;

  Node = JsonNodeAllocate (Value ? EdkiiJsonTypeTrue : EdkiiJsonTypeFalse);
  if (Node != NULL) {
    Node->Data.Boolean = Value;
  }

  return Node;
}

EDKII_JSON_VALUE
EFIAPI
JsonValueInitTrue (
  VOID
  )
{
  return JsonValueInitBoolean (TRUE);
}

EDKII_JSON_VALUE
EFIAPI
JsonValueInitFalse (
  VOID
  )
{
  return JsonValueInitBoolean (FALSE);
}

EDKII_JSON_VALUE
EFIAPI
JsonValueInitNull (
  VOID
  )
{
  return JsonNodeAllocate (EdkiiJsonTypeNull);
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

BOOLEAN
EFIAPI
JsonValueIsInteger (
  IN EDKII_JSON_VALUE  Json
  )
{
  return (((JSON_NODE *)Json) != NULL) &&
         (((JSON_NODE *)Json)->Type == EdkiiJsonTypeInteger);
}

BOOLEAN
EFIAPI
JsonValueIsNumber (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsInteger (Json);
}

BOOLEAN
EFIAPI
JsonValueIsBoolean (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsTrue (Json) || JsonValueIsFalse (Json);
}

BOOLEAN
EFIAPI
JsonValueIsTrue (
  IN EDKII_JSON_VALUE  Json
  )
{
  return (((JSON_NODE *)Json) != NULL) &&
         (((JSON_NODE *)Json)->Type == EdkiiJsonTypeTrue);
}

BOOLEAN
EFIAPI
JsonValueIsFalse (
  IN EDKII_JSON_VALUE  Json
  )
{
  return (((JSON_NODE *)Json) != NULL) &&
         (((JSON_NODE *)Json)->Type == EdkiiJsonTypeFalse);
}

BOOLEAN
EFIAPI
JsonValueIsNull (
  IN EDKII_JSON_VALUE  Json
  )
{
  return (((JSON_NODE *)Json) != NULL) &&
         (((JSON_NODE *)Json)->Type == EdkiiJsonTypeNull);
}

EDKII_JSON_ARRAY
EFIAPI
JsonValueGetArray (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsArray (Json) ? Json : NULL;
}

EDKII_JSON_OBJECT
EFIAPI
JsonValueGetObject (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsObject (Json) ? Json : NULL;
}

CONST CHAR8 *
EFIAPI
JsonValueGetAsciiString (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsString (Json) ? ((JSON_NODE *)Json)->Data.String : NULL;
}

CONST CHAR8 *
EFIAPI
JsonValueGetString (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueGetAsciiString (Json);
}

INT64
EFIAPI
JsonValueGetInteger (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsInteger (Json) ? ((JSON_NODE *)Json)->Data.Integer : 0;
}

BOOLEAN
EFIAPI
JsonValueGetBoolean (
  IN EDKII_JSON_VALUE  Json
  )
{
  if (!JsonValueIsBoolean (Json)) {
    return FALSE;
  }

  return ((JSON_NODE *)Json)->Data.Boolean;
}

UINTN
EFIAPI
JsonObjectSize (
  IN EDKII_JSON_OBJECT  JsonObject
  )
{
  return JsonValueIsObject (JsonObject) ?
         ((JSON_NODE *)JsonObject)->Data.Object.Count :
         0;
}

EDKII_JSON_VALUE
EFIAPI
JsonObjectGetValue (
  IN CONST EDKII_JSON_OBJECT  JsonObj,
  IN CONST CHAR8              *Key
  )
{
  JSON_NODE  *Node;
  UINTN      Index;

  Node = (JSON_NODE *)JsonObj;
  if (!JsonValueIsObject (Node) || (Key == NULL)) {
    return NULL;
  }

  for (Index = 0; Index < Node->Data.Object.Count; Index++) {
    if (AsciiStrCmp (Node->Data.Object.Entries[Index].Key, Key) == 0) {
      return Node->Data.Object.Entries[Index].Value;
    }
  }

  return NULL;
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

CHAR8 *
EFIAPI
JsonDumpString (
  IN EDKII_JSON_VALUE  JsonValue,
  IN UINTN             Flags
  )
{
  return DuplicateAsciiString ("{}");
}

EDKII_JSON_TYPE
EFIAPI
JsonGetType (
  IN EDKII_JSON_VALUE  JsonValue
  )
{
  return (JsonValue == NULL) ? EdkiiJsonTypeNull : ((JSON_NODE *)JsonValue)->Type;
}

EFI_STATUS
RedfishPlatformConfigGetAttribute (
  IN  CHAR8                    *Schema,
  IN  CHAR8                    *Version,
  IN  EFI_STRING               ConfigureLang,
  OUT EDKII_REDFISH_ATTRIBUTE  *AttributeValue
  )
{
  mGetAttributeCallCount++;
  assert_string_equal (Schema, "Bios");
  assert_string_equal (Version, "v1_2_0");
  assert_non_null (ConfigureLang);
  assert_non_null (AttributeValue);
  assert_int_equal (
    StrnCmp (
      ConfigureLang,
      REDFISH_BIOS_CONFIG_LANG_PREFIX,
      StrLen (REDFISH_BIOS_CONFIG_LANG_PREFIX)
      ),
    0
    );

  if (EFI_ERROR (mGetAttributeStatus)) {
    return mGetAttributeStatus;
  }

  AttributeValue->AttributeName = DuplicateAsciiString ("FanMode");
  AttributeValue->DisplayName   = DuplicateAsciiString ("Fan speed mode");
  AttributeValue->HelpText      = DuplicateAsciiString ("Select fan policy");
  AttributeValue->MenuPath      = DuplicateAsciiString ("/Cooling");
  assert_non_null (AttributeValue->AttributeName);
  assert_non_null (AttributeValue->DisplayName);
  assert_non_null (AttributeValue->HelpText);
  assert_non_null (AttributeValue->MenuPath);

  AttributeValue->Type          = mAttributeType;
  AttributeValue->ResetRequired = TRUE;
  AttributeValue->ReadOnly      = mAttributeReadOnly;
  AttributeValue->NumMaximum    = 10;
  AttributeValue->NumMinimum    = 1;
  AttributeValue->NumStep       = 1;
  AttributeValue->StrMaxSize    = 12;
  AttributeValue->StrMinSize    = 2;

  if (mAttributeType == RedfishAttributeTypeEnumeration) {
    mEnumValues[0].ValueName          = "Enabled";
    mEnumValues[1].ValueName          = "Disabled";
    AttributeValue->Values.ValueCount = ARRAY_SIZE (mEnumValues);
    AttributeValue->Values.ValueArray = mEnumValues;
  }

  return EFI_SUCCESS;
}

EFI_STATUS
RedfishPlatformConfigGetDefaultValue (
  IN  CHAR8                *Schema,
  IN  CHAR8                *Version,
  IN  EFI_STRING           ConfigureLang,
  IN  UINT16               DefaultClass,
  OUT EDKII_REDFISH_VALUE  *Value
  )
{
  mGetDefaultValueCallCount++;
  assert_string_equal (Schema, "Bios");
  assert_string_equal (Version, "v1_2_0");
  assert_non_null (ConfigureLang);
  assert_int_equal (DefaultClass, EDKII_REDFISH_DEFAULT_CLASS_STANDARD);
  assert_non_null (Value);

  if (EFI_ERROR (mGetDefaultValueStatus)) {
    return mGetDefaultValueStatus;
  }

  Value->Type = mDefaultValueType;
  switch (mDefaultValueType) {
    case RedfishValueTypeString:
      Value->Value.Buffer = "Default";
      break;
    case RedfishValueTypeInteger:
      Value->Value.Integer = 4;
      break;
    case RedfishValueTypeBoolean:
      Value->Value.Boolean = TRUE;
      break;
    default:
      break;
  }

  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestInstallProtocolInterface (
  IN OUT EFI_HANDLE          *Handle,
  IN     EFI_GUID            *Protocol,
  IN     EFI_INTERFACE_TYPE  InterfaceType,
  IN     VOID                *Interface
  )
{
  mInstallProtocolCallCount++;
  assert_non_null (Handle);
  assert_true (CompareGuid (Protocol, &gEdkIIRedfishResourceAddendumProtocolGuid));
  assert_int_equal (InterfaceType, EFI_NATIVE_INTERFACE);

  if (!EFI_ERROR (mInstallProtocolStatus)) {
    mInstalledProtocolInterface = Interface;
  }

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
  assert_true (CompareGuid (Protocol, &gEdkIIRedfishResourceAddendumProtocolGuid));

  if (!EFI_ERROR (mUninstallProtocolStatus)) {
    mUninstalledProtocolInterface = Interface;
  }

  return mUninstallProtocolStatus;
}

STATIC
EDKII_JSON_VALUE
GetObjectValue (
  IN EDKII_JSON_VALUE  Object,
  IN CONST CHAR8       *Key
  )
{
  return JsonObjectGetValue (JsonValueGetObject (Object), Key);
}

STATIC
VOID
ResetTestState (
  VOID
  )
{
  mGetAttributeStatus           = EFI_SUCCESS;
  mGetDefaultValueStatus        = EFI_SUCCESS;
  mAttributeType                = RedfishAttributeTypeEnumeration;
  mDefaultValueType             = RedfishValueTypeString;
  mGetAttributeCallCount        = 0;
  mGetDefaultValueCallCount     = 0;
  mInstallProtocolCallCount     = 0;
  mUninstallProtocolCallCount   = 0;
  mInstallProtocolStatus        = EFI_SUCCESS;
  mUninstallProtocolStatus      = EFI_SUCCESS;
  mAttributeReadOnly            = FALSE;
  mInstalledProtocolInterface   = NULL;
  mUninstalledProtocolInterface = NULL;
  mJsonAllocFailCountdown       = 0;
  mJsonObjectClearStatus        = EFI_SUCCESS;
  ZeroMem (mEnumValues, sizeof (mEnumValues));
}

STATIC
UNIT_TEST_STATUS
EFIAPI
PlatformRedfishBiosUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  gBS->InstallProtocolInterface   = UnitTestInstallProtocolInterface;
  gBS->UninstallProtocolInterface = UnitTestUninstallProtocolInterface;

  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
PlatformRedfishBiosUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiBootServicesTableDeinit ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestSupportedBiosSchemaMatching (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_SCHEMA_INFO  SchemaInfo;
  CHAR8                         *OriginalUri;

  SchemaInfo.Uri     = "/redfish/v1/Systems/System.Embedded.1/Bios";
  SchemaInfo.Schema  = "Bios";
  SchemaInfo.Version = "v1_1_0";
  UT_ASSERT_TRUE (IsSupportedBiosSchema (&SchemaInfo));

  SchemaInfo.Version = "v1_2_0";
  UT_ASSERT_TRUE (IsSupportedBiosSchema (&SchemaInfo));

  SchemaInfo.Version = "v1_3_0";
  UT_ASSERT_FALSE (IsSupportedBiosSchema (&SchemaInfo));

  SchemaInfo.Schema = "ComputerSystem";
  UT_ASSERT_FALSE (IsSupportedBiosSchema (&SchemaInfo));
  UT_ASSERT_FALSE (IsSupportedBiosSchema (NULL));

  OriginalUri               = mSupportBiosSchema[0].Uri;
  mSupportBiosSchema[0].Uri = "/redfish/v1/Managers/BMC/Bios";
  SchemaInfo.Schema         = "Bios";
  SchemaInfo.Version        = "v1_1_0";
  UT_ASSERT_FALSE (IsSupportedBiosSchema (&SchemaInfo));
  mSupportBiosSchema[0].Uri = OriginalUri;

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestJsonValueToRedfishValueConversions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_JSON_VALUE     JsonValue;
  EDKII_REDFISH_VALUE  RedfishValue;

  JsonValue = JsonValueInitAsciiString ("Enabled");
  UT_ASSERT_NOT_EQUAL (JsonValue, NULL);
  UT_ASSERT_NOT_EFI_ERROR (
    JsonValueToRedfishValue (
      JsonValue,
      &RedfishValue
      )
    );
  UT_ASSERT_EQUAL (RedfishValue.Type, RedfishValueTypeString);
  UT_ASSERT_EQUAL (AsciiStrCmp (RedfishValue.Value.Buffer, "Enabled"), 0);
  JsonValueFree (JsonValue);

  JsonValue = JsonValueInitInteger (7);
  UT_ASSERT_NOT_EQUAL (JsonValue, NULL);
  UT_ASSERT_NOT_EFI_ERROR (
    JsonValueToRedfishValue (
      JsonValue,
      &RedfishValue
      )
    );
  UT_ASSERT_EQUAL (RedfishValue.Type, RedfishValueTypeInteger);
  UT_ASSERT_EQUAL (RedfishValue.Value.Integer, 7);
  JsonValueFree (JsonValue);

  JsonValue = JsonValueInitBoolean (TRUE);
  UT_ASSERT_NOT_EQUAL (JsonValue, NULL);
  UT_ASSERT_NOT_EFI_ERROR (
    JsonValueToRedfishValue (
      JsonValue,
      &RedfishValue
      )
    );
  UT_ASSERT_EQUAL (RedfishValue.Type, RedfishValueTypeBoolean);
  UT_ASSERT_TRUE (RedfishValue.Value.Boolean);
  JsonValueFree (JsonValue);

  JsonValue = JsonValueInitArray ();
  UT_ASSERT_NOT_EQUAL (JsonValue, NULL);
  UT_ASSERT_STATUS_EQUAL (
    JsonValueToRedfishValue (
      JsonValue,
      &RedfishValue
      ),
    EFI_UNSUPPORTED
    );
  JsonValueFree (JsonValue);

  UT_ASSERT_STATUS_EQUAL (
    JsonValueToRedfishValue (NULL, &RedfishValue),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestRedfishValueToJsonValueConversions (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_REDFISH_VALUE  RedfishValue;
  EDKII_JSON_VALUE     JsonValue;

  ZeroMem (&RedfishValue, sizeof (RedfishValue));
  RedfishValue.Type         = RedfishValueTypeString;
  RedfishValue.Value.Buffer = "Manual";
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishValueToJsonValue (
      &RedfishValue,
      &JsonValue
      )
    );
  UT_ASSERT_EQUAL (AsciiStrCmp (JsonValueGetAsciiString (JsonValue), "Manual"), 0);
  JsonValueFree (JsonValue);

  RedfishValue.Type          = RedfishValueTypeInteger;
  RedfishValue.Value.Integer = 9;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishValueToJsonValue (
      &RedfishValue,
      &JsonValue
      )
    );
  UT_ASSERT_EQUAL (JsonValueGetInteger (JsonValue), 9);
  JsonValueFree (JsonValue);

  RedfishValue.Type          = RedfishValueTypeBoolean;
  RedfishValue.Value.Boolean = TRUE;
  UT_ASSERT_NOT_EFI_ERROR (
    RedfishValueToJsonValue (
      &RedfishValue,
      &JsonValue
      )
    );
  UT_ASSERT_TRUE (JsonValueGetBoolean (JsonValue));
  JsonValueFree (JsonValue);

  RedfishValue.Type = RedfishValueTypeStringArray;
  UT_ASSERT_STATUS_EQUAL (
    RedfishValueToJsonValue (
      &RedfishValue,
      &JsonValue
      ),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    RedfishValueToJsonValue (
      NULL,
      &JsonValue
      ),
    EFI_INVALID_PARAMETER
    );
  UT_ASSERT_STATUS_EQUAL (
    RedfishValueToJsonValue (
      &RedfishValue,
      NULL
      ),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestAttributeTypeToJsonValue (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_JSON_VALUE  JsonValue;

  UT_ASSERT_NOT_EFI_ERROR (
    AttributeTypeToJsonValue (
      RedfishAttributeTypeEnumeration,
      &JsonValue
      )
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (JsonValueGetAsciiString (JsonValue), "Enumeration"),
    0
    );
  JsonValueFree (JsonValue);

  UT_ASSERT_NOT_EFI_ERROR (
    AttributeTypeToJsonValue (
      RedfishAttributeTypeString,
      &JsonValue
      )
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (JsonValueGetAsciiString (JsonValue), "String"),
    0
    );
  JsonValueFree (JsonValue);

  UT_ASSERT_NOT_EFI_ERROR (
    AttributeTypeToJsonValue (
      RedfishAttributeTypeInteger,
      &JsonValue
      )
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (JsonValueGetAsciiString (JsonValue), "Integer"),
    0
    );
  JsonValueFree (JsonValue);

  UT_ASSERT_STATUS_EQUAL (
    AttributeTypeToJsonValue (
      RedfishAttributeTypeBoolean,
      &JsonValue
      ),
    EFI_SUCCESS
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (JsonValueGetAsciiString (JsonValue), "Boolean"),
    0
    );
  JsonValueFree (JsonValue);

  UT_ASSERT_STATUS_EQUAL (
    AttributeTypeToJsonValue (
      RedfishAttributeTypePassword,
      &JsonValue
      ),
    EFI_UNSUPPORTED
    );
  UT_ASSERT_STATUS_EQUAL (
    AttributeTypeToJsonValue (
      RedfishAttributeTypeString,
      NULL
      ),
    EFI_INVALID_PARAMETER
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGenerateAttributeDetailsBuildsEnumeration (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS        Status;
  EDKII_JSON_VALUE  AttributeObj;
  EDKII_JSON_VALUE  Values;

  AttributeObj = NULL;
  Status       = GenerateAttributeDetails (
                   "Bios",
                   "v1_2_0",
                   "FanMode",
                   JsonValueInitAsciiString ("Enabled"),
                   &AttributeObj
                   );
  UT_ASSERT_NOT_EFI_ERROR (Status);
  UT_ASSERT_NOT_EQUAL (AttributeObj, NULL);
  UT_ASSERT_EQUAL (mGetAttributeCallCount, 1);
  UT_ASSERT_EQUAL (mGetDefaultValueCallCount, 1);
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "AttributeName")),
      "FanMode"
      ),
    0
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "CurrentValue")),
      "Enabled"
      ),
    0
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "DefaultValue")),
      "Default"
      ),
    0
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "DisplayName")),
      "Fan speed mode"
      ),
    0
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "Description")),
      "Select fan policy"
      ),
    0
    );
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "MenuPath")),
      "./Device Manager/Cooling"
      ),
    0
    );
  UT_ASSERT_FALSE (JsonValueGetBoolean (GetObjectValue (AttributeObj, "ReadOnly")));
  UT_ASSERT_TRUE (JsonValueGetBoolean (GetObjectValue (AttributeObj, "ResetRequired")));
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "Type")),
      "Enumeration"
      ),
    0
    );

  Values = GetObjectValue (AttributeObj, "Values");
  UT_ASSERT_TRUE (JsonValueIsArray (Values));
  UT_ASSERT_EQUAL (JsonArrayCount (JsonValueGetArray (Values)), 2);
  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (JsonArrayGetValue (JsonValueGetArray (Values), 0)),
      "Enabled"
      ),
    0
    );

  JsonValueFree (AttributeObj);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGenerateAttributeDetailsBuildsString (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_JSON_VALUE  AttributeObj;
  EDKII_JSON_VALUE  CurrentValue;

  mAttributeType    = RedfishAttributeTypeString;
  mDefaultValueType = RedfishValueTypeString;
  AttributeObj      = NULL;
  CurrentValue      = JsonValueInitAsciiString ("Manual");
  UT_ASSERT_NOT_EQUAL (CurrentValue, NULL);

  UT_ASSERT_NOT_EFI_ERROR (
    GenerateAttributeDetails (
      "Bios",
      "v1_2_0",
      "BootMode",
      CurrentValue,
      &AttributeObj
      )
    );
  JsonValueFree (CurrentValue);

  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "Type")),
      "String"
      ),
    0
    );
  UT_ASSERT_EQUAL (JsonValueGetInteger (GetObjectValue (AttributeObj, "MaxLength")), 12);
  UT_ASSERT_EQUAL (JsonValueGetInteger (GetObjectValue (AttributeObj, "MinLength")), 2);

  JsonValueFree (AttributeObj);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGenerateAttributeDetailsBuildsInteger (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_JSON_VALUE  AttributeObj;
  EDKII_JSON_VALUE  CurrentValue;

  mAttributeType    = RedfishAttributeTypeInteger;
  mDefaultValueType = RedfishValueTypeInteger;
  AttributeObj      = NULL;
  CurrentValue      = JsonValueInitInteger (7);
  UT_ASSERT_NOT_EQUAL (CurrentValue, NULL);

  UT_ASSERT_NOT_EFI_ERROR (
    GenerateAttributeDetails (
      "Bios",
      "v1_2_0",
      "FanRamp",
      CurrentValue,
      &AttributeObj
      )
    );
  JsonValueFree (CurrentValue);

  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "Type")),
      "Integer"
      ),
    0
    );
  UT_ASSERT_EQUAL (JsonValueGetInteger (GetObjectValue (AttributeObj, "DefaultValue")), 4);
  UT_ASSERT_EQUAL (JsonValueGetInteger (GetObjectValue (AttributeObj, "UpperBound")), 10);
  UT_ASSERT_EQUAL (JsonValueGetInteger (GetObjectValue (AttributeObj, "LowerBound")), 1);
  UT_ASSERT_EQUAL (
    JsonValueGetInteger (GetObjectValue (AttributeObj, "ScalarIncrement")),
    1
    );

  JsonValueFree (AttributeObj);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGenerateAttributeDetailsBuildsReadOnlyBoolean (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_JSON_VALUE  AttributeObj;
  EDKII_JSON_VALUE  CurrentValue;

  mAttributeType     = RedfishAttributeTypeBoolean;
  mDefaultValueType  = RedfishValueTypeBoolean;
  mAttributeReadOnly = TRUE;
  AttributeObj       = NULL;
  CurrentValue       = JsonValueInitBoolean (FALSE);
  UT_ASSERT_NOT_EQUAL (CurrentValue, NULL);

  UT_ASSERT_NOT_EFI_ERROR (
    GenerateAttributeDetails (
      "Bios",
      "v1_2_0",
      "SecureBoot",
      CurrentValue,
      &AttributeObj
      )
    );
  JsonValueFree (CurrentValue);

  UT_ASSERT_EQUAL (
    AsciiStrCmp (
      JsonValueGetAsciiString (GetObjectValue (AttributeObj, "Type")),
      "Boolean"
      ),
    0
    );
  UT_ASSERT_TRUE (JsonValueGetBoolean (GetObjectValue (AttributeObj, "ReadOnly")));
  UT_ASSERT_TRUE (JsonValueIsNull (GetObjectValue (AttributeObj, "DefaultValue")));
  UT_ASSERT_EQUAL (mGetDefaultValueCallCount, 0);

  JsonValueFree (AttributeObj);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGenerateAttributeDetailsReportsConfigFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_JSON_VALUE  AttributeObj;
  EDKII_JSON_VALUE  CurrentValue;

  AttributeObj        = NULL;
  CurrentValue        = JsonValueInitAsciiString ("Enabled");
  mGetAttributeStatus = EFI_NOT_FOUND;
  UT_ASSERT_NOT_EQUAL (CurrentValue, NULL);
  UT_ASSERT_STATUS_EQUAL (
    GenerateAttributeDetails (
      "Bios",
      "v1_2_0",
      "FanMode",
      CurrentValue,
      &AttributeObj
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (AttributeObj, NULL);
  JsonValueFree (CurrentValue);

  ResetTestState ();
  AttributeObj      = NULL;
  CurrentValue      = JsonValueInitAsciiString ("Enabled");
  mAttributeType    = RedfishAttributeTypePassword;
  mDefaultValueType = RedfishValueTypeString;
  UT_ASSERT_NOT_EQUAL (CurrentValue, NULL);
  UT_ASSERT_STATUS_EQUAL (
    GenerateAttributeDetails (
      "Bios",
      "v1_2_0",
      "FanMode",
      CurrentValue,
      &AttributeObj
      ),
    EFI_UNSUPPORTED
    );
  JsonValueFree (CurrentValue);
  JsonValueFree (AttributeObj);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGenerateAttributeDetailsUsesNullDefaultOnFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_JSON_VALUE  AttributeObj;

  mGetDefaultValueStatus = EFI_NOT_FOUND;
  AttributeObj           = NULL;

  UT_ASSERT_NOT_EFI_ERROR (
    GenerateAttributeDetails (
      "Bios",
      "v1_2_0",
      "FanMode",
      JsonValueInitAsciiString ("Enabled"),
      &AttributeObj
      )
    );
  UT_ASSERT_TRUE (JsonValueIsNull (GetObjectValue (AttributeObj, "DefaultValue")));
  UT_ASSERT_EQUAL (mGetDefaultValueCallCount, 1);

  JsonValueFree (AttributeObj);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
RunGenerateAttributeAllocFailure (
  IN EDKII_REDFISH_ATTRIBUTE_TYPES  AttributeType,
  IN UINTN                          FailAt
  )
{
  EFI_STATUS        Status;
  EDKII_JSON_VALUE  AttributeObj;
  EDKII_JSON_VALUE  CurrentValue;

  ResetTestState ();
  mAttributeType         = AttributeType;
  mGetDefaultValueStatus = EFI_NOT_FOUND;
  AttributeObj           = NULL;
  CurrentValue           = JsonValueInitAsciiString ("Enabled");
  UT_ASSERT_NOT_EQUAL (CurrentValue, NULL);

  mJsonAllocFailCountdown = FailAt;
  Status                  = GenerateAttributeDetails (
                              "Bios",
                              "v1_2_0",
                              "FanMode",
                              CurrentValue,
                              &AttributeObj
                              );
  mJsonAllocFailCountdown = 0;

  UT_ASSERT_STATUS_EQUAL (Status, EFI_OUT_OF_RESOURCES);

  JsonValueFree (CurrentValue);
  JsonValueFree (AttributeObj);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGenerateAttributeDetailsHandlesJsonAllocFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  STATIC CONST UINTN  CommonFailPoints[]  = { 1, 2, 3, 4, 5, 6, 7, 8 };
  STATIC CONST UINTN  StringFailPoints[]  = { 10, 11 };
  STATIC CONST UINTN  IntegerFailPoints[] = { 10, 11, 12 };
  UINTN               Index;

  for (Index = 0; Index < ARRAY_SIZE (CommonFailPoints); Index++) {
    UT_ASSERT_EQUAL (
      RunGenerateAttributeAllocFailure (
        RedfishAttributeTypeEnumeration,
        CommonFailPoints[Index]
        ),
      UNIT_TEST_PASSED
      );
  }

  for (Index = 0; Index < ARRAY_SIZE (StringFailPoints); Index++) {
    UT_ASSERT_EQUAL (
      RunGenerateAttributeAllocFailure (
        RedfishAttributeTypeString,
        StringFailPoints[Index]
        ),
      UNIT_TEST_PASSED
      );
  }

  for (Index = 0; Index < ARRAY_SIZE (IntegerFailPoints); Index++) {
    UT_ASSERT_EQUAL (
      RunGenerateAttributeAllocFailure (
        RedfishAttributeTypeInteger,
        IntegerFailPoints[Index]
        ),
      UNIT_TEST_PASSED
      );
  }

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGenerateAttributeDetailsRejectsBadDefaultType (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EDKII_JSON_VALUE  AttributeObj;
  EDKII_JSON_VALUE  CurrentValue;

  AttributeObj      = NULL;
  CurrentValue      = JsonValueInitAsciiString ("Enabled");
  mDefaultValueType = (EDKII_REDFISH_VALUE_TYPES)0xFF;
  UT_ASSERT_NOT_EQUAL (CurrentValue, NULL);

  UT_ASSERT_STATUS_EQUAL (
    GenerateAttributeDetails (
      "Bios",
      "v1_2_0",
      "FanMode",
      CurrentValue,
      &AttributeObj
      ),
    EFI_UNSUPPORTED
    );

  JsonValueFree (CurrentValue);
  JsonValueFree (AttributeObj);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBiosAddendumReplacesAttributesWithRegistryArray (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_SCHEMA_INFO  SchemaInfo;
  EDKII_JSON_VALUE              Root;
  EDKII_JSON_VALUE              Attributes;
  EDKII_JSON_VALUE              RegistryAttributes;

  SchemaInfo.Uri     = "/redfish/v1/Systems/System.Embedded.1/Bios";
  SchemaInfo.Schema  = "Bios";
  SchemaInfo.Version = "v1_2_0";
  Root               = JsonValueInitObject ();
  Attributes         = JsonValueInitObject ();
  UT_ASSERT_NOT_EQUAL (Root, NULL);
  UT_ASSERT_NOT_EQUAL (Attributes, NULL);

  JsonObjectSetValue (
    JsonValueGetObject (Attributes),
    "FanMode",
    JsonValueInitAsciiString ("Enabled")
    );
  JsonObjectSetValue (
    JsonValueGetObject (Root),
    REDFISH_BIOS_ATTRIBUTES_NAME,
    Attributes
    );

  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishBiosAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      )
    );

  RegistryAttributes = GetObjectValue (Root, REDFISH_BIOS_ATTRIBUTES_NAME);
  UT_ASSERT_TRUE (JsonValueIsArray (RegistryAttributes));
  UT_ASSERT_EQUAL (JsonArrayCount (JsonValueGetArray (RegistryAttributes)), 1);
  UT_ASSERT_EQUAL (mGetAttributeCallCount, 1);

  JsonValueFree (Root);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBiosAddendumRejectsInvalidRequests (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_SCHEMA_INFO  SchemaInfo;
  EDKII_JSON_VALUE              Root;

  SchemaInfo.Uri     = "/redfish/v1/Systems/System.Embedded.1/Bios";
  SchemaInfo.Schema  = "Bios";
  SchemaInfo.Version = "v1_2_0";
  Root               = JsonValueInitObject ();
  UT_ASSERT_NOT_EQUAL (Root, NULL);

  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBiosAddendumData (
      NULL,
      &SchemaInfo,
      Root
      ),
    EFI_INVALID_PARAMETER
    );

  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBiosAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_NOT_FOUND
    );

  SchemaInfo.Version = "v1_3_0";
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBiosAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_UNSUPPORTED
    );

  JsonValueFree (Root);

  Root = JsonValueInitArray ();
  UT_ASSERT_NOT_EQUAL (Root, NULL);
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBiosAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_INVALID_PARAMETER
    );

  JsonValueFree (Root);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBiosAddendumHandlesGenerationFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_SCHEMA_INFO  SchemaInfo;
  EDKII_JSON_VALUE              Root;
  EDKII_JSON_VALUE              Attributes;

  SchemaInfo.Uri      = "/redfish/v1/Systems/System.Embedded.1/Bios";
  SchemaInfo.Schema   = "Bios";
  SchemaInfo.Version  = "v1_2_0";
  mGetAttributeStatus = EFI_DEVICE_ERROR;
  Root                = JsonValueInitObject ();
  Attributes          = JsonValueInitObject ();
  UT_ASSERT_NOT_EQUAL (Root, NULL);
  UT_ASSERT_NOT_EQUAL (Attributes, NULL);

  JsonObjectSetValue (
    JsonValueGetObject (Root),
    "Id",
    JsonValueInitAsciiString ("BIOS")
    );
  JsonObjectSetValue (
    JsonValueGetObject (Attributes),
    "FanMode",
    JsonValueInitAsciiString ("Enabled")
    );
  JsonObjectSetValue (
    JsonValueGetObject (Root),
    REDFISH_BIOS_ATTRIBUTES_NAME,
    Attributes
    );

  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBiosAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_NOT_FOUND
    );
  UT_ASSERT_EQUAL (mGetAttributeCallCount, 1);

  JsonValueFree (Root);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestBiosAddendumHandlesJsonFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_SCHEMA_INFO  SchemaInfo;
  EDKII_JSON_VALUE              Root;
  EDKII_JSON_VALUE              Attributes;

  SchemaInfo.Uri     = "/redfish/v1/Systems/System.Embedded.1/Bios";
  SchemaInfo.Schema  = "Bios";
  SchemaInfo.Version = "v1_2_0";
  Root               = JsonValueInitObject ();
  Attributes         = JsonValueInitObject ();
  UT_ASSERT_NOT_EQUAL (Root, NULL);
  UT_ASSERT_NOT_EQUAL (Attributes, NULL);

  JsonObjectSetValue (
    JsonValueGetObject (Attributes),
    "FanMode",
    JsonValueInitAsciiString ("Enabled")
    );
  JsonObjectSetValue (
    JsonValueGetObject (Root),
    REDFISH_BIOS_ATTRIBUTES_NAME,
    Attributes
    );

  mJsonAllocFailCountdown = 1;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBiosAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_OUT_OF_RESOURCES
    );
  mJsonAllocFailCountdown = 0;
  JsonValueFree (Root);

  ResetTestState ();
  Root       = JsonValueInitObject ();
  Attributes = JsonValueInitObject ();
  UT_ASSERT_NOT_EQUAL (Root, NULL);
  UT_ASSERT_NOT_EQUAL (Attributes, NULL);

  JsonObjectSetValue (
    JsonValueGetObject (Attributes),
    "FanMode",
    JsonValueInitAsciiString ("Enabled")
    );
  JsonObjectSetValue (
    JsonValueGetObject (Root),
    REDFISH_BIOS_ATTRIBUTES_NAME,
    Attributes
    );

  mJsonObjectClearStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBiosAddendumData (
      &mRedfishResourceAddendum,
      &SchemaInfo,
      Root
      ),
    EFI_DEVICE_ERROR
    );

  JsonValueFree (Root);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestProtocolEntryAndOemBehavior (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_ASSERT_EQUAL (mRedfishResourceAddendum.Revision, ADDENDUM_PROTOCOL_VERSION);
  UT_ASSERT_EQUAL (
    mRedfishResourceAddendum.GetOemData,
    PlatformRedfishBiosOemData
    );
  UT_ASSERT_EQUAL (
    mRedfishResourceAddendum.GetData,
    PlatformRedfishBiosAddendumData
    );
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBiosOemData (
      &mRedfishResourceAddendum,
      NULL,
      NULL
      ),
    EFI_UNSUPPORTED
    );

  UT_ASSERT_NOT_EFI_ERROR (
    PlatformRedfishBiosEntryPoint (
      TEST_IMAGE_HANDLE,
      NULL
      )
    );
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledProtocolInterface, &mRedfishResourceAddendum);

  UT_ASSERT_NOT_EFI_ERROR (PlatformRedfishBiosUnload (TEST_IMAGE_HANDLE));
  UT_ASSERT_EQUAL (mUninstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstalledProtocolInterface, &mRedfishResourceAddendum);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestProtocolEntryAndUnloadFailures (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mInstallProtocolStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    PlatformRedfishBiosEntryPoint (
      TEST_IMAGE_HANDLE,
      NULL
      ),
    EFI_ACCESS_DENIED
    );
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledProtocolInterface, NULL);

  mUninstallProtocolStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_NOT_EFI_ERROR (PlatformRedfishBiosUnload (TEST_IMAGE_HANDLE));
  UT_ASSERT_EQUAL (mUninstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mUninstalledProtocolInterface, NULL);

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
             "Platform Redfish BIOS DXE",
             "PlatformRedfishBiosDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "Match only supported BIOS schemas",
    "SchemaMatching",
    TestSupportedBiosSchemaMatching,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Convert JSON values to Redfish values",
    "JsonToRedfishValue",
    TestJsonValueToRedfishValueConversions,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Convert Redfish values to JSON values",
    "RedfishToJsonValue",
    TestRedfishValueToJsonValueConversions,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Convert Redfish attribute types to JSON strings",
    "AttributeTypeToJson",
    TestAttributeTypeToJsonValue,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Generate BMC attribute registry details for enumerations",
    "GenerateEnumerationAttribute",
    TestGenerateAttributeDetailsBuildsEnumeration,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Generate BMC attribute registry details for strings",
    "GenerateStringAttribute",
    TestGenerateAttributeDetailsBuildsString,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Generate BMC attribute registry details for integers",
    "GenerateIntegerAttribute",
    TestGenerateAttributeDetailsBuildsInteger,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Generate BMC attribute registry details for read-only booleans",
    "GenerateBooleanAttribute",
    TestGenerateAttributeDetailsBuildsReadOnlyBoolean,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Report BMC attribute registry generation failures",
    "GenerateAttributeFailures",
    TestGenerateAttributeDetailsReportsConfigFailures,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Generate null default when HII default value is unavailable",
    "GenerateNullDefault",
    TestGenerateAttributeDetailsUsesNullDefaultOnFailure,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Handle JSON allocation failures while generating registry details",
    "GenerateJsonAllocFailures",
    TestGenerateAttributeDetailsHandlesJsonAllocFailures,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject unsupported HII default value types",
    "GenerateBadDefaultType",
    TestGenerateAttributeDetailsRejectsBadDefaultType,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Replace BIOS Attributes object with BMC registry array",
    "BiosAddendumRegistryArray",
    TestBiosAddendumReplacesAttributesWithRegistryArray,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Keep BIOS Attributes object when registry generation fails",
    "BiosAddendumGenerationFailure",
    TestBiosAddendumHandlesGenerationFailures,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Report JSON failures while building BIOS addendum data",
    "BiosAddendumJsonFailures",
    TestBiosAddendumHandlesJsonFailures,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Reject invalid BIOS addendum requests",
    "BiosAddendumInvalidRequests",
    TestBiosAddendumRejectsInvalidRequests,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "Report protocol install errors and tolerate unload errors",
    "ProtocolEntryAndUnloadFailures",
    TestProtocolEntryAndUnloadFailures,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
    NULL
    );

  AddTestCase (
    Suite,
    "Install addendum protocol and keep OEM data unsupported",
    "ProtocolEntryAndOem",
    TestProtocolEntryAndOemBehavior,
    PlatformRedfishBiosUnitTestSetup,
    PlatformRedfishBiosUnitTestTeardown,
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
