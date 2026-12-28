# Install, way back and known faults

[中文](INSTALL.zh-CN.md) | [Back to the main page](README.md) | [Changelog](CHANGELOG.md)

> The package of 28 December named below is not online yet. The newest one is on the [release page](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases).

## 1. What you need

- an HTC HD2 with MAGLDR
- a computer with [Python 3.8](https://www.python.org/downloads/) or newer
- your own RUN55 SD card (FAT32) that starts

The download has no files from Apple, HTC or Broadcom. The installer takes them from your own card:

| File | Where on the SD card | If it is missing |
|---|---|---|
| iOS system image | `ios6/ROOTFS.HFS` | the installer stops and writes nothing |
| RUN55's `IOS7` folder | `IOS7/` | add it first, RUN55 is not complete without it |
| RUN55's kernel (it holds the Wi-Fi firmware and Apple's sandbox modules) | `XNU6P/zImage` | the installer stops. You can also name the file with `--zimage FILE` |

We do not provide RUN55, and there is no guide for making it from nothing.

## 2. Prepare the SD card

1. Switch the phone off and connect the SD card to the computer with a card reader. USB Mass Storage in MAGLDR works too.
2. Note the drive. The examples use `G:`.
3. Copy the whole card to the computer as a backup.

## 3. Install

1. Download `HD2-iOS6-update-20261228.zip` and unpack it.
2. Open a command line in the unpacked folder and check first. This writes nothing:
   ```
   python install.py G: --check
   ```
3. If it says `Card is RUN55, kernel can be made`, install with your own time zone:
   ```
   python install.py G: --timezone Europe/London
   ```
4. When it says `DONE`, eject the card safely. Keep the new file `undo-….z`: you need it for the way back.

## 4. First start

1. Put the card back into the phone and start MAGLDR.
2. Choose `XNUNEW` under AD SD.
3. The first start takes longer. Wait for the lock screen.
4. About one minute after a start, all saved settings are back.

## 5. Join Wi-Fi

Open Settings > Wi-Fi, choose your network and enter its password.

The phone saves the password in `HD2WIFI.CFG` and your settings in `HD2SAVE.BIN` on the SD card. Do not share these two files.

## 6. Buttons

| Button | What it does |
|---|---|
| Volume down during the start | switches between the Apple logo and the detailed log |
| Volume up / down | volume |
| Green call key | mute; press again to turn the ringer back on |
| Back key | goes back one page inside an app, or closes the keyboard. Works on the phone |
| Hold power | shows the power-off slider |

## 7. Update

First go back with the undo file of the old version (step 8), then install the new one. The installer accepts only RUN55, or a card that already has the same version.

## 8. The way back

- To use only the old version: choose `XNU6P` in MAGLDR. If it does not behave as before, restore the system image too.
- To restore the system image (newest undo file first, if you installed more than once):
  ```
  python install.py G: --undo undo-….z
  ```
  Then choose `XNU6P` in MAGLDR.

## 9. If it does not start

1. Take the battery out, wait a few seconds, put it back and choose `XNUNEW` again.
2. Choose `XNU6P`. If the old version starts, the phone and the card are fine.
3. If that does not help, go back as in step 8, or copy your backup to the card.
4. Press volume down during the start to see the log. Take a photo of the last lines and tell us under [Issues](https://github.com/Chinzx1217/HTC-HD2-iOS6/issues). First check that your Wi-Fi name is not in the photo.

| The installer says | Meaning |
|---|---|
| `no RUN55 on this card` | `ios6/ROOTFS.HFS` was not found or has another size |
| `ios6/ROOTFS.HFS is not the one of RUN55` | the system image was changed; use the original one of RUN55 |
| `this XNU6P/zImage is not the one of RUN55` | the kernel is another one; name the original file with `--zimage` |
| `HD2DATA.BIN ... is on this card` | permanent storage is on the card, so the installer writes nothing |

## Known faults

- **The phone can freeze**: the picture stays lit and stuck, sound goes on, and the screen cannot be switched off. Take the battery out, wait a few seconds, put it back and start again. The cause is not known.
- Touch can stop while the picture still moves. It comes back after a restart, sometimes by itself after some minutes.
- Bluetooth is not included, because it needs firmware from Broadcom. On our phone headphones pair and play, but it takes more than 10 seconds to turn on and the sound is only fair.
- Photos, screenshots and the data of apps are not kept after a restart.
- The camera preview is very slow and can stop. Photos have about 0.3 megapixels, and there is no focus, video or flash.
- The radio receives no station, and calls, messages and data with a SIM card are not confirmed to work.
- Saved passwords and logins are not kept after a restart.
- A passcode for the lock screen was never tested. Please do not set one.
- YouTube loads slowly and the picture is middling.
- GPS: with the older kernel of 25 December the test page found the position; whether other apps get it is not confirmed yet. Location Services is off after every start to save the battery.
- Settings need about a minute to come back after a start.
- After a crash or a battery pull, the next start may leave the GPU off. Turn it on again in Settings > HTC HD2.
- Wi-Fi can lose the connection.
- Key vibration is missing in some places, for example on the search page.
- No Flicker may make a phone stand still. Then hold power for 10 seconds or take the battery out, and turn it off in Settings > HTC HD2.
- The repair of the notification light is not confirmed on the phone yet.

## Different from our phone

The functions marked 100% on the [main page](README.md), except Bluetooth, are in this package. The differences:

- **Kernel**: the same source as the kernel on our phone, but without our phone's Wi-Fi address, Apple's USB number, the Bluetooth firmware and the code that keeps pairings.
- The parts for i4Tools, the switch for the SIM tests, Cydia and the permanent storage are not included, so the data of apps is not kept after a restart.
- The installer makes a random Wi-Fi address for your phone.
- The background program for settings and Wi-Fi was built again from the public source, without keychain code.
- YouTube and the flashlight have icons drawn by us, and so have the source pictures in Weather. Weather and AssistiveTouch on our phone use pictures of Apple, which we cannot publish, so those versions are not in the package.
- No song and none of our wallpapers are included. You see the wallpaper of RUN55.

## Licences

The kernel is under the Apple Public Source License 2.0, FFmpeg inside the YouTube app under the LGPL 2.1, Mbed TLS for Safari under the Apache License 2.0. Maps: (c) [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors. City names contain data from [GeoNames](https://www.geonames.org) under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), changed by us. The details are in `NOTICE.txt` in the package. This project is not affiliated with Apple, HTC or Google.
