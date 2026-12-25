/* /usr/local/libexec/leo-early: what the line in /etc/launchd.conf starts. launchctl waits for the program of such a line without any limit of its own, so
 * a program that hangs would be a phone that does not start. This one starts "leo-wifi-dhcp early", waits LIMIT ms at most, ends it and goes.
 * The limit does not depend on that program: a loop, a blocked signal, one that hangs inside a call to the kernel. SIGKILL is not lost on the last one: it
 * never comes back from that call, so it cannot write old files later. This program itself uses nothing but libSystem and opens only the console. */
#include "runtime_abi.h"
#define PROGRAM "/usr/local/libexec/leo-wifi-dhcp"
enum { LIMIT = 22000, AFTER = 500, STEP = 10000, WNOHANG = 1, KILL = 9, EINTR = 4 };       /* the program's own alarm is at 20 s */
extern int usleep(unsigned), fputs(const char *, LeoFILE *);

static void say(const char *text)
{
	LeoFILE *f = fopen("/dev/console", "w");
	if (!f) return;
	(void)fputs(text, f);
	(void)fclose(f);
}

/* 1 = it has ended */
static int ended(int pid, unsigned ms)
{
	LeoTimebase tb = { 0, 0 };
	if (mach_timebase_info(&tb) || !tb.denom) tb.numer = tb.denom = 1;
	leo_u64 begin = mach_absolute_time();
	do {
		int status, r = waitpid(pid, &status, WNOHANG);
		if (r == pid || (r < 0 && *__error() != EINTR)) return 1;
		(void)usleep(STEP);
	} while ((mach_absolute_time() - begin) * tb.numer / tb.denom < ms * 1000000ULL);
	return 0;
}

int main(void);
int main(void)
{
	char *arguments[] = { (char *)PROGRAM, (char *)"early", 0 };
	char *environment[] = { (char *)"PATH=/usr/bin:/bin:/usr/sbin:/sbin", 0 };
	int pid = 0;
	if (posix_spawn(&pid, PROGRAM, 0, 0, arguments, environment) || pid <= 0) {
		say("leo-early: the program cannot be started, the phone starts without it\n");
		return 0;
	}
	if (ended(pid, LIMIT)) return 0;
	(void)kill(pid, KILL);
	say(ended(pid, AFTER) ? "leo-early: too slow, ended; the daemon does it\n" : "leo-early: it hangs in the kernel; the start goes on without it\n");
	return 0;
}
