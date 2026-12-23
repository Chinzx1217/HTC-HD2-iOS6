"""Real C DAL wire/transaction core; no mock DSP playback success claims."""
import ctypes as C
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

PLATFORM = Path(__file__).resolve().parents[2] / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class Client(C.Structure):
    _fields_ = [(n, C.c_uint32) for n in ('local','remote','phase','ddi','prototype','reply_length')] + [('deadline',C.c_uint64),('reply',C.c_uint8*512)]
class Frame(C.Structure):
    _fields_ = [(n,C.c_uint32) for n in ('length','ddi','prototype','msgid','source','destination')]+ [('body',C.c_uint8*512)]

def frame(body=b'', msgid=0x81, source=0xd5000010, dest=0x1234, ddi=0, proto=0, version=0x11):
    return struct.pack('<IIII',16+len(body)|(version<<16), ddi|(proto<<16)|(msgid<<24),source,dest)+body

def ptr(data):
    return (C.c_uint8*len(data)).from_buffer_copy(data)

class DALTests(unittest.TestCase):
    @classmethod
    def tearDownClass(cls):
        if hasattr(cls,'tmp'): cls.tmp.cleanup()
    def lib(self):
        source=Path(os.environ.get('LEO_DAL_SOURCE', str(PLATFORM/'leo_audio_dal.c')))
        self.assertTrue(source.exists(),'DAL wire/transaction core is not implemented')
        cls=type(self)
        if not hasattr(cls,'dll'):
            cls.tmp=tempfile.TemporaryDirectory(prefix='hd2-audio-dal-')
            output=Path(cls.tmp.name)/'dal.dylib'
            subprocess.run(['clang','-std=c99','-Wall','-Wextra','-Werror','-dynamiclib','-I',str(PLATFORM),str(source),'-o',str(output)],check=True)
            cls.dll=C.CDLL(str(output))
            d=cls.dll
            d.leo_audio_dal_init.argtypes=[C.POINTER(Client),C.c_uint32]
            d.leo_audio_dal_attach.argtypes=[C.POINTER(Client),C.c_uint32,C.c_uint64,C.c_uint64,C.c_void_p,C.c_uint32,C.POINTER(C.c_uint32)]
            d.leo_audio_dal_call.argtypes=[C.POINTER(Client),C.c_uint32,C.c_uint32,C.c_void_p,C.c_uint32,C.c_uint64,C.c_uint64,C.c_void_p,C.c_uint32,C.POINTER(C.c_uint32)]
            d.leo_audio_dal_receive.argtypes=[C.POINTER(Client),C.c_void_p,C.c_uint32,C.c_uint64,C.POINTER(C.c_uint32)]
            d.leo_audio_dal_decode.argtypes=[C.c_void_p,C.c_uint32,C.POINTER(Frame),C.POINTER(C.c_uint32)]
            d.leo_audio_dal_tick.argtypes=[C.POINTER(Client),C.c_uint64]
        return cls.dll
    def client(self):
        d=self.lib(); c=Client(); self.assertEqual(d.leo_audio_dal_init(C.byref(c),0x1234),0); return d,c
    def attach(self,d,c,now=100,timeout=50):
        out=(C.c_uint8*528)(); n=C.c_uint32()
        rc=d.leo_audio_dal_attach(C.byref(c),0x02000028,now,timeout,out,len(out),C.byref(n))
        return rc,bytes(out[:n.value])
    def receive(self,d,c,data,now=110):
        used=C.c_uint32(99)
        rc=d.leo_audio_dal_receive(C.byref(c),ptr(data),len(data),now,C.byref(used))
        return rc,used.value
    def ready(self):
        d,c=self.client(); self.assertEqual(self.attach(d,c)[0],0)
        self.assertEqual(self.receive(d,c,frame(bytes(68)))[0],0)
        self.assertEqual((c.phase,c.remote),(2,0xd5000010)); return d,c
    def test_audio_attach_uses_original_named_service(self):
        d,c=self.client()
        self.assertTrue(hasattr(d,'leo_audio_dal_attach_ex'),'named AudioQdsp ATTACH is missing')
        d.leo_audio_dal_attach_ex.argtypes=[C.POINTER(Client),C.c_uint32,C.c_void_p,C.c_uint32,C.c_uint64,C.c_uint64,C.c_void_p,C.c_uint32,C.POINTER(C.c_uint32)]
        out=(C.c_uint8*528)(); n=C.c_uint32()
        self.assertEqual(d.leo_audio_dal_attach_ex(C.byref(c),0x02000028,ptr(b'AudioQdsp'),9,100,50,out,528,C.byref(n)),0)
        self.assertEqual(bytes(out[:n.value]),struct.pack('<IIII',0x00110074,0x01000000,0x1234,0)+struct.pack('<I',0x02000028)+b'AudioQdsp'+bytes(87))
    def test_named_attach_rejects_overflow_and_embedded_nul(self):
        d,c=self.client()
        self.assertTrue(hasattr(d,'leo_audio_dal_attach_ex'),'named AudioQdsp ATTACH is missing')
        d.leo_audio_dal_attach_ex.argtypes=[C.POINTER(Client),C.c_uint32,C.c_void_p,C.c_uint32,C.c_uint64,C.c_uint64,C.c_void_p,C.c_uint32,C.POINTER(C.c_uint32)]
        out=(C.c_uint8*528)(); n=C.c_uint32()
        for name, length in ((bytes(64),64),(b'A\0B',3),(None,9)):
            data=ptr(name) if name is not None else None
            self.assertEqual(d.leo_audio_dal_attach_ex(C.byref(c),0x02000028,data,length,100,50,out,528,C.byref(n)),-1)
            self.assertEqual(c.phase,0)
    def test_attach_exact_linux_wire_bytes(self):
        d,c=self.client(); rc,b=self.attach(d,c)
        self.assertEqual(rc,0)
        self.assertEqual(b,struct.pack('<IIII',0x00110074,0x01000000,0x1234,0)+struct.pack('<I',0x02000028)+bytes(96))
        self.assertEqual((c.phase,c.deadline),(1,150))
    def test_parser_waits_for_full_frame_without_mutating_output(self):
        d=self.lib(); full=frame(bytes(68)); f=Frame(); f.source=0xabcdef
        for n in range(len(full)):
            used=C.c_uint32(99)
            self.assertEqual(d.leo_audio_dal_decode(ptr(full[:n]),n,C.byref(f),C.byref(used)),1)
            self.assertEqual((used.value,f.source),(0,0xabcdef))
    def test_parser_consumes_only_first_coalesced_frame(self):
        d=self.lib(); full=frame(bytes(68)); f=Frame(); used=C.c_uint32()
        self.assertEqual(d.leo_audio_dal_decode(ptr(full+full),len(full)*2,C.byref(f),C.byref(used)),2)
        self.assertEqual((used.value,f.length,f.msgid),(84,84,0x81))
    def test_parser_rejects_length_version_reserved_and_async_flag(self):
        d=self.lib()
        for word in (15|0x110000,529|0x110000,16|0x120000,16|0x80110000,16|0x01110000):
            b=struct.pack('<IIII',word,0,1,2); f=Frame(); used=C.c_uint32(9)
            self.assertEqual(d.leo_audio_dal_decode(ptr(b),len(b),C.byref(f),C.byref(used)),-1)
            self.assertEqual(used.value,0)
    def test_wrong_peer_or_reply_selector_cannot_complete(self):
        d,c=self.ready(); out=(C.c_uint8*528)(); n=C.c_uint32(); body=b'pcm'
        self.assertEqual(d.leo_audio_dal_call(C.byref(c),9,4,ptr(body),len(body),200,50,out,528,C.byref(n)),0)
        self.assertEqual(bytes(out[:n.value]),frame(body,msgid=0,source=0x1234,dest=0xd5000010,ddi=9,proto=4))
        for kw in ({'source':2},{'dest':0x1235},{'ddi':10},{'proto':3},{'msgid':0xc0}):
            base=dict(msgid=0x80,ddi=9,proto=4);base.update(kw)
            self.assertEqual(self.receive(d,c,frame(b'\0'*4,**base),210)[0],3)
            self.assertEqual(c.phase,3)
        self.assertEqual(self.receive(d,c,frame(b'\x07\0\0\0',msgid=0x80,ddi=9,proto=4),220)[0],0)
        self.assertEqual((c.phase,c.reply_length,bytes(c.reply[:4])),(2,4,b'\x07\0\0\0'))
    def test_attach_accepts_equal_numeric_handles_in_independent_namespaces(self):
        d,c=self.client(); self.attach(d,c)
        self.assertEqual(self.receive(d,c,frame(bytes(68),source=0x1234))[0],0)
        self.assertEqual((c.phase,c.remote),(2,0x1234))
    def test_attach_requires_status_zero_exact_body_and_remote(self):
        for body,source in ((bytes(4),1),(bytes(69),1),(struct.pack('<I',1)+bytes(64),1),(bytes(68),0)):
            d,c=self.client();self.attach(d,c)
            self.assertEqual(self.receive(d,c,frame(body,source=source))[0],-3)
            self.assertEqual((c.phase,c.remote),(4,0))
    def test_timeout_poisoned_client_rejects_late_reply_and_reuse(self):
        d,c=self.client();self.attach(d,c)
        self.assertEqual(d.leo_audio_dal_tick(C.byref(c),149),1)
        self.assertEqual(self.receive(d,c,frame(bytes(68)),150)[0],-2)
        self.assertEqual((c.phase,c.remote),(4,0))
        self.assertEqual(self.attach(d,c,200)[0],-4)
        self.assertEqual(self.receive(d,c,frame(bytes(68)),201)[0],-4)
    def test_invalid_deadline_capacity_and_busy_do_not_mutate(self):
        d,c=self.client();out=(C.c_uint8*116)(*([0xa5]*116));n=C.c_uint32(9)
        for now,timeout,cap in ((1,0,116),(2**64-5,10,116),(1,10,115)):
            self.assertEqual(d.leo_audio_dal_attach(C.byref(c),0x2000028,now,timeout,out,cap,C.byref(n)),-1)
            self.assertEqual((c.phase,n.value,bytes(out)),(0,0,bytes([0xa5]*116)))
        self.attach(d,c)
        self.assertEqual(self.attach(d,c)[0],-4)
    def test_max_body_and_null_length_validation(self):
        d,c=self.ready(); out=(C.c_uint8*528)(); n=C.c_uint32()
        self.assertEqual(d.leo_audio_dal_call(C.byref(c),9,0,None,1,200,50,out,528,C.byref(n)),-1)
        self.assertEqual(d.leo_audio_dal_call(C.byref(c),65536,0,None,0,200,50,out,528,C.byref(n)),-1)
        self.assertEqual(d.leo_audio_dal_call(C.byref(c),9,256,None,0,200,50,out,528,C.byref(n)),-1)
        self.assertEqual(d.leo_audio_dal_call(C.byref(c),9,0,ptr(bytes(513)),513,200,50,out,528,C.byref(n)),-1)
        self.assertEqual(d.leo_audio_dal_call(C.byref(c),9,0,ptr(bytes(512)),512,200,50,out,528,C.byref(n)),0)
        self.assertEqual(n.value,528)
    def test_malformed_reply_poisoned_without_publishing_data(self):
        d,c=self.client(); self.attach(d,c)
        self.assertEqual(self.receive(d,c,frame(bytes(68),version=0x12))[0],-1)
        self.assertEqual((c.phase,c.remote,c.reply_length),(4,0,0))

if __name__=='__main__':unittest.main()
