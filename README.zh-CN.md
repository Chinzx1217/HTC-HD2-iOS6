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
> 第一个安装包已经发布：[2026 年 12 月 25 日的版本](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25)，见[安装步骤](#怎样安装)。<br>
> 手机还可能会死机：画面卡住，声音还在。请先看发布页里的已知问题。

## 进度

2026 年 12 月 25 日：**45 项功能里，22 项已在我们的真机上可用**，另外 6 项部分可用。

<img src="images/progress.svg" width="100%" alt="可用 22，部分可用 6，仅模拟器 7，开发中 10">

<table>
<tr><td nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; <b>可用</b></td><td align="right"><b>22</b></td><td>已在我们的真机上确认</td></tr>
<tr><td nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; <b>部分可用</b></td><td align="right"><b>6</b></td><td>真机能用，但有已知问题</td></tr>
<tr><td nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; <b>仅模拟器</b></td><td align="right"><b>7</b></td><td>在模拟器通过，真机还没有确认</td></tr>
<tr><td nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; <b>开发中</b></td><td align="right"><b>10</b></td><td>正在编写、修复或测试</td></tr>
</table>

**发布版里已包含，真机还没有确认：** 返回键、通知灯的修复。<br>
**接下来：** 死机、蓝牙音乐不断续、GPS、真的摄像头画面、让 Safari 打开更多网站、截图存进“照片”。

[更新记录](CHANGELOG.zh-CN.md) | [每个源码文件夹的状态](SOURCE-STATUS.zh-CN.md)

## 功能

带星号 * 的内容比 [12 月 25 日的安装包](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25)新，**那个安装包里没有**。

<table>
<tr><th align="left">系统</th><th align="left">状态</th></tr>
<tr><td width="640"><img src="images/icons/start.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>开机进入主屏幕</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/touch.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>触摸</b><br>单指</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/power.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Home 键和电源键</b><br>熄屏和亮屏。关机只在模拟器看过</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/poweroff.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>用按键关机和重启 *</b><br>电源键：开机时按住 5 秒，或开机后按住 10 秒，手机关机。主屏键和电源键一起按住 10 秒，手机重启。在模拟器通过，真机还没有确认</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 仅模拟器</td></tr>
<tr><td width="640"><img src="images/icons/battery.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>电量和充电</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/check.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>硬件检查</b><br>在“设置”里检查手机各部分</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/settings.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>重启后保留设置</b><br>主屏幕一开始就显示正确的壁纸</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/shield.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>崩溃后的保护</b><br>用安全的设置重新开机</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 仅模拟器</td></tr>
<tr><td width="640"><img src="images/icons/clock.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>联网自动对时</b></td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 仅模拟器</td></tr>
<tr><td width="640"><img src="images/icons/voice.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>语音控制 *</b><br>能打开。修好的画面正在测试，能不能听懂说话还没有确认</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><td width="640"><img src="images/icons/switches.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>快捷开关 *</b><br>连按两下主屏键再滑动：Wi-Fi、蓝牙、GPS、亮度、音量。在模拟器通过，真机还没有确认</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 仅模拟器</td></tr>
<tr><td width="640"><img src="images/icons/screenshot.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>截图存进“照片” *</b><br>手机能截图，但“照片”里还看不到。修复正在测试</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><td width="640"><img src="images/icons/photos.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>重启后保留照片 *</b><br>现在真机重启后照片会消失。修复已在模拟器通过，真机还没有确认</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 仅模拟器</td></tr>
<tr><th align="left">画面</th><th align="left">状态</th></tr>
<tr><td width="640"><img src="images/icons/picture.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>由 GPU 画主屏幕</b><br>在“设置”&gt;“HTC HD2”里有开关</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/fast.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>加快画面</b><br>现在很顺，操作很快时还会有一点闪屏</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 部分可用</td></tr>
<tr><td width="640"><img src="images/icons/film.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>硬件播放视频</b></td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><th align="left">声音</th><th align="left">状态</th></tr>
<tr><td width="640"><img src="images/icons/speaker.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>扬声器</b><br>系统音效和 MP3</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/headphones.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>有线耳机</b><br>拔出时音乐可能不会暂停</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/mic.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>麦克风</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/vibrate.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>震动</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/btsound.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>蓝牙音乐 *</b><br>真的耳机能放音乐，但会断断续续。修复正在测试</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 部分可用</td></tr>
<tr><th align="left">连接</th><th align="left">状态</th></tr>
<tr><td width="640"><img src="images/icons/wifi.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Wi-Fi</b><br>能扫描，能用密码连接</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/airplane.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>飞行模式</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/globe.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Safari 上网</b><br>能上网，但很多网站打不开，因为它们需要更新的加密方式。修复已在模拟器通过，真机还没有确认 *</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 部分可用</td></tr>
<tr><td width="640"><img src="images/icons/bluetooth.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>蓝牙配对 *</b><br>能和真的耳机配对、连接。重启后还不会保留配对</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/gps.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>GPS</b><br>还不可靠：以前能找到卫星，现在找不到。下一版内核会带上修复 *。为了省电，每次开机后“定位服务”都是关闭的</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 部分可用</td></tr>
<tr><td width="640"><img src="images/icons/usb.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>USB 串口调试</b><br>开发用</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/data.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>移动数据（2G、3G）*</b><br>已经写好，还没有试过</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><td width="640"><img src="images/icons/phone.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>电话和短信 *</b><br>刚开始做</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><th align="left">感应器和相机</th><th align="left">状态</th></tr>
<tr><td width="640"><img src="images/icons/compass.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>指南针和加速度计</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/light.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>自动亮度 *</b><br>已经写好，真机还没有确认</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><td width="640"><img src="images/icons/proximity.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>距离感应器</b><br>手机能分辨近和远，还没有 App 使用它</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 部分可用</td></tr>
<tr><td width="640"><img src="images/icons/fingers.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>双指</b><br>手机能同时跟踪两根手指</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/camera.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>相机 *</b><br>相机 App 在模拟器里能用测试图片工作，真的摄像头还没有画面</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><th align="left">按键和灯</th><th align="left">状态</th></tr>
<tr><td width="640"><img src="images/icons/volume.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>音量键和静音键</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/keylight.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>按键灯</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/charge.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>充电灯</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/back.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>返回键</b><br>修复已包含，真机还没有确认</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><td width="640"><img src="images/icons/bell.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>通知灯</b><br>修复已包含，真机还没有确认</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><td width="640"><img src="images/icons/torch.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>手电筒</b></td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><th align="left">App</th><th align="left">状态</th></tr>
<tr><td width="640"><img src="images/icons/video.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>YouTube</b><br>能播放，有点卡，加载慢，只有横着的画面。新版本可以竖着看，下面显示页面，已在模拟器通过 *</td><td width="180" nowrap><img src="images/state/partly.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 部分可用</td></tr>
<tr><td width="640"><img src="images/icons/weather.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>天气</b><br>数据来自 open-meteo.com。自动找到你的位置还在测试 *</td><td width="180" nowrap><img src="images/state/works.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 可用</td></tr>
<tr><td width="640"><img src="images/icons/maps.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>地图 *</b><br>我们自己写的 App，外观和原版一样，地图来自 OpenStreetMap。在模拟器通过，真机还没有确认</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 仅模拟器</td></tr>
<tr><td width="640"><img src="images/icons/radio.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>FM 收音机 *</b><br>我们自己写的 App。要插有线耳机，耳机线就是天线。App 在模拟器能打开，收台还没有测试</td><td width="180" nowrap><img src="images/state/work.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 开发中</td></tr>
<tr><td width="640"><img src="images/icons/package.svg" width="32" height="32" alt="" align="absmiddle">&nbsp; <b>Cydia *</b><br>在模拟器能打开，真机还没有确认</td><td width="180" nowrap><img src="images/state/emulator.svg" width="16" height="16" alt="" align="absmiddle">&nbsp; 仅模拟器</td></tr>
</table>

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

从 [2026 年 12 月 25 日的发布页](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25)下载 `HD2-iOS6-update-20261225.zip`。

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

详细步骤、已知问题和不能开机时怎么办，都写在[发布页](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25)。要自己准备的文件见[需要自己准备的文件](SUPPLY-FILES.zh-CN.md)。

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
| `out/` | 今晚版本的安装脚本，只适用于我们自己的编译 |

每部分在哪里能用、哪些补丁适合这个内核：[SOURCE-STATUS.zh-CN.md](SOURCE-STATUS.zh-CN.md)。

自己编译需要自备 iOS 6.1.6 文件、SDK 和固件：[需要自己准备的文件](SUPPLY-FILES.zh-CN.md)。

## 授权

每个文件保留自己的授权声明。XNU 源码使用 Apple Public Source License 2.0，见 [LICENSE-NOTICE.md](kernel/LICENSE-NOTICE.md)。

## 致谢

- [Garysss123/xnu-hd2](https://github.com/Garysss123/xnu-hd2)：HD2 的 iOS 原始移植
- [HTC-Leo-Revival-Project](https://github.com/HTC-Leo-Revival-Project)：HtcLeoPkg 和 qemu-hd2

本项目不包含苹果固件或系统文件，与 Apple、HTC 无关。
