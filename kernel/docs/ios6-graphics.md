# iOS 6.1.6 graphics stack without a PowerVR GPU (HTC HD2)

Status: static analysis of the verified iPhone2,1 6.1.6 (10B500) IPSW, 2026-10-07. Nothing was executed and the phone was not involved.

Tools (open, in `tools/forensics/`):
- `dyldcache_image.py`: deps, exports and strings of one cache image.
- `dyldcache_xref.py`: wraps an image in an ELF for `llvm-objdump`, then resolves Thumb-2 `movw/movt/add pc` and `bl`.
- `dyldcache_stubmap.py`: resolves `__picsymbolstub4` to imported names.
- `iokit_selectors.py`, `iomfb_selector_map.py`: IOKit selectors per call site and per API.

Addresses below are iOS 6.1.6 shared-cache VAs.

## 1. Who draws the screen

- `backboardd` hosts the CoreAnimation window server (`CAWindowServer`, `CADisplay`) and calls `CARenderServerRenderDisplay`.
- It uses `IOMobileFramebuffer` (`IOMobileFramebufferOpen`) and `IOSurface` (`IOSurfaceCreate/Lock/GetBaseAddress…`).
- **It imports no OpenGL.** Only QuartzCore links OpenGLES.
- SpringBoard links OpenGLES but imports no EAGL/`gl*` symbols, only `kGSOpenGLES2Capability`.

## 2. QuartzCore has a CPU compositor, and the window server can use it

| Fact | Evidence |
|---|---|
| QuartzCore exports a software renderer next to the OpenGL one | `_CARenderSoftwareSetDestination`, `_kCARenderSoftwareCallbacks` alongside `_CARenderOGLNew`, `_kCARenderGLESCallbacks` |
| The window server decides with `getenv("CA_ENABLE_OGL")`, read once: unset means 1 (OpenGL), else `atoi(value) != 0` | `0x32da67e4…0x32da6814` (flag at `0x396c5cfc`) |
| Renderer factory: if the flag is set, create a GL context (`0x32da64ec`), check the API (`0x32da0ac8`) and build a 0x218-byte OGL context; **otherwise return 0** | `0x32da6964…0x32da69e8` |
| **A null result also comes from a failed GL context or a failed API check** | `cbz` at `0x32da6994`, `cmp/bne` at `0x32da69b2` |
| Both callers fall back to the base display implementation when the factory returns 0 | `0x32da6a2e → b.w 0x32daf0d8`; `0x32da6a86 → b.w 0x32daf124` |
| The base implementation builds a 0x1A0-byte context with constructor `0x32d12638` and vtable `0x396c2110`, then renders through the same renderer interface (`0x32d8acd8`, `0x32d8abb0`, `0x32d8a64c`) | `0x32daf078…0x32daf0d6` |
| **That context is the exported software renderer:** the factory next to `CARenderSoftwareSetDestination` allocates 0x1A0 bytes, calls `0x32d12638` and installs the same vtable `0x396c2110` | `0x32d75acc…0x32d75afc` |

**Conclusion:**
- iOS 6.1.6 can composite the whole UI on the CPU through CoreAnimation's software renderer.
- `CA_ENABLE_OGL=0` in `backboardd`'s environment selects it deterministically, without touching the PowerVR user driver.
- A failed EAGL context should fall back the same way, but whether the SGX driver fails *cleanly* without a GPU is not verified, so do not rely on it.

The change is a supported Apple environment variable in `/System/Library/LaunchDaemons/com.apple.backboardd.plist` (`EnvironmentVariables`). It is a small, documented rootfs change.

## 3. Kernel contract the software path still needs

### IOMobileFramebuffer (service class `IOMobileFramebuffer`)

Selectors from the iOS 6 library, matched to API through its function table:

