"""names.py [write [my-lock] | undo [my-lock]]   Only the four variables that the settings page (sysctl kern.leotest) links to.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.
Nothing reads them yet and both ...Ready stay 0, so the page hides its two Wi-Fi rows. lock\\apply.py goes on top."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WIFI = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoWiFiController.cpp'
AT = 'class IOS6LeoWiFiController:public IOService {\n'
ADD = '''/* Settings page "HTC HD2" (kern.leotest). ...Wish: 0 or 1, written by the sysctl without any lock, read once per pass
 * of the worker. ...Ready: 1 while the worker follows the wish; 0 hides the row. */
extern "C" {
volatile int leoWifiHoldWish=0,leoWifiHoldReady=0;
volatile int leoWifiAlwaysWish=0,leoWifiAlwaysReady=0;
}
'''


def main():
    args = sys.argv[1:]
    if args and args[0] not in ('write', 'undo'):
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    with open(WIFI, 'rb') as f:
        t = f.read()
    eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
    at, add = (x.encode().replace(b'\n', eol) for x in (AT, ADD))
    old, new = (add + at, at) if undo else (at, add + at)
    if t.count(old) != 1 or (not undo and b'leoWifiHoldWish' in t):
        sys.exit('NOTHING WRITTEN: no single match, or the names are there already')
    print('place found')
    if args:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        with open(WIFI, 'wb') as f:
            f.write(t.replace(old, new))
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
