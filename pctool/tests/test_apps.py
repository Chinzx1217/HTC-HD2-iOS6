"""test_apps.py    the checks of an .ipa file, on programs made up here (they are only looked at, never run). With a folder that holds ROOTFS.HFS
as the argument (a test copy!): install, replace, remove, undo as well."""
import hashlib
import io
import os
import plistlib
import struct
import sys
import tempfile
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'src'))
import apps  # noqa: E402
import card  # noqa: E402
import macho  # noqa: E402

TMP = tempfile.mkdtemp(prefix='hd2-apps-')


def say(name, ok, more=''):
    print('OK   ' if ok else 'WRONG', name, more, flush=True)
    if not ok:
        sys.exit(1)


def program(cpu=12, sub=9, crypt=None, least=(5, 0), room=64):
    """a small Mach-O: __TEXT with a section, __LINKEDIT, LC_VERSION_MIN, perhaps LC_ENCRYPTION_INFO"""
    text = bytes(range(256)) * 32
    cmds = []
    begin = 4096
    seg = struct.pack('<II16s8I', 1, 56 + 68, b'__TEXT', 0x4000, begin + 8192, 0, begin + 8192, 5, 5, 1, 0)
    cmds.append(seg + struct.pack('<16s16s9I', b'__text', b'__TEXT', 0x5000, len(text), begin, 2, 0, 0, 0, 0, 0))
    cmds.append(struct.pack('<II16s8I', 1, 56, b'__LINKEDIT', 0x4000 + begin + 8192, 4096, begin + 8192, 100, 1, 1, 0, 0))
    cmds.append(struct.pack('<4I', 0x25, 16, least[0] << 16 | least[1] << 8, 0x60000))
    if crypt is not None:
        cmds.append(struct.pack('<5I', 0x21, 20, begin, 4096, crypt))
    body = b''.join(cmds)
    return (struct.pack('<7I', 0xFEEDFACE, cpu, sub, 2, len(cmds), len(body), 0x85) + body).ljust(begin, b'\0') + text + b'L' * 100


