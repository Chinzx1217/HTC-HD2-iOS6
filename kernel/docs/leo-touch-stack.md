# HTC Leo touchscreen: facts, layers, and the T0–T8 ladder

Touch is a primary goal. This file holds the verified hardware facts, the
layer ladder used to debug touch, what the iOS 7 reference proved (nothing),
and the plan for iOS 6.

## 1. Hardware facts (each with an open source)

| Fact | Value | Source |
|---|---|---|
| Controller variants | Type B8 (I2C 0x5C), Type 68 (0x34), **Type 2A (0x15)**. Only 2A is supported by Linux | HTC Leo Linux `arch/arm/mach-msm/board-htcleo-ts.c` (Cotulla, GPL-2.0)[^1] |
| Power | GPIO 160 `HTCLEO_GPIO_TS_POWER` | `board-htcleo.h`, HtcLeoPkg `Gpio.h` |
| Attention / IRQ | GPIO 92 `HTCLEO_GPIO_TS_IRQ`, active-low, level-triggered for 2A | `board-htcleo-ts.c` `htcleo_init_intr`, `request_irq` |
| Select / mult | GPIO 108 `TS_SEL`, GPIO 82 `TS_MULT` | `board-htcleo.h` |
| H2W clock (used in reset) | GPIO 27 | `board-htcleo.h`, `htcleo_reset_ts` |
| Reset | SEL=1, POWER=0, MULT=0, H2W=0. Then MULT=1, H2W=1, POWER=1, wait 20 ms, wait for IRQ low, SEL=0, wait 300 ms | `htcleo_reset_ts` |
| Detect 2A | 4-byte read with no register; byte 0 == 0x55 | `htcleo_detect_ts_type` |
| Enable 2A | write `D0 00 01` | `htcleo_init_ts` |
| Report | 9 bytes, `[0]=0x5A`, contacts = `([8]>>1)&3`. Point n: x = `b[2+3n] \| (b[1+3n]&0xF0)<<4`, y = `b[3+3n] \| (b[1+3n]&0x0F)<<8` | `htcleo_ts_work_func` |
| Calibration | x 6..576, y 6..952 | `htcleo_ts_probe` |
| I2C controller | 0xA9900000. Registers WRITE_DATA 0, CLK_CTL 4, STATUS 8, READ_DATA 0xC, INTERFACE_SELECT 0x10 | mainline `qcom-qsd8250.dtsi`; HTC Linux `i2c-msm.c` |
| I2C clock | CLK_CTL 0xA8600000 + 0x64, NS = `(ns & ~0xfff) \| 0xA00`. Bus divider 0x35D = 100 kHz from 19.2 MHz | HTC Linux `clock-wince.c` (QSD8X50 `I2C_CLK`), `i2c-msm.c` probe |
| GPIO banks | GPIO1 0xA9000000+0x800, GPIO2 0xA9100000+0xC00, OUT/OE/IN tables | cLK `platform/qsd8k/gpio_hw.h` |
| Other devices on the same bus | microP 0x66 (backlight/LEDs), TPS65023 0x48, compass 0x1C | `board-htcleo.c` I2C board info |

[^1]: tytung/android_kernel_htcleo-2.6.32, branch kitkat. Downloaded to the
session scratchpad for reading only. No GPL code is copied into the kernel;
the diagnostic re-implements the documented sequence.

**Linux does one thing that bare-metal code cannot do directly.** It sets a pull-up on GPIO 92 through `PCOM_GPIO_CFG` (proc_comm to the modem). The reference kernel's transport skips this. The diagnostic reports GPIO 92 behaviour so we learn whether the line works without it.

## 2. Layers: T0–T8

| Stage | Proves | Evidence source |
|---|---|---|
| T0 | power/reset sequence ran; controller answers its ID (2A, 0x55) | touchdiag line `T0` |
| T1 | enable write accepted | touchdiag `T1` |
| T2 | attention line GPIO 92 goes low on touch (edges counted) | touchdiag `T2` |
| T3 | raw 9-byte reports with 0x5A header arrive | touchdiag `T3` |
| T4 | decoded coordinates match the finger; raw min/max cover the panel | touchdiag `T4`, `RAW`, dot under finger |
| T5 | kernel driver enqueues an IOHID event | kernel log `TOUCH enqueued` |
| T6 | backboardd consumes it (queue head advances) | kernel log `reader-head` |
| T7 | SpringBoard hit-tests: icon highlight | screen |
| T8 | an app launches from a physical tap | screen |

T0–T4 are independent of XNU and iOS. They are tested by `leo-touchdiag` (§4) before any debugging through userland.

## 3. What the iOS 7 reference proved

