/* Just enough CoreFoundation, IOKit and MobileWiFi for test_wifiloc.c, with counted references. Not for the phone. */
#ifndef FAKE_CF_H
#define FAKE_CF_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Obj { int kind, refs, n, room; long long number; char *bytes; struct Obj **key, **value; } Obj;
enum { DICT = 1, ARRAY, STRING, DATA, NUMBER, NETWORK, TIMER, BOOLEAN };
typedef const void *CFTypeRef, *CFAllocatorRef;
typedef Obj *CFMutableDictionaryRef, *CFMutableArrayRef, *CFRunLoopTimerRef, *CFRunLoopRef;
typedef const Obj *CFDictionaryRef, *CFArrayRef, *CFStringRef, *CFNumberRef, *CFDataRef, *CFBooleanRef;
typedef long CFIndex;
typedef unsigned io_object;
typedef int pthread_mutex_t;
#define PTHREAD_MUTEX_INITIALIZER 0
typedef struct { unsigned numer, denom; } mach_timebase_info_data_t;
typedef void (*fire)(CFRunLoopTimerRef, void *);
enum { kCFNumberSInt64Type = 4, kCFNumberIntType = 9, kCFStringEncodingUTF8 = 0x08000100, kCFStringEncodingISOLatin1 = 0x201, kCFStringEncodingASCII = 0x600, LOG_NOTICE = 5 };
static const int kCFTypeDictionaryKeyCallBacks, kCFTypeDictionaryValueCallBacks, kCFTypeArrayCallBacks;

static int alive, held, no_driver, driver_refuses, commands, lines;
static long long clock_ms = 1000000;
static double wall = 5000.0;
static struct { Obj *timer; fire call; double at; } timers[4];
static int services = 1, carrier = -1, services_is_text, parsed;
typedef struct { CFIndex version; void *info; const void *retain, *release, *describe; } net_context;
typedef void (*net_call)(CFTypeRef, unsigned, void *);
static net_call sc_call;
static void *sc_info;
static unsigned sc_flags = 2;
static char logged[4096];
static Obj *status, *scan_list;

