# Changelog

[中文](CHANGELOG.zh-CN.md) | [Back to the main page](README.md) | [Source status](SOURCE-STATUS.md)

This page is about the source. There is no download yet.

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
- Settings come back late after a start, so the home screen can show the picture of the lock screen.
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
