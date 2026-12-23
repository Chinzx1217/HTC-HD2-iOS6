"""Offline HD2 battery hypotheses, never a hardware charger or calibrated gauge.

Read-only analysis of the pinned HTC Linux tables/formula and existing logs.
No subprocesses, device paths, runtime service publication, configuration writes,
or automatic profile selection. Unknown/extended packs stay unresolved.
"""
import argparse
import hashlib
import json
import re
from pathlib import Path

COMMIT = "52a4109e13f877d4bf97cbf03d3b640fa9cd98ce"
PINNED_SHA256 = {
    "include/linux/ds2746_param_config.h": "333aa5f72aded7e3a091bb1ac3a6e08b281577b5426a5b40414125fe8baac5a3",
    "include/linux/ds2746_battery_config.h": "83e10068164a0963c44952f422abe11d76719dea2bcd1a1937039477e8693788",
    "drivers/power/ds2746_param.c": "01cee6559e9dd2119bb0fb7e9d15be3dfc03e59ec0bf86e4a9ef12dc774f5d99",
    "arch/arm/mach-msm/board-htcleo.c": "7ea31f551b0cfcecff8dd654a08646d6c748609f68fff57f4e0282956450521d",
}
PROFILES = {1: "Sony-1280-Formosa", 2: "Sony-1280-HTE",
            3: "Sanyo-1250-HTE", 4: "Samsung-1230"}


