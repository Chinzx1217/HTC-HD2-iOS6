# HTC HD2 移动数据设置

这是已有 HTC HD2 设置页的增量更新，适用于 Windows 和 Python 3。先备份 SD 卡，把发布的 ZIP 解压到电脑。以下命令中的 G: 换成手机卡的实际盘符。

```powershell
python install_settings.py G:
python install_settings.py G: --write
```

第一条命令只检查。第二条会在验证原设置页版本后更新设置程序和四份语言文件，并从卡上读回比对。有永久存储时通过 HD2DATA.BIN 安装。内核和启动配置保持原样。

在“设置 → HTC HD2 → 移动数据”可以添加、编辑和选择 APN。“仅 2G”“仅 3G”和“双模”目前保存偏好，尚未控制基带。运营商页面接入了可选的内核搜网接口；在 B17 上会显示该接口暂不可用。网络注册、通话和流量需要另外验证。

如需立即回退，请在首次开机前使用安装时输出的日志文件，再读一次检查结果：

```powershell
python install_settings.py G: --undo settings-undo-实际文件名.bin
python install_settings.py G: --undo settings-undo-实际文件名.bin --write
```

开机或其他写卡操作后，回退工具可能拒绝旧日志，请保留完整备份。若预检提示旧页面版本不匹配，应保留现有版本。

## English

Extract the release ZIP to the PC. Use the first command above to check an existing installation and the second to update it. The installer verifies the existing Settings version, updates five files and reads them back. APN selection feeds the existing cellular service. Network type is stored as a preference. Manual carrier selection requires a compatible kernel. B17 displays an availability message. Use the undo commands before booting if needed.
