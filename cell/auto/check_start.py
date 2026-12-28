"""Run the B18 start and operator-selection paths with the project's simulated modem."""
from pathlib import Path
import os
import subprocess
import sys

here = Path(__file__).resolve().parent
parent = here.parent / 'safe2'
out = Path(sys.argv[1]).resolve()
harness = (parent / 'check.py').read_text(encoding='utf-8')
start = harness[:harness.index('texts =')]
audio = harness[harness.index('BIN ='):harness.index("ARG =")]
build = harness[harness.index('def build('):harness.index("t = swap(open(CALLS")]
source = harness[harness.index("t = swap(open(CELL"):harness.index("open(out + r'\\cell_calls.cpp'")]
ns = {'__file__': str(parent / 'check.py')}
exec(start + audio + build + source, ns)
t = ns['t']
scene = r'''
static int auto_scene(const S &name) {
    callModel = true;
    p(0x14, 1); mayHold = audioLock; channel(rpc, 1, "RPCCALL", 2, 0, 1024);
    stopAt = ~0ULL;
    struct leo_cell_set s = {}; s.version = LEO_CELL_VERSION;
    s.key = LEO_CELL_PLANE; s.value = name == "plane";
    if (name != "silent") OK(!ios6leo_cell_set(&s));
    cell_auto_thread(0, 0);
    if (name == "silent") { OK(all.empty() && !dsAllowed && !cellAutoDone); }
    else {
        OK(dsAllowed && cellAutoDone && atStep == 6);
        OK(sent("AT@BRIC=0") && sent("AT+CFUN=0"));
        bool plane = name == "plane";
        OK((bool)cellNow.radio_allowed == !plane);
        started = cell_thread;
        set_["typed"] = "yes"; run(90);
        OK(sent("AT+CFUN=1") == !plane);
        struct leo_cell_nets_order order = {LEO_NETS_VERSION, LEO_NETS_SCAN, ""};
        int result = ios6leo_cell_nets_order(&order);
        if (plane) OK(result != 0);
        else {
            OK(!result); run(8);
            struct leo_cell_nets n; ios6leo_cell_nets(&n);
            OK(n.count == 1 && n.state == LEO_NETS_DONE && !strcmp(n.net[0].number,"00101"));
            order.what = LEO_NETS_PICK; strcpy(order.number,"00101");
            OK(!ios6leo_cell_nets_order(&order)); run(12);
            ios6leo_cell_nets(&n); OK(n.pick == LEO_PICK_OK && sent("AT+COPS=1,2,\"00101\""));
            order.what = LEO_NETS_FORGET; OK(!ios6leo_cell_nets_order(&order));
            ios6leo_cell_nets(&n); OK(!n.count);
        }
    }
    if (bad) puts(console.c_str());
    puts(bad ? "FAILED":"PASSED"); return bad;
}
'''
t = t.replace('int main(int c, char **v)', scene + '\nint main(int c, char **v)')
t = t.replace('if (!strcmp(n, "leo_modem2")) { *v = 1;', 'if (!strcmp(n, "leo_modem2")) { *v = 2;')
t = t.replace('if (name == "path") return path_scene();', 'if (name=="normal" || name=="plane" || name=="silent") return auto_scene(name);')
t = t.replace('if (c == "AT" ||', 'if (c == "AT+COPS=?") { line("+COPS: (1,\\"Test Network\\",\\"Test\\",\\"00101\\",0)"); line("OK"); return; }\n    if(c == "AT+COPS=1,2,\\"00101\\"") { line("OK"); return; }\n    if (c == "AT" ||', 1)
cpp = out / 'auto_test.cpp'
cpp.write_text(t, encoding='utf-8')
ns['build']('auto_test', '-I'+str(out), '-I'+str(here.parent/'calls/test'), '-I'+str(here.parent/'calls'), str(cpp))
for scene_name in ('silent', 'plane', 'normal'):
    print(scene_name, flush=True)
    subprocess.run([str(out/'auto_test.exe'), scene_name], timeout=60, check=True)
