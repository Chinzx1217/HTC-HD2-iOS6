<p align="center"><img src="images/banner.png" alt="HTC HD2 运行 iOS 6：详细日志开机、Wi-Fi、锁屏、设置、主屏幕" width="100%"></p>

<h1 align="center">HTC HD2 运行 iOS 6</h1>

<p align="center">
<a href="README.md"><img src="https://img.shields.io/badge/English-555555?style=for-the-badge" alt="English"></a>
<a href="README.zh-CN.md"><img src="https://img.shields.io/badge/%E4%B8%AD%E6%96%87-0A84FF?style=for-the-badge" alt="中文"></a>
<a href="https://www.youtube.com/@xiaohei1217"><img src="https://img.shields.io/badge/YouTube-%E5%B0%8F%E9%BB%91-FF0000?style=for-the-badge&logo=youtube&logoColor=white" alt="YouTube：小黑"></a>
</p>

<p align="center">让 2009 年的 HTC HD2（Leo，高通 QSD8250）运行 iOS 6.1.6：驱动、开机、Wi-Fi 的修复与优化<br>
基于 <a href="https://github.com/Garysss123/xnu-hd2">Garysss123</a> 的原始移植</p>

<h3 align="center">喜欢这个项目的话，欢迎订阅我的 YouTube 频道：<a href="https://www.youtube.com/@xiaohei1217">小黑（@xiaohei1217）</a></h3>

> **开发中**
> 截图来自模拟器。表中写“模拟器”的项目，还没有在真机上确认。

## 截图

| 开机 | 详细日志 | 锁屏 |
|:---:|:---:|:---:|
| <img src="images/boot-logo.png" width="240"> | <img src="images/boot-verbose.png" width="240"> | <img src="images/lock-screen.png" width="240"> |
| **主屏幕** | **设置** | **Wi-Fi** |
| <img src="images/home-folder.png" width="240"> | <img src="images/settings.png" width="240"> | <img src="images/wifi.png" width="240"> |
| **Safari 打开 Google（HTTPS）** | **Wi-Fi 图标，联网自动对时** | **关机** |
| <img src="images/safari-google.png" width="240"> | <img src="images/wifi-icon-clock.png" width="240"> | <img src="images/power-off.png" width="240"> |

## 进度

| 功能 | 状态 |
|---|---|
| USB 串口调试 | 真机可用 |
| Wi-Fi：扫描、密码、连接 | 真机可用 |
| Safari 上网，HTTPS（Google） | 模拟器 |
| 联网自动对时，新的根证书 | 模拟器 |
| 状态栏 Wi-Fi 图标 | 模拟器 |
| 重启后记住 Wi-Fi | 模拟器，只测过无密码网络 |
| 关机 | 模拟器 |
| 打开 apple.com | 能连接，但在 iOS 6 的 Safari 里几乎空白 |
| 开机时按音量下键切换苹果标志与日志 | 模拟器 |
| 加快开机 | 真机明显变快，还没测数字 |
| 蓝牙服务持续运行 | 真机能搜到设备，配对失败 |
| 声音：扬声器、有线耳机、系统音效、播放 MP3 | 真机可用，下个版本提供 |
| 音量键、静音键、返回键 | 真机可用，下个版本提供 |
| 震动、充电灯 | 真机可用，下个版本提供 |
| 由 GPU 画主屏幕 | 真机可用，下个版本提供；画面变化快时还会闪 |
| 指南针、加速度计 | 真机可用，下个版本提供 |
| 麦克风 | 真机可用，下个版本提供 |
| 屏幕下方按键的灯 | 真机可用，下个版本提供 |
| 天气，数据来自 open-meteo.com | 模拟器 |
| 硬件检查页面、崩溃后的保护 | 模拟器，还没有真机测试 |
| 飞行模式 | 真机可用 |
| 返回键关闭键盘 | 模拟器，还没有真机测试 |
| YouTube App（不含图标和图片） | 模拟器，这个版本还没有真机测试 |
| 通知灯、手电筒 | 开发中 |
| 蓝牙音频、GPS、相机 | 开发中，还不能用 |

已知问题：

- YouTube：播放器的按键要按住大约一秒才有反应。源码里已有修改，还没有在真机确认。
- 蓝牙：重启后不保留配对，也没有声音。
- 自动亮度没有效果。
- 不包含相机。
- 打开 GPU 后，画面变化快时会闪屏。
- Wi-Fi：真机仍会丢掉正常的连接，熄屏后也会。修正已经写好，还没有在真机测试。
- 光线感应器还不正常。新的读取方式在 `light/next/`，还没有真机测试。
- SD 卡出错时，屏幕可能变黑，要重新开机。修复（`storage2/sdfix/`）只在模拟器测过。

