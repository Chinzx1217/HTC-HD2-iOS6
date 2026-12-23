"""Exercise the real serializer against the stock iOS 6 CFData reader layout.

Evidence: IOKit CreateWithData 0x31d2329c reads QII at offsets 0/8/12,
then digitizer size/type/depth at body offsets 0/4/20. Digitizer constructor
0x31d21a78 allocates 104 bytes; finger constructor 0x31d21ce8 uses type 0x22.
These parser offsets are explicit and independent of C structure definitions.
"""
import ctypes
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest


HEADER = (Path(__file__).resolve().parents[3] / "xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS7LeoTouchWire.h")


def parse_native(data):
    if len(data) != 224:
        raise ValueError(f"iOS 6 two-digitizer packet requires 224 bytes, got {len(data)}")
    timestamp, options, count = struct.unpack_from("<QII", data)
    if count != 2:
        raise ValueError(f"expected two events, got {count}")
    events, cursor = [], 16
    for depth in (0, 1):
        size, kind = struct.unpack_from("<II", data, cursor)
        if size != 104 or kind != 11 or data[cursor + 20] != depth:
            raise ValueError("invalid native digitizer size/type/depth")
        if any(data[cursor + 8:cursor + 16] + data[cursor + 21:cursor + 32]):
            raise ValueError("reserved native fields must remain zero")
        events.append({
            "options": struct.unpack_from("<I", data, cursor + 16)[0],
            "x": struct.unpack_from("<i", data, cursor + 32)[0],
            "y": struct.unpack_from("<i", data, cursor + 36)[0],
            "z": struct.unpack_from("<i", data, cursor + 40)[0],
            "index": struct.unpack_from("<I", data, cursor + 44)[0],
            "transducer": struct.unpack_from("<I", data, cursor + 48)[0],
            "identity": struct.unpack_from("<I", data, cursor + 52)[0],
            "mask": struct.unpack_from("<I", data, cursor + 56)[0],
            "child_mask": struct.unpack_from("<I", data, cursor + 60)[0],
            "buttons": struct.unpack_from("<I", data, cursor + 64)[0],
            "pressure": struct.unpack_from("<i", data, cursor + 68)[0],
            "aux_pressure": struct.unpack_from("<i", data, cursor + 72)[0],
            "twist": struct.unpack_from("<i", data, cursor + 76)[0],
            "orientation": struct.unpack_from("<I", data, cursor + 80)[0],
            "quality": struct.unpack_from("<5i", data, cursor + 84),
        })
        cursor += size
    if cursor != len(data):
        raise ValueError("unconsumed native bytes")
    return timestamp, options, events


class TouchWireTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix="hd2-touch-wire-")
        root = Path(cls.tmp.name)
        source = root / "serializer.cpp"
        source.write_text(f'''#include "{HEADER}"
extern "C" unsigned serialize(unsigned x,unsigned y,unsigned down,unsigned prev,
    unsigned long long timestamp,unsigned long long sender,unsigned char *out,unsigned cap) {{
    LeoHIDPacket packet;
    if (!leo_touch_make_hid_packet(x,y,down,prev!=0,timestamp,sender,&packet)) return 0;
    if (cap < sizeof(packet)) return 0;
    const unsigned char *bytes=(const unsigned char *)&packet;
    for(unsigned i=0;i<sizeof(packet);++i) out[i]=bytes[i];
    return sizeof(packet);
}}
extern "C" unsigned null_packet() {{
    return leo_touch_make_hid_packet(0,0,1,false,1,1,0);
}}
''')
        library = root / "serializer.dylib"
        subprocess.run(["xcrun", "clang++", "-std=c++11", "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror", str(source), "-o", str(library)], check=True)
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.serialize.argtypes = [ctypes.c_uint32] * 4 + [ctypes.c_uint64] * 2 + [ctypes.POINTER(ctypes.c_ubyte), ctypes.c_uint32]
        cls.lib.serialize.restype = ctypes.c_uint32

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def serialize(self, x=240, y=400, down=1, prev=0, timestamp=0x1122334455667788, sender=0x99887766):
        output = (ctypes.c_ubyte * 256)()
        size = self.lib.serialize(x, y, down, prev, timestamp, sender, output, len(output))
        return bytes(output[:size])

    def native(self, data):
        self.assertEqual(len(data), 224, "stock iOS 6 requires a 16-byte header and two 104-byte events")
        return parse_native(data)

    def test_native_header_offsets_and_sender_not_serialized(self):
        a = self.serialize(sender=1)
        b = self.serialize(sender=0xabcdef0123456789)
        self.assertEqual(a, b)
        timestamp, options, events = self.native(a)
        self.assertEqual(timestamp, 0x1122334455667788)
        self.assertEqual(options, 1 | 16 | 0x80000 | 0x30000)
        self.assertEqual(events[0]["options"], options | 2)
        self.assertEqual(events[1]["options"], options)

    def test_native_finger_orientation_and_geometry(self):
        _, _, (hand, finger) = self.native(self.serialize())
        self.assertEqual((hand["transducer"], hand["index"], hand["identity"]), (3, 0, 0))
        self.assertEqual((finger["transducer"], finger["index"], finger["identity"]), (0x22, 1, 1))
        self.assertEqual(finger["orientation"], 2)
        self.assertEqual(finger["quality"], (65536, 65536, 65536, 327680, 327680))
        for event in (hand, finger):
            self.assertEqual((event["z"], event["buttons"], event["aux_pressure"], event["twist"]), (0, 0, 0, 0))
        self.assertEqual(hand["quality"], (0, 0, 0, 0, 0))

    def test_down_move_up_and_child_masks(self):
        for down, previous, mask in ((1, 0, 39), (1, 1, 4), (0, 1, 7)):
            with self.subTest(down=down, previous=previous):
                _, options, (hand, finger) = self.native(self.serialize(down=down, prev=previous))
                self.assertEqual((hand["mask"], hand["child_mask"], finger["mask"], finger["child_mask"]), (mask, mask, mask, 0))
                self.assertEqual(finger["pressure"], 65536 if down else 0)
                self.assertEqual(options & 0x30000, 0x30000 if down else 0)

    def test_normalized_edges_and_interior(self):
        for x, y in ((0, 0), (479, 799), (240, 400)):
            _, _, events = self.native(self.serialize(x=x, y=y))
            for event in events:
                self.assertEqual((event["x"], event["y"]), (x * 65536 // 479, y * 65536 // 799))

    def test_invalid_reports_and_idle_up_are_suppressed(self):
        for args in ({"x": 480}, {"y": 800}, {"down": 2}, {"timestamp": 0}, {"sender": 0}, {"down": 0, "prev": 0}):
            with self.subTest(args=args):
                self.assertEqual(self.serialize(**args), b"")
        self.assertEqual(self.lib.null_packet(), 0)

    def test_parser_rejects_wrong_sizes_depth_and_reserved_fields(self):
        data = self.serialize()
        self.native(data)
        for offset, value in ((16, 88), (20, 10), (36, 2), (24, 1), (40, 1)):
            corrupt = bytearray(data)
            struct.pack_into("<I", corrupt, offset, value)
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                parse_native(corrupt)


if __name__ == "__main__":
    unittest.main(verbosity=2)
