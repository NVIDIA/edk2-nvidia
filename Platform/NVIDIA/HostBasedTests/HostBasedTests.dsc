# SPDX-FileCopyrightText: Copyright (c) 2021-2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
#
# SPDX-License-Identifier: BSD-2-Clause-Patent

[Defines]
  PLATFORM_NAME                  = HostBasedTests
  PLATFORM_GUID                  = fb5efb94-61c8-42e0-9cb4-a33ba4e4aec8
  OUTPUT_DIRECTORY               = Build/HostBasedTests
  SKUID_IDENTIFIER               = ALL
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010005
  SUPPORTED_ARCHITECTURES        = IA32|X64|AARCH64
  BUILD_TARGETS                  = DEBUG|RELEASE|NOOPT
  FLASH_DEFINITION               = Platform/NVIDIA/HostBasedTests/HostBasedTests.fdf

!include Platform/NVIDIA/HostBasedTests/HostBasedTests.dsc.inc

[Components]

  #
  # EepromDxe Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/EepromDxe/UnitTest/EepromDxeUnitTestsHost.inf

  #
  # BpmpScmi Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/BpmpScmi/UnitTest/BpmpScmiDxeUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # BootWatchdog Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/BootWatchdog/UnitTest/BootWatchdogUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/BmcNic/UsbRndisDxe/UnitTest/UsbRndisDxeUnitTestsHost.inf

  #
  # Security, TPM, and provisioning Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/RcmDxe/UnitTest/RcmDxeUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }
  Silicon/NVIDIA/Drivers/SecureBootBmcEvent/UnitTest/SecureBootBmcEventUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/Tpm2Dxe/UnitTest/Tpm2DxeUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }
  Silicon/NVIDIA/Drivers/NvSecureBootProvisionDxe/UnitTest/NvSecureBootProvisionDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/Tcg2Config/UnitTest/Tcg2ConfigDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/UserAuthenticationDxeMm/UnitTest/UserAuthenticationMmUnitTestsHost.inf

  #
  # Platform service driver Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/TegraControllerEnableDxe/UnitTest/TegraControllerEnableDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/CpuFreqMonitor/UnitTest/CpuFreqMonitorDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/SystemInfoDxe/UnitTest/SystemInfoDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/EFuseDxe/UnitTest/EFuseDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/TegraPinControlDxe/UnitTest/TegraPinControlDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/ServerPowerControlDxe/UnitTest/ServerPowerControlDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/ThreadingDxe/UnitTest/ThreadingDxeUnitTestsHost.inf {
    <LibraryClasses>
      SynchronizationLib|MdePkg/Library/BaseSynchronizationLib/BaseSynchronizationLib.inf
      TimerLib|MdePkg/Library/BaseTimerLibNullTemplate/BaseTimerLibNullTemplate.inf
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
    <BuildOptions>
      GCC:*_*_*_DLINK_FLAGS = -Wl,--wrap=MicroSecondDelay
  }
  Silicon/NVIDIA/Drivers/UphyConfigurationDxe/UnitTest/UphyConfigurationDxeUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # RegulatorDxe Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/RegulatorDxe/UnitTest/RegulatorDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }

  #
  # BootChainDxe Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/BootChainDxe/UnitTest/BootChainDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      PlatformResourceLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PlatformResourceStubLib/PlatformResourceStubLib.inf
      StatusRegLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/StatusRegStubLib/StatusRegStubLib.inf
  }

  # BootConfigProtocolLib PMC RST_SOURCE -> boot reason decode
  Silicon/NVIDIA/Library/BootConfigProtocolLib/UnitTest/BootConfigProtocolLibUnitTests.inf

  #
  # SdhciInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/SdhciInfo/UnitTest/SdhciInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # GicParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/Gic/UnitTest/GicParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # VirtioMmioParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/VirtioMmioInfo/UnitTest/VirtioMmioParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
    <PcdsFixedAtBuild>
      gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemRevision|0x00000002
  }

  #
  # TelemetryTH500InfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/TelemetryTH500Info/UnitTest/TelemetryTH500InfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # SmbiosParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/SmbiosParser/UnitTest/SmbiosParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # CedtParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/CedtParser/UnitTest/CedtParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
    <PcdsFixedAtBuild>
      gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemRevision|0x00000002
  }

  #
  # FvbDxe Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/FvbDxe/UnitTest/FvbDxeUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Drivers/FvbDxe/UnitTest/FvbPcdStubLib/FvbPcdStubLib.inf
  }

  # PlatformResourceStubLib
  Silicon/NVIDIA/Library/HostBasedTestStubLib/PlatformResourceStubLib/UnitTest/PlatformResourceStubLibUnitTests.inf {
    <LibraryClasses>
      NULL|Silicon/NVIDIA/Library/HostBasedTestStubLib/PlatformResourceStubLib/PlatformResourceStubLib.inf
  }

  # TegraPlatformInfoStubLib
  Silicon/NVIDIA/Library/HostBasedTestStubLib/TegraPlatformInfoStubLib/UnitTest/TegraPlatformInfoStubLibUnitTests.inf {
    <LibraryClasses>
      NULL|Silicon/NVIDIA/Library/HostBasedTestStubLib/TegraPlatformInfoStubLib/TegraPlatformInfoStubLib.inf
  }

  # Nuvoton RTC library unit tests
  Silicon/NVIDIA/Library/NuvotonRealTimeClockLib/UnitTest/NuvotonRealTimeClockLibUnitTest.inf {
    <LibraryClasses>
      RealTimeClockLib|Silicon/NVIDIA/Library/NuvotonRealTimeClockLib/NuvotonRealTimeClockLib.inf
      TimerLib|MdePkg/Library/BaseTimerLibNullTemplate/BaseTimerLibNullTemplate.inf
      TimeBaseLib|EmbeddedPkg/Library/TimeBaseLib/TimeBaseLib.inf
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
    <BuildOptions>
      GCC:*_*_*_DLINK_FLAGS = -Wl,--wrap=EfiGetVariable,--wrap=EfiSetVariable,--wrap=EfiCreateProtocolNotifyEvent,--wrap=GetPerformanceCounter,--wrap=GetTimeInNanoSecond,--wrap=EfiAtRuntime,--wrap=EfiGetSystemConfigurationTable
  }

  # IPMI Blob Transfer protocol unit tests
  Silicon/NVIDIA/Drivers/IpmiBlobTransferDxe/UnitTest/IpmiBlobTransferTestUnitTestsHost.inf {
    <LibraryClasses>
      IpmiBaseLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/IpmiStubLib/IpmiStubLib.inf
  }

  #
  # OEM Send Description
  #
  Silicon/NVIDIA/Drivers/OemDescStatusCodeDxe/UnitTest/OemDescStatusCodeDxeUnitTest.inf {
    <LibraryClasses>
      IpmiBaseLib|IpmiFeaturePkg/Library/IpmiBaseLibNull/IpmiBaseLibNull.inf
      DxeServicesLib|MdePkg/Library/DxeServicesLib/DxeServicesLib.inf
      DebugPrintErrorLevelLib|MdePkg/Library/BaseDebugPrintErrorLevelLib/BaseDebugPrintErrorLevelLib.inf
    <BuildOptions>
      GCC:*_*_*_DLINK_FLAGS = -Wl,--wrap=IpmiSubmitCommand,--wrap=GetDebugPrintErrorLevel,--wrap=EfiCreateProtocolNotifyEvent
  }

  #
  # Redfish CredentialBootstrap tests
  #
  Silicon/NVIDIA/Library/RedfishPlatformCredentialLib/UnitTest/CredentialBootstrapUnitTest.inf {
    <LibraryClasses>
      RedfishPlatformCredentialLib|Silicon/NVIDIA/Library/RedfishPlatformCredentialLib/RedfishPlatformCredentialLib.inf
      IpmiBaseLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/IpmiStubLib/IpmiStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }

  # Redfish Host Interface unit tests
  Silicon/NVIDIA/Library/RedfishPlatformHostInterfaceOemLib/UnitTest/RedfishHostInterfaceUnitTest.inf {
    <LibraryClasses>
      NetLib|NetworkPkg/Library/DxeNetLib/DxeNetLib.inf
      IpmiBaseLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/IpmiStubLib/IpmiStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }

  #
  # ErrorSerializationMmDxe Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/RAS/ErrorSerializationMmDxe/UnitTest/ErrorSerializationDxeUnitTestsHost.inf {
    <LibraryClasses>
      MmServicesTableLib|MdePkg/Library/StandaloneMmServicesTableLib/StandaloneMmServicesTableLib.inf
      StandaloneMmDriverEntryPoint|MdePkg/Library/StandaloneMmDriverEntryPoint/StandaloneMmDriverEntryPoint.inf
      TimerLib|MdePkg/Library/BaseTimerLibNullTemplate/BaseTimerLibNullTemplate.inf
  }

  #
  # IPMI BootOrder tests
  #
  Silicon/NVIDIA/Library/PlatformBootOrderLib/UnitTest/IpmiBootOrderUnitTest.inf {
    <LibraryClasses>
      SortLib|MdeModulePkg/Library/UefiSortLib/UefiSortLib.inf
      UefiBootManagerLib|MdeModulePkg/Library/UefiBootManagerLib/UefiBootManagerLib.inf
      PlatformBootOrderLib|Silicon/NVIDIA/Library/PlatformBootOrderLib/PlatformBootOrderLib.inf
      IpmiCommandLib|ManageabilityPkg/Library/IpmiCommandLib/IpmiCommandLib.inf
      IpmiBaseLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/IpmiStubLib/IpmiStubLib.inf
      PeCoffGetEntryPointLib|EmulatorPkg/Library/PeiEmuPeCoffGetEntryPointLib/PeiEmuPeCoffGetEntryPointLib.inf
      DxeServicesTableLib|MdePkg/Library/DxeServicesTableLib/DxeServicesTableLib.inf
      DxeServicesLib|MdePkg/Library/DxeServicesLib/DxeServicesLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      HiiLib|MdeModulePkg/Library/UefiHiiLib/UefiHiiLib.inf
      VariablePolicyHelperLib|MdeModulePkg/Library/VariablePolicyHelperLib/VariablePolicyHelperLib.inf
      UefiHiiServicesLib|MdeModulePkg/Library/UefiHiiServicesLib/UefiHiiServicesLib.inf
      PeiServicesTablePointerLib|EmulatorPkg/Library/PeiServicesTablePointerLib/PeiServicesTablePointerLib.inf
      HobLib|MdeModulePkg/Library/BaseHobLibNull/BaseHobLibNull.inf
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
      FwVariableLib|Silicon/NVIDIA/Library/FwVariableLib/FwVariableLib.inf
  }

  #
  # BPMP I2C, GPIO, and UART boot-service Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/BpmpI2c/UnitTest/BpmpI2cDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/TegraGpio/UnitTest/TegraGpioUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/I2cExpanderGpio/UnitTest/I2cExpanderGpioUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/TegraUartDxe/UnitTest/TegraUartDxeUnitTestsHost.inf

  #
  # AndroidBootDxe Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/AndroidBootDxe/UnitTest/AndroidBootDxeUnitTest.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
      HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
      ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
      ShellCommandLib|ShellPkg/Library/UefiShellCommandLib/UefiShellCommandLib.inf
      BootConfigProtocolLib|Silicon/NVIDIA/Library/BootConfigProtocolLib/BootConfigProtocolLib.inf
      NctLib|Silicon/NVIDIA/Library/NctLib/NctLib.inf
      NetLib|NetworkPkg/Library/DxeNetLib/DxeNetLib.inf
      BaseCryptLib|CryptoPkg/Library/BaseCryptLibNull/BaseCryptLibNull.inf
      AvbLib|Silicon/NVIDIA/Library/AvbStubLib/AvbStubLib.inf
  }

  #
  # MmVarLib Host Base GoogleTest
  Silicon/NVIDIA/Library/MmVarLib/GoogleTest/MmVarLibGoogleTest.inf {
    <LibraryClasses>
      MmVarLib|Silicon/NVIDIA/Library/MmVarLib/MmVarLib.inf
      MmServicesTableLib|MdePkg/Test/Mock/Library/GoogleTest/MockMmStTableLib/MockMmStTableLib.inf
      SmmVarProtoLib|Silicon/NVIDIA/Test/Mock/Library/GoogleTest/MockSmmVarProto/MockSmmVarProto.inf
  }

  Silicon/NVIDIA/Library/NvVarIntLibrary/GoogleTest/NvVarIntLibGoogleTest.inf {
    <LibraryClasses>
      NvVarIntLib|Silicon/NVIDIA/Library/NvVarIntLibrary/NvVarIntLibrary.inf
      MmServicesTableLib|MdePkg/Test/Mock/Library/GoogleTest/MockMmStTableLib/MockMmStTableLib.inf
      MmVarLib|Silicon/NVIDIA/Test/Mock/Library/GoogleTest/MockMmVarLib/MockMmVarLib.inf
      HashApiLib|Silicon/NVIDIA/Test/Mock/Library/GoogleTest/MockHashApiLib/MockHashApiLib.inf
      SmmVarProtoLib|Silicon/NVIDIA/Test/Mock/Library/GoogleTest/MockSmmVarProto/MockSmmVarProto.inf
  }

  Silicon/NVIDIA/Library/MpCoreInfoLib/UnitTest/MpCoreInfoLibGoogleTest.inf {
    <LibraryClasses>
      MpCoreInfoLib|Silicon/NVIDIA/Library/MpCoreInfoLib/MpCoreInfoLib.inf
      HobLib|MdePkg/Test/Mock/Library/GoogleTest/MockHobLib/MockHobLib.inf
  }

  Silicon/NVIDIA/Library/DeviceTreeHelperLib/UnitTest/DeviceTreeHelperLibGoogleTest.inf {
    <LibraryClasses>
      DeviceTreeHelperLib|Silicon/NVIDIA/Library/DeviceTreeHelperLib/DeviceTreeHelperLib.inf
      FdtLib|MdePkg/Test/Mock/Library/GoogleTest/MockFdtLib/MockFdtLib.inf
      DtPlatformDtbLoaderLib|EmbeddedPkg/Test/Mock/Library/GoogleTest/MockDtPlatformDtbLoaderLib/MockDtPlatformDtbLoaderLib.inf
  }

  Silicon/NVIDIA/Library/Crc8Lib/GoogleTest/Crc8LibGoogleTest.inf {
    <LibraryClasses>
      Crc8Lib|Silicon/NVIDIA/Library/Crc8Lib/Crc8Lib.inf
  }

  Silicon/NVIDIA/Library/GptLib/GoogleTest/GptLibGoogleTest.inf {
    <LibraryClasses>
      GptLib|Silicon/NVIDIA/Library/GptLib/GptLib.inf
  }

  #
  # RamDiskOS driver Host Based GoogleTest
  #
  Silicon/NVIDIA/Drivers/RamDiskOS/GoogleTest/RamDiskOSGoogleTest.inf {
    <LibraryClasses>
     HobLib|MdePkg/Test/Mock/Library/GoogleTest/MockHobLib/MockHobLib.inf
     UefiBootServicesTableLib|MdePkg/Test/Mock/Library/GoogleTest/MockUefiBootServicesTableLib/MockUefiBootServicesTableLib.inf
     RamDiskProtoLib|Silicon/NVIDIA/Test/Mock/Library/GoogleTest/MockRamDiskProto/MockRamDiskProto.inf
  }

  Silicon/NVIDIA/Library/WildcardStringLib/UnitTest/WildcardStringLibGoogleTest.inf

  Silicon/NVIDIA/Library/FwPackageLib/UnitTest/FwPackageLibGoogleTest.inf {
    <LibraryClasses>
      FwPackageLib|Silicon/NVIDIA/Library/FwPackageLib/FwPackageLib.inf
  }

  Silicon/NVIDIA/Drivers/CapsuleAttemptRecordDxe/UnitTest/CapsuleAttemptRecordDxeInternalGoogleTest.inf

  #
  # Redfish HTTP Boot Config Driver GoogleTest
  #
  Silicon/NVIDIA/Drivers/RedfishHttpBootConfigDxe/GoogleTest/RedfishHttpBootConfigGoogleTest.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|MdePkg/Test/Mock/Library/GoogleTest/MockUefiBootServicesTableLib/MockUefiBootServicesTableLib.inf
  }

  #
  # CreateHttpBootOption GoogleTest
  #
  Silicon/NVIDIA/Drivers/RedfishHttpBootConfigDxe/GoogleTest/CreateHttpBootOptionGoogleTest.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|MdePkg/Test/Mock/Library/GoogleTest/MockUefiBootServicesTableLib/MockUefiBootServicesTableLib.inf
      UefiRuntimeServicesTableLib|MdePkg/Test/Mock/Library/GoogleTest/MockUefiRuntimeServicesTableLib/MockUefiRuntimeServicesTableLib.inf
  }

  #
  # CompareAndSyncBootOptions GoogleTest
  #
  Silicon/NVIDIA/Drivers/RedfishHttpBootConfigDxe/GoogleTest/CompareAndSyncBootOptionsGoogleTest.inf

  Silicon/NVIDIA/Drivers/FvbNorFlashDxe/UnitTest/VarIntUnitTestsHost.inf {
    <LibraryClasses>
     NvVarIntLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/NvVarIntStubLib/NvVarIntStubLib.inf
     StandaloneMmOpteeLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/StandaloneMmOpteeStubLib/StandaloneMmOpteeStubLib.inf
    <PcdsFixedAtBuild>
      gEfiMdePkgTokenSpaceGuid.PcdDebugPropertyMask|0x16
    <BuildOptions>
      GCC:*_*_*_DLINK_FLAGS = -Wl,--wrap=CpuDeadLoop
  }

  #
  # Firmware storage Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/CapsuleUpdatePolicyDxe/UnitTest/CapsuleUpdatePolicyDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/FwPartitionBlockIoDxe/UnitTest/FwPartitionBlockIoDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/FwPartitionNorFlashDxe/UnitTest/FwPartitionNorFlashDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/FwImageDxe/UnitTest/FwImageDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/QspiControllerDxe/UnitTest/QspiControllerDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/FvbNorFlashDxe/UnitTest/FvbNorFlashDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/ErotQspiDxe/UnitTest/ErotQspiDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/MctpMmDxe/UnitTest/MctpMmDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/NvidiaCapsuleRuntimeDxe/UnitTest/NvidiaCapsuleRuntimeDxeUnitTestsHost.inf

  #
  # FW partition MM Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/FwPartitionMmDxe/UnitTest/FwPartitionMmCommUnitTestsHost.inf

  #
  # Boot helper library Host Based UnitTest Support
  #
  Silicon/NVIDIA/Library/BootChainInfoLib/UnitTest/BootChainInfoLibUnitTestsHost.inf {
    <LibraryClasses>
      HobLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/HobStubLib/HobStubLib.inf
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }
  Silicon/NVIDIA/Library/ProtocolHelperLib/UnitTest/ProtocolHelperLibUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Library/PlatformIsSiliconLib/UnitTest/PlatformDepexLibUnitTestsHost.inf

  #
  # FwPartitionDeviceLib: FwPartitionCheckOffsetAndBytes unit tests
  #
  Silicon/NVIDIA/Library/FwPartitionDeviceLib/UnitTest/FwPartitionCheckOffsetBytesUnitTestsHost.inf
  #
  # BrBctUpdateDeviceLib Host Based UnitTest Support
  #
  Silicon/NVIDIA/Library/BrBctUpdateDeviceLib/UnitTest/BrBctUpdateDeviceLibUnitTestsHost.inf

  #
  # QspiControllerLib Host Based UnitTest Support
  #
  Silicon/NVIDIA/Library/QspiControllerLib/UnitTest/QspiControllerLibUnitTestsHost.inf

  #
  # DeviceDiscoveryDriverLib Host Based UnitTest Support
  #
  Silicon/NVIDIA/Library/DeviceDiscoveryDriverLib/UnitTest/DeviceDiscoveryDriverLibUnitTestsHost.inf

  #
  # Redfish and BMC Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/RedfishCipherDxe/UnitTest/RedfishCipherDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/PlatformRedfishOverrideDxe/UnitTest/PlatformRedfishOverrideDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/RedfishBmcResetDxe/UnitTest/RedfishBmcResetDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/PlatformRedfishBiosDxe/UnitTest/PlatformRedfishBiosDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/PlatformRedfishBootDxe/UnitTest/PlatformRedfishBootDxeUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }
  Silicon/NVIDIA/Drivers/RedfishFirmwareInfoDxe/UnitTest/RedfishFirmwareInfoDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/RedfishChassisInfoCollectorDxe/UnitTest/RedfishChassisInfoCollectorDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/RedfishHttpBootConfigDxe/UnitTest/RedfishHttpBootConfigDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }

  #
  # Redfish host interface Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/RedfishHostInterfaceControlDxe/UnitTest/RedfishHostInterfaceControlDxeUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }

  #
  # HiiConfigHelperLib Host Based UnitTest Support
  #
  Silicon/NVIDIA/Library/HiiConfigHelperLib/UnitTest/HiiConfigHelperLibUnitTestsHost.inf

  #
  # Platform init and ACPI orchestration Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/UnitTest/ConfigurationManagerDataDxeUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
    <PcdsFixedAtBuild>
      gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemTableId|0x5453455430313454
  }
  Silicon/NVIDIA/Drivers/AmlGenerationDxe/UnitTest/AmlGenerationDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/AmlPatchDxe/UnitTest/AmlPatchDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }

  #
  # Configuration Manager orchestration Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/DtOnlyPlatformDxe/UnitTest/DtOnlyPlatformDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      UefiRuntimeServicesTableLib|MdePkg/Library/UefiRuntimeServicesTableLib/UefiRuntimeServicesTableLib.inf
  }
  Silicon/NVIDIA/Drivers/ConfigurationManager/UnitTest/ConfigurationManagerDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/ConfigurationManagerTokenDxe/UnitTest/ConfigurationManagerTokenDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }

  #
  # BootArchInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/BootArchInfo/UnitTest/BootArchInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # EthernetInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/EthernetInfo/UnitTest/EthernetInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # FixedFeatureFlagsParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/FixedFeatureFlags/UnitTest/FixedFeatureFlagsParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # GenericTimerParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/GenericTimer/UnitTest/GenericTimerParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # GenericWatchdogInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/GenericWatchdog/UnitTest/GenericWatchdogInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # PowerManagementProfileParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/PowerManagementProfile/UnitTest/PowerManagementProfileParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # Dbg2NetworkParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/Dbg2NetworkParser/UnitTest/Dbg2NetworkParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # ProtocolBasedObjectsParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/ProtocolBasedObjects/UnitTest/ProtocolBasedObjectsParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # SsdtTableGeneratorParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/SsdtTableGenerator/UnitTest/SsdtTableGeneratorParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # TpmInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/TpmInfo/UnitTest/TpmInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # FanInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/FanInfo/UnitTest/FanInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # HdaInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/HdaInfo/UnitTest/HdaInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # IpmiParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/IpmiParser/UnitTest/IpmiParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # NvdlaInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/NvdlaInfo/UnitTest/NvdlaInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
    <PcdsFixedAtBuild>
      gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemRevision|0x00000002
  }

  #
  # ApmtParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/ApmtParser/UnitTest/ApmtParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
    <PcdsFixedAtBuild>
      gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemRevision|0x00000002
      gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultCreatorId|0x00000000
      gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemId|"NVIDIA"
  }

  #
  # PciInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/PciInfoParser/UnitTest/PciInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # AcpiTableListParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/AcpiTableList/UnitTest/AcpiTableListParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # ProcHierarchyInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/ProcHierarchyInfo/UnitTest/ProcHierarchyInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # SerialPortInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/SerialPortInfo/UnitTest/SerialPortInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
    <PcdsFixedAtBuild>
      gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemRevision|0x00000002
      gEfiMdePkgTokenSpaceGuid.PcdUartDefaultBaudRate|115200
      gArmPlatformTokenSpaceGuid.PL011UartClkInHz|0x00000000
  }

  #
  # UsbInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/UsbInfo/UnitTest/UsbInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
    <PcdsFixedAtBuild>
      gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemRevision|0x00000002
  }

  #
  # SmscLanInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/SmscLanInfo/UnitTest/SmscLanInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # WsmtParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/WsmtParser/UnitTest/WsmtParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # CacheInfoParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/CacheInfo/UnitTest/CacheInfoParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # SpmiParser Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ConfigurationManagerData/SpmiParser/UnitTest/SpmiParserUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }

  #
  # PSC FW Host Based UnitTest Support
  #
  Silicon/NVIDIA/Library/PscFwLib/UnitTest/PscFwLibUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }
  Silicon/NVIDIA/Drivers/PscFwMmDxe/UnitTest/PscFwMmDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
  }
  Silicon/NVIDIA/Drivers/PscFwMmDxe/UnitTest/PscFwStandaloneMmUnitTestsHost.inf

  #
  # Standalone MM Host Based UnitTest Support
  #
  Silicon/NVIDIA/StandaloneMm/Drivers/PscMailboxStmm/UnitTest/PscMailboxStmmUnitTestsHost.inf
  Silicon/NVIDIA/StandaloneMm/Drivers/StandaloneMmGetBuffers/UnitTest/StandaloneMmGetBuffersUnitTestsHost.inf
  Silicon/NVIDIA/StandaloneMm/Drivers/StmmSecureInterruptDispatcher/UnitTest/StmmSecureInterruptDispatcherUnitTestsHost.inf {
    <LibraryClasses>
      MmServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/MmServicesTableStubLib/MmServicesTableStubLib.inf
  }
  Silicon/NVIDIA/StandaloneMm/Drivers/LfaVariableSubsystem/UnitTest/LfaVariableSubsystemMmUnitTestsHost.inf {
    <LibraryClasses>
      MmServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/MmServicesTableStubLib/MmServicesTableStubLib.inf
  }
  Silicon/NVIDIA/StandaloneMm/Library/LfaStateStoreLib/UnitTest/LfaStateStoreLibUnitTestsHost.inf {
    <LibraryClasses>
      LfaStateStoreLib|Silicon/NVIDIA/StandaloneMm/Library/LfaStateStoreLib/LfaStateStoreLib.inf
  }
  Silicon/NVIDIA/StandaloneMm/Library/StandaloneMmT410CoreHobLib/UnitTest/StandaloneMmT410CoreHobLibUnitTestsHost.inf

  #
  # PCIe controller Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/PciGenericControllerDxe/UnitTest/PcieGenericControllerDxeUnitTestsHost.inf
  Silicon/NVIDIA/Drivers/NonDiscoverablePciDeviceDxe/UnitTest/NonDiscoverablePciDeviceDxeUnitTestsHost.inf

  #
  # BMC GPIO signal Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/GpioBootCompleteDxe/UnitTest/GpioBootCompleteDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/GpioPowerOffDxe/UnitTest/GpioPowerOffDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }

  #
  # SMBIOS transfer Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/SmbiosBmcTransfer/UnitTest/SmbiosBmcTransferUnitTestsHost.inf {
    <LibraryClasses>
      BaseCryptLib|CryptoPkg/Library/BaseCryptLibNull/BaseCryptLibNull.inf
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
    <BuildOptions>
      GCC:*_*_*_DLINK_FLAGS = -Wl,--wrap=Sha256HashAll
  }
  Silicon/NVIDIA/Drivers/SmbiosHmcTransfer/UnitTest/SmbiosHmcTransferUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }

  #
  # IPMI transport Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/IpmiNullDxe/UnitTest/IpmiNullDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }

  #
  # MM communication Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/MmCommunicateFfaDxe/UnitTest/MmCommunicateFfaDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }

  #
  # PRM communication Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/PrmMmCommunicateFfaDxe/UnitTest/PrmMmCommunicateFfaDxeUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }
  Silicon/NVIDIA/Drivers/PrmRasModule/UnitTest/PrmRasModuleUnitTestsHost.inf {
    <LibraryClasses>
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
  }

  #
  # ERoT over QSPI in Standalone MM Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/ErotQspiDxe/UnitTest/ErotQspiStmmUnitTestsHost.inf

  #
  # Variable lock Host Based UnitTest Support
  #
  Silicon/NVIDIA/Drivers/VarCheckLockAllDxe/UnitTest/VarCheckLockAllDxeUnitTestsHost.inf {
    <LibraryClasses>
      PcdLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/PcdStubLib/PcdStubLib.inf
      UefiBootServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiBootServicesTableStubLib/UefiBootServicesTableStubLib.inf
      UefiRuntimeServicesTableLib|Silicon/NVIDIA/Library/HostBasedTestStubLib/UefiRuntimeServicesTableStubLib/UefiRuntimeServicesTableStubLib.inf
  }

  #
  # SMMU client Host Based UnitTest Support
  #
  Silicon/NVIDIA/Library/SmmuLib/UnitTest/SmmuLibUnitTestsHost.inf

  Silicon/NVIDIA/Library/DeviceTreeFdtBootHelperLib/UnitTest/DeviceTreeFdtBootHelperLibGoogleTest.inf {
    <LibraryClasses>
      DeviceTreeHelperLib|Silicon/NVIDIA/Test/Mock/Library/GoogleTest/MockDeviceTreeHelperLib/MockDeviceTreeHelperLib.inf
      DeviceTreeFdtBootHelperLib|Silicon/NVIDIA/Library/DeviceTreeFdtBootHelperLib/DeviceTreeFdtBootHelperLib.inf
      FdtLib|MdePkg/Test/Mock/Library/GoogleTest/MockFdtLib/MockFdtLib.inf
      DtPlatformDtbLoaderLib|EmbeddedPkg/Test/Mock/Library/GoogleTest/MockDtPlatformDtbLoaderLib/MockDtPlatformDtbLoaderLib.inf
  }

  Silicon/NVIDIA/Drivers/SequentialRecordStMm/UnitTest/SeqRecUnitTestsHost.inf {
     <PcdsFixedAtBuild>
      gEfiMdePkgTokenSpaceGuid.PcdDebugPropertyMask|0x16
      gNVIDIATokenSpaceGuid.PcdMmMb1RecordDataSize|2040
  }

[PcdsDynamicDefault]
  gEfiMdeModulePkgTokenSpaceGuid.PcdFlashNvStorageVariableSize|0x00010000
  gEfiMdeModulePkgTokenSpaceGuid.PcdFlashNvStorageVariableBase64|0x0
  gEfiMdeModulePkgTokenSpaceGuid.PcdEmuVariableNvModeEnable|FALSE

[PcdsFeatureFlag]
  gIpmiFeaturePkgTokenSpaceGuid.PcdIpmiFeatureEnable|TRUE

[PcdsFixedAtBuild.common]
  gNVIDIATokenSpaceGuid.PcdBuildEpoch|$(BUILD_EPOCH)
  gEfiCryptoPkgTokenSpaceGuid.PcdHashApiLibPolicy|0x00000002
