"""RUN43: pinned local battery-unknown consumer guard; honest legacy ad-hoc SHA1.

Valid readings retain the native update path. Unknown readings clear charging
state and hide numeric/charging status items. Exact original entitlements and
all non-CodeDirectory signing blobs are preserved. No Apple CMS claim.
"""
import hashlib, struct
import legacy_sign
INPUT_SHA="92a545e0e9b19509092e57ab847f2f0a5b5c123385a73c100036671d64ca5368"
INPUT_CD="468cde2ce76d567836aba6161881efd463b77990"
OUTPUT_SHA="33f201d19a81114c5de5a10435482588058cfff8c082b997f64a5008f266b7e6"
OUTPUT_CD="107e67c0e2e81f6d5b65665172d5733b9570656c"
def _require(ok,message):
    if not ok: raise ValueError(message)
CAVE_FILE=0x2700
CAVE_VM=0x3700
CAVE_END=0x3188
MSGSEND=0x213e24
SEL_REGISTER=0x213e4c

class Asm:
    def __init__(self):
        self.b=bytearray(); self.labels={}; self.fix=[];self.asm=[]
    @property
    def pc(self): return CAVE_VM+len(self.b)
    def mark(self,s): self.labels[s]=self.pc
    def h(self,v,text=""):
        self.asm.append((self.pc,text));self.b+=struct.pack("<H",v)
    def w(self,a,b,text=""):
        self.asm.append((self.pc,text));self.b+=struct.pack("<HH",a,b)
    def mov(self,d,s):self.h(0x4600|(s<<3)|(d&7)|((d&8)<<4),f"mov r{d}, r{s}")
    def imm(self,d,v):self.h(0x2000|(d<<8)|v,f"movs r{d}, #{v}")
    def mov16(self,d,v,top=False):
        self.w((0xf2c0 if top else 0xf240)|((v>>12)&15)|((v>>11)&1)<<10,
               ((v>>8)&7)<<12|(d<<8)|(v&255),f"mov{'t' if top else 'w'} r{d}, #{v:#x}")
    def ptr(self,d,target,load=False):
        # add-high-register PC reads the address of its own instruction + 4.
        v=(target-(self.pc+12))&0xffffffff
        self.mov16(d,v&0xffff);self.mov16(d,v>>16,True)
        self.h(0x4478|(d&7)|((d&8)<<4),f"add r{d}, pc")
        if load:self.h(0x6800|(d<<3)|d,f"ldr r{d}, [r{d}]")
    def branch(self,target,kind="b"):
        pos=len(self.b);self.b+=b"\0"*4;self.fix.append((pos,target,kind))
    def cond(self,target,cond):
        pos=len(self.b);self.b+=b"\0"*2;self.fix.append((pos,target,cond))
    def finish(self):
        for pos,t,k in self.fix:
            dst=self.labels[t] if isinstance(t,str) else t;a=CAVE_VM+pos
            if isinstance(k,int):
                delta=dst-a-4
                _require(delta % 2 == 0 and -256 <= delta <= 254, 'battery guard invariant at line 37')
                struct.pack_into("<H",self.b,pos,0xd000|(k<<8)|((delta>>1)&255))
            else:self.b[pos:pos+4]=branch_bytes(a,dst,k)
        return bytes(self.b)

def branch_bytes(a,t,kind="b"):
    base=((a+4)&~3) if kind=="blx" else a+4
    delta=t-base
    _require(delta % (4 if kind == 'blx' else 2) == 0 and -(1 << 24) <= delta < 1 << 24, 'battery guard invariant at line 45')
    v=delta&0x1ffffff;s=(v>>24)&1;i1=(v>>23)&1;i2=(v>>22)&1
    j1=1^(i1^s);j2=1^(i2^s)
    h1=0xf000|(s<<10)|((v>>12)&0x3ff)
    h2=(0xc000 if kind=="blx" else 0x9000)|(j1<<13)|(j2<<11)|((v>>1)&0x7ff)
    return struct.pack("<HH",h1,h2)

