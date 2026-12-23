# HD2 audio transport primitives (RUN45)

These are real C protocol implementations tested on the host. They are not a
working sound driver and are deliberately absent from `xnu/iokit/conf/files.arm`.
The audio path in the RUN45 Wi-Fi candidate remains the preserved RUN44 path. No rootfs, daemon, signature or card change is
required to run these tests.

Run from the worktree:

```
python3 -m unittest discover -s tools/leo-audio-tests -p 'test_*.py' -v
```

Requirements: Python3, clang, macOS dynamic-library loader, and the already
preserved private 1MiB QEMU `images/smem.bin` fixture selected in test_smem.py.
The fixture is pinned to SHA256
`abe1d01486ff53292929e5a8bd047466cd4d87d7ea70a1a64dd8b0365112f160`;
it is not shipped here. Its AMSS string is historical metadata, not evidence of
the current phone firmware. DAL tests need no private binary fixture.

`leo_audio_smem` parses an immutable complete snapshot, validates selected TOC
ranges inside the initialized heap, distinguishes APPS_DSP and APPS_MODEM channel
names, and returns offsets rather than pointers. It never allocates or writes
remote memory. It cannot establish that a live channel is ready.

`leo_audio_dal` builds the original little-endian ATTACH/DDI frames and processes
bounded replies. For AudioQdsp use named `attach_ex` with bytes `AudioQdsp` and
length9, device0x02000028. ACDB/ADIE use unnamed ATTACH. The service_name field
remains zero exactly as in the pinned source. Caller owns serialization, input
assembly, transport, token allocation and monotonic deadlines. Decoder returns
PENDING with consumed0 for incomplete input; it consumes only the first complete
frame in coalesced input. It never casts firmware tokens to pointers.

There is no wire request sequence. A timed-out/failed client must not reconnect;
its opaque local token must never be reused while stale responses are possible.
There is no automatic retry. A completed DDI returns raw bytes, not a statement
that the remote operation succeeded. An ATTACH success only supplies a handle.

This initial synchronous subset requires zero priority/async header bits and
matching echoed DDI/prototype fields. Linux constructs zero-bit requests and the
QEMU model echoes selectors; current real AMSS response behavior is unproven.
Messages with msgid0xc0 are decoded but ignored by the transaction core. A future
transport must route genuine async events through a separate length/session/
status/buffer-ownership validator; it must not discard them or synthesize OPEN
or BUF_DONE. Partial SMD writes, channel reset, DETACH, SMSM bootstrap, RPC router,
DMA lifetime/cache policy and stream stop are not implemented by these cores.

Acceptance evidence is outside Git under
`private-reference/analysis/ios6-run45-audio-20261019`. The suite runs actual C
with strict warnings. SMEM also runs ASan/UBSan against bounded allocations and
2048 mutations; dal_sanitizer.c exercises 20000 malformed/unaligned frames.
Neither host sanitizer nor QEMU playback certifies physical HTC audio.

## SMD whole-frame transport increment

`leo_audio_smd` now implements nonblocking I/O over **already-open** DAL stream
rings via an injected register/buffer adapter. It reserves an entire frame before
TX, preserves the empty FIFO byte, handles wrapping for payload and header, and
commits only complete RX frames fitting the caller buffer. It publishes ordered
index → flag → doorbell, and rechecks the peer before publication. A reset or
invalid index poisons the channel instance. Production supplies no adapter yet:
these functions perform I/O only when called with an explicit adapter.

This is not SMSM/channel initialization or reset-epoch tracking. A reset followed
by reopen entirely between state reads cannot be detected by this layer. There
are no polling loops or automatic retries; a future driver must enforce the DAL
deadline and restart policy above this API. RPCCALL packet channels are excluded.
The rootfs, mediaserverd, analog paths and shipped kernel remain unchanged.

The complete suite currently has45 tests (13 DAL+13 SMD+19 SMEM). SMD tests run
actual C with ASan/UBSan; the only test adapter is bounded RAM. The composed
ATTACH roundtrip uses an explicit byte fixture, not real firmware replies.
Independent review exposed an ordering coverage gap: a flag-before-index mutant
previously passed. Strengthened copy/fence/index/flag/kick assertions now detect
that mutant, and the unchanged correct core passes. This demonstrates regression
detection, not actual ARM memory/device ordering on a phone.


## Native observation boundary (not activated)

`leo_audio_native_transport` accepts two caller-owned 1 MiB scratch buffers and
read-only copy/fence callbacks. It observes validated SMEM and N_WAY SMSM metadata;
it neither maps physical memory nor opens, writes, acknowledges or kicks SMD.
Two matching observations do not prove readiness or an uninterrupted firmware
epoch. Reset/reopen ABA between reads remains invisible. A future mapping owner
must provide lifetime ownership, serialization, actual ARM barriers and reset/IRQ
handling before any writable transport can be connected.

The watch latches observed reset, I/O failure, incompatible metadata or a changed
owner (including an invalid replacement span or NULL callbacks). Restoring an
old owner does not resume reads. Safe disjoint output is cleared on failure;
invalid pointer arithmetic or aliasing returns without touching any region.
This assumes caller-owned valid C objects, not arbitrary mapped-address validation.
No raw SMEM bytes are logged.

The full suite has 67 tests: 45 existing core tests and 22 observer tests, including
ASan/UBSan, strict host warnings, actual ARMv7 freestanding compilation, and exact
fence/copy ordering. Review regressions first failed against the previous observer;
a missing-fence mutant is also detected. All audio files remain excluded from
`xnu/iokit/conf/files.arm`; the active kernel, rootfs and SD are unchanged.
