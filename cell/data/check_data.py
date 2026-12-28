r"""check_data.py SCRATCH-DIR [scene ...]   mobile data from the automatic SIM start to the switch off, and 2G (data.inc), on the PC: cell\auto\v2\check.py with one
more file of scenes and the logic of leo-cell compiled in. apply.py of this folder is put on the copy (HD2_WITHOUT=1: not).
The kernel tree and cell\auto\v2 are only read. HD2_ALL=1: the scenes of v2 too. HD2_TAP=1: with cell\calls\tap."""
import importlib.util
import os
import shutil
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
V2 = os.path.join(os.path.dirname(HERE), 'auto', 'v2')
SCENES = 'd_off d_startoff d_wifi d_nosim d_denied d_noapn d_saved d_on d_roam d_attach d_drop d_plane d_simoff d_reset d_call d_nocard d_dark d_gsm d_gsmkept d_gsmauto d_gsmin d_gsmout d_gsmlate d_gsmbusy d_gsmnoanswer d_gsmlost'
out = os.path.abspath(sys.argv[1])
os.makedirs(out, exist_ok=True)
for n in ('cell.c', 'cell.h', 'start.c', 'start.h'):
    own = HERE + '\\ios\\' + n
    shutil.copyfile(own if os.path.exists(own) else V2 + '\\ios\\' + n, out + '\\' + n)
tool = V2 + r'\check.py'
with open(tool, encoding='utf-8') as f:
    t = f.read()
for a, b in (("    raw = open(p, 'rb').read()\n", "    raw = open(p, 'rb').read()\n    raw = MINE.change(True, raw) if p.endswith('IOS6LeoCell.h') else raw\n"),
             ("print('undo round trip: OK', flush=True)\n", """print('undo round trip: OK', flush=True)
if not os.environ.get('HD2_WITHOUT'):
    p = out + r'\\IOS6LeoCell.h'
    raw = open(p, 'rb').read()
    now = MINE.change(False, raw)
    assert now != raw and MINE.change(True, now) == raw and MINE.change(False, now) == now
    open(p, 'wb').write(now)
    print('cell\\\\data\\\\apply.py: round trip OK', flush=True)
    if os.environ.get('HD2_TAP'):          # the calls by tap of "kernel" on top, only on this copy
        for q, new in TAP.change(False, {TAP.CELL: now}).items():
            if q.endswith('.h'):
                open(os.path.join(out, os.path.basename(q)), 'wb').write(new)
        print('with cell\\\\calls\\\\tap', flush=True)
"""),
             ("open(HERE + r'\\scenes.inc', encoding='utf-8').read() + ", "open(HERE + r'\\scenes.inc', encoding='utf-8').read() + open(%r, encoding='utf-8').read() + " % (HERE + r'\data.inc')),
             ('int r = auto_scene(name);', "int r = name.rfind(\"d_\", 0) == 0 ? data_scene(name) : auto_scene(name);"),
             ('    static bool three; bool old', '    if (c == "AT+COPS?" && cfun == 1 && set_["gsm"] == "yes") { line("+COPS: 0,0,\\\\"Test Net\\\\",0"); line("OK"); return; }\n    static bool three; bool old'),
             ("('static bool slowReader;', '", "('static bool slowReader;', '%sstatic int dark_; extern \"C\" int ios6leo_display_is_dark(void) { return dark_; } " % ('#define HD2_TAP\\n' if os.environ.get('HD2_TAP') else '')),
             ("build('auto2', *INC, out + r'\\auto2.cpp')", "build('auto2', *INC, out + r'\\auto2.cpp', out + r'\\cell.c', out + r'\\start.c')"),
             ("SCENES = 'silent ", "SCENES = '%s'.split() if not os.environ.get('HD2_ALL') else '%s silent " % (SCENES, SCENES))):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
spec = importlib.util.spec_from_file_location('data_apply', HERE + r'\apply.py')
MINE = importlib.util.module_from_spec(spec)
spec.loader.exec_module(MINE)
TAP = None
if os.environ.get('HD2_TAP'):
    spec = importlib.util.spec_from_file_location('tap_apply', os.path.join(os.path.dirname(HERE), 'calls', 'tap', 'apply.py'))
    TAP = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(TAP)
exec(compile(t, tool, 'exec'), {'MINE': MINE, 'TAP': TAP, '__file__': tool, '__name__': '__main__'})
