"""make_refused.py build | card FROM.qcow2 TO.qcow2   emulator test only: builds test\\refused.c (wifi-panel's build_dhcpd.py, which stays as it is) into
out\\test, and makes a card from one that has card_airplane.py: /sbin/mount_nfs = the test, /usr/local/libexec/leo-airplane = the real program.
BUILD.lock as in hd2-settings\\tools\\buildlock.py. Idle, one compiler at a time."""
import ctypes
import os
import shutil
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
B = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(B)
OUT = B + r'\out\test'
sys.path[:0] = [W + r'\music', W + r'\wifi-panel\tools', W + r'\bt-rootfs\tools', W + r'\tools', W + r'\b3', W + r'\hd2-settings\tools']


def build():
    import buildlock
    if buildlock.held():
        sys.exit('out\\BUILD.lock is there')
    src = OUT + r'\src'
    os.makedirs(src, exist_ok=True)
    shutil.copyfile(B + r'\test\refused.c', src + r'\refused.c')
    for name in ('cf_abi.h', 'runtime_abi.h', 'entry.c'):
        shutil.copyfile(W + '\\hd2-settings\\mem\\daemon-src\\' + name, src + '\\' + name)
    tool = W + r'\wifi-panel\tools\build_dhcpd.py'
    with open(tool, encoding='utf-8') as f:
        text = f.read()
    for a, b in (("wb.LIBS += [", "wb.LIBS += ['/System/Library/Frameworks/SystemConfiguration.framework/SystemConfiguration', "),
                 ("SRC = wb.PANEL.parent / 'xnu-hd2' / 'tools' / 'leo-wifi-dhcp'", 'SRC = Path(%r)' % src),
                 ("IDENT = b'org.htcleo.wifi-dhcp\\0'", "IDENT = b'org.htcleo.refused\\0'"),
                 ("ENTITLEMENTS = {'com.apple.UIKit.status-bar-override-allow': True}", 'ENTITLEMENTS = {}'),
                 ("('policy.c', 'daemon.c', 'statusbar.c', 'clock.c', 'pictures.c', 'save.c', 'helpers.c', 'entry.c')", "('refused.c', 'entry.c')"),
                 ("(out / 'leo-wifi-dhcp').write_bytes(data)", "(out / 'leo-refused').write_bytes(data)"),
                 ("out / 'leo-wifi-dhcp.unsigned'", "out / 'leo-refused.unsigned'")):
        assert text.count(a) == 1, a
        text = text.replace(a, b)
    sys.argv = [tool, OUT]
    exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})


def card(source, target):
    import bt_emu
    import fatfile
    import hfs_add
    import overlay_card as oc
    import weather_overlay
    raw = W + r'\qemu\sd\virtual-sd.img'
    assert os.path.abspath(target).startswith(B + '\\')
    whole = oc.Card(raw)
    whole.d = weather_overlay.sectors(source, raw)
    fatfile.open = lambda path, mode='rb': oc.View(whole, '+' in mode)
    os.fsync = lambda fd: None                              # everything goes into memory, the raw image is only read
    c = hfs_add.Changes(fatfile.FatFile(raw, 'ios6/ROOTFS.HFS'))
    with open(B + r'\out\leo-airplane', 'rb') as f:
        real = f.read()
    assert c.v.read_file('/sbin/mount_nfs') == real
    with open(OUT + r'\leo-refused', 'rb') as f:
        test = f.read()
    c.file('/usr/local/libexec/leo-airplane', real, 0, 0, 0o755)
    c.replace('/sbin/mount_nfs', test)
    c.finish()
    hfs_add.check(c, c.plan())
    c.commit(fatfile.FatFile(raw, 'ios6/ROOTFS.HFS', True))
    bt_emu.qcow2(target, raw, whole.d, whole.size)
    print('MADE', target)


if sys.argv[1:] == ['build']:
    build()
elif len(sys.argv) == 4 and sys.argv[1] == 'card':
    card(*sys.argv[2:])
else:
    sys.exit(__doc__)
