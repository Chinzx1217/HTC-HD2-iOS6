HD2 传歌 / HD2 Songs                                28 December 2026

==== 中文 ====

双击 HD2-Songs.exe 就能用，不用安装，不用 Python。需要 64 位的 Windows 10 或 11。
三页: 音乐、照片、应用。有永久存储 (ios6\HD2DATA.BIN) 的卡和没有的卡都可以用。

用法
1. 把手机关机。按住电源键开机，不要松手，直到出现 MAGLDR 菜单。
2. 打开 USB Mass Storage，用 USB 线接电脑，再打开 HD2-Songs.exe。用读卡器也可以。
3. 在上面选一页，点第一个按钮从电脑添加。写入时不要拔线。
4. 完成后在 Windows 弹出磁盘，在手机退出 USB Mass Storage，启动 iOS。
窗口里的“使用方法”随时可以再看一次。

三页
- 音乐: mp3 m4a aac wav caf aif aiff，和同名的 .lrc 歌词。添加、删除、复制到电脑。
- 照片: 把图片放进“相机胶卷”；把手机里的照片和视频复制到电脑。视频不能放进手机。
- 应用: 安装 .ipa (32 位，iOS 6.1.6 或更早)，移除。只能装作者自己提供 .ipa 的免费应用或自己做的应用。
  App Store 的文件是加密的，不能装，破解的也不能装。每个应用有自己的文件夹，和 iTunes 装的一样，
  所以应该也能在手机上长按图标、点 X 删除 (还没有在手机上试过)。

说明
- 第一次每样请只放一个，在手机上看过没问题再放别的。
- 撤销上一步: 只在手机还没有启动 iOS 之前可以。
- 有永久存储时，写入中断 (拔线、断电) 不会弄坏手机：已完成的在，没完成的不在。没有永久存储时，不要启动 iOS，
  重新接上，打开程序，它会先帮你还原。
- 程序只写 ios6\HD2DATA.BIN (没有它时写 ios6\ROOTFS.HFS)，大小和位置不变。不碰 Android 和别的文件。
- 撤销用的文件在 %LOCALAPPDATA%\HD2-Songs。
- 程序没有数字签名，Windows 第一次可能会显示 SmartScreen 提醒。不要为了它关掉 Windows 的保护。
- 已在电脑上用系统文件的副本测试。还没有在真手机上测试；应用安装以后能不能在手机上打开也还没有试过。

==== English ====

Double click HD2-Songs.exe. No installation, no Python. It needs 64-bit Windows 10 or 11.
Three pages: Music, Photos, Apps. Cards with the permanent storage (ios6\HD2DATA.BIN) and cards without it both work.

How
1. Switch the phone off. Switch it on and keep the power button pressed until the MAGLDR menu appears.
2. Open USB Mass Storage, connect the USB cable to the PC, then open HD2-Songs.exe. A card reader works too.
3. Choose a page at the top; the first button adds from the PC. Do not pull the cable while it writes.
4. When done, eject the drive in Windows, leave USB Mass Storage on the phone and start iOS.

The pages
- Music: mp3 m4a aac wav caf aif aiff and .lrc lyrics of the same name. Add, delete, copy to the PC.
- Photos: put pictures into the Camera Roll; copy the phone's pictures and videos to the PC. Videos cannot be put on the phone.
- Apps: install an .ipa (32-bit, iOS 6.1.6 or older), remove it. Only free apps whose makers offer the .ipa, or your own.
  App Store files are encrypted and are refused, cracked ones as well. Each app gets its own folder, as from
  iTunes, so it should also be possible to delete it on the phone: hold the icon, tap the X (not tried on a phone yet).

Notes
- The first time add one thing of each kind only, look at it on the phone, then add the others.
- Undo works only until iOS has been started.
- With the permanent storage a broken-off writing does no harm: what was complete is there, the rest is not. Without it do not start iOS;
  connect again and open the program, it offers to take the change back first.
- Only ios6\HD2DATA.BIN is written (ios6\ROOTFS.HFS when there is none); its size and place stay. Android and other files are left alone.
- The files for undo are in %LOCALAPPDATA%\HD2-Songs.
- The exe is not signed, so Windows may show a SmartScreen warning the first time. Do not switch off the protection of Windows for it.
- Tested on a PC with copies of the system file. Not yet tested on a real phone; whether an installed app opens there is not known yet.

==== 日本語 ====

HD2-Songs.exe をダブルクリックします。インストール不要、64ビットのWindows 10 / 11用です。ミュージック、写真、アプリの3ページがあります。
電源ボタンを押したまま起動してMAGLDRメニューを出し、USB Mass Storageを開いてPCにつなぎます。書き込み中はケーブルを抜かないでください。
終わったらWindowsでドライブを取り出し、USB Mass Storageを終わってiOSを起動します。「元に戻す」はiOSを起動するまで使えます。
アプリは作者が配布している無料の .ipa か自作のものだけです（32ビット、iOS 6.1.6以前）。App Storeのファイルは入れられません。
PC上のコピーでテスト済みですが、実機ではまだ試していません。

==== Licence / 许可 ====

No file from Apple, HTC or Broadcom is in this program. The program is our own / 程序是我们自己的。
Source / 源代码: https://github.com/Chinzx1217/HTC-HD2-iOS6
Inside the exe: Python (PSF licence, https://docs.python.org/3/license.html), Tcl/Tk (https://www.tcl-lang.org/software/tcltk/license.html),
Pillow (MIT-CMU licence, https://github.com/python-pillow/Pillow/blob/main/LICENSE), SQLite (public domain),
PyInstaller's start program (GPL with an exception for bundled programs, https://pyinstaller.org/en/stable/license.html), Microsoft C runtime.
Not affiliated with Apple or HTC. No warranty, use it at your own risk / 不提供任何保证，风险自负。
