import subprocess
import tempfile
import unittest
from pathlib import Path

HERE=Path(__file__).resolve().parent
FIRST=1;CABLE_KNOWN=2;CABLE_RAW=4;DIRECTION=8;VALIDITY=16;TRANSPORT=32;STATUS=64
MILESTONES=[128,256,512,1024,2048,4096];BACKWARDS=8192
VIEW_KEYS=["present","version","sequence","reasons","drops","drops_saturated",
           "ns","result","valid","status","voltage_mv","current_ma","temp_adc",
           "id_adc","acr_raw","cable_known","cable_raw"]

class CaptureTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp=tempfile.TemporaryDirectory(prefix="leo-battery-capture-")
        cls.exe=Path(cls.temp.name)/"capture"
        subprocess.run(["c++","-std=c++11","-Wall","-Wextra","-Werror","-fsanitize=address,undefined",
                        str(HERE/"capture_harness.cpp"),"-o",str(cls.exe)],check=True,capture_output=True)
    @classmethod
    def tearDownClass(cls): cls.temp.cleanup()
    def run_commands(self,commands):
        result=subprocess.run([str(self.exe)],input="\n".join(commands)+"\n",
                              text=True,capture_output=True,check=True)
        self.assertEqual(result.stderr,"")
        out=[]
        for line in result.stdout.splitlines():
            op,*values=line.split();values=list(map(int,values))
            out.append(dict(zip(VIEW_KEYS,values)) if op=="V" else (op,values[0]))
        return out
    def row(self,ns=1000000000,**kw):
        s=dict(ns=ns,result=0,valid=1,status=0x73,voltage_mv=3742,current_ma=-384,
               temp_adc=276,id_adc=137,acr_raw=18349,cable_known=1,cable_raw=0)
        s.update(kw)
        return "P "+" ".join(map(str,s.values()))
    def test_first_actual_sample_is_preserved_without_soc(self):
        outputs=self.run_commands([self.row(acr_raw=65535),"V"])
        self.assertEqual(outputs[0],("P",1))
        view=outputs[1]
        self.assertEqual([view[k] for k in ["present","version","sequence","reasons"]],[1,1,1,FIRST])
        for key,value in dict(ns=1000000000,result=0,valid=1,status=0x73,voltage_mv=3742,
            current_ma=-384,temp_adc=276,id_adc=137,acr_raw=65535,cable_known=1,cable_raw=0).items():
            self.assertEqual(view[key],value)
    def test_peek_retry_and_only_exact_sequence_can_commit(self):
        out=self.run_commands([self.row(),"V","V","A 0","A 2","V","A 1","A 1","V"])
        self.assertEqual(out[1],out[2]);self.assertEqual(out[3:5],[("A",0),("A",0)])
        self.assertEqual(out[5],out[1]);self.assertEqual(out[6:8],[("A",1),("A",0)])
        self.assertEqual(out[8]["present"],0)
    def test_unchanged_samples_and_magnitude_changes_do_not_fill_queue(self):
        out=self.run_commands([self.row()]+[self.row(ns=1000000000+i*100000000,
            current_ma=-200-i,voltage_mv=3700+i,acr_raw=18000-i,id_adc=134+i%5)
            for i in range(1,30)]+["A 1","V"])
        self.assertTrue(all(r==("P",0) for r in out[1:-2]))
        self.assertEqual(out[-1]["present"],0)
    def test_repeated_invalid_samples_do_not_fabricate_direction(self):
        out=self.run_commands([self.row(result=-5,valid=0,status=0),"A 1",
            self.row(ns=2000000000,result=-5,valid=0,status=0,current_ma=100),
            self.row(ns=3000000000,result=-5,valid=0,status=0,current_ma=-100),"V"])
        self.assertEqual(out[2:4],[("P",0),("P",0)]);self.assertEqual(out[-1]["present"],0)
    def test_unknown_cable_raw_changes_are_not_phantom_plug_events(self):
        out=self.run_commands([self.row(cable_known=0,cable_raw=123),"A 1",
            self.row(ns=2000000000,cable_known=0,cable_raw=456),
            self.row(ns=3000000000,cable_known=1,cable_raw=1),"V"])
        self.assertEqual(out[2],("P",0));self.assertEqual(out[-1]["reasons"],CABLE_KNOWN)
        self.assertEqual(out[-1]["cable_raw"],1)
    def test_known_cable_and_direction_transitions_coalesce(self):
        out=self.run_commands([self.row(),"A 1",
            self.row(ns=2000000000,cable_raw=1,current_ma=250),"V"])
        self.assertEqual(out[-1]["reasons"],CABLE_RAW|DIRECTION)
    def test_validity_transport_status_transitions_are_raw_evidence(self):
        out=self.run_commands([self.row(),"A 1",
            self.row(ns=2000000000,result=-5,valid=0,status=0,voltage_mv=0,current_ma=0,
                     temp_adc=0,id_adc=0,acr_raw=0),"V","A 2",
            self.row(ns=3000000000,result=-6,valid=0,status=255),"V"])
        self.assertEqual(out[3]["reasons"],VALIDITY|TRANSPORT|STATUS|DIRECTION)
        self.assertEqual(out[3]["result"],-5);self.assertEqual(out[-1]["reasons"],TRANSPORT|STATUS)
    def test_all_finite_milestones_use_actual_samples_once(self):
        commands=[self.row(),"A 1"]
        for index,seconds in enumerate([5,30,120,600,1200,2400],2):
            commands += [self.row(ns=1000000000+seconds*1000000000),"V",f"A {index}",
                         self.row(ns=1000000001+seconds*1000000000)]
        commands+=["V"]
        out=self.run_commands(commands)
        views=[r for r in out if isinstance(r,dict)]
        self.assertEqual([r["reasons"] for r in views[:-1]],MILESTONES)
        self.assertEqual(views[-1]["present"],0)
    def test_crossed_milestones_coalesce_without_synthetic_samples(self):
        out=self.run_commands([self.row(),"A 1",self.row(ns=2401000000000),"V"])
        self.assertEqual(out[-1]["reasons"],sum(MILESTONES))
        self.assertEqual(out[-1]["ns"],2401000000000)
    def test_total_sixteen_record_budget_is_not_reused_after_commit(self):
        commands=[]
        for i in range(1,21):
            commands += [self.row(ns=i*1000000,cable_raw=i%2),f"A {i}"]
        commands += ["V"]
        out=self.run_commands(commands)
        published=[r[1] for r in out if isinstance(r,tuple) and r[0]=="P"]
        committed=[r[1] for r in out if isinstance(r,tuple) and r[0]=="A"]
        self.assertEqual(published,[1]*16+[-1]*4)
        self.assertEqual(committed,[1]*16+[0]*4)
        self.assertEqual(out[-1]["present"],0);self.assertEqual(out[-1]["drops"],4)
    def test_full_queue_does_not_overwrite_and_exposes_drops_during_retry(self):
        commands=[self.row(ns=i*1000000,cable_raw=i%2) for i in range(1,19)]
        out=self.run_commands(commands+["V","V","A 1","V"])
        self.assertEqual(out[18],out[19]);self.assertEqual(out[18]["sequence"],1)
        self.assertEqual(out[18]["ns"],1000000);self.assertEqual(out[18]["drops"],2)
        self.assertEqual(out[-1]["sequence"],2)
    def test_drop_counter_saturates_without_wrap(self):
        commands=[self.row(ns=i*1000000,cable_raw=i%2) for i in range(1,17)]
        out=self.run_commands(commands+["D 4294967294 0",
            self.row(ns=17000000,cable_raw=1),self.row(ns=18000000,cable_raw=0),"V"])
        self.assertEqual(out[-1]["drops"],4294967295);self.assertEqual(out[-1]["drops_saturated"],1)
    def test_backwards_and_uint64_times_do_not_wrap_milestones(self):
        out=self.run_commands([self.row(ns=18446744073709551610),"A 1",
            self.row(ns=18446744073709551615),
            self.row(ns=0),"V","A 2",self.row(ns=1),"V"])
        self.assertEqual(out[2],("P",0));self.assertEqual(out[4]["reasons"],BACKWARDS)
        self.assertEqual(out[-1]["present"],0)
    def test_same_timestamp_and_same_invalid_snapshot_do_not_repeat_events(self):
        out=self.run_commands([self.row(ns=7,result=-5,valid=0,status=0),"A 1"]+
            [self.row(ns=7,result=-5,valid=0,status=0) for _ in range(20)]+["V"])
        self.assertTrue(all(r==("P",0) for r in out[2:-1]))
        self.assertEqual(out[-1]["present"],0)
    def test_zero_first_timestamp_is_valid_and_not_an_uninitialized_sentinel(self):
        out=self.run_commands([self.row(ns=0),"A 1",self.row(ns=5000000000),"V"])
        self.assertEqual(out[-1]["reasons"],MILESTONES[0])
        self.assertEqual(out[-1]["ns"],5000000000)
    def test_quiet_polls_after_budget_do_not_inflate_drop_count(self):
        commands=[self.row(ns=i*1000000,cable_raw=i%2) for i in range(1,17)]
        commands += [self.row(ns=i*1000000,cable_raw=0) for i in range(17,30)]
        out=self.run_commands(commands+["V"])
        self.assertTrue(all(r==("P",0) for r in out[16:-1]))
        self.assertEqual(out[-1]["drops"],0)
    def test_reset_starts_a_new_finite_session_explicitly(self):
        out=self.run_commands([self.row(),"A 1","R",self.row(ns=3),"V"])
        self.assertEqual(out[-1]["sequence"],1);self.assertEqual(out[-1]["reasons"],FIRST)

if __name__=="__main__":unittest.main()
