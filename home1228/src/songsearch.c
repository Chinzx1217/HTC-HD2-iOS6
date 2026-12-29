/* songsearch.c   songs in the search page left of the home screen. Own code, nothing of Apple's is copied or changed on the card.
 *
 * Apple's search service asks the iTunes library, which knows nothing of our songs: they are files in Media/Music. So SpringBoard adds them itself, in memory:
 * when the service has answered a query completely, one more section "Music" goes in with the agent's own addSections:, the way Apple's code adds its row
 * "Search Web". Nothing is written, no song file is opened: names come from the folder, title and artist from the list that our Music player keeps
 * (org.htcleo.music.index), without it the file's name is the title.
 *
 * The groups of the agent are counted: one per answer. Ours comes with every finished query, empty when nothing fits, so the count stays right and the songs
 * of the last query go away. Songs start with the finished answer: without searchd (its job switched off) there are none.
 * A tap opens music://leo-song/<file name>. Main thread only, but for the reading. After three quick crashes of SpringBoard one start runs without it. */
#include <CoreFoundation/CoreFoundation.h>
#include <dirent.h>
#include <dispatch/dispatch.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

extern int extras_held(void);
void songs_prepare(void);                               /* leosearch.c calls it when the search page comes */

#define FOLDER "/private/var/mobile/Media/Music"
#define LIST "/private/var/mobile/Library/Preferences/org.htcleo.music.index.plist"
#define LINK "music://leo-song/"
enum { MUSIC = 6 };                                     /* DOMAIN_MUSIC of Search.framework */
enum { SONGS_MAX = 3000, SHOWN = 15, LIST_MAX = 3 << 19, GROUPS = 15, KEEP = 120 };

enum { DONE, CHOSEN, ADD, TEXT, DOMAINS, S_DOMAIN, S_APP, S_ADD, R_TITLE, R_SUB, R_URL, COUNT };
static struct { char kind; const char *cls, *sel, *types; IMP imp; SEL name; Method method; } need[COUNT] = {
    { '-', "SPSearchAgent", "searchDaemonQueryCompleted:", "v12@0:4@8", 0, 0, 0 },
    { '-', "SPDaemonConnection", "searchResultWasSelected:inDomain:queryString:", "v20@0:4@8I12@16", 0, 0, 0 },
    { '-', "SPSearchAgent", "addSections:", "v12@0:4@8", 0, 0, 0 },
    { '-', "SPSearchAgent", "queryString", "@8@0:4", 0, 0, 0 },
    { '-', "SPSearchAgent", "searchDomains", "@8@0:4", 0, 0, 0 },
    { '-', "SPSearchResultSection", "setDomain:", "v12@0:4I8", 0, 0, 0 },
    { '-', "SPSearchResultSection", "setDisplayIdentifier:", "v12@0:4@8", 0, 0, 0 },
    { '-', "SPSearchResultSection", "addResults:", "v12@0:4@8", 0, 0, 0 },
    { '-', "SPSearchResult", "setTitle:", "v12@0:4@8", 0, 0, 0 },
    { '-', "SPSearchResult", "setSubtitle:", "v12@0:4@8", 0, 0, 0 },
    { '-', "SPSearchResult", "setUrl:", "v12@0:4@8", 0, 0, 0 },
};
#define SET(i, o, v) ((void (*)(id, SEL, CFTypeRef))objc_msgSend)((o), need[i].name, (v))
#define GET(i, o) ((CFTypeRef (*)(id, SEL))objc_msgSend)((o), need[i].name)

struct songs { int n; struct { CFStringRef title, artist, file; } a[]; };
static struct songs *songs;
static int on, reading;
static CFRunLoopTimerRef away;
static Ivar token, group, nothing;

/* ---- the names, beside the main thread ---- */
static int is_song(const char *name)
{
    static const char *const kinds[] = { "mp3", "m4a", "aac", "wav", "caf", "aif", "aiff" };       /* those of the Music player */
    const char *dot = strrchr(name, '.');
    unsigned i;

    for (i = 0; dot && name[0] != 46 && i < sizeof kinds / sizeof *kinds; i++)
        if (!strcasecmp(dot + 1, kinds[i]))
            return 1;
    return 0;
}

