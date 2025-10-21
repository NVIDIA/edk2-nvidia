/** @file
  PCI Host Bridge Configuration Protocol.

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.<BR>

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef __PCI_HOST_BRIDGE_CONFIGURATION_H__
#define __PCI_HOST_BRIDGE_CONFIGURATION_H__

#include <Library/BaseLib.h>

typedef struct _NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL;

struct _NVIDIA_PCI_HOST_BRIDGE_CONFIGURATION_PROTOCOL {
  UINT32    SegmentCtlrId;
  UINT32    SocketId;
  UINT32    Segment;
  UINT32    UID;
  UINT64    CxlBrgBase;
  UINT64    CxlBrgSize;
  UINT64    vCxlWindowBase;
  UINT64    vCxlWindowSize;
  UINT64    CxlWindowBase;
  UINT64    CxlWindowSize;
  UINT64    CxlWindowPluggedSize;
};

#endif
