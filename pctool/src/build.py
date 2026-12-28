"""build.py    HD2-Songs.exe into the current folder. Run it with a Python that has PyInstaller and Pillow, from a copy of these sources in a
folder whose path tells nothing, for example C:\\build. Afterwards every part of the exe is unpacked in memory and searched for words of this PC."""
import getpass
import hashlib
import io
import os
import re
import socket
import subprocess
import sys
import zipfile

from PyInstaller.archive.readers import CArchiveReader, ZlibArchiveReader  # noqa: F401

NAME, NUMBER, TEXT = 'HD2-Songs', (2026, 12, 28, 0), '2026.12.28'
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = ('ssl _ssl _socket asyncio multiprocessing http unittest pydoc doctest _decimal curses setuptools pip test idlelib turtle _overlapped _wmi numpy '
       'PIL.ImageQt PIL.ImageTk PIL.ImageShow PIL.ImageGrab PIL._avif PIL._imagingft PIL._imagingcms PIL._imagingtk').split()
USED = ('PIL.JpegImagePlugin PIL.PngImagePlugin PIL.GifImagePlugin PIL.BmpImagePlugin PIL.TiffImagePlugin PIL.WebPImagePlugin PIL.MpoImagePlugin').split()

if __name__ == '__main__':
    with open(HERE + '\\version.txt', 'w', encoding='utf-8') as f:
        f.write('''VSVersionInfo(ffi=FixedFileInfo(filevers=%r, prodvers=%r, mask=0x3f, flags=0, OS=0x40004, fileType=1, subtype=0, date=(0, 0)),
kids=[StringFileInfo([StringTable('040904B0', [StringStruct('FileDescription', 'HD2 Songs'), StringStruct('FileVersion', '%s'),
StringStruct('InternalName', 'HD2-Songs'), StringStruct('OriginalFilename', 'HD2-Songs.exe'), StringStruct('ProductName', 'HD2 Songs'),
StringStruct('ProductVersion', '%s')])]), VarFileInfo([VarStruct('Translation', [0x409, 1200])])])''' % (NUMBER, NUMBER, TEXT, TEXT))
    words = [sys.executable, '-m', 'PyInstaller', '--onefile', '--windowed', '--noconfirm', '--clean', '--noupx', '--log-level', 'WARN', '--icon', 'NONE',
             '--name', NAME, '--version-file', HERE + '\\version.txt', '--distpath', '.', '--workpath', 'work', '--specpath', 'work\\spec']
    for m in OUT:
        words += ['--exclude-module', m]
    for m in USED:
        words += ['--hidden-import', m]
    subprocess.run(words + ['app.py'], check=True, cwd=HERE)
    exe = HERE + '\\' + NAME + '.exe'
    parts = {}
    with open(exe, 'rb') as f:
        parts['exe'] = f.read()
    a = CArchiveReader(exe)
    for n in a.toc:
        parts[n] = a.extract(n) or b''
        if n.endswith('.pyz'):
            z = a.open_embedded_archive(n)
            for m in z.toc:
                parts[n + '/' + m] = z.extract(m, raw=True) or b''
        elif n.endswith('.zip'):
            z = zipfile.ZipFile(io.BytesIO(parts[n]))
            for m in z.namelist():
                parts[n + '/' + m] = z.read(m)
    bad = {re.escape(w) for w in (getpass.getuser(), socket.gethostname(), os.environ.get('COMPUTERNAME', ''), 'Ai Project', 'HTC-HD2-iOS6-FINAL', 'hd2b', 'scratchpad') if len(w) > 2 and w.lower() not in ('user', 'admin')}   # words that Tcl's own files have too
    # a user folder in any path, and the bare words with nothing like a letter around them
    look = re.compile(rb'(?i)[a-z]:[\\/]+users[\\/]+[^\\/\0"\' ]+|appdata[\\/]+local[\\/]+programs|(?<![A-Za-z_])(?:' + '|'.join(sorted(bad)).encode() + rb')(?![A-Za-z_])')
    found = 0
    for n, d in parts.items():
        for text in (d, d[::2] if n == 'exe' or n.endswith(('.dll', '.pyd')) else b'', d[1::2] if n == 'exe' else b''):
            for m in look.finditer(text):
                found += 1
                if found < 40:
                    print('  ', n, m.group()[:80], text[max(m.start() - 20, 0):m.end() + 20])
    print('%d parts searched, %d finds' % (len(parts), found))
    print(', '.join(sorted(n for n in a.toc if n.lower().endswith(('.dll', '.pyd', '.exe')))))
    print(NAME + '.exe', len(parts['exe']), 'bytes, SHA-256', hashlib.sha256(parts['exe']).hexdigest().upper())
