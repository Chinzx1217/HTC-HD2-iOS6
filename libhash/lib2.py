"""lib2.py [write | undo]     a second path for SpringBoard's library, /usr/lib/leo-search2.dylib (no word = look only). After libhash.py write.
The kernel takes it only when its hash stands in one of the two places of libhash.py; missing, wrong or ended three times within a minute:
the old /usr/lib/leo-search.dylib as before. The old file and the sealed pages in HD2DATA.BIN are not touched.
leo_search_new=0 in the boot words: never the second path."""
import os
import sys
X = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + r'\xnu-hd2\xnu'
SEAL, EXEC = X + r'\security\leo_photos_integrity.c', X + r'\bsd\kern\kern_exec.c'
EDITS = [
    (SEAL, 'LEO_SEAL_COUNT=LEO_SWITCHES+1,', 'LEO_SEARCH_NEW=LEO_SWITCHES+1,LEO_SEAL_COUNT=LEO_SEARCH_NEW+1,'),
    (SEAL, ' ,{LEO_SWITCHES_FILE,0,0,0,0,0}\n', ' ,{LEO_SWITCHES_FILE,0,0,0,0,0}\n'
     ' ,{"/usr/lib/leo-search2.dylib",0,0,0,0,0} /* a later one, known only by leo_lib_places; it may be missing or wrong */\n'),
    (SEAL, 'int leo_photos_switches_verified(void);\n', 'int leo_photos_search_new_verified(void);\nint leo_photos_search_new_verified(void)\n'
     '{return leo_seals[LEO_SEARCH_NEW].verified&&leo_photos_integrity_ready()==1;}\nint leo_photos_switches_verified(void);\n'),
    (SEAL, '  else if(i==LEO_SWITCHES){expected=leo_switches_sha256;', '  else if(i==LEO_SEARCH_NEW){expected=leo_search4_sha256;exact=LEO_SEARCH4_BYTES;}\n'
     '  else if(i==LEO_SWITCHES){expected=leo_switches_sha256;'),
    (SEAL, '  if(i==LEO_SEARCH){unsigned n;', '  if(i==LEO_SEARCH||i==LEO_SEARCH_NEW){unsigned n;'),
    (EXEC, 'extern int leo_photos_search_verified(void);\n', '''extern int leo_photos_search_verified(void);
extern int leo_photos_search_new_verified(void);
/* The later library under its own path goes first. It is off until the next boot after three early ends, then the old one follows. */
static int leo_search_new = -1;
static int
leo_search_is_new(void)
{
	if (leo_search_new < 0) {
		int on = 1;
		(void)PE_parse_boot_argn("leo_search_new", &on, sizeof(on));
		leo_search_new = on == 1;
	}
	return leo_search_new == 1 && leo_photos_search_new_verified();
}
'''),
    (EXEC, 'if (leo_search != 1 || !leo_photos_search_verified() ||', 'if (leo_search != 1 || (!leo_search_is_new() && !leo_photos_search_verified()) ||'),
    (EXEC, '''	else if (++leo_search_crashes >= 3)
		leo_search = 0;
''', '''	else if (++leo_search_crashes >= 3) {
		if (leo_search_is_new()) {
			leo_search_new = 0;
			leo_search_crashes = 0;
			printf("leo-search: leo-search2.dylib off until the next boot, the old library follows\\n");
		} else
			leo_search = 0;
	}
'''),
    (EXEC, '''leo-search.dylib:/usr/lib/leo-switches.dylib";
''', '''leo-search.dylib:/usr/lib/leo-switches.dylib",
		    leo_new_env[] = "DYLD_INSERT_LIBRARIES=/usr/lib/leo-search2.dylib",
		    leo_new_board_env[] = "DYLD_INSERT_LIBRARIES=/usr/lib/leo-search2.dylib:/usr/lib/leo-switches.dylib";
'''),
    (EXEC, '''			error = exec_add_user_string(imgp, !leo_board_switches ? CAST_USER_ADDR_T(leo_search_env) :
			    leo_board_search ? CAST_USER_ADDR_T(leo_board_env) : CAST_USER_ADDR_T(leo_switches_env), UIO_SYSSPACE, TRUE);
''', '''			int leo_new = leo_board_search && leo_search_is_new();
			const char *leo_env = !leo_board_search ? leo_switches_env : leo_board_switches ?
			    (leo_new ? leo_new_board_env : leo_board_env) : (leo_new ? leo_new_env : leo_search_env);

			if (leo_board_search)
				printf("leo-search: SpringBoard starts with %s\\n", leo_new ? "leo-search2.dylib" : "leo-search.dylib");
			error = exec_add_user_string(imgp, CAST_USER_ADDR_T(leo_env), UIO_SYSSPACE, TRUE);
'''),
]


def main(a):
    if a not in ([], ['write'], ['undo']):
        sys.exit(__doc__)
    undo = a == ['undo']
    raw = {f: open(f, 'rb').read() for f in (SEAL, EXEC)}
    text = {f: b.decode('latin1').replace('\r\n', '\n') for f, b in raw.items()}
    for f, old, new in reversed(EDITS) if undo else EDITS:
        x, y = (new, old) if undo else (old, new)
        if text[f].count(x) != 1:
            sys.exit('NOTHING WRITTEN: %s, found %d times: %.70r' % (os.path.basename(f), text[f].count(x), x))
        text[f] = text[f].replace(x, y)
    print('all %d places found' % len(EDITS))
    if a:
        for f, t in text.items():
            open(f, 'wb').write((t.replace('\n', '\r\n') if b'\r\n' in raw[f] else t).encode('latin1'))
        print('UNDONE' if undo else 'WRITTEN')


main(sys.argv[1:])
