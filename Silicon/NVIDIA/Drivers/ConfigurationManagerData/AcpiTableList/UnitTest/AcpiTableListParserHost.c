/** @file
  Host-build wrapper for AcpiTableListParser.c.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Protocol/AmlPatchProtocol.h>

// AML code arrays referenced as externs in AcpiTableListParser.c.
unsigned char  dsdt_t234_aml_code[]             = { 0 };
unsigned char  dsdt_t264_aml_code[]             = { 0 };
unsigned char  dsdt_th500_aml_code[]            = { 0 };
unsigned char  dsdt_t410_aml_code[]             = { 0 };
unsigned char  ssdtsocket1_t410_aml_code[]      = { 0 };
unsigned char  ssdtsocket1_th500_aml_code[]     = { 0 };
unsigned char  ssdtsocket2_th500_aml_code[]     = { 0 };
unsigned char  ssdtsocket3_th500_aml_code[]     = { 0 };
unsigned char  bpmpssdtsocket0_th500_aml_code[] = { 0 };
unsigned char  bpmpssdtsocket1_th500_aml_code[] = { 0 };
unsigned char  bpmpssdtsocket2_th500_aml_code[] = { 0 };
unsigned char  bpmpssdtsocket3_th500_aml_code[] = { 0 };
unsigned char  sdctemplate_aml_code[]           = { 0 };
unsigned char  i2ctemplate_aml_code[]           = { 0 };

// Offset tables referenced as externs in AcpiTableListParser.c.
AML_OFFSET_TABLE_ENTRY  DSDT_TEGRA234_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  DSDT_TEGRA264_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  DSDT_TH500_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  DSDT_T410_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_T410_S1_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_TH500_S1_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_TH500_S2_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_TH500_S3_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_BPMP_S0_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_BPMP_S1_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_BPMP_S2_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_BPMP_S3_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_SDCTEMP_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};
AML_OFFSET_TABLE_ENTRY  SSDT_I2CTEMP_OffsetTable[] = {
  { NULL, 0, 0, 0 }
};

#include "../AcpiTableListParser.c"
