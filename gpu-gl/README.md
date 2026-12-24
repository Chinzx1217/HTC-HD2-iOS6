# gpu-gl: the layer between iOS and the GPU

QuartzCore (in backboardd) -> OpenGLES.framework -> **GLEngine** (`engine/`) -> a list (`include/hd2gl_abi.h`) -> **who draws**:
the CPU (`engine/hgl_soft.c`) or the kernel's Adreno driver (`kernel/`).

State, 2026-12-24. On the phone the desktop was drawn by the GPU for the first time (12:56, library 929E5BD5, kernel B2ph): right, but slow, and slower once pictures had no GPU buffer. In the emulator that library passed all of `test/gl_emu.py`: every screen equal to Apple's, 20 swipes, screen off and on, all five forced failures. Library 5004B6AC (pictures get their GPU buffer later, figures per frame) passed the screens, search page, swipes, screen off and on, off, crash and hang on zImage-B3phe.
- The list is format 2 (arguments in a table of their own, 25 programs). Copies in the kernel tree must be of the same format: `tools/tree_copies.py`.
- Engine and CPU path: PC test passes (1,256,678 checks); GLEngine and the test program build for armv7.
- Command builder (`hd2gl_pm4.c`, `hd2gl_program.c`): PC test passes (71,763,261 checks of packets and addresses, not of pictures).
- Pictures from the emulator's GPU model (`tools/emu_gpu.py`, no iOS, page table on): the first 16 programs passed on 2026-12-24 with format 1.
  61 lists, no page fault, nothing written outside. 10,636 of 22,006,421 pixels differ from the CPU's by more than 2 steps, all within what moving corners
  by up to 1/16 pixel does. Controls with corners moved by 0.5 and 0.2 pixel fail with 555,266 and 163,288 pixels. A model is not the chip.
  Format 2, all 25 programs, the same day: 72 lists, no fault, nothing written outside; 19,421 of 25,974,792 pixels differ by more than 2 steps, all
  explained by the corners. Control at 0.2 pixel: 241,481 unexplained. The choice of mipmap levels is tested on the CPU only.
- Kernel driver (`IOS6LeoGLDriver.cpp`): part of the kernel on our phone, not of the tree in `kernel/` here. `gpu-rect/apply_gl.py` puts it and the functions it needs (`hd2gl_driver.h`) into a tree.

## Files
| File | What |
|---|---|
| `include/hd2gl_abi.h` | the list: surfaces by id, clear and draw commands, vertices. No GPU commands, shader code or addresses |
| `kernel/hd2gl_check.c` | the check a list must pass; integers only; the kernel and the CPU path use the same file |
| `engine/hgl_core.c` | 50 GL functions in the 914-slot table; drawing calls are collected in a list |
| `engine/hgl_shader.c` | recognises QuartzCore's shader texts; every line must be known, else the program is refused and logged |
| `engine/hgl_soft.c` | draws a list with the CPU: reference, and what is used if the GPU fails |
| `engine/hgl_fast.c` | the drawings only the CPU can do, faster; what it leaves is done by `hgl_soft_special` in `hgl_soft.c` |
| `engine/hgl_align.c` | surfaces whose rows are not a multiple of 32 pixels, or that do not begin a page, are copied for the GPU |
| `engine/hgl_gpu.c` | hands lists to the kernel's driver; what it refuses is drawn whole by the CPU. Keeps the picture buffers: a picture without one gets it later, unused ones go back first |
| `engine/hgl_cost.c` | what a frame costs: a line "frame us ..." every 64 frames (B3 kernels: `gpu opt`) |
| `engine/hgl_guard.c` | the way back after a crash, for a start without the kernel's switch |
| `engine/hgl_watch.c` | draws the first lists with the CPU too and compares; tells the switch |
| `kernel/IOS6LeoGLSwitch.cpp` | "gpu ios on", for this boot only, and the way back |
| `tools/apply_switch.py` | puts the switch into the kernel tree |
| `tools/card_gl.py` | puts GLEngine on a card or image |
| `kernel/hd2gl_program.c` | the vertex program and 25 pixel programs, written by hand |
| `kernel/hd2gl_pm4.c` | a checked list -> commands: strips, blending, textures; the layout of the GPU's address window |
| `kernel/hd2gl_driver.h` | the calls from user space, and the functions needed from IOS6LeoGPU.cpp and IOS7LeoDisplay.cpp |
| `kernel/IOS6LeoGLDriver.cpp` | the user client: copies, checks, holds the surfaces, page table, caches, submit, giving up |
| `engine/gli_ios.c` | the 18 functions for OpenGLES.framework, libGFXShared, IOSurfaces, stubs that log their slot |
| `test/host_test.c` | PC test, calls through the table |
| `test/special_test.py`, `test/special_host.c` | every blend and fragment function: QuartzCore's own shader text, run by a small GLSL interpreter, against the engine |
| `test/fast_test.c`, `test/align_test.c` | PC tests of `hgl_fast.c` and `hgl_align.c` |
| `test/hd2gltest.c` | separate program for the emulator and the phone; draws into its own surface, not the screen |
| `test/pm4_test.c` | PC test of the builder; `write DIR` saves lists and the CPU's pictures |
| `test/estimate.c` | counts pixels, strips and command words of a home-screen swipe |
| `tools/tree_copies.py` | compares, and on request replaces, the copies of these files in the kernel tree |
| `tools/emu_gpu.py` | those lists on the emulator's GPU model, without iOS; takes `out/EMU.lock` |
| `tools/check_kernel.py` | compiles the kernel files alone |
| `tools/build_ios.py` | builds both for armv7 into `out/ios` |
| `tools/build_ios.py --test` | `out/ios/GLEngine-test`: offers itself to backboardd. The same bytes are kept as `GLEngine-PHONE-AFTER-CLEAN-TRACE`; `card_gl.py --phone SHA256` installs them, only after a clean test. `HD2_GL_BREAK` stays in: the kernel sets it only with `leo_gl=2` |
| `test/gl_emu.py` | (not in this repository: it needs our emulator scripts) test card, start and the whole test in the emulator: all screens with trace, soft and on, then the forced failures |