def fat(*parts):
    out, at = struct.pack('>II', 0xCAFEBABE, len(parts)), 4096
    body = b''
    for p in parts:
        cpu, sub = struct.unpack_from('<II', p, 4)
        out += struct.pack('>5I', cpu, sub, at + len(body), len(p), 12)
        body += p.ljust(-(-len(p) // 4096) * 4096, b'\0')
    return out.ljust(4096, b'\0') + body


def ipa(exe, root=(), inside=(), **info):
    info = {**dict(CFBundleIdentifier='org.example.hd2test', CFBundleExecutable='Test', CFBundleDisplayName='HD2 \u6d4b\u8bd5', CFBundleShortVersionString='1.0',
                   MinimumOSVersion='5.0', UIDeviceFamily=[1]), **info}
    out = io.BytesIO()
    with zipfile.ZipFile(out, 'w') as z:
        z.writestr('Payload/Test.app/Info.plist', plistlib.dumps(info, fmt=plistlib.FMT_BINARY))
        if exe:
            z.writestr('Payload/Test.app/Test', exe)
        z.writestr('Payload/Test.app/zh-Hans.lproj/\u6587.strings', b'"a" = "b";')
        for n, d in inside:
            z.writestr('Payload/Test.app/' + n, d)
        for n, d in root:
            z.writestr(n, d)
    p = os.path.join(TMP, 'test.ipa')
    with open(p, 'wb') as f:
        f.write(out.getvalue())
    return p


def refused(name, word, path):
    try:
        apps.Ipa(path)
        say(name, False, 'was taken')
    except card.Problem as e:
        say(name + ' refused', e.word == word, e.word)


def checks():
    plain = program()
    signed, how = macho.ready(plain, 'org.example.hd2test')
    say('unsigned gets the ad-hoc signature', how == 'signed' and macho.ready(signed, 'x') == (signed, 'kept'))
    a = apps.Ipa(ipa(signed))
    say('signed one stays byte for byte', a.files['Test'][0] == signed and a.signed == 0 and a.name == 'HD2 \u6d4b\u8bd5')
    two = fat(macho.ready(program(sub=6), 'x')[0], signed)
    say('armv7 of two is taken', macho.ready(two, 'x')[0][:len(signed)] == signed)
    say('armv6 alone is taken', macho.ready(program(sub=6), 'x')[0][8:12] == b'\6\0\0\0')
    say('cryptid 0 is taken', apps.Ipa(ipa(program(crypt=0))).ident == 'org.example.hd2test')
    refused('encrypted', 'app_crypt', ipa(program(crypt=1)))
    refused('App Store, protection taken off', 'app_crypt', ipa(signed, root=[('iTunesMetadata.plist', b'x')]))
    refused('App Store, SC_Info', 'app_crypt', ipa(signed, inside=[('SC_Info/Test.sinf', b'x')]))
    b = bytearray(signed)
    b[5000] ^= 1
    refused('changed after signing', 'app_changed', ipa(bytes(b)))
    cd = signed.index(b'\xfa\xde\x0c\x02')
    n = bytearray(signed)
    off = struct.unpack_from('>I', n, cd + 16)[0]
    size = struct.unpack_from('>I', n, cd + 28)[0]
    n[cd + 37] = 2
    for i in range(size):                       # SHA-256 cut to 20 bytes: right, but unknown to iOS 6
        end = min((i + 1) * 4096, struct.unpack_from('>I', n, cd + 32)[0])
        n[cd + off + 20 * i:cd + off + 20 * i + 20] = hashlib.sha256(n[i * 4096:end]).digest()[:20]
    refused('signature of a newer kind', 'app_sign', ipa(bytes(n)))
    refused('arm64 only', 'app_arch', ipa(b'\xcf\xfa\xed\xfe' + struct.pack('<II', 0x100000C, 0) + bytes(100)))
    refused('armv7s only', 'app_arch', ipa(program(sub=11)))
    refused('iOS 7 in Info.plist', 'app_ios', ipa(signed, MinimumOSVersion='7.0'))
    refused('iOS 8 in the program', 'app_ios', ipa(program(least=(8, 0))))
    refused('iPad only', 'app_ipad', ipa(signed, UIDeviceFamily=[2]))
    refused('Apple identifier', 'app_apple', ipa(signed, CFBundleIdentifier='com.apple.mobilesafari'))
    refused('no program', 'app_broken', ipa(None))
    refused('a way out of the folder', 'app_broken', ipa(signed, inside=[('../../x', b'x')]))
    p = os.path.join(TMP, 'test.ipa')
    with open(p, 'wb') as f:
        f.write(b'PK no zip')
    refused('no archive', 'app_broken', p)


def on_card(k):
    signed = macho.ready(program(), 'org.example.hd2test')[0]
    first = apps.look(k)[0]
    say('install', apps.install(k, ipa(signed)) == ('HD2 \u6d4b\u8bd5', '1.0', False))
    have = apps.look(k)[0]
    say('listed', [a[0] for a in have if a not in first] == ['org.example.hd2test'])
    with k.reading() as (_f, v):
        home, = [a[4] for a in apps.found(v) if a[0] == 'org.example.hd2test']
        top = home + '/Test.app'
        say('a folder of its own, all of it of the user mobile', home.startswith(apps.MINE + '/') and [r['name'] for r in v.listdir(home)] and
            all(v.perms(v.lookup(home + p))['uid'] == 501 for p in ('', '/Documents', '/Library/Caches', '/Library/Preferences', '/tmp', '/Test.app', '/Test.app/Test')))
        say('program read back, may run', v.read_file(top + '/Test') == signed and struct.unpack_from('>H', v.lookup(top + '/Test')['raw'], 42)[0] & 0o7777 == 0o755)
        say('list of apps is made again', not any(r['name'] == 'com.apple.mobile.installation.plist' for r in v.listdir(apps.CACHES)))
    say('newer one replaces it', apps.install(k, ipa(signed, CFBundleShortVersionString='1.1'))[1:] == ('1.1', True) and len(apps.look(k)[0]) == len(have))
    try:
        apps.remove(k, ['com.apple.mobilesafari'])
        say('Apple app', False)
    except card.Problem as e:
        say('Apple app cannot be removed', e.word == 'changed')
    apps.remove(k, ['org.example.hd2test'])
    say('removed', apps.look(k)[0] == first)
    k.undo(k.last())
    say('undo', len(apps.look(k)[0]) == len(have))
    apps.remove(k, ['org.example.hd2test'])
    apps.install(k, ipa(signed), place='system')
    say('one in the old place is moved', apps.install(k, ipa(signed))[2] is True)
    with k.reading() as (_f, v):
        say('and is there once', [a[4].startswith(apps.MINE + '/') for a in apps.found(v) if a[0] == 'org.example.hd2test'] == [True] and
            not any(r['name'] == 'Test.app' for r in v.listdir('/Applications')))


if __name__ == '__main__':
    sys.stdout.reconfigure(errors='replace')
    try:
        checks()
        if len(sys.argv) > 1:
            os.environ.setdefault('HD2_UNDO_DIR', sys.argv[1] + r'\undo')
            on_card(card.Card(sys.argv[1] + r'\ROOTFS.HFS'))
        print('ALL OK')
    finally:
        if os.path.exists(os.path.join(TMP, 'test.ipa')):
            os.remove(os.path.join(TMP, 'test.ipa'))
        os.rmdir(TMP)
