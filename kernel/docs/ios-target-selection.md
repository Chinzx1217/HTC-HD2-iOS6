# iOS target selection for the HTC HD2 (QSD8250_LEO)

Status: **decided — iOS 6.1.6 (10B500), iPhone 3GS (iPhone2,1 / S5L8920X) armv7 userland.**
Branch: `ios6-target`. Date: 2026-10-06.

This document records *why*. Every kernel claim below is backed by a file in this tree
or a commit in the upstream history; checks that still require Apple binaries (which are
not and will not be in this repository) are listed explicitly as open gates.

---

## 1. What kernel is actually in this repository?

### 1.1 Lineage

| Layer | Source | Evidence |
|---|---|---|
| Apple base | xnu-2050.x (OS X 10.8 "Mountain Lion", Darwin 12) | §1.2 fingerprints |
| darwin-on-arm port | winocm, imported 2013-08-13 | upstream `git log` root: `winocm … Initial commit`, `rms … Initial kernel import` |
| HTC-Leo-Revival-Project | Lumia 930 (2018) + `hd2bringup` (2024-04-28) | upstream `upstream/hd2bringup` = `d5c85d9` |
| xnu-hd2 | single squashed commit `1d512b4` (Garysss123, 2026-10-04) | `LICENSE-NOTICE.md` names `d5c85d9` as base |

### 1.2 XNU generation fingerprint

Files whose presence/absence brackets the Apple release:

| Marker | Introduced in | Present here? |
|---|---|---|
| `bsd/net/pktsched/`, `bsd/net/classq/` | xnu-2050 (10.8) | **yes** |
| `libkern/kxld/kxld_srcversion.c` | xnu-2050 | **yes** |
| `_kernelrpc_mach_vm_*_trap` in `osfmk/kern/syscall_sw.c` (traps 10–23) | xnu-2050 / iOS 6 generation | **yes** (native, not a shim) |
| `bsd/kern/process_policy.c`, `osfmk/kern/ledger.c`, `bsd/kern/kern_memorystatus.c` | ≤ 2050 | yes |
| `osfmk/vm/vm_compressor.c` | xnu-2422 (10.9) / 2423 (iOS 7) | **no** |
| `osfmk/kern/telemetry.c`, `osfmk/kern/btlog.c` | xnu-2422 | **no** |
| `bsd/kern/kern_cs.c`, `bsd/kern/kern_overrides.c` | xnu-2422 | **no** |
| `bsd/netinet/mptcp.c`, `bsd/net/necp.c`, `osfmk/kern/waitq.c` | 2422 / 2782+ | **no** |

`bsd/kern/syscalls.master` ends at **439 `kas_info`**. xnu-2422/2423 add 441–444
(`guarded_open_np`, `guarded_close_np`, `guarded_kqueue_np`, `change_fdguard_np`) and more —
none exist natively here.

**Conclusion: the base is xnu-2050.x.** It is *not* derived from xnu-2422/2423 (iOS 7).

### 1.3 Why `config/MasterVersion` says 13.0.0

`xnu/config/MasterVersion` line 1 is `13.0.0`, followed by this comment from winocm:

> "iPhoneOS likes to bump its versions up by one?"

OS X 10.8 / xnu-2050 is Darwin **12**. iOS 6 / xnu-2107 is Darwin **13**. Apple developed
xnu-2107 (embedded) alongside xnu-2050 (desktop). winocm changed the Darwin major to 13 on
purpose so that `uname`, `kern.osrelease` and the version checks in iOS userland see the
same Darwin generation as **iOS 6**. That makes 13.0.0 a deliberate match for iOS 6, not
a sign of an iOS 7 kernel. iOS 7 would report Darwin 14.0.0.

### 1.4 What the "IOS7" files are

Comparing against `HTC-Leo-Revival-Project/xnu@d5c85d9` (ignoring CRLF and the one-line
publication banner added to roughly 2,250 files) leaves 58 added files and 86 modified files with
real changes. They fall into four groups:

