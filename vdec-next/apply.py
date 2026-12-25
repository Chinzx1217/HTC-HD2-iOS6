"""apply.py [write [my-lock] | undo [my-lock]]   films through the H.264 decoder of the DSP. No word: check only.
Goes on a tree with video-dec\\apply.py (in it since B14). Replaces its two headers, adds four files, changes one line of
IOS6LeoUSBSerial.cpp (in work\\usb-serial, kbuild.ps1 copies it) and adds two lines to AppleARMPE.cpp.
Boot argument leo_vdec, default 0 = no memory, no service, nothing sent. 1 = memory and the decoder for the YouTube app, 2 = only the memory,
for the serial command "vdec clip". leo_vdec_mb = megabytes, 4..32, default 12. undo puts the two headers of video-dec back."""
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
sys.path.insert(0, W + r'\show3')
import apply as show3  # noqa: E402

A, SER, PE = show3.A, show3.SER, show3.A + r'\AppleARMPE.cpp'
OLD = ('IOS6LeoVdec.h', 'leo_vdec.h')
ADD = ('leo_vdec_session.h', 'leo_sps.h', 'hd2vdec_abi.h', 'IOS6LeoVdecClip.inc')
EDITS = [
    (SER, '  usb_printf(" vdec [probe|init [480]]  video decoder of the DSP: open and close / ask what it needs\\n");\n',
     '  usb_printf(" vdec [probe|init [480]|clip [2]]  video decoder of the DSP: open and close / ask what it needs / decode and compare\\n");\n'),
    (PE, 'extern "C" void ios6leo_register_audio(IOService *platform);\n',
     'extern "C" void ios6leo_register_audio(IOService *platform);\nextern "C" void ios6leo_register_vdec(IOService *platform);\n'),
    (PE, '    ios6leo_register_audio(this); /* PCM engine service; only with leo_audio=1. */\n',
     '    ios6leo_register_audio(this); /* PCM engine service; only with leo_audio=1. */\n'
     '    ios6leo_register_vdec(this); /* H.264 by the DSP: memory and service, only with leo_vdec=1. Sends nothing at the start. */\n'),
]


def read(f):
    with open(f, 'rb') as i:
        return i.read()


def build(undo=False, start=None):
    show3.EDITS, was = EDITS, show3.EDITS
    try:
        return show3.build(undo, start)
    finally:
        show3.EDITS = was


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    there = b'ios6leo_register_vdec' in read(PE)
    if there != (mode == 'undo'):
        sys.exit('NOTHING WRITTEN: it is %s in the tree' % ('already' if there else 'not'))
    if mode != 'undo':
        for n in OLD:
            if read(A + '\\' + n) != read(W + '\\video-dec\\' + n):
                sys.exit('NOTHING WRITTEN: %s in the tree is not the one of video-dec' % n)
        for n in ADD:
            if os.path.exists(A + '\\' + n):
                sys.exit('NOTHING WRITTEN: %s is already in the tree' % n)
    text = build(mode == 'undo')
    print('%d files, all %d places found' % (len(text), len(EDITS)))
    if mode == 'check':
        return
    if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    for n in OLD:
        text[A + '\\' + n] = read((W + '\\video-dec\\' if mode == 'undo' else H + '\\kernel\\') + n)
    if mode == 'write':
        for n in ADD:
            text[A + '\\' + n] = read(H + '\\kernel\\' + n)
    for f, t in text.items():
        with open(f, 'wb') as o:
            o.write(t)
    if mode == 'undo':
        for n in ADD:
            if os.path.exists(A + '\\' + n):
                os.remove(A + '\\' + n)
    print({'write': 'WRITTEN', 'undo': 'UNDONE'}[mode])


if __name__ == '__main__':
    main()
