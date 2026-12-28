/* leo-testdoor: ONLY for the emulator's test card, never for the phone or a release. Asks the PC side (tools\emu.py net) every 3 seconds, through the
 * emulated network, whether there is a new file; writes it beside the old one, renames it into place and ends the running program named with it.
 * It can reach the test gateway 10.0.2.100 only, an address that exists in the emulator alone.
 * Answer of the PC: 'F' u32 mode, u32 path length, u32 name length, u32 size, path, name, data;  or 'N' = nothing. */
#include <arpa/inet.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>

static int all(int s, void *to, size_t n)
{
	for (char *p = to; n;) {
		ssize_t k = read(s, p, n);
		if (k <= 0) return 0;
		p += k;
		n -= (size_t)k;
	}
	return 1;
}

static int end(const char *name)
{
	int what[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 }, ended = 0;
	size_t n = 0;
	if (!name[0] || sysctl(what, 3, 0, &n, 0, 0)) return 0;
	n += 8 * sizeof(struct kinfo_proc);
	struct kinfo_proc *p = malloc(n);
	if (p && !sysctl(what, 3, p, &n, 0, 0))
		for (size_t i = 0; i < n / sizeof *p; ++i)
			if (!strncmp(p[i].kp_proc.p_comm, name, MAXCOMLEN - 1) && p[i].kp_proc.p_pid > 1) ended += !kill(p[i].kp_proc.p_pid, SIGKILL);
	free(p);
	return ended;
}

static void ask(void)
{
	struct sockaddr_in a = { .sin_len = sizeof a, .sin_family = AF_INET, .sin_port = htons(443), .sin_addr = { inet_addr("10.0.2.100") } };
	struct timeval t = { 60, 0 };
	char kind = 0, path[512] = { 0 }, name[64] = { 0 }, part[540], word[700];
	uint32_t h[4];
	int s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0) return;
	(void)setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
	(void)setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t);
	if (connect(s, (struct sockaddr *)&a, sizeof a) || write(s, "HD2T?", 5) != 5 || !all(s, &kind, 1) || kind != 'F' || !all(s, h, sizeof h) ||
	    h[1] >= sizeof path || h[2] >= sizeof name || !all(s, path, h[1]) || !all(s, name, h[2])) { (void)close(s); return; }
	(void)snprintf(part, sizeof part, "%s.new", path);
	int f = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0600), good = f >= 0;
	static char b[32768];
	for (uint32_t left = h[3]; good && left;) {
		size_t k = left < sizeof b ? left : sizeof b;
		good = all(s, b, k) && write(f, b, k) == (ssize_t)k;
		left -= (uint32_t)k;
	}
	struct stat old;
	if (good && !stat(path, &old)) good = !fchown(f, old.st_uid, old.st_gid);
	if (good) good = !fchmod(f, (mode_t)h[0]) && !fsync(f);
	if (f >= 0) (void)close(f);
	if (good) good = !rename(part, path);
	else (void)unlink(part);
	int n = snprintf(word, sizeof word, "%s %s, %d ended\n", good ? "WRITTEN" : "FAILED", path, good ? end(name) : 0);
	(void)write(s, word, (size_t)n);
	(void)close(s);
}

int main(void)
{
	(void)signal(SIGPIPE, SIG_IGN);
	for (;;) {
		ask();
		(void)sleep(3);
	}
}
