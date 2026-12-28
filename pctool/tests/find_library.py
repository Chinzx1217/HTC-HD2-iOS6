"""which emulator cards hold a photo library? Only reads."""
import glob
import sys

sys.dont_write_bytecode = True
import peek  # noqa: E402

for c in sorted(glob.glob(peek.W + r'\**\*.qcow2', recursive=True)):
    try:
        f, v = peek.volume(c)
    except (Exception, SystemExit) as e:
        print('??', c[len(peek.W):], str(e)[:80])
        continue
    names = {}
    for d in ('DCIM', 'PhotoData'):
        try:
            names[d] = [r['name'] for r in v.listdir('/private/var/mobile/Media/' + d)]
        except Exception as e:
            names[d] = str(e)
    if type(f).__name__ == 'View' or any(names.values()):
        print(type(f).__name__, c[len(peek.W):], names)
