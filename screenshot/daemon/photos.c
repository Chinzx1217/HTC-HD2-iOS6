/* A new picture must also reach a Photos app that is already running.
 *
 * When an app goes to the background, backboardd tells notifyd to hold its messages back and then pauses it. On this port the pause is
 * refused, so backboardd does not count the app as paused and never tells notifyd to go on: from then on Photos hears nothing.
 * assetsd posts one message for every change of the library. When it comes, notifyd is told to go on for Photos and Camera; it then
 * hands over the message it kept, and Photos fetches the change itself. Nothing is read or changed here but that.
 */
#include "runtime_abi.h"
#define CHANGED "com.apple.assetsd.changehub"
enum { PIDS = 256 };
extern leo_u32 notify_register_check(const char *, int *);
extern leo_u32 notify_check(int, int *);
extern leo_u32 notify_resume_pid(int);
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
extern int proc_listallpids(void *, int);
extern int proc_name(int, void *, leo_u32);

static int same(const char *a, const char *b)
{
	while (*a && *a == *b) ++a, ++b;
	return *a == *b;
}

/* Only with the whole word leo_photos=1 in the first 255 characters of the boot arguments; without it nothing here is done. */
static int wanted(void)
{
	static const char word[] = "leo_photos=1";
	char line[257];
	leo_size n = 256, i, k;
	if (sysctlbyname("kern.bootargs", line, &n, 0, 0) || !n || n > 256) return 0;
	line[n] = 0;
	for (i = 0; line[i]; ++i) {
		if (i && line[i - 1] != ' ') continue;
		for (k = 0; word[k] && line[i + k] == word[k]; ++k) { }
		if (!word[k] && (line[i + k] == ' ' || (!line[i + k] && i + k < 255))) return 1;
	}
	return 0;
}

/* once a second; costs one look into shared memory while no picture was added */
void leo_photos_tick(void)
{
	static int token, ready, asked;
	static int pids[PIDS];
	int posted = 0;
	if (!asked) asked = wanted() ? 1 : 2;
	if (asked == 2) return;
	if (!ready) {
		if (notify_register_check(CHANGED, &token)) return;
		ready = 1;
		(void)notify_check(token, &posted);     /* the first check of a new registration always says yes */
		return;
	}
	if (notify_check(token, &posted) || !posted) return;
	int n = proc_listallpids(pids, (int)sizeof pids);
	for (int i = 0; i < n && i < PIDS; ++i) {
		char name[64] = { 0 };
		if (pids[i] <= 1 || proc_name(pids[i], name, sizeof name - 1) <= 0) continue;
		if (same(name, "MobileSlideShow") || same(name, "Camera")) (void)notify_resume_pid(pids[i]);
	}
}
