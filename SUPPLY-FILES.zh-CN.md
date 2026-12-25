# 需要自己准备的文件

[English](SUPPLY-FILES.md) | [回到主页](README.zh-CN.md) | [源码状态](SOURCE-STATUS.zh-CN.md)

苹果的文件、HTC 的固件和图片、我们自己的数据都不在这个仓库里，这里也不提供下载链接。请从你自己的设备，或该设备的原版固件里取出。

## 安装发布版

下面是 [2026 年 12 月 25 日发布版](https://github.com/Chinzx1217/HTC-HD2-iOS6/releases/tag/v2026.12.25)的安装器需要的文件。安装器的源码在 `installer/`。

| 文件 | 用途 | 从哪里取 | 放在哪里、叫什么 | 没有会怎样 |
|---|---|---|---|---|
| RUN55，原始移植的完整版 | iOS 本身、Wi-Fi 固件、沙盒模块、苹果标志 | 你自己能用的 RUN55 卡 | SD 卡上：`ios6/ROOTFS.HFS`、`IOS7/`、`XNU6P/zImage` | 安装器停止，不会写入 |
| RUN55 的 `zImage`（`XNU6P` 里已经没有时） | 安装器从里面取 Wi-Fi 固件和沙盒模块 | 你的 RUN55 备份 | 任何位置，用 `--zimage 文件` 指定 | 安装器停止 |

其他都不用准备：安装器会用你卡里的系统镜像生成开机标志，随机生成 MAC 地址，并建立空白的 `HD2WIFI.CFG` 和保存手机设置用的空白 `HD2SAVE.BIN`。怎样用自己的 iOS 6.1.6 文件做出 RUN55 卡，这里还没有说明。

## 自己编译

`WORK` 是工作文件夹，见[文件夹对应](SOURCE-STATUS.zh-CN.md#文件夹对应)。

| 文件 | 用途 | 从哪里取 | 放在哪里、叫什么 | 没有会怎样 |
|---|---|---|---|---|
| iOS 6.1.6 系统镜像 | 取得系统函数列表，用来链接和检查 | 你的 RUN55 卡，`ios6/ROOTFS.HFS` | `WORK\..\RUN55\BOOT\ios6\ROOTFS.HFS` | 不能编译任何手机程序 |
| 函数列表 | 链接 | 由上面的镜像生成：`python wifi-panel\tools\dyldcache.py ROOTFS.HFS index wifi-panel\sdk\ios6-index.json.gz`（先建立 `wifi-panel\sdk`） | `WORK\wifi-panel\sdk\ios6-index.json.gz` | 同上 |
| iOS SDK 9.3，只用头文件 | 编译 | 你自己的苹果 Xcode | `wifi-panel\tools\build.py` 里的 `SDK_HEADERS` 路径 | 同上 |
| Android NDK r23、Windows 版 ld64、MSYS2 | 编译器、链接器 | 各自的项目 | `wifi-panel\tools\build.py` 里的 `LLVM`、`LD`、`MSYS_BIN` 路径 | 同上 |
| 苹果的 AppleMatch 和 Sandbox 模块 | iOS App 的沙盒 | 你的 iOS 6 内核，见 `kernel\tools\leo-sandbox-loader\README.md` | `kernel\xnu\security\leo_photos_sandbox_payload.inc` | **内核不能编译**（未完成） |
| Wi-Fi 固件和主板参数表 | Wi-Fi | HD2 的 HTC 原版 ROM（`rtecdc.bin`）和 Linux 主板参数表，见 `kernel\tools\leo-wifi-payload\README.md` | 用 `payload.py` 生成 `IOS6LeoWiFiPayload.inc`，放进 `kernel\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform` | 源码有不带它的分支：没有 Wi-Fi。我们没有测过 |

GPU 微码已经在源码里，并附有它自己的授权，不用另外找。

## 单个功能

| 文件 | 用途 | 从哪里取 | 放在哪里、叫什么 | 没有会怎样 |
|---|---|---|---|---|
| `bcm4329.hcd`、`BCM4329B1.boot.script` | 蓝牙（开发中） | 你的 HD2 ROM 里的蓝牙固件；脚本说明在 `bluetooth\README.md` | `WORK\bt-rootfs\private\etc\bluetool\` | 不要运行 `card_bt.py`，缺文件时它会停止。其他功能不受影响 |
| `ftp-proxy` | 天气：我们会替换这个苹果程序，原文件留着用来还原 | `python wifi-panel\tools\hfs.py ROOTFS.HFS cat /usr/libexec/ftp-proxy weather\ref\ftp-proxy.apple` | `WORK\weather\ref\ftp-proxy.apple` | `card_weather.py` 会停止，不装天气就可以 |
| 苹果的城市列表和来源小图片 | 天气：旧城市编号，以及写上正确来源的图片 | `python weather\ref\peek2.py` 会从你的镜像里取出 | `WORK\weather\ref\root\` | `make_cities.py` 和 `make_pictures.py` 会停止 |
| `cities15000.zip` | 天气：城市名 | [GeoNames](https://download.geonames.org/export/dump/)（CC BY 4.0） | `WORK\weather\geonames\cities15000.zip` | `make_cities.py` 会停止 |
| YouTube App：图标 | 主屏幕 | 你自己的 PNG 图片 | `WORK\youtube\art\`：`Icon.png`（59 x 60）、`Icon@2x.png`（118 x 120） | `build_app.py` 仍会编译，但 `card_app.py` 会停止，不会写入 |
| YouTube App：启动图片 | 打开 App 时显示 | 你自己的 PNG 图片 | `WORK\youtube\art\Default.png`（320 x 480） | 同上 |
| YouTube App：下方标签图片 | 六个标签 | 你自己的 PNG 图片，单色、透明背景 | `WORK\youtube\art\`：`Tab-featured.png`、`Tab-viewed.png`、`Tab-search.png`、`Tab-favorites.png`、`Tab-recent.png`、`Tab-history.png`（30 x 30），每张再做一张 `…@2x.png`（60 x 60） | 同上 |
| FFmpeg 7.1.6 源码 | YouTube App 的播放器 | [ffmpeg.org](https://ffmpeg.org/releases/) | 解压到 `WORK\youtube\dl\ffmpeg\src\`；先建立 `WORK\youtube\out`，再运行 `python youtube\tools\fake_ld.py --list` 和 `build_ffmpeg.sh ios` | `build_app.py` 会停止 |
| HTC 手电筒图片 | 手电筒 App | 用你自己的图片 | 还没有位置：这个 App 还不在仓库里 | 只是没有这个 App |

`build_app.py` 把 App 写到 `youtube\out\next\`。`card_next.py` 从那里安装；`card_app.py` 找的是 `youtube\out\`。

## 还没有解决

- 还没有一个命令能装好我们手机上的全部功能，并自动跳过缺少文件的部分。现在每个功能有自己的 `card_….py`，不加 `--write` 就只检查。
- 有些脚本只接受我们编译的那个文件：`card_mic.py`、`card_winkey.py` 和 `card_gl.py --phone` 会比较 SHA-256。自己编译后，要把你的值写进脚本。
- 内核只接受编译时记下的搜索页程序（`leo_search_identity.h`）。请先编译这个程序，再编译内核。
- `winkey` 在这里还没有编译脚本，`winkey\back-keyboard` 已经有。
- `youtube\tools\card_app.py` 仍需要全部图片，还不能跳过你没有的图片。
- `out\b12_install.py` 只接受我们自己编译的文件，而那些文件没有公开。自己编译的话，请用每个功能的 `card_….py`。
- `hd2-settings\check\tools\card_page.py` 会把卡里的程序和我们的旧版本（`next`、`b8`、`mem`、`b11`）比较，没有那些文件就会停止。`make_panel.py` 和 `make_daemon.py` 需要旧源码 `b11`，这里没有；它们的结果在 `made\panel` 和 `daemon-src`。12 月 25 日的修复是之后直接加进 `daemon-src` 的，运行 `make_daemon.py` 会把它们去掉。
- 还没有人用全新下载的仓库完整编译过。缺什么，欢迎反馈。

不要公开 `HD2WIFI.CFG`、你的 `ROOTFS.HFS` 或还原文件：里面有你的 Wi-Fi 密钥、苹果的文件或你的数据。
