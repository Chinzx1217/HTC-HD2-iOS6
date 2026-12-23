"""Build and exercise the portable C++ core with real host hashes and sanitizers."""
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from test_provider import fixture

HERE = Path(__file__).parent
class NativeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if sys.platform != "darwin" or not shutil.which("clang++"):
            raise unittest.SkipTest("host harness needs Darwin CommonCrypto and clang++; verifier core is portable")
        cls.temp = tempfile.TemporaryDirectory(prefix="leo-photos-native-")
        cls.directory = Path(cls.temp.name)
        pins = list(json.loads((HERE/"approved-images.json").read_text()).values())
        cls.synthetic_index = len(pins)
        cls.synthetic, synthetic_pin = fixture()
        pins.append(synthetic_pin)
        cls.xml_cases = []
        for xml, error in (
            (b"<plist><dict><key>x</key><true/><key>x</key><false/></dict></plist>",17),
            (b"<plist><dict><key>platform-application</key><integer>1</integer></dict></plist>",18),
            (b"<plist><dict><key>seatbelt-profiles</key><array><true/></array></dict></plist>",18),
            (b"<plist><dict><key>com.apple.private.tcc.allow</key><string>kTCCServicePhotos</string></dict></plist>",18),
            (b"<plist><dict><key>com.apple.private.tcc.manager</key><string>true</string></dict></plist>",18),
            (b"<plist><true/></plist>",17),
            (b"<plist><dict><key>x</key><string>&amp;</string></dict></plist>",17),
            (b"<plist><dict><key>x</key>"+b"<array>"*20+b"<true/>"+b"</array>"*20+b"</dict></plist>",17)):
            image, pin = fixture(xml)
            cls.xml_cases.append((image,len(pins),error))
            pins.append(pin)
        cls.synthetic_file = cls.directory/"synthetic"
        cls.synthetic_file.write_bytes(cls.synthetic)
        def array(digest, length):
            return "{" + ",".join("0x"+digest[i:i+2] for i in range(0,length*2,2)) + "}"
        entries = []
        for pin in pins:
            identifier = pin["identifier"]
            entries.append("{"+",".join((array(pin["image_sha256"],32),array(pin["cdhash"],20),
                array(pin["entitlements_sha1"] or "00"*20,20),
                "{reinterpret_cast<const uint8_t *>("+json.dumps(identifier)+"),"+str(len(identifier))+"}",
                "501",str(pin["entitlements_length"] or 0),"true" if pin["entitlements_sha1"] else "false"))+"}")
        (cls.directory/"native_pins.inc").write_text("static const Manifest pins[] = {"+",".join(entries)+"};\n")
        cls.executable = cls.directory/"native-tests"
        completed = subprocess.run(["clang++","-std=c++11","-Wall","-Wextra","-Werror",
            "-Wno-deprecated-declarations","-fsanitize=address,undefined","-fno-omit-frame-pointer",
            "-I"+str(HERE),"-I"+str(cls.directory),str(HERE/"native_verifier.cpp"),
            str(HERE/"native_harness.cpp"),"-o",str(cls.executable)],capture_output=True,text=True)
        if completed.returncode:
            raise AssertionError(completed.stdout+completed.stderr)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def run_image(self, data, expected=0, index=None, mode=0):
        if index is None: index = self.synthetic_index
        path = self.directory/"case-image"
        path.write_bytes(data)
        completed = subprocess.run([str(self.executable),str(path),str(index),str(expected),str(mode)],
                                   capture_output=True,text=True)
        self.assertEqual(completed.returncode,0,completed.stdout+completed.stderr)
        return completed.stdout.strip()

    def change(self, offset, fmt, value):
        data = bytearray(self.synthetic)
        struct.pack_into(fmt,data,offset,value)
        return bytes(data)

    def test_native_exact_image_and_typed_blob(self):
        self.assertEqual(self.run_image(self.synthetic),"2 1 1 159")

    def test_native_hash_failure_uid_pins_and_no_stale_output(self):
        for mode, error in ((1,2),(2,21),(3,21),(4,14),(5,20),(6,16),(7,12)):
            with self.subTest(mode=mode):
                self.run_image(self.synthetic,error,mode=mode)

    def test_native_rejects_changed_code_with_original_signature(self):
        for offset in (100,4096,4999):
            data=bytearray(self.synthetic); data[offset]^=1
            self.run_image(bytes(data),19)

    def test_native_wrong_types_duplicate_keys_and_unsupported_xml_reject(self):
        for data,index,error in self.xml_cases:
            with self.subTest(index=index):
                self.run_image(data,error,index=index)

    def test_native_changed_entitlement_with_original_cd_rejects(self):
        data=bytearray(self.synthetic);data[-10]^=1
        self.run_image(bytes(data),15)

    def test_native_deterministic_mutations_reject_under_sanitizers(self):
        self.assertEqual(self.run_image(self.synthetic,mode=8),"2 1 1 159")

    def test_native_arm_freestanding_core_compiles_without_runtime_dependencies(self):
        completed=subprocess.run(["clang++","-target","armv7-none-eabi","-ffreestanding",
            "-fno-exceptions","-fno-rtti","-std=c++11","-O2","-Wall","-Wextra","-Werror",
            "-c",str(HERE/"native_verifier.cpp"),"-o",str(self.directory/"native-arm.o")],
            capture_output=True,text=True)
        self.assertEqual(completed.returncode,0,completed.stdout+completed.stderr)
        data=(self.directory/"native-arm.o").read_bytes()
        shoff=struct.unpack_from("<I",data,32)[0]
        entry_size,count=struct.unpack_from("<HH",data,46)
        sections=[struct.unpack_from("<10I",data,shoff+i*entry_size) for i in range(count)]
        undefined=[]
        for section in sections:
            if section[1]!=2: continue
            strings=sections[section[6]]
            table=data[strings[4]:strings[4]+strings[5]]
            for offset in range(section[4],section[4]+section[5],section[9]):
                name,value,size,info,other,index=struct.unpack_from("<IIIBBH",data,offset)
                if name and index==0:
                    undefined.append(table[name:table.index(0,name)].decode())
        self.assertEqual(undefined,[], "freestanding core acquired runtime/link dependencies")

    def test_native_structural_bounds_reject(self):
        for offset,fmt,value,error in ((32,"<I",0,4),(36,"<I",0xfffffffc,5),
                (5004,">I",0xffffffff,6),(5008,">I",0xffffffff,6),
                (5016,">I",0,7),(5020,">I",0,8),(5024,">I",36,9),
                (5052,">I",1,10),(5056,">I",0xffffffff,12),(5072,"B",32,11),
                (5073,"B",2,11),(5075,"B",0,11),(5080,">I",1,11),
                (5068,">I",4999,13)):
            with self.subTest(offset=offset,value=value):
                self.run_image(self.change(offset,fmt,value),error)

    def test_native_truncated_inputs_reject(self):
        for length in (0,4,27,28,43,5000,len(self.synthetic)-1):
            # Truncation must reject, exact failure class depends on earliest bound.
            data=self.synthetic[:length]
            self.run_image(data,3 if length<28 else 4 if length<44 else 5)

    @unittest.skipUnless(os.environ.get("LEO_PHOTOS_FIXTURES"), "set original extracts")
    def test_native_original_images_and_every_code_page_mutation(self):
        base=Path(os.environ["LEO_PHOTOS_FIXTURES"])
        for index,(name,pages,limit,expected) in enumerate((
                ("MobileSlideShow",99,0x62450,"99 1 1 1230"),
                ("assetsd",28,0x1b430,"28 0 0 619"),
                ("tccd",10,0x90e0,"10 0 0 0"),
                ("assistivetouchd",55,223744,"55 0 0 474"),
                ("SpringBoard",671,2746640,"671 0 0 3908"))):
            original=(base/name).read_bytes()
            self.assertEqual(self.run_image(original,index=index),expected)
            for page in range(pages):
                data=bytearray(original);data[min((page+1)*4096,limit)-1]^=1
                with self.subTest(image=name,page=page):
                    self.run_image(bytes(data),19,index=index)
