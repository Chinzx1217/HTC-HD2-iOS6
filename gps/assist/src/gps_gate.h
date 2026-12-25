/* The receiver only while somebody asks for the place. Part of leo_wifiloc.c.
 *
 * locationd opens the device named by NmeaDeviceName when it starts and keeps it open as long as it lives, on this phone from
 * start to power-off. Our driver switches the receiver on while its device is open. So locationd gets a pseudo terminal instead,
 * and a thread here opens the real device only while locationd's NMEA source is wanted:
 *   locationd's own controller registers its interest in that source (notification 0, the place) when a program asks for the
 *   place, and takes it back afterwards. Both calls go through two entries of the source's function table. They are replaced
 *   by ours, which note it and go on into Apple's function
 *   the two entries must hold exactly the known values of locationd 1491.92; if not, the device stays closed for good
 *   the receiver stays on GPS_LINGER s after the last interest, so that a short change of programs does not start it anew
 * Nothing about the place is logged or kept; what the receiver says goes on to locationd as it is. */
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

#ifdef GPS_SAY                 /* test build for the emulator only: says on the serial line what happens */
static void gps_say(const char *text, int a, int b)
{
	char t[100];
	int fd = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (fd >= 0) {
		(void)!write(fd, t, (size_t)snprintf(t, sizeof t, "leo-gate: %s %d %d\r\n", text, a, b));
		close(fd);
	}
}
__attribute__((constructor)) static void gps_loaded(void) { gps_say("loaded, user", (int)getuid(), (int)getpid()); }
#else
#define gps_say(text, a, b) (void)0
#endif

#define GPS_DEVICE "/dev/cu.leogps"
#define GPS_LINGER 10
#define GPS_ENTRY 0x517104u     /* CLNmeaLocationProvider: registered, unregistered */
#define GPS_REGISTERED 0x8af09u
#define GPS_UNREGISTERED 0x8af3du
#define GPS_PLACE 0             /* CLLocationProvider_Type::Notification */

typedef int (*gps_interest)(void *provider, const int *notification);
static pthread_mutex_t gps_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t gps_change = PTHREAD_COND_INITIALIZER;
static gps_interest gps_apple[2];
static int gps_asked, gps_master = -1;
static long long gps_let_go;            /* ms */

static void gps_note(const int *notification, int asked)
{
	gps_say("interest", notification ? *notification : -1, asked);
	if (!notification || *notification != GPS_PLACE)
		return;
	pthread_mutex_lock(&gps_lock);
	if (gps_asked != asked)
		syslog(LOG_NOTICE, "leo-gps: place %s", asked ? "asked for" : "no longer asked for");
	gps_asked = asked;
	gps_let_go = now_ms();
	pthread_cond_signal(&gps_change);
	pthread_mutex_unlock(&gps_lock);
}

static int gps_registered(void *provider, const int *notification)
{
	gps_note(notification, 1);
	return gps_apple[0](provider, notification);
}

static int gps_unregistered(void *provider, const int *notification)
{
	gps_note(notification, 0);
	return gps_apple[1](provider, notification);
}

static int gps_wanted(void)
{
	pthread_mutex_lock(&gps_lock);
	int say = gps_asked || (gps_let_go && now_ms() - gps_let_go < GPS_LINGER * 1000);
	pthread_mutex_unlock(&gps_lock);
	return say;
}

static void gps_pass_on(int fd)
{
	char text[256];
	while (gps_wanted()) {
		struct timeval second = { 1, 0 };
		fd_set set;
		FD_ZERO(&set);
		FD_SET(fd, &set);
		int ready = select(fd + 1, &set, 0, 0, &second);
		if (ready < 0 && errno != EINTR)
			return;
		if (ready <= 0)
			continue;
		ssize_t n = read(fd, text, sizeof text);
		if (n <= 0)
			return;
		gps_say("bytes", (int)n, 0);
		pthread_mutex_lock(&gps_lock);
		if (gps_master >= 0)
			(void)!write(gps_master, text, (size_t)n);      /* does not wait: what locationd does not read is lost */
		pthread_mutex_unlock(&gps_lock);
	}
}

static void *gps_worker(void *none)
{
	for (;;) {
		pthread_mutex_lock(&gps_lock);
		while (!gps_asked)
			pthread_cond_wait(&gps_change, &gps_lock);
		pthread_mutex_unlock(&gps_lock);
		int fd = open(GPS_DEVICE, O_RDONLY | O_NOCTTY | O_NONBLOCK);
		gps_say("device open", fd, errno);
		if (fd >= 0) {
			gps_pass_on(fd);
			close(fd);
			gps_say("device closed", 0, 0);
		}
		sleep(1);
	}
	return none;
}

static int gps_hook(void)
{
	static int done;
	if (!done) {
		uintptr_t slide = (uintptr_t)_dyld_get_image_vmaddr_slide(0);
		uintptr_t *entry = (uintptr_t *)(GPS_ENTRY + slide);
		pthread_t t;
		const struct mach_header *h = _dyld_get_image_header(0);
		gps_say("entries", (int)(entry[0] - slide), (int)(entry[1] - slide));
		if (!h || (uintptr_t)h != 0x1000u + slide || entry[0] != GPS_REGISTERED + slide || entry[1] != GPS_UNREGISTERED + slide) {
			syslog(LOG_ERR, "leo-gps: not the locationd this was made for; the receiver stays off");
			return 0;
		}
		if (pthread_create(&t, 0, gps_worker, 0))
			return 0;
		pthread_detach(t);
		gps_apple[0] = (gps_interest)entry[0];
		gps_apple[1] = (gps_interest)entry[1];
		entry[0] = (uintptr_t)gps_registered;
		entry[1] = (uintptr_t)gps_unregistered;
		done = 1;
	}
	return done;
}

/* locationd's open(). Only the receiver's name is ours. */
static int Open(const char *path, int flags, int mode)
{
	struct stat s;
	struct termios raw;
	int master, slave;
	if (!path || strcmp(path, GPS_DEVICE))
		return open(path, flags, mode);
	gps_say("open, flags", flags, 0);
	if (stat(path, &s))
		return -1;
	if (!gps_hook()) {
		errno = ENXIO;
		return -1;
	}
	if (openpty(&master, &slave, 0, 0, 0))
		return -1;
	if (!tcgetattr(slave, &raw)) {
		cfmakeraw(&raw);
		(void)tcsetattr(slave, TCSANOW, &raw);
	}
	(void)fcntl(master, F_SETFL, O_NONBLOCK);
	(void)fcntl(master, F_SETFD, FD_CLOEXEC);
	(void)fcntl(slave, F_SETFD, FD_CLOEXEC);
	if (flags & O_NONBLOCK)
		(void)fcntl(slave, F_SETFL, O_NONBLOCK);
	pthread_mutex_lock(&gps_lock);
	if (gps_master >= 0)
		close(gps_master);
	gps_master = master;
	pthread_mutex_unlock(&gps_lock);
	syslog(LOG_NOTICE, "leo-gps: ready, receiver off until the place is asked for");
	return slave;
}
