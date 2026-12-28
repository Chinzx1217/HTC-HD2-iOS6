/* The whole of leo_wifiloc.c on the PC against a made-up driver. All addresses here are made up. */
#define PAGE_FILE "page.tmp"
#include "../src/leo_wifiloc.c"

static int bad, answers, answer_error, power_calls;
static Obj *answer;
#define OK(what, yes) do { int y_ = (yes); printf("%s %s\n", y_ ? "ok   " : "WRONG", what); bad += !y_; } while (0)

static void on_scan(CFTypeRef d, CFArrayRef list, int error, void *context)
{
	if (held || d != device || context != (void *)&bad) { printf("bad callback\n"); exit(9); }
	++answers;
	answer_error = error;
	if (answer) CFRelease(answer);
	answer = list ? (Obj *)CFRetain(list) : 0;
}
static void on_power(CFTypeRef d, void *context) { (void)context; if (held) exit(10); ++power_calls; (void)DevicePower(d); }

static void page(const char *text, size_t n) { FILE *f = fopen(PAGE_FILE, "wb"); if (!f || fwrite(text, 1, n, f) != n || fclose(f)) exit(13); }
#define PAGE(text) page(text, strlen(text))
static void num(Obj *d, const char *k, int v) { put_number(d, CFSTR(k), v); }
static void set_status(int state)
{
	if (status) CFRelease(status);
	status = obj(DICT);
	num(status, "State", state);
	CFDictionarySetValue(status, CFSTR("InterfaceName"), CFSTR("en1"));
}
static void add(Obj *list, const char *ssid, int length, const char *mac, int size, int channel, int rssi)
{
	Obj *n = obj(DICT), *s = bytes_of(DATA, ssid, length), *b = bytes_of(DATA, mac, size), *r = obj(NUMBER);
	r->number = (unsigned)rssi;                             /* as the driver writes it: 32 bit, unsigned in the registry */
	CFDictionarySetValue(n, CFSTR("SSID"), s); CFDictionarySetValue(n, CFSTR("BSSID"), b);
	num(n, "Channel", channel); CFDictionarySetValue(n, CFSTR("RSSI"), r);
	CFArrayAppendValue(list, n);
	CFRelease(n); CFRelease(s); CFRelease(b); CFRelease(r);
}
static void set_scan(int generation, int result)
{
	if (scan_list) CFRelease(scan_list);
	scan_list = obj(DICT);
	num(scan_list, "Generation", generation); num(scan_list, "Result", result);
	Obj *l = obj(ARRAY);
	add(l, "Made up", 7, "\x00\x11\x22\x0a\xbc\xde", 6, 6, -61);
	add(l, "", 0, "\x00\x11\x22\x33\x44\x02", 6, 1, -70);        /* hidden */
	add(l, "bad\xff", 4, "\x00\x11\x22\x33\x44\x03", 6, 165, -80);
	add(l, "no channel", 10, "\x00\x11\x22\x33\x44\x04", 6, 0, -80);
	add(l, "short", 5, "\x00\x11", 2, 6, -80);
	CFDictionarySetValue(scan_list, CFSTR("Networks"), l);
	CFRelease(l);
}
/* let time pass; the timer fires when it is due */
static void pass(int ms)
{
	for (int t = 0; t < ms; t += 10) {
		clock_ms += 10; wall += 0.01;
		for (int i = 0; i < 4; ++i) if (timers[i].timer && wall >= timers[i].at) { timers[i].at = wall + 3600; timers[i].call(timers[i].timer, 0); }
	}
}
static int scan(void) { return DeviceScan(device, 0, on_scan, &bad); }
static const Obj *prop(int i, const char *k) { return CFDictionaryGetValue(answer->value[i], CFSTR(k)); }

static int net_calls;
static unsigned net_seen;
static void on_net(CFTypeRef t, unsigned flags, void *info) { if (t != (void *)&net_calls || info != (void *)&net_seen) exit(12); ++net_calls; net_seen = flags; }

static int is_off(void) { unsigned f = 9; return !DevicePower(device) && scan() == E_DOWN && NetFlags(&net_calls, &f) && !f; }
static int is_on(void) { unsigned f = 9; return DevicePower(device) && NetFlags(&net_calls, &f) && f == 2; }

