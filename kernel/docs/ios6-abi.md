# iOS 6.1.6 userland ABI vs our kernel (G1, in progress)

Reference: the official `iPhone2,1_6.1.6_10B500_Restore.ipsw` (sha256 `37a4b3bb…6b91`). It was decrypted locally with the published keys (The Apple Wiki, Keys:BrightonMaps 10B500 (iPhone2,1)) and open tools written here:

- `tools/forensics/img3dec.py`: IMG3 AES via system `openssl`, plus Apple LZSS.
- `tools/forensics/vfdecrypt.py`: FileVault `encrcdsa` v2.
- `tools/forensics/dyldcache_sym.py`: armv7 dyld_v1 cache symbol lookup.

All decrypted material stays in `private-reference/ios6-work/`, outside git.

| Artifact | Result |
|---|---|
| kernelcache | 11,821,056-byte arm_v7 Mach-O, adler32 matches the complzss header. `Darwin Kernel Version 13.0.0: Wed Feb 13 21:35:42 PST 2013; root:xnu-2107.7.55.2.2~1/RELEASE_ARM_S5L8920X` |
| root filesystem | `048-2955-001.dmg` decrypts to a UDIF zlib image. `hdiutil verify`: checksum VALID. HFSX, 1.42 GB. SystemVersion 6.1.6 / 10B500. `dyld_shared_cache_armv7` is 240,625,750 bytes |

## Established

1. **Kernel version.** iOS 6.1.6 runs xnu-2107.7.55 (Darwin 13.0.0). Our tree is xnu-2050 plus winocm ARM, relabelled 13.0.0. The gap 2050 → 2107 is the ABI risk to audit.
2. **Mach VM traps.** iOS 6's `libsystem_kernel` exports `_kernelrpc_mach_vm_{allocate,deallocate,protect}_trap` and the 8 `_kernelrpc_mach_port_*` traps. It has **no** `mach_vm_map` trap and **no** `mach_port_construct`/`destruct`/`guard`/`unguard` traps; those are iOS 7 only.
3. **Register layout** (disassembly of the iOS 6 stubs; ARM EABI 64-bit pairs):
   - `allocate` (−10): r0 target, r1 address pointer, r2:r3 size, r4 flags (loaded from the stack).
   - `deallocate` (−12): r0 target, r1 padding, r2:r3 address, r4 = low word of size from the stack. 20 bytes.
   - `protect` (−14): r0 target, r1 padding, r2:r3 address, r4–r6 from the stack. 28 bytes.

   These are the same 20/28-byte "wire" layouts the iOS 7 lab kernel handles behind `ios7lab_vmabi` (the reference package names them `DeallocateWireBytes 20`, `ProtectWireBytes 28`).

   **So the 64-bit VM-trap part of `ios7_compat` is required for iOS 6 too.**

## Next (G1 remaining)

- **Split `ios7_compat_vmabi_enabled()` (call sites listed below).** Keep the 64-bit VM wire handling. Disable the iOS 7-only parts:
  - traps 15/24/25/41/42;
  - guarded kqueue syscall 443;
  - port guard and context handling.

  Verify each site against the iOS 6 binaries.

  Call sites:
  - `osfmk/kern/ipc_kobject.c` (4)
  - `osfmk/ipc/mach_kernelrpc.c` (4)
  - `osfmk/vm/vm_user.c`
  - `osfmk/vm/vm_map.c`
  - `osfmk/vm/vm_shared_region.c`
  - `osfmk/arm/status.c`
  - `bsd/kern/kern_fork.c`
  - `bsd/kern/kern_exec.c`
  - `bsd/kern/kern_descrip.c`
  - `bsd/vm/vm_unix.c`
  - `bsd/dev/arm/unix_syscalls.c` (2)
- **BSD syscall table.** Compare the iOS 6 kernelcache `sysent` (argument counts and munging) with ours.
- **Shared region.** Compare the iOS 6 cache mappings with our `vm_shared_region.c` (iOS 7 used base 0x2C000000…0x40000000).
- **MIG.** Compare the subsystems and message sizes iOS 6 `libsystem_kernel` uses (mach_vm, task, thread).
- **IOKit, for touch.**
  - IOHIDFamily / IOHIDEventSystem plug-in UUIDs and `IOHIDEventServiceUserClient` selectors used by iOS 6 `backboardd`.
  - The iOS 6 `IOHIDEvent` serialization (see `leo-touch-stack.md` §5).