- **Nothing for touch.** None of the four logged hardware boots contains a touch line (`ios7-reference-forensics.md` §5).
- The 054 kernel source (published in this tree as `IOS7LeoHIDTouch.cpp` and `leo_touch_transport.c`) follows the Linux sequence above, with three differences:
  1. it probes only 2A (not B8/68), so a non-2A panel just fails;
  2. it never configures the GPIO 92 pull-up;
  3. it names its service class `IOHIDEventService` and serializes iOS 7 `IOHIDEventCreateWithBytes`-format packets, 28-byte header plus two 88-byte digitizer events, into a private shared queue, through its own user client.
- Point 3 is an iOS 7 userland ABI assumption. For iOS 6 the event serialization and the IOHIDFamily plug-in contract must be read from the 6.1.6 IPSW (IOKit.framework / IOHIDLib in the shared cache) before reuse. Not done yet.

## 4. `leo-touchdiag` (T0–T4 hardware diagnostic)

Source: `tools/touchdiag/` (entry.S, touchdiag.c, touchproto.h + host test, link.ld, build.sh).

- **What it is:** a 15.5 KB bare-metal payload in an Android boot.img for **cLK `fastboot boot`**. It is linked at cLK's KERNEL_ADDR 0x11808000 and relocates itself if loaded elsewhere.
- **Display:** it draws on the scanout cLK itself uses (MDP+0x90008, RGB565 480×800, cLK `target/htcleo/platform.c`).
- **Sequence:** the Linux probe sequence, with every Linux busy-wait bounded, then a polled port of the Linux `i2c-msm.c` transfer state machine.
- **Live screen:** entry registers; ATAGs (incl. MEM and cmdline from cLK); MDP state; T0–T4 lines; raw packet hex; decoded and raw coordinates; raw min/max; I2C error counters; a coloured dot under each contact.
- **Hardware it touches:** the 5 touch GPIOs, the I2C controller, the I2C clock NS register and the GPT timer. Nothing persistent: no NAND, no SD, no PMIC writes.

Build (in the VM; reproducible, two builds byte-identical):

```
touchdiag/build.sh touchdiag build/touchdiag genericbooter 46ce3ad
```

Test procedure: `docs/hd2-touchdiag-test.md`.

## 5. iOS 6 design (after T0–T4 are green)

1. **Kernel transport.** Keep the Linux-verified sequence. Add B8/68 identification, and use IRQ-driven reads on GPIO 92 once T2 is proven; until then, poll at 50 Hz. Add T5/T6 counters to the SD log (the `BOOTTOUCH` record already exists).
2. **Kernel service.** Publish what iOS 6 `backboardd` actually matches. Determine it from the 6.1.6 IPSW: the IOHIDEventSystem plug-in `IOCFPlugInTypes` UUIDs, `IOHIDEventServiceUserClient` selectors, and the event wire format. Do not assume the iOS 7 layout.
3. **Userland.** Stock Apple binaries only. No injected helpers. Any IOHID shim must sit in the kernel and match a documented iOS 6 contract.

## 6. Cross-check against the HTC-Leo-Revival-Project (2026 audit)

- **No independent source for the protocol.**
  - The Revival Linux tree (newest branch `winceclocks` 1bf29457e869) has **no HD2 touchscreen driver**; its only touch work is for the Nexus One.
  - HtcLeoPkg has an unfinished port on branch `exp/touch`. It confirms GPIOs 160/92/108/82, I2C address 0x15, the `D0 00 01` enable and the 9-byte 0x5A packets, and probes 0x34 / 0x5C for the other panel types.
  - The old Cotulla `board-htcleo-ts.c` remains the only source for the full sequence and the 6..576 / 6..952 calibration.
- **Independently confirmed:**
  - all OUT/OE/IN offsets for pins 27/82/92/108/160 (`pinctrl-qsd8250.c:37-38,72-89`);
  - the I2C controller register map and polled-transfer handling (`i2c-qsd8250.c`).
- **Risk: pin multiplexing.**
  - Linux and UEFI never rely on the boot state of these pins. Each GPIO is set to function 0 through proc_comm `PCOM_RPC_GPIO_TLMM_CONFIG_EX`, and the I2C pins 95/96 to function 1.
  - `touchdiag` writes only OUT/OE. If the bootloader left a touch pin or 95/96 in another function, writes will not take effect.
  - `touchdiag` makes this visible rather than hiding it: the `T0 off=…/on=…` read-back of pin 160, and `pre SCL/SDA`.
  - If that shows up on hardware, the next step is a proc_comm TLMM call (Linux `drivers/mfd/msm-proc_comm.c`).
- **Risk: bus recovery.** Linux recovers a stuck bus by clocking SCL 9 times as GPIO (`i2c-qsd8250.c:268-326`); `touchdiag` only drains the controller. A slave holding SDA low would show up as persistent `I2C e=`/`to=` errors, not as a hang.
- **Interrupt path for later, if GPIO 92 goes interrupt-driven in XNU.**
  - GPIO group interrupts go through SIRC 0xAC200000 lines 9/10 to VIC 9.
  - Bank 68-94 registers: INT_EN 0x8B8, EDGE 0x878, POS 0x898, CLEAR 0x8D8, STATUS 0x8F8.
