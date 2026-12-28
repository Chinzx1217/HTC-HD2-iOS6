"""card_testdoor.py TARGET [--write]   TEST CARD OF THE EMULATOR ONLY, never the phone, never a release: /usr/sbin/leo-testdoor, which takes new files from
the PC while the emulator runs (emu.py push). It refuses every target but the made-up card of emu_about.py."""
import os
import plistlib
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(H))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
import steps as s  # noqa: E402


def plan(c, _args):
    if os.environ.get('HD2_TEST_CARD') != '1':
        s.stop('only for the test card of the emulator')
    if c.look('/usr/sbin/leo-testdoor'):
        return None
    with open(H + r'\bin\leo-testdoor', 'rb') as f:
        c.file('/usr/sbin/leo-testdoor', f.read(), 0, 0, 0o755)
    c.file('/System/Library/LaunchDaemons/org.htcleo.testdoor.plist', plistlib.dumps({'Label': 'org.htcleo.testdoor', 'ProgramArguments': ['/usr/sbin/leo-testdoor'],
                                                                                       'KeepAlive': True, 'RunAtLoad': True, 'UserName': 'root'}), 0, 0, 0o644)
    return 'test door'


if __name__ == '__main__':
    s.run(__doc__, plan)
