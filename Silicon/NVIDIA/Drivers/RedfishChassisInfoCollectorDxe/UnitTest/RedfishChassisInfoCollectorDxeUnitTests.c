/** @file

  Host-based unit tests for RedfishChassisInfoCollectorDxe.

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
#include <Library/MemoryAllocationLib.h>
#include <Library/PrintLib.h>
#include <HostBasedTestStubLib/UefiBootServicesTableStubLib.h>
#include <HostBasedTestStubLib/UefiRuntimeServicesTableStubLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Protocol/VariablePolicy.h>

#include "../Common/RedfishChassisInfoCollectorCommon.h"

STATIC EFI_STATUS                      mRegisterPolicyStatus;
STATIC UINTN                           mRegisterPolicyCallCount;
STATIC EFI_GUID                        *mRegisteredPolicyNamespace;
STATIC CONST CHAR16                    *mRegisteredPolicyName;
STATIC CHAR16                          mRegisteredPolicyNameValue[32];
STATIC UINT8                           mRegisteredPolicyType;
STATIC EFI_STATUS                      mHttpGetStatus;
STATIC UINTN                           mHttpGetCallCount;
STATIC UINTN                           mHttpFreeResponseCallCount;
STATIC REDFISH_PAYLOAD                 mHttpPayload;
STATIC EDKII_JSON_VALUE                mJsonPayload;
STATIC EDKII_VARIABLE_POLICY_PROTOCOL  mVariablePolicyProtocol;
STATIC EFI_STATUS                      mLoadDtbStatus;

#define CHASSIS_TEST_NODE_COUNT  2

typedef struct {
  BOOLEAN    Present;
  CHAR8      Uri[MAX_URI_LENGTH];
  CHAR8      VariableName[32];
  CHAR8      PropertyName[32];
  UINT32     Attribute;
} CHASSIS_TEST_NODE;

STATIC CHASSIS_TEST_NODE  mChassisTestNodes[CHASSIS_TEST_NODE_COUNT];

#include "../Common/RedfishChassisInfoCollectorCommon.c"

typedef struct JSON_NODE JSON_NODE;

typedef struct {
  CHAR8        *Key;
  JSON_NODE    *Value;
} JSON_OBJECT_ENTRY;

struct JSON_NODE {
  EDKII_JSON_TYPE    Type;
  union {
    CHAR16     *String;
    INT64      Integer;
    BOOLEAN    Boolean;
    struct {
      JSON_OBJECT_ENTRY    *Entries;
      UINTN                Count;
    } Object;
  } Data;
};

STATIC
VOID
ResetTestState (
  VOID
  )
{
  ZeroMem (&mVariablePolicyProtocol, sizeof (mVariablePolicyProtocol));

  mRegisterPolicyStatus      = EFI_SUCCESS;
  mRegisterPolicyCallCount   = 0;
  mRegisteredPolicyNamespace = NULL;
  mRegisteredPolicyName      = NULL;
  ZeroMem (mRegisteredPolicyNameValue, sizeof (mRegisteredPolicyNameValue));
  mRegisteredPolicyType      = 0;
  mHttpGetStatus             = EFI_SUCCESS;
  mHttpGetCallCount          = 0;
  mHttpFreeResponseCallCount = 0;
  mHttpPayload               = (REDFISH_PAYLOAD)(UINTN)0xC0FFEE01;
  mJsonPayload               = NULL;
  mLoadDtbStatus             = EFI_NOT_FOUND;
  ZeroMem (mChassisTestNodes, sizeof (mChassisTestNodes));
}

STATIC
UNIT_TEST_STATUS
EFIAPI
ChassisInfoUnitTestSetup (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  ResetTestState ();
  UefiBootServicesTableInit ();
  UefiRuntimeServicesTableInit (FALSE);
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
ChassisInfoUnitTestTeardown (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UefiRuntimeServicesTableDeinit (FALSE);
  UefiBootServicesTableDeinit ();
}

STATIC
VOID
SetChassisTestNode (
  IN UINTN   Index,
  IN CHAR8   *Uri,
  IN CHAR8   *VariableName,
  IN CHAR8   *PropertyName,
  IN UINT32  Attribute
  )
{
  if (Index >= CHASSIS_TEST_NODE_COUNT) {
    return;
  }

  mChassisTestNodes[Index].Present = TRUE;
  AsciiStrCpyS (
    mChassisTestNodes[Index].Uri,
    sizeof (mChassisTestNodes[Index].Uri),
    Uri
    );
  AsciiStrCpyS (
    mChassisTestNodes[Index].VariableName,
    sizeof (mChassisTestNodes[Index].VariableName),
    VariableName
    );
  AsciiStrCpyS (
    mChassisTestNodes[Index].PropertyName,
    sizeof (mChassisTestNodes[Index].PropertyName),
    PropertyName
    );
  mChassisTestNodes[Index].Attribute = Attribute;
}

STATIC
UINT32
BuildChassisAttribute (
  IN UINT8    JsonType,
  IN UINT32   VariableAttributes,
  IN BOOLEAN  WriteOnce,
  IN BOOLEAN  Lock
  )
{
  CHASSIS_INFO_PROP_ATTR  Attribute;

  Attribute.Data                          = 0;
  Attribute.Bits.EdkiiJsonType            = JsonType;
  Attribute.Bits.EfiVariableAttributes    = VariableAttributes;
  Attribute.Bits.EfiVariableWriteOnceFlag = WriteOnce ? 1 : 0;
  Attribute.Bits.EfiVariableLockFlag      = Lock ? 1 : 0;

  return Attribute.Data;
}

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
    Node->Type = Type;
  }

  return Node;
}

STATIC
EDKII_JSON_VALUE
JsonTestInitObject (
  VOID
  )
{
  return JsonNodeAllocate (EdkiiJsonTypeObject);
}

STATIC
EDKII_JSON_VALUE
JsonTestInitString (
  IN CONST CHAR16  *String
  )
{
  JSON_NODE  *Node;

  Node = JsonNodeAllocate (EdkiiJsonTypeString);
  if (Node == NULL) {
    return NULL;
  }

  Node->Data.String = AllocateCopyPool (StrSize (String), String);
  if (Node->Data.String == NULL) {
    FreePool (Node);
    return NULL;
  }

  return Node;
}

STATIC
EDKII_JSON_VALUE
JsonTestInitInteger (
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

STATIC
EDKII_JSON_VALUE
JsonTestInitBoolean (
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

STATIC
VOID
JsonTestFree (
  IN EDKII_JSON_VALUE  Json
  )
{
  JSON_NODE  *Node;
  UINTN      Index;

  Node = (JSON_NODE *)Json;
  if (Node == NULL) {
    return;
  }

  if (Node->Type == EdkiiJsonTypeObject) {
    for (Index = 0; Index < Node->Data.Object.Count; Index++) {
      FreePool (Node->Data.Object.Entries[Index].Key);
      JsonTestFree (Node->Data.Object.Entries[Index].Value);
    }

    FreePool (Node->Data.Object.Entries);
  } else if (Node->Type == EdkiiJsonTypeString) {
    FreePool (Node->Data.String);
  }

  FreePool (Node);
}

STATIC
EFI_STATUS
JsonTestObjectSetValue (
  IN EDKII_JSON_VALUE  Json,
  IN CONST CHAR8       *Key,
  IN EDKII_JSON_VALUE  Value
  )
{
  JSON_NODE          *Node;
  JSON_OBJECT_ENTRY  *Entries;

  Node = (JSON_NODE *)Json;
  if ((Node == NULL) || (Node->Type != EdkiiJsonTypeObject)) {
    return EFI_INVALID_PARAMETER;
  }

  Entries = AllocateZeroPool (
              sizeof (*Entries) * (Node->Data.Object.Count + 1)
              );
  if (Entries == NULL) {
    return EFI_OUT_OF_RESOURCES;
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
    return EFI_OUT_OF_RESOURCES;
  }

  Entries[Node->Data.Object.Count].Value = (JSON_NODE *)Value;
  Node->Data.Object.Entries              = Entries;
  Node->Data.Object.Count++;

  return EFI_SUCCESS;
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

EDKII_JSON_OBJECT
EFIAPI
JsonValueGetObject (
  IN EDKII_JSON_VALUE  Json
  )
{
  return JsonValueIsObject (Json) ? Json : NULL;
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
  if ((Node == NULL) || (Node->Type != EdkiiJsonTypeObject)) {
    return NULL;
  }

  for (Index = 0; Index < Node->Data.Object.Count; Index++) {
    if (AsciiStrCmp (Node->Data.Object.Entries[Index].Key, Key) == 0) {
      return Node->Data.Object.Entries[Index].Value;
    }
  }

  return NULL;
}

CHAR16 *
EFIAPI
JsonValueGetUnicodeString (
  IN EDKII_JSON_VALUE  Json
  )
{
  JSON_NODE  *Node;

  Node = (JSON_NODE *)Json;
  if ((Node == NULL) || (Node->Type != EdkiiJsonTypeString)) {
    return NULL;
  }

  return AllocateCopyPool (StrSize (Node->Data.String), Node->Data.String);
}

INT64
EFIAPI
JsonValueGetInteger (
  IN EDKII_JSON_VALUE  Json
  )
{
  return (((JSON_NODE *)Json) != NULL) ? ((JSON_NODE *)Json)->Data.Integer : 0;
}

BOOLEAN
EFIAPI
JsonValueGetBoolean (
  IN EDKII_JSON_VALUE  Json
  )
{
  return (((JSON_NODE *)Json) != NULL) ?
         ((JSON_NODE *)Json)->Data.Boolean :
         FALSE;
}

EDKII_JSON_VALUE
RedfishJsonInPayload (
  IN REDFISH_PAYLOAD  Payload
  )
{
  return mJsonPayload;
}

EFI_STATUS
RedfishHttpGetResource (
  IN REDFISH_SERVICE    Service,
  IN EFI_STRING         Uri,
  IN REDFISH_REQUEST    *Request OPTIONAL,
  OUT REDFISH_RESPONSE  *Response,
  IN BOOLEAN            UseCache
  )
{
  mHttpGetCallCount++;
  if (!EFI_ERROR (mHttpGetStatus)) {
    Response->Payload = mHttpPayload;
  }

  return mHttpGetStatus;
}

EFI_STATUS
RedfishHttpFreeResponse (
  IN REDFISH_RESPONSE  *Response
  )
{
  mHttpFreeResponseCallCount++;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
RegisterBasicVariablePolicy (
  IN EDKII_VARIABLE_POLICY_PROTOCOL  *VariablePolicy,
  IN CONST EFI_GUID                  *Namespace,
  IN CONST CHAR16                    *Name OPTIONAL,
  IN UINT32                          MinSize,
  IN UINT32                          MaxSize,
  IN UINT32                          AttributesMustHave,
  IN UINT32                          AttributesCantHave,
  IN UINT8                           LockPolicyType
  )
{
  mRegisterPolicyCallCount++;
  mRegisteredPolicyNamespace = (EFI_GUID *)Namespace;
  mRegisteredPolicyName      = Name;
  if (Name != NULL) {
    StrCpyS (
      mRegisteredPolicyNameValue,
      ARRAY_SIZE (mRegisteredPolicyNameValue),
      Name
      );
  }

  mRegisteredPolicyType = LockPolicyType;
  return mRegisterPolicyStatus;
}

EFI_STATUS
EFIAPI
DtPlatformLoadDtb (
  OUT VOID   **Dtb,
  OUT UINTN  *DtbSize
  )
{
  if (EFI_ERROR (mLoadDtbStatus)) {
    return mLoadDtbStatus;
  }

  *Dtb     = mChassisTestNodes;
  *DtbSize = sizeof (mChassisTestNodes);
  return EFI_SUCCESS;
}

INT32
EFIAPI
FdtPathOffset (
  IN CONST VOID   *Fdt,
  IN CONST CHAR8  *Path
  )
{
  CHAR8  ExpectedPath[sizeof ("/firmware/redfish/chassis-info/prop@xx")];
  UINTN  Index;

  for (Index = 0; Index < CHASSIS_TEST_NODE_COUNT; Index++) {
    AsciiSPrint (
      ExpectedPath,
      sizeof (ExpectedPath),
      "/firmware/redfish/chassis-info/prop@%u",
      Index
      );
    if (AsciiStrCmp (Path, ExpectedPath) == 0) {
      return mChassisTestNodes[Index].Present ? (INT32)Index : -1;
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
  OUT INT32       *Length
  )
{
  CHASSIS_TEST_NODE  *Node;

  if ((NodeOffset < 0) || (NodeOffset >= CHASSIS_TEST_NODE_COUNT)) {
    *Length = 0;
    return NULL;
  }

  Node = &mChassisTestNodes[NodeOffset];
  if (AsciiStrCmp (Name, "uri") == 0) {
    *Length = AsciiStrSize (Node->Uri);
    return Node->Uri;
  }

  if (AsciiStrCmp (Name, "attr") == 0) {
    *Length = sizeof (Node->Attribute);
    return &Node->Attribute;
  }

  if (AsciiStrCmp (Name, "uefi-var") == 0) {
    *Length = AsciiStrSize (Node->VariableName);
    return Node->VariableName;
  }

  if (AsciiStrCmp (Name, "prop-name") == 0) {
    *Length = AsciiStrSize (Node->PropertyName);
    return Node->PropertyName;
  }

  *Length = 0;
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

STATIC
UNIT_TEST_STATUS
EFIAPI
TestProtectChassisVariable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  CHAR16  VariableName[] = L"ChassisSerial";

  MockUefiLocateProtocol (
    &gEdkiiVariablePolicyProtocolGuid,
    &mVariablePolicyProtocol,
    EFI_SUCCESS
    );
  UT_ASSERT_NOT_EFI_ERROR (ProtectChassisVariable (VariableName));
  UT_ASSERT_EQUAL (mRegisterPolicyCallCount, 1);
  UT_ASSERT_EQUAL (mRegisteredPolicyNamespace, &gNVIDIATokenSpaceGuid);
  UT_ASSERT_EQUAL (mRegisteredPolicyName, VariableName);
  UT_ASSERT_EQUAL (mRegisteredPolicyType, VARIABLE_POLICY_TYPE_LOCK_NOW);

  ResetTestState ();
  MockUefiLocateProtocol (
    &gEdkiiVariablePolicyProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );
  UT_ASSERT_STATUS_EQUAL (
    ProtectChassisVariable (VariableName),
    EFI_SECURITY_VIOLATION
    );
  UT_ASSERT_EQUAL (mRegisterPolicyCallCount, 0);

  ResetTestState ();
  MockUefiLocateProtocol (
    &gEdkiiVariablePolicyProtocolGuid,
    &mVariablePolicyProtocol,
    EFI_SUCCESS
    );
  mRegisterPolicyStatus = EFI_ACCESS_DENIED;
  UT_ASSERT_STATUS_EQUAL (
    ProtectChassisVariable (VariableName),
    EFI_SECURITY_VIOLATION
    );
  UT_ASSERT_EQUAL (mRegisterPolicyCallCount, 1);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetRedfishChassisStringProperty (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_COMMON_PRIVATE  Private;
  CHAR16                           Reading[16];
  UINT32                           Size;

  ZeroMem (&Private, sizeof (Private));
  Private.RedfishService = (REDFISH_SERVICE)(UINTN)0xC0FFEE02;
  mJsonPayload           = JsonTestInitObject ();
  UT_ASSERT_NOT_NULL (mJsonPayload);
  JsonTestObjectSetValue (
    mJsonPayload,
    "SerialNumber",
    JsonTestInitString (L"NV-T410")
    );

  Size = sizeof (Reading);
  ZeroMem (Reading, sizeof (Reading));
  UT_ASSERT_NOT_EFI_ERROR (
    GetRedfishChassisInfoProp (
      &Private,
      L"/redfish/v1/Chassis/1",
      "SerialNumber",
      EdkiiJsonTypeString,
      &Size,
      Reading
      )
    );

  UT_ASSERT_EQUAL (StrCmp (Reading, L"NV-T410"), 0);
  UT_ASSERT_EQUAL (Size, StrSize (L"NV-T410"));
  UT_ASSERT_EQUAL (mHttpGetCallCount, 1);
  UT_ASSERT_EQUAL (mHttpFreeResponseCallCount, 1);

  Size = sizeof (CHAR16);
  UT_ASSERT_STATUS_EQUAL (
    GetRedfishChassisInfoProp (
      &Private,
      L"/redfish/v1/Chassis/1",
      "SerialNumber",
      EdkiiJsonTypeString,
      &Size,
      Reading
      ),
    EFI_BUFFER_TOO_SMALL
    );

  JsonTestFree (mJsonPayload);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetRedfishChassisNumericProperties (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_COMMON_PRIVATE  Private;
  UINT64                           IntegerReading;
  BOOLEAN                          BooleanReading;
  UINT32                           Size;

  ZeroMem (&Private, sizeof (Private));
  Private.RedfishService = (REDFISH_SERVICE)(UINTN)0xC0FFEE02;
  mJsonPayload           = JsonTestInitObject ();
  UT_ASSERT_NOT_NULL (mJsonPayload);
  JsonTestObjectSetValue (
    mJsonPayload,
    "PowerWatts",
    JsonTestInitInteger (750)
    );
  JsonTestObjectSetValue (
    mJsonPayload,
    "PowerGood",
    JsonTestInitBoolean (TRUE)
    );

  Size = sizeof (IntegerReading);
  UT_ASSERT_NOT_EFI_ERROR (
    GetRedfishChassisInfoProp (
      &Private,
      L"/redfish/v1/Chassis/1",
      "PowerWatts",
      EdkiiJsonTypeInteger,
      &Size,
      &IntegerReading
      )
    );
  UT_ASSERT_EQUAL (IntegerReading, 750);
  UT_ASSERT_EQUAL (Size, sizeof (UINT64));

  Size = sizeof (BooleanReading);
  UT_ASSERT_NOT_EFI_ERROR (
    GetRedfishChassisInfoProp (
      &Private,
      L"/redfish/v1/Chassis/1",
      "PowerGood",
      EdkiiJsonTypeTrue,
      &Size,
      &BooleanReading
      )
    );
  UT_ASSERT_TRUE (BooleanReading);
  UT_ASSERT_EQUAL (Size, sizeof (BOOLEAN));

  JsonTestFree (mJsonPayload);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestGetRedfishChassisPropertyErrors (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_COMMON_PRIVATE  Private;
  UINT64                           Reading;
  UINT32                           Size;

  ZeroMem (&Private, sizeof (Private));
  Private.RedfishService = (REDFISH_SERVICE)(UINTN)0xC0FFEE02;
  Size                   = sizeof (Reading);

  mHttpGetStatus = EFI_DEVICE_ERROR;
  UT_ASSERT_STATUS_EQUAL (
    GetRedfishChassisInfoProp (
      &Private,
      L"/redfish/v1/Chassis/1",
      "SerialNumber",
      EdkiiJsonTypeString,
      &Size,
      &Reading
      ),
    EFI_DEVICE_ERROR
    );

  ResetTestState ();
  ZeroMem (&Private, sizeof (Private));
  Private.RedfishService = (REDFISH_SERVICE)(UINTN)0xC0FFEE02;
  Size                   = sizeof (Reading);
  mJsonPayload           = JsonTestInitInteger (1);
  UT_ASSERT_STATUS_EQUAL (
    GetRedfishChassisInfoProp (
      &Private,
      L"/redfish/v1/Chassis/1",
      "SerialNumber",
      EdkiiJsonTypeString,
      &Size,
      &Reading
      ),
    EFI_NOT_FOUND
    );
  JsonTestFree (mJsonPayload);

  ResetTestState ();
  ZeroMem (&Private, sizeof (Private));
  Private.RedfishService = (REDFISH_SERVICE)(UINTN)0xC0FFEE02;
  Size                   = sizeof (Reading);
  mJsonPayload           = JsonTestInitObject ();
  UT_ASSERT_STATUS_EQUAL (
    GetRedfishChassisInfoProp (
      &Private,
      L"/redfish/v1/Chassis/1",
      "Missing",
      EdkiiJsonTypeString,
      &Size,
      &Reading
      ),
    EFI_NOT_FOUND
    );

  JsonTestObjectSetValue (mJsonPayload, "SerialNumber", JsonTestInitString (L"X"));
  UT_ASSERT_STATUS_EQUAL (
    GetRedfishChassisInfoProp (
      &Private,
      L"/redfish/v1/Chassis/1",
      "SerialNumber",
      EdkiiJsonTypeArray,
      &Size,
      &Reading
      ),
    EFI_UNSUPPORTED
    );

  JsonTestFree (mJsonPayload);

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandleResourceRejectsInvalidInputs (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_COMMON_PRIVATE  Private;

  ZeroMem (&Private, sizeof (Private));
  UT_ASSERT_STATUS_EQUAL (
    HandleResource (NULL, L"/redfish/v1/Chassis/1"),
    EFI_INVALID_PARAMETER
    );

  mLoadDtbStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    HandleResource (&Private, L"/redfish/v1/Chassis/1"),
    EFI_DEVICE_ERROR
    );

  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandleResourceStoresAndLocksString (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_COMMON_PRIVATE  Private;
  CHAR16                           Reading[16];
  UINTN                            Size;

  ZeroMem (&Private, sizeof (Private));
  Private.RedfishService = (REDFISH_SERVICE)(UINTN)0xC0FFEE02;
  mLoadDtbStatus         = EFI_SUCCESS;
  SetChassisTestNode (
    0,
    "/redfish/v1/Chassis/1",
    "ChassisSerial",
    "SerialNumber",
    BuildChassisAttribute (
      EdkiiJsonTypeString,
      EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_NON_VOLATILE,
      FALSE,
      TRUE
      )
    );

  mJsonPayload = JsonTestInitObject ();
  UT_ASSERT_NOT_NULL (mJsonPayload);
  JsonTestObjectSetValue (
    mJsonPayload,
    "SerialNumber",
    JsonTestInitString (L"NV-T410")
    );
  MockUefiLocateProtocol (
    &gEdkiiVariablePolicyProtocolGuid,
    &mVariablePolicyProtocol,
    EFI_SUCCESS
    );

  UT_ASSERT_NOT_EFI_ERROR (HandleResource (&Private, L"/redfish/v1/Chassis/1"));

  Size = sizeof (Reading);
  ZeroMem (Reading, sizeof (Reading));
  UT_ASSERT_NOT_EFI_ERROR (
    gRT->GetVariable (
           L"ChassisSerial",
           &gNVIDIATokenSpaceGuid,
           NULL,
           &Size,
           Reading
           )
    );
  UT_ASSERT_EQUAL (StrCmp (Reading, L"NV-T410"), 0);
  UT_ASSERT_EQUAL (mRegisterPolicyCallCount, 1);
  UT_ASSERT_EQUAL (StrCmp (mRegisteredPolicyNameValue, L"ChassisSerial"), 0);
  UT_ASSERT_EQUAL (mRegisteredPolicyType, VARIABLE_POLICY_TYPE_LOCK_NOW);

  JsonTestFree (mJsonPayload);
  return UNIT_TEST_PASSED;
}

STATIC
UNIT_TEST_STATUS
EFIAPI
TestHandleResourceHonorsWriteOnceVariable (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_RESOURCE_COMMON_PRIVATE  Private;
  CHAR16                           ExistingValue[] = L"OLD";
  CHAR16                           Reading[16];
  UINTN                            Size;

  ZeroMem (&Private, sizeof (Private));
  Private.RedfishService = (REDFISH_SERVICE)(UINTN)0xC0FFEE02;
  mLoadDtbStatus         = EFI_SUCCESS;
  SetChassisTestNode (
    0,
    "/redfish/v1/Chassis/1",
    "ChassisSerial",
    "SerialNumber",
    BuildChassisAttribute (
      EdkiiJsonTypeString,
      EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_NON_VOLATILE,
      TRUE,
      FALSE
      )
    );
  UT_ASSERT_NOT_EFI_ERROR (
    gRT->SetVariable (
           L"ChassisSerial",
           &gNVIDIATokenSpaceGuid,
           EFI_VARIABLE_BOOTSERVICE_ACCESS | EFI_VARIABLE_NON_VOLATILE,
           StrSize (ExistingValue),
           ExistingValue
           )
    );

  UT_ASSERT_NOT_EFI_ERROR (HandleResource (&Private, L"/redfish/v1/Chassis/1"));
  UT_ASSERT_EQUAL (mHttpGetCallCount, 0);

  Size = sizeof (Reading);
  ZeroMem (Reading, sizeof (Reading));
  UT_ASSERT_NOT_EFI_ERROR (
    gRT->GetVariable (
           L"ChassisSerial",
           &gNVIDIATokenSpaceGuid,
           NULL,
           &Size,
           Reading
           )
    );
  UT_ASSERT_EQUAL (StrCmp (Reading, ExistingValue), 0);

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
             "RedfishChassisInfoCollectorDxe Unit Tests",
             gEfiCallerBaseName,
             "1.0"
             );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = CreateUnitTestSuite (
             &Suite,
             Framework,
             "Redfish Chassis Info Collector Tests",
             "RedfishChassisInfoCollectorDxe",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (
    Suite,
    "locks chassis variables with variable policy",
    "ProtectChassisVariable",
    TestProtectChassisVariable,
    ChassisInfoUnitTestSetup,
    ChassisInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "reads string chassis properties",
    "GetStringProperty",
    TestGetRedfishChassisStringProperty,
    ChassisInfoUnitTestSetup,
    ChassisInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "reads numeric chassis properties",
    "GetNumericProperties",
    TestGetRedfishChassisNumericProperties,
    ChassisInfoUnitTestSetup,
    ChassisInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "handles chassis property errors",
    "GetPropertyErrors",
    TestGetRedfishChassisPropertyErrors,
    ChassisInfoUnitTestSetup,
    ChassisInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "rejects invalid HandleResource inputs",
    "HandleResource.InvalidInputs",
    TestHandleResourceRejectsInvalidInputs,
    ChassisInfoUnitTestSetup,
    ChassisInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "stores and locks chassis resource data",
    "HandleResource.StoreAndLock",
    TestHandleResourceStoresAndLocksString,
    ChassisInfoUnitTestSetup,
    ChassisInfoUnitTestTeardown,
    NULL
    );
  AddTestCase (
    Suite,
    "skips write-once variables that already exist",
    "HandleResource.WriteOnce",
    TestHandleResourceHonorsWriteOnceVariable,
    ChassisInfoUnitTestSetup,
    ChassisInfoUnitTestTeardown,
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