static CFDictionaryRef read_list(CFPropertyListRef *all)
{
    FILE *f = fopen(LIST, "r");
    unsigned char *b = 0;
    CFDataRef data = 0;
    CFTypeRef d = 0;
    long n;

    *all = 0;
    if (!f)
        return 0;
    if (!fseek(f, 0, SEEK_END) && (n = ftell(f)) > 0 && n <= LIST_MAX && !fseek(f, 0, SEEK_SET) && (b = malloc((size_t)n)) && fread(b, 1, (size_t)n, f) == (size_t)n)
        data = CFDataCreate(0, b, n);
    (void)fclose(f);
    free(b);
    if (data) {
        *all = CFPropertyListCreateWithData(0, data, 0, 0, 0);
        CFRelease(data);
    }
    if (*all && CFGetTypeID(*all) == CFDictionaryGetTypeID())
        d = CFDictionaryGetValue((CFDictionaryRef)*all, CFSTR("Songs"));
    return d && CFGetTypeID(d) == CFDictionaryGetTypeID() ? (CFDictionaryRef)d : 0;
}

static CFStringRef word(CFArrayRef row, CFIndex i)      /* +1, or 0 */
{
    CFTypeRef v = CFArrayGetValueAtIndex(row, i);

    return v && CFGetTypeID(v) == CFStringGetTypeID() && CFStringGetLength((CFStringRef)v) ? CFStringCreateCopy(0, (CFStringRef)v) : 0;
}

static void drop(struct songs *s)
{
    int i;

    for (i = 0; s && i < s->n; i++) {
        CFRelease(s->a[i].title);
        CFRelease(s->a[i].file);
        if (s->a[i].artist)
            CFRelease(s->a[i].artist);
    }
    free(s);
}

static void put_away(CFRunLoopTimerRef t, void *info)
{
    (void)t, (void)info;
    CFRelease(away);
    away = 0;
    drop(songs);
    songs = 0;
}

static void keep(void)                                  /* the list goes KEEP seconds after its last use */
{
    if (away) {
        CFRunLoopTimerSetNextFireDate(away, CFAbsoluteTimeGetCurrent() + KEEP);
        return;
    }
    away = CFRunLoopTimerCreate(0, CFAbsoluteTimeGetCurrent() + KEEP, 0, 0, 0, put_away, 0);
    if (away)
        CFRunLoopAddTimer(CFRunLoopGetMain(), away, kCFRunLoopCommonModes);
}

static void done(id self, SEL _cmd, id query);
static id late_agent, late_query;                       /* an answer that waits for the names */
static int waited;

static void go_on(void)
{
    id a = late_agent, q = late_query;

    if (!a)
        return;
    late_agent = late_query = 0;
    waited = 1;
    done(a, need[DONE].name, q);
    waited = 0;
    CFRelease(q);
    CFRelease(a);
}

static void came(void *list)
{
    reading = 0;
    drop(songs);
    songs = list;
    if (songs)
        keep();
    go_on();
}

static void read_names(void *unused)
{
    struct songs *s = calloc(1, sizeof *s + SONGS_MAX * sizeof s->a[0]), *small;
    CFPropertyListRef all = 0;
    CFDictionaryRef list = 0;
    DIR *d = s ? opendir(FOLDER) : 0;
    struct dirent *e;

    (void)unused;
    if (d)
        list = read_list(&all);
    while (d && s->n < SONGS_MAX && (e = readdir(d))) {
        char path[sizeof FOLDER + sizeof e->d_name + 1];
        CFStringRef file, whole;
        CFTypeRef row = 0;

        if (!is_song(e->d_name) || !(file = CFStringCreateWithCString(0, e->d_name, kCFStringEncodingUTF8)))
            continue;
        (void)snprintf(path, sizeof path, FOLDER "/%s", e->d_name);
        if (list && (whole = CFStringCreateWithCString(0, path, kCFStringEncodingUTF8))) {
            row = CFDictionaryGetValue(list, whole);
            CFRelease(whole);
        }
        s->a[s->n].file = file;
        if (row && CFGetTypeID(row) == CFArrayGetTypeID() && CFArrayGetCount((CFArrayRef)row) == 9) {       /* size, date, title, artist, ... */
            s->a[s->n].title = word((CFArrayRef)row, 2);
            s->a[s->n].artist = word((CFArrayRef)row, 3);
        }
        if (!s->a[s->n].title)
            s->a[s->n].title = CFStringCreateWithSubstring(0, file, CFRangeMake(0, CFStringFind(file, CFSTR("."), kCFCompareBackwards).location));
        s->n++;
    }
    if (d)
        (void)closedir(d);
    if (all)
        CFRelease(all);
    if (s && (small = realloc(s, sizeof *s + (size_t)s->n * sizeof s->a[0])))
        s = small;
    dispatch_async_f(dispatch_get_main_queue(), s, came);
}

