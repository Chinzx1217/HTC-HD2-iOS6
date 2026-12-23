# HD2 battery model investigation

Offline analysis only. This does not publish a UI percentage, enable charging,
change a gauge register or implement an IOPMPowerSource. User identifies a stock
BB81100 1230mAh battery; the selected1230 curve remains an estimate, not calibrated SOC.

From the repository root (worktree under private-reference/worktrees):

```sh
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tools/leo-battery-study -p 'test_*.py' -v
PYTHONDONTWRITEBYTECODE=1 python3 tools/leo-battery-study/battery_model.py --pack BB81100-1230 --linux-reference ../../analysis/ios6-run20-hardware-20261014/linux-reference ../../analysis/ios6-run38-phone-20261017/console.txt
```

The tool prints JSON to stdout. Reference files must match the pinned hashes.
Omit --pack to keep all supported stock-profile hypotheses unselected. Extended
packs and ambiguous thermal branches are rejected. The model is checked against
576 cases of compiled original Linux C; this is not a hardware accuracy test.
The parser rejects incomplete/interleaved records and reports total markers as
well as complete records. The stock console has12 complete of14 markers.

A read-only correction in IOS6LeoGaugeReading.h separately fixes ACR unsigned
interpretation according to DS2746 Rev4. Run its actual C++ ASan/UBSan fixtures:

```sh
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tools/leo-rootfs/abort-diag -p 'test_battery_readonly.py' -v
```

See ../../docs/ios6-batteria-BB81100-2026-10-17.md for measured evidence, remaining
calibration/cable blockers, exact source identities and future implementation.
