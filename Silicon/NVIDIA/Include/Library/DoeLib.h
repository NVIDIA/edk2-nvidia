/** @file

  DOE library header

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#ifndef _DOE_LIB_H_
#define _DOE_LIB_H_

#include <Library/Cdat_1_04.h>
#include <Library/PcieLib.h>

#include <Protocol/PciIo.h>

// From 6.30.1 Data Objects and Features
typedef struct {
  union {
    struct {
      UINT32    VendorId       : 16;
      UINT32    DataObjectType : 8;
      UINT32    Reserved       : 8;
      UINT32    Length         : 18;
      UINT32    ConnectionId   : 12; // Added in version 2
      UINT32    Reserved1      : 2;
    } Bits;
    UINT32    Uint32[2];
  };
} DOE_REQUEST_HEADER;

#define DOE_DATA_OBJECT_TYPE_TABLE_ACCESS  0x02

#define DOE_TABLE_ACCESS_REQUEST_CODE_READ  0x00

#define DOE_TABLE_TYPE_CDAT  0x00

#define DOE_CDAT_HANDLE_CDAT_HEADER  0x0000
#define DOE_CDAT_HANDLE_LAST_HANDLE  0xFFFF

typedef struct {
  DOE_REQUEST_HEADER    DoeRequestHeader;
  UINT8                 TableAccessRequestCode;
  UINT8                 TableType;
  UINT16                EntryHandle;
} DOE_CDAT_READ_REQUEST;

#define DOE_CDAT_READ_RESPONSE_CODE_SUCCESS  0x00

typedef struct {
  DOE_REQUEST_HEADER    DoeRequestHeader;
  UINT8                 TableAccessResponseCode;
  UINT8                 TableType;
  UINT16                EntryHandle;
  UINT32                Data[0];
} DOE_CDAT_READ_RESPONSE;

#define PCI_SIG_VENDOR_ID                           0x0001
#define PCI_SIG_DATA_OBJECT_PROTOCOL_DOE_DISCOVERY  0x00

// The index to use at the start of the discovery process.
#define DOE_DISCOVERY_INDEX_START  0x00
// The NextIndex returned when there are no more protocols to discover.
#define DOE_DISCOVERY_INDEX_END  0x00

#define DOE_DISCOVERY_VERSION_V2  0x02

typedef struct {
  DOE_REQUEST_HEADER    DoeRequestHeader;
  union {
    struct {
      UINT32    Index               : 8;
      UINT32    DoeDiscoveryVersion : 8;  // Added in version 2, ***set to 0 in version 1***
      UINT32    Reserved            : 16;
    } Bits;
    UINT32    Uint32[1];
  };
} DOE_DISCOVERY_REQUEST;

#define DOE_DISCOVER_VENDOR_ID_INVALID_INDEX  0xFFFF

typedef struct {
  UINT32    VendorId           : 16;
  UINT32    DataObjectProtocol : 8;
  UINT32    NextIndex          : 8;
} DOE_DISCOVERY_RESPONSE_DW3;

typedef struct {
  UINT32    MaxDoLength    : 18;
  UINT32    AdditionalInfo : 14;
} DOE_DISCOVERY_RESPONSE_DW4;

typedef struct {
  DOE_REQUEST_HEADER    DoeRequestHeader;
  union {
    struct {
      DOE_DISCOVERY_RESPONSE_DW3    Dw3;
      DOE_DISCOVERY_RESPONSE_DW4    Dw4; // Added in version 2
    } Dwords;
    UINT32    Uint32[2];
  };
} DOE_DISCOVERY_RESPONSE;

#define DOE_DISCOVERY_RESPONSE_SIZE_V1  OFFSET_OF(DOE_DISCOVERY_RESPONSE, Dwords.Dw4)
#define DOE_DISCOVERY_RESPONSE_SIZE_V2  sizeof (DOE_DISCOVERY_RESPONSE)

/**
  Abort a DOE request.

  @param[in]  PciIo           Pointer to the PCI I/O protocol instance.
  @param[in]  DoeOffset       Offset of the DOE registers.
  @param[in]  Control         Pointer to the control register contents to preserve.

  @retval EFI_SUCCESS            Successfully aborted the DOE request.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL.
  @retval EFI_INVALID_PARAMETER  DoeOffset is 0.
  @retval EFI_INVALID_PARAMETER  Control is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
DoeLibAbortRequest (
  IN EFI_PCI_IO_PROTOCOL                                        *PciIo,
  IN UINTN                                                      DoeOffset,
  IN PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_CONTROL_REGISTER_V1  *Control
  );

/**
  Wait until the DOE is not busy.

  @param[in]  PciIo           Pointer to the PCI I/O protocol instance.
  @param[in]  DoeOffset       Offset of the DOE registers.
  @param[in]  Control         Pointer to the control register contents to preserve.

  @retval EFI_SUCCESS            Successfully waited until the DOE is not busy.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL.
  @retval EFI_INVALID_PARAMETER  DoeOffset is 0.
  @retval EFI_INVALID_PARAMETER  Control is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
DoeLibWaitUntilNotBusy (
  IN EFI_PCI_IO_PROTOCOL                                        *PciIo,
  IN UINTN                                                      DoeOffset,
  IN PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_CONTROL_REGISTER_V1  *Control
  );

/**
  Wait until the data object is ready.

  @param[in]  PciIo           Pointer to the PCI I/O protocol instance.
  @param[in]  DoeOffset       Offset of the DOE registers.
  @param[in]  Control         Pointer to the control register contents to preserve.

  @retval EFI_SUCCESS            Successfully waited until the data object is ready.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL.
  @retval EFI_INVALID_PARAMETER  DoeOffset is 0.
  @retval EFI_INVALID_PARAMETER  Control is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
DoeLibWaitUntilDataObjectReady (
  IN EFI_PCI_IO_PROTOCOL                                        *PciIo,
  IN UINTN                                                      DoeOffset,
  IN PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_CONTROL_REGISTER_V1  *Control
  );

/**
  Read a dword from the DOE mailbox.

  @param[in]  PciIo           Pointer to the PCI I/O protocol instance.
  @param[in]  DoeOffset       Offset of the DOE registers.
  @param[in]  DwordIndex      Index of the dword to read.
  @param[out] Data            Pointer to the data to read.
  @param[in]  Control         Pointer to the control register contents to preserve.

  @retval EFI_SUCCESS            Successfully read the dword.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL.
  @retval EFI_INVALID_PARAMETER  DoeOffset is 0.
  @retval EFI_INVALID_PARAMETER  Data is NULL.
  @retval EFI_INVALID_PARAMETER  Control is NULL.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
DoeLibReadDataDword (
  IN EFI_PCI_IO_PROTOCOL                                        *PciIo,
  IN UINTN                                                      DoeOffset,
  IN UINTN                                                      DwordIndex,
  OUT UINT32                                                    *Data,
  IN PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_CONTROL_REGISTER_V1  *Control
  );

/**
  Send a DOE request.

  @param[in]  PciIo           Pointer to the PCI I/O protocol instance.
  @param[in]  DoeOffset       Offset of the DOE registers.
  @param[in]  Request         Pointer to the request to send.
  @param[out] Response        Pointer to the response to receive.
  @param[in]  ResponseSize    Size of the response to receive.

  @retval EFI_SUCCESS            Successfully sent the DOE request.
  @retval EFI_INVALID_PARAMETER  DoeOffset is 0.
  @retval EFI_INVALID_PARAMETER  Request is NULL.
  @retval EFI_INVALID_PARAMETER  RequestSize is 0.
  @retval EFI_INVALID_PARAMETER  Response is NULL.
  @retval EFI_INVALID_PARAMETER  ResponseSize is 0.
  @retval EFI_INVALID_PARAMETER  ResponseSize is less than the size of the response.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
DoeLibSendRequest (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINTN                DoeOffset,
  IN DOE_REQUEST_HEADER   *Request,
  OUT DOE_REQUEST_HEADER  *Response,
  IN UINTN                ResponseSize
  );

/**
  Read a CDAT structure from the CDAT.

  @param[in]  PciIo            Pointer to the PCI I/O protocol instance.
  @param[in]  DoeOffset        Offset of the DOE registers.
  @param[in, out] EntryHandle  Entry handle to read; updated with the next handle on success.
  @param[in, out] BufferSize   Size of the buffer to read; updated with the size of the CDAT structure on success.
  @param[out] Buffer           Buffer to read the CDAT structure into.

  @retval EFI_SUCCESS            Successfully read the CDAT structure.
  @retval EFI_INVALID_PARAMETER  DoeOffset is 0.
  @retval EFI_INVALID_PARAMETER  EntryHandle is NULL or at the last handle.
  @retval EFI_INVALID_PARAMETER  BufferSize is NULL.
  @retval EFI_INVALID_PARAMETER  Buffer is NULL.
  @retval EFI_BUFFER_TOO_SMALL   Buffer is too small to read the CDAT structure.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
DoeLibReadCdatHandle (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINTN                DoeOffset,
  IN OUT UINT16           *EntryHandle,
  IN OUT UINTN            *BufferSize,
  OUT UINT8               *Buffer
  );

/**
  Read CDAT header and all structures from the CDAT.

  @param[in]  PciIo           Pointer to the PCI I/O protocol instance.
  @param[in]  DoeOffset       Offset of the DOE registers.
  @param[out] Cdat            Pointer to the CDAT that was allocated and populated.

  @retval EFI_SUCCESS            Successfully read CDAT header and all structures.
  @retval EFI_INVALID_PARAMETER  DoeOffset is 0.
  @retval EFI_INVALID_PARAMETER  Cdat is NULL.
  @retval EFI_OUT_OF_RESOURCES   Failed to allocate memory.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
DoeLibReadCdat (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT64               DoeOffset,
  OUT CDAT_HEADER         **Cdat
  );

/**
  Query a DOE to see if it supports the given data object protocol.

  On Version 2 and later, optionally returns the maximum data object length supported
  for the protocol and additional information about the data object protocol.

  @param[in]   PciIo               Pointer to the PCI I/O protocol instance.
  @param[in]   DoeOffset           Offset of the DOE registers.
  @param[in]   VendorId            Vendor ID to query.
  @param[in]   DataObjectProtocol  Data object protocol to query.
  @param[in]   Version             Version of the DOE Extended Capability.
  @param[out]  MaxDoLength         Maximum data object length supported for the protocol.
  @param[out]  AdditionalInfo      Additional information about the data object protocol.

  @retval EFI_SUCCESS            DOE supports the given data object protocol.
  @retval EFI_INVALID_PARAMETER  PciIo is NULL.
  @retval EFI_NOT_FOUND          DOE does not support the given data object protocol.
  @retval Others                 Other error.

**/
EFI_STATUS
EFIAPI
DoeLibQueryProtocol (
  IN EFI_PCI_IO_PROTOCOL  *PciIo,
  IN UINT16               DoeOffset,
  IN UINT16               VendorId,
  IN UINT8                DataObjectProtocol,
  IN UINT8                Version,
  OUT UINT16              *MaxDoLength OPTIONAL,
  OUT UINT16              *AdditionalInfo OPTIONAL
  );

#endif // _DOE_LIB_H_
