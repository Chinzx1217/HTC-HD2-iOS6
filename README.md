<p align="center"><img src="images/banner.png" alt="iOS 6 running on the HTC HD2: verbose boot, Wi-Fi, lock screen, Settings, home screen" width="100%"></p>

<h1 align="center">iOS 6 on the HTC HD2</h1>

<p align="center">
<a href="README.md"><img src="https://img.shields.io/badge/English-0A84FF?style=for-the-badge" alt="English"></a>
<a href="README.zh-CN.md"><img src="https://img.shields.io/badge/%E4%B8%AD%E6%96%87-555555?style=for-the-badge" alt="中文"></a>
<a href="https://www.paypal.com/paypalme/heybi4637?country.x=MY&amp;locale.x=en_US"><img src="https://img.shields.io/badge/PayPal-Donate-00457C?style=for-the-badge&logo=paypal&logoColor=white" alt="PayPal"></a>
</p>

<p align="center">Drivers, boot and Wi-Fi work for the iOS 6.1.6 port to the HTC HD2 (Leo, Qualcomm QSD8250)<br>
Based on the original port by <a href="https://github.com/Garysss123/xnu-hd2">Garysss123</a></p>

<h3 align="center">If you like this project, you can support it with PayPal: <a href="https://www.paypal.com/paypalme/heybi4637?country.x=MY&amp;locale.x=en_US">paypal.me/heybi4637</a></h3>

> **Work in progress**
> The newest package: [version 2026.12.26](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.26), published on the evening of 25 December 2026, with [install steps](#how-to-install).<br>
> The phone can still freeze: the picture stays stuck while the sound goes on. Read the known faults in the release first.

## Progress

Evening of 25 December 2026: **18 of 40 items work on our phone**, the others are in work.

<img src="images/progress-window.svg" width="100%" alt="18 of 40 items work; the picture shows the percentage of each">

100% means confirmed on the phone. The other percentages are our own estimate.

Some of this is newer than the [package of 25 December](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25) and **not in that package**.

[Changelog](CHANGELOG.md) | [State of every source folder](SOURCE-STATUS.md)

## Screenshots

From the emulator.

| Boot | Verbose | Lock screen |
|:---:|:---:|:---:|
| <img src="images/boot-logo.png" width="240"> | <img src="images/boot-verbose.png" width="240"> | <img src="images/lock-screen.png" width="240"> |
| **Home** | **Settings** | **Wi-Fi** |
| <img src="images/home-folder.png" width="240"> | <img src="images/settings.png" width="240"> | <img src="images/wifi.png" width="240"> |
| **Safari: Google over HTTPS** | **Wi-Fi icon, clock set from the network** | **Power off** |
| <img src="images/safari-google.png" width="240"> | <img src="images/wifi-icon-clock.png" width="240"> | <img src="images/power-off.png" width="240"> |

## How to install

Download `HD2-iOS6-update-20261226.zip` from the [release 2026.12.26](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.26).

You need:

- an HTC HD2 with MAGLDR
- an SD card that already holds **RUN55** and starts, with the folders `ios6`, `IOS7` and `XNU6P`. RUN55 is the complete build of the original port. It contains Apple files, so it is not provided here.
- a computer with [Python 3.8](https://www.python.org/downloads/) or newer

Steps:

1. Copy the whole SD card to the computer as a backup.
2. Unpack the zip and open a command line in its folder. `G:` is the drive of the card.
3. Check first. This writes nothing: `python install.py G: --check`
4. Install, with your own time zone: `python install.py G: --timezone Europe/London`
5. Keep the new file `undo-….z`. Eject the card safely and put it back into the phone.
6. In MAGLDR, choose `XNUNEW` under AD SD and wait for the lock screen.
7. Join your network in Settings > Wi-Fi.

The way back: choose `XNU6P` in MAGLDR to start the old version. `python install.py G: --undo undo-….z` puts the old system image back.

All steps, the known faults and what to do if it does not start are in the [release](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.26). What you must supply yourself: [Files you must supply yourself](SUPPLY-FILES.md).

> The phone saves the network it joins in `HD2WIFI.CFG` and your settings in `HD2SAVE.BIN`, in the root of the SD card. The first is as good as your Wi-Fi password: do not share these files.

## Buttons

| When | Button | What it does |
|---|---|---|
| During boot | Volume down | Switches between the Apple logo and the verbose log |
| After boot | Volume up / down | Volume, with the iOS volume display |
| After boot | Green call key | Mute; press again to turn the ringer back on. As on an iPhone, music keeps playing |
| After boot | Back key | Goes back one page inside an app, or closes the keyboard. A repair is included, not confirmed on the phone yet |
| After boot | Hold power | Shows the power-off slider |

## Source layout

| Folder | Contents |
|---|---|
| `kernel/` | XNU port with the HD2 drivers |
| `audio-hal/` | CoreAudio plug-in |
| `bluetooth/` | Notes and tools that enable the Bluetooth services |
| `wifi-panel/` | Wi-Fi page for Settings |
| `usb-serial/` | USB serial monitor |
| `tools/` | Build, emulator and SD card tools (Python, PowerShell) |
| `gpu-*/`, `show3/` | OpenGL ES engine, GPU driver, display |
| `compass/`, `accel/`, `multitouch/`, `mic/`, `gps/` | Sensors, touch, microphone, GPS |
| `keylight/`, `keyvib/`, `winkey/`, `search-smooth/`, `hd2-settings/` | Keys, search page, parts of the settings page |
| `standby2/`, `wifi-drop/`, `storage2/` | Standby, Wi-Fi connection, SD card repair |
| `weather/` | Weather with open-meteo.com |
| `light/`, `statusbar/` | Light and proximity sensor, notification light, airplane mode |
| `panel-start/` | Repair for the flicker |
| `youtube/` | YouTube app: own source, without icon and pictures |
| `maps/`, `switches/`, `fm/`, `voice/`, `web/` | Maps, quick switches, radio, Voice Control panel, today's encryption |
| `bootpower/`, `bootvib/`, `flicker2/`, `flicker3/`, `photovol/` | Power off by key, vibration at the start, flicker, copy of the photos |
| `shutdown/`, `bootfast/`, `multiwrite/`, `standby3/` | Power off, start, saving, standby |
| `wifi-1228/`, `home1228/`, `libhash/`, `cell/`, `cydia/` | Saved networks, home screen, SIM, settings pages |
| `music/`, `web-sites/`, `pctool/` | Music app, Safari, PC tool for songs, pictures and IPA |
| `out/` | Installer of tonight's version, for our own build only |

What works where, and which patches fit this tree: [SOURCE-STATUS.md](SOURCE-STATUS.md).

To build it yourself you need your own iOS 6.1.6 files, SDK and firmware: [Files you must supply yourself](SUPPLY-FILES.md).

## Licenses

Every file keeps its own license notice. The XNU tree is under the Apple Public Source License 2.0; see [LICENSE-NOTICE.md](kernel/LICENSE-NOTICE.md).

## Credits

- [Garysss123/xnu-hd2](https://github.com/Garysss123/xnu-hd2): the original iOS port for the HD2
- [HTC-Leo-Revival-Project](https://github.com/HTC-Leo-Revival-Project): HtcLeoPkg and qemu-hd2

No Apple firmware or root file system is included. This project is not affiliated with Apple or HTC.