void songs_prepare(void)
{
    if (!on || reading || !pthread_main_np())
        return;
    if (songs) {
        keep();
        return;
    }
    reading = 1;
    dispatch_async_f(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), 0, read_names);
}

/* ---- the section ---- */
static id make(const char *cls)
{
    id a = ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass(cls), sel_registerName("alloc"));

    return ((id (*)(id, SEL))objc_msgSend)(a, sel_registerName("init"));
}

static int add_song(id section, int i)
{
    CFStringRef part = CFURLCreateStringByAddingPercentEscapes(0, songs->a[i].file, 0, CFSTR("/?#&=%+;:@"), kCFStringEncodingUTF8), url;
    id r;

    if (!part)
        return 0;
    url = CFStringCreateWithFormat(0, 0, CFSTR(LINK "%@"), part);
    CFRelease(part);
    if (!url)
        return 0;
    if ((r = make("SPSearchResult"))) {
        SET(R_TITLE, r, songs->a[i].title);
        if (songs->a[i].artist)
            SET(R_SUB, r, songs->a[i].artist);
        SET(R_URL, r, url);
        SET(S_ADD, section, r);
        CFRelease(r);
    }
    CFRelease(url);
    return r != 0;
}

/* first the titles that begin with the words, then all others with them in title or artist. A longer query never finds more than its beginning did:
 * the agent does not ask again for "abc" when "ab" found nothing */
static id fitting(CFStringRef wanted)
{
    enum { HOW = kCFCompareCaseInsensitive | kCFCompareDiacriticInsensitive };
    CFMutableStringRef q;
    id section = 0;
    int pass, i, n = 0;

    if (!songs || !wanted || !(q = CFStringCreateMutableCopy(0, 0, wanted)))
        return 0;
    CFStringTrimWhitespace(q);
    for (pass = 0; CFStringGetLength(q) && pass < 2; pass++)
        for (i = 0; i < songs->n && n < SHOWN; i++) {
            CFIndex at = CFStringFind(songs->a[i].title, q, HOW).location;
            int fits = pass ? at > 0 || (at < 0 && songs->a[i].artist && CFStringFind(songs->a[i].artist, q, HOW).location >= 0) : !at;

            if (!fits)
                continue;
            if (!section) {
                if (!(section = make("SPSearchResultSection")))
                    break;
                ((void (*)(id, SEL, unsigned))objc_msgSend)(section, need[S_DOMAIN].name, MUSIC);
                SET(S_APP, section, CFSTR("com.apple.mobileipod"));
            }
            n += add_song(section, i);
        }
    CFRelease(q);
    if (section && !n) {
        CFRelease(section);
        section = 0;
    }
    return section;
}

static int wants_music(id agent)                        /* Settings > General > Spotlight Search */
{
    CFTypeRef all = GET(DOMAINS, agent);
    CFIndex i;
    int d;

    if (!all)
        return 1;
    for (i = 0; i < CFArrayGetCount((CFArrayRef)all); i++) {
        CFTypeRef x = CFArrayGetValueAtIndex((CFArrayRef)all, i);

        if (CFGetTypeID(x) == CFNumberGetTypeID() && CFNumberGetValue((CFNumberRef)x, kCFNumberIntType, &d) && d == MUSIC)
            return 1;
    }
    return 0;
}