static Obj *obj(int kind) { Obj *o = calloc(1, sizeof *o); o->kind = kind; o->refs = 1; ++alive; return o; }
static CFTypeRef CFRetain(CFTypeRef v) { ++((Obj *)v)->refs; return v; }
static void CFRelease(CFTypeRef v)
{
	Obj *o = (Obj *)v;
	if (o->refs <= 0) { printf("released twice\n"); exit(2); }
	if (o->refs >= 1000000 || --o->refs) return;
	for (int i = 0; i < o->n && (o->kind == DICT || o->kind == ARRAY || o->kind == NETWORK); ++i) { if (o->key && o->key[i]) CFRelease(o->key[i]); CFRelease(o->value[i]); }
	free(o->key); free(o->value); free(o->bytes); free(o); --alive;
}
static unsigned long CFGetTypeID(CFTypeRef v) { return (unsigned long)((const Obj *)v)->kind; }
static unsigned long CFDictionaryGetTypeID(void) { return DICT; }
static unsigned long CFArrayGetTypeID(void) { return ARRAY; }
static unsigned long CFStringGetTypeID(void) { return STRING; }
static unsigned long CFDataGetTypeID(void) { return DATA; }
static unsigned long CFNumberGetTypeID(void) { return NUMBER; }
static Obj *bytes_of(int kind, const void *b, long n) { Obj *o = obj(kind); o->bytes = calloc(1, (size_t)n + 1); memcpy(o->bytes, b, (size_t)n); o->n = (int)n; return o; }
static CFStringRef CFSTR(const char *s)
{
	static Obj *table[64];
	for (int i = 0; i < 64; ++i) {
		if (!table[i]) { table[i] = bytes_of(STRING, s, (long)strlen(s)); table[i]->refs = 1000000; --alive; }
		if (!strcmp(table[i]->bytes, s)) return table[i];
	}
	exit(3);
}
static CFStringRef CFStringCreateWithCString(CFAllocatorRef a, const char *s, unsigned e) { (void)a; (void)e; return bytes_of(STRING, s, (long)strlen(s)); }
static CFStringRef CFStringCreateWithBytes(CFAllocatorRef a, const unsigned char *b, CFIndex n, unsigned e, int bom)
{
	(void)a; (void)bom;
	if (e == kCFStringEncodingUTF8) for (long i = 0; i < n; ++i) if (b[i] == 0xff) return 0;        /* never valid UTF-8 */
	return bytes_of(STRING, b, n);
}
#define kCFPreferencesAnyHost CFSTR("any host")
static unsigned long CFBooleanGetTypeID(void) { return BOOLEAN; }
static int CFBooleanGetValue(CFBooleanRef b) { return b->number != 0; }
static int CFNumberIsFloatType(CFNumberRef n) { (void)n; return 0; }
static CFDataRef CFDataCreate(CFAllocatorRef a, const unsigned char *b, CFIndex n) { (void)a; return bytes_of(DATA, b, n); }
static CFIndex CFStringGetLength(CFStringRef s) { return s->n; }
static CFIndex CFDataGetLength(CFDataRef d) { return d->n; }
static const unsigned char *CFDataGetBytePtr(CFDataRef d) { return (const unsigned char *)d->bytes; }
static CFNumberRef CFNumberCreate(CFAllocatorRef a, int type, const void *v) { (void)a; Obj *o = obj(NUMBER); if (type != kCFNumberIntType) exit(4); o->number = *(const int *)v; return o; }
static int CFNumberGetValue(CFNumberRef n, int type, void *out) { if (type != kCFNumberSInt64Type) exit(5); *(long long *)out = n->number; return 1; }
static CFMutableDictionaryRef CFDictionaryCreateMutable(CFAllocatorRef a, CFIndex n, const void *k, const void *v) { (void)a; (void)n; (void)k; (void)v; return obj(DICT); }
static void CFDictionarySetValue(CFMutableDictionaryRef d, CFTypeRef k, CFTypeRef v)
{
	d->key = realloc(d->key, sizeof(Obj *) * (size_t)(d->n + 1)); d->value = realloc(d->value, sizeof(Obj *) * (size_t)(d->n + 1));
	d->key[d->n] = (Obj *)CFRetain(k); d->value[d->n++] = (Obj *)CFRetain(v);
}
static CFTypeRef CFDictionaryGetValue(CFDictionaryRef d, CFTypeRef k) { for (int i = 0; i < d->n; ++i) if (!strcmp(d->key[i]->bytes, ((const Obj *)k)->bytes)) return d->value[i]; return 0; }
static CFDictionaryRef CFDictionaryCreate(CFAllocatorRef a, const void **k, const void **v, CFIndex n, const void *x, const void *y) { Obj *d = CFDictionaryCreateMutable(a, 0, x, y); for (long i = 0; i < n; ++i) CFDictionarySetValue(d, k[i], v[i]); return d; }
static CFMutableArrayRef CFArrayCreateMutable(CFAllocatorRef a, CFIndex n, const void *c) { (void)a; (void)n; (void)c; return obj(ARRAY); }
static void CFArrayAppendValue(CFMutableArrayRef l, CFTypeRef v) { l->value = realloc(l->value, sizeof(Obj *) * (size_t)(l->n + 1)); l->value[l->n++] = (Obj *)CFRetain(v); }
static CFArrayRef CFArrayCreate(CFAllocatorRef a, const void **v, CFIndex n, const void *c) { Obj *l = CFArrayCreateMutable(a, 0, c); for (long i = 0; i < n; ++i) CFArrayAppendValue(l, v[i]); return l; }
static CFIndex CFArrayGetCount(CFArrayRef l) { return l->n; }
static CFTypeRef CFArrayGetValueAtIndex(CFArrayRef l, CFIndex i) { return l->value[i]; }

