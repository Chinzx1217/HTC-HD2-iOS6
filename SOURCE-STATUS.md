# Source status, 28 December 2026

[中文](SOURCE-STATUS.zh-CN.md) | [Back to the main page](README.md) | [Files you must supply yourself](SUPPLY-FILES.md)

These folders are our work after the kernel tree in `kernel/`. Most are patches: `apply.py` finds each place in the kernel by its text and stops without writing if a place does not fit.

- **Phone**: runs on our HTC HD2.
- **Emulator**: passed there, not confirmed on the phone.
- **Experimental**: not proven anywhere; PC tests at most.

| Folder | What | State |
|---|---|---|
| `gpu-gl/` | our own OpenGL ES engine and the Adreno 200 driver: the GPU draws the home screen | Phone. Known problem: flicker with fast drawing. The GPU switch in Settings > HTC HD2 works on the phone |
| `gpu-rect/`, `gpu-surfaces/`, `gpu-speed/`, `gpu-memory/`, `gpu-readonly/`, `gpu-wake/`, `gpu-fpsasync/` | kernel side of the GPU, timing, less waiting | In the kernel on the phone |
| `gpu-rows/` | rows of surfaces that the GPU reads without a copy (`leo_surface_row=128`) | Emulator |
| `show3/` | two staging buffers against the flicker (`leo_show3=1`) | Experimental: PC test; built into an emulator kernel, not proven on the phone |
| `compass/` | AKM8973 compass, correction of the phone's own field, axis map | Phone |
| `accel/`, `multitouch/accel-fix/` | accelerometer; new start after a bus fault | Phone |
| `mic/` | microphone for iOS (`leo_mic=8000`) and the sound plug-in that reads it | Phone |
| `multitouch/` | two fingers (`leo_touch_multi=1`), delay measurement, slow drags (`leo_touch_slow=1`) | In the kernel on the phone. Two fingers work on the phone (25 December) |
| `keylight/` | light of the five keys | In the kernel on the phone, starts there |
| `keyvib/` | short vibration for the on-screen keyboard | In the kernel on the phone, off until chosen; vibration itself not confirmed |
| `standby2/` | faster screen on/off (`leo_offfast=1`) | Experimental: PC test. In the kernel on the phone, but not switched on there |
| `search-smooth/` | search page without stutter | On the phone. The kernel's guard switched it off there after a crash at least once |
| `wifi-panel/next/` | Wi-Fi page with details, "Forget this Network", renew lease | On the phone; "forget" was tested in the emulator |
| `wifi-drop/` | log of Wi-Fi events, `hold`: ask the radio before giving a connection up, `lock`: leave the network with the screen off | The log and `lock` are on the phone. The phone log of 24 December shows many false "link down" events that ended good connections. The correction (`fix`) has passed PC tests, not the phone |
| `storage2/sdfix/` | the SD card comes back after an error. Before, one error could make the card, and with it the screen, go away until the next start | Emulator only, with forced errors |
| `winkey/` | Windows key with an action of your choice | Experimental: PC test, built into an emulator kernel |
| `weather/` | Apple's Weather app with data from open-meteo.com | Emulator, and a PC test |
| `hd2-settings/mem/` | parts of the settings page: memory, GPS switch | Experimental. Not the whole page: the base of the page is not here yet |
| `gps/` | GPS for iOS (`leo_gps=1`) | The GPS test on the phone receives. The Location Services switch does not work |
| `hd2-settings/check/` | Hardware Check, risky switches that are kept only through a normal shutdown (`kern.leocheck`). `made/panel/` and `daemon-src/` are the whole settings page and its program. `test/start/` tests on the PC how pictures and settings come back | Hardware Check, the GPU switch and the right home picture from the first moment: phone. Protection after a crash: emulator only |
| `statusbar/` | airplane mode: `kernel/apply.py` (`leo_air=1`) and a small program that switches Wi-Fi with it | Phone |
| `light/next/` | light and proximity sensor. `leo_als=1` only reads, `leo_als=2` gives iOS the values, `leo_prox=1` proximity | Emulator and PC tests; phone test outstanding. Auto-brightness has no effect |
| `light/led/` | the kernel makes the blink of the notification light itself; on the phone, the microcontroller's own blink gave no light | Being tested on the phone |
| `panel-start/` | against the flicker: no start command for each new picture. Goes on top of `show3/` | Being tested on the phone |
| `winkey/back-keyboard/` | the back key closes the on-screen keyboard | On the phone the back key did not work with this version. A repair, not in this source yet, is being tested |
| `youtube/` | YouTube app with its own player | Phone: plays films, a bit choppy; loading is slow; the picture always lies on its side. The player's buttons had to be held for about one second; a change is in the source, not confirmed on the phone |
| `bootpower/` | power key: hold 5 seconds during the start, or 10 seconds later, to switch off | Emulator |
| `bootvib/` | two short vibrations at every start (`leo_vib_start=1`) | Experimental: PC tests, not confirmed on a phone |
| `flicker2/`, `flicker3/` | two more repairs for the flicker, both off until chosen | Experimental: PC tests, not confirmed on a phone |
| `switches/` | quick switches in the bar of running apps | Emulator |
| `maps/` | our own map app. The pictures are drawn by `tools/draw_art.py` | Emulator |
| `web/` | TLS 1.2 and 1.3 for the network code of iOS 6, with Mbed TLS | Emulator |
| `voice/` | repair of the Voice Control panel | In test, only PC tests recorded. Understanding speech is not confirmed |
| `weather/place/` | finds your place for the Weather app | In test, not confirmed on a phone |
| `fm/` | FM radio: kernel part and our own app | The app opens in the emulator. Reception is not tested |
| `photovol/` | saves the pictures of the phone before the system file changes, and puts them back | Experimental: PC tests, not confirmed on a phone. It needs a file tool that is not here yet |
| `light/smooth/`, `light/auto/` | automatic brightness in small steps (`leo_als=3`) | Experimental: PC tests, not confirmed on a phone |
| `light/accel/`, `light/i2c/`, `light/touchbus/` | tilt sensor without long pauses, repairs of the bus it shares with the touch panel | Experimental: PC tests, not confirmed on a phone |
| `shutdown/apply.py` | normal power off: the threads of launchd are held after the disks are written, failed card reads are tried again, each phase is logged. Needs `copypv.patch`; it takes the place of `launchd-shutdown.patch` of 27 December. `longsave.py`: waits as long as saving goes on | Emulator: from the lock screen to the end, storage whole. The kernel with it has been on our phone since 28 December; the time it takes there is not measured. `longsave.py`: not tested |
| `multiwrite/` | faster saving into the storage file: eight sectors in one write, read back and compared (`leo_sd_mwrite=1`) | Experimental, off by default |
| `bootfast/` | the display service starts once and not twice | Experimental, not timed on the phone |
| `standby3/` | log of what keeps the phone awake with the screen off, two timers fewer | In a kernel for the emulator; the saving is not measured |
| `compass/smooth/` | 40 compass values a second, and a disc that turns without swinging back | PC model only, not seen on iOS |
| `wifi-1228/` | page of its own for the saved networks; another saved network is joined when one is lost; fewer searches while joined; activity wheel beside the Wi-Fi sign | PC test of the rules. Not confirmed on the phone |
| `home1228/` | a flip clock with weather on the home screen (code only, the pictures are not included); seconds in the clock; Wi-Fi name, signal number, weather, battery percent and network speed in the status bar; five icons in the dock; 19 page effects; hide apps; delete installed apps with the X; lyrics on the lock screen; icons in the right shape. `assistive/` corrects the shape of the AssistiveTouch pictures from your own system | Compiled; not confirmed on the phone. All off by default except the shape of the icons and the X |
| `libhash/` | two places in the kernel for the hash of the home screen library, and a second path with a way back | In a kernel for the emulator |
| `cell/auto/` | the SIM starts by itself (`leo_modem2=2`), a switch for it, "No SIM", 2G / 3G, search for networks | PC test with a made-up modem. Never tried on the phone or in the emulator. **Calls, SMS and data still do not work** |
| `cydia/apn-carriers/` | the pages Mobile Data and Extras in Settings > HTC HD2 | Compiled; not confirmed on the phone |
| `fm/` (changed) | Radio 1.1: number and unit in the middle, nothing on the main thread waits for the chip | Compiled; not confirmed on the phone. Reception is still not solved |
| `maps/next/` | Maps 1.2, closer to the look of iOS 6. Apple's pictures are read from your own system at run time and are not here | Compiled; not confirmed on the phone |
| `weather/yahoo/` | puts Apple's own pictures of the Weather app back, from your own system. The data still comes from Open-Meteo | PC check |
| `music/ios6/` | Apple's own Music app with our songs, lyrics and import | Emulator: the first import took no song; the repair is compiled only |
| `camera/next9/`, `next9b/`, `next10/`, `next11/` | camera: preview and photos from the middle of the sensor (about 0.3 megapixels), then two steps to make it faster. The button for the front camera says that this phone has none | An older version showed the preview on our phone, very slowly and with stops, and one photo was seen. `next10/` and `next11/` are not tried on a phone. No video, focus or flash |
| `smooth60/` | an option for smoother moving pictures | Not confirmed on the phone |
| `web-sites/` | Safari: search engines that answer, a folder of sites that work, repairs for new pages, reading mode | Card rehearsal in the emulator for the search engines; page repairs: PC tests only |
| `pctool/` | the PC tool for songs, pictures and IPA files (Windows), for cards with and without permanent storage | Tested with copies of a card on a PC. Not tried with the card of a phone; no installed IPA has been started on iOS |
| `out/b12_install.py` | puts tonight's version on the card, with a way back | For our own build only: it compares SHA-256 values, and those built files are not published |