static void done(id self, SEL _cmd, id query)
{
    int early;

    if (on && !songs && !waited && query && pthread_main_np() && object_getIvar(self, token) == query) {
        songs_prepare();
        if (reading) {                                  /* the first letters: the answer ends when the names are there, a moment later */
            go_on();                                    /* an older one: its query is over, Apple's code sees that */
            late_agent = (id)CFRetain(self);
            late_query = (id)CFRetain(query);
            return;
        }
    }
    early = on && !songs;
    if (on && query && pthread_main_np() && object_getIvar(self, token) == query && *(unsigned *)(void *)((char *)self + ivar_getOffset(group)) + 2 <= GROUPS) {
        CFMutableArrayRef sections = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);     /* Apple's code takes sections out of it */

        if (sections) {
            id section = wants_music(self) ? fitting((CFStringRef)GET(TEXT, self)) : 0;

            if (section) {
                CFArrayAppendValue(sections, section);
                CFRelease(section);
            }
            SET(ADD, self, sections);
            CFRelease(sections);
        }
        if (songs)
            keep();
        else
            songs_prepare();                            /* for the next letter */
    }
    ((void (*)(id, SEL, id))need[DONE].imp)(self, _cmd, query);
    if (early && pthread_main_np()) {                   /* "ab" found nothing, but the songs were not read yet: do ask again for "abc" */
        id was = object_getIvar(self, nothing);

        if (was) {
            object_setIvar(self, nothing, 0);
            CFRelease(was);
        }
    }
}

/* a chosen row is told to the service, for its best hits; it would look for ours in the iTunes library */
static void chosen(id self, SEL _cmd, id what, unsigned domain, id query)
{
    if (domain == MUSIC && what && CFGetTypeID((CFTypeRef)what) == CFStringGetTypeID() && CFStringHasPrefix((CFStringRef)what, CFSTR(LINK)))
        return;
    ((void (*)(id, SEL, id, unsigned, id))need[CHOSEN].imp)(self, _cmd, what, domain, query);
}

static void launched(CFNotificationCenterRef c, void *o, CFStringRef n, const void *obj, CFDictionaryRef info)
{
    static int once;
    Class agent = (Class)objc_getClass("SPSearchAgent");
    int i;

    (void)c, (void)o, (void)n, (void)obj, (void)info;
    if (once++ || extras_held())
        return;
    for (i = 0; i < COUNT; i++) {
        Class k = (Class)objc_getClass(need[i].cls);
        const char *types;

        need[i].name = sel_registerName(need[i].sel);
        need[i].method = k ? class_getInstanceMethod(k, need[i].name) : 0;
        types = need[i].method ? method_getTypeEncoding(need[i].method) : 0;
        need[i].imp = need[i].method ? method_getImplementation(need[i].method) : 0;
        if (!types || !need[i].imp || strcmp(types, need[i].types) || (i <= CHOSEN && class_getInstanceMethod(class_getSuperclass(k), need[i].name) == need[i].method)) {
            syslog(LOG_NOTICE, "leo-songs: off, this system differs: %s", need[i].sel);
            return;
        }
    }
    token = class_getInstanceVariable(agent, "_currentToken");
    group = class_getInstanceVariable(agent, "_latestCurrentReplacementGroup");
    nothing = class_getInstanceVariable(agent, "_prefixWithNoResults");
    if (!token || !group || !nothing || strcmp(ivar_getTypeEncoding(group), "I")) {
        syslog(LOG_NOTICE, "leo-songs: off, the search agent differs");
        return;
    }
    (void)method_setImplementation(need[DONE].method, (IMP)done);
    (void)method_setImplementation(need[CHOSEN].method, (IMP)chosen);
    on = 1;
}

__attribute__((constructor)) static void start(void)
{
    CFNotificationCenterAddObserver(CFNotificationCenterGetLocalCenter(), &on, launched, CFSTR("UIApplicationDidFinishLaunchingNotification"), 0,
        CFNotificationSuspensionBehaviorDeliverImmediately);
}
