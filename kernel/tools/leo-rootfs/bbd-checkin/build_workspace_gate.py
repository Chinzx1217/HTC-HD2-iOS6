#!/usr/bin/env python3
"""Compile a position-independent Thumb bridge with the existing hd2vm linker."""
from pathlib import Path
import argparse
import subprocess
import tempfile

HERE=Path(__file__).resolve().parent
def remote(command, **kwargs):
    return subprocess.run(['ssh','-o','BatchMode=yes','hd2vm',command],check=True,**kwargs)

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('output',type=Path);a=ap.parse_args()
    if a.output.exists():raise SystemExit('output already exists; preserve it first')
    with tempfile.TemporaryDirectory(prefix='hd2-checkin-') as tmp:
        objects=[]
        for source in ('gate.c','errno.S','workspace_gate.c','workspace_audit.S'):
            obj=Path(tmp)/(source+'.o')
            subprocess.run(['xcrun','clang','--target=armv7-none-eabi','-mthumb',
                            '-mcpu=cortex-a8','-mfloat-abi=soft','-Oz','-fPIC',
                            '-fno-stack-protector','-fno-unwind-tables',
                            '-fno-asynchronous-unwind-tables','-ffreestanding','-ffunction-sections',
                            '-fno-builtin','-c',str(HERE/source),'-o',str(obj)],check=True)
            objects.append(obj)
        remote('mkdir -p hd2-checkin-rebuild')
        for name,obj in zip(('gate.o','errno.o','workspace_gate.o','workspace_audit.o'),objects):
            remote('cat > hd2-checkin-rebuild/'+name,input=obj.read_bytes())
        remote('cat > hd2-checkin-rebuild/workspace_gate.ld',input=(HERE/'workspace_gate.ld').read_bytes())
        remote('cd hd2-checkin-rebuild && arm-none-eabi-ld -T workspace_gate.ld gate.o errno.o workspace_gate.o workspace_audit.o -o gate.elf && '
               'arm-none-eabi-objcopy -O binary gate.elf gate.bin && arm-none-eabi-readelf -r gate.elf')
        result=remote('cat hd2-checkin-rebuild/gate.bin',capture_output=True).stdout
        if len(result)>460:raise SystemExit('RX padding overflow')
        with a.output.open('xb') as f:f.write(result)
        print('payload bytes:',len(result))

if __name__=='__main__':main()
