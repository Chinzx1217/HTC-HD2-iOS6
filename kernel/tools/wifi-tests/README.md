# HTC Leo BCM4329 first bring-up

Run `python3 tools/wifi-tests/run.py` for the real portable production C,
ASan/UBSan, and pthread mailbox contention. `sh tools/sdcc-sim/run.sh` tests
unchanged SD media semantics; `sh tools/leo-storage-tests/run.sh` tests cache/COW.
The fixture models controller semantics, not electrical timing, RF or firmware.

User goal is working Wi-Fi. This first deliverable establishes the hardware
identity prerequisite. It does not load firmware, activate function2, release
the BCM ARM core, associate, publish a fake interface or claim Internet.

## Sources and numeric facts

All Linux facts pinned to tytung/android_kernel_htcleo-2.6.32 commit
52a4109e13f877d4bf97cbf03d3b640fa9cd98ce. Sources and SHA256 manifests retained
under private-reference/analysis/ios6-run24-wifi-hardware-20261015, existing
.../ios6-run21-mdp-linux-20261014 and .../ios6-run20-hardware-20261014/linux-reference.

- `clock-wince.c:137-140,576-592,686-696,765-785`: AMSS SDCC1 main66,
  PCLK17; PCOM58 selector1=144kHz, PCOM50 enable,51disable. CSR bit7.
  Same source SDCC2 main67/PCLK16/CSRbit8 crosschecks proven storage path.
  These are not the local clock.h enumeration values19/20.
- `board-htcleo-mmc.c:162-181,244-260,283-286`: pins51-56 SDIO,152IRQ,
  shutdown129. On mux->50ms->RFTX on->100ms->shutdown high->100ms.
  Off mux->100ms->RFTX off->100ms->shutdown low->100ms.
- `pmic.h:308-332`, `pmic_global.c:156-172`: RFTX ID11, PCOM30(id,on).
  No new regulator voltage; WLAN/MSME1 assignments do not imply extra enables.
- `gpio_hw.h:109-188`, `msm_iomap-8x50.h`: GPIO129 bank122-152 bit7,
  OUT0xa9000814, IRQ152 bit30 IN0xa9000864. Atomic masked updates preserve
  all other pins. CSR and GPIO output RMW mask IRQs on the single apps CPU.
- `msm_sdcc.c:914-919`: command CRC failure is fatal only when response
  requires CRC. CMD5/R4 has no valid CRC; CMD52/53 R5 validates0xcb00 errors.
- `sbsdio.h:105-123`, `dhd_sdio.c:4953-4981`: request ALP0x28,
  verify echo excluding0xc0, accept availability0xc0 mask (rev8 swap),
  FORCEALP/HWCLKREQOFF0x21 then65us. Function1 window1000a/b/c,
  chipcommon18000000 via four-byte CMD53 access flag8000.

The probe restores only its CSR bit and executes bounded Linux-style shutdown.
It does not claim measurement of the RFTX rail, firmware clock reference counts,
or restoration of every inherited bootloader state. Cleanup errors are separate
from the original result. Post-doorbell proc_comm timeout globally poisons the
broker; no later client steals a possible late response.

## Native integration

`leo_wifi_diag=1` explicitly enables one worker. Missing,0 or other values do
not map the radio or start its worker. The native IOKit service reports truthful
identity, completion, cleanup, FirmwareLoaded=false/NetworkConnected=false.

Reserved BOOTWIFI snapshot records (8parts/state, finite states0..4) are written
by the existing SD logger independently of its ordinary console quota. This is
not general printk output: evidence survives the ordinary logging cap. An error
in the optional radio probe never panics or changes the ROOTFS policy.

QEMU model df5eb219e6b57c1f21abd65268085ac6a0387180 supplies synthetic radio
identity and ignores real RFTX/clock timing; passing it is only transport/model
validation. Full Wi-Fi needs actual-chip response, compatible STA firmware and
Leo NVRAM/MAC, FullMAC framing, ifnet, authentication and iOS native integration.

After independent review, SDIO controller writes all wait50us (at least three
144kHz cycles); DATACTRL stores byte count4<<4, not log2. Both SDCC2 clock
updates, including runtime recovery, and Wi-Fi use ios6leo_clock_mask with
IRQ-safe masked RMW. Tests forbid direct shared-clock writes and check the
unrelated Wi-Fi bit survives each storage restart.

