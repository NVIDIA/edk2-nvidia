/** @file

  Host-based unit tests for SdhciInfoParser().

  Tests cover the directly reachable branches of the top-level
  SdhciInfoParser function:

    1. NULL ParserHandle triggers ASSERT.
    2. NvGetCmGenerationProtocol failure is propagated.
    3. TH500/T410 chip ID uses an empty compatible list so the DT
       iteration loop is never entered and the parser returns EFI_SUCCESS.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <stdarg.h>
#include <stddef.h>
#include <setjmp.h>
#include <stdint.h>
#include <cmocka.h>

#include <Uefi.h>
#include <Library/DebugLib.h>
#ifndef DEBUG_LINE_NUMBER
#define DEBUG_LINE_NUMBER  __LINE__
#endif
#include <Library/UnitTestLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/TegraPlatformInfoLib.h>
#include <Protocol/AmlGenerationProtocol.h>
#include <Protocol/AmlPatchProtocol.h>

#include "../SdhciInfoParser.h"
#include "../../ConfigurationManagerDataRepoLib.h"

#define UNIT_TEST_NAME     "SdhciInfoParser Unit Tests"
#define UNIT_TEST_VERSION  "1.0"

// ---------------------------------------------------------------------------
// Configurable stubs.
// ---------------------------------------------------------------------------

static EFI_STATUS  mGenProtoStatus = EFI_SUCCESS;
static UINT32      mChipId         = TH500_CHIP_ID;

static NVIDIA_AML_GENERATION_PROTOCOL  mDummyGenProto;
static NVIDIA_AML_PATCH_PROTOCOL       mDummyPatchProto;

unsigned char  sdctemplate_aml_code[] = { 0 };

EFI_STATUS
EFIAPI
NvGetCmGenerationProtocol (
  IN  CONST HW_INFO_PARSER_HANDLE           ParserHandle,
  OUT       NVIDIA_AML_GENERATION_PROTOCOL  **ProtocolPtr
  )
{
  *ProtocolPtr = &mDummyGenProto;
  return mGenProtoStatus;
}

EFI_STATUS
EFIAPI
NvGetCmPatchProtocol (
  IN  CONST HW_INFO_PARSER_HANDLE      ParserHandle,
  OUT       NVIDIA_AML_PATCH_PROTOCOL  **ProtocolPtr
  )
{
  *ProtocolPtr = &mDummyPatchProto;
  return EFI_SUCCESS;
}

UINT32
TegraGetChipID (
  VOID
  )
{
  return mChipId;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNextCompatibleNode (
  IN      CONST CHAR8  **CompatibleInfo,
  IN OUT        INT32  *NodeOffset
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetRegisters (
  IN INT32                              NodeOffset,
  OUT NVIDIA_DEVICE_TREE_REGISTER_DATA  *RegisterArray OPTIONAL,
  IN OUT UINT32                         *NumberOfRegisters
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetInterrupts (
  IN INT32                               NodeOffset,
  OUT NVIDIA_DEVICE_TREE_INTERRUPT_DATA  *InterruptArray OPTIONAL,
  IN OUT UINT32                          *NumberOfInterrupts
  )
{
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
DeviceTreeGetNodeProperty (
  IN  INT32        NodeOffset,
  IN  CONST CHAR8  *Property,
  OUT CONST VOID   **PropertyData OPTIONAL,
  OUT UINT32       *PropertySize OPTIONAL
  )
{
  return EFI_NOT_FOUND;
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

// ---------------------------------------------------------------------------
// Dummy parser handle (HW_INFO_PARSER_HANDLE is VOID *).
// ---------------------------------------------------------------------------
static UINTN  mHandleSentinel = 0x5D4C1BF0;

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

UNIT_TEST_STATUS
EFIAPI
TestSdhci_NullHandle (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  UT_EXPECT_ASSERT_FAILURE (SdhciInfoParser (NULL, 0), NULL);
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestSdhci_GenerationProtocolFails (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGenProtoStatus = EFI_NOT_FOUND;
  UT_ASSERT_STATUS_EQUAL (
    SdhciInfoParser (&mHandleSentinel, 0),
    EFI_NOT_FOUND
    );
  mGenProtoStatus = EFI_SUCCESS;
  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
TestSdhci_Th500NoSdhci (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  mGenProtoStatus = EFI_SUCCESS;
  mChipId         = TH500_CHIP_ID;
  UT_ASSERT_NOT_EFI_ERROR (SdhciInfoParser (&mHandleSentinel, 0));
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
             "SdhciInfoParser",
             "Sdhci.InfoParser",
             NULL,
             NULL
             );
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  AddTestCase (Suite, "NULL handle triggers ASSERT", "NullHandle", TestSdhci_NullHandle, NULL, NULL, NULL);
  AddTestCase (Suite, "GenerationProtocol failure propagated", "GenProtoFail", TestSdhci_GenerationProtocolFails, NULL, NULL, NULL);
  AddTestCase (Suite, "TH500 chip with no SDHCI nodes returns success", "Th500NoSdhci", TestSdhci_Th500NoSdhci, NULL, NULL, NULL);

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