def helper():
    a=Asm()
    a.mark("nil_guard")
    a.h(0x2a00,"cmp r2, #0")
    a.cond("original_update",1) # NE
    # Twenty bytes of saved registers + 12 bytes locals = 32, ABI-aligned.
    a.h(0xb5f0,"push {r4,r5,r6,r7,lr}")
    a.h(0xb083,"sub sp, #12")
    a.mov(4,0)
    # Preserve the original FireWire alert cleanup before clearing its state.
    a.ptr(1,0x24f500,True)
    a.mov(0,4);a.imm(2,0);a.branch(MSGSEND,"blx")
    # Actual original non-fragile ivar offset reference; do not hardcode +0x35.
    a.ptr(1,0x26d944,True)
    a.h(0x5c60,"ldrb r0, [r4,r1]")
    a.w(0xf020,0x0058,"bic r0,r0,#0x58")
    a.h(0x5460,"strb r0, [r4,r1]")
    a.ptr(0,0x2552b8,True) # NSNotificationCenter
    a.ptr(1,0x24e874,True) # defaultCenter
    a.branch(MSGSEND,"blx")
    a.mov(5,0)
    a.ptr(6,0x24eb18,True) # postNotificationName:object:userInfo:
    for note in (0x25af7c,0x25af8c,0x25afac):
        a.ptr(2,note)
        a.mov(0,5);a.mov(1,6);a.imm(3,0);a.h(0x9300,"str r3,[sp]")
        a.branch(MSGSEND,"blx")
    a.h(0xb003,"add sp,#12");a.h(0xbdf0,"pop {r4,r5,r6,r7,pc}")
    a.mark("original_update")
    a.h(0xb5f0,"push {r4,r5,r6,r7,lr}")
    a.h(0xaf03,"add r7,sp,#12")
    a.branch(0x189b4)

    a.mark("status_guard")
    # Original _updateBatteryItems prologue has saved r4-r8,sl,fp and set r8=self.
    a.ptr(0,0x2552c4,True) # UIDevice class
    a.ptr(1,0x24e890,True) # currentDevice
    a.branch(MSGSEND,"blx")
    a.mov(4,0)
    # There is no batteryState selref in this executable; use its existing
    # sel_registerName ARM stub and an owned PC-relative C string below.
    string_ptr=len(a.b)
    for _ in range(5):a.h(0,"batteryState PC-relative pointer fixup")
    a.branch(SEL_REGISTER,"blx")
    a.mov(1,0);a.mov(0,4)
    a.branch(MSGSEND,"blx")
    a.h(0x2800,"cmp r0,#0");a.cond("status_unknown",0)
    # Reproduce displaced original movw; original movt/add PC remain in place.
    a.mov16(0,0xbb18);a.branch(0xe2da8)

    a.mark("status_unknown")
    a.ptr(5,0x26e888,True) # _data ivar offset is 4 on the pinned build.
    a.h(0x9502,"str r5,[sp,#8]")
    a.imm(5,0) # nil -> existing tail selects immutable native empty string
    a.ptr(6,0x24ff1c,True)
    for item in (6,7,8):
        a.mov(0,8);a.mov(1,6);a.imm(2,item);a.imm(3,0);a.branch(MSGSEND,"blx")
    a.branch(0xe309c)
    while a.pc&3:a.h(0xbf00,"nop")
    a.mark("batteryState_string")
    a.b+=b"batteryState\0"
    # Resolve the string pointer with the same movw/movt/add-PC encoding.
    tmp=Asm();tmp.b=bytearray(b"\0"*string_ptr)
    tmp.ptr(0,a.labels["batteryState_string"])
    a.b[string_ptr:string_ptr+10]=tmp.b[string_ptr:string_ptr+10]
    b=a.finish()
    _require(CAVE_FILE + len(b) <= CAVE_END, 'battery guard invariant at line 117')
    return b,a.labels

def candidate(original,rehash=False):
    _require(hashlib.sha256(original).hexdigest() == INPUT_SHA, 'not exact RUN42 member')
    before=legacy_sign.verify_legacy(original)
    _require(hashlib.sha1(before['blobs'][0]).hexdigest() == INPUT_CD, 'battery guard invariant at line 123')
    _require(original[9960:9972] == bytes.fromhex('240a0fe3ff0f4fe31eff2fe1'), 'battery guard invariant at line 124')
    code,labels=helper()
    _require(not any(original[CAVE_FILE:CAVE_END]), 'cave not wholly free')
    hooks=[
        (0x179b0,0x189b0,bytes.fromhex("f0b503af"),labels["nil_guard"]),
        (0xe1da4,0xe2da4,bytes.fromhex("4bf61830"),labels["status_guard"]),
    ]
    out=bytearray(original);out[CAVE_FILE:CAVE_FILE+len(code)]=code
    for off,vm,old,target in hooks:
        _require(original[off:off + 4] == old, 'battery guard invariant at line 133')
        out[off:off+4]=branch_bytes(vm,target)
    if rehash:out=bytearray(legacy_sign.rehash_existing(out))
    after=legacy_sign.signature(out)
    _require(len(out) == len(original), 'battery guard invariant at line 137')
    _require(before['identifier'] == after['identifier'], 'battery guard invariant at line 138')
    _require(all((after['blobs'][k] == v for k, v in before['blobs'].items() if k)), 'battery guard invariant at line 139')
    if rehash:legacy_sign.verify_legacy(out)
    return bytes(out)

def patch(original):
    out=candidate(original,rehash=True)
    _require(hashlib.sha256(out).hexdigest()==OUTPUT_SHA,"unexpected output bytes")
    _require(hashlib.sha1(legacy_sign.verify_legacy(out)["blobs"][0]).hexdigest()==OUTPUT_CD,"unexpected output CodeDirectory")
    return out