Evidence limits: power_steps records a mixture of acquired resources and the
RFTX attempt flag; a timed-out clock enable is represented by primary stage4,
result=-5 and broker poison but no separate attempt bit. cleanup_result retains
the first failure; cleanup_rpc_status is the LAST cleanup RPC status and can be
success even when an earlier cleanup action failed. Always inspect cleanup_result.


## Run27 B0: bounded core observations

The run26 physical log now establishes SDCC1/function1/chipcommon access and
CHIPID09934329. Pinned `sbchipc.h:233-241` decodes this as BCM4329,
revision3, raw package9, nine advertised cores, Sonics0. It does not reveal
physical core order, core revisions or RAM size. The nine-slot topology in
`sdio_fixture.c` is synthetic, deliberately arranged differently from the
five-core emulator. Its294912-byte RAM expectation tests the primary sizing
formula and is not a measurement of this handset.

B0 reads aligned IDHIGH/TMSTATELOW registers in at most nine Sonics cores.
It refuses unsupported SoC type/count, old chipcommon revisions, foreign
vendors (pinned `sbconfig.h:274`, SB_VEND_BCM4243), invalid IDs and
missing/duplicate ARM/SOCRAM/SDIO cores. Run28 traverses discovered OCP buses
using pinned `sbutils.c:457-543` `_sb_scan` semantics: read bridge ADMATCH1 at
0xf70, mask its base with 0xfffff000, read TMSTATEHIGH at 0xf9c and extract
bits19:16 as child count. The root count includes children, so successful child
visits reduce the remaining root count. Only validated discovered ranges select
cores; no caller-supplied backplane address API exists. Bases must stay in
0x18000000..0x180fffff on 4KiB boundaries, without end overflow, previously
visited addresses, zero/excess child counts, or more than two bus levels.
Malformed or deeper bridges retain their raw observations and stop safely. Raw valid-word flags preserve partial
observations after failure. RAM coreinfo is read only when SOCRAM reports
clock enabled without reset/reject, with its state checked again immediately
before the read. Down or newly down SOCRAM produces RAM unknown; it is never
reset to obtain a size. Arithmetic uses the primary rev-specific formula with
64-bit intermediates and rejects zero/underflow/32-bit overflow.

The optional extension has a two-second guest-monotonic deadline, a64-register
read ceiling and the existing finite command poll bound if the clock stalls.
All address-window writes retain the proven SDIO control path; there are no
backplane data writes, firmware download, function2 activation, ARM release or
RF commands. Cleanup is outside the optional deadline so expiry cannot prevent
DATACTRL shutdown or the existing power-off sequence. The deadline therefore
bounds extension work, not cleanup or the complete initial probe; a stalled
clock has an iteration bound rather than a trustworthy elapsed-time measure.

Stage-A result, last command/status and cleanup remain separate from
`inventory_result`. A successful chip read can coexist with unsupported or
incomplete B0. Inventory errors are -14 unsupported topology, -15 invalid or
missing identity/size, -16 extension budget; existing transport errors are
preserved. `CoreInventoryValid` and `RAMSizeKnown` are separate IOKit properties.
Old V1 BOOTWIFI PART0-2 formats remain unchanged. New V2 PART3 carries B0 status
and RAM validity; PART4-6 each carry three raw/decoded core slots. The seven Run27
parts are bounded to436bytes and published once per observed state by the
reserved logger; no periodic radio worker is added.

`python3 tools/wifi-tests/run.py` executes the real portable C under ASan/UBSan,
including17 synthetic B0 scenarios, foreign manufacturer cases, a state change
to down, short/R5/stalled/elapsed-budget faults and independent cleanup errors.
The simulator rejects any function2 or backplane write. `python3 -m unittest
discover -s tools/wifi-tests -p 'test*.py'` also executes the actual extracted
native worker and reserved logger block to verify independent publication,
all current records, append-failure retry, buffer limits and the existing real parser
gates. These are host tests, not evidence of physical B0 success or firmware.
The run26 host regression collection totals88unittests with B0's two additions;
SDCC/cache fixtures also passed. No kernel build, QEMU boot, delivery or card
write was performed by this implementation step; parent validation follows.

