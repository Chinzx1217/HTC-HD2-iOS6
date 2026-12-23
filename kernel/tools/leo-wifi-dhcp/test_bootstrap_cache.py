#!/usr/bin/env python3
"""Exercise the actual cache generator against the exact extracted cache; no guest access."""
from pathlib import Path
import argparse
import copy
import importlib.util
import io
import os
import plistlib
import struct
import sys
import unittest
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("bootstrap_cache", HERE / "bootstrap_cache.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)
CACHE = None


class CacheTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cache = CACHE.read_bytes()
        cls.jobbytes = (HERE / "com.htcleo.wifi-dhcp.plist").read_bytes()
        cls.result, cls.inverse, cls.manifest = tool.prepare(cls.cache, cls.jobbytes)
        cls.old = plistlib.loads(cls.inverse)
        cls.newsection = cls.result[tool.SECTION_OFFSET:tool.SECTION_OFFSET + tool.SECTION_BYTES]
        cls.new = plistlib.loads(cls.newsection)

    def test_exact_new_job_and_every_original_value(self):
        tool.verify_dictionary_delta(self.old, self.new, tool.EXPECTED_JOB)
        self.assertEqual(len(self.old["LaunchDaemons"]), 162)
        self.assertEqual(len(self.new["LaunchDaemons"]), 163)
        self.assertTrue(all(tool.deep_equal(v, self.new["LaunchDaemons"][k])
                            for k, v in self.old["LaunchDaemons"].items()))
        self.assertEqual(self.new["LaunchDaemons"][tool.JOB_KEY]["ThrottleInterval"], 30)

    def test_typed_equality_rejects_number_for_boolean(self):
        self.assertFalse(tool.deep_equal({"v": True}, {"v": 1}))

    def test_exact_sizes_and_padding_before_offset_table(self):
        self.assertEqual(len(self.result), tool.INPUT_BYTES)
        self.assertEqual(len(self.newsection), tool.SECTION_BYTES)
        width, refs, count, top, table = struct.unpack(">6xBBQQQ", self.newsection[-32:])
        canonical = plistlib.dumps(self.new, fmt=plistlib.FMT_BINARY, sort_keys=False)
        oldtable = struct.unpack(">6xBBQQQ", canonical[-32:])[-1]
        padding = tool.SECTION_BYTES - oldtable - count * 4 - 32
        self.assertEqual(self.newsection[:oldtable], canonical[:oldtable])
        self.assertEqual(self.newsection[oldtable:table], bytes(padding))
        canonical_width = struct.unpack(">6xBBQQQ", canonical[-32:])[0]
        expected_offsets = b"".join(
            int.from_bytes(canonical[oldtable + i * canonical_width:
                                     oldtable + (i + 1) * canonical_width], "big").to_bytes(4, "big")
            for i in range(count))
        self.assertEqual(self.newsection[table:-32], expected_offsets)
        self.assertEqual(table + count * width + 32, len(self.newsection))
        self.assertEqual((width, refs, count, top), (4, 2, 1974, 0))

    def test_apple_parser_accepts_final_and_rejects_old_narrow_offset_padding(self):
        self.assertTrue(tool.verify_apple_plist(self.newsection)["accepted"])
        canonical = plistlib.dumps(self.new, fmt=plistlib.FMT_BINARY, sort_keys=False)
        width, refs, count, top, table = struct.unpack(">6xBBQQQ", canonical[-32:])
        self.assertEqual(width, 2)
        padding = tool.SECTION_BYTES - len(canonical)
        narrow = (canonical[:table] + bytes(padding) + canonical[table:-32] +
                  struct.pack(">6xBBQQQ", width, refs, count, top, table + padding))
        self.assertEqual(plistlib.loads(narrow), self.new)
        with self.assertRaisesRegex(ValueError, "Apple plist parser rejected"):
            tool.verify_apple_plist(narrow)

    def test_outside_block_unchanged_and_inverse_exact(self):
        tool.verify_outside_block(self.cache, self.result)
        restored = (self.result[:tool.SECTION_OFFSET] + self.inverse +
                    self.result[tool.SECTION_OFFSET + tool.SECTION_BYTES:])
        self.assertEqual(restored, self.cache)
        self.assertEqual(tool.sha(restored), tool.INPUT_SHA256)

    def test_wrong_full_cache_pin(self):
        bad = bytearray(self.cache)
        bad[-1] ^= 1
        with self.assertRaisesRegex(ValueError, "input full cache"):
            tool.prepare(bytes(bad), self.jobbytes)

    def test_wrong_section_bytes_rejected_by_full_input_pin(self):
        bad = bytearray(self.cache)
        bad[tool.SECTION_OFFSET + 8] ^= 1
        with self.assertRaisesRegex(ValueError, "input full cache"):
            tool.prepare(bytes(bad), self.jobbytes)

    def test_truncated_input_rejected(self):
        with self.assertRaisesRegex(ValueError, "input full cache"):
            tool.prepare(self.cache[:-1], self.jobbytes)

    def test_malformed_cache_header_rejected(self):
        with self.assertRaises(ValueError):
            tool.image_section(b"not a cache")
        bad = bytearray(self.cache)
        struct.pack_into("<I", bad, 20, 0xffffffff)
        with self.assertRaisesRegex(ValueError, "mappings"):
            tool.image_section(bad)

    def test_wrong_job_pin_and_changed_job_schema(self):
        with self.assertRaisesRegex(ValueError, "plist bytes"):
            tool.validate_job(self.jobbytes + b" ")
        bad = copy.deepcopy(tool.EXPECTED_JOB)
        bad["ProgramArguments"] = ["/bin/launchctl"]
        with self.assertRaisesRegex(ValueError, "job schema"):
            tool.add_owned_job(self.old, bad)
        bad = copy.deepcopy(tool.EXPECTED_JOB)
        bad["KeepAlive"] = 1
        with self.assertRaisesRegex(ValueError, "job schema"):
            tool.add_owned_job(self.old, bad)

    def test_duplicate_job_rejected(self):
        with self.assertRaisesRegex(ValueError, "already present"):
            tool.add_owned_job(self.new, tool.EXPECTED_JOB)

    def test_wrong_original_count_and_unexpected_owned_key(self):
        bad = copy.deepcopy(self.old)
        bad["LaunchDaemons"].pop(next(iter(bad["LaunchDaemons"])))
        with self.assertRaisesRegex(ValueError, "job count"):
            tool.add_owned_job(bad, tool.EXPECTED_JOB)
        bad["LaunchDaemons"]["/System/Library/LaunchDaemons/other.htcleo.plist"] = {}
        with self.assertRaisesRegex(ValueError, "owned key"):
            tool.add_owned_job(bad, tool.EXPECTED_JOB)

    def test_altered_original_or_new_job_detected(self):
        bad = copy.deepcopy(self.new)
        bad["LaunchDaemons"][next(iter(self.old["LaunchDaemons"]))]["Label"] = "changed"
        with self.assertRaisesRegex(ValueError, "other cache"):
            tool.verify_dictionary_delta(self.old, bad, tool.EXPECTED_JOB)
        bad = copy.deepcopy(self.new)
        bad["LaunchDaemons"][tool.JOB_KEY]["ThrottleInterval"] = 5
        with self.assertRaisesRegex(ValueError, "new job changed"):
            tool.verify_dictionary_delta(self.old, bad, tool.EXPECTED_JOB)

    def test_outside_block_change_or_length_detected(self):
        bad = bytearray(self.result)
        bad[0] ^= 1
        with self.assertRaisesRegex(ValueError, "outside"):
            tool.verify_outside_block(self.cache, bad)
        bad[0] ^= 1
        bad[-1] ^= 1
        with self.assertRaisesRegex(ValueError, "outside"):
            tool.verify_outside_block(self.cache, bad)
        with self.assertRaisesRegex(ValueError, "size"):
            tool.verify_outside_block(self.cache, self.result[:-1])

    def test_section_overflow_rejected(self):
        with self.assertRaisesRegex(ValueError, "exceeds"):
            tool.same_size_plist({"oversized": "x" * (tool.SECTION_BYTES + 1)})

    def test_manifest_exec_pages_match_actual_bytes(self):
        expected = []
        for p in range(len(self.cache) // 4096 + 1):
            start = p * 4096
            if self.cache[start:start+4096] != self.result[start:start+4096]:
                expected.append(p)
        self.assertEqual([p["page_index"] for p in self.manifest["changed_pages"]], expected)
        self.assertEqual(self.manifest["changed_executable_pages"], expected)
        self.assertTrue(all(p["executable"] for p in self.manifest["changed_pages"]))
        self.assertEqual(self.manifest["output_sha256"], tool.sha(self.result))
        self.assertEqual(struct.unpack_from("<Q", self.result, 48)[0], 0)

    def test_exclusive_output_preserves_previous_files(self):
        build = HERE / ".build"
        build.mkdir(exist_ok=True)
        folder = build / ("cache-exclusivity-" + str(os.getpid()))
        folder.mkdir(exist_ok=False)
        file = folder / "preserved"
        tool.exclusive_write(file, b"original")
        with self.assertRaises(FileExistsError):
            tool.exclusive_write(file, b"replacement")
        self.assertEqual(file.read_bytes(), b"original")
        with self.assertRaises(FileExistsError):
            tool.emit(folder, b"unused", b"unused", {})
        self.assertEqual(file.read_bytes(), b"original")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache")
    args = parser.parse_args()
    CACHE = Path(args.cache)
    unittest.main(argv=[sys.argv[0]], verbosity=2)
