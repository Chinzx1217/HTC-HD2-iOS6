# Owned native Wi-Fi transport session

The explicit `leo_wifi_session_open` API performs the verified download and
firmware queries, then retains the same live SDIO ownership until
`leo_wifi_session_close`. The ordinary diagnostic worker remains unchanged.
This is an execution backend, not a connection claim: association, supplicant
qualification and network-adapter integration are separate work.

The caller allocates zeroed eight-byte-aligned `leo_wifi_session_size()` storage
and keeps it and the firmware inputs alive through close. The session copies
the I/O vtable. Open failures automatically shut down; competing probes and
sessions fail with -21 before hardware I/O. Successful open exclusively owns
the radio lease. Close first quiesces queues, attempts F2/mask/clock cleanup and
independent controller/GPIO/power cleanup, then releases the lease. Close is
idempotent. Transport/protocol failures poison the session; the owner must
close promptly and must not reuse a poisoned transport.

`ready`, `enable`, `enqueue`, `receive` and `snapshot` perform no hardware I/O.
The four-entry TX ring copies Ethernet frames14..1514 bytes; full returns1,
accepted returns0, invalid/unavailable returns negative. Poll sends actual
SDPCM channel2/BDC v1 frames and receives bounded copies into the four-entry RX
ring; overflow drops rather than overwrites. Small receive capacity preserves
the queued frame. Disable synchronously flushes both rings.

`poll` accepts at most8 frames and at most1 second per call. Generic `ioctl`
executes real CDC GET/SET, maximum1500 bytes and2 seconds. Controls can receive
interleaved Ethernet/events. Request IDs, frame sequence, protocol, status,
credit and lengths are checked. Firmware CDC errors are reported as -19 with
raw status and do not poison transport; malformed protocol, transfer faults
and deadlines do. Per-call transfer budgets reset while cumulative evidence
remains available. An idle session is not subject to the initial boot deadline.

The owner serializes all backend access with one external mutex. Adapter
output must only try-lock and call enqueue: no blocking SDIO in outputPacket.
The worker polls and drains copied RX/stats under its lock, unlocks, then calls
adapter receive/link/tx-ready functions. No adapter callback occurs inside
this backend. Drain callbacks before disabling/stopping the adapter. Raw
Broadcom LINK events are separately observed; link_up remains false until an
association layer verifies the configured security state.

Initial inventory/download/boot reports remain immutable while live wire
command/status, queue counts, fault and cleanup evidence live in session
stats. Never relabel the configured LAA as factory identity.

Fourteen new ASan/UBSan fixture cases exercise the actual production C,
including no-I/O enqueue/backpressure, real BDC framing, CDC SET/GET, RX
capacity/overflow, ownership exclusion, failed-open cleanup, poisoned F2,
50,000 polls beyond15 seconds, malformed BDC, immutable evidence and raw LINK
without a connectivity claim. Fixtures use synthetic controller/firmware
responses and do not establish handset association or Internet access.