| Selector | API | Shape | Inherited `IOS7LeoDisplay.cpp` |
|---|---|---|---|
| 1 | SwapSurface | scalar, 2 in | – |
| 2 | WaitSurface | scalar, 2 in | – |
| **3** | GetLayerDefaultSurface | scalar | yes |
| **4** | SwapBegin | scalar out (swap ID) | yes |
| **5** | **SwapEnd** | **struct in, 0xD8 = 216 bytes** | **expects 0x138 (iOS 7): must change** |
| **6** | SwapWait / WithTimeout | scalar, 3 in | yes |
| 7 | GetID | scalar | – |
| **8** | GetDisplaySize | scalar, 2 out | yes |
| 9 | Enable/DisableVSyncNotifications | scalar, 2 in | yes |
| 12 | RequestPowerChange | scalar, 1 in | – |
| 14 / 15 | SetFlags / SetDebugFlags | scalar | – |
| 17 / 27 | Set/GetGammaTable | struct 3072 | – |
| **18** | IsMainDisplay | scalar out | yes |
| 20 | SwapSignal | scalar, 2 in | – |
| 28 / 29 | GetDotPitch / GetDisplayArea | scalar / struct | – |

Rest: TV-out, mirroring, CRC, HDCP, statistics, traces (10, 11, 13, 16, 19, 21–26, 30–44).

**iOS 6 swap record** (selector 5, 216 bytes = IOMFB handle+0x10…+0xE7; offsets below are relative to the record start):

| Offset | Content |
|---|---|
| +0x00 | swap ID from SwapBegin |
| +0x04 / +0x08 / +0x0C | IOSurface ID of layer 0 / 1 / 2 |
| +0x10 + 16·L | first rect of layer L (4 values) |
| +0x88 + 16·L | second rect of layer L |
| +0xB8 | active-layer mask (`1<<L`) |
| +0xBC | per-layer flags mask |
| +0xC4 | cleared by SwapBegin |
| +0xC8 + 4·L | per-layer field |

The 0x40–0x87 range is not yet decoded. Which rect is source and which is destination is not decided either; confirm against QuartzCore's IOMFB swap code.

**Registry properties** QuartzCore looks for, none of them published by our driver: `IOMFBScalingLimits`, `DisplayPipeStrideRequirements`, `DisplayPipePlaneBaseAlignment`, `IOMFBMaxSrcPixels`. Whether they are optional is not yet checked.

### IOSurface (service class **`IOCoreSurfaceRoot`**, the iOS 6 name)

- **Selectors used by iOS 6:**
  - 0 create (serialized dictionary in, struct out);
  - 1 release (1 in);
  - 2 / 3 lock / unlock (**12-byte struct in**, lock out **0x548 bytes**);
  - 4 / 5 plane lock / unlock;
  - 6 lookup (1 in, struct out);
  - 7 / 10 YCbCr;
  - 8 / 9 wrap image / memory;
  - 11–13 values;
  - 14 / 15 bind accel;
  - 16 is-in-use;
  - 17 / 18 use count;
  - 20 / 21 notify;
  - 22 log;
  - 23 purgeable;
  - 24 / 25 tiled.
- **The inherited driver:**
  - publishes `IOCoreSurfaceRoot`;
  - implements 0, 1, 2, 3, 6, 8, 16, 25;
  - uses the **same 12-byte lock request and 0x548-byte surface description**.
- The internal field layout of the 0x548 struct must still be compared against iOS 6's IOSurface library.

## 4. What this means for the project

- **The GPU blocker is not absolute.** There is a supported CPU path inside Apple's own QuartzCore.
- **The inherited display/IOSurface driver is mostly compatible with iOS 6 already.** Required work, all kernel-side:
  1. accept the 216-byte iOS 6 SwapEnd record;
  2. verify the 0x548 surface description layout;
  3. decide on the IOMFB registry properties;
  4. implement the remaining small selectors as needed (1, 2, 7, 12, 14, 15, 20).
- **Rootfs:** `CA_ENABLE_OGL=0` for backboardd. No Apple binaries patched.
- **Limits:**
  - Anything that renders with OpenGL ES itself will not work: games, camera preview, iOS 6 vector Maps, `CAEAGLLayer` content.
  - CPU compositing of 480×800 on a 1 GHz Scorpion will be slow, but sufficient for SpringBoard, a tap and an app launch.
