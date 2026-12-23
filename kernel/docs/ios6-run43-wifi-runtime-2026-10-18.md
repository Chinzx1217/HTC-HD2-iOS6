# BCM4329 native runtime preparation and verified RAM transfer

This change advances the actual native transport beyond the RUN33 offline
planner. Checkpoint `95f4b28` preserves `01c507d` before modification. All source
work is confined to `xnu-hd2` on `ios6-run33-wifi`. No SD, NAND, rootfs, QEMU,
parent RUN42 worktree, firmware execution or radio association was accessed.

## Executable API and integration

`leo_wifi_prepare_probe(io, report)` performs the normal power/identity and
complete Sonics inventory, then uses that same live inventory to disable the
BCM ARM, reset SOCRAM and measure coreinfo/RAM. It handles the already-reset
ARM value `1` observed in the real RUN28 log, without gratuitously releasing
or restarting that ARM. The API never releases ARM, touches the SDIO core,
enables function2, executes firmware or issues a scan/join/RF command.

`leo_wifi_download_probe(io, payload, report)` adds actual RAM writes and
byte-for-byte CMD53 readback while ARM is held reset. Payloads provide immutable
firmware bytes, canonical packed NVRAM and an externally authenticated MAC.
The existing planner checks the complete live topology, measured size,
non-overlap, canonical NVRAM and exact matching non-placeholder MAC before
any RAM write. The caller remains responsible for source authenticity and
compatible unmodified calibration; equality checks cannot authenticate them.
No proprietary image or invented MAC is embedded in the kernel.

The downloader verifies a zero length token first, writes/verifies every
firmware byte, writes/verifies all NVRAM bytes plus zero padding, and commits
and verifies the complementary little-endian token last. ARM-reset and
SOCRAM-up are read immediately before each write and again before readback.
This cannot prevent a truly asynchronous external core-state change during
one bus transfer; the next check detects it and stops. The final core states
are checked again before reporting a verified token. A token readback or
post-token state failure may leave the token written, but ARM is never
released and the independent power-off cleanup still runs. No success is
reported for such a failure.

Both APIs always attempt the existing bounded full cleanup, so their successful
return does not leave downloaded RAM powered for a separate later call.
They are one-shot transactions. A future boot/query stage must execute within
this same owned live transaction before cleanup, after authentic board/MAC
inputs and explicit firmware-execution authorization are established.

The return value and `report.result` retain stage-A identity semantics.
A caller must independently require `inventory_result == 0`,
`runtime.attempted == 1`, `runtime.result == 0`, the expected runtime stage,
and `cleanup_result == 0`. Runtime stages are ARM disable1, SOCRAM reset2,
RAM sizing3, prepared4, token invalidation5, firmware6, NVRAM7, token8 and
complete verified transfer9. `runtime.firmware_verified` and
`runtime.nvram_verified` count completely read-back bytes, not transmitted
bytes. Preparation success ends at stage4; download success ends at9.

The ordinary native worker still calls `leo_wifi_probe`; its existing numeric
and folder gates are unchanged. Parent owns explicit RUN42 Wi-Fi gating and
can replace that one call with `leo_wifi_prepare_probe(&io, &r)` in its chosen
variant. Download integration requires the authenticated external payload and
`leo_wifi_download_probe(&io, &payload, &r)`. Normal UI/photo kernels need not
select either API. No new command-line flag or implicit opt-in was added here.

## Bounded hardware semantics

Private runtime capabilities select only the discovered ARM/SOCRAM bases and
control offsets `f98/f9c/f90/ff8`, with SOCRAM coreinfo at0. Only `f98/f9c/f90`
can be written; no generic external backplane-address API exists. RAM becomes
accessible only after fresh sizing and stable held-reset/up checks. F1
incrementing byte-mode transfers remain aligned, capped by the actual F1
maximum and508bytes, and never cross a32KiB window. An acknowledged window
is cached only within this owned probe and invalidated after an error.

Sonics disable/reset follows pinned Linux `sbutils.c:748-854` register facts.
Target and initiator busy waits stop after100reads or100ms and fail before
proceeding to the next core. The preparation phase has a5s monotonic deadline;
the complete prepare/download phase has a120s deadline and65536-CMD53 ceiling.
Every command/data wait also has the existing one-second and poll-count bounds.
A stalled clock therefore cannot make a wait unbounded. Deadlines bound optional
runtime work, not the separate power-off cleanup; a lower-layer finite command
wait can extend the nominal phase deadline by its bounded in-flight operation.

