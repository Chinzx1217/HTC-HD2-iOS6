# Run15 hardware result and run16 diagnostic

The complete hardware log is preserved in
`private-reference/analysis/boot-20261013-run15-hardware/BOOTLOG8.BIN`, with
its decoded text and the supplied photo. At 122.25/122.59/122.93 seconds
backboardd reads the audited original SpringBoard hash, signed entitlement
size (ERANGE34 is the expected size probe), then the hash again. At125.18
seconds it sends SpringBoard22 release message6003001. The check-in repair
therefore runs successfully on the phone.

SpringBoard then sends three Mach118 syslog requests and exits with SIGABRT6
at130.28 seconds. Subsequent SpringBoard processes repeat this pattern.
This is a user-process restart loop, with the kernel still running. No
lockscreen or rendered first frame is proven. There is no PSYNCH misuse
diagnostic or CODESIGNING INVALID PAGE report in the captured log; neither
absence proves a general subsystem works.

Run16 retains run15's backboardd and rootfs unchanged and adds diagnostics:

- Before Mach descriptor copyin, capture at most12 SpringBoard Mach118
  requests, each limited to1536 payload bytes. Accept only a bounded32-bit
  single OOL descriptor. Copy failures are recorded without affecting IPC.
  Text is sanitized and emitted in192-byte chunks.
- Before signal locking, record at most6 SIGABRT requests targeting
  SpringBoard. Label the saved registers and up to10 frames as the sender's
  context. Existing caller locks suppress frame/image reads. Resident-only
  reads capture executable base and cache slide for later symbolization.
- A fresh logger nonce distinguishes run16 from the saved run15 trial.

No signal, code-signing decision, entitlement result, system service or binary
behavior is bypassed. The exact assertion/abort cause remains unknown until
run16 hardware logs are returned; this is an evidence-gathering build.

Pre-run16 source/kernel originals are retained under
`private-reference/analysis/boot-20261013-run16-abort/originals`. The run15
package and hardware log are preserved separately. The ASL test compiles the
actual diagnostic function and exercises short messages, wrong descriptor
counts/types, wrong sender,64-bit tasks, wrapping addresses, copy failures,
1536-byte truncation, sanitization and the12-sample limit.

Hardware test: select `XNU6R16` in MAGLDR's AD SD Dir, then Boot AD SD.
Wait three minutes, photograph the last screen and preserve the entire
`IOS7/BOOTLOG8.BIN`. A loop is expected if the underlying assertion remains;
the diagnostic is intended to expose its message and call chain.
