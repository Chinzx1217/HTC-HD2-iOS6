# Files you must supply yourself

[中文](SUPPLY-FILES.zh-CN.md) | [Back to the main page](README.md) | [Source status](SOURCE-STATUS.md)

Apple's files, HTC's firmware and artwork and our own data are not in this repository, and we do not link to copies. Take them from your own devices, or from the original firmware for them.

## To install the release

This is what the installer of the [release of 25 December 2026](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25) needs. Its source is in `installer/`.

| What | What for | From where | Place and name | If it is missing |
|---|---|---|---|---|
| RUN55, the complete build of the original port | iOS itself, Wi-Fi firmware, sandbox modules, Apple logo | your own working RUN55 card | on the SD card: `ios6/ROOTFS.HFS`, `IOS7/`, `XNU6P/zImage` | the installer stops and writes nothing |
| RUN55's `zImage`, if it is no longer in `XNU6P` | the installer takes the Wi-Fi firmware and sandbox modules out of it | your RUN55 backup | any place: `--zimage FILE` | the installer stops |

You supply nothing else: the installer makes the boot logo from the system image on your card, a random MAC address, an empty `HD2WIFI.CFG`, and an empty `HD2SAVE.BIN` in which the phone keeps its settings. How to make a RUN55 card from your own iOS 6.1.6 files is not described here yet.

## To build from source

`WORK` is the work folder, see [folder layout](SOURCE-STATUS.md#folder-layout).

| What | What for | From where | Place and name | If it is missing |
|---|---|---|---|---|
| System image with iOS 6.1.6 | list of the system's functions, for linking; checks | your RUN55 card, `ios6/ROOTFS.HFS` | `WORK\..\RUN55\BOOT\ios6\ROOTFS.HFS` | no program for the phone can be built |
| Function list | linking | made from that image: `python wifi-panel\tools\dyldcache.py ROOTFS.HFS index wifi-panel\sdk\ios6-index.json.gz` (create `wifi-panel\sdk` first) | `WORK\wifi-panel\sdk\ios6-index.json.gz` | same |
| iOS SDK 9.3, headers only | compiling | your own copy of Apple's Xcode | the path `SDK_HEADERS` in `wifi-panel\tools\build.py` | same |
| Android NDK r23, ld64 for Windows, MSYS2 | compiler, linker | their own projects | the paths `LLVM`, `LD`, `MSYS_BIN` in `wifi-panel\tools\build.py` | same |
| Apple's AppleMatch and Sandbox modules | sandbox of iOS apps | your iOS 6 kernel; see `kernel\tools\leo-sandbox-loader\README.md` | `kernel\xnu\security\leo_photos_sandbox_payload.inc` | **the kernel does not compile** (open work) |
| Wi-Fi firmware and board table | Wi-Fi | HTC's ROM for the HD2 (`rtecdc.bin`) and the Linux board table; see `kernel\tools\leo-wifi-payload\README.md` | made by `payload.py`: `IOS6LeoWiFiPayload.inc` in `kernel\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform` | the source has a branch without it: no Wi-Fi. Not tested by us |

The GPU's microcode is in the source with its own licence. You do not need to look for it.

## For single features

| What | What for | From where | Place and name | If it is missing |
|---|---|---|---|---|
| `bcm4329.hcd`, `BCM4329B1.boot.script` | Bluetooth (in work) | Bluetooth firmware out of a ROM for your HD2; the script is described in `bluetooth\README.md` | `WORK\bt-rootfs\private\etc\bluetool\` | leave out `card_bt.py`: it stops without them. Everything else is independent of it |
| `ftp-proxy` | Weather: Apple's program that ours replaces, kept for the way back | `python wifi-panel\tools\hfs.py ROOTFS.HFS cat /usr/libexec/ftp-proxy weather\ref\ftp-proxy.apple` | `WORK\weather\ref\ftp-proxy.apple` | `card_weather.py` stops: leave Weather out |
| Apple's city lists and small source pictures | Weather: old city numbers; pictures with the right source names | `python weather\ref\peek2.py` copies them out of your image | `WORK\weather\ref\root\` | `make_cities.py` and `make_pictures.py` stop |
| `cities15000.zip` | Weather: city names | [GeoNames](https://download.geonames.org/export/dump/) (CC BY 4.0) | `WORK\weather\geonames\cities15000.zip` | `make_cities.py` stops |
| YouTube app: icon | Home screen | your own PNG pictures | `WORK\youtube\art\`: `Icon.png` (59 x 60), `Icon@2x.png` (118 x 120) | `build_app.py` builds the app without it, but `card_app.py` stops and writes nothing |
| YouTube app: start picture | shown while the app opens | your own PNG picture | `WORK\youtube\art\Default.png` (320 x 480) | same |
| YouTube app: pictures of the tab bar | the six tabs | your own PNG pictures, one colour on a clear background | `WORK\youtube\art\`: `Tab-featured.png`, `Tab-viewed.png`, `Tab-search.png`, `Tab-favorites.png`, `Tab-recent.png`, `Tab-history.png` (30 x 30), and each again as `…@2x.png` (60 x 60) | same |
| FFmpeg 7.1.6, source | YouTube app: player | [ffmpeg.org](https://ffmpeg.org/releases/) | unpacked into `WORK\youtube\dl\ffmpeg\src\`; create `WORK\youtube\out`, then `python youtube\tools\fake_ld.py --list` and `build_ffmpeg.sh ios` | `build_app.py` stops |
| HTC's flashlight pictures | flashlight app | your own pictures | no place yet: this app is not in this repository | the app is simply not there |

`build_app.py` writes the app to `youtube\out\next\`. `card_next.py` installs it from there; `card_app.py` looks in `youtube\out\`.

## Not solved yet

- There is no single command that installs all features of our phone and leaves out what is missing. Each feature has its own `card_….py`; without `--write` it only checks.
- Some of them accept only the exact file that we built: `card_mic.py`, `card_winkey.py`, and `card_gl.py --phone` compare a SHA-256. With your own build you must put your hash into the script.
- The kernel takes the search library only with the hash from its own build (`leo_search_identity.h`). Build the library first, then the kernel.
- `winkey` has no build script here yet. `winkey\back-keyboard` has one.
- `youtube\tools\card_app.py` still needs all pictures. It cannot leave out the ones you do not have.
- `out\b12_install.py` accepts only our own built files, which are not published. For your own build, use the `card_….py` of each feature.
- `hd2-settings\check\tools\card_page.py` compares the program on the card with our earlier versions (`next`, `b8`, `mem`, `b11`). Without those files it stops. `make_panel.py` and `make_daemon.py` need the older source `b11`, which is not here; their results are in `made\panel` and `daemon-src`. The repairs of 25 December were made in `daemon-src` afterwards, so `make_daemon.py` would undo them.
- Nobody has built this from a fresh copy of the repository yet. Please report what is missing.

Never publish `HD2WIFI.CFG`, your `ROOTFS.HFS`, or undo files: they hold your Wi-Fi key, Apple's files or your data.
