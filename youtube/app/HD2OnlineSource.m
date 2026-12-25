// YouTube through open yt2009 servers (github.com/ftde0/yt2009), as notPipe does it: the old YouTube feeds and converted films over plain http.
// No login, no cookie, no other name than our own. One server at a time; the next one only if it does not answer.
// The server learns the address of the phone, the search words and the films; the small pictures come from YouTube's own picture server.
#import "HD2OnlineSource.h"
#import "HD2Player.h"
#include "hd2vdec.h"

static NSString *const Servers[] = { @"http://femboy.email:730", @"http://yt2009.tails1154.com:6746" };
enum { SERVERS = 2 };

// Only for the test in the emulator, which has no way out: a file that names a forwarder on the PC. The phone has no such file.
static NSString *TestServer(void) {
    static NSString *t;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ t = [[NSString stringWithContentsOfFile:@"/var/mobile/Media/Films/youtube-test.txt" encoding:NSUTF8StringEncoding error:NULL] stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]; });
    return t;
}
static NSString *Base(int server) { return [TestServer() componentsSeparatedByString:@" "][0] ?: Servers[server]; }
static NSString *const QualityKey = @"HD2Quality", *const ServerKey = @"HD2Server";
static NSString *const Paths[HD2Qualities] = { nil, @"/http_3gp?v=", @"/http_3gp_288?v=", @"/channel_fh264_getvideo?v=", @"/get_480?video_id=" };    // 176x144, 352x288, 640x360, 854x480

@implementation HD2OnlineSource {
    NSOperationQueue *_lists, *_pictures;
    NSCache *_stills;
}

static volatile int First;                          // the server that answered last

- (instancetype)init {
    if ((self = [super init])) {
        First = [[NSUserDefaults standardUserDefaults] integerForKey:ServerKey] == 1;
        _lists = [NSOperationQueue new];
        _lists.maxConcurrentOperationCount = 2;
        _pictures = [NSOperationQueue new];
        _pictures.maxConcurrentOperationCount = 3;
        _stills = [NSCache new];
        _stills.countLimit = 60;                    // 43 KB each
        [_pictures addOperationWithBlock:^{ [HD2Store tidy]; }];
    }
    return self;
}

+ (double)limits {                                  // the test file may shorten the time limits: "http://... 0.05"
    NSArray *t = [TestServer() componentsSeparatedByString:@" "];
    return t.count > 1 && [t[1] doubleValue] > 0 ? [t[1] doubleValue] : 1;
}

+ (HD2Quality)quality {
    int q = (int)[[NSUserDefaults standardUserDefaults] integerForKey:QualityKey];
    return q > 0 && q < HD2Qualities && [self nameOf:(HD2Quality)q] ? (HD2Quality)q : HD2Automatic;
}

+ (void)setQuality:(HD2Quality)quality { [[NSUserDefaults standardUserDefaults] setInteger:quality forKey:QualityKey]; }

+ (NSString *)nameOf:(HD2Quality)quality {
    switch (quality) {
        case HD2Automatic: return L(@"Automatic");
        case HD2Small: return tube_has_amr() ? L(@"Small (slow connection)") : nil;
        case HD2Normal: return L(@"Normal");
        case HD2Better: return L(@"Better quality");
        default: return hd2vdec_there() ? L(@"High quality (480p)") : nil;      // far too much without the video decoder of the phone
    }
}

- (BOOL)fills:(HD2List)list { return list != HD2MostRecent; }       // the servers have nothing in that one

#pragma mark - Lists

static NSString *Escaped(NSString *s) {
    return CFBridgingRelease(CFURLCreateStringByAddingPercentEscapes(NULL, (__bridge CFStringRef)s, NULL, CFSTR("!*'();:@&=+$,/?%#[]\""), kCFStringEncodingUTF8));
}

