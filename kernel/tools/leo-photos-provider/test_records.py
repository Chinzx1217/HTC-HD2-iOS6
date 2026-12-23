"""Native ownership tests; credential sharing models actual XNU source semantics."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from test_provider import fixture
HERE=Path(__file__).parent
class NativeRecordTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if sys.platform!="darwin" or not shutil.which("clang++"):
            raise unittest.SkipTest("host harness uses Darwin CommonCrypto and clang++")
        cls.temp=tempfile.TemporaryDirectory(prefix="leo-photo-records-")
        cls.directory=Path(cls.temp.name)
        image,pin=fixture();cls.input=cls.directory/"image";cls.input.write_bytes(image)
        def array(digest):
            return "{"+",".join("0x"+digest[i:i+2] for i in range(0,len(digest),2))+"}"
        entry="{"+",".join((array(pin["image_sha256"]),array(pin["cdhash"]),array(pin["entitlements_sha1"]),
            "{reinterpret_cast<const uint8_t *>(\"test.identity\"),13}","501","159","true"))+"}"
        (cls.directory/"record_pins.inc").write_text("static const leo_photos::Manifest pins[]={"+entry+"};")
        cls.executable=cls.directory/"records"
        r=subprocess.run(["clang++","-std=c++11","-Wall","-Wextra","-Werror","-Wno-deprecated-declarations",
            "-fsanitize=address,undefined","-fno-omit-frame-pointer","-pthread","-I"+str(HERE),"-I"+str(cls.directory),
            str(HERE/"native_verifier.cpp"),str(HERE/"native_records.cpp"),str(HERE/"records_harness.cpp"),
            "-o",str(cls.executable)],capture_output=True,text=True)
        if r.returncode: raise AssertionError(r.stdout+r.stderr)
    @classmethod
    def tearDownClass(cls): cls.temp.cleanup()
    def run_case(self,scenario):
        r=subprocess.run([str(self.executable),str(self.input),scenario],capture_output=True,text=True)
        self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertEqual(r.stdout.strip(),"ok "+scenario)
    def test_temporary_exec_label_destroy_does_not_free_interned_record(self): self.run_case("temporary-exec")
    def test_fork_shares_credential_until_last_credential_reference(self): self.run_case("shared-fork")
    def test_failed_allocation_clears_temporary_exec_without_altering_parent(self): self.run_case("allocation-failure")
    def test_failed_binding_retention_releases_allocation_exactly_once(self): self.run_case("binding-failure")
    def test_changed_code_exec_does_not_carry_parent_metadata_forward(self): self.run_case("bad-exec")
    def test_integrity_loss_rejects_metadata_preserves_interning_identity_and_deny_rule(self): self.run_case("integrity-loss")
    def test_owned_metadata_survives_input_snapshot_destruction(self): self.run_case("owned-metadata")
    def test_self_association_and_repeated_destroy_release_exactly_once(self): self.run_case("association-replacement")
    def test_concurrent_retains_release_once_after_invalidation(self): self.run_case("concurrent-retains")
