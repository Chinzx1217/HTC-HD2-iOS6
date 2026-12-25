/* photos.c on the PC, with its system calls replaced */
#include <stdio.h>
#include <string.h>
#include "photos.c"
static int no_server, posted, resumed[8], count, lists;
static const struct { int pid; const char *name; } all[] = { { 0, "" }, { 1, "launchd" }, { 13, "backboardd" }, { 36, "assetsd" }, { 37, "MobileSlideShow" },
	{ 41, "Camera" }, { 42, "CameraX" }, { 43, "Cam" }, { 44, 0 } };
leo_u32 notify_register_check(const char *n, int *t) { *t = 7; if (!no_server) posted = 1; return no_server || strcmp(n, "com.apple.assetsd.changehub"); }
leo_u32 notify_check(int t, int *p) { *p = posted; posted = 0; return t != 7; }
leo_u32 notify_resume_pid(int p) { if (count < 8) resumed[count] = p; ++count; return 0; }
int proc_listallpids(void *b, int n) { int *p = b, k = 0; ++lists; for (; k < 9 && k * 4 < n; ++k) p[k] = all[k].pid; return k; }
int proc_name(int pid, void *b, leo_u32 n) { for (int i = 0; i < 9; ++i) if (all[i].pid == pid && all[i].name) { strncpy(b, all[i].name, n); return (int)strlen(b); } return 0; }
static const char *args = "";
int sysctlbyname(const char *n, void *b, leo_size *s, void *w, leo_size ws)
{
	(void)w; (void)ws;
	if (strcmp(n, "kern.bootargs") || !args) return -1;
	*s = (leo_size)strlen(args) + 1; memcpy(b, args, *s); return 0;
}
static int bad;
static void must(int ok, const char *what) { printf("%s %s\n", ok ? "OK  " : "FAIL", what); bad |= !ok; }
int main(void)
{
	static char full[256];
	args = "xleo_photos=1 leo_photos=10 leo_photos=0"; must(!wanted(), "other words: off");
	args = ""; must(!wanted(), "without the word: off");
	args = 0; must(!wanted(), "line cannot be read: off");
	memset(full, 'a', 255); memcpy(full + 242, " leo_photos=1", 13);
	args = full; must(!wanted(), "word at the very end of a full buffer, perhaps cut off: off");
	args = "leo_photos=1"; must(wanted(), "leo_photos=1 alone: on");
	args = "debug=0x8 leo_photos=1 leo_x=1"; must(wanted(), "leo_photos=1 in the middle: on");
	no_server = 1;
	for (int i = 0; i < 3; ++i) leo_photos_tick();
	must(!lists && !count, "notifyd not there yet: nothing done, asked again");
	no_server = 0;
	leo_photos_tick(); leo_photos_tick(); leo_photos_tick();
	must(!lists && !count, "registration alone is not a change, no change: no list of programs");
	posted = 1; leo_photos_tick();
	must(count == 2 && resumed[0] == 37 && resumed[1] == 41, "one change: exactly Photos and Camera");
	leo_photos_tick();
	must(count == 2 && lists == 1, "only once for one change");
	return bad;
}
