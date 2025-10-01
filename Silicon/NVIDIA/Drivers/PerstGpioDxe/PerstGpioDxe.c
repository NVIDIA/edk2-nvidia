/** @file
  Perst Gpio Dxe

  Manages PCIe PERST (reset) GPIO signals during system initialization.
  This driver performs a two-phase reset sequence to ensure proper PCIe
  device initialization with spec-compliant timing.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026, NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/
#include <Library/NVIDIADebugLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/DeviceTreeHelperLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/TimerLib.h>
#include <Protocol/EmbeddedGpio.h>
#include <Library/BaseLib.h>
#include <Library/FdtLib.h>

#define PERST_GPIO_WORDS_PER_TUPLE  3U
#define PERST_DELAY_IN_MILLISEC(ms)  (ms * 1000)

/**
  Entrypoint of Perst Gpio Dxe.

  @param  ImageHandle
  @param  SystemTable

  @return EFI_SUCCESS
  @return EFI_LOAD_ERROR
  @return EFI_OUT_OF_RESOURCES

**/
EFI_STATUS
EFIAPI
PerstGpioDxeInitialize (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS         Status;
  UINT32             NumPerstGpioNodes;
  UINT32             *PerstGpioHandles = NULL;
  UINT32             NodeIndex;
  VOID               *Dtb;
  INT32              NodeOffset;
  CONST VOID         *Property;
  CONST UINT32       *Data;
  INT32              PropLen;
  UINT32             GpioControllerPhandle;
  UINT32             GpioNum;
  UINT32             GpioTupleCount;
  UINT32             GpioTupleIndex;
  UINT32             GpioTupleOffsetWords;
  UINT32             TotalGpioPins;
  EMBEDDED_GPIO      *Gpio        = NULL;
  EMBEDDED_GPIO_PIN  *GpioPins    = NULL;
  UINT32             GpioPinCount = 0;
  UINT32             Index;

  // First, get the count of matching nodes
  NumPerstGpioNodes = 0;
  Status            = GetMatchingEnabledDeviceTreeNodes ("nvidia,t410-perst", NULL, &NumPerstGpioNodes);
  if (EFI_ERROR (Status) && (Status != EFI_BUFFER_TOO_SMALL)) {
    DEBUG ((DEBUG_WARN, "%a: Failed to find perst gpio nodes. Status = %r. Protocol will still be installed.\n", __func__, Status));
    NumPerstGpioNodes = 0;
  }

  if (NumPerstGpioNodes > 0) {
    // Allocate buffer for node handles
    PerstGpioHandles = AllocateZeroPool (NumPerstGpioNodes * sizeof (UINT32));
    if (PerstGpioHandles == NULL) {
      DEBUG ((DEBUG_ERROR, "%a: Failed to allocate memory for node handles.\n", __func__));
      return EFI_OUT_OF_RESOURCES;
    }

    // Get all matching node handles
    Status = GetMatchingEnabledDeviceTreeNodes ("nvidia,t410-perst", PerstGpioHandles, &NumPerstGpioNodes);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_WARN, "%a: Failed to get perst gpio node handles. Status = %r. Protocol will still be installed.\n", __func__, Status));
      FreePool (PerstGpioHandles);
      PerstGpioHandles  = NULL;
      NumPerstGpioNodes = 0;
    } else {
      Status = gBS->LocateProtocol (&gEmbeddedGpioProtocolGuid, NULL, (VOID **)&Gpio);
      if (EFI_ERROR (Status)) {
        DEBUG ((DEBUG_WARN, "%a: Failed to get embedded gpio protocol. Status = %r. Protocol will still be installed.\n", __func__, Status));
        FreePool (PerstGpioHandles);
        PerstGpioHandles  = NULL;
        NumPerstGpioNodes = 0;
      } else {
        // First pass: count total GPIO pins across all nodes
        TotalGpioPins = 0;
        for (NodeIndex = 0; NodeIndex < NumPerstGpioNodes; NodeIndex++) {
          Status = GetDeviceTreeNode (PerstGpioHandles[NodeIndex], &Dtb, &NodeOffset);
          if (EFI_ERROR (Status)) {
            DEBUG ((DEBUG_WARN, "%a: Failed to get dtb node information for node %u. Status = %r\n", __func__, NodeIndex, Status));
            continue;
          }

          Property = FdtGetProp (Dtb, NodeOffset, "gpios", &PropLen);
          if ((Property != NULL) && (PropLen > 0) && (((PropLen / sizeof (UINT32)) % PERST_GPIO_WORDS_PER_TUPLE) == 0)) {
            TotalGpioPins += (UINT32)((PropLen / sizeof (UINT32)) / PERST_GPIO_WORDS_PER_TUPLE);
          }
        }

        if (TotalGpioPins > 0) {
          // Allocate buffer for all GPIO pins
          GpioPins = AllocateZeroPool (TotalGpioPins * sizeof (EMBEDDED_GPIO_PIN));
          if (GpioPins == NULL) {
            DEBUG ((DEBUG_WARN, "%a: Failed to allocate memory for GPIO pins. Protocol will still be installed.\n", __func__));
            FreePool (PerstGpioHandles);
            PerstGpioHandles  = NULL;
            NumPerstGpioNodes = 0;
          } else {
            /*
             * Assert reset on all PERST GPIOs (set LOW)
             *
             * Two-phase reset approach:
             * 1. Assert reset (LOW) - ensures devices start from known reset state
             * 2. De-assert reset (HIGH) - synchronized release for all devices
             *
             * This approach handles:
             * - Unknown initial GPIO states (floating/undefined at boot)
             * - Synchronized reset release across multiple devices
             * - Devices that may not be in reset state at boot
             */
            GpioPinCount = 0;
            for (NodeIndex = 0; NodeIndex < NumPerstGpioNodes; NodeIndex++) {
              Status = GetDeviceTreeNode (PerstGpioHandles[NodeIndex], &Dtb, &NodeOffset);
              if (EFI_ERROR (Status)) {
                DEBUG ((DEBUG_WARN, "%a: Failed to get dtb node information for node %u. Status = %r\n", __func__, NodeIndex, Status));
                continue;
              }

              Property = FdtGetProp (Dtb, NodeOffset, "gpios", &PropLen);
              if (Property == NULL) {
                DEBUG ((DEBUG_WARN, "%a: 'gpios' property not found in node %u.\n", __func__, NodeIndex));
                continue;
              }

              if ((PropLen <= 0) || (((PropLen / sizeof (UINT32)) % PERST_GPIO_WORDS_PER_TUPLE) != 0)) {
                DEBUG ((DEBUG_WARN, "%a: Invalid gpios property length: %d in node %u\n", __func__, PropLen, NodeIndex));
                continue;
              }

              Data           = (CONST UINT32 *)Property;
              GpioTupleCount = (UINT32)((PropLen / sizeof (UINT32)) / PERST_GPIO_WORDS_PER_TUPLE);

              for (GpioTupleIndex = 0; GpioTupleIndex < GpioTupleCount; GpioTupleIndex++) {
                GpioTupleOffsetWords  = GpioTupleIndex * PERST_GPIO_WORDS_PER_TUPLE;
                GpioControllerPhandle = SwapBytes32 (Data[GpioTupleOffsetWords + 0]);
                GpioNum               = SwapBytes32 (Data[GpioTupleOffsetWords + 1]);

                GpioPins[GpioPinCount] = GPIO (GpioControllerPhandle, GpioNum);

                // Phase 1: Assert reset (set LOW)
                Status = Gpio->Set (Gpio, GpioPins[GpioPinCount], GPIO_MODE_OUTPUT_0);
                if (EFI_ERROR (Status)) {
                  DEBUG ((DEBUG_WARN, "%a: Failed to assert reset on perst gpio (ph=0x%x,num=%u) in node %u. Status = %r. Protocol will still be installed.\n", __func__, GpioControllerPhandle, GpioNum, NodeIndex, Status));
                  // Continue processing other GPIOs instead of failing completely
                } else {
                  GpioPinCount++;
                }
              }
            }

            // Free the node handles array as we no longer need it
            FreePool (PerstGpioHandles);
            PerstGpioHandles = NULL;

            // Perform GPIO reset sequence during driver initialization
            if (GpioPinCount > 0) {
              DEBUG ((DEBUG_INFO, "%a: Performing PERST sequence for %u GPIO(s)\n", __func__, GpioPinCount));

              /*
               * Wait 500ms with reset asserted (GPIOs LOW)
               *
               * PCIe spec 6.0 section 6.6.1 requires minimum 100ms reset assertion.
               * Conservative 500ms ensures devices fully enter reset state.
               */
              gBS->Stall (PERST_DELAY_IN_MILLISEC (500));

              /*
               * De-assert reset on all GPIOs (set HIGH)
               *
               * Setting all GPIOs HIGH in quick succession ensures synchronized
               * reset release across all devices.
               */
              for (Index = 0; Index < GpioPinCount; Index++) {
                if (EFI_ERROR (Gpio->Set (Gpio, GpioPins[Index], GPIO_MODE_OUTPUT_1))) {
                  DEBUG ((DEBUG_ERROR, "%a: Failed to de-assert reset on gpio[%u].\n", __func__, Index));
                }
              }

              /*
               * Post-reset stabilization delay: 200ms
               *
               * PCIe spec 6.0 section 6.6.1: minimum 100ms wait before config space access.
               * For Gen-3+, wait extends until link training completes.
               * Conservative 200ms allows devices to complete initialization and link training.
               */
              gBS->Stall (PERST_DELAY_IN_MILLISEC (200));

              DEBUG ((DEBUG_INFO, "%a: PERST sequence completed\n", __func__));
            }

            // Clean up GPIO pins array after use
            if (GpioPins != NULL) {
              FreePool (GpioPins);
              GpioPins = NULL;
            }
          }
        } else {
          DEBUG ((DEBUG_INFO, "%a: No valid gpios found in any perst gpio nodes. Protocol will still be installed.\n", __func__));
          FreePool (PerstGpioHandles);
          PerstGpioHandles = NULL;
        }
      }
    }
  } else {
    DEBUG ((DEBUG_INFO, "%a: No perst gpio nodes found. Protocol will still be installed.\n", __func__));
  }

  // Install protocol to signal PERST sequence completion
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &ImageHandle,
                  &gNVIDIAPerstGpioProtocolGuid,
                  NULL,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to install Perst GPIO protocol: %r\n", __func__, Status));
    return Status;
  }

  DEBUG ((DEBUG_INFO, "%a: PerstGpio protocol installed\n", __func__));

  return EFI_SUCCESS;
}
