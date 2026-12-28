"""Apple's own calibration (AKM "DOE", locationd 1491.92) run on the PC: only its arithmetic, no iOS around it."""
import struct,sys
from unicorn import *
from unicorn.arm_const import *
class AKM:
    def __init__(s,path,dt=0.025):
        d=open(path,'rb').read();u=s.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB)
        o=28
        for _ in range(struct.unpack_from('<I',d,16)[0]):
            c,z=struct.unpack_from('<II',d,o)
            if c==1:
                v,vs,fo,fs=struct.unpack_from('<4I',d,o+24)
                if v: u.mem_map(v&~4095,(vs+4095)&~4095); u.mem_write(v,d[fo:fo+fs])
            o+=z
        u.mem_map(0x70000000,0x100000);u.mem_map(0x60000000,0x1000);u.mem_write(0x60000000,b'\x70\x47'*8)
        u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,1<<30)
        u.mem_write(0x50b114,struct.pack('<I',0x60000100))
        s.this=0x70010000;s.tmp=0x70020000;s.missing=set()
        u.hook_add(UC_HOOK_CODE,s.stub,begin=0x41ed00,end=0x421000)
        u.mem_write(s.tmp,struct.pack('<d',dt));s.call(0x1e01f4,s.this,s.tmp);s.call(0x1e0240,s.this)
    def stub(s,u,a,n,_):
        r=[u.reg_read(x) for x in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2)]
        if a==0x4207b0: u.mem_write(r[0],bytes([r[1]&255])*r[2])
        elif a in(0x420790,0x4207a0): u.mem_write(r[0],bytes(u.mem_read(r[1],r[2])) if r[2] else b'')
        else: s.missing.add(a)
        lr=u.reg_read(UC_ARM_REG_LR);u.reg_write(UC_ARM_REG_PC,lr)
    def call(s,f,*a):
        u=s.u
        for r,v in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3),a): u.reg_write(r,v)
        u.reg_write(UC_ARM_REG_SP,0x700f0000);u.reg_write(UC_ARM_REG_LR,0x60000001)
        
        try: u.emu_start(f|1,0x60000000,count=50_000_000)
        except UcError as e: print(e,'pc %x lr %x'%(u.reg_read(UC_ARM_REG_PC),u.reg_read(UC_ARM_REG_LR)),['%x'%u.reg_read(UC_ARM_REG_R0+i) for i in range(13)],[hex(x) for x in s.missing]);raise SystemExit
        return u.reg_read(UC_ARM_REG_R0)
    def add(s,x,y,z):
        s.u.mem_write(s.tmp,struct.pack('<I3f',0,x,y,z));s.call(0x1e0280,s.this,s.tmp,0,s.tmp+32)
    def bias(s):
        s.call(0x1e04e0,s.this,s.tmp+64,s.tmp+96)
        return struct.unpack('<3f',s.u.mem_read(s.tmp+64,12)),struct.unpack('<i',s.u.mem_read(s.tmp+96,4))[0]
    def set(s,b,level):
        s.u.mem_write(s.tmp,struct.pack('<I3f',0,*b));s.u.mem_write(s.tmp+96,struct.pack('<i',level));s.call(0x1e0430,s.this,s.tmp,s.tmp+96)
    def reset(s): s.call(0x1e0240,s.this)
if __name__=='__main__':
    import math,random,time
    a=AKM(sys.argv[1]);r=random.Random(1);t0=time.time();last=None
    B=(105-0,14,-20);H,V=40,-5
    for n in range(40*20):
        t=n/40;h=math.radians(60*max(0,t-1));p=math.radians(25+8*math.sin(t*1.3));q=math.radians(6*math.sin(t*.9))
        # field in phone axes: x right,y top,z up; pitch p about x, roll q about y
        x,y,z=-H*math.sin(h),H*math.cos(h),V
        y,z=y*math.cos(p)+z*math.sin(p),-y*math.sin(p)+z*math.cos(p)
        x,z=x*math.cos(q)-z*math.sin(q),x*math.sin(q)+z*math.cos(q)
        a.add(*[round(v+b+r.gauss(0,.8)) for v,b in zip((x,y,z),B)])
        b,l=a.bias()
        if (b,l)!=last: print('%.3f'%t,'turned %.0f'%math.degrees(h),'bias %.1f %.1f %.1f level %d'%(*b,l));last=(b,l)
    print('missing',[hex(x) for x in a.missing],'%.1fs'%(time.time()-t0))
