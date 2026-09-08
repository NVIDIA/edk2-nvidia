# Capsule Attempt Record DXE Driver

## Overview

`CapsuleAttemptRecordDxe` is the singleton owner of the capsule attempt record.
It produces `NVIDIA_CAPSULE_ATTEMPT_RECORD_PROTOCOL`, gathers the configured
system firmware descriptor from FMP, discovers a DT-described region in an
OS-media GPT partition, and reads or commits records through Block I/O.

The driver contains two implementation source modules:

- `CapsuleAttemptRecordDxe.c` implements feature gating, protocol publication,
  FMP discovery, and protocol request handling.
- `CapsuleAttemptRecordDxeInternal.c` implements DT parsing, partition
  discovery, Block I/O, slot validation and selection, DTB payload generation,
  record commits, and debug dumping.

The internal source is also compiled directly into the host-test executable so
that format and storage behavior are tested without exposing a separate
library class.

## Driver Initialization

`CONFIG_CAPSULE_ATTEMPT_RECORD` controls the feature PCD and includes the
driver in both the DSC component list and firmware volume. The option depends
on firmware management, is implied by the common Android build configuration,
and may be enabled independently for other platforms.

The driver has a `TRUE` dependency expression and may load before the target
OS-media partition is connected. Its entry point performs only these actions:

1. If `PcdCapsuleAttemptRecordSupported` is `FALSE`, return `EFI_UNSUPPORTED`
   without installing the protocol or accessing the platform DTB.  The driver
   should be removed from the platform build.
2. If the feature is enabled, install
   `NVIDIA_CAPSULE_ATTEMPT_RECORD_PROTOCOL`.

Storage initialization is lazy. The first protocol request loads the platform
DTB, parses the storage description, locates the partition, and caches the
resulting record context. If initialization fails, the context remains `NULL`
and a later request retries the complete operation.

## Execution Model

Protocol operations are synchronous and must be called at `TPL_APPLICATION`.
Capsule processing and boot-time dumping execute serially in the cooperative
UEFI execution model, so the driver does not raise TPL or maintain a lock.

## Protocol Operations

### `Begin`

Commits an `in-progress` record containing an assigned attempt ID and the
caller's source context. Immediately before the commit, the driver calls the
UEFI Runtime Services `GetTime` service and includes the result as the attempt
timestamp when it is available. The driver retains that identity and timestamp
for a matching finalization request. It also reads the active boot chain from
the `gNVIDIAPlatformResourceDataGuid` HOB and includes it when the HOB has the
expected size and reports a valid chain. A missing or invalid HOB or chain
value is logged and omits this optional diagnostic without failing the begin
operation. The driver retains the current TimerLib performance-counter value
as the start of the attempt. The begin record intentionally has no ESRT entry
because the post-operation FMP result does not yet exist.

### `Finalize`

Gathers the current system FMP descriptor and commits a `completed` record. It
uses the active attempt ID when the source matches a successful begin. If no
matching begin exists, it assigns a new attempt ID so the final snapshot is
still durable and captures the current time for that standalone record. The
driver samples the performance counter when finalization begins. For a
matching begin, it converts the elapsed counter ticks to nanoseconds and
includes that duration in the completed record. A standalone finalization has
no start counter and therefore omits the duration. When the source matches an
active attempt, the latest valid CheckImage or SetImage diagnostics are
retained in the completed record. A matching finalization request consumes the
active attempt identity even if gathering or committing the completed record
fails. This prevents a later capsule operation from reusing the earlier
attempt ID.

### `UpdateFmpDiagnostics`

This operation records information from the actual Tegra FMP validation and
application paths. Its `CheckImage` argument distinguishes the producer. Each
request identifies the failed image when known, the raw `EFI_STATUS`, the
detailed NVIDIA last-attempt status, `TegraPlatformSpec`, and
`TegraPlatformCompatSpec`. A CheckImage failure during BUP image selection also
records whether no name matched, the update mode was incompatible, TnSpec
matching failed, or a candidate TnSpec was malformed. For a TnSpec failure, it
records up to three TnSpecs from same-name, fuse-compatible BUP entries. A
SetImage completion update also includes the target boot chain after
the FMP update path has selected one; CheckImage updates do not include a
target chain. The driver commits a replacement `in-progress` record
immediately, using the active
attempt ID, source, and timestamp. This makes a deep FMP failure durable before
control returns to the outer capsule lifecycle call site.

The driver retains the newest diagnostic in memory and includes it when the
matching attempt is finalized. A diagnostic update without an active attempt
returns `EFI_NOT_READY`.

### `UpdateFmpImageInfo`

