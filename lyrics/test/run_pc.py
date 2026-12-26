"""run_pc.py   builds lrc.c for the PC (msys gcc) and tests it: lines, codings, tags, damaged files. Own text only. out\\pc is removed at the end."""
import os
import random
import shutil
import struct
import subprocess
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = H + r'\out\pc'
EXE, BIN = D + r'\lrc_host.exe', r'E:\Tools\msys64\usr\bin'
env = dict(os.environ, PATH=BIN + os.pathsep + os.environ['PATH'], LC_ALL='C.UTF-8')
CODES = ['utf-8', 'utf-16-le', 'utf-16-be', 'gb18030', 'big5', 'cp932']
checks = 0


def ok(what, good, *more):
    global checks
    checks += 1
    if not good:
        raise SystemExit('FAILED: %s %s' % (what, more))


def host(*a):
    r = subprocess.run([EXE] + [str(x) for x in a], env=env, capture_output=True, timeout=20)
    ok('exit', r.returncode == 0, a, r.returncode, r.stderr[-600:])
    return r.stdout.decode('utf-8', 'replace')


def put(data, name='x'):
    p = D + '\\' + name
    with open(p, 'wb') as f:
        f.write(data)
    return p


def lines(text):
    return [(int(a), b) for a, b in (x.split('\t') for x in host(put(text.encode())).split('\n') if x)]


def seven(n):
    return bytes(n >> k & 127 for k in (21, 14, 7, 0))


def frame(name, body, version, flags=0, plain_size=False):
    if version == 2:
        return name[:3] + struct.pack('>I', len(body))[1:] + body
    return name + (seven(len(body)) if version == 4 and not plain_size else struct.pack('>I', len(body))) + struct.pack('>H', flags) + body


def id3(frames, version, flags=0, extra=b''):
    body = extra + b''.join(frames) + bytes(64)
    return b'ID3' + bytes((version, 0, flags)) + seven(len(body)) + body + b'\xff\xfb\x90\0' * 50


def box(name, body):
    return struct.pack('>I', len(body) + 8) + name + body


def tag(data):
    out = D + r'\tag'
    r = host('-t', put(data, 'song'), out).split()
    if r == ['none']:
        return None
    with open(out, 'rb') as f:
        return int(r[0]), f.read()


ZH = '[00:01.00]清晨的风吹过小小的村庄\n[00:04.50]我们一起走在回家的路上\n[00:08.00]天空很蓝，河水很长\n'
TW = '[00:01.00]清晨的風吹過小小的村莊\n[00:04.50]我們一起走在回家的路上\n[00:08.00]天空很藍，河水很長\n'
JA = '[00:01.00]あさのかぜがふいている\n[00:04.50]ぼくたちはいっしょに歩いて帰る\n[00:08.00]テストの歌です\n'