| Group | Files (representative) | Nature |
|---|---|---|
| HD2 board support | `pexpert/arm/pe_qsd8250_leo.c` (+1197 lines), `leo_qsd8250_timer.c`, `leo_scanout.h`, `osfmk/arm/locore.s` (SMI/MDP identity maps) | Genuine Leo bring-up |
| HD2 drivers | `IOS7LeoSDCC2.cpp`, `leo_sdcc.c`, `fat_locator.c`, `IOS7LeoHFSFile.cpp`, `IOS7LeoDisplay.cpp`, `IOS7LeoHIDTouch.cpp`, `leo_touch_transport.c`, `leo_cow.c` | Drivers. **Only SDCC2 (read-only), HFS-file and the FAT locator are built**; display, touch and COW are present but not in `iokit/conf/files.arm` ("entry-only image") |
| iOS 7 userland ABI shims | `osfmk/arm/ios7_compat.h`, edits to `syscall_sw.c` (traps 15/24/25/41/42), `mach_kernelrpc.c`, `unix_syscalls.c` (syscall 443), `vm_map.c`, `vm_user.c`, `kern_exec.c`, `ipc_kobject.c`, `vm_shared_region.c`, `status.c` | Adds the xnu-2423 traps and syscalls that iOS 7's libsystem_kernel calls on top of the 2050 kernel. **On LEO they are hard-wired on** (`ios7_compat_vmabi_enabled()` returns 1). On ARMPBA8 they are behind boot-arg `ios7lab_vmabi=1` |
| Diagnostics / lab | `ios7lab_fault_witness.c` (SpringBoard fault capture), `IOS7LeoSDLogger.cpp`, `leo_log_*`, `leo_user_frontier.h`, `IOS7Lab*` (RealView PBA8 lab) | Debug instrumentation from an iOS 7 bring-up attempt |

The `IOS7*` names describe the userland that a later experiment tried to run. They say
nothing about the kernel generation, which is 2050 (§1.2).

### 1.5 Pieces missing from the publication

- `pexpert/pexpert/arm/leo_entry.h` and `leo_handoff.h` are exported by
  `pexpert/pexpert/arm/Makefile` and included by `pe_qsd8250_leo.c` and `arm_init.c`, but
  are not in the tree or in `SOURCE-MANIFEST.sha256`.
- The cLK → XNU loader stub that fills the 128-byte `ios7lab_leo_handoff` and `boot_args`
  from ATAGs is not included.
- The toolchain, boot images and root filesystems are excluded by design (README).

These have to be reconstructed. That work is tracked in `docs/leo-build-notes.md`.

---

## 2. Candidate comparison

Reference hardware for all three is the iPhone 3GS: S5L8920X, Cortex-A8 at 600 MHz, 256 MB
RAM, PowerVR SGX535. It is the only Apple ARMv7 device that officially runs 4.3.5, 5.1.1
**and** 6.1.6. HTC HD2: QSD8250 Scorpion at 1 GHz (ARMv7-A, VFPv3, NEON), 448 MB RAM,
Adreno 200, 480x800.

| | **iOS 6.1.6 (10B500)** | iOS 5.1.1 (9B206) | iOS 4.3.5 (8L1) |
|---|---|---|---|
| Reference Apple device | iPhone 3GS (iPhone2,1) | iPhone 3GS | iPhone 3GS |
| CPU ISA | ARMv7 (armv7 slice of the shared cache) | ARMv7 | ARMv7 (plus armv6 legacy in some binaries) |
| XNU generation | xnu-2107.7.55 (sibling of 2050) | xnu-1878.11.10 (sibling of 1699, 10.7) | xnu-1735.46 |
| Darwin generation | 13.0.0 | 11.0.0 | 11.0.0 |
| RAM reference | 256 MB (3GS), so about 190 MB of headroom on the HD2 | 256 MB | 256 MB |
| Kernel compatibility with this tree | **High.** Same Darwin number already reported, native `_kernelrpc` traps, same 2050-era IPC, VM and pthread (psynch) kernel interfaces. Needs the 64-bit `mach_vm` wire adapters that already exist (§4); the iOS 7-only behaviour should be split off | Medium. Must relabel to Darwin 11, and all 2050-era interface changes (`_kernelrpc` traps, shared-region slide, `proc_info` flavors, IOKit user-client changes) must be checked backward. The shims and diagnostics in this tree were never exercised against it | Low–medium. Two Apple generations back (1735). Older launchd/notifyd/IOKit expectations and an older commpage layout |
| Likely userland compatibility | Best. The libsystem_kernel syscall and trap set should match 2050/2107. **Gate G1** (below) confirms it against the real binaries | Probably works for the BSD layer. Mach and IOKit paths need checking one by one | Weakest. Most divergent from the kernel |
| Estimated porting difficulty | Hard (graphics, §3), lowest of the three | Harder: the same graphics problem plus backward ABI work | Hardest for kernel ABI, and no gain in graphics |
| Expected performance on HD2 | Acceptable. CPU is about 1.6× the 3GS; memory roughly 1.75× the reference. CPU compositing at 480x800 is the bottleneck | Slightly lighter (no `backboardd`; SpringBoard renders in-process), but the memory saving does not matter with 448 MB | Lightest userland, but no kernel advantage |
| Major blockers | (1) No PowerVR SGX: CoreAnimation needs a GL path (§3). (2) 3GS userland assumes 320x480@1x; the HD2 panel is 480x800 (scaling or letterbox policy needed). (3) Missing loader and headers (§1.5). (4) SD writes not implemented | Same as 6.1.6, plus Darwin relabel and backward ABI audit | Same as 6.1.6, plus the largest ABI distance |

