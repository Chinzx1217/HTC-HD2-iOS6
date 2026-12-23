"""Actual gated iOS 6.1.6 binary: geometry change, strict input and signature scope."""
import ctypes
import hashlib
import importlib.util
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
INPUT = ROOT / 'private-reference/ios6-work/run15-backboardd-final'


def code_directory(data):
    # Independent parse of the known stock legacy SuperBlob, not patcher helpers.
    sig = 0x50a40
    magic, length, count = struct.unpack_from('>III', data, sig)
    assert magic == 0xfade0cc0 and length <= 2816
    blobs = {}
    for n in range(count):
        slot, offset = struct.unpack_from('>II', data, sig + 12 + n * 8)
        pos = sig + offset
        size = struct.unpack_from('>I', data, pos + 4)[0]
        blobs[slot] = (pos, data[pos:pos + size])
    cdpos, cd = blobs[0]
    _, _, version, flags, hashes, _, special, pages, limit = struct.unpack_from('>9I', cd)
    assert (version, flags, special, pages, limit) == (0x20100, 2, 5, 81, sig)
    return cdpos, cd, hashes, blobs


class DisplayScaleTests(unittest.TestCase):
    def setUp(self):
        self.assertTrue((HERE / 'display_scale.py').exists(), 'geometry patcher missing')
        spec = importlib.util.spec_from_file_location('display_scale', HERE / 'display_scale.py')
        self.mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.mod)
        self.original = INPUT.read_bytes()

    def test_actual_binary_changes_only_fallback_and_its_code_hash(self):
        result = self.mod.patch(self.original)
        self.assertEqual(len(result), len(self.original))
        self.assertEqual(self.original[0x63f0:0x63f4], bytes.fromhex('87ef108f'))
        self.assertEqual(result[0x63f0:0x63f4], bytes.fromhex('87ef188f'))
        pos, cd, hashes, blobs = code_directory(result)
        allowed = {0x63f2} | set(range(pos + hashes + 6 * 20, pos + hashes + 7 * 20))
        changed = {i for i, (a, b) in enumerate(zip(self.original, result)) if a != b}
        self.assertIn(0x63f2, changed)
        self.assertTrue(changed <= allowed, sorted(changed - allowed))
        for n in range(81):
            self.assertEqual(cd[hashes + n * 20:hashes + (n + 1) * 20],
                             hashlib.sha1(result[n * 4096:min((n + 1) * 4096, 0x50a40)]).digest())
        oldpos, oldcd, oldhashes, oldblobs = code_directory(self.original)
        for slot in (2, 5, 0x10000):
            self.assertEqual(blobs[slot][1], oldblobs[slot][1])
        self.assertEqual(cd[:hashes + 6 * 20], oldcd[:oldhashes + 6 * 20])
        self.assertEqual(cd[hashes + 7 * 20:], oldcd[oldhashes + 7 * 20:])
        self.assertEqual(result[0x115c:0x1328], self.original[0x115c:0x1328])
        self.assertEqual(result[0x2608c:0x26090], self.original[0x2608c:0x26090])
        self.assertEqual(result[0x63f4:0x640a], self.original[0x63f4:0x640a])
        with tempfile.TemporaryDirectory() as td:
            p = Path(td) / 'backboardd'
            p.write_bytes(result)
            check = subprocess.run(['codesign', '--verify', '--verbose=4', str(p)],
                                   capture_output=True, text=True)
            self.assertEqual(check.returncode, 0, check.stderr)

    def test_rejects_wrong_version_and_occupied_instruction(self):
        for offset in (0, 0x63f2, 0x115c, 0x2608c, 0x50a40):
            changed = bytearray(self.original)
            changed[offset] ^= 1
            with self.subTest(offset=hex(offset)), self.assertRaises(ValueError):
                self.mod.patch(bytes(changed))
        with self.assertRaises(ValueError):
            self.mod.patch(self.original[:-1])
        with self.assertRaises(ValueError):
            self.mod.patch(self.mod.patch(self.original))

    def test_llvm_assembler_and_independent_disassembler_agree_on_1_5(self):
        assembled = subprocess.run(
            ['xcrun', 'clang', '-cc1as', '-triple', 'thumbv7-apple-ios',
             '-target-cpu', 'cortex-a8', '-filetype', 'asm', '-show-encoding', '-'],
            input='.syntax unified\n.thumb\nvmov.f32 d8, #1.5\n',
            capture_output=True, text=True, check=True)
        self.assertIn('[0x87,0xef,0x18,0x8f]', assembled.stdout)
        lib = ctypes.CDLL('/Applications/Xcode.app/Contents/Developer/Toolchains/'
                          'XcodeDefault.xctoolchain/usr/lib/libLTO.dylib')
        lib.lto_initialize_disassembler()
        lib.LLVMCreateDisasm.argtypes = [ctypes.c_char_p, ctypes.c_void_p, ctypes.c_int,
                                        ctypes.c_void_p, ctypes.c_void_p]
        lib.LLVMCreateDisasm.restype = ctypes.c_void_p
        lib.LLVMDisasmInstruction.argtypes = [ctypes.c_void_p, ctypes.c_char_p,
                                             ctypes.c_uint64, ctypes.c_uint64,
                                             ctypes.c_char_p, ctypes.c_size_t]
        lib.LLVMDisasmInstruction.restype = ctypes.c_size_t
        context = lib.LLVMCreateDisasm(b'thumbv7-apple-ios', None, 0, None, None)
        result = self.mod.patch(self.original)
        output = ctypes.create_string_buffer(200)
        size = lib.LLVMDisasmInstruction(context, result[0x63f0:0x63f4], 4,
                                         0x73f0, output, 200)
        self.assertEqual(size, 4)
        self.assertIn('vmov.f32', output.value.decode())
        self.assertIn('d8, #1.500000e+00', output.value.decode())

    def test_cli_refuses_existing_output(self):
        with tempfile.TemporaryDirectory() as td:
            output = Path(td) / 'existing'
            output.write_bytes(b'preserve me')
            run = subprocess.run(['python3', str(HERE / 'display_scale.py'),
                                  str(INPUT), str(output)], capture_output=True)
            self.assertNotEqual(run.returncode, 0)
            self.assertEqual(output.read_bytes(), b'preserve me')


if __name__ == '__main__':
    unittest.main()
