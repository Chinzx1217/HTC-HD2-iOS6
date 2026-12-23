# IOSurface VM-reserve regression

Run `python3 -m unittest discover -s tools/leo-surface-memory-tests` on a host with a C++ compiler and ASan/UBSan.

The test extracts the real production admission function and includes its actual reserve helper. It reproduces RUN38's recorded 320x460 snapshot rejection with 12346 free pages, managed242221056 bytes, reserved100 and target576. The former additional managed/4 free-page floor rejects this small allocation; the new driver-local guard retains the real VM reserves, half-surplus rule and managed/8 heap cap. Exact byte/page rounding, heap cap, overflow and exhausted reserve boundaries are covered. It does not alter VM policy or guarantee allocation under concurrent pressure; normal descriptor/map errors and postallocation checks still apply.

A runtime Home-return abort was observed immediately after NoMemory, but its exact exception/animation-state relationship requires runtime confirmation; host arithmetic alone does not prove the entire user-visible symptom fixed.

## Native iOS6 IOSurface capability transfer

`test_surface_port.py` extracts the actual root/ordinary/capability client methods
and the actual XNU `iokit_make_connect_port` conversion. Its fixture substitutes
unavailable IOKit boundaries, not the tested export/import/lifetime behavior.
24 scenarios cover access, current recipient task, cache hit, backing pin,
allocation/mapping failures, registry capacity/ambiguity, close/clientDied/stop,
Mach allocation failure and concurrent reference transitions under ASan/UBSan.
The original type=surfaceID rejection and two lifecycle defects first failed in
RED runs. Native execution is separately required; host mocks cannot establish
Mach right delivery, sandbox admission or a visible animation on an HTC.
