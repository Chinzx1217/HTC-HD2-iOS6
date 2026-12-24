# 源码状态，2026 年 12 月 24 日

[English](SOURCE-STATUS.md) | [回到主页](README.zh-CN.md) | [需要自己准备的文件](SUPPLY-FILES.zh-CN.md)

这些文件夹是 `kernel/` 之后做的部分，大多是补丁：`apply.py` 按文字找到内核里的位置，有一处对不上就停止，不会写入。

- **真机**：在我们的 HTC HD2 上运行。
- **模拟器**：在模拟器通过，真机还没有确认。
- **实验**：还没有得到证明，最多做过电脑测试。

| 文件夹 | 内容 | 状态 |
|---|---|---|
| `gpu-gl/` | 自己写的 OpenGL ES 引擎和 Adreno 200 驱动，由 GPU 画主屏幕 | 真机。已知问题：画面变化快时会闪。每次开机后要用串口命令 `gpu ios on` 打开 |
| `gpu-rect/`、`gpu-surfaces/`、`gpu-speed/`、`gpu-memory/`、`gpu-readonly/`、`gpu-wake/`、`gpu-fpsasync/` | GPU 的内核部分、计时、减少等待 | 已在真机的内核里 |
| `gpu-rows/` | GPU 可以直接读取的画面行宽（`leo_surface_row=128`） | 模拟器 |
| `show3/` | 用两个缓冲区解决闪屏（`leo_show3=1`） | 实验：做过电脑测试，已编进模拟器内核，真机没有证明 |
| `compass/` | AKM8973 指南针、手机自身磁场修正、轴向 | 真机 |
| `accel/`、`multitouch/accel-fix/` | 加速度计；总线出错后重新启动 | 真机 |
| `mic/` | iOS 麦克风（`leo_mic=8000`）和读取它的声音插件 | 真机 |
| `multitouch/` | 双指（`leo_touch_multi=1`）、延迟测量、慢速拖动（`leo_touch_slow=1`） | 已在真机的内核里。模拟器只有单指，双指还没有测试记录 |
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
| `gps/` | iOS 的 GPS（`leo_gps=1`） | 实验，真机还没有得到位置 |

脚本里的说明是开发时写的，里面的“还没测试”可能比这张表旧。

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

其他补丁需要我们还没有公开的部分（待机、设置页、调制解调器、USB、显示和声音的改动），所以现在只能阅读，不能直接用在这个内核上。补上这些部分是未完成的工作。

## 来源与授权

- GPU：见 `gpu-gl/NOTICE`（forbidden-fruit 和 Mesa freedreno，都是 MIT）。
- 天气数据来自 [Open-Meteo.com](https://open-meteo.com/)，CC BY 4.0。城市名来自 [GeoNames](https://www.geonames.org/)，CC BY 4.0。
- 引脚编号、寄存器地址和时间参数查自 HTC Leo 的 GPL Linux 内核，没有复制它的代码。
