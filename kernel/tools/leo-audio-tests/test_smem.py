#!/usr/bin/env python3
"""Run the real C read-only discovery core against pinned/offline SMEM.

Expected regressions: wrong channel edge/CID, unchecked TOC/ring ranges,
ambiguous targets, or permissive v1/v2 fallback must fail these tests.
No MMIO, guest process, hardware or source fixture is ever written.
"""
import ctypes as C
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PLATFORM = ROOT / "xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform"
WORKSPACE = ROOT.parents[2]
FIXTURE = WORKSPACE / "private-reference/qemu-hd2-20261018/images/smem.bin"
PIN = "abe1d01486ff53292929e5a8bd047466cd4d87d7ea70a1a64dd8b0365112f160"

class Channel(C.Structure):
    _fields_ = [(n,C.c_uint32) for n in (
        "cid", "ctype", "layout", "send_state_offset", "recv_state_offset",
        "send_fifo_offset", "recv_fifo_offset", "fifo_size", "send_state",
        "recv_state", "send_head", "send_tail", "recv_head", "recv_tail")]
class Result(C.Structure):
    _fields_ = [("version",C.c_uint32*32),("heap_initialized",C.c_uint32),
                ("heap_free_offset",C.c_uint32),("heap_remaining",C.c_uint32),
                ("channels",Channel*3)]

def word(data, offset, value):
    struct.pack_into("<I",data,offset,value)
def toc(data, item, offset=None, size=None, allocated=None):
    base=0xd0+16*item
    for at,value in ((0,allocated),(4,offset),(8,size)):
        if value is not None: word(data,base+at,value)
def entry(data, row):
    table=struct.unpack_from("<I",data,0xd0+13*16+4)[0]
    return table+row*32

class SmemTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.fixture=FIXTURE.read_bytes()
        cls.lib=None
        cls.temp=None
        if not (PLATFORM/"leo_audio_smem.c").exists(): return
        cls.temp=tempfile.TemporaryDirectory(prefix="leo-smem-")
        library=Path(cls.temp.name)/"libsmem.dylib"
        subprocess.run([os.environ.get("CC","clang"),"-std=c99","-Wall","-Wextra",
                        "-Werror","-pedantic","-shared","-fPIC","-O1",
                        str(PLATFORM/"leo_audio_smem.c"),"-o",str(library)],check=True)
        cls.lib=C.CDLL(str(library))
        cls.lib.leo_audio_smem_discover.argtypes=[C.POINTER(C.c_uint8),C.c_size_t,C.POINTER(Result)]
        cls.lib.leo_audio_smem_discover.restype=C.c_int
    @classmethod
    def tearDownClass(cls):
        if cls.temp: cls.temp.cleanup()
    def invoke(self,data=None, size=None, unaligned=False):
        self.assertIsNotNone(self.lib,"Missing real leo_audio_smem discovery core")
        data=self.fixture if data is None else bytes(data)
        raw=(C.c_uint8*(len(data)+int(unaligned)))()
        C.memmove(C.addressof(raw)+int(unaligned),data,len(data))
        pointer=C.cast(C.addressof(raw)+int(unaligned),C.POINTER(C.c_uint8))
        before=bytes(raw)
        result=Result()
        C.memset(C.byref(result),0xa5,C.sizeof(result))
        status=self.lib.leo_audio_smem_discover(pointer,len(data) if size is None else size,C.byref(result))
        self.assertEqual(bytes(raw),before,"discovery wrote its input snapshot")
        if status: self.assertEqual(bytes(result),bytes(C.sizeof(result)),"failure exposed partial descriptors")
        return status,result
    def reject(self,data,code=None,size=None):
        status,_=self.invoke(data,size)
        self.assertNotEqual(status,0)
        if code is not None: self.assertEqual(status,code)
    def test_real_pinned_snapshot_matches_name_and_edge(self):
        self.assertEqual(hashlib.sha256(self.fixture).hexdigest(),PIN)
        status,r=self.invoke()
        self.assertEqual(status,0)
        self.assertEqual([c.cid for c in r.channels],[43,48,2])
        self.assertEqual([c.ctype&255 for c in r.channels],[1,0,0])
        self.assertEqual([c.layout for c in r.channels],[2,2,2])
        self.assertEqual([c.fifo_size for c in r.channels],[8192]*3)
        self.assertEqual((r.channels[0].send_state_offset,r.channels[0].recv_state_offset), (114944,114964))
        self.assertEqual((r.channels[0].send_fifo_offset,r.channels[0].recv_fifo_offset), (114984,123176))
        self.assertEqual(r.version[4],724996)
    def test_unaligned_input(self):
        self.assertEqual(self.invoke(unaligned=True)[0],0)
    def test_channel_ids_are_discovered_not_fixed(self):
        d=bytearray(self.fixture);word(d,entry(d,43)+20,63)
        for old,new in ((57,77),(381,401)):
            d[0xd0+new*16:0xe0+new*16]=d[0xd0+old*16:0xe0+old*16]
            toc(d,old,allocated=0)
        status,r=self.invoke(d)
        self.assertEqual(status,0);self.assertEqual(r.channels[0].cid,63)
    def test_complete_snapshot_required(self):
        for n in (0,16,0x20cf,0xd1c8,1048575):
            with self.subTest(size=n): self.reject(self.fixture[:n],-2)
        self.reject(self.fixture+b"x",-2)
    def test_null_arguments_fail_closed(self):
        self.assertIsNotNone(self.lib,"Missing real leo_audio_smem discovery core")
        r=Result();C.memset(C.byref(r),0xa5,C.sizeof(r))
        self.assertEqual(self.lib.leo_audio_smem_discover(None,1048576,C.byref(r)),-1)
        self.assertEqual(bytes(r),bytes(C.sizeof(r)))
        self.assertEqual(self.lib.leo_audio_smem_discover(None,0,None),-1)
    def test_missing_or_wrong_edge(self):
        for at,value in ((28,0),(24,2)):
            d=bytearray(self.fixture);word(d,entry(d,43)+at,value);self.reject(d,-4)
    def test_exact_name_not_prefix(self):
        d=bytearray(self.fixture);d[entry(d,43):entry(d,43)+20]=b"DAL_AQ_AUD_extra\0\0\0\0";self.reject(d,-4)
    def test_duplicate_required_service_is_ambiguous(self):
        d=bytearray(self.fixture)
        d[entry(d,63):entry(d,63)+32]=d[entry(d,43):entry(d,43)+32]
        self.reject(d,-5)
    def test_duplicate_cid_is_ambiguous(self):
        d=bytearray(self.fixture);word(d,entry(d,48)+20,43);self.reject(d,-5)
    def test_channel_id_bounds(self):
        d=bytearray(self.fixture);word(d,entry(d,43)+20,64);self.reject(d,-3)
    def test_channel_table_bounds_and_size(self):
        for offset,size in ((0xfffffff0,2048),(1048570,2048),(0x100,2048),(0xd1c8,2040),(0xd1c8,2056)):
            with self.subTest(offset=offset,size=size):
                d=bytearray(self.fixture);toc(d,13,offset,size);self.reject(d,-3)
        d=bytearray(self.fixture);toc(d,13,allocated=0);self.reject(d,-4)
    def test_required_toc_bounds_and_unallocated_state(self):
        for item in (57,381):
            for offset,size in ((0xfffffffc,40),(1048568,40),(0x100,40)):
                d=bytearray(self.fixture);toc(d,item,offset,size);self.reject(d,-3)
        d=bytearray(self.fixture);toc(d,57,allocated=0);self.reject(d,-4)
    def test_v2_needs_separate_valid_fifo(self):
        for size in (0,1,2,24,16376):
            d=bytearray(self.fixture);toc(d,381,size=size);self.reject(d,-3)
        d=bytearray(self.fixture);toc(d,381,allocated=0);self.reject(d,-3)
        d=bytearray(self.fixture);toc(d,57,size=48);self.reject(d,-3)
    def test_selected_memory_ranges_must_not_overlap(self):
        d=bytearray(self.fixture);toc(d,381,offset=114944);self.reject(d,-3)
        d=bytearray(self.fixture);toc(d,381,offset=198856);self.reject(d,-3)
    def test_ring_indices_and_state_validated(self):
        for offset,value in ((114944+16,8192),(114944+12,0xffffffff),(114964+16,8192),(114964,7)):
            d=bytearray(self.fixture);word(d,offset,value);self.reject(d,-3)
        d=bytearray(self.fixture);word(d,114944+16,8191);word(d,114964+12,8191)
        status,r=self.invoke(d);self.assertEqual(status,0)
        self.assertEqual((r.channels[0].send_head,r.channels[0].recv_tail),(8191,8191))
    def test_v1_fallback_only_for_exact_legacy_layout(self):
        d=bytearray(self.fixture);toc(d,57,offset=0xc0000,size=16424);toc(d,381,allocated=0)
        word(d,0xc4,0xc4028);word(d,0xc8,0x3bfd8)
        status,r=self.invoke(d);self.assertEqual(status,0)
        c=r.channels[0]
        self.assertEqual((c.layout,c.send_state_offset,c.send_fifo_offset,c.recv_state_offset,c.recv_fifo_offset,c.fifo_size),
                         (1,0xc0000,0xc0014,0xc2014,0xc2028,8192))
        toc(d,381,allocated=1);self.reject(d,-3)
    def test_dynamic_items_must_stay_inside_initialized_heap(self):
        d=bytearray(self.fixture);toc(d,381,offset=0xc0000)
        self.reject(d,-3)
    def test_asan_ubsan_real_core(self):
        self.assertIsNotNone(self.lib,"Missing real leo_audio_smem discovery core")
        binary=Path(self.temp.name)/"smem-sanitized"
        subprocess.run([os.environ.get("CC","clang"),"-std=c99","-Wall","-Wextra",
                        "-Werror","-pedantic","-O1","-g","-fno-omit-frame-pointer",
                        "-fsanitize=address,undefined","-I",str(PLATFORM),
                        str(Path(__file__).with_name("smem_sanitize.c")),
                        str(PLATFORM/"leo_audio_smem.c"),"-o",str(binary)],check=True)
        subprocess.run([str(binary),str(FIXTURE)],check=True)
    def test_heap_metadata_bounds(self):
        for offset,value in ((0xc0,0),(0xc4,1048577),(0xc8,0xffffffff)):
            d=bytearray(self.fixture);word(d,offset,value);self.reject(d,-3)

if __name__ == "__main__": unittest.main(verbosity=2)