PC test: `gcc -std=gnu11 -O2 -Wall -Wextra -static -o out/host_test.exe test/host_test.c engine/hgl_{core,shader,soft,align,guard,watch,fast,cost}.c kernel/hd2gl_check.c -lpthread -lm`

## What is recognised
25 programs: colour, texture, colour x texture, mask, inverted mask, the mixes (5-8, 13), 9-12, add / subtract colour (19, 20), 21, luminance (22),
colour matrices (23-25), and the fixed shaders with 4, 6, 7 and 8 places (28, 29, 31, 32-34: making smaller, blur). With the nine ways QuartzCore reads
a texel, all ten blend factors and five equations. The gradients of CAGradientLayer are vertex colours and need no program.

Everything else QuartzCore's shader writer can produce is recognised too (38 fragment functions, 35 blend functions, 12 kinds of picture) and drawn by the CPU:
the list so far goes to the GPU, then the CPU draws this one into the surface. Each kind is logged with its count and pixels. It is right, but slow.
A text that is still unknown is refused, logged and reported to the switch, which goes back to Apple's renderer.
`GL_EXT_shader_framebuffer_fetch` is offered: the blend functions read what is already there, and no copies of the target are needed.

**What iOS 6.1.6's own screens use** (from imports and code of the files, not yet from a run): SpringBoard names only the filters multiplyColor and nearest;
Settings adds a gradient layer; UIKit's keyboard, alerts and reflections add shape layers (12), gradients and the blend modes destOut and plusL, which are plain
blend factors. For home, lock, opening and closing apps and Settings the only program that was missing is 12. Program 30 is called only from
`downsample_surface`; whether these screens get there is not known. A run in the emulator that logs unknown programs must confirm this list.

**Round corners.** `GL_OES_standard_derivatives` is not offered, so QuartzCore takes corners from a 256 x 256 circle with 9 mipmap levels. The levels are kept
as pictures of their own, and the engine picks one for each triangle (a draw is split where it changes). Apple mixes two levels, we take the nearer one.
`glGenerateMipmap` makes nothing.

Outside of these screens: blur in Photos and web pages, page curl (a mesh) in Maps, Calendar and Mail.

## Pixels of a home-screen swipe
Counted from the builder's lists; the layers themselves are an assumption (`test/estimate.c`), not taken from SpringBoard. 320 x 480 = 153,600 pixels, 3 strips.

| Drawn how | Layers | Drawn | Old picture loaded | In screens | Command words |
|---|---|---|---|---|---|
| whole screen, each icon | 55 | 284,976 | 0 | 1.86 | 6,858 |
| whole screen, pages as pictures | 17 | 321,088 | 0 | 2.09 | 2,754 |
| lines 20-389, each icon | 45 | 194,804 | 124,480 | 2.08 | 5,490 |
| lines 20-389, pages as pictures | 7 | 230,916 | 124,480 | 2.31 | 1,386 |

Copying the strips out comes on top (153,600 or 124,480 pixels). To be compared with the fill time measured on the phone.

## Safety
1. A normal start never loads the engine: Apple's own GLEngine and renderer are used.
2. GLEngine offers nothing unless `HD2_GL=soft` or `HD2_GL=gpu` is set, and only to backboardd and `hd2gltest`.
3. The normal way to start is the serial command `gpu ios on` (next section). Started in another way, a note is written to
   `/private/var/mobile/Library/Caches/org.htcleo.gl-try` first; if it is still there at the next start, GL is refused.
4. If the backend does not finish a list, the CPU draws the same list; after three in a row it draws everything.