[每个源码文件夹的状态](SOURCE-STATUS.zh-CN.md) | [更新记录](CHANGELOG.zh-CN.md)

“下个版本提供”表示已经在我们的手机上运行，源码也在这里，但还没有放进下载包。源码仍在开发中，最新的部分可能还没有测试。

除了 Wi-Fi，其他设置在重启后不会保存。

## 安装

需要准备：

- 能用 MAGLDR 的 HTC HD2
- 已经装好 **RUN55** 的 SD 卡，里面有 `ios6`、`IOS7`、`XNU6P` 三个文件夹。RUN55 是这个移植的完整版，含有苹果文件，所以这里不提供。
- 一台装了 [Python 3.8](https://www.python.org/downloads/) 或更新版本的电脑

步骤：

1. 到 [Releases](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases) 下载 zip，解压。
2. 把 SD 卡接到电脑，或者用 MAGLDR 的 USB Mass Storage。记下盘符，例如 `G:`。
3. 在解压出来的文件夹里打开命令行，先检查，这一步不会写入：
   ```
   python install.py G: --check
   ```
4. 没有报错就安装，时区换成你自己的：
   ```
   python install.py G: --timezone Asia/Shanghai
   ```
5. 看到 `DONE` 后，安全弹出 SD 卡。
6. 开机进入 MAGLDR，在 AD SD 里选 `XNUNEW`。
7. 打开“设置”>“Wi-Fi”，选你的网络并输入密码。

旧版本 `XNU6P` 会保留，随时可以选它开机。安装器会把改动前的数据存成 `undo-….json`，要还原系统镜像就运行：

```
python install.py G: --undo undo-….json
```

安装器会为每台手机随机生成一个 MAC 地址。

> 手机会把连上的 Wi-Fi 存进 SD 卡根目录的 `HD2WIFI.CFG`。这个文件等于你的 Wi-Fi 密码，不要分享给别人。

## 按键

| 什么时候 | 按键 | 作用 |
|---|---|---|
| 开机时 | 音量下 | 在苹果标志和详细日志之间切换 |
| 开机完成后 | 音量上 / 下 | 调音量，显示 iOS 自己的音量图标（下个版本） |
| 开机完成后 | 绿色接听键 | 静音，再按一次恢复铃声（下个版本）。和 iPhone 一样，不会关掉正在放的音乐 |
| 开机完成后 | 返回键 | 在 App 里回到上一页，例如“设置”。没有上一页时不动作，“照片”里不支持（下个版本） |
| 开机完成后 | 长按电源键 | 显示滑动关机 |

## 源码目录

| 文件夹 | 内容 |
|---|---|
| `kernel/` | 带 HD2 驱动的 XNU 移植 |
| `audio-hal/` | CoreAudio 插件 |
| `bluetooth/` | 启用蓝牙服务的说明和工具 |
| `wifi-panel/` | “设置”里的 Wi-Fi 页面 |
| `usb-serial/` | USB 串口调试 |
| `tools/` | 编译、模拟器和 SD 卡工具（Python、PowerShell） |
| `gpu-*/`、`show3/` | OpenGL ES 引擎、GPU 驱动、显示 |
| `compass/`、`accel/`、`multitouch/`、`mic/`、`gps/` | 传感器、触摸、麦克风、GPS |
| `keylight/`、`keyvib/`、`winkey/`、`search-smooth/`、`hd2-settings/` | 按键、搜索页、设置页的一部分 |
| `standby2/`、`wifi-drop/`、`storage2/` | 待机、Wi-Fi 连接、SD 卡修复 |
| `weather/` | 使用 open-meteo.com 的天气 |
| `light/`、`statusbar/` | 光线和距离感应器、飞行模式 |
| `youtube/` | YouTube App：我们自己的源码，不含图标和图片 |
| `out/` | 今晚版本的安装脚本，只适用于我们自己的编译 |

每部分在哪里能用、哪些补丁适合这个内核：[SOURCE-STATUS.zh-CN.md](SOURCE-STATUS.zh-CN.md)。

自己编译需要自备 iOS 6.1.6 文件、SDK 和固件：[需要自己准备的文件](SUPPLY-FILES.zh-CN.md)。

## 授权

每个文件保留自己的授权声明。XNU 源码使用 Apple Public Source License 2.0，见 [LICENSE-NOTICE.md](kernel/LICENSE-NOTICE.md)。

## 致谢

- [Garysss123/xnu-hd2](https://github.com/Garysss123/xnu-hd2)：HD2 的 iOS 原始移植
- [HTC-Leo-Revival-Project](https://github.com/HTC-Leo-Revival-Project)：HtcLeoPkg 和 qemu-hd2

本项目不包含苹果固件或系统文件，与 Apple、HTC 无关。
