#
#  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
#
#  SPDX-License-Identifier: BSD-2-Clause-Patent
#


  !include Platform/NVIDIA/StandaloneMmFfa.common.fdf.inc

  #
  # MM Core
  #
  INF StandaloneMmPkg/Core/StandaloneMmCore.inf

  INF ArmPkg/Drivers/StandaloneMmCpu/StandaloneMmCpu.inf

  INF Silicon/NVIDIA/StandaloneMm/Drivers/StandaloneMmGetBuffers/StandaloneMmGetBuffers.inf

  #
  # Secure-interrupt dispatcher (no Depex, runs first)
  #
  INF Silicon/NVIDIA/StandaloneMm/Drivers/StmmSecureInterruptDispatcher/StmmSecureInterruptDispatcherMm.inf

  # PSC Mailbox Driver
  #
  INF Silicon/NVIDIA/StandaloneMm/Drivers/PscMailboxStmm/PscMailboxStmm.inf
  INF Silicon/NVIDIA/Drivers/PscFwMmDxe/PscFwStandaloneMm.inf

  #
  # Sequential Record Flash Driver
  #
  INF Silicon/NVIDIA/Drivers/SequentialRecordStMm/SequentialRecordStorage.inf

  #
  # Sequential Record client driver
  #
  INF Silicon/NVIDIA/Drivers/SequentialRecordStMm/SequentialRecordComm.inf

  #
  # MM NorFlash Blob Driver for FW flash
  #
  INF Silicon/NVIDIA/Drivers/NorFlashDxe/NorFlashStandaloneMmBlob.inf

  # LFA producer for the variable subsystem (combined volatile vars + policy).
  #
  INF Silicon/NVIDIA/StandaloneMm/Drivers/LfaVariableSubsystem/LfaVariableSubsystemMm.inf


################################################################################
#
# Rules are use with the [FV] section's module INF type to define
# how an FFS file is created for a given INF file. The following Rule are the default
# rules for the different module type. User can add the customized rules to define the
# content of the FFS file.
#
################################################################################


############################################################################
# Example of a DXE_DRIVER FFS file with a Checksum encapsulation section   #
############################################################################
#
#[Rule.Common.DXE_DRIVER]
#  FILE DRIVER = $(NAMED_GUID) {
#    DXE_DEPEX    DXE_DEPEX               Optional $(INF_OUTPUT)/$(MODULE_NAME).depex
#    COMPRESS PI_STD {
#      GUIDED {
#        PE32     PE32                    $(INF_OUTPUT)/$(MODULE_NAME).efi
#        UI       STRING="$(MODULE_NAME)" Optional
#        VERSION  STRING="$(INF_VERSION)" Optional BUILD_NUM=$(BUILD_NUMBER)
#      }
#    }
#  }
#
############################################################################

[Rule.Common.MM_CORE_STANDALONE]
  FILE SEC = $(NAMED_GUID) FIXED {
    PE32  PE32 Align = Auto             $(INF_OUTPUT)/$(MODULE_NAME).efi
  }

[Rule.Common.MM_STANDALONE]
  FILE MM_STANDALONE = $(NAMED_GUID) {
    SMM_DEPEX SMM_DEPEX Optional       $(INF_OUTPUT)/$(MODULE_NAME).depex
    PE32      PE32                     $(INF_OUTPUT)/$(MODULE_NAME).efi
    UI        STRING="$(MODULE_NAME)" Optional
    VERSION   STRING="$(INF_VERSION)" Optional BUILD_NUM=$(BUILD_NUMBER)
  }
