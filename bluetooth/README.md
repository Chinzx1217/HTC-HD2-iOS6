# Bluetooth: root file system side

Nothing here has been applied to any image. Kernel side: `IOS6LeoBluetooth.cpp`
(boot-arg `leo_bt=1`).

## Short way: one tool for steps 1 to 3

    python tools\card_bt.py G:            (plan and check only)
    python tools\card_bt.py G: --write    (folder + script + firmware, BTServer start-up fix, daemons on)
    python tools\card_bt.py G: --off --write    (daemons off again, nothing else touched)

Planned and read back through an overlay of the RUN55 image (on, again, off, on);
never written to a card or image, never seen by a real HFS driver. Write it only
together with `leo_bt=1`. The steps below are the same thing by hand.

## What is in this folder

| File | Goes to | Note |
|---|---|---|
| `enable-bt-daemons.RUN55.delta.json` | applied to `ROOTFS.HFS` | moves `com.apple.BlueTool.plist` and `com.apple.BTServer.plist` from `LaunchDaemons.disabled` to `LaunchDaemons`; 32 runs, 502 bytes; made from `RUN55\BOOT\ios6\ROOTFS.HFS` (sha256 714a5179…cfbefa) |
| `tools/bt_enable_daemons.py` | — | makes that delta for any image (reads only); run it again if the working image is not the RUN55 one |
| `System/Library/LaunchDaemons/*.plist` | reference | the four stock plists, copied out unchanged |
| `private/etc/bluetool/BCM4329B1.boot.script` | `/private/etc/bluetool/` | HD2 boot script, loads the HD2 firmware |
| `private/etc/bluetool/BCM4329B1.boot.script.rom-only` | same name without the suffix | variant without any firmware download |
| `private/etc/bluetool/bcm4329.hcd` | `/private/etc/bluetool/` | HD2 firmware, 17684 bytes, sha256 02ef7c5c…d8047c |

## Step 1: enable the daemons (in place, no new files)

    python tools\bt_enable_daemons.py --check-only ROOTFS.HFS x.json     (plan + self-check, reads only)
    python tools\bt_enable_daemons.py ROOTFS.HFS out.json                (also hashes the image, writes the delta)
    python source\xnu-hd2\tools\leo-rootfs\claude-run36\apply_delta_file.py ROOTFS.HFS out.json

A move between folders is a catalog key change (the parent CNID is part of the
key), which `rootfs_patch.py` cannot do. In this image it needs no B-tree
restructuring: both records are the last two of leaf 2104, and their new keys
sort right after the last record of leaf 9, which has 3326 bytes free. So the
delta is: two records out of one leaf, into another, two thread records with a
new parent, two folder valences (147→145, 20→22). No index node, no allocation,
no volume header change. The tool refuses every case that would need more.
Checked by reading the patched image back through `hfs.py` (22 plists listed
in `LaunchDaemons`, contents identical). Not checked with `fsck_hfs` or a real
HFS driver.

To add `com.apple.BTServer.avrcp.plist` (remote control keys) and
`com.apple.BTServer.map.plist`, pass all four names to the tool.

Enable the daemons only together with `leo_bt=1`. Without the kernel driver
BTServer finds no `bluetooth` service and exits; with `KeepAlive` it is started
again every ten seconds.

## Step 2: first test with the stock script (still no new files)

The HD2 chip is a BCM4329B1 with a 37.4 MHz reference (its Android firmware
says "BCM4329B1  Generic FMRX 37.4 MHz"; CyanogenMod's leo file list names
`BCM4329B1_002.002.023.*.hcd`). BlueTool has a built-in BCM4329B1 script and
firmware (iPhone 4, `BCM4329B1_002.002.023.1019.1023_N90_USI`, same ROM
family). Without `/etc/bluetool/BCM4329B1.boot.script` it runs:

    device -D / wake on / reset pulse 100 / hci reset / bcm -B / msleep 200 /
    bcm -W / msleep 200 / device -s 115200 / msleep 200 / bcm -B / msleep 200 /
    bcm -A / bcm -N / bcm -s 0x01,0x00,0x00,0x01,0x01,0x00,0x01,0,0,0,0,0x01 /
    msleep 200 / bcm -g / msleep 50 / bcm -p / bcm -P / bcm -r 0x86E01=0x0A / quit

That is enough to see whether BTServer comes up and Settings shows the switch.
It loads Apple's iPhone 4 patch into the HD2 chip: radio calibration and the
PCM pin setup are for another board, so range and call audio are unknown.

## Step 3: HD2 firmware and script (three new files)

`/private/etc/bluetool/` does not exist in the image, so this needs a folder
and two files created. `tools\card_bt.py` does that in place. Other ways:

1. The image is HFSX without a journal, so Linux mounts it read-write
   (`mount -t hfsplus -o loop,rw`), and macOS attaches it (`hdiutil`, as the
   original pipeline did, then `hfs_fit.py`). Copy `private/etc/bluetool/*`,
   owner root:wheel, mode 644, folder 755.
2. `/usr/local/libexec/leo-wifi-dhcp` already runs as root at boot and `/` is
   mounted read-write (`fstab`). It has 5040 bytes of slack in its allocation:
   enough to add "create `/etc/bluetool` and write the 300-byte script", not
   enough to carry the 17684-byte firmware. With the `.rom-only` script the
   firmware is not needed.

The script drops the four iPhone-only lines of the stock one (`bcm -g`,
`bcm -p`, `bcm -P`: I2S/PCM pin routing; `bcm -r 0x86E01=0x0A`: a byte inside
Apple's patch) and replaces `bcm -W` by `bcm -w /etc/bluetool/bcm4329.hcd`.
Line format: the same one-command-per-line strings BlueTool has built in; that
BlueTool reads the file this way, and `bcm -w <file>`, was read in its code; not
run on the phone.

## LMP subversion (which chip BlueTool sees)

BlueTool picks script and firmware by LMP subversion with manufacturer 15:
0x4217 = BCM4329B1, 0x610d = BCM4329C0, 0x8107 = BCM4325. Anything else is
"BCM" and ends in "Error - no firmware for this platform."

- Phone: the `bt` chip test line `lmp_subversion=` says what the chip reports.
  `4217`: nothing to do. Anything else: the compare is one instruction in
  `/usr/sbin/BlueTool`, `movw r1, #0x4217` at file offset 0xC77C, bytes
  `44 f2 17 21`. Thumb-2 MOVW splits the value as imm4:i:imm3:imm8; the two
  halfwords are `0xF240 | i<<10 | imm4` and `imm3<<12 | 0x0100 | imm8`, each
  stored low byte first (0x4185 would be `44 f2 85 11`). Changing it changes
  the binary's hash, so only if the port does not enforce code signatures for
  it.
- Emulator: the model answers 0x4185, so BlueTool stops there. Change in
  `work\qemu\src\hw\arm\htcleo\bcm4329_bt.c`, Read Local Version Information:
  `stw_le_p(r + 7, 0x4185);` → `stw_le_p(r + 7, 0x4217);`

## hw.machine

`hw.machine` is the device tree root `model`, "HTC Leo". BlueTool's
`power on|off` goes through CommCenter only for iPhone1,1 / 1,2 / 2,1 and only
when `/dev/btpoweroff` is missing. The driver provides `/dev/btpoweroff`, so
that path is never taken.
