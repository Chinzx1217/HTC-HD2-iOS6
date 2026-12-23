"""Offline behavior and differential tests; no device or kernel mutation."""
import importlib.util
import json
import subprocess
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REFERENCE = HERE.parents[3] / "analysis/ios6-run20-hardware-20261014/linux-reference"

class BatteryModelTests(unittest.TestCase):
    def model(self):
        path = HERE / "battery_model.py"
        self.assertTrue(path.is_file(), "missing source-derived read-only battery model")
        spec = importlib.util.spec_from_file_location("battery_model", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module, module.LinuxModel(REFERENCE)

    def test_board_temperature_boundaries_and_invalid_samples(self):
        _, model = self.model()
        self.assertEqual(model.temperature_01c(56), 690)
        self.assertEqual(model.temperature_01c(250), 300)
        self.assertEqual(model.temperature_01c(272), 280)
        self.assertEqual(model.temperature_01c(244), 310)
        self.assertEqual(model.temperature_01c(1050), -100)
        for value in (-1, 0, 2047, 4095, 30):
            with self.subTest(adc=value):
                self.assertIsNone(model.temperature_01c(value))

    def test_unknown_pack_and_porf_are_not_calibrated_percentages(self):
        _, model = self.model()
        result = model.analyze_sample(dict(valid=1, status=0x73, voltage_mv=3952,
            current_ma=-369, temp_adc=272, id_adc=149, acr_raw=19090,
            cable_known=1, cable_raw=0))
        self.assertIsNone(result["calibrated_percent"])
        self.assertTrue(result["power_on_reset"])
        self.assertIsNone(result["acr_percent"])
        self.assertEqual(result["temperature_model_01c"], 280)
        self.assertEqual(len(result["stock_profile_hypotheses"]), 4)
        self.assertEqual(result["cable_state"], "absent_reported_by_smem")
        self.assertFalse(result["charging_proven"])
        bad = model.analyze_sample(dict(valid=0, status=0xff, voltage_mv=0,
            current_ma=0, temp_adc=4095, id_adc=4095, acr_raw=-1,
            cable_known=0, cable_raw=0))
        self.assertEqual(bad["stock_profile_hypotheses"], {})
        self.assertIsNone(bad["temperature_model_01c"])

    def test_transport_failure_cannot_reuse_good_sample(self):
        _, model = self.model()
        result = model.analyze_sample(dict(result=-5, valid=1, status=0x73,
            voltage_mv=3952, current_ma=-369, temp_adc=272, id_adc=149,
            acr_raw=19090, cable_known=1, cable_raw=1))
        self.assertIsNone(result["temperature_model_01c"])
        self.assertEqual(result["stock_profile_hypotheses"], {})
        self.assertEqual(result["net_current_direction"], "unknown")

    def test_log_wraps_and_incomplete_records_are_not_fabricated(self):
        module, _ = self.model()
        row = ("IOS6LEO BATTERY readonly ns=131173462677001 result=0 valid=1 "
               "status=73 voltage-mV=3923 current-mA=-\n389 temp-adc=259 id-adc=147 "
               "acr-raw=19065 cable-known=1 cable-raw=0 SOC=unknown "
               "temperature-C=unknown charger-outputs-unchanged")
        rows = module.parse_log(row + "\n" + row[:80])
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["current_ma"], -389)
        self.assertEqual(rows[0]["voltage_mv"],3923)
        damaged = row.replace("voltage-mV=3923", "voltage-mV=39OTHERLOG23")
        self.assertEqual(module.parse_log(damaged), [])

    def test_user_identified_stock_pack_selects_estimate_not_raw_acr(self):
        _, model = self.model()
        row=dict(result=0,valid=1,status=0x73,voltage_mv=3952,current_ma=-234,
            temp_adc=244,id_adc=149,acr_raw=19008,cable_known=1,cable_raw=0)
        result=model.analyze_sample(row, pack="BB81100-1230")
        self.assertEqual(result["selected_prediction_percent"],84)
        self.assertEqual(result["pack_capacity_from_user_mah"],1230)
        self.assertIsNone(result["calibrated_percent"])
        self.assertIsNone(result["acr_percent"])
        with self.assertRaises(ValueError): model.analyze_sample(row,pack="unknown-2300")

    def test_differential_against_original_linux_prediction(self):
        _, model = self.model()
        source = (REFERENCE / "drivers/power/ds2746_param.c").read_text()
        start = source.index("#define NUM_SAMPLED_POINTS_MAX")
        end = source.index("/*========================================================================================", source.index("return (capacity_predict_001p", start))
        body = source[start:end]
        # Original C model and exact original data; only Linux environment is shimmed.
        wrapper = r"""
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef int32_t INT32; typedef uint32_t UINT32; typedef uint32_t DWORD;
typedef int BOOL;
#define TRUE 1
#define FALSE 0
#define HTC_ENABLE_POWER_DEBUG 0
#define printk(...) ((void)0)
#include "ds2746_param_config.h"
struct battery_type { int temp_01c,current_mA,temp_index,id_index,is_power_on_reset,pd_m,voltage_mV; };
"""
        tail = r"""
int main(void) {
 int id,adc,mv,ma;
 while(scanf("%d %d %d %d",&id,&adc,&mv,&ma)==4){
  int index=0; while(index<82 && !(TEMP_MAP_600K[index]<=adc && adc<TEMP_MAP_600K[index+1])) index++;
  int temp=(70-index)*10, ti=0; while(ti<7 && temp<TEMP_RANGE[ti]) ti++;
  struct battery_type b={temp,ma,ti,id,1,0,mv};
  printf("%d\n",get_kadc_001p(&b));
 }
 return 0;
}
"""
        cases = [(profile, adc, mv, ma) for profile in (1,2,3,4)
                 for adc in (175,244,272,450,772,1020)
                 for mv in (3500,3674,3800,3952,4100,4200)
                 for ma in (-470,-99,0,400)]
        with tempfile.TemporaryDirectory() as td:
            tmp = Path(td); (tmp / "oracle.c").write_text(wrapper + body + tail)
            subprocess.run(["cc", "-std=c99", "-fsanitize=address,undefined", "-I",
                str(REFERENCE / "include/linux"), str(tmp / "oracle.c"), "-o", str(tmp / "oracle")], check=True, capture_output=True)
            output = subprocess.run([str(tmp / "oracle")], input="".join("%d %d %d %d\n" % c for c in cases),
                text=True, capture_output=True, check=True)
        expected = [int(line) for line in output.stdout.splitlines()]
        self.assertEqual(len(expected),len(cases))
        for case, oracle in zip(cases,expected):
            profile,adc,mv,ma = case
            with self.subTest(case=case):
                self.assertEqual(model.predict_001p(profile,mv,ma,model.temperature_01c(adc)),oracle)

    def test_source_changes_and_unsupported_profiles_reject(self):
        module, model = self.model()
        with self.assertRaises(ValueError):
            model.predict_001p(0,3952,-369,280)
        with self.assertRaises(ValueError):
            model.predict_001p(5,3952,-369,280)
        with self.assertRaises(ValueError):
            model.predict_001p(4,3952,4000,280)
        with tempfile.TemporaryDirectory() as td:
            tmp=Path(td)
            for rel in module.PINNED_SHA256:
                dst=tmp/rel; dst.parent.mkdir(parents=True,exist_ok=True)
                dst.write_bytes((REFERENCE/rel).read_bytes())
            (tmp/"include/linux/ds2746_param_config.h").write_text("modified")
            with self.assertRaises(ValueError): module.LinuxModel(tmp)

if __name__ == "__main__": unittest.main()
