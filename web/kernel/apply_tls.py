"""apply_tls.py [write [my-lock] | undo [my-lock]] [--tree DIR]   the kernel's part of leo-tls.dylib. Without a word: check only.
  bsd\\kern\\kern_exec.c      boot argument leo_tls (default 0 = nothing changes): 1 = Safari, 2 = every app the back key's library goes into,
                            starts with /usr/lib/leo-tls.dylib. Works with and without leo_back_key. Without the file nothing is added.
                            Three crashes of one app in a row within 10 s of its start: that app goes without it until the next boot;
                            these crashes are not counted against the back key's library.
Refuses while out\\BUILD.lock exists (`my-lock` = it is yours) and when any place is not exactly as expected."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

TLS = r'''/*
 * leo_tls=1 (default 0): Safari starts with leo-tls.dylib, which gives CFNetwork TLS 1.3 and the AES-GCM and
 * ChaCha20 ciphers of TLS 1.2 (work/web). leo_tls=2: all apps. Certificates are judged by iOS as before.
 */
#define LEO_TLS_FILE "/usr/lib/leo-tls.dylib"
#define LEO_TLS_APP "/Applications/MobileSafari.app/MobileSafari"
#define LEO_TLS_SLOTS 8
static int leo_tls = -1;
static struct { pid_t pid; long started; char name[LEO_BACK_NAME]; } leo_tls_run[LEO_TLS_SLOTS];
static struct { char name[LEO_BACK_NAME]; unsigned deaths; } leo_tls_bad[LEO_TLS_SLOTS];
static unsigned leo_tls_next, leo_tls_bad_next;

static int
leo_tls_find(const char *name)
{
	int i;

	for (i = 0; i < LEO_TLS_SLOTS; i++)
		if (leo_tls_bad[i].deaths && !strncmp(leo_tls_bad[i].name, name, LEO_BACK_NAME))
			return i;
	return -1;
}

static int
leo_tls_wanted(struct image_params *imgp)
{
	const char *path = imgp->ip_strings;
	char name[LEO_BACK_NAME];
	int bad;

	if (leo_tls < 0) {
		int on = 0;
		(void)PE_parse_boot_argn("leo_tls", &on, sizeof(on));
		leo_tls = on == 1 || on == 2 ? on : 0;
	}
	if (!leo_tls || (imgp->ip_flags & (IMGPF_INTERPRET | IMGPF_IS_64BIT)) ||
	    (leo_tls == 1 && strncmp(path, LEO_TLS_APP, sizeof(LEO_TLS_APP))))
		return 0;
	leo_back_name(path, name);
	bad = leo_tls_find(name);
	if (bad >= 0 && leo_tls_bad[bad].deaths >= 3U)
		return 0;
	return leo_app_takes(imgp, LEO_TLS_FILE);
}

static void
leo_tls_started(pid_t pid, const char *path)
{
	struct timeval now;
	unsigned i = leo_tls_next++ % LEO_TLS_SLOTS;

	microuptime(&now);
	leo_tls_run[i].started = now.tv_sec;
	leo_back_name(path, leo_tls_run[i].name);
	leo_tls_run[i].pid = pid;
}

static int
leo_tls_owns(pid_t pid)
{
	unsigned i;

	for (i = 0; pid && i < LEO_TLS_SLOTS; i++)
		if (leo_tls_run[i].pid == pid)
			return 1;
	return 0;
}

static void
leo_tls_forget(pid_t pid)
{
	unsigned i;

	for (i = 0; i < LEO_TLS_SLOTS; i++)
		if (leo_tls_run[i].pid == pid)
			leo_tls_run[i].pid = 0;
}

/* 1: an early crash with this library; it is not held against the back key's */
static int
leo_tls_exit(pid_t pid, int status)
{
	struct timeval now;
	unsigned i, mine;
	int bad, sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
	long age;

	for (mine = 0; mine < LEO_TLS_SLOTS; mine++)
		if (pid && leo_tls_run[mine].pid == pid)
			break;
	if (mine == LEO_TLS_SLOTS)
		return 0;
	leo_tls_run[mine].pid = 0;
	microuptime(&now);
	age = now.tv_sec - leo_tls_run[mine].started;
	bad = leo_tls_find(leo_tls_run[mine].name);
	if (age > 10) {
		if (bad >= 0)
			leo_tls_bad[bad].deaths = 0;
		return 0;
	}
	if (sig != SIGSEGV && sig != SIGBUS && sig != SIGILL && sig != SIGTRAP && sig != SIGABRT && sig != SIGSYS)
		return 0;
	if (bad < 0) {
		for (i = 0; i < LEO_TLS_SLOTS && leo_tls_bad[i].deaths; i++)
			;
		bad = (int)(i < LEO_TLS_SLOTS ? i : leo_tls_bad_next++ % LEO_TLS_SLOTS);
		leo_tls_bad[bad].deaths = 0;
		(void)strlcpy(leo_tls_bad[bad].name, leo_tls_run[mine].name, LEO_BACK_NAME);
	}
	leo_tls_bad[bad].deaths++;
	printf("leo-tls: %s, pid %d, died after %ld s, signal %d; early crashes in a row %u; library %s\n", leo_tls_bad[bad].name, pid, age, sig,
	    leo_tls_bad[bad].deaths, leo_tls_bad[bad].deaths < 3U ? "stays on" : "left out for this app until the next boot");
	return 1;
}

'''
# leo_back_wanted() is cut in two; the second half serves both libraries
EDITS = {
    r'\bsd\kern\kern_exec.c': [
        ('static int\nleo_back_wanted(struct image_params *imgp)\n{\n\tconst char *path = imgp->ip_strings, *s;\n\tchar name[LEO_BACK_NAME];\n\tint bad;\n\tvnode_t vp = NULLVP;\n\n'
         '\tif (leo_back_key < 0) {\n',
         'static int leo_app_takes(struct image_params *imgp, const char *file);\n\n'
         'static int\nleo_back_wanted(struct image_params *imgp)\n{\n\tconst char *path = imgp->ip_strings;\n\tchar name[LEO_BACK_NAME];\n\tint bad;\n\n'
         '\tif (leo_back_key < 0) {\n'),
        ('\tif (bad >= 0 && leo_back_bad[bad].deaths >= 3U)\n\t\treturn 0;\n\t/* never setuid',
         '\tif (bad >= 0 && leo_back_bad[bad].deaths >= 3U)\n\t\treturn 0;\n\treturn leo_app_takes(imgp, LEO_BACK_FILE);\n}\n\n'
         '/* may this program start with our library FILE? */\nstatic int\nleo_app_takes(struct image_params *imgp, const char *file)\n{\n'
         '\tconst char *path = imgp->ip_strings, *s;\n\tvnode_t vp = NULLVP;\n\n'
         '\tif (strncmp(path, "/Applications/", 14) && strncmp(path, "/var/mobile/Applications/", 25) &&\n'
         '\t    strncmp(path, "/private/var/mobile/Applications/", 33))\n\t\treturn 0;\n\t/* never setuid'),
        ('\tif (vnode_lookup(LEO_BACK_FILE, 0, &vp, imgp->ip_vfs_context))\n', '\tif (vnode_lookup(file, 0, &vp, imgp->ip_vfs_context))\n'),
        ('/* For issetugid(): did the kernel start this program with the library? */\n',
         TLS + '/* For issetugid(): did the kernel start this program with the library? */\n'),
        ('\tif ((leo_search_pid && pid == leo_search_pid) || ', '\tif (leo_tls_owns(pid) || (leo_search_pid && pid == leo_search_pid) || '),
        ('leo_back_forget(pid_t pid)\n{\n\tunsigned i;\n\n', 'leo_back_forget(pid_t pid)\n{\n\tunsigned i;\n\n\tleo_tls_forget(pid);\n'),
        ('\tint sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;\n\tlong age;\n\n\tleo_board_exit(pid, status);\n',
         '\tint sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0, tls = leo_tls_exit(pid, status);\n\tlong age;\n\n\tleo_board_exit(pid, status);\n'),
        ('\tif (age > 20 || (sig != SIGSEGV && sig != SIGBUS && sig != SIGILL && sig != SIGTRAP && sig != SIGABRT && sig != SIGSYS))\n\t\treturn;\n\tif (bad < 0) {\n',
         '\tif (tls || age > 20 || (sig != SIGSEGV && sig != SIGBUS && sig != SIGILL && sig != SIGTRAP && sig != SIGABRT && sig != SIGSYS))\n\t\treturn;\n\tif (bad < 0) {\n'),
        ('\t} else if (leo_back_wanted(imgp)) {\n\t\tstatic const char leo_back_env[] = LEO_BACK_VAR LEO_BACK_FILE;\n'
         '\t\terror = exec_add_user_string(imgp, CAST_USER_ADDR_T(leo_back_env), UIO_SYSSPACE, TRUE);\n'
         '\t\tif (error)\n\t\t\tgoto bad;\n\t\timgp->ip_argspace -= new_ptr_size;\n\t\timgp->ip_envc++;\n'
         '\t\tleo_back_started(vfs_context_proc(imgp->ip_vfs_context)->p_pid, imgp->ip_strings);\n\t}\n',
         '\t} else {\n\t\tstatic const char leo_back_env[] = LEO_BACK_VAR LEO_BACK_FILE, leo_tls_env[] = LEO_BACK_VAR LEO_TLS_FILE,\n'
         '\t\t    leo_tls_back_env[] = LEO_BACK_VAR LEO_TLS_FILE ":" LEO_BACK_FILE;\n'
         '\t\tint leo_with_back = leo_back_wanted(imgp), leo_with_tls = leo_tls_wanted(imgp);\n\n'
         '\t\tif (leo_with_back || leo_with_tls) {\n'
         '\t\t\terror = exec_add_user_string(imgp, !leo_with_tls ? CAST_USER_ADDR_T(leo_back_env) : leo_with_back ?\n'
         '\t\t\t    CAST_USER_ADDR_T(leo_tls_back_env) : CAST_USER_ADDR_T(leo_tls_env), UIO_SYSSPACE, TRUE);\n'
         '\t\t\tif (error)\n\t\t\t\tgoto bad;\n\t\t\timgp->ip_argspace -= new_ptr_size;\n\t\t\timgp->ip_envc++;\n'
         '\t\t\tif (leo_with_back)\n\t\t\t\tleo_back_started(vfs_context_proc(imgp->ip_vfs_context)->p_pid, imgp->ip_strings);\n'
         '\t\t\tif (leo_with_tls)\n\t\t\t\tleo_tls_started(vfs_context_proc(imgp->ip_vfs_context)->p_pid, imgp->ip_strings);\n'
         '\t\t}\n\t}\n')],
}


def main():
    args = sys.argv[1:]
    tree = W + r'\xnu-hd2\xnu'
    if '--tree' in args:
        i = args.index('--tree')
        tree = args[i + 1]
        del args[i:i + 2]
    if args[:1] not in ([], ['write'], ['undo']) or args[1:] not in ([], ['my-lock']):
        sys.exit(__doc__)
    new = {}
    for name, edits in EDITS.items():
        with open(tree + name, 'rb') as f:
            text = f.read()
        for a, b in reversed(edits) if args[:1] == ['undo'] else edits:
            a, b = (b.encode(), a.encode()) if args[:1] == ['undo'] else (a.encode(), b.encode())
            if a not in text:                               # these files have lines of both kinds
                a, b = a.replace(b'\n', b'\r\n'), b.replace(b'\n', b'\r\n')
            if text.count(a) != 1:
                sys.exit('NOTHING WRITTEN: %s has %d times: %r' % (name, text.count(a), a[:90]))
            text = text.replace(a, b)
        new[name] = text
    print('all %d places as expected' % sum(map(len, EDITS.values())))
    if not args:
        return
    if tree.startswith(W + r'\xnu-hd2') and os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for name, text in new.items():
        with open(tree + name, 'wb') as f:
            f.write(text)
    print('UNDONE' if args[0] == 'undo' else 'WRITTEN')


if __name__ == '__main__':
    main()
