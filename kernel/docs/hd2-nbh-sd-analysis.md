# Why the SPL SD path may reject our cLK NBH, and the SD-specific candidate

Status: analysis done; **SD candidate built and verified offline, not tested on the phone.**
The RUU candidate is unchanged: `tester-package/clk/LEOIMG.nbh`, sha256 `5c7772c2…fca3a`.

## Hardware evidence

On the HD2 (PB81100, SPL-2.08.HSPL), with an 8 GB or a 4 GB FAT32 card holding `LEOIMG.nbh`:
- "Loading…" is shown, then the bootloader returns to the tricolour screen with "Serial".
- "Checking…" and the Power-to-update prompt never appear.
- The same happens with a third-party cLK 1.4.0.1 NBH that has an identical container.

So the card is read and the file is found; the image is rejected while loading.

An xda thread (648098) shows the same symptom with *cooked* (unsigned, custom) ROMs on HSPL. The same user had flashed such ROMs from SD more than 30 times. So HSPL's SD path is not limited to signed images.

## Reference: a genuine HTC Leo NBH

`RUU_signed.nbh` from `RUU_Leo_S_HTC_GER_3.14.407.2_Radio_15.42.50.11U_2.15.50.14_LEO_S_Ship.exe`:
- source: archive.org item `ruu-leo-s-htc-ger-3.14.407.2-…`;
- exe SHA-1 `5536cadc…bebad`, matching the archive's published value;
- unpacked with `bsdtar`, not executed. Kept in `private-reference/hd2-ruu/`.

| Field | Official HTC | Our cLK (yang + nbgen) |
|---|---|---|
| prefix | `R000FF\n` | same |
| initial signature (16 B) | all zero | `XDA-Developers! ` |
| DBH magic | 8 × u32 `HTCIMAGE` (32 B) | same |
| device / CID / version / lang | `PB8110000` / `HTC__102` / `3.14.407.2` / `DEU` | `PB8110000` / `11111111` / `CLK1.4.0.2` / `WWE` |
| blocks | 0x10000 data + 128 B signature, flag 1; terminator flag 2 | same |
| block signatures | real (non-zero) | zero |
| sections | 0x301, 0x380 radio; **0x200 SPL**; 0x600 splash; 0x400 OS; 0x920; 0x610; 0x611 | 0x400 OS only |
| OS sector tags | `<sector u32><fffbfffd>` | same |
| OS sector 0 (MBR) | 4 partitions: 0x20 @2, 0x23 @1600, 0x25 @4224, 0x04 @126400 | 1 partition: 0x23 @2, 62 sectors |
| **OS sector 1 (`MSFLSH50`, CE FLASH_LAYOUT_SECTOR)** | cbReserved 0, **cbRegions 0x54**: XIP 66 blocks / READONLY_FILESYS 1909 / FILESYS rest, 64 sectors/block, 0x20000 bytes/block | cbReserved 0, **cbRegions 0 (no regions)**, 100 bytes zero-filled |

**Conclusion:**
- The container is the format HTC itself uses. Signatures and CID are exactly what HSPL is meant to waive.
- The one structural property that every failing cLK NBH shares, and the genuine image lacks, is the **empty flash-layout region table** written by cedesmith's `nbgen`. The yang initial-signature text is a second, lesser difference.
- Whether the SPL's SD loader checks either is **not proven**. It is the most specific hypothesis the evidence supports.

## SD-specific candidate (`tools/clk/mksd.py`)

`tester-package/clk-sd/LEOIMG.nbh`, sha256 in `LEOIMG.nbh.sha256`:
- **Layout sector:** a canonical two-region CE flash layout in HTC's exact record format.
  - XIP: 1 block, exactly MBR + layout + cLK's 62 sectors;
  - FILESYS: rest;
  - 64 sectors/block, 0x20000 bytes/block, compaction 0/2.
- **Initial signature:** zeroed, as HTC's.
- **Everything else is byte-identical:** verified by byte diff (only file ranges 0x7–0x16 and 0xA28–0x1227 differ) and by `nbhcheck.py` (single OS section, payload == `lk.bin`).
- **cLK never reads these fields.** It boots via ROMHDR (`crt0.S:40-53`), and its partitions start at the fixed `HTCLEO_FLASH_OFFSET` (`target/htcleo/init.c`). So cLK behaves identically once installed.

**A FILESYS "rest" region means the SPL may treat the remaining NAND as user storage when flashing.** That is the same as any Windows Mobile ROM flash. HSPL, the radio and the SPL area are not part of an OS-only image.

## A decisive, non-destructive SD test

Put the SD candidate on the 4 GB card as `LEOIMG.nbh` and enter the bootloader. Release Vol-Down at "Loading…".
- **If "Checking…" and the Power prompt appear: do not press Power.** Pull the battery. The layout table and/or initial signature was the cause. Flashing then becomes a separate, explicit decision.
- **If it returns to "Serial" again,** neither field matters to the SD loader. The remaining differences are the signatures (cannot be produced) and the extra official sections (not wanted). The SD path is then closed for cLK on this phone, and the route is USB on a PC with a real USB 2.0 port.

## Result, tested on hardware (2026-10-07)

The SD candidate (`3b23d885…06a0`) behaves exactly like the original: "Loading…", then back to "Serial". It never reaches "Checking…" or the update prompt.

So neither the flash-layout table nor the initial-signature field is what the SPL SD loader rejects. **The SD installation path is closed for this phone.** Both artifacts are preserved unchanged:

| Artifact | sha256 | Status |
|---|---|---|
| `tester-package/clk/LEOIMG.nbh` (RUU candidate) | `5c7772c2224c47a083a829962efb9f04f6ef3db366725267885721a8975fca3a` | to be flashed with CustomRUU from a physical Windows PC |
| `tester-package/clk-sd/LEOIMG.nbh` (SD candidate) | `3b23d885e35e4bc2870f154816f6307763268eff20d7a25d7cf8ad2c688706a0` | rejected by the SD loader; kept for reference |
