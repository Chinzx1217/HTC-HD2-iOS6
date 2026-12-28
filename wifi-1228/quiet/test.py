"""test.py   the rule and the patched leo_wifi_sdio.c on the PC (small, one file). The tree is only read. Used by night\\test.py too: run(folder, text)."""
import importlib.util
import os
import subprocess
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
G = r'E:\Tools\msys64\usr\bin'


def load(folder):
    spec = importlib.util.spec_from_file_location('ap', folder + r'\apply.py')
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def run(folder, text):
    made, exe, hdr = folder + r'\patched.c', folder + r'\t.exe', folder + r'\leo_wifi_sdio.h'
    tree = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
    try:
        for f, t in text.items():
            name = {'leo_wifi_sdio.c': made, 'leo_wifi_sdio.h': hdr}.get(os.path.basename(f))
            if name:
                open(name, 'wb').write(t)
        env = dict(os.environ, PATH=G + os.pathsep + os.environ['PATH'])
        subprocess.run([G + r'\gcc.exe', '-O1', '-w', '-Werror=implicit-function-declaration', '-I.', '-I', tree.replace('\\', '/'), 'test.c', '-o', 't.exe'],
                       env=env, cwd=folder, check=True, creationflags=0x40)
        return subprocess.run([exe], env=env, creationflags=0x40).returncode
    finally:
        for p in (made, exe, hdr):
            if os.path.exists(p):
                os.remove(p)


if __name__ == '__main__':
    sys.argv = ['apply.py']
    sys.exit(run(H, load(H).build(False)))
