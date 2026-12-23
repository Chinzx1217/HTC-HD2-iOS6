<p align="center"><img src="images/banner.png" alt="iOS 6 running on the HTC HD2: verbose boot, Wi-Fi, lock screen, Settings, home screen" width="100%"></p>

<h1 align="center">iOS 6 on the HTC HD2</h1>

<p align="center">Drivers, boot and Wi-Fi work for the iOS 6.1.6 port to the HTC HD2 (Leo, Qualcomm QSD8250)<br>
让 2009 年的 HTC HD2 跑 iOS 6.1.6：驱动、开机、Wi-Fi 的修复与优化</p>

<p align="center"><a href="https://www.youtube.com/@xiaohei1217"><img src="https://img.shields.io/badge/YouTube-%E5%B0%8F%E9%BB%91-FF0000?style=for-the-badge&logo=youtube&logoColor=white" alt="YouTube: 小黑"></a></p>

> **Work in progress · 开发中**
> The screenshots come from the emulator. "Emulator" in the table means not confirmed on a real phone.
> 截图来自模拟器。表中写“模拟器”的项目，还没有在真机上确认。

## Screenshots · 截图

| Boot · 开机 | Verbose · 详细日志 | Lock screen · 锁屏 |
|:---:|:---:|:---:|
| <img src="images/boot-logo.png" width="240"> | <img src="images/boot-verbose.png" width="240"> | <img src="images/lock-screen.png" width="240"> |
| **Home · 主屏幕** | **Settings · 设置** | **Wi-Fi · 无线网络** |
| <img src="images/home-folder.png" width="240"> | <img src="images/settings.png" width="240"> | <img src="images/wifi.png" width="240"> |
| **Safari: Google over HTTPS · 用 HTTPS 打开 Google** | **Wi-Fi icon, clock set from the network · Wi-Fi 图标，联网自动对时** | **Power off · 关机** |
| <img src="images/safari-google.png" width="240"> | <img src="images/wifi-icon-clock.png" width="240"> | <img src="images/power-off.png" width="240"> |

## Status · 进度

| Feature | 功能 | State · 状态 |
|---|---|---|
| USB serial monitor | USB 串口调试 | Phone · 真机可用 |
| Wi-Fi: scan, password, join | Wi-Fi：扫描、密码、连接 | Phone · 真机可用 |
| Internet in Safari, HTTPS (Google) | Safari 上网，HTTPS（Google） | Emulator · 模拟器 |
| Clock set over Wi-Fi, newer root certificates | 联网自动对时，新的根证书 | Emulator · 模拟器 |
| Wi-Fi icon in the status bar | 状态栏 Wi-Fi 图标 | Emulator · 模拟器 |
| Network remembered after a restart | 重启后记住 Wi-Fi | Emulator, open network only · 模拟器，只测过无密码网络 |
| Power off | 关机 | Emulator · 模拟器 |
| apple.com | 打开 apple.com | Connects, but the page stays almost blank in the iOS 6 Safari · 能连接，但在 iOS 6 的 Safari 里几乎空白 |
| Volume-down toggles logo / verbose at boot | 开机时音量下键切换苹果标志与日志 | Emulator · 模拟器 |
| Faster boot | 加快开机 | Phone: noticeably faster, not measured yet · 真机明显变快，还没测数字 |
| Bluetooth services stay running | 蓝牙服务持续运行 | Emulator; pairing not tested · 模拟器，配对未测 |
| Sound | 声音 | In progress: the speaker route activates, but boot then stops at the logo · 开发中：扬声器线路已接通，但开机会停在标志 |
| Wired headphones | 有线耳机 | Driver written, not tested · 驱动已写，未测试 |
| Microphone, camera, faster graphics | 麦克风、相机、图形加速 | Not working yet · 尚未完成 |

## Source layout · 源码目录

| Folder | Contents |
|---|---|
| `kernel/` | XNU port with the HD2 drivers |
| `audio-hal/` | CoreAudio plug-in |
| `bluetooth/` | Notes and tools that enable the Bluetooth services |
| `wifi-panel/` | Wi-Fi page for Settings |
| `usb-serial/` | USB serial monitor |
| `tools/` | Build, emulator and SD card tools (Python, PowerShell) |

You need your own iOS 6.1.6 files, SDK and Wi-Fi firmware to build and run it. 编译和运行需要自备 iOS 6.1.6 文件、SDK 和 Wi-Fi 固件。

## Licenses · 授权

Every file keeps its own license notice. The XNU tree is under the Apple Public Source License 2.0; see [LICENSE-NOTICE.md](kernel/LICENSE-NOTICE.md).

## Support · 支持

If you like this project, please subscribe to my YouTube channel **小黑**: [youtube.com/@xiaohei1217](https://www.youtube.com/@xiaohei1217) ❤

喜欢这个项目的话，欢迎订阅我的 YouTube 频道 **小黑**：[youtube.com/@xiaohei1217](https://www.youtube.com/@xiaohei1217) ❤

## Credits · 致谢

- [Garysss123/xnu-hd2](https://github.com/Garysss123/xnu-hd2): the original iOS port for the HD2 · 原始移植
- [HTC-Leo-Revival-Project](https://github.com/HTC-Leo-Revival-Project): HtcLeoPkg and qemu-hd2

No Apple firmware or root file system is included. This project is not affiliated with Apple or HTC.
本项目不包含苹果固件或系统文件，与 Apple、HTC 无关。
