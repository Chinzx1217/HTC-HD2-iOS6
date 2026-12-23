"""Run actual ARM partial-page copy and its VM adapter against byte sentinels.

The host shim replaces physical-address translation only; it does not model
caches, page tables, native timing, or establish any phone-crash causality.
"""
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def function(source, name):
    match = re.search(r"\bvoid\s+" + name + r"\s*\(", source)
    if match is None:
        raise AssertionError("missing production function: " + name)
    start = match.start()
    brace = source.index("{", match.end())
    depth = 1
    end = brace + 1
    while depth:
        if source[end] == "{":
            depth += 1
        elif source[end] == "}":
            depth -= 1
        end += 1
    return source[start:end]


class ActualPartialPageCopyTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        pmap = (ROOT / "xnu/osfmk/arm/pmap.c").read_text()
        resident = (ROOT / "xnu/osfmk/vm/vm_resident.c").read_text()
        header = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned ppnum_t;
typedef uintptr_t vm_offset_t;
typedef size_t vm_size_t;
#define PAGE_SHIFT 12
#define PAGE_SIZE 4096
#define PAGE_MASK 4095
static unsigned char physical[4][PAGE_SIZE];
static unsigned char expected[4][PAGE_SIZE];
static uintptr_t phys_to_virt(uintptr_t pa) {
    assert(pa < sizeof physical);
    return (uintptr_t)&physical[0][0] + pa;
}
static void ovbcopy(void *from, void *to, vm_size_t len) {
    memmove(to, from, len);
}
struct vm_page { ppnum_t phys_page; };
typedef struct vm_page *vm_page_t;
"""
        tail = r"""
int main(int argc, char **argv) {
    unsigned src, dst, so, dso, len, via_vm, p, i;
    struct vm_page source, destination;
    if (argc != 7) return 2;
    src = (unsigned)strtoul(argv[1], 0, 0);
    dst = (unsigned)strtoul(argv[2], 0, 0);
    so = (unsigned)strtoul(argv[3], 0, 0);
    dso = (unsigned)strtoul(argv[4], 0, 0);
    len = (unsigned)strtoul(argv[5], 0, 0);
    via_vm = (unsigned)strtoul(argv[6], 0, 0);
    assert(src < 4 && dst < 4 && so + len <= PAGE_SIZE && dso + len <= PAGE_SIZE);
    for (p = 0; p < 4; ++p)
        for (i = 0; i < PAGE_SIZE; ++i)
            physical[p][i] = (unsigned char)(p * 59 + i * 37 + (i >> 8));
    memcpy(expected, physical, sizeof physical);
    /* Independent byte-copy oracle; inspect every byte including untouched
       source, destination prefix/suffix, and neighboring physical pages. */
    memmove(&expected[dst][dso], &expected[src][so], len);
    if (via_vm) {
        source.phys_page = src;
        destination.phys_page = dst;
        vm_page_part_copy(&source, so, &destination, dso, len);
    } else {
        pmap_copy_part_page(src, so, dst, dso, len);
    }
    for (p = 0; p < 4; ++p) {
        for (i = 0; i < PAGE_SIZE; ++i) {
            if (physical[p][i] != expected[p][i]) {
                fprintf(stderr, "partial-copy mismatch page=%u offset=%u got=%02x expected=%02x src_offset=%u dst_offset=%u len=%u via_vm=%u\n",
                        p, i, physical[p][i], expected[p][i], so, dso, len, via_vm);
                return 1;
            }
        }
    }
    return 0;
}
"""
        cls.temporary = tempfile.TemporaryDirectory(prefix="leo-partial-copy-")
        path = Path(cls.temporary.name)
        cls.binary = path / "test"
        source = header + function(pmap, "pmap_copy_part_page") + "\n" + function(resident, "vm_page_part_copy") + tail
        (path / "test.c").write_text(source)
        subprocess.run(["clang", "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-fsanitize=address,undefined", str(path / "test.c"),
                        "-o", str(cls.binary)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    def copy_case(self, src, dst, src_offset, dst_offset, length, via_vm=0):
        result = subprocess.run([str(self.binary), *map(str, (src, dst, src_offset,
                                     dst_offset, length, via_vm))],
                                capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_distinct_destination_offset_keeps_neighbor_bytes(self):
        self.copy_case(1, 2, 37, 173, 29)

    def test_source_offset_above_destination_offset(self):
        self.copy_case(1, 2, 173, 37, 29)

    def test_vm_adapter_preserves_distinct_offsets_at_page_end(self):
        self.copy_case(1, 2, 37, 4096 - 29, 29, via_vm=1)

    def test_same_page_overlapping_copy_matches_memmove(self):
        self.copy_case(1, 1, 37, 43, 29)

    def test_equal_offsets_keep_existing_behavior(self):
        self.copy_case(1, 2, 37, 37, 29, via_vm=1)

    def test_full_page_copy_keeps_neighbors(self):
        self.copy_case(1, 2, 0, 0, 4096)

    def test_zero_length_changes_no_bytes(self):
        self.copy_case(1, 2, 37, 173, 0)


if __name__ == "__main__":
    unittest.main()
