# Full HD2 kernel build cycle on Windows: build, sandbox relink until the
# bindings stop moving, repack.  usage: kbuild.ps1 <out-zImage>
param([Parameter(Mandatory=$true)][string]$Out)
$w = 'E:\Download\Ai Project\HTC-HD2-iOS6-FINAL\work'
$o = "$w\xnu-hd2\xnu\BUILD\obj\RELEASE_ARM_QSD8250_LEO"
$inc = "$w\xnu-hd2\xnu\security\leo_photos_sandbox_payload.inc"
$apl = "$w\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform"
Copy-Item "$w\usb-serial\IOS6LeoUSBSerial.cpp" "$apl\IOS6LeoUSBSerial.cpp" -Force
function Build-Once {
  cmd /c "`"$w\build-win.cmd`" release" | Out-Null
  $f = Get-ChildItem "$w\build-logs" | Sort-Object LastWriteTime | Select-Object -Last 1
  $e = Select-String -Path $f.FullName -Pattern ' error: |\*\*\* |[Uu]ndefined symbol' -Context 0,8 |
       Select-Object -First 6 | ForEach-Object { $_.Line; $_.Context.PostContext }
  if ($e) { $e; "BUILD FAILED ($($f.Name))"; exit 1 }
}
Build-Once
for ($i = 1; $i -le 4; $i++) {
  $c = py -3 "$w\tools\sb_relink.py" check $inc "$o\mach_kernel.sys" | Select-Object -Last 1
  "pass $i : $c"
  if ($c -match 'moved: 0\b') { break }
  py -3 "$w\tools\sb_relink.py" relink $inc "$o\mach_kernel.sys" | Out-Null
  Remove-Item "$o\security\RELEASE\leo_photos_sandbox.o" -Confirm:$false
  py -3 -c "import sys;open(sys.argv[1],'w').close()" "$o\security\RELEASE\Makedep"
  Build-Once
}
if ($c -notmatch 'moved: 0\b') { 'RELINK DID NOT SETTLE'; exit 1 }
New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
py -3 "$w\qemu\hd2.py" repack "$o\mach_kernel" $Out
'BUILD OK'
