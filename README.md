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
> The first package is out: [release of 25 December 2026](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25), with [install steps](#how-to-install).<br>
> The phone can still freeze: the picture stays stuck while the sound goes on. Read the known faults in the release first.

## Progress

State of 25 December 2026: **22 of 45 functions work on our phone**, 6 more work partly.

<img src="images/progress.svg" width="100%" alt="Works 22, Partly 6, Emulator only 7, In work 10">

<table>
<tr><td nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; <b>Works</b></td><td align="right"><b>22</b></td><td>confirmed on our phone</td></tr>
<tr><td nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; <b>Partly</b></td><td align="right"><b>6</b></td><td>works on the phone, with a known fault</td></tr>
<tr><td nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; <b>Emulator only</b></td><td align="right"><b>7</b></td><td>passed in the emulator, not confirmed on the phone</td></tr>
<tr><td nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; <b>In work</b></td><td align="right"><b>10</b></td><td>being written, repaired or tested</td></tr>
</table>

**In the release, not confirmed on the phone yet:** repairs for the back key and the notification light.<br>
**Next:** the freeze, Bluetooth music without gaps, GPS, pictures from the real camera, Safari with more websites, screenshots in Photos.

[Changelog](CHANGELOG.md) | [State of every source folder](SOURCE-STATUS.md)

## Functions

A star * marks what is newer than the [package of 25 December](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25). **It is not in that package.**

<table>
<tr><th align="left">System</th><th align="left">State</th></tr>
<tr><td width="640"><img src="images/icons/start.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Starts to the home screen</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/touch.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Touch</b><br>One finger</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/power.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Home and power keys</b><br>Screen off and on. Switching the phone off was seen in the emulator only</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/poweroff.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Power off and restart with keys *</b><br>Power key: 5 seconds during the start or 10 seconds later switches off. Home and power for 10 seconds restarts. Passed in the emulator, not yet confirmed on a phone</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Emulator only</td></tr>
<tr><td width="640"><img src="images/icons/battery.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Battery and charging</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/check.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Hardware Check</b><br>Tests the parts of the phone, in Settings</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/settings.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Settings kept after a restart</b><br>The home screen shows the right picture from the first moment</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/shield.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Protection after a crash</b><br>Starts again with safe settings</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Emulator only</td></tr>
<tr><td width="640"><img src="images/icons/clock.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Clock set over Wi-Fi</b></td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Emulator only</td></tr>
<tr><td width="640"><img src="images/icons/voice.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Voice Control *</b><br>Opens. The repaired panel is in test, and understanding speech is not confirmed yet</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><td width="640"><img src="images/icons/switches.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Quick switches *</b><br>Press Home twice and swipe: Wi-Fi, Bluetooth, GPS, brightness, volume. Passed in the emulator, not yet confirmed on a phone</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Emulator only</td></tr>
<tr><td width="640"><img src="images/icons/screenshot.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Screenshots in Photos *</b><br>The phone takes them, but they do not appear in Photos yet. A repair is being tested</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><td width="640"><img src="images/icons/photos.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Photos kept after a restart *</b><br>On a phone they are gone after a restart now. A repair passed in the emulator, not yet confirmed on a phone</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Emulator only</td></tr>
<tr><th align="left">Picture</th><th align="left">State</th></tr>
<tr><td width="640"><img src="images/icons/picture.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Home screen drawn by the GPU</b><br>With a switch in Settings &gt; HTC HD2</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/fast.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Faster Picture</b><br>Smooth now. It still flickers a little when you use the phone quickly</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Partly</td></tr>
<tr><td width="640"><img src="images/icons/film.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Video played by the hardware</b></td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><th align="left">Sound</th><th align="left">State</th></tr>
<tr><td width="640"><img src="images/icons/speaker.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Speaker</b><br>System sounds and MP3</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/headphones.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Wired headphones</b><br>Music may go on when they are pulled out</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/mic.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Microphone</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/vibrate.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Vibration</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/btsound.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Bluetooth music *</b><br>Plays through real headphones, but with gaps. A repair is being tested</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Partly</td></tr>
<tr><th align="left">Connections</th><th align="left">State</th></tr>
<tr><td width="640"><img src="images/icons/wifi.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Wi-Fi</b><br>Finds networks and joins with a password</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/airplane.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Airplane mode</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/globe.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Safari</b><br>Opens websites, but many do not load because they need newer encryption. A repair passed in the emulator, not yet confirmed on a phone *</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Partly</td></tr>
<tr><td width="640"><img src="images/icons/bluetooth.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Bluetooth pairing *</b><br>Pairs and connects with real headphones. Pairing is not kept after a restart yet</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/gps.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>GPS</b><br>Not reliable yet: it found satellites before and finds none now. A repair comes with the next kernel *. Location Services is off after every start to save the battery</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Partly</td></tr>
<tr><td width="640"><img src="images/icons/usb.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>USB serial monitor</b><br>For development</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/data.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Mobile data, 2G and 3G *</b><br>Written, not tried yet</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><td width="640"><img src="images/icons/phone.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Calls and SMS *</b><br>Begun</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><th align="left">Sensors and camera</th><th align="left">State</th></tr>
<tr><td width="640"><img src="images/icons/compass.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Compass and accelerometer</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/light.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Auto-brightness *</b><br>Written, not yet confirmed on a phone</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><td width="640"><img src="images/icons/proximity.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Proximity sensor</b><br>The phone sees near and far. No app uses it yet</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Partly</td></tr>
<tr><td width="640"><img src="images/icons/fingers.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Two fingers</b><br>The phone follows two fingers at once</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/camera.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Camera *</b><br>The Camera app works in the emulator with a test picture. No picture from the real camera yet</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><th align="left">Keys and lights</th><th align="left">State</th></tr>
<tr><td width="640"><img src="images/icons/volume.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Volume keys and mute key</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/keylight.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Light of the keys</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/charge.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Charging light</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/back.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Back key</b><br>A repair is included, not confirmed on the phone yet</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><td width="640"><img src="images/icons/bell.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Notification light</b><br>A repair is included, not confirmed on the phone yet</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><td width="640"><img src="images/icons/torch.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Flashlight</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><th align="left">Apps</th><th align="left">State</th></tr>
<tr><td width="640"><img src="images/icons/video.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>YouTube</b><br>Plays films, a bit choppy. Loads slowly, and the picture always lies on its side. A new version with an upright picture and the page below it works in the emulator *</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Partly</td></tr>
<tr><td width="640"><img src="images/icons/weather.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Weather</b><br>Data from open-meteo.com. Finding your place by itself is in test *</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Works</td></tr>
<tr><td width="640"><img src="images/icons/maps.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Maps *</b><br>Our own app in the look of the original, with maps from OpenStreetMap. Passed in the emulator, not yet confirmed on a phone</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Emulator only</td></tr>
<tr><td width="640"><img src="images/icons/radio.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>FM radio *</b><br>Our own app. Plug in wired headphones: their cable is the antenna. The app opens in the emulator; reception is not tested yet</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; In work</td></tr>
<tr><td width="640"><img src="images/icons/package.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Cydia *</b><br>Opens in the emulator, not yet confirmed on a phone</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; Emulator only</td></tr>
</table>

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

Download `HD2-iOS6-update-20261225.zip` from the [release of 25 December 2026](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25).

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

All steps, the known faults and what to do if it does not start are in the [release](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25). What you must supply yourself: [Files you must supply yourself](SUPPLY-FILES.md).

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
| `out/` | Installer of tonight's version, for our own build only |

What works where, and which patches fit this tree: [SOURCE-STATUS.md](SOURCE-STATUS.md).

To build it yourself you need your own iOS 6.1.6 files, SDK and firmware: [Files you must supply yourself](SUPPLY-FILES.md).

## Licenses

Every file keeps its own license notice. The XNU tree is under the Apple Public Source License 2.0; see [LICENSE-NOTICE.md](kernel/LICENSE-NOTICE.md).

## Credits

- [Garysss123/xnu-hd2](https://github.com/Garysss123/xnu-hd2): the original iOS port for the HD2
- [HTC-Leo-Revival-Project](https://github.com/HTC-Leo-Revival-Project): HtcLeoPkg and qemu-hd2

No Apple firmware or root file system is included. This project is not affiliated with Apple or HTC.
