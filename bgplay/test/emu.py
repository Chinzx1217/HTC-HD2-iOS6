"""emu.py card [old] [nosongs]     out\\bg-sd.qcow2 = today's card as in about\\test\\emu_about.py + three made-up songs (+ our step, not with old)
emu.py step [--write] [--old]     card_play.py through into_storage.py on that card, emulator off
emu.py check                      the storage on the PC
emu.py start [WORDS] | attach | do STEP ... | cut | serial "CMD" ...      cydia\\tools\\emu_hand.py on slot SLOT (default 6)"""
import ctypes
import io
import json
import math
import os
import shutil
import struct
import sys
import wave

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(S)
SLOT = os.environ.get('SLOT', '6')
OUT = S + r'\out'
os.makedirs(OUT + r'\pics', exist_ok=True)
os.environ.update(HD2_PERSIST_CARD=r'..\..\..\bgplay\out\%s-sd.qcow2' % os.environ.get('BG_CARD', 'bg'), HD2_GL_SLOT=SLOT, HD2_PERSIST_LOCK='EMU%s.lock' % SLOT,
                  HD2_QEMU=r'X:\qemu\bin\qemu-system-arm-pair2.exe', PYTHONUTF8='1', HD2_HURRY='1')
sys.path[:0] = [W + r'\cydia\tools', W + r'\bt-rootfs\tools', W + r'\storage2', W + r'\cell\calls\ios', W + r'\tools']


def tone(hz, seconds):
    b = io.BytesIO()
    w = wave.open(b, 'wb')
    w.setparams((1, 2, 8000, 0, 'NONE', ''))
    one = b''.join(struct.pack('<h', int(9000 * math.sin(2 * math.pi * hz * i / 8000))) for i in range(8000))
    w.writeframes(one * seconds)
    w.close()
    return b.getvalue()


def card(words):
    import bt_emu as e
    import emu_persist as ep
    import overlay_card as oc
    c0 = oc.install(ep.RAW)
    q = ep.Qcow(W + r'\switches\out\emu\en.qcow2')
    for k in range(-(-q.size // 65536)):
        if q.where(k):
            q.seek(k * 65536)
            d = q.read(65536)
            c0.d.update((k * 128 + i, d[512 * i:512 * i + 512]) for i in range(128))
    q.close()
    P = ep.pc_side(c0)
    import fatfile
    import steps  # noqa: F401
    from grow import Grow, check
    B = '/System/Library/PreferenceBundles/HD2Settings.bundle'
    X = W + r'\cydia\switch'
    c = Grow(fatfile.FatFile(ep.RAW, 'ios6/ROOTFS.HFS'))
    for n in json.load(open(X + r'\TESTED.json')):
        c.put(B + '/' + n.replace('\\', '/'), open(X + r'\out\panel\HD2Settings.bundle' + '\\' + n, 'rb').read())
    A = '/Applications/Music~iphone.app'
    print('Music on the card:', steps.sha(c.v.read_file(A + '/Music~iphone'))[:8], [x['name'] for x in c.v.listdir(A) if x['name'].endswith('.mp3')])
    M = '/private/var/mobile/Media/Music'
    if not c.look(M):
        c.folder(M, 501, 501, 0o755)
    if 'nosongs' not in words:
        for n, hz in ('a one.wav', 440), ('b two.wav', 550), ('c three.wav', 660):
            c.file(M + '/' + n, tone(hz, 100), 501, 501, 0o644)
    c.finish()
    check(c, c.plan())
    c.commit(fatfile.FatFile(ep.RAW, 'ios6/ROOTFS.HFS', True))
    ep.hide_save(c0)
    P.create(P.Place(ep.RAW), 320, True)
    import through
    plain = through.open_target
    through.open_target = lambda _t, _i, w: plain(ep.RAW, 'HD2DATA.BIN', w)
    os.environ['I4_BOOT_SEEN'] = '1'
    todo = [W + r'\wifishare\tools\card_share.py', W + r'\i4\card_boot.py', W + r'\i4\card_name.py', W + r'\cydia\apn\card_page.py']
    for t in todo + ([] if 'old' in words else [os.environ.get('BG_STEP', S + r'\card_play.py')]):
        print('==', t, flush=True)
        if through.run(t, 'E:\\card\\ROOTFS.HFS', ['--write']):
            sys.exit('step failed')
    e.qcow2(ep.DISK, ep.RAW, c0.d, c0.size)
    sys.exit(ep.persist_py('check'))


def step(words):
    import emu_persist as ep
    ep.pc_side()
    tool = W + r'\cell\calls\card\into_storage.py'
    text = open(tool, encoding='utf-8').read().rstrip()
    assert text.endswith('\nmain()')
    g = {'__file__': tool, '__name__': 'into_storage'}
    exec(compile(text[:-len('main()')], tool, 'exec'), g)
    plain = g['T'].P.open_view
    g['T'].P.open_view = lambda _t, w=False: plain(ep.DISK, w)
    undo = OUT + r'\bg.undo'
    if '--write' in words:
        if os.path.exists(undo):
            os.remove(undo)
        os.environ['HD2_UNDO'] = undo
    sys.exit(g['run'](S + r'\card_play.py', 'E:\\card\\ROOTFS.HFS', words))


def hand(a):
    pics = OUT + r'\pics'
    if not os.path.exists(pics + r'\start2-lock.png'):
        shutil.copyfile(W + r'\cydia\out\emu\pics\start2-lock.png', pics + r'\start2-lock.png')
    tool = W + r'\cydia\tools\emu_hand.py'
    h = {'__file__': tool, '__name__': 'emu_hand'}
    exec(compile(open(tool, encoding='utf-8').read(), tool, 'exec'), h)
    h['PICS'], h['WORD'] = pics, 'bgplay: slot %s, play from the lock screen, 26 Dec' % SLOT
    if a[0] == 'start':
        h['start'](os.environ.get('KERNEL', W + r'\out\zImage-B15c-2all'), a[1:])
    elif a[0] == 'attach':
        h['unlock']()
    elif a[0] == 'cut':
        h['cut']()
    elif a[0] == 'serial':
        for x in a[1:]:
            print(h['ep'].call('serial', x)[1])
    else:
        h['steps'](a[1:])


a = sys.argv[1:]
if not a:
    sys.exit(__doc__)
if a[0] == 'card':
    card(a[1:])
elif a[0] == 'step':
    step(a[1:])
elif a[0] == 'check':
    import emu_persist as ep
    sys.exit(ep.persist_py('check'))
else:
    hand(a)
