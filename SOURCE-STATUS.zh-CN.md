# 源码状态，2026 年 12 月 28 日

[English](SOURCE-STATUS.md) | [回到主页](README.zh-CN.md) | [需要自己准备的文件](SUPPLY-FILES.zh-CN.md)

这些文件夹是 `kernel/` 之后做的部分，大多是补丁：`apply.py` 按文字找到内核里的位置，有一处对不上就停止，不会写入。

- **真机**：在我们的 HTC HD2 上运行。
- **模拟器**：在模拟器通过，真机还没有确认。
- **实验**：还没有得到证明，最多做过电脑测试。

| 文件夹 | 内容 | 状态 |
|---|---|---|
| `gpu-gl/` | 自己写的 OpenGL ES 引擎和 Adreno 200 驱动，由 GPU 画主屏幕 | 真机。已知问题：画面变化快时会闪。“设置”>“HTC HD2”里的 GPU 开关在真机可用 |
| `gpu-rect/`、`gpu-surfaces/`、`gpu-speed/`、`gpu-memory/`、`gpu-readonly/`、`gpu-wake/`、`gpu-fpsasync/` | GPU 的内核部分、计时、减少等待 | 已在真机的内核里 |
| `gpu-rows/` | GPU 可以直接读取的画面行宽（`leo_surface_row=128`） | 模拟器 |
| `show3/` | 用两个缓冲区解决闪屏（`leo_show3=1`） | 实验：做过电脑测试，已编进模拟器内核，真机没有证明 |
| `compass/` | AKM8973 指南针、手机自身磁场修正、轴向 | 真机 |
| `accel/`、`multitouch/accel-fix/` | 加速度计；总线出错后重新启动 | 真机 |
| `mic/` | iOS 麦克风（`leo_mic=8000`）和读取它的声音插件 | 真机 |
| `multitouch/` | 双指（`leo_touch_multi=1`）、延迟测量、慢速拖动（`leo_touch_slow=1`） | 已在真机的内核里。双指在真机可用（12 月 25 日） |
| `keylight/` | 屏幕下方五个按键的灯 | 已在真机的内核里，能启动 |
| `keyvib/` | 屏幕键盘短震动 | 已在真机的内核里，选了才会开；震动效果还没有确认 |
| `standby2/` | 更快亮屏、熄屏（`leo_offfast=1`） | 实验：做过电脑测试。已在真机的内核里，但没有打开 |
| `search-smooth/` | 搜索页不卡顿 | 真机。至少有一次崩溃后被内核的保护机制关掉 |
| `wifi-panel/next/` | Wi-Fi 页面：详细信息、忽略此网络、续租 | 真机；“忽略”只在模拟器测过 |
| `wifi-drop/` | Wi-Fi 事件记录；`hold`：断开前先问无线芯片；`lock`：熄屏后离开网络 | 记录和 `lock` 已在真机。12 月 24 日的真机记录里有很多假的“断线”事件，会中断正常连接。修正（`fix`）只通过电脑测试，还没有上真机 |
| `storage2/sdfix/` | SD 卡出错后自动恢复。以前出错一次，卡就会停用到下次开机，屏幕也可能变黑 | 只在模拟器用人为错误测过 |
| `winkey/` | Windows 键，动作可以自己选 | 实验：做过电脑测试，已编进模拟器内核 |
| `weather/` | 苹果“天气”改用 open-meteo.com 的数据 | 模拟器和电脑测试 |
| `hd2-settings/mem/` | 设置页的一部分：内存、GPS 开关 | 实验。不是完整页面，基础部分还没有放上来 |
| `gps/` | iOS 的 GPS（`leo_gps=1`） | 真机的 GPS 测试能收到信号，“定位服务”开关还不能用 |
| `hd2-settings/check/` | 硬件检查，以及只有正常关机才保留的风险开关（`kern.leocheck`）。`made/panel/` 和 `daemon-src/` 是完整的设置页和它的程序。`test/start/` 在电脑上测试壁纸和设置怎样恢复 | 硬件检查、GPU 开关、主屏幕一开始就显示正确的壁纸：真机可用。崩溃后的保护：只在模拟器测过 |
| `statusbar/` | 飞行模式：`kernel/apply.py`（`leo_air=1`），以及跟着开关 Wi-Fi 的小程序 | 真机 |
| `light/next/` | 光线和距离感应器。`leo_als=1` 只读取，`leo_als=2` 把数值交给 iOS，`leo_prox=1` 是距离 | 模拟器和电脑测试，还没有真机测试。自动亮度没有效果 |
| `light/led/` | 由内核自己让通知灯闪烁；在真机上，微控制器自己的闪烁没有亮灯 | 正在真机测试 |
| `panel-start/` | 解决闪屏：换新画面时不再发送启动命令。要先用 `show3/` | 正在真机测试 |
| `winkey/back-keyboard/` | 返回键关闭屏幕键盘 | 装上这个版本后，真机的返回键不能用。修复还没有放进这里的源码，正在测试 |
| `youtube/` | YouTube App，自带播放器 | 真机能播放影片，但有点卡，加载慢，只有横着的画面。播放器按键要按住大约一秒；源码里已有修改，还没有在真机确认 |
| `bootpower/` | 电源键：开机时按住 5 秒，或开机后按住 10 秒关机 | 模拟器 |
| `bootvib/` | 每次开机震动两下（`leo_vib_start=1`） | 实验：做过电脑测试，真机还没有确认 |
| `flicker2/`、`flicker3/` | 另外两个闪屏修复，默认都关闭 | 实验：做过电脑测试，真机还没有确认 |
| `switches/` | 后台栏里的快捷开关 | 模拟器 |
| `maps/` | 我们自己写的地图 App，图片由 `tools/draw_art.py` 画出 | 模拟器 |
| `web/` | 让 iOS 6 支持 TLS 1.2 和 1.3，使用 Mbed TLS | 模拟器 |
| `voice/` | 语音控制画面的修复 | 正在测试，目前只有电脑测试的记录。能不能听懂说话还没有确认 |
| `weather/place/` | 让“天气”找到你的位置 | 正在测试，真机还没有确认 |
| `fm/` | FM 收音机：内核部分和我们自己写的 App | App 在模拟器能打开，收台还没有测试 |
| `photovol/` | 更换系统文件前保存手机里的照片，之后放回去 | 实验：做过电脑测试，真机还没有确认。它还需要一个没有放上来的文件工具 |
| `light/smooth/`、`light/auto/` | 自动亮度，慢慢变化（`leo_als=3`） | 实验：做过电脑测试，真机还没有确认 |
| `light/accel/`、`light/i2c/`、`light/touchbus/` | 倾斜感应不再长时间停顿，并修复它和触摸屏共用的总线 | 实验：做过电脑测试，真机还没有确认 |
| `shutdown/apply.py` | 正常关机：写完磁盘后停住 launchd 的其他线程，读卡失败会重试，每一步都有记录。需要先用 `copypv.patch`；它代替 12 月 27 日的 `launchd-shutdown.patch`。`longsave.py`：只要还在保存就继续等 | 模拟器：从锁屏关机到最后都正常，存储完整。12 月 28 日起我们的手机在用带这个补丁的内核，真机关机要多久还没有测量。`longsave.py` 没有测试 |
| `multiwrite/` | 更快写入存储文件：一次写八个扇区，再读回比较（`leo_sd_mwrite=1`） | 实验，默认关闭 |
| `bootfast/` | 显示服务只启动一次，不再启动两次 | 实验，真机还没有计时 |
| `standby3/` | 记录熄屏后是什么让手机醒着，并少用两个定时器 | 已编进模拟器内核，省电效果还没有测量 |
| `compass/smooth/` | 指南针每秒 40 个数值，表盘转动不再回摆 | 只有电脑模型，还没有在 iOS 里看过 |
| `wifi-1228/` | 已保存的网络有自己的页面；断开后自动连接另一个已保存的网络；连接后减少搜索；Wi-Fi 图标旁边的加载图标 | 规则做过电脑测试，真机还没有确认 |
| `home1228/` | 主屏幕上的翻页时钟和天气（只有代码，没有附带图片）；时间显示秒数；状态栏的 Wi-Fi 名称、信号数字、天气、电量百分比和网速；Dock 放五个图标；19 种翻页效果；隐藏 App；用 X 卸载自己安装的 App；锁屏歌词；图标比例修正。`assistive/` 用你自己系统里的图片修正 AssistiveTouch 的比例 | 已编译，真机还没有确认。除了图标比例和 X，其他默认关闭 |
| `libhash/` | 内核里有两个位置存放主屏幕程序库的哈希值，还有第二个路径，可以退回 | 已编进模拟器内核 |
| `cell/auto/` | 开机自动启动 SIM 卡（`leo_modem2=2`）和它的开关、“无 SIM 卡”、2G / 3G、搜索网络 | 用模拟的调制解调器做过电脑测试，从来没有在真机或模拟器里试过。**电话、短信和数据还是不能用** |
| `cydia/apn-carriers/` | “设置”>“HTC HD2”里的“移动数据”和“额外功能”页面 | 已编译，真机还没有确认 |
| `fm/`（有改动） | 收音机 1.1：数字和单位居中，主线程不再等待芯片 | 已编译，真机还没有确认。收台问题还没有解决 |
| `maps/next/` | 地图 1.2，外观更接近 iOS 6。苹果的图片在运行时从你自己的系统读取，这里没有 | 已编译，真机还没有确认 |
| `weather/yahoo/` | 从你自己的系统恢复苹果“天气”原来的图片，数据仍来自 Open-Meteo | 电脑检查 |
| `music/ios6/` | 使用苹果自己的“音乐”，加上我们的歌曲导入和歌词 | 模拟器：第一次导入没有收进任何歌曲；修复只编译过 |
| `camera/next9/`、`next9b/`、`next10/`、`next11/` | 相机：用感光元件中间部分预览和拍照（约 30 万像素），后两步让它更快。点前置镜头按钮时提示这台手机没有前置镜头 | 旧一版在我们的手机上能看到预览，但很卡，会停住，出现过一张照片。`next10/` 和 `next11/` 没有在真机上试过。没有录像、对焦和闪光灯 |
| `smooth60/` | 让动画更顺的选项 | 真机还没有确认 |
| `web-sites/` | Safari：能回应的搜索引擎、“可以用的网站”文件夹、新网页的修复、阅读模式 | 搜索引擎部分在模拟器做过写卡演练；网页修复只有电脑测试 |
| `pctool/` | 电脑工具（Windows）：歌曲、图片和 IPA，有没有永久存储的卡都可以 | 在电脑上用卡的副本测试过，没有用真机的卡试过；装进去的 IPA 还没有在 iOS 里打开过 |
| `out/b12_install.py` | 把今晚的版本写进卡里，并可以还原 | 只适用于我们自己的编译：它会比较 SHA-256，而那些编译好的文件没有公开 |