The update operation performs these steps:

1. Read `PcdSystemFmpCapsuleImageTypeIdGuid`.
2. Enumerate handles that expose `EFI_FIRMWARE_MANAGEMENT_PROTOCOL`.
3. Call `GetImageInfo` on each candidate with one allocated
   `EFI_FIRMWARE_IMAGE_DESCRIPTOR`.
4. Select the first valid result containing the configured image type GUID.
5. Initialize the record context if necessary.
6. Normalize the ESRT-visible scalar fields from the matching descriptor.
7. Build a standalone diagnostic DTB.
8. Select a target slot, write the complete slot, flush it, read it back, and
   validate the result.

This compatibility operation commits a completed record with unknown source.
Current callers use `Begin` and `Finalize`.

The system FMP is produced by `FmpDevicePkg/FmpDxe`. That implementation
exposes exactly one fixed-size firmware image descriptor, and the driver asserts
that an FMP result containing `PcdSystemFmpCapsuleImageTypeIdGuid` has a
descriptor count of one. Other FMP instances may expose multiple descriptors,
but they must not use the configured system firmware image type GUID.
Candidates that fail `GetImageInfo`, return invalid descriptor metadata, need a
larger buffer, or do not contain the configured GUID are skipped. Descriptor
pointer fields are never persisted.

### `DumpLatest`

The dump operation initializes the record context if necessary, selects the
newest valid slot, validates its envelope and payload, and prints it. It does
not write, clear, or otherwise modify the record.

The payload root `compatible` value, format version, lifecycle properties,
timestamp, elapsed time, and FMP image digest are handled explicitly. The
digest is displayed as `sha256:` followed by 64 lowercase hexadecimal digits,
so the hexadecimal portion can be compared directly with `sha256sum` output.
Immediate subnodes and their properties are then dumped without a compiled
list of property names.
Printable NUL-terminated values are displayed as strings, values with lengths
divisible by four are displayed as big-endian 32-bit cells, and other values
are displayed as byte arrays.

## Platform DT Storage Contract

The platform system DTB supplies this node:

```dts
/firmware/uefi/capsule-update-record {
    compatible = "nvidia,capsule-update-record-storage-v1";
    nvidia,format = "nvidia,capsule-attempt-dtb-v1";
    nvidia,partition-name = "<OS-media GPT partition>";
    nvidia,offset = <...>;
    nvidia,size = <...>;
    nvidia,slot-count = <1 or 2>;
};
```

`nvidia,offset`, `nvidia,size`, and `nvidia,slot-count` may be encoded as one
32-bit cell or one 64-bit value. The parser validates the DTB header and total
size, requires the compatible string-list to contain the supported value,
validates the exact format string, partition-name length and policy, slot count,
region division, and allocation bounds. A platform that configures one slot
accepts the power-failure risk described under Slot Envelope; two slots are
required to preserve the previous valid record while committing its
replacement.

## Partition Discovery and Validation

The driver enumerates handles with `EFI_PARTITION_INFO_PROTOCOL` and selects a
GPT partition whose name exactly matches `nvidia,partition-name`. The same
handle must expose `EFI_BLOCK_IO_PROTOCOL`. Exactly one usable match is
required; no match returns `EFI_NOT_FOUND`, while multiple usable matches
return `EFI_UNSUPPORTED`.

The selected media must:

- Be present and identify a logical partition.
- Have a nonzero block size.
- Contain the complete configured region without arithmetic overflow.
- Have block-aligned region and slot boundaries.
- Be writable for an update operation.

Compiled partition allow and deny lists are available to control which
partitions the driver may use. List entries support exact case-sensitive names
and trailing-`*` prefix patterns. The deny list takes precedence, and a
nonempty allow list requires at least one match.

The driver uses Block I/O directly because the record resides on OS media and
has no firmware backup-copy semantics. It does not use
`NVIDIA_FW_PARTITION_PROTOCOL` or byte-granular Disk I/O.

## Slot Envelope

The configured region is divided evenly into one or two slots. Each slot starts
with a 48-byte `CAPSULE_ATTEMPT_RECORD_HEADER` containing:

- Magic `NVCAR001`
- Header version and size
- Sequence number
- Payload offset and length
- Payload format identifier
- Payload CRC32
- Header CRC32
- Reserved fields

All header fields are naturally aligned, and the complete header is copied to
and from the slot buffer rather than accessed through an unaligned pointer.
Slot validation checks the magic, version, header size, reserved values,
payload bounds, header CRC, payload CRC, and the embedded DTB when the format
identifier is known.
Invalid slots are ignored independently.

