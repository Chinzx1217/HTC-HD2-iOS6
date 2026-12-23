import importlib.util
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE=Path(__file__).resolve().parent
WORKTREE=HERE.parents[1]
REFERENCE=WORKTREE.parents[1]/"analysis/ios6-run20-hardware-20261014/linux-reference"
LOG=WORKTREE.parents[1]/"analysis/ios6-run38-regression-20261017T120611Z/console.txt"

def load_model():
    spec=importlib.util.spec_from_file_location("battery_model",HERE.parent/"leo-battery-study/battery_model.py")
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    return module,module.LinuxModel(REFERENCE)

class RuntimeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory(prefix="leo-battery-runtime-")
        cls.exe=Path(cls.temp.name)/"runtime"
        subprocess.run(["c++","-std=c++11","-Wall","-Wextra","-Werror","-fsanitize=address,undefined",
                        str(HERE/"harness.cpp"),"-o",str(cls.exe)],check=True,capture_output=True)
        cls.module,cls.model=load_model()
    @classmethod
    def tearDownClass(cls): cls.temp.cleanup()
    def run_commands(self,commands):
        result=subprocess.run([str(self.exe)],input="\n".join(commands)+"\n",
                              text=True,capture_output=True,check=True)
        self.assertEqual(result.stderr,"")
        return [[int(v) for v in line.split()] for line in result.stdout.splitlines()]
    def row(self,ns=1000000000,**kw):
        s=dict(ns=ns,result=0,valid=1,status=0x73,voltage_mv=3742,current_ma=-384,
               temp_adc=276,id_adc=137,acr_raw=18349,cable_known=1,cable_raw=0,identity_epoch=7)
        s.update(kw)
        return "S "+" ".join(str(v) for v in [s.pop("now",s["ns"])]+list(s.values()))
    def reset(self,pack=1,age=60000000000,gap=120000000000):
        return f"R {pack} {age} {gap}"
    def test_explicit_pack_and_initial_real_curve_anchor(self):
        unknown=self.run_commands([self.reset(0),self.row()])[0]
        self.assertEqual(unknown[:2],[0,1])
        known=self.run_commands([self.reset(),self.row()])[0]
        self.assertEqual(known[:2],[1,0])
        self.assertEqual(known[2],self.model.predict_001p(4,3742,-384,280))
        self.assertEqual(known[4],-1)
        self.assertEqual(known[10:],[0,0,1])
    def test_relative_unsigned_counter_not_absolute_counter_or_live_curve(self):
        a,b=self.run_commands([self.reset(),self.row(acr_raw=40000),
            self.row(ns=31000000000,acr_raw=39991,voltage_mv=3800,current_ma=-400)])
        self.assertTrue(a[0] and b[0])
        self.assertEqual(b[2],a[2]+int(-9*625*10000/(1580*1230)))
        self.assertLess(b[2],a[2])
    def test_plugged_is_not_charging_and_positive_current_needs_counter(self):
        outputs=self.run_commands([self.reset(),self.row(cable_raw=1),
            self.row(ns=31000000000,cable_raw=1,current_ma=-400,acr_raw=18340),
            self.row(ns=61000000000,cable_raw=1,current_ma=400,acr_raw=18340),
            self.row(ns=91000000000,cable_raw=1,current_ma=400,acr_raw=18348)])
        self.assertEqual([x[7] for x in outputs],[0,0,0,1])
        self.assertEqual(outputs[-1][6:8],[1,1])
    def test_failed_unready_and_stale_are_hidden_not_zero_measurements(self):
        for bad in [dict(result=-5),dict(valid=0),dict(status=0xff),dict(status=0x70),
                    dict(now=61000000001),dict(current_ma=3001),dict(voltage_mv=1999),
                    dict(id_adc=0),dict(id_adc=2047)]:
            with self.subTest(bad=bad):
                out=self.run_commands([self.reset(),self.row(**bad)])[0]
                self.assertEqual(out[0],0);self.assertEqual(out[2:4],[0,0])
        out=self.run_commands([self.reset(),self.row(),"V 61000000001"])[-1]
        self.assertEqual(out[:2],[0,4])
    def test_thermistor_special_branch_rejected(self):
        for adc in [0,30,55,2047,4095]:
            with self.subTest(adc=adc):
                self.assertEqual(self.run_commands([self.reset(),self.row(temp_adc=adc)])[0][:2],[0,3])
    def test_discontinuities_latch_until_explicit_reset(self):
        for bad in [dict(ns=1000000000),dict(ns=999999999),dict(ns=121000000001),
                    dict(ns=31000000000,identity_epoch=8),dict(ns=31000000000,status=0x33),
                    dict(ns=31000000000,acr_raw=19000),dict(ns=31000000000,acr_raw=1)]:
            with self.subTest(bad=bad):
                out=self.run_commands([self.reset(),self.row(),self.row(**bad),
                    self.row(ns=61000000000,acr_raw=18332),self.reset(),self.row()])
                self.assertEqual(out[1][:2],[0,5]);self.assertEqual(out[2][:2],[0,5])
                self.assertEqual(out[-1][0],1)
    def test_saturation_and_no_fake_full(self):
        for acr in [0,65535]:
            self.assertEqual(self.run_commands([self.reset(),self.row(acr_raw=acr)])[0][:2],[0,6])
        e=self.run_commands([self.reset(),self.row(voltage_mv=4200,current_ma=0)])[0]
        self.assertEqual(e[2],9900);self.assertEqual(e[11],0)
    def test_unknown_cable_and_zero_current_remain_observations(self):
        e=self.run_commands([self.reset(),self.row(cable_known=0,cable_raw=1,current_ma=0)])[0]
        self.assertEqual(e[4],0);self.assertEqual(e[6:10],[0,0,0,0])
    def test_all_supported_thermistor_bins_differential(self):
        cases=[(mv,ma,adc) for adc in self.model.temp_map[1:-1]
               for mv in [3420,3640,3674,3727,3800,3960,4135,4200]
               for ma in [-3000,-489,-99,0,400,3000]]
        got=self.run_commands([f"K {mv} {ma} {adc}" for mv,ma,adc in cases])
        for (mv,ma,adc),value in zip(cases,got):
            with self.subTest(mv=mv,ma=ma,adc=adc):
                expected=self.model.predict_001p(4,mv,ma,self.model.temperature_01c(adc))
                self.assertEqual(value,[expected])
        self.assertEqual(len(got),len(cases))
    def test_estimates_are_explicit_and_invalid_samples_clear_all_live_fields(self):
        first,failed,resumed=self.run_commands([self.reset(),self.row(),
            self.row(ns=31000000000,result=-5),
            self.row(ns=61000000000,acr_raw=18332)])
        self.assertEqual(first[10:],[0,0,1])
        self.assertEqual(failed[0],0);self.assertTrue(all(x==0 for x in failed[2:]))
        self.assertEqual(resumed[0],1)
    def test_full_uint64_gap_policy_does_not_overflow(self):
        first,last=self.run_commands([self.reset(age=18446744073709551615,gap=18446744073709551615),
            self.row(),self.row(ns=(((1<<64)+4740000-1)//4740000)*1000000+1000000000,acr_raw=18340)])
        self.assertTrue(first[0] and last[0])
    def test_generated_data_is_pinned_and_exact(self):
        subprocess.run(["python3",str(HERE/"generate_tables.py"),"--check"],check=True,capture_output=True)
    def test_new_hardware_replay_keeps_relative_discharge_honest(self):
        rows=self.module.parse_log(LOG.read_text())
        self.assertEqual(len(rows),12)
        out=self.run_commands([self.reset()]+[self.row(**dict(r,identity_epoch=7)) for r in rows])
        self.assertTrue(all(x[0] for x in out))
        self.assertTrue(all(x[4]==-1 and x[7]==0 and x[10]==0 and x[11]==0 for x in out))
        self.assertLess(out[-1][2],out[0][2])

if __name__=="__main__": unittest.main()
