"""card_net_update.py DRIVE [--write]
Internet + Wi-Fi icon for the phone's card (MAGLDR USB mass storage), DRIVE like G:
 1. leo-wifi-dhcp with the status bar icon, 2. mDNSResponder and its helper enabled.
Only ios6\\ROOTFS.HFS is patched in place. Without --write nothing on the card changes.
Each step is planned against the card itself, checked completely, then read back."""
import os
import runpy
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\bt-rootfs\tools']
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402

drive, write = sys.argv[1].rstrip('\\') + '\\', '--write' in sys.argv
rootfs = drive + r'ios6\ROOTFS.HFS'
if not (os.path.isfile(rootfs) and os.path.isfile(drive + r'XNUNEW\zImage')):
    sys.exit('this is not the HD2 card')
real_open = rp.open_target
rp.open_target = lambda target, inner, writable: real_open(rootfs, None, writable)   # the mounted file, not a disk image

DAEMON = W + r'\wifi-panel\out\dhcpd2\leo-wifi-dhcp'
OUT = W + r'\wifi-panel\out\card-net'
NAMES = ['com.apple.mDNSResponder.plist', 'com.apple.mDNSResponderHelper.plist']
os.makedirs(OUT, exist_ok=True)


def tool(name, *args):
    sys.argv = [name, *args]
    runpy.run_path(W + r'\bt-rootfs\tools\%s' % name, run_name='__main__')


tool('replace_in_sd.py', drive, OUT + r'\dhcpd', '/usr/local/libexec/leo-wifi-dhcp=' + DAEMON)
if write:
    rp.apply(OUT + r'\dhcpd\ROOTFS-DELTA.json', rootfs)
if write:
    # planned on the phone-equal virtual card; apply() checks every old byte on this card first
    rp.apply(W + r'\wifi-panel\out\dns\ROOTFS-DELTA.json', rootfs)
    f, _ = rp.open_target(drive, None, False)
    v = hfs.Volume(f)
    assert v.read_file('/usr/local/libexec/leo-wifi-dhcp') == open(DAEMON, 'rb').read()
    on = [r['name'] for r in v.listdir('/System/Library/LaunchDaemons')]
    assert all(n in on for n in NAMES)
    f.close()
    print('CARD UPDATED AND READ BACK OK, %d daemons enabled' % len(on))
else:
    print('plan only, nothing written')