### 2.1 Decision

**iOS 6.1.6 with iPhone 3GS armv7 userland.**

- It is the only candidate whose Darwin and XNU generation matches the kernel already in this
  tree (§1.2–1.3). That is the largest single stability factor: every syscall, Mach trap,
  IPC message and VM interface that userland uses was designed for this kernel family.
- Its remaining ABI gap (64-bit `mach_vm` wire types, §4) is shared with iOS 5.1.1 and is
  already largely bridged by existing, exercised adapters.
- iOS 5.1.1's main advantage (no `backboardd`, lower RAM) is not needed on a 448 MB device,
  and it would make the kernel ABI story worse.
- iOS 4.3.5 has no technical advantage that offsets the generation gap.

### 2.2 When to fall back to iOS 5.1.1

Re-evaluate only if one of these is proven:

1. Gate G1 fails because of something structural that cannot be added cleanly to a
   2050 kernel (e.g., iOS 6 libsystem_kernel needs a 2107-only Mach interface that the
   2050 VM cannot provide).
2. Gate G3 shows that iOS 6's `backboardd`/CoreAnimation render server cannot run without GPU
   acceleration, **and** iOS 5's in-process SpringBoard renderer can.

---

## 3. The top risk: graphics without PowerVR

On all three candidates, UIKit and SpringBoard composite through QuartzCore on top of
OpenGL ES. That uses the IMG SGX535 kernel driver (IOAccelerator family) and its userland
GL driver bundle. The HD2 has an Adreno 200 instead, with no Apple driver. Whether QuartzCore
on device has a usable non-GL (software) render path has **not been verified**. A
first usable build may therefore need one of:

- (a) A QuartzCore software path, if one exists in the 6.1.6 binaries (to be checked).
- (b) A minimal software OpenGL ES 1.1/2.0 implementation behind the IOKit and EAGL
  interfaces QuartzCore expects.
- (c) An Adreno 200 driver, which is the long-term option.

The policy is that software rendering is acceptable at first, but SpringBoard must actually
render. A copied framebuffer does not count. This is the gate on the SpringBoard milestone
and it is tracked as **G3**.

---

## 4. Kernel consequences of the decision