Sequence comparison uses serial-number arithmetic so selection continues to
work across `UINT64` wrap. When committing:

- If no valid slot exists, slot 0 is written with sequence 1.
- Otherwise, the first invalid slot is preferred.
- If every slot is valid, a one-slot configuration overwrites slot 0 and a
  two-slot configuration writes the slot following the newest slot.

With one slot, the platform explicitly accepts a small power-failure window:
the only valid record is overwritten in place, so power loss after overwriting
begins and before the complete replacement has been successfully flushed can
leave no valid record. With two slots, the newest valid record is retained
while its replacement is written to the other slot.

The driver writes one zero-filled, block-aligned slot image, calls
`FlushBlocks`, reads the slot back, compares every byte with the written image,
and validates the stored envelope again.

## Diagnostic DTB Payload

The current payload is a standalone DTB with this schema:

```dts
/ {
    compatible = "nvidia,capsule-attempt-record-v1";
    nvidia,format-version = <1>;
    nvidia,attempt-id = /bits/ 64 <...>;
    nvidia,attempt-source = "android-fastboot";
    nvidia,attempt-state = "completed";
    nvidia,active-boot-chain = <0>;
    nvidia,timestamp = "2026-08-17T12:34:56.123456789-07:00";
    nvidia,elapsed-time-ns = /bits/ 64 <...>;
    nvidia,fmp-image-digest-algorithm = "sha256";
    nvidia,fmp-image-digest = [ /* 32 SHA-256 bytes */ ];

    diagnostics {
        nvidia,producer = "fmp-tegra-set-image";
        nvidia,failed-image = "A_cpu-bootloader";
        nvidia,efi-status = /bits/ 64 <...>;
        nvidia,nvidia-status = <...>;
        nvidia,platform-spec = "...";
        nvidia,platform-compatible-tnspec = "...";
        nvidia,package-match-result = "tnspec-mismatch";
        nvidia,package-name-match-count = <3>;
        nvidia,package-mode-match-count = <2>;
        nvidia,package-tnspec-count = <2>;
        nvidia,package-tnspecs = "...", "...";
        // Present only when more than three relevant candidates exist.
        nvidia,package-tnspecs-truncated;
        nvidia,completion-percent = <47>;
        nvidia,target-boot-chain = <1>;
    };

    esrt-entry-0 {
        nvidia,firmware-class =
            "xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx";
        nvidia,firmware-version = <...>;
        nvidia,lowest-supported-firmware-version = <...>;
        nvidia,last-attempt-version = <...>;
        nvidia,last-attempt-status = <...>;
    };
};
```

`nvidia,attempt-source` is `android-fastboot`, `capsule-on-disk`,
`saved-capsule`, or `unknown`. PlatformBootManager uses `capsule-on-disk` for
Capsule-on-Disk processing and `saved-capsule` for `HandleSavedCapsules`
processing. The compatibility update operation uses `unknown` because it does
not identify a lifecycle producer.
`nvidia,attempt-state` is `in-progress` or `completed`. A begin record has the
three required lifecycle properties, the optional timestamp, and no ESRT
subnode. Its completed replacement has the same attempt ID and timestamp and
includes the ESRT snapshot and, when begin supplied the active identity, the
elapsed attempt time.

`nvidia,active-boot-chain` is an optional root property captured when `Begin`
is called and retained in diagnostic and completed replacements for that
attempt. `nvidia,target-boot-chain` is an optional SetImage diagnostic property
captured when SetImage returns after selecting an update target. Both use zero
for boot chain A and one for boot chain B. SetImage failures before target
selection omit the target property, and CheckImage diagnostics always omit it.

`nvidia,timestamp` records when the attempt began, not when each replacement
record was written. It is an ISO 8601 string derived from the `EFI_TIME`
returned by the UEFI Runtime Services `GetTime` service. Nanoseconds are always
present. A known time zone is represented by `Z` or a signed `HH:MM` offset;
the suffix is omitted when firmware reports `EFI_UNSPECIFIED_TIMEZONE`. The
timestamp is omitted for the UEFI boundary offsets of -1440 and 1440 minutes,
which cannot be represented by the signed `HH:MM` offset. `GetTime` failure or
an invalid or unrepresentable result does not fail the record operation. A later
diagnostic or matching finalization retries the service and uses the earliest
successfully captured time; the property remains absent if no call succeeds.

