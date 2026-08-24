/** @file

  This file defines unit tests to verify various return response scenearios
  of OEM IPMI commands for Redfish Interface.

  SPDX-FileCopyrightText: Copyright (c) 2023-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include "RedfishHostInterfaceUnitTest.h"

#define UNIT_TEST_NAME     "Redfish Host Interface Ipmi Commands Test"
#define UNIT_TEST_VERSION  "1.0"

typedef struct {
  SMBIOS_TABLE_TYPE38    Type38;
  UINT8                  EndOfRecord[2];
} TEST_SMBIOS_TYPE38_RECORD;

IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA           *ResponseResultsUsbDesc      = NULL;
IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA         *ResponseResultsSerNum       = NULL;
IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA  *ResponseResultsHostname     = NULL;
IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA  *ResponseResultsChnlNum      = NULL;
IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA   *ResponseResultsIpPort       = NULL;
IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA      *ResponseResultsUuid         = NULL;
IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE   *ResponseResultsMacAddr      = NULL;
IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE   *ResponseResultsIpDiscType   = NULL;
IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE   *ResponseResultsIpAddr       = NULL;
IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE   *ResponseResultsIpMask       = NULL;
IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE   *ResponseResultsIpAddrFormat = NULL;
IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE   *ResponseResultsVlanId       = NULL;

// Initialize it and use it only for unit testing purposes
static UINT8  TestChannel = 3;

extern UINT8            Channel;
extern EFI_MAC_ADDRESS  mBmcMacAddress;
extern BOOLEAN          mBmcMacReady;
extern EFI_HANDLE       mImageHandle;

EFI_STATUS
GetMacAddressInformation (
  OUT EFI_MAC_ADDRESS  *MacAddress
  );

EFI_STATUS
GetType38Handle (
  OUT SMBIOS_HANDLE  *CBHandle
  );

VOID
CheckRedfishIpProtocolData (
  IN REDFISH_OVER_IP_PROTOCOL_DATA  *RedfishProtocolData
  );

VOID
EFIAPI
EfiUsbNicProtocolIsReady (
  IN  EFI_EVENT  Event,
  IN  VOID       *Context
  );

STATIC EFI_SYSTEM_TABLE              mHostInterfaceSystemTable;
STATIC EFI_CONFIGURATION_TABLE       mHostInterfaceConfigurationTable;
STATIC SMBIOS_TABLE_3_0_ENTRY_POINT  mSmbiosTableEntryPoint;
STATIC TEST_SMBIOS_TYPE38_RECORD     mType38Record;
STATIC NVIDIA_USB_NIC_INFO_PROTOCOL  mUsbNicInfoProtocol;
STATIC EFI_MAC_ADDRESS               mUsbNicMacAddress;
STATIC EFI_STATUS                    mUsbNicGetMacStatus;
STATIC EFI_STATUS                    mInstallProtocolStatus;
STATIC UINTN                         mInstallProtocolCallCount;
STATIC EFI_HANDLE                    mInstalledProtocolHandle;
STATIC EFI_GUID                      *mInstalledProtocolGuid;
STATIC EFI_INTERFACE_TYPE            mInstalledInterfaceType;
STATIC VOID                          *mInstalledInterface;
STATIC EFI_EVENT                     mTestEvent;

STATIC
VOID
ResetHostInterfaceLibState (
  VOID
  )
{
  ZeroMem (&mHostInterfaceSystemTable, sizeof (mHostInterfaceSystemTable));
  ZeroMem (&mHostInterfaceConfigurationTable, sizeof (mHostInterfaceConfigurationTable));
  ZeroMem (&mSmbiosTableEntryPoint, sizeof (mSmbiosTableEntryPoint));
  ZeroMem (&mType38Record, sizeof (mType38Record));
  ZeroMem (&mBmcMacAddress, sizeof (mBmcMacAddress));
  ZeroMem (&mUsbNicMacAddress, sizeof (mUsbNicMacAddress));

  Channel                   = 0;
  mBmcMacReady              = FALSE;
  mImageHandle              = NULL;
  mUsbNicGetMacStatus       = EFI_SUCCESS;
  mInstallProtocolStatus    = EFI_SUCCESS;
  mInstallProtocolCallCount = 0;
  mInstalledProtocolHandle  = NULL;
  mInstalledProtocolGuid    = NULL;
  mInstalledInterfaceType   = 0;
  mInstalledInterface       = NULL;
  mTestEvent                = NULL;
}

STATIC
EFI_STATUS
EFIAPI
UnitTestGetMacAddress (
  IN  NVIDIA_USB_NIC_INFO_PROTOCOL  *This,
  OUT EFI_MAC_ADDRESS               *MacAddress
  )
{
  if (EFI_ERROR (mUsbNicGetMacStatus)) {
    return mUsbNicGetMacStatus;
  }

  CopyMem (MacAddress, &mUsbNicMacAddress, sizeof (*MacAddress));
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
  mInstalledProtocolGuid  = Protocol;
  mInstalledInterfaceType = InterfaceType;
  mInstalledInterface     = Interface;

  if (!EFI_ERROR (mInstallProtocolStatus)) {
    mInstalledProtocolHandle = *Handle;
  }

  return mInstallProtocolStatus;
}

STATIC
VOID
HostInterfaceLibTestSetup (
  VOID
  )
{
  ResetHostInterfaceLibState ();
  UefiBootServicesTableInit ();

  mHostInterfaceSystemTable.NumberOfTableEntries = 0;
  mHostInterfaceSystemTable.ConfigurationTable   = NULL;
  gST                                            = &mHostInterfaceSystemTable;

  gBS->InstallProtocolInterface = UnitTestInstallProtocolInterface;
}

STATIC
VOID
HostInterfaceLibTestTeardown (
  VOID
  )
{
  UefiBootServicesTableDeinit ();
  ResetHostInterfaceLibState ();
}

STATIC
UNIT_TEST_STATUS
EFIAPI
HostInterfaceLibTestSetupWrapper (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  HostInterfaceLibTestSetup ();
  return UNIT_TEST_PASSED;
}

STATIC
VOID
EFIAPI
HostInterfaceLibTestTeardownWrapper (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  HostInterfaceLibTestTeardown ();
}

STATIC
VOID
InstallTestSmbiosType38Table (
  IN BOOLEAN        IncludeType38,
  IN SMBIOS_HANDLE  Type38Handle
  )
{
  ZeroMem (&mSmbiosTableEntryPoint, sizeof (mSmbiosTableEntryPoint));
  ZeroMem (&mType38Record, sizeof (mType38Record));

  mType38Record.Type38.Hdr.Type      = IncludeType38 ? 38 : 0;
  mType38Record.Type38.Hdr.Length    = sizeof (SMBIOS_TABLE_TYPE38);
  mType38Record.Type38.Hdr.Handle    = Type38Handle;
  mType38Record.Type38.InterfaceType = IPMIDeviceInfoInterfaceTypeSSIF;

  mSmbiosTableEntryPoint.EntryPointLength = sizeof (mSmbiosTableEntryPoint);
  mSmbiosTableEntryPoint.TableAddress     = (UINT64)(UINTN)&mType38Record;
  mSmbiosTableEntryPoint.TableMaximumSize = sizeof (mType38Record);

  mHostInterfaceConfigurationTable.VendorGuid    = gEfiSmbios3TableGuid;
  mHostInterfaceConfigurationTable.VendorTable   = &mSmbiosTableEntryPoint;
  mHostInterfaceSystemTable.NumberOfTableEntries = 1;
  mHostInterfaceSystemTable.ConfigurationTable   =
    &mHostInterfaceConfigurationTable;
}

IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA  ValidResponseUsbDesc = {
  0x00,           // CompletionCode - Normal
  { 0x20, 0x30 }, // VendorOrProductID
};

IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA  InvalidCompletionUsbDesc = {
  0xC3,  // Invalid completion code
  { 0x20, 0x30 },
};

IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA  DeviceFailureUsbDesc = {
  0xFF, // Invalid CompletionCode
  { 0xFF, 0xFF },
};

IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA  ValidResponseSerialNum = {
  0x00,              // CompletionCode - Normal
  "321AECDFD7685\0", // Serial Number
};

IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA  InvalidCompletionSerialNum = {
  0xC3,  // Invalid completion code
  "321ACSDFD7685\0",
};

IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA  DeviceFailureSerialNum = {
  0xFF,         // Invalid CompletionCode
  "FFFFFFFF\0", // Invalid Serial Number
};

IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA  ValidResponseHostname = {
  0x00,         // CompletionCode - Normal
  "ubuntu01\0", // Hostname
};

IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA  InvalidCompletionHostname = {
  0xC3,   // Invalid completion code
  "ubuntu\0",
};

IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA  DeviceFailureHostname = {
  0xFF,   // Invalid CompletionCode
  "FF\0", // Invalid hostname
};

IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA  ValidResponseChnlNum = {
  0x00, // CompletionCode - Normal
  0x03, // Channel Number
};

IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA  InvalidCompletionChnlNum = {
  0xC3,   // Invalid completion code
  0x03,
};

IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA  DeviceFailureChnlNum = {
  0xFF, // Invalid CompletionCode
  0xFF, // Invalid ChannelNumber
};

IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA  ValidResponseIpPort = {
  0x00,           // CompletionCode - Normal
  { 0x01, 0xBB }, // IP Port
};

IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA  InvalidCompletionIpPort = {
  0xC3,        // Invalid completion code
  { 0x01, 0xBB },
};

IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA  DeviceFailureIpPort = {
  0xFF,           // Invalid CompletionCode
  { 0xFF, 0xFF }, // Invalid IP Port
};

IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA  ValidResponseUuid = {
  0x00,                                               // CompletionCode - Normal
  {                                                     // SERVICE UUID
    0x5c99a21,                                          // Data1
    0xc70f,                                             // Data2
    0x4ad2,                                             // Data3
    { 0x8a, 0x5f, 0x35, 0xdf, 0x33, 0x43, 0xf5, 0x1e }, // Data4[8]
  },
};

IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA  InvalidCompletionUuid = {
  0xC3,                                               // Invalid completion code
  {                                                     // SERVICE UUID
    0x5c99a21,                                          // Data1
    0xc70f,                                             // Data2
    0x4ad2,                                             // Data3
    { 0x8a, 0x5f, 0x35, 0xdf, 0x33, 0x43, 0xf5, 0x1e }, // Data4[8]
  },
};

IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA  DeviceFailureUuid = {
  0xFF, // Invalid CompletionCode
  {                                                     // SERVICE UUID
    0xFFFFFFFF,                                         // Data1
    0xFFFF,                                             // Data2
    0xFFFF,                                             // Data3
    { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, // Data4[8]
  },
};

// Get MAC Address return responses
UINT8  ValidResponseMacAddr[] = {
  0x00,                              // CompletionCode - Normal
  0x00,                              // Parameter Revision
  0xD4, 0xBE, 0xD9, 0x8D, 0x46, 0x9A // ParameterData
};

UINT8  InvalidCompletionMacAddr[] = {
  0xC3,                        // Invalid CompletionCode
  0x00,                        // ParameterRevision
  0xCD, 0xBA, 0x87, 0xE9, 0x8A // ParameterData
};

UINT8  DeviceFailureMacAddr[] = {
  0xFF,                              // Invalid CompletionCode
  0xFF,                              // Invalid ParameterRevision
  0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF // Invalid ParameterData
};

// Get IPDiscoveryType return responses
UINT8  ValidResponseIpDiscType[] = {
  0x00,            // CompletionCode - Normal
  0x00,            // Parameter Revision
  0x01             // ParameterData
};

UINT8  InvalidCompletionIpDiscType[] = {
  0xC3,         // Invalid CompletionCode
  0x00,         // ParameterRevision
  0x01          // ParameterData
};

UINT8  DeviceFailureIpDiscType[] = {
  0xFF,            // Invalid CompletionCode
  0xFF,            // Invalid ParameterRevision
  0xFF             // Invalid ParameterData
};

// Get IpAddress return responses
UINT8  ValidResponseIPAddr[] = {
  0x00,                                                                                          // CompletionCode - Normal
  0x00,                                                                                          // Parameter Revision
  0x0A, 0x98, 0x70, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 // ParameterData
};

UINT8  InvalidCompletionIPAddr[] = {
  0xC3,                                                                                          // Invalid CompletionCode
  0x00,                                                                                          // ParameterRevision
  0x00, 0x08, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 // ParameterData
};

UINT8  DeviceFailureIPAddr[] = {
  0xFF,                                                                                          // Invalid CompletionCode
  0xFF,                                                                                          // Invalid ParameterRevision
  0xFF, 0xFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF, 0XFF // Invalid ParameterData
};

// Get IPMask return responses
UINT8  ValidResponseIPMask[] = {
  0x00,                                                                                          // CompletionCode - Normal
  0x00,                                                                                          // Parameter Revision
  0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 // ParameterData
};

UINT8  InvalidCompletionIPMask[] = {
  0xC3,                                                                                          // Invalid CompletionCode
  0x00,                                                                                          // ParameterRevision
  0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 // ParameterData
};

UINT8  DeviceFailureIPMask[] = {
  0x00,                                                                                          // CompletionCode - Normal
  0x00,                                                                                          // Parameter Revision
  0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 // ParameterData
};

// Get Vlan Id return responses
UINT8  ValidResponseVLanId[] = {
  0x00,            // CompletionCode - Normal
  0x00,            // Parameter Revision
  0x00, 0x00,      // ParameterData
};

UINT8  InvalidCompletionVLanId[] = {
  0xC3,            // CompletionCode - Normal
  0x00,            // Parameter Revision
  0xFF, 0xEF,      // ParameterData
};

UINT8  DeviceFailureVLanId[] = {
  0xFF,            // CompletionCode - Normal
  0xFF,            // Parameter Revision
  0xFF, 0xFF,      // ParameterData
};

// Get IP Address Format return responses
UINT8  ValidResponseIpAddrFormat[] = {
  0x00,            // CompletionCode - Normal
  0x00,            // Parameter Revision
  0x01             // ParameterData
};

UINT8  ValidResponseIpv4AddrFormat[] = {
  0x00,                         // CompletionCode - Normal
  0x00,                         // Parameter Revision
  IPMI_RESPONSE_IPV4_SUPPORTED  // ParameterData
};

UINT8  ValidResponseIpv6AddrFormat[] = {
  0x00,                         // CompletionCode - Normal
  0x00,                         // Parameter Revision
  IPMI_RESPONSE_IPV6_SUPPORTED  // ParameterData
};

UINT8  ValidResponseBothAddrFormat[] = {
  0x00,                                   // CompletionCode - Normal
  0x00,                                   // Parameter Revision
  IPMI_RESPONSE_BOTH_IPV4_IPV6_SUPPORTED  // ParameterData
};

UINT8  InvalidCompletionIpAddrFormat[] = {
  0xC3,            // CompletionCode - Normal
  0x00,            // Parameter Revision
  0xFF             // ParameterData
};

UINT8  DeviceFailureIpAddrFormat[] = {
  0xFF,            // CompletionCode - Normal
  0xFF,            // Parameter Revision
  0xFF             // ParameterData
};

UINT8  IpSize     = sizeof (ValidResponseIPAddr);
UINT8  MacSize    = sizeof (ValidResponseMacAddr);
UINT8  VlanIdSize = sizeof (ValidResponseVLanId);

STATIC
VOID
QueueDeviceDescriptorResponses (
  IN EFI_STATUS  ChannelStatus
  )
{
  MockIpmiSubmitCommand ((UINT8 *)&ValidResponseChnlNum, sizeof (ValidResponseChnlNum), ChannelStatus);
  MockIpmiSubmitCommand ((UINT8 *)&ValidResponseUsbDesc, sizeof (ValidResponseUsbDesc), EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)&ValidResponseUsbDesc, sizeof (ValidResponseUsbDesc), EFI_SUCCESS);
}

STATIC
VOID
QueueProtocolDataResponses (
  IN EFI_STATUS  IpAddressStatus
  )
{
  if (EFI_ERROR (IpAddressStatus)) {
    MockIpmiSubmitCommand ((UINT8 *)DeviceFailureIPAddr, IpSize, IpAddressStatus);
    MockIpmiSubmitCommand (
      (UINT8 *)ValidResponseIpv4AddrFormat,
      sizeof (ValidResponseIpv4AddrFormat),
      EFI_SUCCESS
      );
    MockIpmiSubmitCommand (
      (UINT8 *)ValidResponseIpDiscType,
      sizeof (ValidResponseIpDiscType),
      EFI_SUCCESS
      );
    MockIpmiSubmitCommand ((UINT8 *)&ValidResponseUuid, sizeof (ValidResponseUuid), EFI_SUCCESS);
    return;
  }

  MockIpmiSubmitCommand (
    (UINT8 *)&ValidResponseHostname,
    sizeof (ValidResponseHostname),
    EFI_SUCCESS
    );
  MockIpmiSubmitCommand ((UINT8 *)ValidResponseVLanId, VlanIdSize, EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)&ValidResponseIpPort, sizeof (ValidResponseIpPort), EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)ValidResponseIPMask, IpSize, EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)ValidResponseIPAddr, IpSize, IpAddressStatus);
  MockIpmiSubmitCommand (
    (UINT8 *)ValidResponseIpv4AddrFormat,
    sizeof (ValidResponseIpv4AddrFormat),
    EFI_SUCCESS
    );
  MockIpmiSubmitCommand (
    (UINT8 *)ValidResponseIpDiscType,
    sizeof (ValidResponseIpDiscType),
    EFI_SUCCESS
    );
  MockIpmiSubmitCommand ((UINT8 *)&ValidResponseUuid, sizeof (ValidResponseUuid), EFI_SUCCESS);
}

STATIC
VOID
QueueProtocolDataFallbackResponses (
  VOID
  )
{
  MockIpmiSubmitCommand ((UINT8 *)&ValidResponseHostname, sizeof (ValidResponseHostname), EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)DeviceFailureVLanId, VlanIdSize, EFI_DEVICE_ERROR);
  MockIpmiSubmitCommand ((UINT8 *)&DeviceFailureIpPort, sizeof (DeviceFailureIpPort), EFI_DEVICE_ERROR);
  MockIpmiSubmitCommand ((UINT8 *)DeviceFailureIPMask, IpSize, EFI_DEVICE_ERROR);
  MockIpmiSubmitCommand ((UINT8 *)ValidResponseIPAddr, IpSize, EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)DeviceFailureIpAddrFormat, sizeof (DeviceFailureIpAddrFormat), EFI_DEVICE_ERROR);
  MockIpmiSubmitCommand ((UINT8 *)DeviceFailureIpDiscType, sizeof (DeviceFailureIpDiscType), EFI_DEVICE_ERROR);
  MockIpmiSubmitCommand ((UINT8 *)&DeviceFailureUuid, sizeof (DeviceFailureUuid), EFI_DEVICE_ERROR);
}

STATIC
VOID
QueueProtocolDataAddressFormatResponses (
  IN UINT8  *AddressFormatResponse
  )
{
  MockIpmiSubmitCommand ((UINT8 *)&ValidResponseHostname, sizeof (ValidResponseHostname), EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)ValidResponseVLanId, VlanIdSize, EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)&ValidResponseIpPort, sizeof (ValidResponseIpPort), EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)ValidResponseIPMask, IpSize, EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)ValidResponseIPAddr, IpSize, EFI_SUCCESS);
  MockIpmiSubmitCommand (AddressFormatResponse, sizeof (ValidResponseIpv4AddrFormat), EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)ValidResponseIpDiscType, sizeof (ValidResponseIpDiscType), EFI_SUCCESS);
  MockIpmiSubmitCommand ((UINT8 *)&ValidResponseUuid, sizeof (ValidResponseUuid), EFI_SUCCESS);
}

/**
  A simple unit test to test the GetRfhiUsbDescription function code
  path when an IPMI failure occurs.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
UsbDescVendor_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      UsbVendorId;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsUsbDesc, &DeviceFailureUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA), EFI_DEVICE_ERROR);

  Status = GetRfhiUsbDescription (&UsbVendorId, TYPE_VENDOR_ID);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUsbDescription_Vendor function code
  path when an IPMI command returns bad completion data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
UsbDescVendor_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      UsbVendorId;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsUsbDesc, &InvalidCompletionUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiUsbDescription (&UsbVendorId, TYPE_VENDOR_ID);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUsbDescription_Vendor function code
  path when an IPMI command returns valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
UsbDescVendor_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      UsbVendorId;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsUsbDesc, &ValidResponseUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiUsbDescription (&UsbVendorId, TYPE_VENDOR_ID);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUsbDescription_Product function code
  path when an IPMI failure occurs.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
UsbDescProduct_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      UsbProductId;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsUsbDesc, &DeviceFailureUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA), EFI_DEVICE_ERROR);

  Status = GetRfhiUsbDescription (&UsbProductId, TYPE_PRODUCT_ID);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUsbDescription_Product function code
  path when an IPMI command returns bad completion data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
UsbDescProduct_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      UsbProductId;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsUsbDesc, &InvalidCompletionUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiUsbDescription (&UsbProductId, TYPE_PRODUCT_ID);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUsbDescription_Product function code
  path when an IPMI command returns valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
UsbDescProduct_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      UsbProductId;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsUsbDesc, &ValidResponseUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsUsbDesc, sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiUsbDescription (&UsbProductId, TYPE_PRODUCT_ID);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUsbVirtualSerialNumber function code
  path when an IPMI failure occurs.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
SerialNum_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  CHAR8       SerialNum[SERIAL_NUMBER_MAX_LENGTH];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsSerNum, &DeviceFailureSerialNum, sizeof (IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsSerNum, sizeof (IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA), EFI_DEVICE_ERROR);

  Status = GetRfhiUsbVirtualSerialNumber (&SerialNum[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUsbVirtualSerialNumber function code
  path when an IPMI command returns bad completion data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
SerialNum_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  CHAR8       SerialNum[SERIAL_NUMBER_MAX_LENGTH];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsSerNum, &InvalidCompletionSerialNum, sizeof (IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsSerNum, sizeof (IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiUsbVirtualSerialNumber (&SerialNum[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUsbVirtualSerialNumber function
  code path when an IPMI command returns valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
SerialNum_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  CHAR8       SerialNum[SERIAL_NUMBER_MAX_LENGTH];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsSerNum, &ValidResponseSerialNum, sizeof (IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsSerNum, sizeof (IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiUsbVirtualSerialNumber (&SerialNum[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiHostname function code
  path when an IPMI failure occurs.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
Hostname_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  CHAR8       Hostname[HOSTNAME_MAX_LENGTH];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsHostname, &DeviceFailureHostname, sizeof (IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsHostname, sizeof (IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA), EFI_DEVICE_ERROR);

  Status = GetRfhiHostname (&Hostname[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiHostname function code
  path when an IPMI command returns bad completion data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
Hostname_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  CHAR8       Hostname[HOSTNAME_MAX_LENGTH];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsHostname, &InvalidCompletionHostname, sizeof (IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsHostname, sizeof (IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiHostname (&Hostname[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiHostname function code
  path when an IPMI command returns valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
Hostname_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  CHAR8       Hostname[HOSTNAME_MAX_LENGTH];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsHostname, &ValidResponseHostname, sizeof (IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsHostname, sizeof (IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiHostname (&Hostname[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpmiChannelNumber function code
  path when an IPMI failure occurs.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
ChnlNum_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       ChnlNum;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsChnlNum, &DeviceFailureChnlNum, sizeof (IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsChnlNum, sizeof (IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA), EFI_DEVICE_ERROR);

  Status = GetRfhiIpmiChannelNumber (&ChnlNum);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpmiChannelNumber function code
  path when an IPMI command returns bad completion data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
ChnlNum_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       ChnlNum;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsChnlNum, &InvalidCompletionChnlNum, sizeof (IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsChnlNum, sizeof (IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiIpmiChannelNumber (&ChnlNum);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpmiChannelNumber function code
  path when an IPMI command returns valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
ChnlNum_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       ChnlNum;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsChnlNum, &ValidResponseChnlNum, sizeof (IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsChnlNum, sizeof (IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiIpmiChannelNumber (&ChnlNum);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiMacAddress function code
  path when an IPMI failure occurs.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
MacAddr_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       MacAddr[6];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsMacAddr, &DeviceFailureMacAddr, MacSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsMacAddr, MacSize, EFI_DEVICE_ERROR);

  Status = GetRfhiMacAddress (TestChannel, &MacAddr[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiMacAddress function code
  path when an IPMI command returns bad completion data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
MacAddr_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       MacAddr[6];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsMacAddr, &InvalidCompletionMacAddr, MacSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsMacAddr, MacSize, EFI_SUCCESS);

  Status = GetRfhiMacAddress (TestChannel, &MacAddr[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiMacAddress function code
  path when an IPMI command returns valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
MacAddr_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       MacAddr[6];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsMacAddr, &ValidResponseMacAddr, MacSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsMacAddr, MacSize, EFI_SUCCESS);

  Status = GetRfhiMacAddress (TestChannel, &MacAddr[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpDiscoveryType function code
  with IPMI failure.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IpDiscoveryType_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpDiscType;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpDiscType, &DeviceFailureIpDiscType, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpDiscType, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE), EFI_DEVICE_ERROR);

  Status = GetRfhiIpDiscoveryType (TestChannel, &IpDiscType);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpDiscoveryType function code
  with bad completion code.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.

**/
UNIT_TEST_STATUS
EFIAPI
IpDiscoveryType_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpDiscType;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpDiscType, &InvalidCompletionIpDiscType, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpDiscType, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE), EFI_SUCCESS);

  Status = GetRfhiIpDiscoveryType (TestChannel, &IpDiscType);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpDiscoveryType function code
  with valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IpDiscoveryType_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpDiscType;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpDiscType, &ValidResponseIpDiscType, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpDiscType, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE), EFI_SUCCESS);

  Status = GetRfhiIpDiscoveryType (TestChannel, &IpDiscType);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpAddress function code
  with IPMI failure.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IPAddress_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpAddr[16];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpAddr, &DeviceFailureIPAddr, IpSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpAddr, IpSize, EFI_DEVICE_ERROR);

  Status = GetRfhiIpAddress (TestChannel, &IpAddr[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpAddress function code
  with bad completion code.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.

**/
UNIT_TEST_STATUS
EFIAPI
IPAddress_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpAddr[16];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpAddr, &InvalidCompletionIPAddr, IpSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpAddr, IpSize, EFI_SUCCESS);

  Status = GetRfhiIpAddress (TestChannel, &IpAddr[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpAddress function code
  with valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IpAddress_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpAddr[16];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpAddr, &ValidResponseIPAddr, IpSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpAddr, IpSize, EFI_SUCCESS);

  Status = GetRfhiIpAddress (TestChannel, &IpAddr[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpMask function code
  with IPMI failure.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IPMask_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpMask[16];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpMask, &DeviceFailureIPMask, IpSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpMask, IpSize, EFI_DEVICE_ERROR);

  Status = GetRfhiIpMask (TestChannel, &IpMask[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpMask function code
  with bad completion code.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.

**/
UNIT_TEST_STATUS
EFIAPI
IPMask_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpMask[16];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpMask, &InvalidCompletionIPMask, IpSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpMask, IpSize, EFI_SUCCESS);

  Status = GetRfhiIpMask (TestChannel, &IpMask[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpMask function code
  with valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IPMask_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpMask[16];

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpMask, &ValidResponseIPMask, IpSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpMask, IpSize, EFI_SUCCESS);

  Status = GetRfhiIpMask (TestChannel, &IpMask[0]);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiVlanId function code
  with IPMI failure.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
VLanId_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      VlanId;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsVlanId, &DeviceFailureVLanId, VlanIdSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsVlanId, VlanIdSize, EFI_DEVICE_ERROR);

  Status = GetRfhiVlanId (TestChannel, &VlanId);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiVlanId function code
  with bad completion code.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.

**/
UNIT_TEST_STATUS
EFIAPI
VLanId_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      VLanId;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsVlanId, &InvalidCompletionVLanId, VlanIdSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsVlanId, VlanIdSize, EFI_SUCCESS);

  Status = GetRfhiVlanId (TestChannel, &VLanId);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiVlanId function code
  with valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
VLanId_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      VLanId;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsVlanId, &ValidResponseVLanId, VlanIdSize);
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsVlanId, VlanIdSize, EFI_SUCCESS);

  Status = GetRfhiVlanId (TestChannel, &VLanId);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpAddFormat function code
  with IPMI failure.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IpAddrFormat_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpAddrFormat;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpAddrFormat, &DeviceFailureIpAddrFormat, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpAddrFormat, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE), EFI_DEVICE_ERROR);

  Status = GetRfhiIpAddFormat (TestChannel, &IpAddrFormat);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpAddFormat function code
  with bad completion code.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.

