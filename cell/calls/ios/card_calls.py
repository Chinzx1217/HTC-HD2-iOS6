"""card_calls.py TARGET [--write] [--apple-phone]   calls and messages: /usr/sbin/leo-phone (new) and our screen in the place of the executable of
Apple's MobilePhone.app. NOT before the owner has agreed that Apple's Phone app is replaced. AFTER card_daemon.py: the common daemon starts leo-phone.
--apple-phone   only Apple's own executable back in its place, at any later time (leo-phone stays and does nothing with leo_call=0).
TARGET = the mounted card like G:, or a bare ROOTFS.HFS.  Without --write: plan and check only. No kernel in it: without leo_call in the
kernel, or with leo_call=0, leo-phone ends at once and the screen says that calls are not available.
On a drive --write needs HD2_UNDO=FILE, a new file; tools\\undo.py puts the old bytes back (before anything else is written to the card).
With HD2DATA.BIN on the card: card\\into_storage.py."""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import steps as s  # noqa: E402

PHONE, SCREEN = '/usr/sbin/leo-phone', '/Applications/MobilePhone.app/MobilePhone'
APPLE = 'b55b80f762bd6e9a7dce715acecd0b0d85e3ddc9825623709834c32bec802add'           # Apple's own MobilePhone of 6.1.6


def plan(c, args):
    screen, have = s.ours('MobilePhone'), c.v.read_file(SCREEN)
    if '--apple-phone' in args:
        if s.sha(have) == APPLE:
            return None
        if have != screen:
            s.stop('the Phone app on the card is not ours')
        with open(os.path.dirname(s.W) + r'\RUN55\BOOT\ios6\ROOTFS.HFS', 'rb') as f:
            old = type(c.v)(f).read_file(SCREEN)
        assert s.sha(old) == APPLE
        c.put(SCREEN, old)
        return "Apple's Phone app back"
    phone = s.ours('leo-phone')
    on = [have == screen, bool(c.look(PHONE)) and c.v.read_file(PHONE) == phone]
    if not s.common_there(c):
        s.stop('the common daemon is not on the card: card_daemon.py first')
    if all(on):
        return None
    if on[0]:
        s.stop('a part of this is on the card already')
    if s.sha(have) != APPLE:
        s.stop("the Phone app on the card is not Apple's")
    if not on[1]:                                            # it is there after --apple-phone
        if c.look(PHONE):
            s.stop(PHONE + ' is there and is another one')
        c.file(PHONE, phone, 0, 0, 0o755)
    c.put(SCREEN, screen)
    return 'leo-phone and the Phone screen'


s.run(__doc__, plan, ('--apple-phone',))
