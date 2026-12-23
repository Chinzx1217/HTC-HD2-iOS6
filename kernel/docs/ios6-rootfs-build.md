# iOS 6.1.6 root filesystem for the HD2 (IOS6/ROOTFS.HFS)

Built 2026-10-10 from the verified iPhone2,1 6.1.6 (10B500) IPSW. No Apple
content is in git; the image stays in `private-reference/ios6-work/build/`.

## Kernel contract (ios6-hw2, `fat_locator.c` / `IOS7LeoHFSFile.cpp`)

- Path: SFN `IOS6/ROOTFS.HFS` on the single primary MBR FAT32 partition.
- Bare HFS+/HFSX filling the file exactly: `blockSize * totalBlocks == size`.
- Valid primary (offset 1024) and alternate (`size - 1024`) volume headers.
- Clean (attrs 0x100), not journaled (0x2000 clear), not inconsistent (0x4000
  clear), `journalInfoBlock == 0`.
- Read-only base on SD, writes go to a volatile RAM copy-on-write layer.

## Recipe

1. Decrypt `048-2955-001.dmg` (`tools/forensics/vfdecrypt.py`) and keep the
   original read-only.
2. `hdiutil convert -format UDRW`, then `hdiutil resize` to 1700 MiB
   (≈361 MB free for runtime writes).
3. `diskutil disableJournal` on the HFSX partition.
4. Changes, all mirroring the historical iOS 7 package that reached the lock
   screen on a real HD2:
   - `/private/etc/fstab` → `/dev/disk1 / hfs rw 0 1` (edited in place, root-owned).
   - `com.apple.backboardd.plist` EnvironmentVariables: `CA_ENABLE_OGL=0`
     (QuartzCore CPU compositor, see ios6-graphics.md), `CI_NO_ACCEL=1`,
     `CFLOG_FORCE_STDERR=YES`.
   - LaunchDaemons reduced to the reference set present in iOS 6: SpringBoard,
     backboardd, configd, distnoted, lsd, installd, notifyd, syslogd,
     assistivetouchd, mstreamd. The other 152 are moved (not deleted) to
     `/System/Library/LaunchDaemons.disabled/`.
   - Setup Assistant skipped: `/Applications/Setup.app` renamed
     `Setup.app.disabled` (the reference removed it), plus
     `com.apple.purplebuddy.plist` `SetupDone=true`.
   - mobile prefs (uid 501, as in the reference):
     `com.apple.springboard.plist` (`SBDisableAutoDim`, `SBAutoLockTime=-1`),
     `com.apple.Accessibility.plist` (AssistiveTouch on: a virtual Home button,
     since the HD2 keys are not mapped to iOS buttons).
   - `mstreamd` also disabled (moved to LaunchDaemons.disabled): on the HD2 it
     crashed on a null call, was respawned by launchd and the last instance
     spun, starving backboardd/SpringBoard (boot log, 2026-10-10).
   - All 21,384 HFS-compressed (decmpfs type 3/4) files rewritten uncompressed
     with `tools/leo-rootfs/hfs_decompress.py`: the Leo kernel has no decmpfs
     decompressor, so backboardd could not read them ("compressed file of
     unregistered type 3"). ~100 MB logical; content verified per file.
   - Diagnostics to the console (captured by the kernel SD logger): new
     `/private/etc/syslog.conf` with `*.notice /dev/console`;
     `StandardErrorPath`/`StandardOutPath` `/dev/console` for SpringBoard and
     backboardd, and `CFLOG_FORCE_STDERR=YES` for SpringBoard (backboardd
     already had it). Plists rewritten in place to keep root ownership.
   - Seven core iOS 6 daemons moved back from LaunchDaemons.disabled
     (2026-10-11): xpcd (XPCDomainBootstrapper: iOS 6 bootstraps XPC
     domains through it, unlike iOS 7), powerd, datamigrator (backboardd
     calls DMPerformMigration), mobile.keybagd, securityd,
     mobile.assertion_agent, aslmanager. Reason: SpringBoard waited in
     BKSSystemAppCheckIn while backboardd idled after its last IOKit lookup;
     the reduced set had been copied from the iOS 7 reference.
   - `/private/etc/asl.conf` gains `? [<= Level notice] file /dev/console`
     (in place, root-owned): NSLog/ASL messages of backboardd and SpringBoard
     otherwise only reach the volatile ASL store. Boot 2026-10-11 showed
     SpringBoard waiting in BKSSystemAppCheckIn with backboardd idle.
5. `dd` the HFSX partition out, then `tools/leo-rootfs/hfs_fit.py`: hdiutil
   leaves the partition 4096 bytes larger than the volume, so the tool
   truncates to the volume size, clears the stale `journalInfoBlock`, and
   writes the alternate header into the last block (HFS's all-zero reservation,
   checked before writing).
6. Verify: both headers pass the kernel's `hfs_header` checks; `fsck_hfs -n -f`
   reports the volume OK; owners checked with a read-only `-owners on` mount.

Result: 1,782,611,968 bytes. First image sha256 `f909643237cf9afe…`;
mstreamd off and decompressed `047ef38c95e20d97…`; plus console
diagnostics `d0a477611486f0d1…`; plus ASL to console `e813de37f43f9a02…`;
current (plus seven core daemons) `3aab72c1ec27e118…`.

## SD card layout for the test

```
XNU6/{startup.txt,zImage}   ios6-hw2 kernel (looks for IOS6/ROOTFS.HFS)
XNU7/{startup.txt,zImage}   previous kernel (looks for IOS7/ROOTFS.HFS)
IOS6/ROOTFS.HFS             this image
ios7/rootfs.hfs             historical iOS 7 root (unchanged)
ios7/BOOTLOG8.BIN           1 MiB owned boot log (LEOLOG01 header, random nonce)
DIAG/                       touch diagnostic
```

## Boot log

The ios6-hw2 kernel writes records into `IOS7/BOOTLOG8.BIN` (only inside that
validated file, with read-back). Decode with the nonce recorded next to the
image (`BOOTLOG8.nonce.txt`, private).

From kernel 2956967, each milestone after boot (180, 600, 1200, 1800, 2400 s
and the post-first-frame stages) also writes `STACKSHOT`/`STK` records: one
per SpringBoard/backboardd thread with state, wait event, user pc/lr/sp/r7,
r0/r1/r12 (r12 = syscall number) and the r7 return-address chain. Addresses
in 0x30000000-0x40000000 are shared-cache addresses: subtract the
`cache-slide` from the STACKSHOT line before symbolizing.