## The switch (serial)
`gpu ios on` | `soft` | `off` | `s`. Needs `leo_gl=1 leo_gpu=1`. Has run in the emulator and on the phone.
When the switch is on, `kern_exec.c` hands the next start of backboardd `HD2_GL=gpu` and `DYLD_INSERT_LIBRARIES=/usr/lib/leo-gl` (the engine's place on the card); backboardd is
ended once and launchd starts it again. Nothing is saved: a restart always gives the normal system.
It goes back by itself, with the reason on the serial line, when
- 20 s after the start there is no right picture, or after 45 s no full screen with something on it;
- backboardd ends for any reason; the GPU is given up; the engine meets a program it does not know;
- a picture is wrong: lists 0-5 and then each 8th up to 119 are drawn by the CPU too, into copies. More than 3 % of the pixels off by more than 32 steps is wrong.
  The CPU's picture is then put in place before the frame is handed on.

What this cannot see: a mistake smaller than that, and mistakes in lists that are not compared.
With `leo_gl=2` (emulator only): `gpu ios trace` (CPU, unknown programs are only logged) and `gpu ios on hang|crash|black|wrong|stuck`.

## Kernel side
**Switches.** `leo_gl=1` (backboardd) or `2` (also `hd2gltest`), together with `leo_gpu=1`; without them no memory is taken and no service exists.
The caller is compared by process name only. That keeps others out by accident, not on purpose; the protection is the check of the list.

**A list.** Copied once (at most 1 MiB); every surface must be open in the caller, every buffer be its own; `hd2gl_check` with the real sizes; page table; caches
cleaned; commands; fence; at most 500 ms; caches again for what was drawn into. Refused lists are refused before anything is drawn.
If the GPU does not finish or meets a missing page, it is given up until the next start, and the memory of that list is never given back.
In that one case strips may already have been drawn and the CPU draws the list again on top: one wrong frame is possible.

**Memory.** Window 0x01000000-0x05000000, 4 KiB pages, entries: bit 0 write, bit 1 read (compared with the public Linux driver, not only with the emulator's model).
Outside of the window an address is a physical one, so the table alone is no protection: all addresses are made by the kernel, and every
fetch range is bounded. The pages of one list only, an empty page behind each piece.
Surfaces need rows of 32 pixels and a start on a page; `engine/hgl_align.c` copies the others.
Surfaces that wrap a bitmap of QuartzCore do not own its memory: the engine draws a waiting list before such a picture leaves its texture.

**What the library changes inside backboardd** (only when it was offered; `engine/gli_ios.c`):
- `-[EAGLContext swapNotification:forTransaction:onLayer:]`: the end of a frame. The list is drawn there, before the surface goes to the display.
- `IOSurfaceSetTiled` answers yes. The kernel refuses it, and QuartzCore then took a new screen page for each full redraw until all 64 surfaces were used.
- `IOSurfaceWrapClientImage` answers no: QuartzCore uploads its pictures instead of wrapping each one in a surface (64 places; when full, each try waits 1.5 s).

**Order.** (1) The small fixed fill right on the phone. (2) The serial command's rectangle and texture on the phone. (3) `hd2gltest` with `soft`, then `gpu`.
(4) backboardd in the emulator: all screens and the forced failures (`test/gl_emu.py`). (5) backboardd on the phone.

**Opcodes.** The phone's microcode (`qcom/yamato_pm4.fw`, `yamato_pfp.fw`) has a table of what it knows: in the main engine rows 736-767, four entries of
16 bits each, 2 = unknown; in the prefetcher the last 32 words, opcode and address. Read from the 72 lists and the start list:

| Opcode | | Main engine | Prefetcher |
|---|---|---|---|
| 22 | DRAW_INDX | yes | yes |
| 26 | WAIT_FOR_IDLE | yes | |
| 2b | IM_LOAD_IMMEDIATE | yes | |
| 2d | SET_CONSTANT | yes | yes |
| 3b | INVALIDATE_STATE | | yes |
| 46 | EVENT_WRITE | yes | |
| 4a | SET_SHADER_BASES | yes | |
| 4b | SET_DRAW_INIT_FLAGS | | yes |
| 52 | WAIT_REG_EQ | yes | |

The builder never writes 5f (SET_PROTECTED_MODE), which is in neither. The ring adds 37 (INDIRECT_BUFFER_PFD, prefetcher).
Register writes without an opcode (type 0) stand inside the lists: e00 before every draw; f01, e1e, d02 at the start. Mesa and the old Linux driver do the
same, but CP_INT_STATUS has an error bit for them (23), so the phone has to show that it stays clear.

## Licences
`NOTICE`: parts from forbidden-fruit (MIT, MintCarasique). `hd2gl_program.c` and `hd2gl_pm4.c`: encodings and register meanings from Mesa's freedreno (MIT); own code, its generators were not run. The Linux driver (GPL) was read for facts only. No Apple file is in this folder; `out/` is not meant for GitHub.