static NSArray *Videos(const char *xml, BOOL comments) {
    enum { MOST = 50 };
    net_entry *e = malloc(MOST * sizeof *e);
    NSMutableArray *r = [NSMutableArray array];
    NSDateFormatter *day = [NSDateFormatter new];
    day.locale = [[NSLocale alloc] initWithLocaleIdentifier:@"en_US_POSIX"];
    day.dateFormat = @"yyyy-MM-dd";
    int n = e ? net_entries(xml, e, MOST, comments) : 0;
    for (int i = 0; i < n; i++) {
        HD2Video *v = [HD2Video new];
        v.ident = @(e[i].id);
        v.title = [NSString stringWithUTF8String:e[i].title] ?: @"?";
        v.uploader = [NSString stringWithUTF8String:e[i].who];
        v.about = [NSString stringWithUTF8String:e[i].about];
        v.owner = @(e[i].owner);
        v.length = e[i].length;
        v.views = e[i].views;
        if (strlen(e[i].day) >= 10) v.added = [day dateFromString:[@(e[i].day) substringToIndex:10]];
        [r addObject:v];
    }
    free(e);
    return r;
}

// Blocks. nil: no server answers.
static NSArray *Fetch(NSString *path, BOOL comments) {
    int first = First;
    for (int i = 0; i < SERVERS; i++) {
        int s = (first + i) % SERVERS;
        char *d = NULL;
        int status = net_get([Base(s) stringByAppendingString:path].UTF8String, 25, 4 << 20, &d, NULL, NULL, 0);
        NSArray *found = status == 200 && d ? Videos(d, comments) : nil;
        free(d);
        if (found) { First = s; return found; }
    }
    return nil;
}

static NSArray *Search(NSString *words) { return Fetch([@"/feeds/api/videos?max-results=25&q=" stringByAppendingString:Escaped(words)], NO); }

static void Add(NSMutableArray *to, NSMutableSet *seen, HD2Video *v) {
    if (!v || [seen containsObject:v.ident]) return;
    [seen addObject:v.ident];
    [to addObject:v];
}

// YouTube's own related list; if that is short, a search for the first words of the title fills it.
static NSArray *Like(HD2Video *v) {
    NSArray *own = Fetch([NSString stringWithFormat:@"/feeds/api/videos/%@/related?flags=innertube-related", v.ident], NO);
    NSMutableSet *seen = [NSMutableSet setWithObject:v.ident];
    NSMutableArray *r = [NSMutableArray array];
    for (HD2Video *x in own) Add(r, seen, x);
    if (own && r.count < 5) {
        NSArray *words = [v.title componentsSeparatedByString:@" "];
        for (HD2Video *x in Search([[words subarrayWithRange:NSMakeRange(0, MIN(4u, words.count))] componentsJoinedByString:@" "])) Add(r, seen, x);
    }
    return own ? r : nil;
}

// The start page: what goes with the last three films that were watched, then what is popular now (the list notPipe shows), then YouTube's old picks.
// The server is asked about one film at a time and never gets the history as a whole.
// FIRST gets the popular ones at once: with the rest it is up to eight questions one after another.
static NSArray *StartPage(NSArray *watched, void (^first)(NSArray *)) {
    NSArray *now = Fetch(@"/feeds/api/standardfeeds/most_popular?flags=hype-homepage", NO);
    if (now.count && first) first(now);
    NSMutableArray *r = [NSMutableArray array], *likes = [NSMutableArray array];
    NSMutableSet *seen = [NSMutableSet set];
    for (HD2Video *v in watched) [seen addObject:v.ident];
    for (NSUInteger i = 0; i < MIN(3u, watched.count); i++) {
        NSArray *l = Like(watched[i]);
        if (!l) break;
        [likes addObject:l];
    }
    for (NSUInteger n = 0; n < 6; n++) for (NSArray *l in likes) if (n < l.count) Add(r, seen, l[n]);
    for (HD2Video *v in now) Add(r, seen, v);
    NSArray *picks = Fetch(@"/feeds/api/standardfeeds/recently_featured", NO);
    for (HD2Video *v in picks) Add(r, seen, v);
    return now || picks ? r : nil;
}

- (void)find:(NSArray *(^)(void))how done:(HD2Found)done {
    [_lists addOperationWithBlock:^{
        NSArray *found = how();
        dispatch_async(dispatch_get_main_queue(), ^{ done(found, found ? nil : L(@"The server does not answer. Check the network or try again later.")); });
    }];
}

