# BCM4329 executable firmware boot and bounded native queries

This follows committed `f6f4107` core preparation/download. It adds an actual
opt-in live execution path, not a protocol planner. No hardware, SD, NAND,
rootfs or QEMU was accessed by this workstream. Positive firmware responses
in host tests are explicitly synthetic endpoint responses below the actual
production SDCC1/CMD52/CMD53/F2/SDPCM/CDC implementation.

## Direct integration and lifecycle

Call `leo_wifi_boot_probe(&io, &payload, LEO_WIFI_MAC_LOCAL_CONFIG, &report)`
only in an explicitly selected firmware-execution variant. The ordinary worker
still calls `leo_wifi_probe`; all existing opt-in gates remain unchanged.
Parent owns firmware/rootfs acquisition, persisted MAC configuration and worker
selection. No firmware image or production MAC is embedded in this change.

The new entry point performs the same complete live inventory, core preparation
and byte-for-byte image/NVRAM/token verification as the preceding API. It then
measures function2 CIS capability, clears SDIO interrupt status, releases ARM,
requests HT availability, forces HT, writes protocol4 to the mailbox, enables
F2 and waits for IOR6. It polls the inventoried SDIO core for real mailbox and
frame events, validates protocol readiness, and executes only CDC GET_VAR262
`ver` and `cur_etheraddr`. It never calls WLC_UP, scan/join, changes calibration,
regulatory domain, transmit power or charging policy, or publishes an interface.
Opaque firmware can have autonomous radio behavior; this is explicitly a
firmware-execution API, not an assertion that RF remains inactive.

The API is still one-shot and always attempts full cleanup. It disables F2,
clears the host interrupt mask, restores the initial ALP control, stops the
controller and executes the existing board power-off sequence. Failed F2 work
also gets a bounded function2 abort/frame termination. Cleanup failure remains
separate from the original boot failure. Successful queries do not leave a
powered network session behind. A persistent networking session must have its
own explicit open/close ownership; callers must not silently skip this cleanup.

The integer return and `report.result` still report stage-A identity. Require
successful inventory, `runtime.result==0`/stage9/token verified, then
`boot.attempted==1`, `boot.result==0`, `boot.stage==16`, valid version and matching
MAC, and separately inspect overall/boot cleanup. Boot stages10..16 are
capability/release, HT, F2, protocol/credit, version query, MAC query, complete.
Errors -18 are unsupported/malformed SDPCM/CDC, -19 a firmware CDC status error,
-20 a returned MAC mismatch. Existing transport, timeout and budget codes remain.

## Separate MAC policies

`LEO_WIFI_MAC_FACTORY_SOURCE`1 requires a universally administered unicast
address. Its provenance remains the caller's responsibility; bit tests cannot
authenticate a factory source. A locally administered address is refused under
this policy before any hardware operation.

`LEO_WIFI_MAC_LOCAL_CONFIG`2 requires the local bit1 and multicast bit0. It
represents a persistent address chosen for this port, never a measured factory,
OTP, Bluetooth or QEMU identity. The caller must generate it once, preserve it,
and supply exactly the same bytes in the canonical `macaddr` NVRAM variable.
Invalid/unknown policy, multicast or the wrong address class fails before GPIO,
clock, power or controller access. The existing layout checks still reject
zero/placeholder/mismatched/malformed NVRAM before any RAM image write or ARM
release. `cur_etheraddr` must return at least six bounded bytes and its address
prefix must exactly match the configured address. A response is evidence of
firmware's effective configured address, not factory provenance.

Pinned `board-htcleo-wifi-nvs.c` constructs calibration by prepending
`nvs_mac_addr` to `hardcoded_nvs`. Replacing only that assignment leaves all
board/RF calibration, including RAW1/hwhdr, pa0maxpwr, opo and ccode, unchanged.
The new driver does not modify any variable. Caller-owned payload preparation
must preserve the selected original table verbatim apart from the declared MAC.
The earlier document's factory-MAC prerequisite is superseded by this separate
explicit local-configuration policy; factory retrieval is still unproven.

## Transport and protocol bounds

