import importlib.util
import pathlib
import tempfile
import unittest
import subprocess

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[3]

class PatchTests(unittest.TestCase):
    def test_signature_and_patch_scope(self):
        self.assertTrue((HERE/'patch.py').exists(), 'version-bound patcher missing')
        spec=importlib.util.spec_from_file_location('patcher', HERE/'patch.py')
        mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
        original=(ROOT/'private-reference/ios6-work/run15-originals/backboardd').read_bytes()
        payload=(ROOT/'private-reference/analysis/boot-20261013-run14-audit/gate-final.bin').read_bytes()
        changed=mod.patch(original,payload)
        self.assertEqual(len(original),len(changed))
        allowed=set(range(0x115c,0x115c+len(payload)))|set(range(0x2608c,0x26090))
        allowed|=set(range(0x50a40+0x2c+169+20,0x50a40+0x2c+169+40))
        allowed|=set(range(0x50a40+0x2c+169+38*20,0x50a40+0x2c+169+39*20))
        self.assertTrue(all(i in allowed for i,(a,b) in enumerate(zip(original,changed)) if a!=b))
        mod.verify_signature(changed)
        with tempfile.TemporaryDirectory() as tmp:
            p=pathlib.Path(tmp)/'backboardd';p.write_bytes(changed)
            result=subprocess.run(['codesign','--verify','--verbose=4',str(p)],capture_output=True,text=True)
            self.assertEqual(result.returncode,0,result.stderr)
        bad=bytearray(original);bad[0x2328]^=1
        with self.assertRaises(ValueError):mod.patch(bytes(bad),payload)
        bad=bytearray(changed);bad[0x2608c]^=1
        with self.assertRaises(ValueError):mod.verify_signature(bytes(bad))

if __name__=='__main__':unittest.main()
