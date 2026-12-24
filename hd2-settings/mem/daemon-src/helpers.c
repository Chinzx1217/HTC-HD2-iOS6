/* Our other programs that run in the background. launchd knows its jobs from the
 * shared cache only, so this daemon starts them: once, some time after boot, and
 * again if they crash, at most STARTS times. One that ends with 0 is not wanted
 * and is left alone; one that is not installed costs nothing. */
#include "runtime_abi.h"

enum { STARTS = 3, AGAIN = 30 };
static struct { const char *path; unsigned after; int pid; unsigned starts; } helpers[] = {
	{ "/usr/sbin/leo-notify", 40, 0, 0 },
	{ "/usr/sbin/leo-music", 60, 0, 0 },
};

void leo_helpers_tick(void)
{
	static unsigned ticks;
	++ticks;
	for (unsigned i = 0; i < sizeof helpers / sizeof *helpers; ++i) {
		if (helpers[i].pid > 0) {
			int status = 0, r = waitpid(helpers[i].pid, &status, 1 /* WNOHANG */);
			if (!r) continue;
			syslog(5, "leo-helpers: %s ended, status %d", helpers[i].path, status);
			helpers[i].pid = 0;
			helpers[i].after = ticks + AGAIN;
			if (r > 0 && !status) helpers[i].starts = STARTS;
		}
		if (helpers[i].starts >= STARTS || ticks < helpers[i].after) continue;
		char *arguments[] = { (char *)helpers[i].path, 0 };
		char *environment[] = { (char *)"PATH=/usr/bin:/bin:/usr/sbin:/sbin", (char *)"HOME=/var/mobile", 0 };
		++helpers[i].starts;
		if (posix_spawn(&helpers[i].pid, helpers[i].path, 0, 0, arguments, environment)) {
			helpers[i].pid = 0;
			helpers[i].starts = STARTS;
		}
	}
}

/* this daemon ends: a new one starts them again */
void leo_helpers_stop(void)
{
	for (unsigned i = 0; i < sizeof helpers / sizeof *helpers; ++i)
		if (helpers[i].pid > 0) (void)kill(helpers[i].pid, 15);
}