Pinned primary sources and their exact URLs/SHA256 are retained in
`private-reference/analysis/ios6-run27-wifi-hardware-20261015/PRIMARY-SOURCES.json`.
Core fields use sbconfig.h, hndsoc.h and sbutils.c; safe RAM decoding uses
sbsocram.h and siutils.c:1415-1475 without its core-reset side effects. Firmware,
validated board payload and the handset's sourced MAC are still prerequisites
for a later firmware milestone; no MAC is invented here.


## Run28 bridge inventory verification

The retained handset session2 records first five IDHIGH words
4243900d/42439124/424382a0/424380e4/42438301 at 18000000..18004000, with
SOCRAM down. These five observations are replayed by the C fixture; the child
base18010000, three children and last root core18005000 are synthetic test
inputs, not measured handset topology. A complete replay visits nine cores in
20 register reads, keeps RAM unknown, and performs no core wake/reset.

Old BOOTWIFI PART0..6 text schemas and core-valid bits remain unchanged.
New V3 PART7 reports nine `[INDEX,ADMATCH1,TMHIGH,VALID]` tuples; its VALID bits
are0 ADMATCH1 complete and1 TMHIGH complete. The native worker and reserved
logger already use `LEO_WIFI_REPORT_PARTS`, now eight, so no independent loop
or storage format changes are required. Worst-case formatting remains under
436bytes, tested with all-one reports and maximal state values.

Fourteen OCP scenarios cover valid traversal, foreign/out-of-range/end-overflow
bases, loop/overlap, zero/excess count, nested depth, independent cleanup error,
child elapsed-budget expiry, stalled bridge command, R5/short bridge reads and
foreign child identity. Existing17 B0 cases remain. Host sanitizer tests cannot
prove physical bridge contents, electrical timing, firmware or connectivity.

## RUN29: physical reciprocal OCP link

The fresh physical RUN28W log (1820 records, CRC/nonce/sequence verified)
confirms root OCP at18004000 with ADMATCH1=18010078/TMHIGH=00040000
and child OCP at18010000 with IDHI42438301/TMLOW00040000 and
ADMATCH1=18000cc2/TMHIGH00050000. The child bridge points to the already
known parent bus. Pinned Linux _sb_scan skips this back-link before recursing.
The previous residual-budget check refused it with inventory-15 at count6.

The scanner now tracks the two active bus starts and skips only a strict
ancestor target, after the existing region and absolute-count validation. It
does not authorize a new range, reread the parent, consume cores, or recurse.
Self-links, previous non-bus core targets, unknown third-level buses, invalid
counts/regions and every original transport bound remain rejected. Seven new
real-C fixture scenarios reproduce the first six physical register sets, with
three further cores explicitly synthetic; normal reciprocal case completes
the synthetic nine-core inventory in22 reads, while hostile links fail closed
and an injected cleanup failure remains separately reported. The actual three
remaining child cores and physical end-to-end inventory remain unmeasured.

## RUN33: authentic input evidence and pure download planning

The local RUN33 evidence now preserves the exact pinned CM Leo STA firmware
(238296 bytes, Git blob14601cc6a2cee4c4ead92cda72ec5b66e464e179,
SHA256de2aab526178827aa073cade0f26fbee367c2b63dfe4c11bb42553c2422a52b1),
with embedded version4.218.161.0 and dateOct28 2009. This authentic source
identity does not prove compatibility or execution on this handset.

The official HTC RUU was read offline, with sector tags mapped by their actual
logical numbers. Its IMGFS members retain compressed chunk hashes, decoded
hashes and the pinned parser/XPRESS-decoder source. The stock nvram.txt contains
the placeholder00:11:22:33:44:55 and differs from the referenced Linux board
file in pa0maxpwr/opo and three extra variables. Preserve these as separate
candidates; do not mix values or treat the placeholder as a handset identity.
Linux gets the actual MAC via the MTD/ECC NAND path in scanmac, not this generic
ROM file or a QEMU-generated address. See docs/ios6-run33-wifi-2026-10-16.md.

