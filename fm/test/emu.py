"""emu.py card [SOURCE.qcow2]   fm\\out\\fm-sd.qcow2: SOURCE (default b3\\emu\\b14d-all-en-sd.qcow2, only read) plus the Radio app.
                             First in memory: write, undo with tools\\undo.py, compare; then the overlay.
emu.py CMD ...               as bt-next\\bt_card_emu.py: run KERNEL [ARGS] | serial "CMD" | shot F | tap X Y | ... | quit; FM_SLOT = emulator slot.
Only with a slot from main. The means are those of bt-next\\bt_card_emu.py, only read."""
import os
import sys

sys.dont_write_bytecode = True
FM = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(FM)
os.environ['BT_DISK'] = FM + r'\out\fm-sd.qcow2'
if sys.argv[1:2] not in ([], ['card']):
    os.environ['BT_SLOT'] = os.environ['FM_SLOT']
P = W + r'\bt-next\bt_card_emu.py'
with open(P, encoding='utf-8') as f:
    t = f.read()
for old, new in (("OUT = HERE + r'\\out'", "OUT = W + r'\\fm\\out'"), ("HERE + r'\\card_bt115.py'", "W + r'\\fm\\tools\\card_radio.py'"),
                 (r"\b3\emu\b8-en-sd.qcow2')", r"\b3\emu\b14d-all-en-sd.qcow2')"), ("undo-bt.bin", "undo-fm.bin"),
                 ("    real = rp.open_target\n", "    real = rp.open_target\n    rp.qemu_running = lambda: False        # all in memory, the other cards are only read\n")):
    assert t.count(old) == 1, old
    t = t.replace(old, new)
exec(compile(t, P, 'exec'), {'__file__': P, '__name__': 'fm_emu'})
