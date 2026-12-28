# Changelog

[中文](CHANGELOG.zh-CN.md) | [Back to the main page](README.md) | [Source status](SOURCE-STATUS.md)

The newest package is [version 2026.12.26](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.26), published on the evening of 25 December 2026. It adds Maps, the Radio app, quick switches, screenshots in Photos, auto-brightness, the new YouTube and faster Wi-Fi receiving. What was tested is in its text.

The first package is the [release of 25 December 2026](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25).

## 28 December 2026

Source only, no new package yet. What was tested is in the table of [SOURCE-STATUS](SOURCE-STATUS.md); most of it is **not confirmed on the phone**.

- Power off: normal shutdown again instead of the red screen (`shutdown/`).
- Wi-Fi: saved networks on a page of their own, and another saved network is joined when one is lost (`wifi-1228/`).
- Home screen and status bar: icons in the right shape; seconds, five dock icons and page effects as options (`home1228/`).
- SIM: starts by itself, with a switch, 2G / 3G and a search for networks (`cell/auto/`, `cydia/apn-carriers/`). Calls, SMS and data still do not work.
- Radio, Maps, Weather, Music and Compass: closer to iOS 6 and smoother (`fm/`, `maps/next/`, `weather/yahoo/`, `music/ios6/`, `compass/smooth/`).
- Safari: search engines that answer and repairs for new pages (`web-sites/`).
- Start, saving and standby: `bootfast/`, `multiwrite/`, `standby3/`.
- PC tool for songs, pictures and IPA files (`pctool/`).

## 26 December 2026, evening: Mobile Data page

The Mobile Data settings add-on updates five files. The Carriers page uses the kernel search interface when available. B17 shows its availability. Network type is saved only.

- Mobile Data now works like on an ordinary phone: a list of access points with a tick at the one in use, add, edit and delete, and Network Type (3G/2G, 3G only, 2G only). U Mobile, Celcom and Digi are there to start with; an APN saved earlier is kept.
- **Stored only, the phone does not use them yet:** Network Type, Proxy, Port, Server, MMSC, MMS proxy, MMS port, MCC, MNC, authentication type and APN type. APN protocol is always IPv4. A saved password is not used after a restart.

## 26 December 2026, evening: SIM

Source only (`cell/safe2`). It is switched off in the package.

- Seen on our phone: the modem stayed up through all six test steps with `AT@BRIC=0` sent before the first `AT+CFUN`. The radio went on and the SIM was read ("present, ready"), with a signal of about -80 dBm.
- **Calls, SMS and data do not work yet.** The network refused the registration ("denied"). The cause is not known; another operator's SIM has not been tried.
- Changed: step 6 now also passes when the modem answers that the SIM cannot be read. With the radio off the SIM has no power, so the step could not pass before.

## 25 December 2026, evening

None of this is in the package of 25 December.

Confirmed on our phone: Maps with search, Voice Control, the back key, auto-brightness, the proximity sensor, screenshots saved in Photos, music that stops when the headphones are pulled out, and a GPS position in Hardware Check.

New source, not confirmed on the phone:

- **Wi-Fi speed** (`web/kernel`): the driver dropped received data in bursts. Checked on the computer only.
- **Camera** (`camera`): the sensor and its power answer on the phone. No picture yet. Do not run `camera count` without the parts in `camera/next6`: the phone can freeze.
- **Mobile data, calls and SMS** (`cell`): **do not switch this on.** Opening the modem's AT channel was followed by a modem reset both times. Wi-Fi, Bluetooth, sound and power off then stay away until the battery is taken out.
- **Protection when the modem is down** (`modem-down`), **hardware video decoding** (`vdec-next`), **GPS for apps** (`gps`), **storage and Cydia** (`cydia`), **screenshots** (`screenshot`), and the full settings page (`hd2-settings/common2`).

## 25 December 2026, afternoon

Except for two fingers, none of this is in the package of 25 December.

Confirmed on our phone:

- **Bluetooth pairing**: Pairs and connects with real headphones. Pairing is not kept after a restart yet.
- **Two fingers**: The phone follows two fingers at once.

Still in test:

- **Bluetooth music**: Plays through real headphones, but with gaps. A repair is being tested.
- **Auto-brightness**: Written, not yet confirmed on a phone.
- **Power off and restart with keys**: Power key: 5 seconds during the start or 10 seconds later switches off. Home and power for 10 seconds restarts. Passed in the emulator, not yet confirmed on a phone.
- **Weather**: Data from open-meteo.com. Finding your place by itself is in test.
- **Maps**: Our own app in the look of the original, with maps from OpenStreetMap. Passed in the emulator, not yet confirmed on a phone.
- **Voice Control**: Opens. The repaired panel is in test, and understanding speech is not confirmed yet.
- **Quick switches**: Press Home twice and swipe: Wi-Fi, Bluetooth, GPS, brightness, volume. Passed in the emulator, not yet confirmed on a phone.
- **Screenshots in Photos**: The phone takes them, but they do not appear in Photos yet. A repair is being tested.
- **Safari**: Opens websites, but many do not load because they need newer encryption. A repair passed in the emulator, not yet confirmed on a phone.
- **FM radio**: Our own app. Plug in wired headphones: their cable is the antenna. The app opens in the emulator; reception is not tested yet.
- **Cydia**: Opens in the emulator, not yet confirmed on a phone.
- **Photos kept after a restart**: On a phone they are gone after a restart now. A repair passed in the emulator, not yet confirmed on a phone.