def _cdiv(numerator, denominator):
    if denominator <= 0:
        raise ValueError("positive denominator required")
    return (1 if numerator >= 0 else -1) * (abs(numerator) // denominator)


class LinuxModel:
    def __init__(self, reference):
        self.reference = Path(reference)
        source = {}
        for rel, digest in PINNED_SHA256.items():
            data = (self.reference / rel).read_bytes()
            if hashlib.sha256(data).hexdigest() != digest:
                raise ValueError("Linux source identity mismatch: " + rel)
            source[rel] = data.decode()
        self.config = re.sub(r"/\*.*?\*/", "", source["include/linux/ds2746_param_config.h"], flags=re.S)
        self.temp_map = self.array("TEMP_MAP_600K")
        self.pd_m = self.array("PD_M_COEF")
        self.pd_resl = self.array("PD_M_RESL")
        self.pd_t = self.array("PD_T_COEF")
        self.curves = {i: self.array("M_PARAMETER_Samsung_1230MAH_FORMOSA" if i == 4
                                   else "M_PARAMETER_SONY_1300MAH_FORMOSA") for i in PROFILES}

    def array(self, name):
        match = re.search(r"\b" + re.escape(name) + r"\[\]\s*=\s*\{([^}]+)\}", self.config)
        if not match:
            raise ValueError("missing exact source array: " + name)
        return [int(n) for n in re.findall(r"-?\d+", match[1])]

    def temperature_01c(self, adc):
        """Normal-pack THERMAL_600 hypothesis, NOT a calibrated pack temperature.

        The native special 70C/extended-pack alternate formula is ambiguous
        without pack identification; reject it instead of adopting it blindly.
        """
        if not isinstance(adc, int) or adc <= 0 or adc >= 2047:
            return None
        for i, (low, high) in enumerate(zip(self.temp_map, self.temp_map[1:])):
            if low <= adc < high:
                return None if i == 0 else (70 - i) * 10
        return None

    def predict_001p(self, profile, voltage_mv, current_ma, temperature_01c):
        """Original Linux KADC prediction in 0.01%, for an explicit stock profile.

        No ACR calibration, full-charge decision, learned capacity or charging
        action. Reject unsupported inputs rather than using a generic fallback.
        """
        if profile not in PROFILES or not 2000 <= voltage_mv <= 20000:
            raise ValueError("unsupported pack profile or voltage")
        if not -3000 <= current_ma <= 3000 or temperature_01c is None or not -110 <= temperature_01c < 700:
            raise ValueError("unsupported current or temperature")
        pd_m = (-current_ma * self.pd_m[profile] // self.pd_resl[profile]) if current_ma < 0 else 0
        pd_temp = ((250 - temperature_01c) * abs(current_ma) * self.pd_t[profile] // 100000) if temperature_01c < 250 else 0
        curve = self.curves[profile]
        points = [(curve[i + 1] - (0 if curve[i] == 10000 else pd_temp), curve[i])
                  for i in range(0, len(curve), 2)]
        voltage = min(points[0][0], max(points[-1][0], voltage_mv + pd_m))
        for (v0, p0), (v1, p1) in zip(points, points[1:]):
            if voltage >= v1:
                return min(10000, max(0, _cdiv((voltage - v1) * (p0 - p1), v0 - v1) + p1))
        return 0

    def analyze_sample(self, sample, pack=None):
        if pack not in (None, "BB81100-1230"):
            raise ValueError("unsupported user-supplied pack")
        status = sample["status"]
        valid = sample.get("result", 0) == 0 and bool(sample["valid"]) and status != 255 and status & 3 == 3
        temperature = self.temperature_01c(sample["temp_adc"]) if valid else None
        hypotheses = {}
        if valid and temperature is not None:
            try:
                for profile, name in PROFILES.items():
                    value = self.predict_001p(profile, sample["voltage_mv"], sample["current_ma"], temperature)
                    # Native prediction state caps at 99%, full detection is separate.
                    hypotheses[name] = min(99, ((value + 9) // 10 + 9) // 10)
            except ValueError:
                hypotheses = {}
        cable_state = "unknown"
        if sample["cable_known"]:
            cable_state = "present_reported_by_smem" if sample["cable_raw"] else "absent_reported_by_smem"
        return {"power_on_reset": bool(status & 0x40) if valid else None,
                "temperature_model_01c": temperature,
                "stock_profile_hypotheses": hypotheses,
                "calibrated_percent": None, "acr_percent": None,
                "pack_identity_verified": False,
                "pack_label_from_user": pack,
                "pack_capacity_from_user_mah": 1230 if pack else None,
                "selected_prediction_percent": hypotheses.get("Samsung-1230") if pack else None,
                "selected_curve_is_manufacturer_proof": False,
                "cable_state": cable_state, "usb_or_ac_classified": False,
                "net_current_direction": ("into_battery" if sample["current_ma"] > 0 else
                    "out_of_battery" if sample["current_ma"] < 0 else "zero") if valid else "unknown",
                "charging_proven": False, "charger_control_enabled": False}


def parse_log(text):
    """Accept complete telemetry records even when ordinary console wraps lines.

    A non-newline console prefix inside a number is not guessed or repaired.
    Only records ending in the existing full fixed marker are parsed.
    """
    number = r"([+-]?\s*\d+)"
    pattern = (r"IOS6LEO BATTERY readonly\s+ns=" + number +
        r"\s+result=" + number + r"\s+valid=" + number +
        r"\s+status=([0-9a-fA-F]{2})\s+voltage-mV=" + number +
        r"\s+current-mA=" + number + r"\s+temp-adc=" + number +
        r"\s+id-adc=" + number + r"\s+acr-raw=" + number +
        r"\s+cable-known=" + number + r"\s+cable-raw=([0-9a-fA-F]+)" +
        r"\s+SOC=unknown\s+temperature-C=unknown\s+charger-outputs-unchanged")
    rows = []
    for match in re.finditer(pattern, text):
        values = match.groups()
        names = ("ns", "result", "valid", "status", "voltage_mv", "current_ma",
                 "temp_adc", "id_adc", "acr_raw", "cable_known", "cable_raw")
        rows.append({key: int(re.sub(r"\s", "", value), 16 if key in ("status", "cable_raw") else 10)
                     for key, value in zip(names, values)})
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--linux-reference", required=True, type=Path)
    parser.add_argument("--pack", choices=("BB81100-1230",))
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    model = LinuxModel(args.linux_reference)
    data = args.log.read_bytes()
    rows = parse_log(data.decode(errors="replace"))
    valid = [r for r in rows if r["result"] == 0 and r["valid"] == 1 and r["status"] != 255 and r["status"] & 3 == 3]
    connected = [r for r in valid if r["cable_known"] and r["cable_raw"] != 0]
    result = {"scope": "offline hypotheses only; no UI percentage or charging change",
        "linux_commit": COMMIT, "source_sha256": PINNED_SHA256,
        "log_path": str(args.log.resolve()), "log_sha256": hashlib.sha256(data).hexdigest(),
        "complete_records": len(rows), "valid_records": len(valid),
        "connected_cable_records": len(connected),
        "positive_current_records": sum(r["current_ma"] > 0 for r in valid),
        "connected_cable_observations_present": bool(connected),
        "physical_charging_verified": False,
        "telemetry_markers": data.count(b"IOS6LEO BATTERY readonly"),
        "samples": [{"raw": row, "analysis": model.analyze_sample(row, pack=args.pack)} for row in rows]}
    print(json.dumps(result, indent=2))

if __name__ == "__main__":
    main()