/* the two switches: nothing at all while one is off, and off is what every doubtful answer means */
static int switch_test(void)
{
	net_context c = { 0, &net_seen, 0, 0, 0 };
	unsigned f = 9;
	services = 0;
	set_status(JOINED);
	set_scan(1, 0);
	CFTypeRef m = ManagerCreate(0, 0);
	ManagerSchedule(m, status, CFSTR("common"));
	DeviceOnPower(device, on_power, 0);
	NetSetCallback(&net_calls, on_net, &c);
	NetSchedule(&net_calls, status, CFSTR("common"));
	OK("off: joined, but no Wi-Fi, no scan, no network", !DevicePower(device) && scan() == E_DOWN && NetFlags(&net_calls, &f) && !f && !commands);
	pass(60000);
	sc_call(&net_calls, 2, sc_info);
	OK("off: a network that comes is not told", net_calls == 1 && !net_seen && !power_calls && !commands && !answers);
	services = 1;
	pass(6000);
	OK("on: told within 6 s, no restart needed", power_calls == 1 && net_calls == 2 && net_seen == 2 && DevicePower(device));
	OK("on: scans", scan() == 0 && commands == 1);
	pass(1000);
	services = 0;
	pass(2100);
	OK("off while a scan runs: failed, no list, network gone within 2 s", answers == 1 && answer_error == E_IO && !answer && net_calls == 3 && !net_seen && power_calls == 2);
	set_scan(2, 0);
	pass(61000);
	OK("the late list is given to nobody", answers == 1);
	services = 1;
	pass(6000);
	OK("on again: the list made meanwhile counts as old, new scan", scan() == 0 && commands == 2);
	set_scan(3, 0);
	pass(1000);
	OK("on again: list", answers == 2 && !answer_error && answer);
	OK("a list that is ready to be told", scan() == 0);
	services = 0;
	pass(20);
	OK("is not told after the switch went off", answers == 3 && answer_error == E_IO && !answer && scan() == E_DOWN);
	services = 1;
	pass(6000);
	int was = commands;
	services = -1;
	OK("Location Services: never set = off", is_off());
	services = 7;
	OK("neither 0 nor 1 = off", is_off());
	services = services_is_text = 1;
	OK("not a number = off", is_off());
	services_is_text = 0; carrier = 0;
	OK("carrier forbids = off", is_off());
	carrier = 1;
	OK("carrier allows = on", is_on());
	carrier = -1;
	remove(PAGE_FILE);
	OK("Wi-Fi Location: no file = off", is_off());
	PAGE("Key1=2");
	OK("name not in the file = off", is_off());
	PAGE("WifiLocation=0");
	OK("0 = off", is_off());
	PAGE("WifiLocation=1");
	OK("1 = on", is_on());
	int p = parsed;
	pass(20000);
	OK("a file that stays the same is not parsed again", parsed == p && is_on());
	PAGE("WifiLocation=5");
	OK("5 = off", is_off());
	PAGE("rubbish");
	OK("not a property list = off", is_off());
	PAGE("");
	OK("empty = off", is_off());
	static char big[PAGE_MAX + 100] = "WifiLocation=1";
	page(big, sizeof big);
	OK("too big = off", is_off());
	OK("no scan was asked for in all this", commands == was);
	PAGE("WifiLocation=1");
	pass(6000);
	int nets = net_calls;
	(void)scan();
	PAGE("WifiLocation=0");
	pass(2100);
	OK("switched off while running: network gone within 2 s, scan failed", net_calls == nets + 1 && !net_seen && answer_error == E_IO && !answer);
	services = 0;
	PAGE("WifiLocation=1");
	pass(6000);
	OK("Wi-Fi Location alone switches nothing on", is_off());
	remove(PAGE_FILE);
	services = 1;
	f = 9; sc_flags = 0;
	OK("on: the true flags", NetFlags(&net_calls, &f) && !f);
	was = net_calls;
	NetUnschedule(&net_calls, 0, 0);
	services = 0;
	pass(20000);
	OK("silent after unscheduling the network", net_calls == was);
	printf(bad ? "FAILED %d\n" : "ALL OK\n", bad);
	return bad != 0;
}

