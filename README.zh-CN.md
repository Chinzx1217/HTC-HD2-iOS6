<p align="center"><img src="images/banner.png" alt="HTC HD2 运行 iOS 6：详细日志开机、Wi-Fi、锁屏、设置、主屏幕" width="100%"></p>

<h1 align="center">HTC HD2 运行 iOS 6</h1>

<p align="center">
<a href="README.md"><img src="https://img.shields.io/badge/English-555555?style=for-the-badge" alt="English"></a>
<a href="README.zh-CN.md"><img src="https://img.shields.io/badge/%E4%B8%AD%E6%96%87-0A84FF?style=for-the-badge" alt="中文"></a>
<a href="https://www.paypal.com/paypalme/heybi4637?country.x=MY&amp;locale.x=en_US"><img src="https://img.shields.io/badge/PayPal-Donate-00457C?style=for-the-badge&logo=paypal&logoColor=white" alt="PayPal"></a>
</p>

<p align="center">让 2009 年的 HTC HD2（Leo，高通 QSD8250）运行 iOS 6.1.6：驱动、开机、Wi-Fi 的修复与优化<br>
基于 <a href="https://github.com/Garysss123/xnu-hd2">Garysss123</a> 的原始移植</p>

<h3 align="center">喜欢这个项目的话，可以用 PayPal 支持：<a href="https://www.paypal.com/paypalme/heybi4637?country.x=MY&amp;locale.x=en_US">paypal.me/heybi4637</a></h3>

> **开发中**
> 最新的安装包：[2026.12.26 版](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.26)，2026 年 12 月 25 日晚上发布，见[安装步骤](#怎样安装)。<br>
> 手机还可能会死机：画面卡住，声音还在。请先看发布页里的已知问题。

## 进度

2026 年 12 月 25 日晚上：**40 项里有 18 项在我们的手机上能用**，其余的还在做。

<img src="images/progress-window.zh-CN.svg" width="100%" alt="40 项里 18 项能用；每项的百分比在图里">

100% 是在手机上确认过的。其他百分比是我们估计的进度。

有些功能比 [12 月 25 日的安装包](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25) 新，**安装包里还没有**。

[更新记录](CHANGELOG.zh-CN.md) | [每个源码文件夹的状态](SOURCE-STATUS.zh-CN.md)

## 截图

来自模拟器。

| 开机 | 详细日志 | 锁屏 |
|:---:|:---:|:---:|
| <img src="images/boot-logo.png" width="240"> | <img src="images/boot-verbose.png" width="240"> | <img src="images/lock-screen.png" width="240"> |
| **主屏幕** | **设置** | **Wi-Fi** |
| <img src="images/home-folder.png" width="240"> | <img src="images/settings.png" width="240"> | <img src="images/wifi.png" width="240"> |
| **Safari 打开 Google（HTTPS）** | **Wi-Fi 图标，联网自动对时** | **关机** |
| <img src="images/safari-google.png" width="240"> | <img src="images/wifi-icon-clock.png" width="240"> | <img src="images/power-off.png" width="240"> |

## 怎样安装

从 [2026.12.26 版的发布页](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.26)下载 `HD2-iOS6-update-20261226.zip`。

需要准备：

- 能用 MAGLDR 的 HTC HD2
- 已经装好 **RUN55** 并且能开机的 SD 卡，里面有 `ios6`、`IOS7`、`XNU6P` 三个文件夹。RUN55 是原始移植的完整版，含有苹果文件，所以这里不提供。
- 一台装了 [Python 3.8](https://www.python.org/downloads/) 或更新版本的电脑

步骤：

1. 把整张 SD 卡复制到电脑，作为备份。
2. 解压下载的 zip，在里面打开命令行。`G:` 是 SD 卡的盘符。
3. 先检查，这一步不会写入：`python install.py G: --check`
4. 安装，时区换成你自己的：`python install.py G: --timezone Asia/Shanghai`
5. 保留生成的 `undo-….z`。安全弹出 SD 卡，装回手机。
6. 在 MAGLDR 的 AD SD 里选 `XNUNEW`，等到锁屏出现。
7. 在“设置”>“Wi-Fi”里连接网络。

还原：在 MAGLDR 里选 `XNU6P` 就能启动旧版本。用 `python install.py G: --undo undo-….z` 可以还原系统镜像。

详细步骤、已知问题和不能开机时怎么办，都写在[发布页](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.26)。要自己准备的文件见[需要自己准备的文件](SUPPLY-FILES.zh-CN.md)。

> 手机会把连上的 Wi-Fi 存进 SD 卡根目录的 `HD2WIFI.CFG`，把设置存进 `HD2SAVE.BIN`。前一个等于你的 Wi-Fi 密码，这两个文件都不要分享给别人。

## 按键

| 什么时候 | 按键 | 作用 |
|---|---|---|
| 开机时 | 音量下 | 在苹果标志和详细日志之间切换 |
| 开机完成后 | 音量上 / 下 | 调音量，显示 iOS 自己的音量图标 |
| 开机完成后 | 绿色接听键 | 静音，再按一次恢复铃声。和 iPhone 一样，不会关掉正在放的音乐 |
| 开机完成后 | 返回键 | 在 App 里回到上一页，或关闭键盘。修复已包含，真机还没有确认 |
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
| `light/`、`statusbar/` | 光线和距离感应器、通知灯、飞行模式 |
| `panel-start/` | 闪屏的修复 |
| `youtube/` | YouTube App：我们自己的源码，不含图标和图片 |
| `maps/`、`switches/`、`fm/`、`voice/`、`web/` | 地图、快捷开关、收音机、语音控制画面、新的加密方式 |
| `bootpower/`、`bootvib/`、`flicker2/`、`flicker3/`、`photovol/` | 按键关机、开机震动、闪屏、照片备份 |
| `shutdown/`, `bootfast/`, `multiwrite/`, `standby3/` | 关机、开机、保存、待机 |
| `wifi-1228/`, `home1228/`, `libhash/`, `cell/`, `cydia/` | 已保存的网络、主屏幕、SIM 卡、设置页面 |
| `music/`, `web-sites/`, `pctool/` | 音乐、Safari、传歌曲、图片和 IPA 的电脑工具 |
| `out/` | 今晚版本的安装脚本，只适用于我们自己的编译 |

每部分在哪里能用、哪些补丁适合这个内核：[SOURCE-STATUS.zh-CN.md](SOURCE-STATUS.zh-CN.md)。

自己编译需要自备 iOS 6.1.6 文件、SDK 和固件：[需要自己准备的文件](SUPPLY-FILES.zh-CN.md)。

## 授权

每个文件保留自己的授权声明。XNU 源码使用 Apple Public Source License 2.0，见 [LICENSE-NOTICE.md](kernel/LICENSE-NOTICE.md)。

## 致谢

- [Garysss123/xnu-hd2](https://github.com/Garysss123/xnu-hd2)：HD2 的 iOS 原始移植
- [HTC-Leo-Revival-Project](https://github.com/HTC-Leo-Revival-Project)：HtcLeoPkg 和 qemu-hd2

本项目不包含苹果固件或系统文件，与 Apple、HTC 无关。
