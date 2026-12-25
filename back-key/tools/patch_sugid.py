"""patch_sugid.py [go]   NEXT STEP of the back key; not applied, compiled or booted as of 2026-12-23 22:50.
Take out\\BUILD.lock before "go". Without "go" it only checks that every place is found once.

Apple's Sandbox marks each app P_SUGID at exec, so dyld drops DYLD_INSERT_LIBRARIES (seen in memory: the
kernel had added the string, dyld removed its pointer). Here issetugid() alone answers 0 for a program that
the kernel itself started with leo-back.dylib. P_SUGID stays set, so ptrace and proc_info protect it as
before. A program that already comes with any DYLD_ variable never gets the library or this answer."""
import os
import sys

K = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))) + r'\xnu-hd2\xnu\bsd\kern'
EDITS = [
    (K + r'\kern_exec.c', [
        ('		if (!strncmp(s, LEO_BACK_VAR, sizeof(LEO_BACK_VAR) - 1))\n			return 0;\n',
         '		if (!strncmp(s, "DYLD_", 5))\n			return 0;\n'),
        ('	if (leo_photos_runtime_candidate(imgp->ip_vp)', '''	/* never setuid or setgid programs, nor the helpers and daemons that live in /Applications */
	if (imgp->ip_origvattr->va_mode & (VSUID | VSGID))
		return 0;
	if (path[1] == 'A') {
		size_t n = 0;

		for (s = path + 14; s[n] && s[n] != '/'; n++)
			;
		/* only /Applications/NAME.app/NAME */
		if (n < 5 || strncmp(s + n - 4, ".app/", 5) || strncmp(s + n + 1, s, n - 4) || s[n + 1 + n - 4] ||
		    !strncmp(s, "kbd.app/", 8) || !strncmp(s, "quicklookd.app/", 15))
			return 0;
	}
	if (leo_photos_runtime_candidate(imgp->ip_vp)'''),
        ('/* From proc_exit(). One early death', '''/* For issetugid(): did the kernel start this program with the library? */
int leo_back_owns(pid_t pid);
int
leo_back_owns(pid_t pid)
{
	unsigned i;

	if (leo_back_key == 1)
		for (i = 0; i < LEO_BACK_SLOTS; i++)
			if (leo_back_run[i].pid == pid)
				return 1;
	return 0;
}

/* Every exec forgets what the same pid ran before. */
static void
leo_back_forget(pid_t pid)
{
	unsigned i;

	for (i = 0; i < LEO_BACK_SLOTS; i++)
		if (leo_back_run[i].pid == pid)
			leo_back_run[i].pid = 0;
}

/* From proc_exit(). One early death'''),
        ('	if (leo_back_wanted(imgp)) {\n',
         '	leo_back_forget(vfs_context_proc(imgp->ip_vfs_context)->p_pid);\n	if (leo_back_wanted(imgp)) {\n'),
    ]),
    (K + r'\kern_prot.c', [
        ('	*retval = (p->p_flag & P_SUGID) ? 1 : 0;\n', '''	*retval = (p->p_flag & P_SUGID) ? 1 : 0;
#if defined(BOARD_CONFIG_QSD8250_LEO)
	{
		extern int leo_back_owns(pid_t pid);	/* kern_exec.c, leo_back_key=1 only */
		if (*retval && leo_back_owns(p->p_pid))
			*retval = 0;
	}
#endif
'''),
    ]),
]
for path, edits in EDITS:
    raw = open(path, 'rb').read()
    crlf = b'\r\n' in raw
    s = raw.decode('utf-8').replace('\r\n', '\n')
    for old, new in edits:
        assert s.count(old) == 1, (path, s.count(old), old[:60])
        s = s.replace(old, new)
    if 'go' in sys.argv[1:]:
        open(path, 'wb').write((s.replace('\n', '\r\n') if crlf else s).encode('utf-8'))
    print('applied' if 'go' in sys.argv[1:] else 'ok', path)