int main(int argc, char **argv)
{
	PAGE("WifiLocation=1");
	if (argc > 1 && !strcmp(argv[1], "switch"))
		return switch_test();
	if (argc > 1 && !strcmp(argv[1], "nodriver")) {
		no_driver = 1;
		CFTypeRef m = ManagerCreate(0, 0);
		CFArrayRef l = ManagerCopyDevices(m);
		ManagerSchedule(m, status = obj(DICT), CFSTR("common"));
		OK("no driver: one device, off, scan refused", l && l->n == 1 && !DevicePower(device) && scan() == E_DOWN && !commands);
		pass(60000);
		OK("no driver: nothing happens", !answers && !commands);
		return bad;
	}
	set_status(2);
	set_scan(7, 0);
	CFTypeRef manager = ManagerCreate(0, 0);
	OK("scan before the run loop is known", scan() == E_DOWN);
	ManagerSchedule(manager, status, CFSTR("common"));
	CFArrayRef list = ManagerCopyDevices(manager);
	OK("one device of our type", list->n == 1 && list->value[0] == device && CFGetTypeID(device) == DeviceType());
	CFRelease(list);
	OK("interface name of the driver", !strcmp(DeviceInterface(device)->bytes, "en1"));
	DeviceOnPower(device, on_power, 0);
	OK("not joined: off, no scan, the radio is left alone", !DevicePower(device) && scan() == E_DOWN && !commands);
	pass(40000);
	OK("nothing is called while nothing changes", !power_calls && !answers && !commands);
	set_status(JOINED);
	pass(16000);
	OK("joined: told once", power_calls == 1 && DevicePower(device));

	OK("list of unknown age is not used, driver scans", scan() == 0 && commands == 1);
	OK("second question while one waits", scan() == E_BUSY && commands == 1);
	OK("no answer inside the question", !answers);
	pass(3000);
	OK("still waiting", !answers);
	set_scan(8, 0);
	pass(1000);
	OK("answer once", answers == 1 && answer_error == 0 && answer && answer->n == 2);
	OK("address, name", !strcmp(prop(0, "BSSID")->bytes, "00:11:22:0a:bc:de") && !strcmp(prop(0, "SSID_STR")->bytes, "Made up") && prop(0, "SSID")->kind == DATA);
	OK("channel, strength, mode, age", prop(0, "CHANNEL")->number == 6 && prop(0, "RSSI")->number == -61 && prop(0, "AP_MODE")->number == 2 && prop(0, "AGE")->number >= 0 && prop(0, "AGE")->number <= 1000);
	OK("name that is not UTF-8", prop(1, "CHANNEL")->number == 165 && prop(1, "SSID_STR")->kind == STRING);
	pass(10000);
	OK("10 s later: same list, no radio", scan() == 0 && commands == 1 && answers == 1);
	pass(100);
	OK("with its true age", answers == 2 && !answer_error && prop(0, "AGE")->number >= 10000 && prop(0, "AGE")->number <= 12000);
	pass(40000);
	OK("50 s: still the same list", scan() == 0 && commands == 1);
	pass(15000);
	OK("old list: new scan", scan() == 0 && commands == 2);
	pass(30000);
	OK("driver never finishes: failed", answers == 4 && answer_error == E_IO && !answer);
	pass(31000);
	OK("next scan", scan() == 0 && commands == 3);
	set_scan(9, -5);
	pass(1000);
	OK("scan with an error: failed", answers == 5 && answer_error == E_IO);
	pass(60000);
	driver_refuses = 1;
	OK("driver refuses", scan() == E_IO && commands == 4);
	driver_refuses = 0;
	OK("not again within a minute", scan() == E_BUSY && commands == 4);
	pass(61000);
	OK("then again", scan() == 0 && commands == 5);
	set_status(2);
	pass(1000);
	OK("connection lost while waiting: failed, told", answers == 6 && answer_error == E_IO && power_calls == 2);
	set_status(JOINED);
	pass(16000);
	set_scan(10, 0);                                        /* somebody else scanned */
	pass(16000);
	int before = commands;
	OK("a list from the settings page is used, never dated too young", scan() == 0 && commands == before + (pace.waiting == WL_SCAN));
	pass(1);
	int n = answers;
	for (int i = 0; i < 3000; ++i) { static int g = 11; (void)scan(); if (pace.waiting == WL_SCAN) set_scan(g++, 0); pass(200); }
	printf("      asked 5 times a second for 10 minutes: %d scans by the radio, %d answers\n", commands - before, answers - n);
	OK("at most one scan a minute", commands - before <= 11 && answers - n > 100);
	OK("log has no address and no name", lines == 5 && !strstr(logged, "00:11") && !strstr(logged, "Made"));
	while (pace.waiting) pass(100);
	if (answer) CFRelease(answer);
	answer = 0;
	int left = alive;
	for (int i = 0; i < 20; ++i) { (void)scan(); set_scan(5000 + i, 0); pass(61000); }
	if (answer) CFRelease(answer);
	answer = 0;
	OK("no memory lost", alive == left);
	(void)scan();
	n = answers;
	ManagerUnschedule(manager, 0, 0);
	pass(30000);
	OK("silent after unscheduling", answers == n);
	(void)Nothing();
	printf(bad ? "FAILED %d\n" : "ALL OK\n", bad);
	return bad != 0;
}
