/* Correct clock and current root certificates, so that HTTPS works.
 *
 * The phone starts in 1970 (no battery clock driver) and iOS 6 ends with the
 * root certificates of 2014. The clock comes over SNTP (RFC 4330) once Wi-Fi is
 * connected, by address, so it does not wait for DNS. The certificates go into
 * securityd's own user trust store, where a configuration profile puts them.
 */
#include "runtime_abi.h"
#include "roots.inc"
typedef struct { int sec, usec; } LeoTimeval;
typedef struct { unsigned char len, family; unsigned short port; leo_u32 addr; leo_u32 zero[2]; } LeoSockaddr;
extern int socket(int, int, int), connect(int, const void *, leo_u32), close(int);
extern long send(int, const void *, leo_size, int), recv(int, void *, leo_size, int);
extern int settimeofday(const LeoTimeval *, const void *);
extern int sqlite3_open(const char *, void **), sqlite3_close(void *), sqlite3_busy_timeout(void *, int);
extern int sqlite3_exec(void *, const char *, void *, void *, void *);
extern int sqlite3_prepare_v2(void *, const char *, int, void **, void *);
extern int sqlite3_bind_blob(void *, int, const void *, int, void *);
extern int sqlite3_step(void *), sqlite3_reset(void *), sqlite3_finalize(void *);

#define IP(a, b, c, d) ((leo_u32)(a) | (leo_u32)(b) << 8 | (leo_u32)(c) << 16 | (leo_u32)(d) << 24)
enum { NTP_BYTES = 48, NTP_PORT_BE = 123 << 8, DONTWAIT = 0x80, RESYNC_TICKS = 6 * 3600 };

void leo_roots_install(void)
{
	static const char empty[] = "<plist version=\"1.0\"><array/></plist>";
	void *db = 0, *q = 0;
	unsigned good = 0;
	if (!sqlite3_open("/private/var/Keychains/TrustStore.sqlite3", &db)) {
		(void)sqlite3_busy_timeout(db, 3000);
		/* the schema is securityd's */
		(void)sqlite3_exec(db, "CREATE TABLE IF NOT EXISTS tsettings(sha1 BLOB NOT NULL DEFAULT '',subj BLOB NOT NULL DEFAULT '',"
			"tset BLOB,data BLOB,PRIMARY KEY(sha1));CREATE INDEX IF NOT EXISTS isubj ON tsettings(subj);BEGIN;", 0, 0, 0);
		if (!sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO tsettings(sha1,subj,tset,data)VALUES(?,?,?,?)", -1, &q, 0)) {
			for (unsigned i = 0; i < sizeof roots / sizeof *roots; ++i) {
				(void)sqlite3_bind_blob(q, 1, roots[i].sha1, 20, 0);
				(void)sqlite3_bind_blob(q, 2, roots[i].subj, roots[i].subj_size, 0);
				(void)sqlite3_bind_blob(q, 3, empty, sizeof empty - 1, 0);
				(void)sqlite3_bind_blob(q, 4, roots[i].cert, roots[i].cert_size, 0);
				good += sqlite3_step(q) == 101; /* SQLITE_DONE */
				(void)sqlite3_reset(q);
			}
			(void)sqlite3_finalize(q);
		}
		if (sqlite3_exec(db, "COMMIT;", 0, 0, 0)) good = 0;
	}
	if (db) (void)sqlite3_close(db);
	syslog(5, "wifi-dhcp: %u newer root certificates installed", good);
}

/* Once a second. Never blocks. */
void leo_clock_tick(int connected)
{
	/* time.google.com, time.cloudflare.com, time.nist.gov */
	static const leo_u32 servers[] = { IP(216, 239, 35, 0), IP(162, 159, 200, 1), IP(216, 239, 35, 4), IP(132, 163, 96, 1) };
	static int fd = -1;
	static unsigned next, wait;
	static leo_u32 cookie[2];
	unsigned char p[NTP_BYTES];
	if (!connected) {
		if (fd >= 0) (void)close(fd);
		fd = -1;
		wait = 0;
		return;
	}
	if (fd >= 0 && recv(fd, p, sizeof p, DONTWAIT) == NTP_BYTES) {
		leo_u32 echoed[2];
		memcpy(echoed, p + 24, 8);
		leo_u32 ntp = (leo_u32)p[40] << 24 | (leo_u32)p[41] << 16 | (leo_u32)p[42] << 8 | p[43];
		LeoTimeval now = { (int)(ntp - 2208988800U), (int)(((leo_u32)p[44] << 8 | p[45]) * 15U) };
		/* a server's answer to this very question, clock in sync, after 2025 */
		if ((p[0] & 7) == 4 && p[0] >> 6 != 3 && p[1] && p[1] < 16 && echoed[0] == cookie[0] && echoed[1] == cookie[1] && now.sec > 1735689600) {
			int error = settimeofday(&now, 0);
			syslog(5, "wifi-dhcp: clock set from the network, result %d", error);
			(void)close(fd);
			fd = -1;
			wait = error ? 60 : RESYNC_TICKS;
			return;
		}
	}
	if (wait) { --wait; return; }
	if (fd >= 0) (void)close(fd);
	fd = socket(2, 2, 0);
	LeoSockaddr to = { sizeof to, 2, NTP_PORT_BE, servers[next++ % (sizeof servers / sizeof *servers)], { 0, 0 } };
	leo_u64 t = mach_absolute_time();
	memset(p, 0, sizeof p);
	p[0] = 4 << 3 | 3; /* version 4, client */
	cookie[0] = (leo_u32)t ^ 0x4c454f32;
	cookie[1] = (leo_u32)(t >> 32) ^ (leo_u32)t * 2654435761U;
	memcpy(p + 40, cookie, 8);
	if (fd >= 0 && !connect(fd, &to, sizeof to)) (void)send(fd, p, sizeof p, DONTWAIT);
	wait = 3;
}
