"""apply.py SRC-DIR [write | undo]   mobile network in the status bar and the start of leo-cell, into a source folder of leo-wifi-dhcp (for example
a new copy of hd2-settings\\b13\\d\\daemon-src). No third word = only look. Changes statusbar.c and helpers.c, adds leo_cellbar.h,
leo_cellbar_look.h, leo_cell_abi.h. The list of files of the build stays as it is. Undo puts exactly the old text back.
Without kern.leocell in the kernel the message for the status bar stays byte for byte the same, and leo-cell ends at once."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CELL = os.path.dirname(os.path.dirname(HERE))
NEW = {'leo_cellbar.h': HERE + r'\leo_cellbar.h', 'leo_cellbar_look.h': HERE + r'\leo_cellbar_look.h', 'leo_cell_abi.h': CELL + r'\leo_cell_abi.h'}
EDITS = [
    ('statusbar.c', '#include "runtime_abi.h"\nextern leo_u32 bootstrap_port', '#include "runtime_abi.h"\n#include "leo_cellbar.h"\n#include "leo_cellbar_look.h"\nextern leo_u32 bootstrap_port'),
    ('statusbar.c', 'static leo_u32 data[OVERRIDE_BYTES / 4];\n', 'static leo_u32 data[OVERRIDE_BYTES / 4], sent[OVERRIDE_BYTES / 4];\n'),
    ('statusbar.c', 'static leo_bool post(int bars)\n{\n\tleo_u32 port = 0;\n\tmemset(data, 0, sizeof data);\n',
     '/* makes the message. 0 = it is empty: the bar as SpringBoard has it */\nstatic int fill(int bars)\n{\n\tmemset(data, 0, sizeof data);\n'),
    ('statusbar.c', '\t\tdata[(0x1c + 0x5fc) / 4] = TYPE_WIFI;\n\t}\n',
     '\t\tdata[(0x1c + 0x5fc) / 4] = TYPE_WIFI;\n\t}\n\treturn (cell_look() && cell_bar(data, &cell, cell_says, bars, cell_language())) || bars;\n}\n\nstatic leo_bool post(void)\n{\n\tleo_u32 port = 0;\n'),
    ('statusbar.c', '\tstatic int shown, age;\n\tint bars = bars_now();\n\tif (bars == shown && (!bars || ++age < REPOST_TICKS)) return bars;\n\tif (post(bars)) { shown = bars; age = 0; }\n\treturn bars;\n',
     '\tstatic int age;\n\tint bars = bars_now(), something = fill(bars), same = 1;\n\tint online = bars ? bars : cell.have && cell.link == LEO_CELL_LINK_UP;      /* for the clock */\n'
     '\tfor (unsigned i = 0; i < sizeof data / sizeof *data; ++i) same &= data[i] == sent[i];\n\tif (same && (!something || ++age < REPOST_TICKS)) return online;\n'
     '\tif (post()) { (void)memcpy(sent, data, sizeof sent); age = 0; }\n\treturn online;\n'),
    ('statusbar.c', 'Returns 0 = Wi-Fi not connected. */', 'Returns 0 = neither Wi-Fi nor the mobile network is connected. */'),
    ('helpers.c', '\t{ "/usr/sbin/leo-music", 60, 0, 0 },\n', '\t{ "/usr/sbin/leo-music", 60, 0, 0 },\n\t{ "/usr/sbin/leo-cell", 15, 0, 0 },              /* the mobile connection; ends at once without it in the kernel */\n'),
]


def change(texts, undo):
    bad = 0
    for name, old, new in reversed(EDITS) if undo else EDITS:
        t = texts[name]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', name, t.count(a), repr(old[:80]))
            bad = 1
            continue
        texts[name] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    if not args or args[1:] not in ([], ['write'], ['undo']):
        sys.exit(__doc__)
    src, undo = os.path.abspath(args[0]) + '\\', args[1:] == ['undo']
    there = [n for n in NEW if os.path.exists(src + n)]
    if undo and len(there) != len(NEW) or not undo and there:
        sys.exit('NOTHING WRITTEN: in the folder are ' + (', '.join(there) or 'none') + ' of the new files')
    texts = change({n: open(src + n, 'rb').read() for n in ('statusbar.c', 'helpers.c')}, undo)
    print('all places found')
    if not args[1:]:
        return
    for n, t in texts.items():
        with open(src + n, 'wb') as f:
            f.write(t)
    for n, s in NEW.items():
        if undo:
            os.remove(src + n)
        else:
            with open(s, 'rb') as f, open(src + n, 'wb') as g:
                g.write(f.read())
    print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
