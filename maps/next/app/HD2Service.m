#import "HD2Service.h"
#import "http.h"
#import "tls.h"

static BOOL Finite(degrees d) { return isfinite(d.lat) && isfinite(d.lon) && fabs(d.lat) <= 90 && fabs(d.lon) <= 180; }
static NSString *Text(id x) { return [x isKindOfClass:[NSString class]] && [x length] ? x : nil; }
static NSDictionary *Dict(id x) { return [x isKindOfClass:[NSDictionary class]] ? x : nil; }
static NSArray *List(id x) { return [x isKindOfClass:[NSArray class]] ? x : nil; }
static double Number(id x) { return [x isKindOfClass:[NSNumber class]] ? [x doubleValue] : NAN; }

// [lon, lat]
static degrees Pair(id x) {
    NSArray *a = List(x);
    degrees d = { NAN, NAN };
    if (a.count >= 2) { d.lon = Number(a[0]); d.lat = Number(a[1]); }
    return d;
}

#pragma mark - Place

@implementation HD2Place

- (NSString *)title {
    if (self.here) return L(@"Current Location");
    if (self.dropped) return L(@"Dropped Pin");
    return self.name ?: self.lines.count ? self.name ?: self.lines[0] : [NSString stringWithFormat:@"%.5f, %.5f", self.at.lat, self.at.lon];
}

- (NSString *)subtitle {
    NSMutableArray *a = [NSMutableArray array];
    if (self.dropped && self.name) [a addObject:self.name];
    for (NSString *s in self.lines) if (![s isEqualToString:self.title] && ![a containsObject:s]) [a addObject:s];
    return a.count ? [a componentsJoinedByString:@", "] : nil;
}

- (NSDictionary *)stored {
    NSMutableDictionary *d = [NSMutableDictionary dictionaryWithObjectsAndKeys:@(self.at.lat), @"lat", @(self.at.lon), @"lon", nil];
    if (self.name) d[@"name"] = self.name;
    if (self.lines) d[@"lines"] = self.lines;
    if (self.country) d[@"country"] = self.country;
    if (self.dropped) d[@"dropped"] = @YES;
    d[@"box"] = @[ @(self.low.lat), @(self.low.lon), @(self.high.lat), @(self.high.lon) ];
    return d;
}

+ (HD2Place *)placeFrom:(NSDictionary *)d {
    if (!Dict(d)) return nil;
    HD2Place *p = [HD2Place new];
    degrees at = { Number(d[@"lat"]), Number(d[@"lon"]) };
    if (!Finite(at)) return nil;
    p.at = p.low = p.high = at;
    p.name = Text(d[@"name"]);
    NSMutableArray *lines = [NSMutableArray array];
    for (id s in List(d[@"lines"])) if (Text(s)) [lines addObject:s];
    p.lines = lines;
    p.country = Text(d[@"country"]);
    p.dropped = Number(d[@"dropped"]) == 1;
    NSArray *b = List(d[@"box"]);
    if (b.count == 4) {
        degrees l = { Number(b[0]), Number(b[1]) }, h = { Number(b[2]), Number(b[3]) };
        if (Finite(l) && Finite(h)) { p.low = l; p.high = h; }
    }
    return p;
}

// One "feature" of Photon's answer
+ (HD2Place *)placeFromFeature:(id)f {
    NSDictionary *p = Dict(Dict(f)[@"properties"]);
    HD2Place *r = [HD2Place new];
    degrees at = Pair(Dict(Dict(f)[@"geometry"])[@"coordinates"]);
    if (!p || !Finite(at)) return nil;
    r.at = r.low = r.high = at;
    r.name = Text(p[@"name"]);
    r.country = Text(p[@"country"]);
    NSMutableArray *lines = [NSMutableArray array];
    NSString *street = Text(p[@"street"]), *house = Text(p[@"housenumber"]), *code = Text(p[@"postcode"]), *cc = Text(p[@"countrycode"]);
    NSString *city = Text(p[@"city"]) ?: Text(p[@"district"]) ?: Text(p[@"county"]), *state = Text(p[@"state"]);
    BOOL first = [@[ @"US", @"GB", @"CA", @"AU", @"NZ", @"IE", @"FR", @"MY", @"SG", @"IN", @"ZA", @"PH" ] containsObject:cc ?: @""];       // the number stands before the street
    if (street) [lines addObject:!house ? street : first ? [NSString stringWithFormat:@"%@ %@", house, street] : [NSString stringWithFormat:@"%@ %@", street, house]];
    if ([city isEqualToString:r.name ?: @""]) city = nil;
    if (city || code) [lines addObject:city && code ? [NSString stringWithFormat:first && ![cc isEqualToString:@"MY"] && ![cc isEqualToString:@"FR"] ? @"%2$@ %1$@" : @"%1$@ %2$@", code, city] : city ?: code];
    if (state && ![state isEqualToString:city ?: @""] && ![state isEqualToString:r.name ?: @""]) [lines addObject:state];
    if (r.country && ![r.country isEqualToString:r.name ?: @""]) [lines addObject:r.country];
    r.lines = lines;
    NSArray *e = List(p[@"extent"]);                    // west, north, east, south
    if (e.count == 4) {
        degrees l = { Number(e[3]), Number(e[0]) }, h = { Number(e[1]), Number(e[2]) };
        if (Finite(l) && Finite(h) && l.lat <= at.lat && at.lat <= h.lat && l.lon <= at.lon && at.lon <= h.lon) {
            // a country with islands across the ocean: the part around its middle counts, not the ocean
            double up = h.lat - at.lat, down = at.lat - l.lat, east = h.lon - at.lon, west = at.lon - l.lon;
            if (MAX(up, down) > 10 && MAX(up, down) > 4 * MIN(up, down)) up = down = MAX(1, MIN(up, down) * 1.5);
            if (MAX(east, west) > 15 && MAX(east, west) > 4 * MIN(east, west)) east = west = MAX(1.5, MIN(east, west) * 1.5);
            l.lat = MAX(l.lat, at.lat - down); h.lat = MIN(h.lat, at.lat + up);
            l.lon = MAX(l.lon, at.lon - west); h.lon = MIN(h.lon, at.lon + east);
            r.low = l;
            r.high = h;
        }
    }
    return r;
}

