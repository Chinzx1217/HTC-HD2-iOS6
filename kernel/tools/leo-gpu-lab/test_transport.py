"""Acceptance contract for a deliberately restricted, host-only PM4 lab."""
import struct
import unittest

try:
    from transport import build_probe, initial_pages, verify_pages
except ImportError:
    build_probe = initial_pages = verify_pages = None

PAGES = (0x18000000, 0x18001000, 0x18002000, 0x18003000)
SENTINEL, FENCE = 0x4c454f31, 0x10203040

class TransportTests(unittest.TestCase):
    def setUp(self):
        self.assertIsNotNone(build_probe, 'PM4 laboratory not implemented')

    def fixture(self):
        before = initial_pages(build_probe(PAGES, SENTINEL, FENCE))
        after = [bytearray(p) for p in before]
        for page, value in ((1, SENTINEL), (2, FENCE), (3, 7)):
            struct.pack_into('<I', after[page], 32, value)
        return before, tuple(bytes(p) for p in after)

    def test_documented_memory_write_then_end_pipeline_event(self):
        # Literal headers from the Linux PM4 encoding, not builder helpers.
        self.assertEqual(build_probe(PAGES, SENTINEL, FENCE), struct.pack(
            '<7I', 0xc0013d00, 0x18001020, 0x4c454f31,
            0xc0024600, 4, 0x18002020, 0x10203040))

    def test_complete_result_with_all_guards_unchanged(self):
        before, after = self.fixture()
        verify_pages(before, after, SENTINEL, FENCE, 7)

    def test_halted_processor_is_not_success(self):
        before, _ = self.fixture()
        with self.assertRaises(ValueError):
            verify_pages(before, before, SENTINEL, FENCE, 7)

    def test_sentinel_and_rptr_without_fence_are_not_success(self):
        before, valid = self.fixture()
        after = list(valid); after[2] = before[2]
        with self.assertRaises(ValueError):
            verify_pages(before, tuple(after), SENTINEL, FENCE, 7)

    def test_stale_fence_is_not_success(self):
        before, valid = self.fixture()
        after = [bytearray(p) for p in valid]
        struct.pack_into('<I', after[2], 32, FENCE - 1)
        with self.assertRaises(ValueError):
            verify_pages(before, tuple(bytes(p) for p in after), SENTINEL, FENCE, 7)

    def test_wrong_rptr_is_not_success(self):
        before, valid = self.fixture()
        after = [bytearray(p) for p in valid]
        struct.pack_into('<I', after[3], 32, 6)
        with self.assertRaises(ValueError):
            verify_pages(before, tuple(bytes(p) for p in after), SENTINEL, FENCE, 7)

    def test_guard_corruption_in_each_result_page_is_rejected(self):
        before, valid = self.fixture()
        for index in (1, 2, 3):
            for offset in (0, 31, 36, 4095):
                with self.subTest(page=index, offset=offset):
                    after = [bytearray(p) for p in valid]
                    after[index][offset] ^= 1
                    with self.assertRaises(ValueError):
                        verify_pages(before, tuple(bytes(p) for p in after), SENTINEL, FENCE, 7)

    def test_ring_mutation_is_rejected(self):
        before, valid = self.fixture()
        after = [bytearray(p) for p in valid]; after[0][0] ^= 1
        with self.assertRaises(ValueError):
            verify_pages(before, tuple(bytes(p) for p in after), SENTINEL, FENCE, 7)

    def test_truncated_readback_is_rejected(self):
        before, valid = self.fixture()
        for after in (valid[:3], (valid[0], valid[1][:-1], valid[2], valid[3])):
            with self.assertRaises(ValueError):
                verify_pages(before, after, SENTINEL, FENCE, 7)

    def test_overlapping_or_unaligned_pages_are_rejected(self):
        for pages in ((PAGES[0], PAGES[0], *PAGES[2:]),
                      (PAGES[0] + 4, *PAGES[1:]), PAGES[:3]):
            with self.subTest(pages=pages), self.assertRaises(ValueError):
                build_probe(pages, SENTINEL, FENCE)

    def test_non_ram_wrapped_and_non_integer_addresses_are_rejected(self):
        for address in (-4096, 0, 0xa0000000, 0xfffff000, 0x118000000, True, 'RAM'):
            with self.subTest(address=address), self.assertRaises(ValueError):
                build_probe((address, *PAGES[1:]), SENTINEL, FENCE)

    def test_sequences_cannot_equal_initial_poison_or_zero(self):
        for value in (0, 0xa5a5a5a5, -1, 0x100000000, True):
            for values in ((value, FENCE), (SENTINEL, value)):
                with self.subTest(values=values), self.assertRaises(ValueError):
                    build_probe(PAGES, *values)

    def test_invalid_stream_sizes_are_rejected(self):
        for stream in (b'', b'x', b'x' * 4100):
            with self.assertRaises(ValueError):
                initial_pages(stream)

    def test_uploaded_ring_is_padded_and_other_pages_are_poison(self):
        stream = build_probe(PAGES, SENTINEL, FENCE)
        before = initial_pages(stream)
        self.assertEqual(before[0][:28], stream)
        self.assertEqual(before[0][28:], bytes([0xa5]) * 4068)
        self.assertEqual(before[1:], (bytes([0xa5]) * 4096,) * 3)

if __name__ == '__main__':
    unittest.main()
