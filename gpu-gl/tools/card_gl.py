"""card_gl.py TARGET [--phone SHA256] [--write]   TARGET as for back-key\\tools\\card_back.py, whose checked file writer is used.
Adds the engine as /usr/lib/leo-gl. (Not as OpenGLES.framework/GLEngine.bundle/GLEngine: dyld takes Apple's from the shared cache.)
  --phone SHA256   out\\ios\\GLEngine-PHONE-AFTER-CLEAN-TRACE, and only if it has this hash. It offers itself to backboardd.
                   Not before "gl_emu.py test" was clean with a GLEngine-test of the same hash
  without          out\\ios\\GLEngine, which still refuses backboardd (COVERAGE_COMPLETE 0)
Nothing loads it at boot: only after "gpu ios on" the kernel names it in DYLD_INSERT_LIBRARIES (kernel/IOS6LeoGLSwitch.cpp).
Without --write everything is only planned and checked. --remove takes it out again; HD2_UNDO=FILE keeps the old bytes."""
import hashlib
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.dont_write_bytecode = True
if len(sys.argv) < 2:
    sys.exit(__doc__)
engine = r'\gpu-gl\out\ios\GLEngine'
if '--phone' in sys.argv:
    at = sys.argv.index('--phone')
    wanted = sys.argv[at + 1].lower()
    del sys.argv[at:at + 2]
    engine += '-PHONE-AFTER-CLEAN-TRACE'
    there = hashlib.sha256(open(W + engine, 'rb').read()).hexdigest()
    if there != wanted:
        sys.exit('not the tested file: it has ' + there)
    print('GLEngine for the phone', there)
path = os.path.join(W, 'back-key', 'tools', 'card_back.py')
text = open(path, encoding='utf-8').read()
for old, new in (
        ("FOLDER, NAME, MODEL = '/usr/lib', 'leo-back.dylib', 'dyld'",
         "FOLDER, NAME, MODEL = '/usr/lib', 'leo-gl', 'dyld'"),
        (r"open(W + r'\back-key\out\leo-back.dylib', 'rb')", "open(W + r'%s', 'rb')" % engine)):
    assert text.count(old) == 1, 'card_back.py has changed: ' + old
    text = text.replace(old, new)
exec(compile(text, path, 'exec'), {'__file__': path, '__name__': '__main__'})
