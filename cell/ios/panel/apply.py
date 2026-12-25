"""apply.py PAGE-DIR [write | undo]   the page "Mobile Data" into a source folder of HD2Settings.bundle (a copy of
hd2-settings\\check\\made\\panel, or of b11\\made\\panel). No third word = only look. Changes HD2SettingsController.m and texts.py, adds
HD2CellPage.inc, hd2s_cell.c, hd2s_cell.h, cell_texts.py, leo_cell_abi.h. Undo puts exactly the old text back.
The build has to know hd2s_cell.c and the texts in HD2CellPage.inc: see build.py. Without kern.leocell the row is not shown."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CELL = os.path.dirname(os.path.dirname(HERE))
NEW = {n: HERE + '\\' + n for n in ('HD2CellPage.inc', 'hd2s_cell.c', 'hd2s_cell.h', 'cell_texts.py')}
NEW['leo_cell_abi.h'] = CELL + r'\leo_cell_abi.h'
M, HEAD, GPS = 'HD2SettingsController.m', '/* ================ HTC HD2 ================ */\n', '\tif (_hd2HasGps) {\n'
EDITS = [
    (M, HEAD, '#include "HD2CellPage.inc"\n' + HEAD),
    (M, GPS, '''	struct leo_cell_state mobile;
	if (AskCell(&mobile)) {
		[list addObject:[self hd2Group:nil footer:nil]];
		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"CELL_TITLE"] target:self set:NULL get:NULL detail:[HD2CellController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	}
''' + GPS),
    ('texts.py', "LANGUAGES = ('English', ", "from cell_texts import CELL  # noqa: E402\nassert not set(CELL) & set(NEW)\nNEW.update(CELL)\nLANGUAGES = ('English', "),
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
    texts = change({n: open(src + n, 'rb').read() for n in (M, 'texts.py')}, undo)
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