`nvidia,elapsed-time-ns` is an optional 64-bit integer measuring from entry to
the successful `Begin` operation through entry to the matching `Finalize`
operation. The driver uses TimerLib's monotonic performance counter, handles
either counter direction and one counter wrap, and converts the elapsed ticks
with `GetTimeInNanoSecond`. The duration therefore does not depend on wall-clock
time or its time-zone metadata. If the performance-counter frequency is zero,
the driver logs the condition and omits the property without failing the
record operation. The dump displays the stored duration as
`hours:minutes:seconds.nanoseconds`; hours are not limited to a 24-hour range.

The optional `diagnostics` subnode contains the newest event reported by
`FmpTegraCheckImage` or `FmpTegraSetImage`. The producer is
`fmp-tegra-check-image` or `fmp-tegra-set-image`. `nvidia,efi-status` preserves
the raw status before an FMP path maps it to its public return value, while
`nvidia,nvidia-status` identifies the operation result using the detailed
device last-attempt code. `nvidia,failed-image` is omitted when no particular
image applies. For SetImage diagnostics, the optional
`nvidia,completion-percent` property contains the current percentage from 0
through 100. It begins at zero and advances after each progress percentage is
successfully displayed to the user. CheckImage diagnostics omit this property
because that producer does not own the update progress display. The value is
retained in memory until the SetImage
diagnostic is persisted when SetImage returns. A reset, hang, or power loss
before that point does not cause periodic progress writes and may leave the
previous diagnostic as the newest persistent record.

`FmpTegraCheckImage` calculates SHA-256 over exactly its authenticated FMP
image buffer and size and supplies the digest with its diagnostic update. The
optional root properties `nvidia,fmp-image-digest-algorithm` and
`nvidia,fmp-image-digest` contain `sha256` and the 32 raw digest bytes. The
driver retains the first digest for the active attempt and includes it in the
existing diagnostic record replacement and subsequent completed record;
calculating the digest does not add another persistent-record update.

`nvidia,platform-spec` contains `TegraPlatformSpec`, and
`nvidia,platform-compatible-tnspec` contains `TegraPlatformCompatSpec`. Either
property is omitted if its source value is not available.

For a failed required-image lookup, `nvidia,package-match-result` is
`name-not-found`, `update-mode-mismatch`, `tnspec-mismatch`, or
`tnspec-invalid`. The name and mode counts describe how many BUP entries passed
each filter. `nvidia,package-tnspec-count` is the total number of same-name,
fuse-compatible candidates rejected by TnSpec matching.
`nvidia,package-tnspecs` is a DT string list containing the first three such
`FW_PACKAGE_IMAGE_INFO.TnSpec` values in package order. If additional values
were omitted, `nvidia,package-tnspecs-truncated` is present. The list is omitted
for name and update-mode failures and is not intended to describe unrelated BUP
images.

The firmware-class GUID is stored as a lowercase canonical string. Firmware
version is always copied from the descriptor. Lowest-supported firmware version
is copied for descriptor version 2 or later and otherwise stored as zero.
Last-attempt version and status are copied for descriptor version 3 or later;
older descriptors store zero and `LAST_ATTEMPT_STATUS_SUCCESS`. Other
descriptor fields, package metadata, and pointer-referenced data are not
stored.

## Error Behavior

- Feature-disabled client calls return `EFI_SUCCESS` as no-ops without reaching
  the driver.
- Missing or invalid DT configuration prevents storage access for that
  request.
- A slot too small to contain the record envelope and a DTB header, or with a
  payload capacity larger than `UINT32`, returns `EFI_BAD_BUFFER_SIZE`.
- Missing, ambiguous, unavailable, unaligned, out-of-bounds, or read-only media
  prevents a record update.
- Invalid slots do not prevent another valid slot from being selected.
- If no valid slot exists, `DumpLatest` returns `EFI_NOT_FOUND`.
- An unsupported envelope or payload format returns `EFI_UNSUPPORTED`.
- Record failures are returned to the caller but do not replace capsule update
  status or alter boot flow.

## Host Tests

The host test is located in `UnitTest/` and compiles
`CapsuleAttemptRecordDxeInternal.c` directly. Its current cases cover:

- Trailing-wildcard partition-name matching.
- Storage DT parsing.
- Diagnostic DTB construction, GUID-string encoding, lifecycle timestamp
  encoding, and elapsed-time encoding.
- FMP diagnostic and platform-identity DTB properties.
- Block I/O commits, slot advancement, corruption fallback, and dumping.
- Read-only media, unaligned regions, and nonmatching FMP image types.
- Sequence comparison across wrap.
- Elapsed-tick calculation for up-counting and down-counting counters across
  wrap.

## Related Component

See the
[`CapsuleAttemptRecordLib` documentation](../../Library/CapsuleAttemptRecordLib/README.md)
for client-side feature gating, protocol lookup, current call sites, and status
forwarding.