The pinned Leo Makefile explicitly sets FIRSTREAD64 and SDALIGN64. The driver
uses a64-byte first frame read,64-byte padding, fixed-address four-byte F2 FIFO
commands, and byte-mode chunks no larger than the measured capability or448.
This avoids the special512 count and never requests more than the bounded
2048-byte frame buffer. A capability below64 is refused before ARM release.

Frames validate complementary length, logical length/offset, channel/flags,
receive sequence and a sane transmit-credit window. Initial tx_seq255/tx_max0
matches pinned `dhdsdio_probe`, providing its single bootstrap credit even when
firmware emits no initial event. Subsequent credits come from validated received
headers; no fallback credit is invented. Global flow control prevents TX.
Event/data frames are drained for framing/credit only. Aggregation and unknown
flags fail closed; no Ethernet delivery is claimed by this API.

CDC validates control channel, minimum header, command262, matching request ID,
GET/interface flags, firmware error status and output size against both the
requested capacity and received frame. Old/mismatched responses are boundedly
discarded. Version text must contain a bounded terminator and printable/control
whitespace bytes; logged text is sanitized. The MAC query accepts the bounded
six-byte prefix of a larger response, matching pinned `dhd_prot_init`, and
compares that prefix exactly against configuration.

Boot/query adds a15-second whole-phase deadline within the150-second complete
runtime ceiling. HT and IOR loops allow at most1000polls; credit/query loops at
most2000polls. Every command/data operation retains the one-second timeout and
finite poll bound, including with a stalled clock. Cleanup gets a separate
one-second optional allowance and then independent board shutdown. A nominal
phase deadline may be exceeded by its one finite in-flight lower-layer wait;
no timeout skips board cleanup. The65536-CMD53 operation ceiling remains.

`BOOTWIFI PART8` preserves the download snapshot; PART9 separately reports boot
stage/result, release attempt/observation, HT/F2/protocol/mailbox, TX/RX/CDC,
configuration policy and last boot command/status. PART10 contains configured
and observed MAC plus sanitized version. Eleven records fit the existing436-byte
reserved logger. Native properties keep identity, inventory, preparation, boot,
version and configuration matching separate; `NetworkConnected` remains false.

## Evidence

The original13boot tests failed against the preserved production skeleton
before implementation. Additional RED/GREEN cases caught the missing Linux
bootstrap sequence and overly strict exact-six-byte MAC response assumption.
The final suite has57tests, including26boot and20core/download tests against
actual portable C with ASan/UBSan and `-Darm=1`; native worker/logger/parser
extractions remain covered. Tests include real firmware-sized synthetic image,
F2cap64 chunking, malformed frame/CDC/sequence, no credit/protocol, global flow
control, mismatched MAC, sampled R5 faults across all phases, stalled clock,
whole-phase deadline, and independent cleanup error after successful queries.

Run `python3 -m unittest discover -s tools/wifi-tests -p 'test*.py'` and
`python3 tools/wifi-tests/run.py`. Native ARM RELEASE compile/link uses the
separate `/home/builder/.cache/xnu-hd2-wifi-runtime` build link. Existing toolchain
warnings remain; no phone/VM result or connection is implied by compilation.

All numeric facts are pinned to tytung commit
`52a4109e13f877d4bf97cbf03d3b640fa9cd98ce`: `dhd_sdio.c` download_state,
htclk, bus_init, hostmail, txctl, read_control and probe; `dhd_cdc.c` query/prot_init;
`Makefile`; `include/sbsdpcmdev.h`, `sbsdio.h`, `bcmsdpcm.h`, `bcmcdc.h` and
`wlioctl.h`. Retrieved primary protocol headers are available at:

- https://github.com/tytung/android_kernel_htcleo-2.6.32/blob/52a4109e13f877d4bf97cbf03d3b640fa9cd98ce/drivers/net/wireless/bcm4329/include/bcmsdpcm.h
- https://github.com/tytung/android_kernel_htcleo-2.6.32/blob/52a4109e13f877d4bf97cbf03d3b640fa9cd98ce/drivers/net/wireless/bcm4329/include/bcmcdc.h

Remaining physical evidence: complete handset core inventory after the ancestor
fix, actual measured SOCRAM/F2 capability, compatible payload verification,
firmware readiness and actual CDC responses. Persistent session lifecycle,
CDC configuration, BDC/Ethernet TX/RX, native interface and WPA association
remain the next functional integration step. No connectivity is claimed here.