Controller programming follows the existing native `leo_sdcc.c` PIO contract
and pinned `msm_sdcc.c:580-645,710-780`: byte count in DATACTRL, no DMA or
READ_PENDING, explicit FIFO readiness, DATAEND, exact count0, and empty TX
FIFO. Short, early-ended, excess-data, R5, FIFO and timeout failures stop. FIFO
stores do not use the register-programming50us settle. DATACTRL shutdown runs
outside the optional deadline; its first failure is retained independently in
`runtime.cleanup_result` and the overall first cleanup error. A failed rail-off
RPC remains an explicitly reported cleanup uncertainty, not a claim that the
rail is off.

Inventory observations and runtime observations remain separate. Original
core states and B0 RAM-known fields are not rewritten after reset. New
`BOOTWIFI V=4 PART=8` carries runtime stage/result, operation/write counts,
ARM/RAM states, raw RAM coreinfo, measured RAM, verified byte counts/token,
last backplane address/command/status and controller-stop error. Nine records
now fit the existing436-byte-per-record reserved logger, and append failure
still retries the complete state. Stage-A command/status and inventory
command/status retain their own meanings. Part0 says
`firmware=verified-in-reset` only after the complete verified transfer; this
means data in RAM, not firmware execution. Native `FirmwareLoaded` and
`NetworkConnected` remain false.

## Verification and remaining physical boundary

The RED phase observed functional assertion failures against a fail-closed
production API skeleton for preparation and download, before their respective
implementations. A later independent regression reproduced the real ARM
already-reset value1 and initially failed, catching an overly strict reject-bit
requirement; the corrected check accepts held reset without requiring reject.

`python3 -m unittest discover -s tools/wifi-tests -p 'test*.py'` executes31tests,
including20runtime tests against the actual production C under ASan/UBSan and
`-Darm=1`. Synthetic RAM/topology/MAC/firmware are explicitly test fixtures.
The238296-byte synthetic image matches the authenticated candidate's length,
traverses all required32KiB windows, and verifies firmware/NVRAM/padding/token.
Fault injection covers incomplete topology, target and initiator busy, reset
loss, R5 at preparation and sampled download boundaries, corrupted data/token,
short/early DATAEND, dirty TX FIFO, whole-phase deadline, stalled clock,
DATACTRL stop failure and independent rail-off failure. Default probe tests
prove zero core/RAM writes. Native worker/logger/parser tests still pass.
`python3 tools/wifi-tests/run.py` also passes the real proc_comm and original
SDIO ASan/UBSan fixtures. `sh tools/sdcc-sim/run.sh` and
`sh tools/leo-storage-tests/run.sh` pass their unchanged storage regressions.

Native RELEASE ARM compilation/linking with
`LEO_BUILD_LINK=/home/builder/.cache/xnu-hd2-wifi-runtime tools/build-leo.sh release`
passes. The dedicated build link does not switch the parent's ordinary build
link. Existing toolchain warnings remain. This is native compilation, not a
new hardware or QEMU result. Parent must cherry-pick/rebuild/package its full
RUN42 source composition and perform real phone validation.

Actual full nine-core inventory remains pending after the ancestor-link fix.
The handset's remaining three cores and measured SOCRAM size have never been
observed;294912bytes in tests is synthetic. On incomplete physical inventory,
preparation never begins and cleanup remains available.

Pinned Linux `htcleo_nand.c:1839-1869` obtains the factory MAC from the MTD/ECC
read at505*0x20000, bytes40..45. `board-htcleo-wifi-nvs.c` prepends this value to
its static table and also supplies static `otpimagesize`, `hwhdr` and `RAW1`
overrides. The pinned source tree has no host `bcmsrom.c`/`hndotp.c` mechanism
establishing a Leo unique address from chip OTP. Existing SDIO CIS identity
reads cannot establish a unique handset MAC. A firmware `cur_etheraddr` query
would require first booting firmware and is not evidence of factory identity
if supplied generic data. No NAND/raw-offset shortcut, placeholder, QEMU,
Bluetooth or locally administered address has been used.

Remaining work before usable Wi-Fi: acquire real complete topology/RAM and
same-handset authenticated MAC/calibration, verify compatible payload transfer
on hardware, then implement/validate ARM boot, HT availability, function2,
SDPCM/CDC response sequencing, interface integration and WPA association.
Opaque firmware may have autonomous RF behavior, so absence of a host WLC_UP
command is not a reason to boot it before valid board/MAC inputs. This change
implements the bounded native core/RAM/transfer prerequisite; it does not
claim network connectivity.