Notes inside the scripts were written while we worked, so a remark like "not tested yet" there can be older than this table.

The folders added on 25 December are not in the package of 25 December and were not tried on the kernel tree of this repository. Today's new source for the camera, GPS, SIM card and hardware video decoding, and the main part of keeping photos after a restart, is not here yet.

The folders of 28 December (from `shutdown/apply.py` to `pctool/`) were not tried on the kernel tree of this repository either. Some of their scripts name files that are not here: built programs, pictures of Apple, card images and emulator helpers. `wifi-1228/daemon/make.py` and `cell/auto/v2/make_daemon.py` need the build script of our background program, which is not public because it also contains the keychain part.

**Described only, the source is not here:** on our phone the keys of paired Bluetooth devices can also be kept on the memory card, so that headphones connect again after a restart. That part handles secret keys, like the keychain part, so neither is public nor in a package.

## Folder layout

The scripts were written for our work folder. Make the same layout (junctions are enough):

| The scripts look for | In this repository |
|---|---|
| `WORK\xnu-hd2\` | `kernel/` |
| `WORK\bt-rootfs\` | `bluetooth/` |
| `WORK\..\source\xnu-hd2\` | `kernel/` |
| `WORK\<name>\` | the folder with the same name |

Paths of compilers (`E:\Tools\...`) stand at the top of the scripts; change them to yours.

## What fits the kernel in this repository

Tried on 24 December on a copy of this tree, one after another, in this order. "Fits" means that every place was found and written, not that a kernel was built from it:

1. `accel/tools/patch_accel.py --apply`
2. `compass/apply.py`, `compass/apply_fake.py`
3. `multitouch/apply.py`, `multitouch/swipe-fix/apply.py`
4. `wifi-drop/apply.py`, `wifi-drop/hold/apply.py`, `wifi-drop/fix/apply.py`
5. `wifi-panel/next/kernel/apply.py`
6. `storage2/sdfix/apply.py`

`gpu-rect/apply.py` was only checked: it finds all its places.

Tonight's five patches (`light/next/apply.py`, `light/led/apply.py`, `panel-start/apply.py`, `statusbar/kernel/apply.py`, `hd2-settings/check/kernel/apply_check.py`) were checked against this tree too: none of them fits it. On our own tree they go in this order: light sensor, Hardware Check, then the notification light. No kernel was built from this repository.

The other patches need parts of our tree that are not published yet (standby, settings page, modem, USB, changes to display and sound). They are here to be read, and will not apply to this tree. Publishing the missing parts is open work.

## Sources and licences

- GPU: see `gpu-gl/NOTICE` (forbidden-fruit and Mesa freedreno, both MIT).
- YouTube app: own code. It uses FFmpeg 7.1.6 (LGPL 2.1) as a library; FFmpeg is not in this repository. If you give the built app to others, follow the LGPL. Lists and films come from public [yt2009](https://github.com/ftde0/yt2009) servers of other people, over plain HTTP: they see your IP address, your search words and what you watch. The addresses stand at the top of `youtube/app/HD2OnlineSource.m`; you can enter your own server there. We do not run these servers. This project has no connection with YouTube or Google.
- Root certificates in `roots.inc`: Mozilla's list, taken from certifi (MPL 2.0).
- Weather data by [Open-Meteo.com](https://open-meteo.com/), CC BY 4.0. City names by [GeoNames](https://www.geonames.org/), CC BY 4.0.
- Pin numbers, register addresses and times of the phone were read from the GPL Linux kernel for the HTC Leo; its code was not copied.
