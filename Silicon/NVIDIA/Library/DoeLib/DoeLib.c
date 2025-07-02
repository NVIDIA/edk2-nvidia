/** @file

  Common routines for working with DOE

  SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent

**/

#include <Library/BaseMemoryLib.h>
#include <Library/Cdat_1_04.h>
#include <Library/DebugLib.h>
#include <Library/DoeLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/PcieLib.h>
#include <Library/TimerLib.h>

#define DOE_POLL_INTERVAL_US  1000
#define DOE_TIMEOUT_US        (1000*DOE_POLL_INTERVAL_US)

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
  )
{
  EFI_STATUS  Status;

  if (PciIo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (DoeOffset == 0) {
    DEBUG ((DEBUG_ERROR, "%a: DoeOffset is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Control == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Control is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: Aborting request, Control = 0x%x\n", __FUNCTION__, Control->Uint32));

  Control->Bits.Abort = 1;
  Status              = PciIo->Pci.Write (PciIo, EfiPciIoWidthUint32, DoeOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_V1, Control), 1, (UINT8 *)Control);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Write Control to abort request failed: %r\n", __FUNCTION__, Status));
  }

  Control->Bits.Abort = 0;

  return Status;
}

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
  )
{
  EFI_STATUS                                                Status;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_STATUS_REGISTER_V1  StatusRegister = { 0 };
  UINT64                                                    TotalDelayUs   = 0;

  if (PciIo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (DoeOffset == 0) {
    DEBUG ((DEBUG_ERROR, "%a: DoeOffset is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Control == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Control is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  do {
    DEBUG ((DEBUG_VERBOSE, "%a: Waiting for DOE to be not busy, StatusRegister = 0x%x\n", __FUNCTION__, StatusRegister.Uint32));
    Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, DoeOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_V1, Status), 1, (UINT8 *)&StatusRegister);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Read Status failed: %r - aborting\n", __FUNCTION__, Status));
      DoeLibAbortRequest (PciIo, DoeOffset, Control);
      return Status;
    }

    if (StatusRegister.Bits.Error) {
      DEBUG ((DEBUG_ERROR, "%a: Error detected in Status register - aborting\n", __FUNCTION__));
      DoeLibAbortRequest (PciIo, DoeOffset, Control);
      return EFI_DEVICE_ERROR;
    }

    if (!StatusRegister.Bits.Busy) {
      break;
    }

    if (TotalDelayUs >= DOE_TIMEOUT_US) {
      return EFI_TIMEOUT;
    }

    MicroSecondDelay (DOE_POLL_INTERVAL_US);
    TotalDelayUs += DOE_POLL_INTERVAL_US;
  } while (StatusRegister.Bits.Busy);

  return EFI_SUCCESS;
}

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
  )
{
  EFI_STATUS                                                Status;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_STATUS_REGISTER_V1  StatusRegister = { 0 };
  UINT64                                                    TotalDelayUs   = 0;

  if (PciIo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (DoeOffset == 0) {
    DEBUG ((DEBUG_ERROR, "%a: DoeOffset is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Control == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Control is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  while (!(StatusRegister.Bits.DataObjectReady)) {
    DEBUG ((DEBUG_VERBOSE, "%a: Data object not ready, StatusRegister = 0x%x\n", __FUNCTION__, StatusRegister.Uint32));
    Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, DoeOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_V1, Status), 1, (UINT8 *)&StatusRegister);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: Read Status failed: %r - aborting\n", __FUNCTION__, Status));
      DoeLibAbortRequest (PciIo, DoeOffset, Control);
      return Status;
    }

    if (StatusRegister.Bits.Error) {
      DEBUG ((DEBUG_ERROR, "%a: Error detected in Status register - aborting\n", __FUNCTION__));
      DoeLibAbortRequest (PciIo, DoeOffset, Control);
      return EFI_DEVICE_ERROR;
    }

    if (StatusRegister.Bits.DataObjectReady) {
      break;
    }

    if (TotalDelayUs >= DOE_TIMEOUT_US) {
      return EFI_TIMEOUT;
    }

    MicroSecondDelay (DOE_POLL_INTERVAL_US);
    TotalDelayUs += DOE_POLL_INTERVAL_US;
  }

  return EFI_SUCCESS;
}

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
  )
{
  EFI_STATUS  Status;
  UINT32      DummyValue = MAX_UINT32;

  if (PciIo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (DoeOffset == 0) {
    DEBUG ((DEBUG_ERROR, "%a: DoeOffset is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Control == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Control is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Data == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Data is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  // Wait for the data object to be ready
  DEBUG ((DEBUG_VERBOSE, "%a: Waiting for data object to be ready\n", __FUNCTION__));
  Status = DoeLibWaitUntilDataObjectReady (PciIo, DoeOffset, Control);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: DoeLibWaitUntilDataObjectReady failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Read the dword from the DOE mailbox
  DEBUG ((DEBUG_VERBOSE, "%a: Reading data from DOE mailbox\n", __FUNCTION__));
  Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, DoeOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_V1, ReadDataMailbox), 1, (UINT8 *)Data);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Read DataMailbox failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Acknowledge the data object
  DEBUG ((DEBUG_VERBOSE, "%a: Acknowledging data object, Value was 0x%08x\n", __FUNCTION__, *Data));
  Status = PciIo->Pci.Write (PciIo, EfiPciIoWidthUint32, DoeOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_V1, ReadDataMailbox), 1, (UINT8 *)&DummyValue);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Write DataMailbox to acknowledge data object failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  return Status;
}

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
  @retval EFI_BUFFER_TOO_SMALL   ResponseSize is less than the size of the response.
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
  )
{
  EFI_STATUS                                                 Status;
  UINTN                                                      DWCounter = 0;
  PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_CONTROL_REGISTER_V1  Control;
  UINTN                                                      ResponseBufferLength = ResponseSize/sizeof (UINT32);
  UINT32                                                     Data;

  if (Request == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Request is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Response == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Response is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (ResponseSize < sizeof (DOE_REQUEST_HEADER)) {
    DEBUG ((DEBUG_ERROR, "%a: ResponseSize is less than the minimum size of the response\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: Sending request: VendorId = 0x%04x, DataObjectType = 0x%02x, Length = 0x%05x, ConnectionId = 0x%03x\n", __FUNCTION__, Request->Bits.VendorId, Request->Bits.DataObjectType, Request->Bits.Length, Request->Bits.ConnectionId));

  // Save off the Control register
  Status = PciIo->Pci.Read (PciIo, EfiPciIoWidthUint32, DoeOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_V1, Control), 1, (UINT8 *)&Control);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Read Control failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  Status = DoeLibWaitUntilNotBusy (PciIo, DoeOffset, &Control);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: DoeLibWaitUntilNotBusy failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  // Write the request to the DOE mailbox
  for (DWCounter = 0; DWCounter < Request->Bits.Length; DWCounter++) {
    Status = PciIo->Pci.Write (PciIo, EfiPciIoWidthUint32, DoeOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_V1, WriteDataMailbox), 1, (UINT8 *)&Request->Uint32[DWCounter]);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: PciIo->Pci.Write failed: %r\n", __FUNCTION__, Status));
      return Status;
    }
  }

  // Submit the request
  Control.Bits.Go = 1;
  Status          = PciIo->Pci.Write (PciIo, EfiPciIoWidthUint32, DoeOffset + OFFSET_OF (PCI_EXPRESS_EXTENDED_CAPABILITIES_DOE_V1, Control), 1, (UINT8 *)&Control);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: Write Control failed: %r\n", __FUNCTION__, Status));
    return Status;
  }

  Control.Bits.Go = 0;

  // Read and verify the first dword of the response
  DWCounter = 0;
  Status    = DoeLibReadDataDword (PciIo, DoeOffset, DWCounter, &Response->Uint32[DWCounter], &Control);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: DoeLibReadDataDword failed for dword %u: %r\n", __FUNCTION__, DWCounter, Status));
    return Status;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: ResponseHeader: VendorId = 0x%04x, DataObjectType = 0x%02x\n", __FUNCTION__, Response->Bits.VendorId, Response->Bits.DataObjectType));

  if (Response->Bits.VendorId != Request->Bits.VendorId) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid vendor ID: 0x%x\n", __FUNCTION__, Response->Bits.VendorId));
    DoeLibAbortRequest (PciIo, DoeOffset, &Control);
    return EFI_DEVICE_ERROR;
  }

  if (Response->Bits.DataObjectType != Request->Bits.DataObjectType) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid data object type: 0x%x\n", __FUNCTION__, Response->Bits.DataObjectType));
    DoeLibAbortRequest (PciIo, DoeOffset, &Control);
    return EFI_DEVICE_ERROR;
  }

  // Read and verify the second dword of the response
  DWCounter = 1;
  Status    = DoeLibReadDataDword (PciIo, DoeOffset, DWCounter, &Response->Uint32[DWCounter], &Control);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: DoeLibReadDataDword failed for dword %u: %r\n", __FUNCTION__, DWCounter, Status));
    return Status;
  }

  DEBUG ((DEBUG_VERBOSE, "%a: ResponseHeader: Length = 0x%05x, ConnectionId = 0x%03x\n", __FUNCTION__, Response->Bits.Length, Response->Bits.ConnectionId));

  // Read the remaining data
  for (DWCounter = 2; DWCounter < Response->Bits.Length; DWCounter++) {
    Status = DoeLibReadDataDword (PciIo, DoeOffset, DWCounter, &Data, &Control);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: DoeLibReadDataDword failed for dword %u: %r\n", __FUNCTION__, DWCounter, Status));
      DoeLibAbortRequest (PciIo, DoeOffset, &Control);
      return Status;
    }

    // Don't overflow the response bufer, but do read the data
    if (DWCounter < ResponseBufferLength) {
      Response->Uint32[DWCounter] = Data;
    } else if (DWCounter == ResponseBufferLength) {
      DEBUG ((DEBUG_ERROR, "%a: Response buffer is smaller than the actual response (%d < %d). Ignoring the remaining data.\n", __FUNCTION__, ResponseBufferLength, Response->Bits.Length));
    }

    DEBUG ((DEBUG_INFO, "%a: Response->Uint32[%d] = 0x%08x\n", __FUNCTION__, DWCounter, Data));
  }

  return Status;
}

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
  )
{
  EFI_STATUS              Status;
  DOE_CDAT_READ_REQUEST   Request = { 0 };
  DOE_CDAT_READ_RESPONSE  *Response;
  UINTN                   ResponseSize;
  UINTN                   PayloadSize;

  if (DoeOffset == 0) {
    DEBUG ((DEBUG_ERROR, "%a: DoeOffset is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (BufferSize == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: BufferSize is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Buffer == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Buffer is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (EntryHandle == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: EntryHandle is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (*EntryHandle == DOE_CDAT_HANDLE_LAST_HANDLE) {
    DEBUG ((DEBUG_ERROR, "%a: EntryHandle is at the last handle\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  Request.DoeRequestHeader.Bits.VendorId       = PCIE_CXL_VENDOR_ID;
  Request.DoeRequestHeader.Bits.DataObjectType = DOE_DATA_OBJECT_TYPE_TABLE_ACCESS;
  Request.DoeRequestHeader.Bits.Length         = sizeof (DOE_CDAT_READ_REQUEST) / sizeof (UINT32);
  Request.TableAccessRequestCode               = DOE_TABLE_ACCESS_REQUEST_CODE_READ;
  Request.TableType                            = DOE_TABLE_TYPE_CDAT;
  Request.EntryHandle                          = *EntryHandle;

  if (*EntryHandle == DOE_CDAT_HANDLE_CDAT_HEADER) {
    if (*BufferSize < sizeof (CDAT_HEADER)) {
      DEBUG ((DEBUG_ERROR, "%a: BufferSize is too small for CDAT_HEADER\n", __FUNCTION__));
      *BufferSize = sizeof (CDAT_HEADER);
      return EFI_BUFFER_TOO_SMALL;
    }

    ResponseSize = sizeof (DOE_CDAT_READ_RESPONSE) + sizeof (CDAT_HEADER);
  } else {
    if (*BufferSize < sizeof (CDAT_STRUCTURE_HEADER)) {
      DEBUG ((DEBUG_ERROR, "%a: BufferSize is too small for CDAT_STRUCTURE_HEADER\n", __FUNCTION__));
      *BufferSize = sizeof (CDAT_STRUCTURE_HEADER);
      return EFI_BUFFER_TOO_SMALL;
    }

    ResponseSize = sizeof (DOE_CDAT_READ_RESPONSE) + *BufferSize;
  }

  Response = AllocateZeroPool (ResponseSize);
  if (Response == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate %d bytes for response\n", __FUNCTION__, ResponseSize));
    return EFI_OUT_OF_RESOURCES;
  }

  Status = DoeLibSendRequest (PciIo, DoeOffset, (DOE_REQUEST_HEADER *)&Request, (DOE_REQUEST_HEADER *)Response, ResponseSize);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: DoeLibSendRequest failed: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  if (Response->TableAccessResponseCode != DOE_CDAT_READ_RESPONSE_CODE_SUCCESS) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid response code: 0x%x\n", __FUNCTION__, Response->TableAccessResponseCode));
    Status = EFI_DEVICE_ERROR;
    goto CleanupAndReturn;
  }

  if (Response->TableType != DOE_TABLE_TYPE_CDAT) {
    DEBUG ((DEBUG_ERROR, "%a: Invalid table type: 0x%x\n", __FUNCTION__, Response->TableType));
    Status = EFI_DEVICE_ERROR;
    goto CleanupAndReturn;
  }

  *EntryHandle = Response->EntryHandle;
  PayloadSize  = (Response->DoeRequestHeader.Bits.Length * sizeof (UINT32)) - OFFSET_OF (DOE_CDAT_READ_RESPONSE, Data);
  if (PayloadSize > *BufferSize) {
    DEBUG ((DEBUG_ERROR, "%a: Payload size is greater than buffer size: %d > %d\n", __FUNCTION__, PayloadSize, *BufferSize));
    Status      = EFI_BUFFER_TOO_SMALL;
    *BufferSize = PayloadSize;
    goto CleanupAndReturn;
  }

  CopyMem (Buffer, &Response->Data[0], PayloadSize);
  *BufferSize = PayloadSize;

  Status = EFI_SUCCESS;

CleanupAndReturn:
  FreePool (Response);
  return Status;
}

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
  )
{
  EFI_STATUS             Status;
  UINTN                  BufferSize;
  UINTN                  RemainingBufferSize;
  CDAT_HEADER            *CdatHeader;
  CDAT_STRUCTURE_HEADER  *CdatStructureHeader;
  UINT8                  *Buffer;
  UINT16                 Handle;

  if (DoeOffset == 0) {
    DEBUG ((DEBUG_ERROR, "%a: DoeOffset is 0\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  if (Cdat == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Cdat is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  // Read CDAT header
  BufferSize = sizeof (CDAT_HEADER);
  CdatHeader = AllocateZeroPool (BufferSize);
  if (CdatHeader == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to allocate %d bytes for CdatHeader\n", __FUNCTION__, BufferSize));
    return EFI_OUT_OF_RESOURCES;
  }

  Handle = DOE_CDAT_HANDLE_CDAT_HEADER;
  Status = DoeLibReadCdatHandle (PciIo, DoeOffset, &Handle, &BufferSize, (UINT8 *)CdatHeader);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "%a: DoeLibReadCdatHandle failed: %r\n", __FUNCTION__, Status));
    goto CleanupAndReturn;
  }

  DEBUG_CODE (
  {
    DEBUG ((DEBUG_INFO, "%a: CdatHeader->Length = 0x%08x\n", __FUNCTION__, CdatHeader->Length));
    DEBUG ((DEBUG_INFO, "%a: CdatHeader->Revision = 0x%02x\n", __FUNCTION__, CdatHeader->Revision));
    DEBUG ((DEBUG_INFO, "%a: CdatHeader->Checksum = 0x%02x\n", __FUNCTION__, CdatHeader->Checksum));
    DEBUG ((DEBUG_INFO, "%a: CdatHeader->Sequence = 0x%08x\n", __FUNCTION__, CdatHeader->Sequence));
    for (UINT32 i = 0; i < (sizeof (CDAT_HEADER)/sizeof (UINT32)); i++) {
      DEBUG ((DEBUG_INFO, "%a: CdatHeader->Uint32[%u] = 0x%08x\n", __FUNCTION__, i, ((UINT32 *)CdatHeader)[i]));
    }
  }
    );

  // Allocate buffer for the entire CDAT
  RemainingBufferSize = CdatHeader->Length;
  Buffer              = ReallocatePool (sizeof (CDAT_HEADER), RemainingBufferSize, CdatHeader);
  if (Buffer == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: Failed to reallocate %d bytes for CDAT buffer\n", __FUNCTION__, RemainingBufferSize));
    goto CleanupAndReturn;
  }

  CdatHeader           = (CDAT_HEADER *)Buffer;
  Buffer              += sizeof (CDAT_HEADER);
  RemainingBufferSize -= sizeof (CDAT_HEADER);

  // Read the CDAT structures
  while ((UINTN)Buffer < ((UINTN)(CdatHeader) + CdatHeader->Length)) {
    BufferSize = RemainingBufferSize;
    Status     = DoeLibReadCdatHandle (PciIo, DoeOffset, &Handle, &BufferSize, Buffer);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: DoeLibReadCdatHandle failed: %r\n", __FUNCTION__, Status));
      goto CleanupAndReturn;
    }

    CdatStructureHeader = (CDAT_STRUCTURE_HEADER *)(Buffer);

    if (BufferSize != CdatStructureHeader->Length) {
      DEBUG ((DEBUG_ERROR, "%a: Cdat handle %u was %u bytes, but its header says it is %u bytes. Using the header's value and attempting to continue.\n", __FUNCTION__, Handle, BufferSize, CdatStructureHeader->Length));
    }

    Buffer              += CdatStructureHeader->Length;
    RemainingBufferSize -= CdatStructureHeader->Length;

    if (Handle == DOE_CDAT_HANDLE_LAST_HANDLE) {
      break;
    }
  }

  if (Handle != DOE_CDAT_HANDLE_LAST_HANDLE) {
    DEBUG ((DEBUG_ERROR, "%a: EntryHandle is not at the last handle after reading out the full CDAT size %u bytes\n", __FUNCTION__, CdatHeader->Length));
    Status = EFI_DEVICE_ERROR;
    goto CleanupAndReturn;
  }

  if (RemainingBufferSize > 0) {
    DEBUG ((DEBUG_ERROR, "%a: Expected to read out the full CDAT size %u bytes, but only read out %u bytes\n", __FUNCTION__, CdatHeader->Length, CdatHeader->Length - RemainingBufferSize));
    Status = EFI_DEVICE_ERROR;
    goto CleanupAndReturn;
  }

CleanupAndReturn:
  if (EFI_ERROR (Status)) {
    FreePool (CdatHeader);
  } else {
    *Cdat = CdatHeader;
  }

  return Status;
}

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
  )
{
  EFI_STATUS              Status;
  DOE_DISCOVERY_REQUEST   Request = {
    .DoeRequestHeader      = {
      .Bits                = {
        .VendorId       = PCI_SIG_VENDOR_ID,
        .DataObjectType = PCI_SIG_DATA_OBJECT_PROTOCOL_DOE_DISCOVERY,
        .Length         = sizeof (DOE_DISCOVERY_REQUEST) / sizeof (UINT32),
        .ConnectionId   = 0
      }
    },
    .Bits                  = {
      .Index               = DOE_DISCOVERY_INDEX_START,
      .DoeDiscoveryVersion = (Version >= DOE_DISCOVERY_VERSION_V2) ? DOE_DISCOVERY_VERSION_V2 : 0,
      .Reserved            = 0,
    }
  };
  DOE_DISCOVERY_RESPONSE  Response;

  if (PciIo == NULL) {
    DEBUG ((DEBUG_ERROR, "%a: PciIo is NULL\n", __FUNCTION__));
    return EFI_INVALID_PARAMETER;
  }

  do {
    // The first entry is for DOE discover itself, and is *required* to not include the 4th DWORD
    // Subsequent entries *might* include the 4th DWORD if version is 2 or greater
    Status = DoeLibSendRequest (PciIo, DoeOffset, &Request.DoeRequestHeader, &Response.DoeRequestHeader, ((Version >= DOE_DISCOVERY_VERSION_V2) || (Request.Bits.Index == DOE_DISCOVERY_INDEX_START)) ? DOE_DISCOVERY_RESPONSE_SIZE_V2 : DOE_DISCOVERY_RESPONSE_SIZE_V1);
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "%a: DoeLibSendRequest failed: %r\n", __FUNCTION__, Status));
      return Status;
    }

    DEBUG ((DEBUG_VERBOSE, "%a: Index = 0x%02x, NextIndex = 0x%02x\n", __FUNCTION__, Request.Bits.Index, Response.Dwords.Dw3.NextIndex));
    DEBUG ((DEBUG_VERBOSE, "%a: VendorId = 0x%04x, DataObjectProtocol = 0x%02x\n", __FUNCTION__, Response.Dwords.Dw3.VendorId, Response.Dwords.Dw3.DataObjectProtocol));
    DEBUG ((DEBUG_VERBOSE, "%a: MaxDoLength = 0x%05x, AdditionalInfo = 0x%04x\n", __FUNCTION__, Response.Dwords.Dw4.MaxDoLength, Response.Dwords.Dw4.AdditionalInfo));

    if ((Response.Dwords.Dw3.VendorId == VendorId) && (Response.Dwords.Dw3.DataObjectProtocol == DataObjectProtocol)) {
      if (Version >= DOE_DISCOVERY_VERSION_V2) {
        if (MaxDoLength != NULL) {
          *MaxDoLength = Response.Dwords.Dw4.MaxDoLength;
        }

        if (AdditionalInfo != NULL) {
          *AdditionalInfo = Response.Dwords.Dw4.AdditionalInfo;
        }
      }

      return EFI_SUCCESS;
    }

    if (Response.Dwords.Dw3.VendorId == DOE_DISCOVER_VENDOR_ID_INVALID_INDEX) {
      DEBUG ((DEBUG_ERROR, "%a: Vendor ID indicates that index 0x%02x is invalid or out of range\n", __FUNCTION__, Request.Bits.Index));
      return EFI_DEVICE_ERROR;
    }

    Request.Bits.Index = Response.Dwords.Dw3.NextIndex;
  } while (Request.Bits.Index != DOE_DISCOVERY_INDEX_END);

  return EFI_NOT_FOUND;
}
