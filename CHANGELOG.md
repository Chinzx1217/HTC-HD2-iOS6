# Changelog

[中文](CHANGELOG.zh-CN.md) | [Back to the main page](README.md) | [Source status](SOURCE-STATUS.md)

This page is about the source. The download under Releases is older.

## 24 December 2026, night

Written for our phone tonight. **Apart from the phone results below, seen in the emulator only.**

First results on the phone (kernel of 21:28):

- It starts and reaches the home screen.
- The screen still flickers with the faster drawing switches on.
- Bluetooth finds devices nearby, but pairing fails.

New:

- **Hardware Check** (`hd2-settings/check/`): a page under Settings > HTC HD2 that shows sensors, keys, headphone contact, earpiece, light, radio, memory card and Bluetooth chip, with short tests that end by themselves.
- **Protection after a crash** (`hd2-settings/check/daemon/`): risky switches such as GPU, Fast Drawing and Faster Touch are kept only through a normal shutdown. After a crash the phone starts with the defaults; after two in a row it starts without the GPU.
- **Airplane mode** (`statusbar/`): Settings may save its switch (`leo_air=1`), and Wi-Fi goes off and on with it.
- **Light and proximity sensor** (`light/next/`): read with a repeated START and more tries.
- **Back key closes the keyboard** (`winkey/back-keyboard/`): one press while typing closes the on-screen keyboard and does nothing else.
- **YouTube app** (`youtube/`): our own program with lists, search, favourites, history and a player that uses FFmpeg. The icon and pictures are not included.
- **Installer**: stops if `ios6/HD2DATA.BIN` (permanent storage) is on the card.

Known faults:

- The buttons of the YouTube player had to be held for about one second. The source has a change for this; it is not confirmed on the phone.
- Bluetooth pairings are not kept after a restart.
- There is no Bluetooth sound.
- Auto-brightness has no effect.
- The camera is not included.

The new kernel patches do not fit the older kernel in `kernel/` yet: see [Source status](SOURCE-STATUS.md#what-fits-the-kernel-in-this-repository).

## 24 December 2026, evening

- Source of the GPU engine, compass, accelerometer, microphone, two fingers, key light, Wi-Fi page and connection work, SD card repair, weather.
- Pages about the state of each folder and the files you must supply yourself.
