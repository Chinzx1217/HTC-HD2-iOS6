# HTC HD2 touch diagnostic (T0–T4) RAM-boot test

`touchdiag.img` is a small bare-metal test, not iOS. It checks the touchscreen
at the lowest layers (power/reset → controller ID → enable → IRQ line → raw
packets → coordinates) and shows the result live on the screen.

| | |
|---|---|
| Image | `touchdiag.img`, 20,480 bytes, sha256 `3bad6f6f14620de06ed4781c741980a4589f08d74fa72b7314630f9dbc359bf7` |
| Boot | cLK `fastboot boot` only. **Never `fastboot flash`** |
| Writes | none to NAND or SD. Touches only the touch GPIOs, I2C, the I2C clock and a timer |
| Exit | pull the battery |

## Procedure (the whole test takes 3–4 minutes)

1. Pull the battery for 10 s, power on into cLK, enter fastboot mode, connect USB.
2. `fastboot boot touchdiag.img`.
3. The screen turns black (the clear can take a second or two) and white/cyan text appears. Yellow `step:` lines flash by for up to about 3 s.
4. **Photo 1:** the whole screen before touching anything.
5. Touch the screen and slowly draw: across the middle, then **each of the 4 corners as far into the corner as possible**, then the centre. A green dot should follow your finger, and magenta for a second finger.
6. Put two fingers down at once for a second.
7. **Photo 2:** the whole screen after drawing. A short **video** of steps 5–6 is better.
8. Pull the battery. Repeat once from step 1 (a second cold boot).

## What to read off the screen

| Line | Good | Means if bad |
|---|---|---|
| `LEO TOUCHDIAG 1 GPT=ok` | `ok` | `DEAD`: timer stopped. Delays are then generous guesses (still works, slower) |
| `r0=00 r1=09DC r2=11800100` | machine 2524 and cLK tags | – |
| `MEM ... +...` / `CMD:` / `TAGS` | the cLK ATAGs | `MEM tag: none` confirms cLK passes no ATAG_MEM |
| `step: ...` (yellow, row 13) | flashes by | **if the screen freezes on a `step:` line, photograph it**: it names the step that hung |
| `T0 off=Nok on=N low@Nms` | green | `offNO`: the power pin did not read low. `low=NO`: GPIO 92 never went low after power-on |
| `pre ns=… st=… if=…` / `pre irq92= SCL= SDA=` | SCL=1 SDA=1 | 0 = bus line held low before we started (inherited state) |
| `T0 DETECT PASS 2A c=1` | green | `FAIL B8`/`FAIL 68`: a different panel type, which Linux does not support. `FAIL`: no answer on I2C |
| `id=55xxxxxx r=0` | starts with 55 | `r=1/2/3/4`: I2C busy / bus error / timeout / stuck |
| `T1 ENABLE PASS` | green | `FAIL r=`: the enable write was refused |
| `T2 IRQ92 now=1 edges=N` | N grows when you touch | stays 0: the IRQ line does not move |
| `T3 irq ok=N bad=0 err=0` | ok grows while touching | `bad`: wrong header. `err`: I2C errors |
| `poll ok=N bad= err=` | informational | reads every 0.5 s while the IRQ line is idle. Only this growing (not `T3 irq`) means the line is dead but the controller works |
| hex line | starts with `5A` | – |
| `T4 n=1 rX,Y pxX,Y` (raw, then pixels) | px matches the finger, dot under finger | dot mirrored or offset: axis or calibration issue |
| `RAW X a-b Y c-d` | after the corners, about X 6–576, Y 6–952 | different range: new calibration values |
| `I2C e= to= st= if=` | e=0 | error counts and the last bad status |

## Report back

- Photos/video from both boots, especially of all lines from `T0` to `RAW`.
- Did the dot follow your finger? Was it mirrored, offset, or jumpy?
- Did anything else happen: backlight change, vibration, reboot?
