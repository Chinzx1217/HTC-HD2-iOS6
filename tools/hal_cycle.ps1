# one HAL plug-in test cycle: quit emulator 2, swap the plug-in in the virtual SD, start again
param([string]$Kernel='out\zImage-L1',[string]$Extra='leo_audio=1',[switch]$Release)
$env:HD2_ARCHIVE='E:\Download\Ai Project\HTC-HD2-iOS6-FINAL'; Set-Location "$env:HD2_ARCHIVE\work"
$rp='wifi-panel\tools\rootfs_patch.py'
py -3 tools\emu_multi.py 2 quit; Start-Sleep 1
if($Release){py -3 audio-hal\tools\build.py null}else{py -3 audio-hal\tools\build.py null --locktrace}
if($LASTEXITCODE){'BUILD FAILED';exit 1}
py -3 $rp apply audio-hal\out\null-slot\ROOTFS-INVERSE.json qemu\sd\virtual-sd.img --sd ios6/ROOTFS.HFS
if($LASTEXITCODE){'INVERSE FAILED';exit 1}
py -3 audio-hal\tools\hal_slot.py | Select-String 'delta_runs'
py -3 $rp apply audio-hal\out\null-slot\ROOTFS-DELTA.json qemu\sd\virtual-sd.img --sd ios6/ROOTFS.HFS
$smem='msm-modem.smem-image=E:/Download/Ai Project/HTC-HD2-iOS6-FINAL/work/out/qemu-smem-synthetic.bin'
py -3 tools\emu_multi.py 2 run --window --kernel $Kernel --cmdline "leo_sd_wide=0 leo_seal_fast=1 $Extra" -- -global "`"$smem`""