"""card.py test IMAGE SCRATCH-DIR [C]        common\\test\\test_card.py for the bundle of common2, also over the page 3638F160
card.py take DIR [SOURCE.qcow2]           \\ common\\test\\emu_card.py with common2\\card_page.py
card.py card OUT.qcow2 [SOURCE.qcow2 [loc]]   /"""
import os
import sys

sys.dont_write_bytecode = True
C2 = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
C = os.path.dirname(C2) + r'\common'
word = sys.argv[1]
tool = C + r'\test' + '\\' + ('test_card.py' if word == 'test' else 'emu_card.py')
with open(tool, encoding='utf-8') as f:
    text = f.read()
changes = [("C = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))", "C = %r" % C2)]
if word == 'test':
    changes.append(("PAGES = [", "PAGES = [W + r'\\hd2-settings\\common', "))
    changes.append(('files(PAGES[2])', 'files(PAGES[3])'))
    del sys.argv[1]
if word == 'card' and sys.argv[-1] == 'loc':          # first gps\keys\card_gps.py: the library, without which the row Wi-Fi Location is hidden
    del sys.argv[-1]
    changes.append(("    for words in ([], ['--write'], []):", "    assert not T.run(W + r'\\gps\\keys\\card_gps.py', W + r'\\weather\\place\\emu\\ROOTFS.HFS', ['--write'])\n"
                    "    for words in ([], ['--write'], []):"))
for a, b in changes:
    assert text.count(a) == 1, a
    text = text.replace(a, b)
exec(compile(text, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