def main():
    shutil.rmtree(D, ignore_errors=True)
    os.makedirs(D)
    r = subprocess.run([BIN + r'\gcc.exe', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-fstack-protector-all', '-ftrapv',
                        'test/lrc_host.c', 'lrc.c', '-o', 'out/pc/lrc_host.exe'], cwd=H, env=env, capture_output=True, text=True, errors='replace')
    ok('compile', not r.returncode, r.stdout + r.stderr)

    ok('simple', lines('[00:01.23]one\n[01:02.5]two\r\n[2:03]three\r[00:59.123]four') == [(1230, 'one'), (59123, 'four'), (62500, 'two'), (123000, 'three')])
    ok('several times', lines('[00:10.00][00:30.00]again\n[00:20.00]middle') == [(10000, 'again'), (20000, 'middle'), (30000, 'again')])
    ok('offset', lines('[offset:500]\n[00:02.00]a') == [(1500, 'a')] and lines('[offset:-500]\n[00:02.00]a') == [(2500, 'a')] and lines('[offset: +300]\n[00:00.10]a') == [(0, 'a')])
    ok('translation', lines('[00:01.00]hello\n[00:01.00]你好\n[00:01.02]3\n[00:01.05]next') == [(1000, 'hello|你好|3'), (1050, 'next')])
    ok('marks', lines('[ar:me]\n[ti:x]\n\n[00:01.00]\n[00:02.00]  \u3000words \u3000\nno time\n') == [(2000, 'words')])
    ok('words with times', lines('[00:01.00]<00:01.00>to <00:01.50>gether <x> [y]') == [(1000, 'to gether <x> [y]')])
    ok('colon', lines('[00:01:50]a') == [(1500, 'a')])
    ok('no times', lines('hello\n[Chorus]\n[00]x\n[1:2:3:4]') == [] and lines('') == [])
    ok('blank before', lines('\ufeff  [00:01.00]a') == [(1000, 'a')])
    f = put(b'[00:01.00]a\n[00:02.00]b\n[00:03.00]c')
    ok('at', host('-a', f, 0, 999, 1000, 1999, 2000, 3000, 999999).split() == ['-1', '-1', '0', '0', '1', '2', '2'])
    ok('plain', host('-p', put('[ti:x]\n\n  one\r\n\r\n\r\ntwo\n[Chorus]\n[by:me]\n'.encode())) == 'one\n\ntwo\n[Chorus]')
    many = ''.join('[%02d:%02d.00]%d\n' % (i // 60 % 100, i % 60, i) for i in range(5900))
    ok('many', len(lines(many)) == 5000)

    for text, kinds in ((ZH, (0, 1, 2, 3)), (TW, (0, 1, 2, 4)), (JA, (0, 1, 2, 5))):
        for k in kinds:
            g = host('-g', put(text.encode(CODES[k]))).split()
            ok('guess', g == [str(k), '0'], CODES[k], text[:20], g)
        for mark, k, n in ((b'\xef\xbb\xbf', 0, 3), (b'\xff\xfe', 1, 2), (b'\xfe\xff', 2, 2)):
            ok('mark', host('-g', put(mark + text.encode(CODES[k]))).split() == [str(k), str(n)])
    ok('half a letter', host('-g', put(ZH.encode()[:-2])).split() == ['0', '0'])

    raw = ZH.encode()
    pic = b'\0image/png\0\x03\0' + bytes(range(256)) * 300
    for v in (2, 3, 4):
        name, p = (b'ULT', b'PIC') if v == 2 else (b'USLT', b'APIC')
        t = [frame(b'TT2' if v == 2 else b'TIT2', b'\0name', v), frame(p, pic, v)]
        ok('utf-8', tag(id3(t + [frame(name, b'\x03eng\0' + raw, v)], v)) == (-1, raw), v)
        w = ZH.encode('utf-16-le')
        ok('utf-16', tag(id3(t + [frame(name, b'\x01eng\xff\xfed\0\0\0\xff\xfe' + w + b'\0\0', v)], v)) == (-1, b'\xff\xfe' + w), v)
        ok('utf-16 without second mark', tag(id3([frame(name, b'\x01eng\xff\xfe\0\0' + w, v)], v)) == (1, w), v)
        ok('utf-16be', tag(id3([frame(name, b'\x02eng\0\0' + ZH.encode('utf-16-be'), v)], v)) == (2, ZH.encode('utf-16-be')), v)
        ok('gbk as latin', tag(id3([frame(name, b'\0eng\0' + ZH.encode('gbk'), v)], v)) == (-1, ZH.encode('gbk')), v)
        ok('none', tag(id3(t, v)) is None and tag(id3([frame(name, b'\0eng\0', v)], v)) is None)
    long = (ZH * 20).encode()
    for plain in (True, False):
        ok('2.4 sizes', tag(id3([frame(b'USLT', b'\x03eng\0' + long, 4, plain_size=plain), frame(b'TIT2', b'\0n', 4)], 4)) == (-1, long), plain)
    loose = b'\x01eng\xff\xfe\0\0\xff\xfe' + ZH.encode('utf-16-le')
    ok('unsynchronised', tag(id3([frame(b'USLT', loose.replace(b'\xff', b'\xff\0'), 3)], 3, 0x80)) is not None)
    ok('extended header', tag(id3([frame(b'USLT', b'\x03eng\0' + raw, 3)], 3, 0x40, struct.pack('>IHI', 6, 0, 0))) == (-1, raw)
       and tag(id3([frame(b'USLT', b'\x03eng\0' + raw, 4)], 4, 0x40, seven(6) + b'\x01\0')) == (-1, raw))
    ok('packed is left', tag(id3([frame(b'USLT', b'\x03eng\0' + raw, 3, 0x80)], 3)) is None)

    lyr = box(b'\xa9lyr', box(b'data', struct.pack('>II', 1, 0) + raw))
    ftyp, mdat = box(b'ftyp', b'M4A \0\0\0\0'), box(b'mdat', bytes(5000))
    for meta in (bytes(4), b''):
        ilst = box(b'ilst', box(b'\xa9nam', box(b'data', bytes(8) + b'n')) + lyr)
        moov = box(b'moov', box(b'mvhd', bytes(100)) + box(b'trak', bytes(50)) + box(b'udta', box(b'meta', meta + box(b'hdlr', bytes(25)) + ilst)))
        ok('m4a', tag(ftyp + moov + mdat) == (-1, raw) and tag(ftyp + mdat + moov) == (-1, raw))
        ok('m4a long box', tag(ftyp + struct.pack('>I', 1) + b'mdat' + struct.pack('>Q', 5016) + bytes(5000) + moov) == (-1, raw))
    ok('m4a without', tag(ftyp + box(b'moov', box(b'mvhd', bytes(100)))) is None)
    ok('no song', tag(b'RIFF' + bytes(100)) is None and tag(b'') is None and tag(b'ID3') is None)

    r = random.Random(6)
    good = [id3([frame(b'TIT2', b'\0n', 3), frame(b'USLT', loose, 3)], 3), id3([frame(b'USLT', b'\x03eng\0' + long, 4)], 4), ftyp + moov, many[:3000].encode(), JA.encode('cp932')]
    for i in range(int(sys.argv[1]) if len(sys.argv) > 1 else 60):         # damaged files: no crash, no endless loop
        d = bytearray(r.choice(good))
        for _ in range(r.randrange(1, 12)):
            d[r.randrange(min(len(d), 200) if i % 2 else len(d))] = r.choice((0, 255, 127, 128, r.randrange(256)))
        d = bytes(d[:r.randrange(1, len(d))] if i % 3 == 0 else d)
        tag(d)
        for mode in (['-g'], [], ['-p']):
            host(*mode, put(d))
    print('all right,', checks, 'checks')
    shutil.rmtree(D)


main()