## 25 December 2026, after the package

None of the new parts below is in the package of 25 December.

Confirmed on our phone:

- Weather works. It does not find your place by itself yet.
- Wi-Fi works well.
- Faster Picture is smooth now. It still flickers a little when the phone is used quickly.
- Safari works, but many websites do not load because they need newer encryption. A repair is being tested.
- The proximity sensor sees near and far. No app uses it yet.

New, passed in the emulator only:

- Bluetooth pairing and Bluetooth sound, with short gaps in the music. On the phone pairing failed before; the repaired version is not on it yet.
- A new version of the YouTube app with an upright picture and the page below it.

In work: Voice Control, Camera, mobile data over 2G and 3G, calls and SMS, our own Maps and FM radio apps, screenshots in Photos, photos kept after a restart, Cydia.

## 25 December 2026

**First package** ([release](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25)): it updates a RUN55 card. It was tested in the emulator. Its kernel was built anew without our phone's address, Apple's USB number, Bluetooth firmware and keychain code, and has not run on a real phone yet. Bluetooth is not included.

New in the installer: Bluetooth is out, and it makes an empty `HD2SAVE.BIN`. Without that file the phone keeps no settings.

Seen on our phone:

- It can freeze: the picture stays lit and stuck, sound goes on, and the screen cannot be switched off. The cause is not known.
- Touch can stop while the picture still moves.
- Wired headphones work.
- Voice Control closes at once, screenshots do not appear in Photos, and GPS finds no satellites now, though it did before.

Works on the phone:

- **The home screen shows the right picture from the first moment.** The two default pictures are now made before the settings come back, and a picture you chose replaces them.
- **The GPU switch** in Settings > HTC HD2 is on after a start and can be used.

Also new in the source (`hd2-settings/check/daemon-src/`), tested on the PC only:

- If the settings come back later than the home screen waits, it is told to read its pictures again.
- The default lock screen picture is no longer saved as if you had chosen it.
- If the memory card cannot be read at a start, nothing is written over the saved settings. If the newer save is damaged, the older one is used.

Changed in the source, no result from the phone yet:

- Location Services is off after every start to save the battery. While the phone runs, it stays as you set it.
- Faster Picture is off by default, because it makes the screen flicker. The boot argument `leo_show3_on=1` turns it on by default.

The PC tests are in `hd2-settings/check/test/start/`.

## 24 December 2026, night

Written for our phone tonight. **Apart from the phone results below, seen in the emulator only.**

Results on the phone, 24 December (version B12):

- It starts and reaches the home screen. Airplane mode works.
- Hardware Check was used on the phone. All parts were reported normal, except the blink of the notification light (no light) and the headphones: left and right sound the same, like mono.
- A film plays in the YouTube app. It is a bit choppy, loading is slow, and the picture always lies on its side.
- The GPS test receives, but the Location Services switch does not work.
- The back key does not work.
- Faster Picture makes the screen flicker.
- Bluetooth finds devices nearby, but pairing fails.

On the phone since 23:19, no result yet: repairs for the flicker, the headphones, the back key and the notification light.

New:

- **Hardware Check** (`hd2-settings/check/`): a page under Settings > HTC HD2 that shows sensors, keys, headphone contact, earpiece, light, radio, memory card and Bluetooth chip, with short tests that end by themselves.
- **Protection after a crash** (`hd2-settings/check/daemon/`): risky switches such as GPU, Fast Drawing and Faster Touch are kept only through a normal shutdown. After a crash the phone starts with the defaults; after two in a row it starts without the GPU.
- **Airplane mode** (`statusbar/`): Settings may save its switch (`leo_air=1`), and Wi-Fi goes off and on with it.
- **Light and proximity sensor** (`light/next/`): read with a repeated START and more tries.
- **Back key closes the keyboard** (`winkey/back-keyboard/`): one press while typing closes the on-screen keyboard and does nothing else.
- **YouTube app** (`youtube/`): our own program with lists, search, favourites, history and a player that uses FFmpeg. The icon and pictures are not included.
- **Repair for the blink of the notification light** (`light/led/`): the kernel now switches the green light on and off itself, instead of asking the microcontroller to blink. Being tested on the phone.
- **Repair for the screen flicker** (`panel-start/`): a new picture no longer gives the panel a start command, as in HTC's driver for this panel. The old way is the boot argument `leo_panel_start=1` or the serial command `fps start 1`. Being tested on the phone.
- **Installer**: stops if `ios6/HD2DATA.BIN` (permanent storage) is on the card.

Known faults:

- Headphones: left and right sound the same.
- YouTube: films are a bit choppy and load slowly; the picture always lies on its side.
- The screen flickers with Faster Picture, the back key does not work, and the notification light does not blink.
- Settings come back late after a start, so the home screen can show the picture of the lock screen. Repaired on 25 December, see above.
- The Location Services switch does not work.
- The buttons of the YouTube player had to be held for about one second. The source has a change for this; it is not confirmed on the phone.
- Bluetooth: pairing fails.
- There is no Bluetooth sound.
- Auto-brightness has no effect.
- The camera is not included.

The new kernel patches do not fit the older kernel in `kernel/` yet: see [Source status](SOURCE-STATUS.md#what-fits-the-kernel-in-this-repository).

## 24 December 2026, evening

- Source of the GPU engine, compass, accelerometer, microphone, two fingers, key light, Wi-Fi page and connection work, SD card repair, weather.
- Pages about the state of each folder and the files you must supply yourself.