@end

#pragma mark - Way

@implementation HD2Step
@end

@implementation HD2Route {
    NSMutableData *_line;
}

- (const spot *)points { return _line.bytes; }
- (int)count { return (int)(_line.length / sizeof(spot)); }

// What a step says. The road stands in a line of its own, so that no language has to bend it.
static void Words(HD2Step *s, NSDictionary *m) {
    NSString *type = Text(m[@"type"]) ?: @"", *turn = Text(m[@"modifier"]) ?: @"";
    static NSDictionary *said, *drawn;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        said = @{ @"left": L(@"Turn left"), @"right": L(@"Turn right"), @"slight left": L(@"Bear left"), @"slight right": L(@"Bear right"), @"sharp left": L(@"Turn sharp left"),
                  @"sharp right": L(@"Turn sharp right"), @"straight": L(@"Continue straight"), @"uturn": L(@"Make a U-turn") };
        drawn = @{ @"left": @"Step-left", @"right": @"Step-right", @"slight left": @"Step-bearleft", @"slight right": @"Step-bearright", @"sharp left": @"Step-left",
                   @"sharp right": @"Step-right", @"uturn": @"Step-uturn" };
    });
    BOOL left = [turn hasSuffix:@"left"], right = [turn hasSuffix:@"right"];
    s.picture = drawn[turn] ?: @"Step-straight";
    s.what = said[turn] ?: L(@"Continue straight");
    if ([type isEqualToString:@"depart"]) { s.what = L(@"Start"); s.picture = @"Step-straight"; }
    else if ([type isEqualToString:@"arrive"]) {
        s.what = left ? L(@"Your destination is on the left") : right ? L(@"Your destination is on the right") : L(@"You have arrived");
        s.picture = @"Step-arrive";
    } else if ([type isEqualToString:@"roundabout"] || [type isEqualToString:@"rotary"]) {
        double n = Number(m[@"exit"]);
        s.what = n >= 1 && n < 30 ? [NSString stringWithFormat:L(@"Roundabout: take exit %d"), (int)n] : L(@"Enter the roundabout");
        s.picture = @"Step-roundabout";
    } else if ([type isEqualToString:@"exit roundabout"] || [type isEqualToString:@"exit rotary"]) { s.what = L(@"Leave the roundabout"); s.picture = @"Step-roundabout"; }
    else if ([type isEqualToString:@"fork"] || [type isEqualToString:@"end of road"]) {
        if ([type isEqualToString:@"fork"] && (left || right)) { s.what = left ? L(@"Keep left") : L(@"Keep right"); s.picture = left ? @"Step-bearleft" : @"Step-bearright"; }
    } else if ([type isEqualToString:@"merge"]) s.what = L(@"Merge");
    else if ([type isEqualToString:@"on ramp"]) s.what = L(@"Take the ramp");
    else if ([type isEqualToString:@"off ramp"]) s.what = L(@"Take the exit");
}