- (void)videosIn:(HD2List)list text:(NSString *)text done:(HD2Found)done {
    NSArray *watched = [HD2Store history], *old = list <= HD2MostViewed ? [HD2Store kept:list] : nil;
    if (old.count) done(old, nil);
    if (list <= HD2MostViewed) {
        HD2Found all = done;
        done = ^(NSArray *videos, NSString *why) {
            if (videos.count) dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_LOW, 0), ^{ [HD2Store keep:videos list:list]; });
            all(videos, why);
        };
    }
    if (list == HD2Featured) [self find:^{
        return StartPage(watched, old.count ? nil : ^(NSArray *some) { dispatch_async(dispatch_get_main_queue(), ^{ done(some, nil); }); });
    } done:done];
    else if (list == HD2MostViewed) [self find:^{
        return [Fetch(@"/feeds/api/standardfeeds/most_popular", NO) sortedArrayWithOptions:NSSortStable usingComparator:^NSComparisonResult(HD2Video *a, HD2Video *b) { return [@(b.views) compare:@(a.views)]; }];
    } done:done];
    else if (list == HD2Search && text.length) [self find:^{ return Search(text); } done:done];
    else done(list == HD2Favorites ? [HD2Store favorites] : list == HD2History ? watched : @[], nil);
}

- (void)videosLike:(HD2Video *)video done:(HD2Found)done { [self find:^{ return Like(video); } done:done]; }

- (void)videosBy:(HD2Video *)video done:(HD2Found)done {
    [self find:^{ return Fetch([NSString stringWithFormat:@"/feeds/api/users/%@/uploads", Escaped(video.owner)], NO); } done:done];
}

- (void)commentsOn:(HD2Video *)video done:(HD2Found)done {
    [self find:^{ return Fetch([NSString stringWithFormat:@"/feeds/api/videos/%@/comments", video.ident], YES); } done:done];
}

- (void)freeMemory { [_stills removeAllObjects]; }

- (void)stillOf:(HD2Video *)video done:(void (^)(UIImage *))done {
    NSString *ident = video.ident;
    UIImage *ready = [_stills objectForKey:ident];
    if (ready) { done(ready); return; }
    [_pictures addOperationWithBlock:^{
        UIImage *i = [UIImage imageWithData:[HD2Store still:ident]];
        if (!i) {
            char *d = NULL;
            int n = 0, status = net_get([NSString stringWithFormat:@"%@/vi/%@/default.jpg", TestServer() ?: @"http://i.ytimg.com", ident].UTF8String, 12, 1 << 20, &d, &n, NULL, 0);
            NSData *jpeg = status == 200 && d ? [NSData dataWithBytes:d length:(NSUInteger)n] : nil;
            free(d);
            if ((i = [UIImage imageWithData:jpeg])) [HD2Store keepStill:jpeg of:ident];
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            if (i) [self->_stills setObject:i forKey:ident];
            done(i);
        });
    }];
}

#pragma mark - A film

// The server makes the wanted size if it does not have it yet; that can take minutes. The film, or NULL after SECONDS.
static net_film *Prepare(int server, HD2Quality q, NSString *ident, int seconds) {
    char where[600];
    double began = CFAbsoluteTimeGetCurrent();
    int s = net_get([NSString stringWithFormat:@"%@%@%@", Base(server), Paths[q], ident].UTF8String, seconds, 0, NULL, NULL, where, 1);
    int t = 0;
    net_film *f = s / 100 == 3 ? net_open(where, &t) : NULL;
    NSLog(@"HD2Tube: server %d, quality %d: %d, %d after %.1f s", server, q, s, t, CFAbsoluteTimeGetCurrent() - began);
    return f;
}

