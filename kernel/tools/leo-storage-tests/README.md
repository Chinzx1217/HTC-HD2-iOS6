# Leo immutable base read cache regression

Run `tools/leo-storage-tests/run.sh` from any directory with host Clang available.
It compiles the production cache header and real `leo_cow.c` with strict warnings,
AddressSanitizer and UndefinedBehaviorSanitizer. Artifacts remain in a unique
temporary directory printed by the runner.

Run22 connects the existing optional 64-sector LRU cache to contiguous base reads.
Each call delivers either the cached prefix (after validating media) or the
uncached prefix ending before the next cached sector. A successful card request
populates the cache; failed/short requests publish nothing. The root-file loop
still bounds requests by the physical extent, 128-sector bulk buffer, remaining
caller demand, and the next COW overlay page. COW page reads retain precedence.
There is no prefetch, bus/protocol change, SD write, new runtime allocation, or
increase in cache size. When allocation guards reject the optional cache, the
existing bulk read path remains available.

Regressions cover repeated eight-sector reads, mixed cached/uncached ranges,
scalar reuse of bulk data, backend failure, invalid ranges, media invalidation,
64-slot eviction, clock rollover, and a real COW write/read over bulk-cached base
data. The repeated eight-sector fixture requires one backend request total;
the direct bulk-read baseline failed that assertion before implementation.
The media-error fixture also failed against the original cache, which retained
old entries after media validation failed.

`hits` and `misses` count cache-served and backend-requested sectors; `base_reads`
counts backend requests, including failed requests. Bulk I/O counters now count
actual successful backend bulk reads rather than cache-served prefixes.

These host tests do not instantiate IOKit, measure HD2 latency, or establish SD
hardware reliability. The root kernel build and device boot remain separate
integration checks. A sequential scan larger than 64 sectors can evict earlier
sectors; this cache is bounded and does not promise repeated large-read hits.

## Sparse COW demand reads (RUN53 candidate)

The runner also compiles `leo_cow.c` and `fat_locator.c`, and verbatim methods
from `IOS7LeoHFSFile.cpp`, using a host boundary for physical I/O, descriptors,
completion, locking and logging. Thirteen cases cover poisoned arena storage,
all eight sector positions, full/cross-page writes, colliding hash entries,
capacity rollback, on-demand errors/retry, cache eviction/invalidation, the
actual bulk-run guard, and 0/511-byte descriptor copies before/after successful
writes (also overwriting previously valid sectors), mixed existing/new pages,
and a deferred base error after a completed written-sector prefix. Assertions use literal
base/payload bytes and exact completion/error counts.

Page reservations perform no base I/O; written sectors alone become valid.
Unwritten sectors continue through the base cache on demand. `overlay()` is
page-granular: changing it to sector-granular would let bulk runs bypass dirty
sectors, and the real-loop fixture catches that regression. Base errors now
surface when the original bytes are actually requested. The wrapper retains
its existing fault latch and partial completion semantics. Allocated but clean
reservations following descriptor failure remain reserved, as before.

`file_overlay_sectors` counts sectors routed through reserved pages, including
base fallback; it is not an arena-hit counter. No new persistence is added.
The measured improvement is eight avoided base-sector calls per new page on
the write path, not a measured phone latency or FPS increase. Sparse pages can
still require scalar fallback reads later.