// The first way of OSRM's answer
+ (HD2Route *)routeFrom:(id)json {
    NSDictionary *way = Dict(List(Dict(json)[@"routes"]).count ? [Dict(json)[@"routes"] objectAtIndex:0] : nil);
    HD2Route *r = [HD2Route new];
    NSMutableData *line = [NSMutableData data];
    NSMutableArray *steps = [NSMutableArray array];
    for (id leg in List(way[@"legs"])) for (id step in List(Dict(leg)[@"steps"])) {
        NSDictionary *d = Dict(step), *m = Dict(d[@"maneuver"]);
        const char *t = Text(d[@"geometry"]).UTF8String;
        HD2Step *s = [HD2Step new];
        s.at = Pair(m[@"location"]);
        if (!m || !Finite(s.at)) continue;
        s.road = Text(d[@"name"]) ?: Text(d[@"ref"]);
        s.metres = MAX(0, isfinite(Number(d[@"distance"])) ? Number(d[@"distance"]) : 0);
        Words(s, m);
        [steps addObject:s];
        int n = t ? polyline(t, NULL, 0) : 0;
        if (n <= 0 || line.length > 400000 * sizeof(spot)) continue;
        NSMutableData *part = [NSMutableData dataWithLength:(NSUInteger)n * sizeof(degrees)];
        degrees *p = part.mutableBytes;
        n = polyline(t, p, n);
        for (int i = 0; i < n; i++) { spot q = spot_of(p[i]); [line appendBytes:&q length:sizeof q]; }
    }
    int n = (int)(line.length / sizeof(spot));
    if (steps.count < 2 || n < 2) return nil;
    r->_line = line;
    r.steps = steps;
    r.metres = Number(way[@"distance"]);
    r.seconds = Number(way[@"duration"]);
    if (!isfinite(r.metres) || !isfinite(r.seconds)) return nil;
    const spot *p = line.bytes;
    r->_low = r->_high = p[0];
    for (int i = 1; i < n; i++) {
        r->_low.x = MIN(r->_low.x, p[i].x); r->_low.y = MIN(r->_low.y, p[i].y);
        r->_high.x = MAX(r->_high.x, p[i].x); r->_high.y = MAX(r->_high.y, p[i].y);
    }
    return r;
}

@end

static NSString *Decimal(double v, int places) {
    NSNumberFormatter *f = [NSNumberFormatter new];
    f.numberStyle = NSNumberFormatterDecimalStyle;
    f.maximumFractionDigits = f.minimumFractionDigits = (NSUInteger)places;
    return [f stringFromNumber:@(v)];
}

NSString *HD2Distance(double m) {
    if ([[[NSLocale currentLocale] objectForKey:NSLocaleUsesMetricSystem] boolValue]) {
        if (m < 995) return [NSString stringWithFormat:L(@"%@ m"), Decimal(m < 100 ? round(m / 5) * 5 : round(m / 10) * 10, 0)];
        return [NSString stringWithFormat:L(@"%@ km"), Decimal(m / 1000, m < 99500 ? 1 : 0)];
    }
    double miles = m / 1609.344;
    if (miles < 0.19) return [NSString stringWithFormat:L(@"%@ ft"), Decimal(round(m / 0.3048 / 50) * 50, 0)];
    return [NSString stringWithFormat:L(@"%@ mi"), Decimal(miles, miles < 99.5 ? 1 : 0)];
}

NSString *HD2Duration(double s) {
    int min = MAX(1, (int)(s / 60 + 0.5));
    if (min < 60) return [NSString stringWithFormat:L(@"%d min"), min];
    return min % 60 ? [NSString stringWithFormat:L(@"%d h %d min"), min / 60, min % 60] : [NSString stringWithFormat:L(@"%d h"), min / 60];
}

#pragma mark - Service

@implementation HD2Service {
    dispatch_queue_t _one;                              // one question after the other
    http_line *_line;
    double _last;                                       // no two questions within a second: that is what the servers ask for
    int _finds, _names, _ways;
    volatile int _left;
    NSMutableDictionary *_found;                        // answers of today: nothing is asked twice
}

+ (NSString *)address:(NSString *)name {
    static NSDictionary *plain;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ plain = [NSDictionary dictionaryWithContentsOfFile:[[NSBundle mainBundle] pathForResource:@"services" ofType:@"plist"]]; });
    return Text([[NSUserDefaults standardUserDefaults] objectForKey:[@"Service" stringByAppendingString:name]]) ?: Text(plain[name]) ?: @"";
}

- (instancetype)init {
    if ((self = [super init])) {
        _one = dispatch_queue_create("org.htcleo.maps.service", NULL);
        _found = [NSMutableDictionary dictionary];
        _line = http_new([HD2Service address:@"Agent"].UTF8String);
    }
    return self;
}

- (void)dealloc { http_free(_line); }
- (void)left { _left++; }

static NSString *Escaped(NSString *s) {
    char b[1600];
    const char *u = [s precomposedStringWithCanonicalMapping].UTF8String;
    return u && url_word(u, b, sizeof b) >= 0 ? [NSString stringWithUTF8String:b] : nil;
}

