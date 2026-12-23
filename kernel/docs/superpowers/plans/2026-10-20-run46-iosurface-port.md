# RUN46 — native iOS6 IOSurface capability transfer

Continue on codex-run45-ui-wifi-audio after checkpoint72e87001. Preserve RUN44,
RUN45 and physical SD, no upload/GPU/signature changes. User authorizes autonomous
implementation and full builds; no approval checkpoint needed.

## Evidence

TRACE-ANIMATION-201-SURFACE-EXPORT.json records IOSurfaceClientCreateMachPort
for snapshot surface31 returning port0; the native error register contains
e00002c2. Native IOSurface.framework opens IOCoreSurfaceRoot with type=surfaceID;
IOSurfaceRoot::newUserClient currently rejects all nonzero types. Native import
calls the exported connection's selector0, no input, structureOutput0x548. It
maps into the receiving task, not the task that originally exported the port.
Existing native snapshot is a complete Settings image614400B; its model layer
has correct contents and320x480 bounds. This is a concrete missing capability
transfer. It is not yet proof that every UI freeze has this cause.

## Design and invariants

Implement a bounded capability user client for existing IOSurfaces, with a real
reference to the backing while the port exists. Only a task already holding a
surface mapping may export that surface. The port conveys access; do not expose
arbitrary memory, fake success or disable admission globally. Import into the
current requesting task's ordinary IOSurface client so the native object release
path owns/drops the mapping correctly. Repeated import must preserve the native
cache-hit convention (zero mapping addresses plus surfaceID). Reject malformed,
closed, missing, ambiguous and overflow cases; unwind all failure paths. Resolve
client registry/lifetime/lock order explicitly. Preserve active scanout leases.
No new on-disk binary patch should be needed.

## Steps

1. Write meaningful tests against extracted actual driver methods; record RED on
   existing rejection and import path. Test mapping in recipient task, lease
   retention after producer release, import cache hit, access denial, overflow,
   close/free/failure cleanup and lock ordering. Include sanitizer execution.
2. Implement the smallest correct kernel change, preserving mixed source line
   endings. Independent review and full related surface/scanout regression suite.
3. Native build with existing toolchain, binding/relocation checks and MAGLDR
   validation. New isolated QEMU instance using unchanged rootfs and no personal
   CFG. Verify nonzero exported capability, real recipient lookup and image
   content; compare animation frames in the same exit. Home, Photos/screenshots,
   power/wake/touch must remain functional. Debugger timings are not hardwareFPS.
4. Package full RUN46 in a new delivery directory; preserve RUN45 and originals.
   Check archive CRC and boot-file SHA256. Report hardware verification pending
   and keep audio status honest. No diagnostic-only image delivery.