脚本里的说明是开发时写的，里面的“还没测试”可能比这张表旧。

12 月 25 日新加的文件夹不在 12 月 25 日的安装包里，也没有在这个仓库的内核树上试过。相机、GPS、电话卡、视频硬件解码和重启后保留照片的主要部分，今天的新源码还没有放上来。

12 月 28 日的文件夹（从 `shutdown/apply.py` 到 `pctool/`）同样没有在这个仓库的内核树上试过。有些脚本会用到这里没有的文件：编译好的程序、苹果的图片、卡的镜像和模拟器工具。`wifi-1228/daemon/make.py` 和 `cell/auto/v2/make_daemon.py` 需要我们后台程序的编译脚本；它还包含钥匙串部分，所以没有公开。

**只说明，不公开源码：** 我们的手机还可以把已配对蓝牙设备的密钥存到卡里，重启后耳机能重新连接。这部分和钥匙串部分一样会处理密钥，所以两者都不公开，也不在安装包里。

## 文件夹对应

脚本按我们的工作文件夹编写。请做出同样的结构，用目录联接（junction）就可以：

| 脚本找的位置 | 在这个仓库里 |
|---|---|
| `WORK\xnu-hd2\` | `kernel/` |
| `WORK\bt-rootfs\` | `bluetooth/` |
| `WORK\..\source\xnu-hd2\` | `kernel/` |
| `WORK\<名字>\` | 同名文件夹 |

编译器路径（`E:\Tools\...`）写在脚本开头，请改成你自己的。

## 哪些补丁能用在这个仓库的内核上

12 月 24 日在这个内核的副本上，按下面的顺序逐个试过。“能用”是指每个位置都找到并写入，不代表已经用它编译出内核：

1. `accel/tools/patch_accel.py --apply`
2. `compass/apply.py`、`compass/apply_fake.py`
3. `multitouch/apply.py`、`multitouch/swipe-fix/apply.py`
4. `wifi-drop/apply.py`、`wifi-drop/hold/apply.py`、`wifi-drop/fix/apply.py`
5. `wifi-panel/next/kernel/apply.py`
6. `storage2/sdfix/apply.py`

`gpu-rect/apply.py` 只做过检查：所有位置都找得到。

今晚的五个补丁（`light/next/apply.py`、`light/led/apply.py`、`panel-start/apply.py`、`statusbar/kernel/apply.py`、`hd2-settings/check/kernel/apply_check.py`）也在这个内核上检查过，都不能用。在我们自己的内核上，顺序是光线感应器、硬件检查、通知灯。还没有用这个仓库编译过内核。

其他补丁需要我们还没有公开的部分（待机、设置页、调制解调器、USB、显示和声音的改动），所以现在只能阅读，不能直接用在这个内核上。补上这些部分是未完成的工作。

## 来源与授权

- GPU：见 `gpu-gl/NOTICE`（forbidden-fruit 和 Mesa freedreno，都是 MIT）。
- YouTube App：我们自己写的代码。它把 FFmpeg 7.1.6（LGPL 2.1）当作程序库使用，仓库里没有 FFmpeg。把编译好的 App 给别人时，请遵守 LGPL。列表和影片来自其他人开放的 [yt2009](https://github.com/ftde0/yt2009) 服务器，用没有加密的 HTTP：对方会看到你的 IP 地址、搜索的字和看的影片。地址写在 `youtube/app/HD2OnlineSource.m` 开头，可以换成你自己的服务器。这些服务器不是我们的。本项目与 YouTube、Google 无关。
- `roots.inc` 里的根证书：Mozilla 的列表，取自 certifi（MPL 2.0）。
- 天气数据来自 [Open-Meteo.com](https://open-meteo.com/)，CC BY 4.0。城市名来自 [GeoNames](https://www.geonames.org/)，CC BY 4.0。
- 引脚编号、寄存器地址和时间参数查自 HTC Leo 的 GPL Linux 内核，没有复制它的代码。