// STILL says, on the queue, whether anybody waits for it yet
- (void)ask:(NSString *)url still:(BOOL (^)(void))still done:(void (^)(id json, int status))done {
    dispatch_async(_one, ^{
        double rest = self->_last + 1.1 - wall();
        if (rest > 0 && rest < 2) usleep((useconds_t)(rest * 1e6));
        if (!still()) return;
        http_answer a;
        int left = self->_left, status = http_get(self->_line, url.UTF8String ?: "", NULL, 0, 25, 6 << 20, NULL, &a);
        if (status < 0 && left != self->_left && still()) {
            usleep(1100000);
            status = http_get(self->_line, url.UTF8String ?: "", NULL, 0, 25, 6 << 20, NULL, &a);
        }
        self->_last = wall();
        id json = nil;
        if (a.data && a.bytes) json = [NSJSONSerialization JSONObjectWithData:[NSData dataWithBytesNoCopy:a.data length:(NSUInteger)a.bytes freeWhenDone:YES] options:0 error:NULL];
        else free(a.data);
        if (status == 200 && !json) status = -3;
        dispatch_async(dispatch_get_main_queue(), ^{ done(json, status); });
    });
}

// The names of places: the service knows three languages, else the names as they are written there
static NSString *Language(void) {
    NSString *l = [NSLocale preferredLanguages].count ? [NSLocale preferredLanguages][0] : @"en";
    return [@[ @"en", @"de", @"fr" ] containsObject:l] ? l : @"default";
}

- (void)find:(NSString *)text near:(degrees)c zoom:(double)zoom done:(void (^)(NSArray *, int))done {
    int mine = ++_finds;
    NSString *word = Escaped(text);
    if (!word.length) { done(nil, -3); return; }
    // only roughly where the map is, not where the phone is: a tenth of a degree, about ten kilometres
    NSString *url = [NSString stringWithFormat:@"%@?q=%@&limit=10&lang=%@&lat=%.1f&lon=%.1f&zoom=%d", [HD2Service address:@"Search"], word, Language(), c.lat, c.lon, MIN(12, level_of(zoom))];
    if (_found[url]) { done(_found[url], 200); return; }
    __weak HD2Service *me = self;
    [self ask:url still:^BOOL { HD2Service *s = me; return s && s->_finds == mine; } done:^(id json, int status) {
        HD2Service *s = me;
        if (!s || s->_finds != mine) return;
        NSMutableArray *all = [NSMutableArray array];
        for (id f in List(Dict(json)[@"features"])) {
            HD2Place *p = [HD2Place placeFromFeature:f];
            BOOL twice = NO;
            for (HD2Place *q in all) twice |= metres_between(p.at, q.at) < 60 && [p.title isEqualToString:q.title];     // a street in pieces
            if (p && !twice) [all addObject:p];
        }
        if (status == 200) {
            if (s->_found.count > 60) [s->_found removeAllObjects];
            s->_found[url] = all;
        }
        done(status == 200 ? all : nil, status);
    }];
}

- (void)nameOf:(degrees)at done:(void (^)(HD2Place *))done {
    int mine = ++_names;
    NSString *url = [NSString stringWithFormat:@"%@?lat=%.5f&lon=%.5f&limit=1&lang=%@", [HD2Service address:@"Reverse"], at.lat, at.lon, Language()];
    __weak HD2Service *me = self;
    [self ask:url still:^BOOL { HD2Service *s = me; return s && s->_names == mine; } done:^(id json, int status) {
        HD2Service *s = me;
        NSArray *f = List(Dict(json)[@"features"]);
        if (s && s->_names == mine) done(status == 200 && f.count ? [HD2Place placeFromFeature:f[0]] : nil);
    }];
}

- (void)forgetWay { _ways++; }

- (void)wayFrom:(HD2Place *)a to:(HD2Place *)b by:(HD2By)by done:(void (^)(HD2Route *, int))done {
    int mine = ++_ways;
    NSString *base = [HD2Service address:by == HD2Car ? @"Car" : by == HD2Foot ? @"Foot" : @"Bike"];
    NSString *url = [NSString stringWithFormat:@"%@%.5f,%.5f;%.5f,%.5f?overview=false&geometries=polyline&steps=true", base, a.at.lon, a.at.lat, b.at.lon, b.at.lat];
    __weak HD2Service *me = self;
    [self ask:url still:^BOOL { HD2Service *s = me; return s && s->_ways == mine; } done:^(id json, int status) {
        HD2Service *s = me;
        if (!s || s->_ways != mine) return;
        HD2Route *r = status == 200 ? [HD2Route routeFrom:json] : nil;
        r.from = a;
        r.to = b;
        r.by = by;
        done(r, status == 200 && !r ? 404 : status);
    }];
}

@end
