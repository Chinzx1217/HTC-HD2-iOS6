# HD2 bootloader USB path from Linux: analysis and read-only probe

Status, 2026-10-07: **no flashing.**

- HTCFlasher `-F` is **NO-GO**.
- `tools/hd2usb/leo_usb_probe.py` is ready and statically verified but **not yet run** on the phone.

## Observations so far

| Test | Result |
|---|---|
| Enumeration (Ubuntu VM under Parallels) | `0bb4:00ce`, "Qualcomm CDMA Technologies MSM", one interface FF/FF/FF, bulk IN 0x81 / OUT 0x02, wMaxPacketSize 64 at high speed |
| Kernel | `ipaq` usb-serial binds (its id table lists `0x0BB4, 0x00CE /* HTC USB Sync */`), creates `/dev/ttyUSB0`; notice "bulk endpoint ... has invalid maxpacket 64" |
| Our tty probe (one `\r`) | write() queued 1 byte; **after 3 s it was still queued** (`TIOCOUTQ`=1); nothing received; `close()` blocked draining it |
| HTCFlasher `-i -v` (run by the owner) | no bytes received for `info 2`, `getdevinfo`, or in RUU mode |

So the phone did not take even one byte from bulk OUT. The failure is at the **USB transport** level, below any command set or framing. HTCFlasher's "Can't find HTCS/HTCE block" is a consequence: it received nothing at all, not a framing mismatch.

## Answers

1. **Does Leo use a different command set or framing?**
   - Not determinable from public sources. No public, Leo-specific description of the SPL USB protocol was found.
   - HTCFlasher (2007–08) uses the generic HTC SPL scheme:
     - text commands at the SPL prompt (`info 2`, `getdevinfo`);
     - `ruustart` + `password BsaD5SeoA` to enter RUU mode;
     - 100-byte zero-padded command frames in RUU mode;
     - `wdata <len> <crc>` followed by `HTCS` + data + `HTCE`;
     - replies framed `HTCS … crc32 HTCE`.
   - Whether SPL-2.08/HSPL on the Leo speaks exactly this is **unverified**, because nothing has been received yet.
2. **Is HTCS/HTCE framing appropriate?** Unknown for the same reason. It cannot be the cause of the current failure, which happens before any reply exists.
3. **Is the ipaq tty driver suitable?**
   - It is the right *kind* of driver: plain bulk pipes, plus the DTR control request Windows sends.
   - But a tty hides USB status. Timeouts, NAKs and stalls are invisible, and `close()` can block.
   - A raw libusb path is better for diagnosis, and later for any flashing tool.
4. **Do the "invalid maxpacket 64" warnings matter?**
   - Possibly decisively. Linux keeps 64 and only warns (`drivers/usb/core/config.c`, comment: *"Some buggy high speed devices have bulk endpoints using maxpacket sizes other than 512. High speed HCDs may not be able to handle that particular bug"*).
   - Here the "HCD" is a stack: Parallels' virtual EHCI, forwarding to macOS's xHCI.
   - The non-standard endpoint could be mishandled anywhere in that stack. On native Windows PCs it historically works.
5. **Does Leo need raw USB/libusb instead of `/dev/ttyUSB0`?**
   - Raw libusb is preferred, for observability and control.
   - If the transport itself fails under Parallels, libusb in the same VM will fail the same way, but it will say *how*: timeout = NAK, PIPE = stall, IO = error.
   - Then the next isolation step is a native macOS test that bypasses Parallels (IOKit, no installs).
6. **What exactly does CustomRUU send to a PB81100?**
   - **Unknown, and it cannot be derived honestly from public sources.**
   - The reliable way is a **USB capture**: Windows 7 VM with the HTC driver, USBPcap/Wireshark. Capture CustomRUU only up to its version/confirmation screen. CustomRUU queries the device before offering Update, so the capture yields the real connect/identify/RUU-entry sequence without flashing anything.
7. **Can HTCFlasher be safely patched for Leo?** Not yet. First a working transport and a captured reference sequence are needed. Known defects to fix in any derivative:
   - `flashNBH`: `(bread - lps) < 0x2000` (unsigned) is always false for the last partial chunk. Up to 0x1FFF bytes of zero padding are sent beyond the length declared in `wdata`, desynchronising the protocol. The intent was `(lps - bread)`.
   - `write()` returning −1 is added to an unsigned counter.
   - `get()` writes into a 600,000-byte buffer with no bounds check.
   - `blockresult()` uses `strcmp` on binary data containing NUL bytes, so it compares only up to the first zero byte.
     - BLOCK_OK and UPDATE_END both reduce to `"HTCS\x01"`.
     - PART_END is all zeros, i.e. the empty string. So **any** reply containing a NUL byte is treated as success, which masks CRC, certificate and model-ID errors.
   - `getinfo()` falls through to `ruustart`, `password`, `ruurun 0` ×2 and `ResetDevice` ×2 when identification fails. **`-i` is not read-only.**
8. **32-bit assumptions when built for ARM64:**
   - `main.h` declares `unsigned long Crc32(const unsigned char*, unsigned long, unsigned long)`, while `crc32.c` defines `unsigned int Crc32(... unsigned int ...)`. That is undefined behaviour. On AArch64 it works by accident: 32-bit register writes zero the upper half, and the result is stored into `unsigned int`.
   - `fwrite(&lps, 4, ...)`-style writes of 8-byte longs are correct only on little-endian.
   - yang/nbh.h `unsigned long` on-disk fields are wrong on LP64. We avoid them: `tools/clk/yang32.py` is byte-exact to the 32-bit layout.
   - The CRC is HTC's variant (no initial or final XOR). It is unaffected by word size once the types are fixed.
9. **Leo-specific tool.**
   - First step done: `tools/hd2usb/leo_usb_probe.py`, read-only by construction. Its only OUT payload is an allow-listed `\r`.
   - It reports device speed and endpoint sizes as the host sees them; IN traffic before, between and after; the result of the DTR control request; and the exact status of one 1-byte bulk OUT.
   - It re-attaches the kernel driver at the end.
10. **Flashing** is considered only after a real, validated Leo response has been received and decoded. Ideally that response matches a captured CustomRUU session.

## Next steps, in order

1. Run `leo_usb_probe.py` once in the Ubuntu VM.
2. If OUT times out (NAK) or stalls: repeat natively on macOS (IOKit test, to be written), to separate a Parallels problem from bootloader behaviour.
3. Capture CustomRUU's identification traffic in the Windows 7 VM, stopping before Update.
4. Only then design a Leo flasher on libusb, with an explicit dry-run mode and per-block validation.
