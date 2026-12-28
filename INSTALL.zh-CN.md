# 安装、还原和已知问题

[English](INSTALL.md) | [回到主页](README.zh-CN.md) | [更新记录](CHANGELOG.zh-CN.md)

> 下面写的 12 月 28 日安装包还没有发布。现在最新的安装包在[发布页](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases)。

## 1. 需要准备

- 能用 MAGLDR 的 HTC HD2
- 一台装了 [Python 3.8](https://www.python.org/downloads/) 或更新版本的电脑
- 你自己能开机的 RUN55 SD 卡（FAT32）

下载包里没有苹果、HTC 或 Broadcom 的文件，安装器会从你自己的卡里取：

| 文件 | 在 SD 卡的哪里 | 没有会怎样 |
|---|---|---|
| iOS 系统镜像 | `ios6/ROOTFS.HFS` | 安装器停止，不会写入 |
| RUN55 的 `IOS7` 文件夹 | `IOS7/` | 请先补齐，否则 RUN55 不完整 |
| RUN55 的内核（里面有 Wi-Fi 固件和苹果的沙盒模块） | `XNU6P/zImage` | 安装器停止。也可以用 `--zimage 文件` 指定 |

我们不提供 RUN55，也没有从零制作它的教程。

## 2. 准备 SD 卡

1. 关掉手机，用读卡器把 SD 卡接到电脑。也可以在 MAGLDR 里选 USB Mass Storage。
2. 看一下盘符，下面用 `G:` 举例。
3. 把整张卡复制到电脑，作为备份。

## 3. 安装

1. 下载 `HD2-iOS6-update-20261228.zip`，解压。
2. 在解压出来的文件夹里打开命令行，先检查。这一步不会写入：
   ```
   python install.py G: --check
   ```
3. 看到 `Card is RUN55, kernel can be made` 就可以安装，时区换成你自己的：
   ```
   python install.py G: --timezone Asia/Shanghai
   ```
4. 看到 `DONE` 后，安全弹出 SD 卡。请保留生成的 `undo-….z`，还原时要用。

## 4. 第一次开机

1. 把卡装回手机，进入 MAGLDR。
2. 在 AD SD 里选 `XNUNEW`。
3. 第一次开机会比较久，请等到锁屏出现。
4. 开机后大约一分钟，保存的设置才会全部恢复。

## 5. 连接 Wi-Fi

打开“设置”>“Wi-Fi”，选你的网络并输入密码。

手机会把密码存进 SD 卡的 `HD2WIFI.CFG`，把设置存进 `HD2SAVE.BIN`。不要把这两个文件分享给别人。

## 6. 按键

| 按键 | 作用 |
|---|---|
| 开机时按音量下 | 在苹果标志和详细日志之间切换 |
| 音量上 / 下 | 调音量 |
| 绿色接听键 | 静音，再按一次恢复铃声 |
| 返回键 | 在 App 里回到上一页，或关闭键盘。真机可用 |
| 长按电源键 | 显示滑动关机 |

## 7. 更新

先用旧版本的还原文件还原（第 8 步），再安装新版本。安装器只接受 RUN55 或已装好同一版本的卡。

## 8. 还原

- 只想用旧版本：在 MAGLDR 里选 `XNU6P`。如果旧版本表现不正常，再还原系统镜像。
- 还原系统镜像（装过不止一次时，先用最新的还原文件）：
  ```
  python install.py G: --undo undo-….z
  ```
  然后在 MAGLDR 里选 `XNU6P`。

## 9. 不能开机

1. 拔掉电池，等几秒再装回，重新选 `XNUNEW`。
2. 选 `XNU6P`。旧版本能开机，就说明手机和卡没有问题。
3. 仍然不行，就按第 8 步还原，或把备份复制回卡里。
4. 开机时按音量下键可以看到日志。请拍下最后几行，在 [Issues](https://github.com/Chinzx1217/HTC-HD2-iOS6/issues) 里告诉我们。拍照前先确认画面里没有你的 Wi-Fi 名称。

| 安装器的提示 | 意思 |
|---|---|
| `no RUN55 on this card` | 没有找到 `ios6/ROOTFS.HFS`，或大小不对 |
| `ios6/ROOTFS.HFS is not the one of RUN55` | 系统镜像已被改过，请换回原来的 RUN55 镜像 |
| `this XNU6P/zImage is not the one of RUN55` | 内核不对，请用 `--zimage` 指定原来的文件 |
| `HD2DATA.BIN ... is on this card` | 卡里有永久存储，安装器不会写入 |

## 已知问题

- **死机**：画面亮着卡住，声音还在，屏幕关不掉。拔掉电池，等几秒再装回去开机。原因还不清楚。
- 触摸可能会失灵，画面还在动。重启后恢复，有时过几分钟自己恢复。
- 不包含蓝牙，因为需要 Broadcom 的固件。在我们的手机上耳机可以配对和播放，但打开要 10 秒以上，音质一般。
- 照片、截图和 App 的数据在重启后不会保留。
- 相机预览很卡，可能会停住。照片只有约 30 万像素，没有对焦、录像和闪光灯。
- 收音机收不到电台，SIM 卡的电话、短信和移动数据没有确认能用。
- 自动登录和保存的密码在重启后不会保留。
- 锁屏密码没有测试过，请不要设置。
- YouTube 加载慢，画质一般。
- GPS：在 12 月 25 日的旧内核上，测试页能找到位置；其他 App 能不能用还没有确认。为了省电，每次开机后“定位服务”都是关闭的。
- 开机后约一分钟，设置才会恢复。
- 死机或拔电池后，下一次开机可能会关闭 GPU。可以在“设置”>“HTC HD2”里重新打开。
- Wi-Fi 可能会断开。
- 按键振动在有些地方没有，例如搜索页。
- 防闪烁（No Flicker）有可能让手机卡死；卡死时长按电源键 10 秒，或拔掉电池，然后在“设置”>“HTC HD2”里关掉它。
- 通知灯的修复还没有在真机上确认。

## 和我们手机的区别

[主页](README.zh-CN.md)上标为 100% 的功能，除了蓝牙，这个包都包含。不同的地方：

- **内核**：和真机上的内核用同一份源码，但去掉了我们手机的 Wi-Fi 地址、苹果的 USB 编号、蓝牙固件和保存配对的代码。
- 不包含爱思助手需要的部分、SIM 测试开关、Cydia 和永久存储。所以 App 的数据在重启后不会保留。
- 安装器会给你的手机随机生成一个 Wi-Fi 地址。
- 设置和 Wi-Fi 的后台程序用公开源码重新编译，没有钥匙串代码。
- YouTube 和手电筒用我们自己画的图标，天气里的来源图片也是我们自己画的。我们手机上的“天气”和 AssistiveTouch 使用苹果原来的图片，这些不能公开，所以包里没有。
- 不包含歌曲和我们的壁纸。你会看到 RUN55 原来的壁纸。

## 授权

内核使用 Apple Public Source License 2.0，YouTube App 里的 FFmpeg 使用 LGPL 2.1，Safari 用的 Mbed TLS 使用 Apache License 2.0。地图来自 [OpenStreetMap](https://www.openstreetmap.org/copyright) 的贡献者。城市名称包含 [GeoNames](https://www.geonames.org) 的数据，使用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)，经过我们修改。详细内容在包里的 `NOTICE.txt`。本项目与 Apple、HTC、Google 无关。
