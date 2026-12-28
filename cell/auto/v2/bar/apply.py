"""apply.py SRC-DIR [write | undo]   like cell\\ios\\bar\\apply.py (its places in statusbar.c and helpers.c), with leo_cellbar.h and leo_cellbar_look.h of
this folder: the bar never says "Searching" for ever, and says something also without kern.leocell. Contains the words of cell\\bars\\apply.py."""
import os
import sys
import types
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
CELL = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
tool = CELL + r'\ios\bar\apply.py'
with open(tool, encoding='utf-8') as f:
    text = f.read()
a = "('statusbar.c', 'helpers.c')}, undo)"
assert text.count(a) == 1
old = types.ModuleType('old_bar')
old.__file__ = tool
exec(compile(text.replace(a, "('statusbar.c', 'helpers.c', 'switches.c')}, undo)"), tool, 'exec'), old.__dict__)
old.NEW['leo_cellbar.h'] = HERE + r'\leo_cellbar.h'
old.NEW['leo_cellbar_look.h'] = HERE + r'\leo_cellbar_look.h'
A = 'return (cell_look() && cell_bar(data, &cell, cell_says, bars, cell_language())) || bars;'
assert sum(e[2].count(A) for e in old.EDITS) == 1
old.EDITS = [(n, a, b.replace(A, 'return cell_fill(data, bars) || bars;')) for n, a, b in old.EDITS]
# switches.c: Faster Picture is wished but the display does not do it (seen on the phone 28 Dec, cause not known): asked for again once a minute, and
# every change of it leaves a line in the log. The settings file may be longer than 4096 bytes.
old.EDITS += [
    ('switches.c', 'enum { FILE_MAX = 4096 };', 'enum { FILE_MAX = 32768 };'),
    ('switches.c', 'enum { AGAIN = 30, RADIO_REST = 10,', 'extern void syslog(int, const char *, ...);\nenum { AGAIN = 30, RADIO_REST = 10, PICTURE_REST = 60, PICTURE_LINES = 10,'),
    ('switches.c', '\ttell();\n\t(void)set_test(LEO_T_BEGUN, 1);\n',
     '\tsyslog(5, "leo-switches: start: Faster Picture wished=%u can=%d gpu=%u", level_of(LEO_T_PICTURE), can(LEO_T_PICTURE), gpu);\n'
     '\ttell();\n\t(void)set_test(LEO_T_BEGUN, 1);\n'),
    ('switches.c', '\trec.level[key] = (unsigned char)level;\n\trec.chosen |= 1u << key;\n\tnote &=',
     '\tif (key == LEO_T_PICTURE) syslog(5, "leo-switches: Faster Picture to %u, asked in the page as number %u", level, rec.seen);\n'
     '\trec.level[key] = (unsigned char)level;\n\trec.chosen |= 1u << key;\n\tnote &='),
    ('switches.c', '/* once a second; last = the system is going down in good order */\n', '''/* 1 = the display really shows this way now. spare[1] of kernels from B25: bits 0-1 the mode, 0x100 = the field is there; before, the bit in on is the truth */
static int picture_runs(void) { return gl.spare[1] & 0x100 ? (gl.spare[1] & 3) != 0 : (int)(gl.on >> LEO_HD2_PICTURE & 1); }
static void picture_again(void)
{
	static int rest = PICTURE_REST, lines;
	if (picture_runs() || (gl.spare[0] >> LEO_HD2_PICTURE & 1) || !can(LEO_T_PICTURE) || gl.note != LEO_NOTE_STARTED || !level_of(LEO_T_PICTURE)) { rest = PICTURE_REST; return; }
	if (--rest > 0) return;
	rest = PICTURE_REST;
	int bad = set(LEO_T_PICTURE, 1);
	if (lines < PICTURE_LINES) { ++lines; syslog(5, "leo-switches: Faster Picture was wished but not in use, asked for again, result %d", bad); }
}

/* once a second; last = the system is going down in good order */
'''),
    ('switches.c', '\tfollow();\n\tchecks();\n', '\tfollow();\n\tpicture_again();\n\tchecks();\n'),
]
if __name__ == '__main__':
    old.main()