**/
UNIT_TEST_STATUS
EFIAPI
IpAddrFormat_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpAddrFormat;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpAddrFormat, &InvalidCompletionIpAddrFormat, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpAddrFormat, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE), EFI_SUCCESS);

  Status = GetRfhiIpAddFormat (TestChannel, &IpAddrFormat);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpAddFormat function code
  with valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IpAddrFormat_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT8       IpAddrFormat;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpAddrFormat, &ValidResponseVLanId, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpAddrFormat, sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE), EFI_SUCCESS);

  Status = GetRfhiIpAddFormat (TestChannel, &IpAddrFormat);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpPort function code
  with IPMI failure.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IpPort_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      IpPort;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpPort, &DeviceFailureIpPort, sizeof (IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpPort, sizeof (IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA), EFI_DEVICE_ERROR);

  Status = GetRfhiIpPort (&IpPort);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpPort function code
  with bad completion code.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.

**/
UNIT_TEST_STATUS
EFIAPI
IpPort_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      IpPort;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpPort, &InvalidCompletionIpPort, sizeof (IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpPort, sizeof (IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiIpPort (&IpPort);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiIpPort function code
  with valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
IpPort_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  UINT16      IpPort;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsIpPort, &ValidResponseIpPort, sizeof (IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsIpPort, sizeof (IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiIpPort (&IpPort);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUuid function code
  path when an IPMI failure occurs.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
Uuid_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  EFI_GUID    Uuid;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsUuid, &DeviceFailureUuid, sizeof (IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsUuid, sizeof (IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA), EFI_DEVICE_ERROR);

  Status = GetRfhiUuid (&Uuid);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUuid function code
  path when an IPMI command returns bad completion data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.

**/
UNIT_TEST_STATUS
EFIAPI
Uuid_BadCompletion (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  EFI_GUID    Uuid;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsUuid, &InvalidCompletionUuid, sizeof (IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsUuid, sizeof (IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiUuid (&Uuid);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_PROTOCOL_ERROR);

  return UNIT_TEST_PASSED;
}

/**
  A simple unit test to test the GetRfhiUuid function code
  path when an IPMI command returns valid data.

  @param[in]  Context    [Optional] An optional parameter that enables:
                         1) test-case reuse with varied parameters and
                         2) test-case re-entry for Target tests that need a
                         reboot.  This parameter is a VOID* and it is the
                         responsibility of the test author to ensure that the
                         contents are well understood by all test cases that may
                         consume it.

  @retval  UNIT_TEST_PASSED             The Unit test has completed and the test
                                        case was successful.
  @retval  UNIT_TEST_ERROR_TEST_FAILED  A test case assertion has failed.
**/
UNIT_TEST_STATUS
EFIAPI
Uuid_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  EFI_GUID    Uuid;

  Status = EFI_SUCCESS;

  CopyMem (ResponseResultsUuid, &ValidResponseUuid, sizeof (IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA));
  MockIpmiSubmitCommand ((UINT8 *)ResponseResultsUuid, sizeof (IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA), EFI_SUCCESS);

  Status = GetRfhiUuid (&Uuid);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
DeviceDescriptor_ChannelFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS              Status;
  UINT8                   DeviceType;
  REDFISH_INTERFACE_DATA  *DeviceDescriptor;

  DeviceType       = 0;
  DeviceDescriptor = NULL;

  QueueDeviceDescriptorResponses (EFI_DEVICE_ERROR);

  Status = RedfishPlatformHostInterfaceDeviceDescriptor (
             &DeviceType,
             &DeviceDescriptor
             );

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (DeviceDescriptor, NULL);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
DeviceDescriptor_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                          Status;
  UINT8                               DeviceType;
  REDFISH_INTERFACE_DATA              *DeviceDescriptor;
  USB_INTERFACE_DEVICE_DESCRIPTOR_V2  *UsbDescriptor;

  DeviceType       = 0;
  DeviceDescriptor = NULL;

  mBmcMacAddress.Addr[0] = 0x10;
  mBmcMacAddress.Addr[1] = 0x11;
  mBmcMacAddress.Addr[2] = 0x12;
  mBmcMacAddress.Addr[3] = 0x13;
  mBmcMacAddress.Addr[4] = 0x14;
  mBmcMacAddress.Addr[5] = 0x15;

  QueueDeviceDescriptorResponses (EFI_SUCCESS);

  Status = RedfishPlatformHostInterfaceDeviceDescriptor (
             &DeviceType,
             &DeviceDescriptor
             );

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (DeviceDescriptor);
  UT_ASSERT_EQUAL (DeviceType, REDFISH_HOST_INTERFACE_DEVICE_TYPE_USB_V2);
  UT_ASSERT_EQUAL (DeviceDescriptor->DeviceType, REDFISH_HOST_INTERFACE_DEVICE_TYPE_USB_V2);

  UsbDescriptor = &DeviceDescriptor->DeviceDescriptor.UsbDeviceV2;
  UT_ASSERT_EQUAL (UsbDescriptor->Length, sizeof (USB_INTERFACE_DEVICE_DESCRIPTOR_V2) + 1);
  UT_ASSERT_EQUAL (UsbDescriptor->IdVendor, 0x2030);
  UT_ASSERT_EQUAL (UsbDescriptor->IdProduct, 0x2030);
  UT_ASSERT_MEM_EQUAL (
    UsbDescriptor->MacAddress,
    mBmcMacAddress.Addr,
    sizeof (UsbDescriptor->MacAddress)
    );
  UT_ASSERT_EQUAL (UsbDescriptor->Characteristics, 1);
  UT_ASSERT_EQUAL (UsbDescriptor->CredentialBootstrappingHandle, 0);

  FreePool (DeviceDescriptor);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
DeviceDescriptor_ZeroMacAndType38Handle (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                          Status;
  UINT8                               DeviceType;
  REDFISH_INTERFACE_DATA              *DeviceDescriptor;
  USB_INTERFACE_DEVICE_DESCRIPTOR_V2  *UsbDescriptor;

  DeviceType       = 0;
  DeviceDescriptor = NULL;

  InstallTestSmbiosType38Table (TRUE, 0x1234);
  QueueDeviceDescriptorResponses (EFI_SUCCESS);

  Status = RedfishPlatformHostInterfaceDeviceDescriptor (
             &DeviceType,
             &DeviceDescriptor
             );

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (DeviceDescriptor);

  UsbDescriptor = &DeviceDescriptor->DeviceDescriptor.UsbDeviceV2;
  UT_ASSERT_MEM_EQUAL (
    UsbDescriptor->MacAddress,
    mBmcMacAddress.Addr,
    sizeof (UsbDescriptor->MacAddress)
    );
  UT_ASSERT_EQUAL (UsbDescriptor->CredentialBootstrappingHandle, 0x1234);

  FreePool (DeviceDescriptor);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
Type38Handle_NotFound (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS     Status;
  SMBIOS_HANDLE  Handle;

  Handle = 0xFFFF;
  InstallTestSmbiosType38Table (FALSE, 0x1234);

  Status = GetType38Handle (&Handle);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (Handle, 0xFFFF);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
ProtocolData_NonZeroIndex (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                         Status;
  MC_HOST_INTERFACE_PROTOCOL_RECORD  *ProtocolRecord;

  ProtocolRecord = NULL;

  Status = RedfishPlatformHostInterfaceProtocolData (&ProtocolRecord, 1);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);
  UT_ASSERT_EQUAL (ProtocolRecord, NULL);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
ProtocolData_ValidIpv4Data (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                         Status;
  MC_HOST_INTERFACE_PROTOCOL_RECORD  *ProtocolRecord;
  REDFISH_OVER_IP_PROTOCOL_DATA      *ProtocolData;
  UINT8                              ExpectedHostIpAddress[16];

  ProtocolRecord = NULL;
  Channel        = TestChannel;

  QueueProtocolDataResponses (EFI_SUCCESS);

  Status = RedfishPlatformHostInterfaceProtocolData (&ProtocolRecord, 0);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (ProtocolRecord);
  UT_ASSERT_EQUAL (ProtocolRecord->ProtocolType, MCHostInterfaceProtocolTypeRedfishOverIP);

  ProtocolData = (REDFISH_OVER_IP_PROTOCOL_DATA *)ProtocolRecord->ProtocolTypeData;
  UT_ASSERT_EQUAL (
    ProtocolData->HostIpAssignmentType,
    ValidResponseIpDiscType[2]
    );
  UT_ASSERT_EQUAL (
    ProtocolData->HostIpAddressFormat,
    REDFISH_HOST_INTERFACE_HOST_IP_ADDRESS_FORMAT_IP4
    );
  UT_ASSERT_EQUAL (
    ProtocolData->RedfishServiceIpAddressFormat,
    REDFISH_HOST_INTERFACE_HOST_IP_ADDRESS_FORMAT_IP4
    );
  UT_ASSERT_EQUAL (ProtocolData->RedfishServiceIpPort, 443);
  UT_ASSERT_EQUAL (ProtocolData->RedfishServiceVlanId, 0);
  UT_ASSERT_EQUAL (
    ProtocolData->RedfishServiceHostnameLength,
    AsciiStrLen (ValidResponseHostname.Hostname) + 1
    );
  UT_ASSERT_MEM_EQUAL (
    ProtocolData->RedfishServiceHostname,
    ValidResponseHostname.Hostname,
    ProtocolData->RedfishServiceHostnameLength
    );
  UT_ASSERT_MEM_EQUAL (
    ProtocolData->RedfishServiceIpAddress,
    &ValidResponseIPAddr[2],
    sizeof (ProtocolData->RedfishServiceIpAddress)
    );
  UT_ASSERT_MEM_EQUAL (
    ProtocolData->RedfishServiceIpMask,
    &ValidResponseIPMask[2],
    sizeof (ProtocolData->RedfishServiceIpMask)
    );

  CopyMem (ExpectedHostIpAddress, &ValidResponseIPAddr[2], sizeof (ExpectedHostIpAddress));
  ExpectedHostIpAddress[3]++;
  UT_ASSERT_MEM_EQUAL (
    ProtocolData->HostIpAddress,
    ExpectedHostIpAddress,
    sizeof (ExpectedHostIpAddress)
    );

  FreePool (ProtocolRecord);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
ProtocolData_IpAddressFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                         Status;
  MC_HOST_INTERFACE_PROTOCOL_RECORD  *ProtocolRecord;

  ProtocolRecord = NULL;
  Channel        = TestChannel;

  QueueProtocolDataResponses (EFI_DEVICE_ERROR);

  Status = RedfishPlatformHostInterfaceProtocolData (&ProtocolRecord, 0);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (ProtocolRecord, NULL);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
ProtocolData_UsesFallbackDefaults (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                         Status;
  MC_HOST_INTERFACE_PROTOCOL_RECORD  *ProtocolRecord;
  REDFISH_OVER_IP_PROTOCOL_DATA      *ProtocolData;
  EFI_GUID                           ZeroGuid;

  ProtocolRecord = NULL;
  Channel        = TestChannel;
  ZeroMem (&ZeroGuid, sizeof (ZeroGuid));

  QueueProtocolDataFallbackResponses ();

  Status = RedfishPlatformHostInterfaceProtocolData (&ProtocolRecord, 0);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (ProtocolRecord);

  ProtocolData = (REDFISH_OVER_IP_PROTOCOL_DATA *)ProtocolRecord->ProtocolTypeData;
  UT_ASSERT_MEM_EQUAL (&ProtocolData->ServiceUuid, &ZeroGuid, sizeof (ZeroGuid));
  UT_ASSERT_EQUAL (ProtocolData->HostIpAssignmentType, 0);
  UT_ASSERT_EQUAL (
    ProtocolData->HostIpAddressFormat,
    REDFISH_HOST_INTERFACE_HOST_IP_ADDRESS_FORMAT_UNKNOWN
    );
  UT_ASSERT_EQUAL (ProtocolData->RedfishServiceIpPort, 443);
  UT_ASSERT_EQUAL (ProtocolData->RedfishServiceVlanId, 0);

  FreePool (ProtocolRecord);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
ProtocolData_AddressFormatVariants (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS                         Status;
  MC_HOST_INTERFACE_PROTOCOL_RECORD  *ProtocolRecord;
  REDFISH_OVER_IP_PROTOCOL_DATA      *ProtocolData;

  ProtocolRecord = NULL;
  Channel        = TestChannel;

  QueueProtocolDataAddressFormatResponses (ValidResponseIpv6AddrFormat);
  Status = RedfishPlatformHostInterfaceProtocolData (&ProtocolRecord, 0);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (ProtocolRecord);
  ProtocolData = (REDFISH_OVER_IP_PROTOCOL_DATA *)ProtocolRecord->ProtocolTypeData;
  UT_ASSERT_EQUAL (
    ProtocolData->HostIpAddressFormat,
    REDFISH_HOST_INTERFACE_HOST_IP_ADDRESS_FORMAT_IP6
    );
  FreePool (ProtocolRecord);

  ProtocolRecord = NULL;
  QueueProtocolDataAddressFormatResponses (ValidResponseBothAddrFormat);
  Status = RedfishPlatformHostInterfaceProtocolData (&ProtocolRecord, 0);
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (ProtocolRecord);
  ProtocolData = (REDFISH_OVER_IP_PROTOCOL_DATA *)ProtocolRecord->ProtocolTypeData;
  UT_ASSERT_EQUAL (
    ProtocolData->HostIpAddressFormat,
    REDFISH_HOST_INTERFACE_HOST_IP_ADDRESS_FORMAT_IP4
    );
  FreePool (ProtocolRecord);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
CheckRedfishIpProtocolData_InvalidIpReports (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  REDFISH_OVER_IP_PROTOCOL_DATA  ProtocolData;

  ZeroMem (&ProtocolData, sizeof (ProtocolData));
  ProtocolData.RedfishServiceIpAddressFormat =
    REDFISH_HOST_INTERFACE_HOST_IP_ADDRESS_FORMAT_IP4;

  CheckRedfishIpProtocolData (&ProtocolData);

  ZeroMem (&ProtocolData, sizeof (ProtocolData));
  ProtocolData.RedfishServiceIpAddressFormat =
    REDFISH_HOST_INTERFACE_HOST_IP_ADDRESS_FORMAT_IP6;

  CheckRedfishIpProtocolData (&ProtocolData);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
SerialNumber_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  CHAR8       *SerialNumber;

  SerialNumber = NULL;

  CopyMem (ResponseResultsSerNum, &ValidResponseSerialNum, sizeof (ValidResponseSerialNum));
  MockIpmiSubmitCommand (
    (UINT8 *)ResponseResultsSerNum,
    sizeof (ValidResponseSerialNum),
    EFI_SUCCESS
    );

  Status = RedfishPlatformHostInterfaceSerialNumber (&SerialNumber);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (SerialNumber);
  UT_ASSERT_EQUAL (AsciiStrCmp (SerialNumber, ValidResponseSerialNum.SerialNumber), 0);

  FreePool (SerialNumber);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
SerialNumber_IpmiFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  CHAR8       *SerialNumber;

  SerialNumber = NULL;

  CopyMem (ResponseResultsSerNum, &DeviceFailureSerialNum, sizeof (DeviceFailureSerialNum));
  MockIpmiSubmitCommand (
    (UINT8 *)ResponseResultsSerNum,
    sizeof (DeviceFailureSerialNum),
    EFI_DEVICE_ERROR
    );

  Status = RedfishPlatformHostInterfaceSerialNumber (&SerialNumber);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);
  UT_ASSERT_EQUAL (SerialNumber, NULL);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
Notification_InvalidParameter (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = RedfishPlatformHostInterfaceNotification (NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
Notification_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  EFI_GUID    *InformationReadinessGuid;

  InformationReadinessGuid = NULL;
  mBmcMacReady             = FALSE;

  Status = RedfishPlatformHostInterfaceNotification (&InformationReadinessGuid);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_NOT_NULL (InformationReadinessGuid);
  UT_ASSERT_TRUE (
    CompareGuid (
      InformationReadinessGuid,
      &gNVIDIAHostInterfaceReadyProtocolGuid
      )
    );

  FreePool (InformationReadinessGuid);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
Notification_AlreadyStarted (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;
  EFI_GUID    *InformationReadinessGuid;

  InformationReadinessGuid = NULL;
  mBmcMacReady             = TRUE;

  Status = RedfishPlatformHostInterfaceNotification (&InformationReadinessGuid);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_ALREADY_STARTED);
  UT_ASSERT_EQUAL (InformationReadinessGuid, NULL);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
GetMacAddress_InvalidParameter (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  Status = GetMacAddressInformation (NULL);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_INVALID_PARAMETER);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
GetMacAddress_LocateProtocolFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS       Status;
  EFI_MAC_ADDRESS  MacAddress;

  MockUefiLocateProtocol (
    &gNVIDIAUsbNicInfoProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );

  Status = GetMacAddressInformation (&MacAddress);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_NOT_FOUND);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
GetMacAddress_GetMacFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS       Status;
  EFI_MAC_ADDRESS  MacAddress;

  mUsbNicInfoProtocol.GetMacAddress = UnitTestGetMacAddress;
  mUsbNicGetMacStatus               = EFI_DEVICE_ERROR;

  MockUefiLocateProtocol (
    &gNVIDIAUsbNicInfoProtocolGuid,
    &mUsbNicInfoProtocol,
    EFI_SUCCESS
    );

  Status = GetMacAddressInformation (&MacAddress);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_DEVICE_ERROR);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
GetMacAddress_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS       Status;
  EFI_MAC_ADDRESS  MacAddress;

  mUsbNicInfoProtocol.GetMacAddress = UnitTestGetMacAddress;
  mUsbNicMacAddress.Addr[0]         = 0x20;
  mUsbNicMacAddress.Addr[1]         = 0x21;
  mUsbNicMacAddress.Addr[2]         = 0x22;
  mUsbNicMacAddress.Addr[3]         = 0x23;
  mUsbNicMacAddress.Addr[4]         = 0x24;
  mUsbNicMacAddress.Addr[5]         = 0x25;

  MockUefiLocateProtocol (
    &gNVIDIAUsbNicInfoProtocolGuid,
    &mUsbNicInfoProtocol,
    EFI_SUCCESS
    );

  Status = GetMacAddressInformation (&MacAddress);

  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);
  UT_ASSERT_MEM_EQUAL (&MacAddress, &mUsbNicMacAddress, sizeof (MacAddress));

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
UsbNicProtocolReady_LocateFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  MockUefiLocateProtocol (
    &gNVIDIAUsbNicInfoProtocolGuid,
    NULL,
    EFI_NOT_FOUND
    );

  EfiUsbNicProtocolIsReady (NULL, NULL);

  UT_ASSERT_FALSE (mBmcMacReady);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 0);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
UsbNicProtocolReady_ValidData (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mImageHandle                      = (EFI_HANDLE)(UINTN)0x1234;
  mUsbNicInfoProtocol.GetMacAddress = UnitTestGetMacAddress;
  mUsbNicMacAddress.Addr[0]         = 0x30;
  mUsbNicMacAddress.Addr[1]         = 0x31;
  mUsbNicMacAddress.Addr[2]         = 0x32;
  mUsbNicMacAddress.Addr[3]         = 0x33;
  mUsbNicMacAddress.Addr[4]         = 0x34;
  mUsbNicMacAddress.Addr[5]         = 0x35;

  MockUefiLocateProtocol (
    &gNVIDIAUsbNicInfoProtocolGuid,
    &mUsbNicInfoProtocol,
    EFI_SUCCESS
    );
  MockUefiCreateEventEx (
    &gNVIDIAHostInterfaceReadyProtocolGuid,
    &mTestEvent,
    EFI_SUCCESS
    );

  Status = gBS->CreateEventEx (
                  0,
                  TPL_CALLBACK,
                  NULL,
                  NULL,
                  &gNVIDIAHostInterfaceReadyProtocolGuid,
                  &mTestEvent
                  );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  EfiUsbNicProtocolIsReady (mTestEvent, NULL);

  UT_ASSERT_TRUE (mBmcMacReady);
  UT_ASSERT_MEM_EQUAL (&mBmcMacAddress, &mUsbNicMacAddress, sizeof (mBmcMacAddress));
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledProtocolHandle, mImageHandle);
  UT_ASSERT_EQUAL (mInstalledProtocolGuid, &gNVIDIAHostInterfaceReadyProtocolGuid);
  UT_ASSERT_EQUAL (mInstalledInterfaceType, EFI_NATIVE_INTERFACE);
  UT_ASSERT_EQUAL (mInstalledInterface, NULL);

  return UNIT_TEST_PASSED;
}

UNIT_TEST_STATUS
EFIAPI
UsbNicProtocolReady_InstallFailure (
  IN UNIT_TEST_CONTEXT  Context
  )
{
  EFI_STATUS  Status;

  mImageHandle                      = (EFI_HANDLE)(UINTN)0x1234;
  mUsbNicInfoProtocol.GetMacAddress = UnitTestGetMacAddress;
  mUsbNicMacAddress.Addr[0]         = 0x40;
  mUsbNicMacAddress.Addr[1]         = 0x41;
  mUsbNicMacAddress.Addr[2]         = 0x42;
  mUsbNicMacAddress.Addr[3]         = 0x43;
  mUsbNicMacAddress.Addr[4]         = 0x44;
  mUsbNicMacAddress.Addr[5]         = 0x45;
  mInstallProtocolStatus            = EFI_DEVICE_ERROR;

  MockUefiLocateProtocol (
    &gNVIDIAUsbNicInfoProtocolGuid,
    &mUsbNicInfoProtocol,
    EFI_SUCCESS
    );
  MockUefiCreateEventEx (
    &gNVIDIAHostInterfaceReadyProtocolGuid,
    &mTestEvent,
    EFI_SUCCESS
    );

  Status = gBS->CreateEventEx (
                  0,
                  TPL_CALLBACK,
                  NULL,
                  NULL,
                  &gNVIDIAHostInterfaceReadyProtocolGuid,
                  &mTestEvent
                  );
  UT_ASSERT_STATUS_EQUAL (Status, EFI_SUCCESS);

  EfiUsbNicProtocolIsReady (mTestEvent, NULL);

  UT_ASSERT_TRUE (mBmcMacReady);
  UT_ASSERT_EQUAL (mInstallProtocolCallCount, 1);
  UT_ASSERT_EQUAL (mInstalledProtocolHandle, NULL);

  return UNIT_TEST_PASSED;
}

/**
  Initialize the unit test framework, suite, and unit tests for the
  sample unit tests and run the unit tests.

  @retval  EFI_SUCCESS           All test cases were dispatched.
  @retval  EFI_OUT_OF_RESOURCES  There are not enough resources available to
                                 initialize the unit tests.
**/
EFI_STATUS
EFIAPI
SetupAndRunUnitTests (
  VOID
  )
{
  EFI_STATUS                  Status;
  UNIT_TEST_FRAMEWORK_HANDLE  Framework;
  UNIT_TEST_SUITE_HANDLE      RedfishHI;

  Framework = NULL;

  DEBUG ((DEBUG_INFO, "%a: v%a\n", UNIT_TEST_NAME, UNIT_TEST_VERSION));

  ResponseResultsUsbDesc      = (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA *)AllocateZeroPool (sizeof (IPMI_GET_USB_DESCRIPTION_RESPONSE_DATA));
  ResponseResultsSerNum       = (IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA *)AllocateZeroPool (sizeof (IPMI_GET_USB_SERIAL_NUMBER_RESPONSE_DATA));
  ResponseResultsHostname     = (IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA *)AllocateZeroPool (sizeof (IPMI_GET_REDFISH_SERVICE_HOSTNAME_RESPONSE_DATA));
  ResponseResultsChnlNum      = (IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA *)AllocateZeroPool (sizeof (IPMI_GET_IPMI_CHANNEL_NUMBER_RFHI_RESPONSE_DATA));
  ResponseResultsIpPort       = (IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA *)AllocateZeroPool (sizeof (IPMI_GET_REDFISH_SERVICE_IP_PORT_RESPONSE_DATA));
  ResponseResultsUuid         = (IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA *)AllocateZeroPool (sizeof (IPMI_GET_REDFISH_SERVICE_UUID_RESPONSE_DATA));
  ResponseResultsMacAddr      = (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE *)AllocateZeroPool (MacSize);
  ResponseResultsIpDiscType   = (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE *)AllocateZeroPool (sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE));
  ResponseResultsIpAddr       = (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE *)AllocateZeroPool (IpSize);
  ResponseResultsIpMask       = (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE *)AllocateZeroPool (IpSize);
  ResponseResultsIpAddrFormat = (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE *)AllocateZeroPool (sizeof (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE));
  ResponseResultsVlanId       = (IPMI_GET_LAN_CONFIGURATION_PARAMETERS_RESPONSE *)AllocateZeroPool (VlanIdSize);

  Status = InitUnitTestFramework (&Framework, UNIT_TEST_NAME, gEfiCallerBaseName, UNIT_TEST_VERSION);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed to setup Test Framework. Exiting with status = %r\n", Status));
    ASSERT (FALSE);
    return Status;
  }

  //
  // Populate the Unit Test Suite.
  //
  Status = CreateUnitTestSuite (&RedfishHI, Framework, "Redfish Host Interface Tests", "UnitTest.RedfishHI", NULL, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "Failed in CreateUnitTestSuite for Redfish Host Interface Tests\n"));
    Status = EFI_OUT_OF_RESOURCES;
    return Status;
  }

  Status = AddTestCase (RedfishHI, "IPMI response fails, USB VendorID", "IpmiFailure", UsbDescVendor_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, USB VendorID", "BadCompletion", UsbDescVendor_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, USB VendorID", "ValidData", UsbDescVendor_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, USB ProductID", "IpmiFailure", UsbDescProduct_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, USB ProductID", "BadCompletion", UsbDescProduct_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, USB ProductID", "ValidData", UsbDescProduct_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Serial Number", "IpmiFailure", SerialNum_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Serial Number", "BadCompletion", SerialNum_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Serial Number", "ValidData", SerialNum_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Hostname", "IpmiFailure", Hostname_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Hostname", "BadCompletion", Hostname_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Hostname", "ValidData", Hostname_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Channel Number", "IpmiFailure", ChnlNum_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Channel Number", "BadCompletion", ChnlNum_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Channel Number", "ValidData", ChnlNum_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, MAC Address", "IpmiFailure", MacAddr_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, MAC Address", "BadCompletion", MacAddr_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, MAC Address", "ValidData", MacAddr_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Redfish IP Discovery Type", "IpmiFailure", IpDiscoveryType_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Redfish IP Discovery Type", "BadCompletion", IpDiscoveryType_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Redfish IP Discovery Type", "ValidData", IpDiscoveryType_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Redfish IP Address", "IpmiFailure", IPAddress_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Redfish IP Address", "BadCompletion", IPAddress_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Redfish IP Address", "ValidData", IpAddress_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Redfish IP Mask", "IpmiFailure", IPMask_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Redfish IP Mask", "BadCompletion", IPMask_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Redfish IP Mask", "ValidData", IPMask_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Redfish VLAN ID", "IpmiFailure", VLanId_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Redfish VLAN ID", "BadCompletion", VLanId_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Redfish VLAN ID", "ValidData", VLanId_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Redfish IP Address Format", "IpmiFailure", IpAddrFormat_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Redfish IP Address Format", "BadCompletion", IpAddrFormat_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Redfish IP Address Format", "ValidData", IpAddrFormat_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Redfish IP Port", "IpmiFailure", IpPort_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Redfish IP Port", "BadCompletion", IpPort_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Redfish IP Port", "ValidData", IpPort_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "IPMI response fails, Redfish Service UUID", "IpmiFailure", Uuid_IpmiFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "If Ipmi completion is bad, should gracefully fail, Redfish Service UUID", "BadCompletion", Uuid_BadCompletion, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Valid data, this should return EFI_SUCCESS, Redfish Service UUID", "ValidData", Uuid_ValidData, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "Device descriptor fails when channel lookup fails", "ChannelFailure", DeviceDescriptor_ChannelFailure, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);
  Status = AddTestCase (RedfishHI, "Device descriptor returns USB v2 data", "ValidData", DeviceDescriptor_ValidData, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);
  Status = AddTestCase (RedfishHI, "Device descriptor reports zero MAC and type 38 handle", "ZeroMacType38", DeviceDescriptor_ZeroMacAndType38Handle, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);
  Status = AddTestCase (RedfishHI, "Type 38 handle lookup returns not found", "Type38NotFound", Type38Handle_NotFound, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);

  Status = AddTestCase (RedfishHI, "Protocol data rejects non-zero indexes", "NonZeroIndex", ProtocolData_NonZeroIndex, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Protocol data returns IPv4 Redfish host data", "ValidIpv4Data", ProtocolData_ValidIpv4Data, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Protocol data fails when IP address lookup fails", "IpAddressFailure", ProtocolData_IpAddressFailure, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Protocol data uses defaults for optional IPMI failures", "FallbackDefaults", ProtocolData_UsesFallbackDefaults, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Protocol data handles IPv6 and dual-stack formats", "AddressFormatVariants", ProtocolData_AddressFormatVariants, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Protocol data reports invalid IP values", "InvalidIpReports", CheckRedfishIpProtocolData_InvalidIpReports, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "Serial number returns Redfish USB serial data", "ValidData", SerialNumber_ValidData, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Serial number propagates IPMI failure", "IpmiFailure", SerialNumber_IpmiFailure, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "Notification rejects NULL output", "InvalidParameter", Notification_InvalidParameter, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Notification returns readiness GUID", "ValidData", Notification_ValidData, NULL, NULL, NULL);
  Status = AddTestCase (RedfishHI, "Notification reports ready MAC as started", "AlreadyStarted", Notification_AlreadyStarted, NULL, NULL, NULL);

  Status = AddTestCase (RedfishHI, "MAC lookup rejects NULL output", "InvalidParameter", GetMacAddress_InvalidParameter, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);
  Status = AddTestCase (RedfishHI, "MAC lookup returns locate failure", "LocateProtocolFailure", GetMacAddress_LocateProtocolFailure, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);
  Status = AddTestCase (RedfishHI, "MAC lookup returns protocol failure", "GetMacFailure", GetMacAddress_GetMacFailure, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);
  Status = AddTestCase (RedfishHI, "MAC lookup returns USB NIC MAC", "ValidData", GetMacAddress_ValidData, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);

  Status = AddTestCase (RedfishHI, "USB NIC notify handles locate failure", "LocateFailure", UsbNicProtocolReady_LocateFailure, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);
  Status = AddTestCase (RedfishHI, "USB NIC notify installs readiness protocol", "ValidData", UsbNicProtocolReady_ValidData, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);
  Status = AddTestCase (RedfishHI, "USB NIC notify keeps MAC ready on install failure", "InstallFailure", UsbNicProtocolReady_InstallFailure, HostInterfaceLibTestSetupWrapper, HostInterfaceLibTestTeardownWrapper, NULL);

  // Execute the tests.
  Status = RunAllTestSuites (Framework);
  // Free memory before exit
  FreePool (ResponseResultsUsbDesc);
  FreePool (ResponseResultsSerNum);
  FreePool (ResponseResultsHostname);
  FreePool (ResponseResultsChnlNum);
  FreePool (ResponseResultsIpPort);
  FreePool (ResponseResultsUuid);
  FreePool (ResponseResultsMacAddr);
  FreePool (ResponseResultsIpDiscType);
  FreePool (ResponseResultsIpAddr);
  FreePool (ResponseResultsIpMask);
  FreePool (ResponseResultsIpAddrFormat);
  FreePool (ResponseResultsVlanId);

  return Status;
}

/**
  Standard UEFI entry point for target based
  unit test execution from UEFI Shell.
**/
EFI_STATUS
EFIAPI
BaseLibUnitTestAppEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  return SetupAndRunUnitTests ();
}

/**
  Standard POSIX C entry point for host based unit test execution.
**/
int
main (
  int   argc,
  char  *argv[]
  )
{
  return SetupAndRunUnitTests ();
}
