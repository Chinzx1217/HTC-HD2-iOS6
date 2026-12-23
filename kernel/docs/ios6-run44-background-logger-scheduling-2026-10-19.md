# RUN44: background SD logger scheduling correction

The SD observation worker inherited kernel fixed priority 81. On this single-CPU
board it therefore ran ahead of ready UI threads for an entire synchronous
observation batch. Its thread now starts through the existing
kernel_thread_start_priority API at BASEPRI_DEFAULT (31).

This corrects a reproduced priority-ordering defect. It does not establish that
every reported Home freeze came from the logger, or that phone stutter is fixed.

## Evidence and API

The first valid RUN43 phone session has 5269 successful direct frames and zero
PPP timeouts. Its final-path maximum is 267.67ms, including DMAwait 256.87ms.
The completed-only phase counters do not separate hardware completion latency
from a caller descheduled while waiting.

The same phone log contains a synchronous M102 observation batch whose records
span roughly 140ms. observe() appends these sectors sequentially, without an
explicit sleep inside that batch. This is evidence of an expensive observer,
not a timestamp correlation with the maximum DMAwait.

A read-only snapshot of already-paused native guest185 verified these priorities:

| Thread | Scheduling mode | Current/base priority |
| --- | --- | --- |
| backboardd candidate TID123 | fixed | 63/63 |
| backboardd candidate TID150 | fixed | 54/54 |
| SpringBoard main TID129 | fixed | 47/47 |
| seven IOWorkLoops | fixed | 81/81 |
| kernel task default | fixed for newly created kernel threads | 81 |
| pageout I/O TID65 | fixed | 92/92 |

Snapshot:
private-reference/analysis/ios6-run44-frame-latency-20261019/probe185-paused-priorities.json.
Offsets came from RELEASE thread.o and kern_proc.o DWARF; every traversed thread's
owner task was checked. QMP status remained paused before and after. No resume,
detach, breakpoint or guest write was issued.

The first native compile exposed an IOKit visibility boundary: kern/thread.h
exports scheduler constants and kernel_thread_start_priority only under
MACH_KERNEL_PRIVATE, which IOKit does not enable. IOS6LeoBackgroundThread.h now
includes the public thread types and supplies the exact extern C private API
signature. Its port constant IOS6_LEO_BACKGROUND_THREAD_PRIORITY=31 is pinned to
native BASEPRI_DEFAULT by a compile-time assertion in the host test. The test
then hides that private macro before compiling the actual driver start method.

thread.c implements kernel_thread_start using priority -1, which inherits
kernel_task priority. Explicit31 survives the normal priority bounds; the worker
remains fixed priority. No private-kernel build flag is enabled for IOKit.

Display presentation is synchronous in the IOUserClient caller. Its IOSleep(1)
normally blocks through assert_wait_deadline/thread_block on ARM:
ml_delay_should_spin returns FALSE. There is no dedicated render-worker priority
to adjust.

## Scope and invariants

This note covers the logger correction in IOS7LeoSDLogger.cpp and its shared
IOS6LeoBackgroundThread.h ABI boundary. The parent integration also uses that
same priority31 declaration for its separately reviewed Wi-Fi worker correction.

Only IOS7LeoSDLogger::start changes scheduling in the logger. The worker performs background
preparation and SD observation; interrupt-side log producers use a bounded,
try-only RAM spool and never wait for the worker.

SD capability ownership, sequential sector numbering, readback, quotas, record
ordering and retained service/thread references are unchanged. Native IOLock
mutexes retain their existing priority inheritance when a higher-priority thread
actually waits for a lock. Other workers, display/PPP pauses, timeouts, real DONE
fences, source-consumed release and double-buffer ownership are unchanged.

## Verification and remaining checks

test_sdlogger_scheduling.py compiles the actual logger start method, both native
kernel thread-start wrappers, and XNU run_queue_enqueue/run_queue_dequeue with
native queue operations. With captured UI priorities 63 and 47, the unchanged
worker81 was selected first: the required RED failure. After the API change,
render63 and foreground47 are selected before the observer. Allocation failure,
reference balancing, denied media open and invalid provider paths also pass
under ASan/UBSan.

The first full abort-diag run exposed an existing extraction error in
test_graphics_rejection_logger.py: its method slice also included observeBootArgs.
The fixture boundary now ends before that method; production observation logic
was not changed.

After that fixture repair, the full abort-diag suite passed 63/63 tests in
16.671s. The subsequent public-header visibility regression passed its focused
ASan/UBSan run with the real shared header. git diff --check also passed.
Independent review found no remaining source/header/focused-test issues after
the visibility correction; its stale-documentation finding was corrected.

The parent task owns the final native build and new guest regression. Check the
new logger's actual base/current priority, Home/Spotlight scrolling, input and
Power/wake while observation writes occur, and normal log progress. On the HD2,
compare responsiveness through timed observation milestones and inspect failures,
late retirement and direct/CPU frame counts. No phone improvement is claimed
before that test.