1. Keep `MasterVersion` at 13.0.0 (iOS 6 identity).
2. **Correction after the shim audit (2026-10-06): the "iOS 7" adapters are not
   purely iOS 7.** A full audit of every `IOS7_COMPAT_PLATFORM` block and of the
   LEO-only changes found two kinds of change mixed under one predicate
   (`ios7_compat_vmabi_enabled()`):
   - **64-bit `mach_vm_*` wire ABI.** This includes trap 10 (`_kernelrpc_mach_vm_allocate_trap`,
     always 5-word / 64-bit on LEO), the MIG rewrites in `ipc_kobject.c`
     (msg ids 4811, 4813, 3228, 3229, 2865), and the 64-bit
     `shared_region_check_np` / 32-byte mapping layout in `vm_unix.c`.
     - The stock xnu-2050 trap table already declares trap 10 as `munge_wwlw`
       (64-bit size).
     - winocm's `osfmk/mach/arm/vm_types.h`, however, forces 32-bit
       `mach_vm_*` types ("We target iOS 4.3 for compatibility", with the
       `< __IPHONE_5_0` test commented out).
     - iOS 5+ userland, **including iOS 6.1.6**, therefore most likely needs
       these adapters too.
   - **iOS 7-only behaviour:** shared-region base 0x2C000000, user stack
     0x2BE00000, PIDs 2–9 skipped, `PSPA_IMP_WATCHPORTS`, `guarded_kqueue_np`
     (443), extra psynch argument words, a 2 MB code-signature blob limit, and
     remap returning the data address.
3. **Current setting:** LEO defaults to the adapters **on**, which is the
   configuration the previous bring-up exercised. Boot-arg `ios7lab_vmabi=0`
   selects the stock 2050 paths, so both can be A/B tested without rebuilding.
4. **Required follow-up (gate G1):** split the predicate in two, a 64-bit VM
   wire ABI (on for iOS 6) and iOS 7 behaviour (off for iOS 6), using
   disassembly of iOS 6.1.6 `libsystem_kernel` (`mach_vm_allocate`,
   `mach_vm_deallocate`, `mach_vm_protect` trap stubs and MIG message layouts)
   and `dyld` (`shared_region_*`).
   - Traps 12 and 14 (deallocate, protect) still use 32-bit types and have
     **no** 64-bit adapter.
   - If iOS 6 passes 64-bit arguments there, the arguments are misread. That is
     memory corruption, not just a failed call.
5. LEO-only changes that must **stay**, because they fix stock bugs:
   - `setup_wqthread` is implemented; stock panics on the first workqueue
     thread, which libdispatch needs.
   - `bsdthread_create` initialises the CPSR/Thumb state.
   - Mach trap −3 returns real `mach_absolute_time`.
   - `VM_MAX_ADDRESS` is 0x40000000, which the 1 GB TTBR0 pmap requires.
6. Other LEO-only differences from stock, to review once userland runs:
   - Prefetch aborts deliver `EXC_BAD_ACCESS(kr, pc)` (SIGSEGV instead of
     SIGBUS).
   - The commpage reports `CPUFAMILY_UNKNOWN`.
   - The thread stack hint is 0x20000000.
   - Diagnostic tracing hooks (observation only).

This does not change the decision. iOS 5.1.1 has the same 64-bit VM ABI
mismatch (since iOS 5), and only iOS 4.3.5 matches the 32-bit types. That one
advantage does not outweigh the Darwin 11 generation gap in §2, but if G1 shows
the 64-bit adapters cannot be completed (traps 12/14, all mach_vm MIG
routines), revisit this section.

## 5. Open verification gates (need the user's own iOS 6.1.6 3GS IPSW)

Apple binaries are never committed to this repository. These checks run locally against the user's own copy:

| Gate | Check | Pass criterion |
|---|---|---|
| G1 | **Highest priority (see §4).** Extract `libsystem_kernel.dylib` from the 6.1.6 `dyld_shared_cache_armv7`; disassemble every `svc 0x80` stub; compare syscall numbers to `bsd/kern/syscalls.master` and trap numbers to `syscall_sw.c` | Every used number exists with matching argument shape |
| G2 | List the `IOServiceMatching`/`IOServiceNameMatching` strings and user-client selectors used by launchd, `backboardd`, SpringBoard, IOMobileFramebuffer and IOSurface | Each one has a planned kernel provider |
| G3 | Inspect QuartzCore 6.1.6 for a non-GL renderer | Decide between (a), (b) or (c) in §3 |
| G4 | Commpage: compare the fields userland reads (`_COMM_PAGE_*` offsets in libsystem) to `osfmk/arm/cpu_capabilities.h` | Offsets and semantics match |

## 6. Build and boot order after this decision

See `docs/leo-build-notes.md`. Kernel first: build, then a reproducible cold boot from cLK
to "waiting for root device". Userland integration starts only after that.
