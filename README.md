<p align="center"><img src="images/banner.png" alt="iOS 6 running on the HTC HD2: verbose boot, Wi-Fi, lock screen, Settings, home screen" width="100%"></p>

<h1 align="center">iOS 6 on the HTC HD2</h1>

<p align="center">
<a href="README.md"><img src="https://img.shields.io/badge/English-0A84FF?style=for-the-badge" alt="English"></a>
<a href="README.zh-CN.md"><img src="https://img.shields.io/badge/%E4%B8%AD%E6%96%87-555555?style=for-the-badge" alt="中文"></a>
<a href="https://www.youtube.com/@xiaohei1217"><img src="https://img.shields.io/badge/YouTube-%E5%B0%8F%E9%BB%91-FF0000?style=for-the-badge&logo=youtube&logoColor=white" alt="YouTube: 小黑"></a>
</p>

<p align="center">Drivers, boot and Wi-Fi work for the iOS 6.1.6 port to the HTC HD2 (Leo, Qualcomm QSD8250)<br>
Based on the original port by <a href="https://github.com/Garysss123/xnu-hd2">Garysss123</a></p>

> **Work in progress**
> The screenshots come from the emulator. "Emulator" in the table means not confirmed on a real phone.

## Screenshots

| Boot | Verbose | Lock screen |
|:---:|:---:|:---:|
| <img src="images/boot-logo.png" width="240"> | <img src="images/boot-verbose.png" width="240"> | <img src="images/lock-screen.png" width="240"> |
| **Home** | **Settings** | **Wi-Fi** |
| <img src="images/home-folder.png" width="240"> | <img src="images/settings.png" width="240"> | <img src="images/wifi.png" width="240"> |
| **Safari: Google over HTTPS** | **Wi-Fi icon, clock set from the network** | **Power off** |
| <img src="images/safari-google.png" width="240"> | <img src="images/wifi-icon-clock.png" width="240"> | <img src="images/power-off.png" width="240"> |

## Status

| Feature | State |
|---|---|
| USB serial monitor | Phone |
| Wi-Fi: scan, password, join | Phone |
| Internet in Safari, HTTPS (Google) | Emulator |
| Clock set over Wi-Fi, newer root certificates | Emulator |
| Wi-Fi icon in the status bar | Emulator |
| Network remembered after a restart | Emulator, open network only |
| Power off | Emulator |
| apple.com | Connects, but the page stays almost blank in the iOS 6 Safari |
| Volume-down toggles logo / verbose at boot | Emulator |
| Faster boot | Phone: noticeably faster, not measured yet |
| Bluetooth services stay running | Phone: finds devices, pairing fails |
| Sound: speaker, wired headphones, system sounds, MP3 playback | Phone, next release |
| Volume keys, mute key, back key | Phone, next release |
| Vibration, charging light | Phone, next release |
| Home screen drawn by the GPU | Phone, next release; still flickers with fast drawing |
| Compass, accelerometer | Phone, next release |
| Microphone | Phone, next release |
| Light of the keys below the screen | Phone, next release |
| Weather from open-meteo.com | Emulator |
| Hardware Check page, protection after a crash | Emulator; phone test outstanding |
| Airplane mode | Emulator; phone test outstanding |
| Back key closes the keyboard | Emulator; phone test outstanding |
| YouTube app (without icon and pictures) | Emulator; phone test of this version outstanding |
| Notification light, flashlight | In progress |
| Bluetooth audio, GPS, camera | In progress, not usable yet |

Known problems:

- YouTube: the player's buttons had to be held for about one second. A change is in the source, but not confirmed on the phone.
- Bluetooth: pairings are not kept after a restart, and there is no sound.
- Auto-brightness has no effect.
- The camera is not included.
- The screen flickers with fast drawing while the GPU is on.
- Wi-Fi: the phone still loses good connections, also after the screen goes off. A correction is written, but not tested on the phone yet.
- The light sensor does not work properly yet. A new way to read it is in `light/next/`; phone test outstanding.
- An error of the SD card can turn the screen black until the next start. The repair (`storage2/sdfix/`) is tested in the emulator only.

[State of every source folder](SOURCE-STATUS.md) | [Changelog](CHANGELOG.md)

"Next release" means that it runs on our phone, and its source is here, but it is not in the download yet. This source is under development: the newest parts may not have been tested.

Apart from Wi-Fi, settings are not kept after a restart.

## Install

You need:

- an HTC HD2 with MAGLDR
- an SD card that already holds **RUN55**, with the folders `ios6`, `IOS7` and `XNU6P`. RUN55 is the complete build of this port. It contains Apple files, so it is not provided here.
- a computer with [Python 3.8](https://www.python.org/downloads/) or newer

Steps:

1. Download the zip from [Releases](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases) and unpack it.
2. Connect the SD card to the computer, or use USB Mass Storage in MAGLDR. Note the drive, for example `G:`.
3. Open a command line in the unpacked folder and check first. This writes nothing:
   ```
   python install.py G: --check
   ```
4. If there is no error, install with your own time zone:
   ```
   python install.py G: --timezone Europe/London
   ```
5. When it says `DONE`, eject the card safely.
6. Start the phone into MAGLDR and choose `XNUNEW` under AD SD.
7. Open Settings > Wi-Fi, choose your network and enter its password.

The old version `XNU6P` stays on the card and can still be started. The installer saves the data it replaces as `undo-….json`. To restore the system image:

```
python install.py G: --undo undo-….json
```

The installer gives every phone its own random MAC address.

> The phone saves the network it joins in `HD2WIFI.CFG` in the root of the SD card. That file is as good as your Wi-Fi password: do not share it.

## Buttons

| When | Button | What it does |
|---|---|---|
| During boot | Volume down | Switches between the Apple logo and the verbose log |
| After boot | Volume up / down | Volume, with the iOS volume display (next release) |
| After boot | Green call key | Mute; press again to turn the ringer back on (next release). As on an iPhone, music keeps playing |
| After boot | Back key | Goes back one page inside an app, for example in Settings. Does nothing if there is no previous page, and does not work in Photos (next release) |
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
| `light/`, `statusbar/` | Light and proximity sensor, airplane mode |
| `youtube/` | YouTube app: own source, without icon and pictures |
| `out/` | Installer of tonight's version, for our own build only |

What works where, and which patches fit this tree: [SOURCE-STATUS.md](SOURCE-STATUS.md).

To build it yourself you need your own iOS 6.1.6 files, SDK and firmware: [Files you must supply yourself](SUPPLY-FILES.md).

## Licenses

Every file keeps its own license notice. The XNU tree is under the Apple Public Source License 2.0; see [LICENSE-NOTICE.md](kernel/LICENSE-NOTICE.md).

## Support

If you like this project, please subscribe to my YouTube channel **小黑**: [youtube.com/@xiaohei1217](https://www.youtube.com/@xiaohei1217) ❤

## Credits

- [Garysss123/xnu-hd2](https://github.com/Garysss123/xnu-hd2): the original iOS port for the HD2
- [HTC-Leo-Revival-Project](https://github.com/HTC-Leo-Revival-Project): HtcLeoPkg and qemu-hd2

No Apple firmware or root file system is included. This project is not affiliated with Apple or HTC.