static double CFAbsoluteTimeGetCurrent(void) { return wall; }
static CFRunLoopTimerRef CFRunLoopTimerCreate(CFAllocatorRef a, double at, double every, unsigned f, CFIndex o, fire call, void *c) { (void)a; (void)every; (void)f; (void)o; (void)c; int i = 0; while (timers[i].timer) ++i; timers[i].timer = obj(TIMER); timers[i].call = call; timers[i].at = at; return timers[i].timer; }
static void CFRunLoopTimerSetNextFireDate(CFRunLoopTimerRef t, double at) { for (int i = 0; i < 4; ++i) if (timers[i].timer == t) timers[i].at = at; }
static void CFRunLoopAddTimer(CFRunLoopRef l, CFRunLoopTimerRef t, CFStringRef m) { (void)l; (void)t; (void)m; }
static void CFRunLoopTimerInvalidate(CFRunLoopTimerRef t) { for (int i = 0; i < 4; ++i) if (timers[i].timer == t) timers[i].timer = 0; }
static void mach_timebase_info(mach_timebase_info_data_t *b) { b->numer = b->denom = 1; }
static uint64_t mach_absolute_time(void) { return (uint64_t)clock_ms * 1000000; }
static void pthread_mutex_lock(pthread_mutex_t *m) { if (*m) { printf("deadlock\n"); exit(6); } *m = held = 1; }
static void pthread_mutex_unlock(pthread_mutex_t *m) { *m = held = 0; }
/* Apple's switch: -1 = not there. carrier: the same for com.apple.carrier */
static CFTypeRef CFPreferencesCopyValue(CFStringRef key, CFStringRef domain, CFStringRef user, CFStringRef host)
{
	int apple = !strcmp(key->bytes, "LocationServicesEnabled") && !strcmp(domain->bytes, "com.apple.locationd");
	if (strcmp(user->bytes, "mobile") || host != kCFPreferencesAnyHost ||
	    (!apple && (strcmp(key->bytes, "LocationServicesAvailable") || strcmp(domain->bytes, "com.apple.carrier")))) { printf("bad preference\n"); exit(11); }
	int v = apple ? services : carrier;
	if (v == -1) return 0;
	if (apple && services_is_text) return bytes_of(STRING, "1", 1);
	Obj *o = obj(v > 1 || v < 0 ? NUMBER : BOOLEAN);
	o->number = v;
	return o;
}
/* the page's file in the test: NAME=NUMBER lines, or "rubbish" */
static CFTypeRef CFPropertyListCreateWithData(CFAllocatorRef a, CFDataRef d, unsigned long o, CFIndex *f, CFTypeRef *e)
{
	(void)a; (void)o; (void)f; (void)e;
	++parsed;
	if (!strncmp(d->bytes, "rubbish", 7)) return 0;
	Obj *l = obj(DICT);
	const char *p = strstr(d->bytes, "WifiLocation=");
	if (p) { int v = atoi(p + 13); CFNumberRef n = CFNumberCreate(0, kCFNumberIntType, &v); CFDictionarySetValue(l, CFSTR("WifiLocation"), n); CFRelease(n); }
	return l;
}
static unsigned char SCNetworkReachabilitySetCallback(CFTypeRef t, net_call c, net_context *x) { (void)t; sc_call = c; sc_info = x ? x->info : 0; return 1; }
static unsigned char SCNetworkReachabilityScheduleWithRunLoop(CFTypeRef t, CFRunLoopRef l, CFStringRef m) { (void)t; (void)l; (void)m; return 1; }
static unsigned char SCNetworkReachabilityUnscheduleFromRunLoop(CFTypeRef t, CFRunLoopRef l, CFStringRef m) { (void)t; (void)l; (void)m; return 1; }
static unsigned char SCNetworkReachabilityGetFlags(CFTypeRef t, unsigned *f) { (void)t; *f = sc_flags; return 1; }
#define syslog(level, ...) ((void)(level), ++lines, (void)snprintf(logged + strlen(logged), sizeof logged - strlen(logged), __VA_ARGS__))

static CFMutableDictionaryRef IOServiceMatching(const char *n) { if (strcmp(n, "IOS6LeoWiFiController")) exit(7); return obj(DICT); }
static io_object IOServiceGetMatchingService(io_object m, CFDictionaryRef d) { (void)m; CFRelease(d); return no_driver ? 0 : 77; }
static CFTypeRef IORegistryEntryCreateCFProperty(io_object s, CFStringRef k, CFAllocatorRef a, unsigned o) { (void)s; (void)a; (void)o; Obj *v = !strcmp(k->bytes, "HD2WiFiStatus") ? status : scan_list; return v ? CFRetain(v) : 0; }
static int IORegistryEntrySetCFProperties(io_object s, CFTypeRef p)
{
	(void)s;
	const Obj *d = p;
	if (d->n != 1 || strcmp(d->key[0]->bytes, "HD2WiFiCommand") || strcmp(d->value[0]->bytes, "scan")) { printf("another command than scan\n"); exit(8); }
	++commands;
	return driver_refuses;
}
static CFTypeRef WiFiNetworkCreate(CFAllocatorRef a, CFDictionaryRef d)
{
	(void)a;
	CFTypeRef ssid = CFDictionaryGetValue(d, CFSTR("SSID"));
	if (!ssid || CFGetTypeID(ssid) != DATA) return 0;
	Obj *o = obj(NETWORK);
	for (int i = 0; i < d->n; ++i) CFDictionarySetValue(o, d->key[i], d->value[i]);
	return o;
}
#endif