// bytes/s of the film's first seconds, from the first bytes on: the way to the server and its slow beginning do not count.
// A server that is clearly fast enough for the film is known after a moment.
static double Speed(net_film *f, double length) {
    double began = CFAbsoluteTimeGetCurrent(), now = began, first = 0;
    int64_t had = 0;
    net_state s;
    do {
        usleep(50000);
        net_look(f, &s);
        now = CFAbsoluteTimeGetCurrent();
        if (!first && s.to >= 16384) { first = now; had = s.to; }
        if (first && now - first > 0.4 && (s.to - had) / (now - first) > 1.5 * s.size / (length > 1 ? length : 300)) break;
    } while (now - began < 5 && !(first && now - first > 1.5) && s.to - had < 200000 && s.to < s.size && !s.broken);
    if (s.size && s.to >= s.size) return 1e6;       // all of it is here
    return first && now > first ? (s.to - had) / (now - first) : s.to / (now - began);
}

// Seconds of the film in hand before it begins, by how many times faster than the film the server is. Never the whole film: a slow server means a stop later, not a long wait now.
static double Ahead(double times) { return times > 1.5 ? 2 : times > 1.15 ? 3 : times > 0.9 ? 5 : 8; }

- (void)openVideo:(HD2Video *)video tell:(void (^)(NSString *))tell done:(void (^)(HD2Stream *, NSString *))done {
    NSString *ident = video.ident;
    double length = video.length;
    HD2Quality wanted = [HD2OnlineSource quality];
    dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
        void (^say)(NSString *) = ^(NSString *what) { dispatch_async(dispatch_get_main_queue(), ^{ tell(what); }); };
        net_film *f = NULL;
        double speed = 0;
        int first = First;
        if (wanted == HD2Automatic) {               // 640x360 needs the fewest bytes and is there at once: its first seconds show how fast a server is
            say(L(@"Measuring the connection\u2026"));
            for (int i = 0; i < SERVERS; i++) {     // the one that was good last time; the other one only if this one fails or would stop all the time
                int s = (first + i) % SERVERS;
                net_film *g = Prepare(s, HD2Better, ident, 60);
                if (!g) continue;
                double v = Speed(g, length);
                net_state n;
                net_look(g, &n);
                double each = n.size / (length > 1 ? length : 300);
                if (!f || v > speed * 1.3) { if (f) net_release(f); f = g; speed = v; First = s; }      // the first one has gone on loading: only for a clear gain
                else net_release(g);
                if (speed > each * 0.7) break;
            }
            if (f && speed > 66000 && !hd2vdec_there() && [[NSUserDefaults standardUserDefaults] boolForKey:HD2TooMuchKey]) {        // 640x360 was too much work for this phone: 352x288 has 60 KB/s but is much less; only if the server has it ready
                net_film *g = Prepare(First, HD2Normal, ident, 5);
                if (g) { net_release(f); f = g; }
            }
        } else for (int i = 0; i < SERVERS && !f; i++) {
            int s = (first + i) % SERVERS;
            say(L(@"The server is preparing the video\u2026"));
            f = Prepare(s, wanted, ident, 240);
            if (f) { First = s; speed = Speed(f, length); }
        }
        if (f && wanted != HD2Small) [[NSUserDefaults standardUserDefaults] setInteger:First forKey:ServerKey];
        if (!f && wanted != HD2Automatic && wanted != HD2Better && (f = Prepare(First, HD2Better, ident, 60))) speed = Speed(f, length);
        HD2Stream *stream = nil;
        if (f) {
            net_state n;
            net_look(f, &n);
            double each = n.size / (length > 1 ? length : 300);                         // bytes/s of the film
            stream = [[HD2Stream alloc] initWithFilm:f need:(int)MIN(MIN(1.5e6, n.size / 3), MAX(50000, each * Ahead(speed / each)))];
            say(L(@"Loading\u2026"));
        }
        dispatch_async(dispatch_get_main_queue(), ^{ done(stream, stream ? nil : L(@"The server cannot give this video. Try again later or choose another one.")); });
    });
}

- (void)filmIsPlaying:(BOOL)on { _pictures.maxConcurrentOperationCount = on ? 1 : 3; }       // 3 KB each, for the page below the film

- (NSString *)emptyText:(HD2List)list {
    switch (list) {
        case HD2Favorites: return L(@"No favorites yet. Tap the blue arrow of a video to add it.");
        case HD2History: return L(@"Nothing has been watched yet.");
        case HD2Search: return L(@"No videos found.");
        default: return L(@"The server sent an empty list.");
    }
}

@end