`leo_wifi_download.c/.h` is a pure C component compiled for ARM and tested under
ASan/UBSan. It checks the reported complete inventory, known RAM/coreinfo and
held-reset ARM snapshot; validates canonical packed NVRAM and exact equality
with a caller-sourced nonzero unicast MAC; computes checked non-overlapping
firmware/NVRAM/token placement; and emits F1 incrementing CMD53 byte-mode spans
of4..508bytes, additionally capped by the observed F1 maximum, without crossing32KiB windows or targeting core registers.
Firmware length/offsets are4-byte aligned and the F1 memory command retains
the0x8000 four-byte-access flag (pinned bcmsdh.c:554–569). Pinned Linux
`sdio_io.c:188–193` limits byte mode by the function maximum; the acquired
phone reports64bytes, so its eventual planned spans would be at most64bytes. NVRAM padding must be zero and the token serialized little endian by a future
consumer. The planner does not write memory or materialize a download payload.

There is no native worker call path, transport callback, controller transfer,
firmware release, F2 activation, WLC_UP or FWREADY simulation. A successful
plan is a structural result only: a past report cannot authorize live writes,
and the function cannot prove firmware/MAC/calibration provenance. A future
loader must separately validate those inputs, recheck live core states, execute
bounded real transfers, verify every written byte/token, and preserve cleanup.
All new positive tests use explicitly synthetic RAM/topology/MAC values. The
actual captured RUN28 state has incomplete topology and unknown RAM, so cannot
pass this planner. Run the whole11-test suite with:

    python3 -m unittest discover -s tools/wifi-tests -p 'test*.py'

The unchanged native worker continues the bounded ancestor-link scanner fix
from9ac4fd0. Its remaining three physical cores still require a new phone log;
no firmware, connection or Internet success is claimed by host/model tests.

## Runtime preparation and actual verified transfer

The original default `leo_wifi_probe` remains read-only inventory.
`leo_wifi_prepare_probe` now executes the bounded native ARM-disable/SOCRAM
reset/RAM-size sequence, and `leo_wifi_download_probe` executes verified image,
NVRAM/padding and token transfers using the same SDCC1 MMIO callbacks. Both
retain ARM reset and perform the existing independent power-off cleanup.
They are callable by an explicitly selected worker variant; the ordinary
worker and its current gates still select the default probe.

`test_runtime.py` adds20ASan/UBSan tests against this actual production C:
238296-byte synthetic firmware, real CMD52/CMD53/FIFO execution, live core
state checks, authentic-layout requirements and injected register/data/deadline/
cleanup failures. These are simulated controller/core semantics, not a real
handset RAM measurement or firmware success. The whole suite now has31tests.
Runtime evidence is separate in bounded BOOTWIFI PART8; legacy inventory
states remain pre-reset observations. See
`docs/ios6-run43-wifi-runtime-2026-10-18.md` for API semantics, limits,
integration instructions and the factory-MAC/firmware-execution boundary.

## Explicit firmware execution and query

`leo_wifi_boot_probe` adds real ARM release, HT/F2 and bounded SDPCM/CDC
GET_VAR `ver`/`cur_etheraddr`, then always attempts full shutdown. Its factory
source and declared local-configuration MAC policies are separate. The ordinary
worker still selects the original probe. PART9/10 carry boot/query evidence,
bringing reserved records to11. `test_firmware_boot.py` supplies26synthetic
endpoint/fault cases beneath the real production MMIO/F2/CDC code; the complete
suite now has57tests. See
`docs/ios6-run43-wifi-firmware-query-2026-10-19.md` for exact integration,
lifecycle limits, source facts and persistent-session work still required.

## Owned live session

`test_session.py` adds14 actual-C sanitizer cases for explicit live ownership,
nonblocking bounded Ethernet queues, SDPCM/BDC TX/RX, generic CDC GET/SET,
poison/close cleanup and raw link-event observation. The complete suite has71
tests. See `docs/ios6-run43-wifi-live-session-2026-10-19.md` for the caller's
locking, callback and explicit close responsibilities. No hardware execution
or connectivity is inferred from the synthetic endpoint.

## Explicit association and scan

`test_association.py` adds15 actual-C sanitizer cases: OPEN and strict WPA2
qualification, unsupported firmware supplicant, per-step CDC rejection,
transport fault, reconnect and current SSID/BSSID checks, scan events/results
and malformed/truncated result handling. The complete suite has86 tests.
See `docs/ios6-run43-wifi-association-2026-10-19.md` for runtime APIs, exact
source facts, owner cleanup and firmware supplicant capability limitations.
