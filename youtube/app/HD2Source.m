#import "HD2Source.h"

@implementation HD2Video
- (instancetype)init {
    if ((self = [super init])) _stars = _views = -1;
    return self;
}
@end

static NSString *const FavoritesKey = @"HD2Favorites", *const HistoryKey = @"HD2History";

@implementation HD2Store

static NSDictionary *Kept(HD2Video *v) {
    NSMutableDictionary *d = [@{ @"i": v.ident, @"t": v.title, @"l": @(v.length), @"v": @(v.views) } mutableCopy];
    if (v.uploader) d[@"u"] = v.uploader;
    if (v.about) d[@"a"] = v.about;
    if (v.owner) d[@"o"] = v.owner;
    if (v.added) d[@"d"] = v.added;
    return d;
}

static NSArray *Whole(NSArray *a) {
    return [a ?: @[] filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(id d, NSDictionary *b) { return [d isKindOfClass:[NSDictionary class]] && d[@"i"] && d[@"t"]; }]];
}

static NSArray *Dictionaries(NSString *key) { return Whole([[NSUserDefaults standardUserDefaults] arrayForKey:key]); }

static NSArray *Videos(NSArray *dictionaries) {
    NSMutableArray *r = [NSMutableArray array];
    for (NSDictionary *d in dictionaries) {
        HD2Video *v = [HD2Video new];
        v.ident = d[@"i"]; v.title = d[@"t"]; v.uploader = d[@"u"]; v.about = d[@"a"]; v.owner = d[@"o"]; v.added = d[@"d"];
        v.length = [d[@"l"] doubleValue];
        v.views = [d[@"v"] longLongValue];
        [r addObject:v];
    }
    return r;
}

static NSString *Place(NSString *name) {            // in the folder that iOS may empty
    static NSString *folder;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        folder = [NSSearchPathForDirectoriesInDomains(NSCachesDirectory, NSUserDomainMask, YES)[0] stringByAppendingPathComponent:@"org.htcleo.youtube"];
        [[NSFileManager defaultManager] createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:NULL];
    });
    return [folder stringByAppendingPathComponent:name];
}
static NSString *ListName(HD2List list) { return [NSString stringWithFormat:@"list%d.plist", list]; }

+ (NSArray *)kept:(HD2List)list { return Videos(Whole([NSArray arrayWithContentsOfFile:Place(ListName(list))])); }

+ (void)keep:(NSArray *)videos list:(HD2List)list {
    NSMutableArray *a = [NSMutableArray array];
    for (HD2Video *v in videos) if (a.count < 80) [a addObject:Kept(v)];
    [a writeToFile:Place(ListName(list)) atomically:YES];
}

+ (NSData *)still:(NSString *)ident { return [NSData dataWithContentsOfFile:Place([ident stringByAppendingString:@".jpg"])]; }
+ (void)keepStill:(NSData *)jpeg of:(NSString *)ident { [jpeg writeToFile:Place([ident stringByAppendingString:@".jpg"]) atomically:YES]; }

+ (void)tidy {
    NSFileManager *m = [NSFileManager defaultManager];
    NSArray *all = [[m contentsOfDirectoryAtPath:Place(@"") error:NULL] pathsMatchingExtensions:@[ @"jpg" ]];
    if (all.count <= 400) return;
    NSMutableArray *old = [NSMutableArray array];
    for (NSString *n in all) [old addObject:@[ [m attributesOfItemAtPath:Place(n) error:NULL][NSFileModificationDate] ?: [NSDate distantPast], n ]];
    [old sortUsingComparator:^NSComparisonResult(NSArray *a, NSArray *b) { return [a[0] compare:b[0]]; }];
    for (NSUInteger i = 0; i < old.count - 200; i++) [m removeItemAtPath:Place(old[i][1]) error:NULL];
}

+ (void)put:(HD2Video *)video key:(NSString *)key on:(BOOL)on {
    NSMutableArray *a = [Dictionaries(key) mutableCopy];
    for (NSInteger i = (NSInteger)a.count - 1; i >= 0; i--) if ([a[(NSUInteger)i][@"i"] isEqual:video.ident]) [a removeObjectAtIndex:(NSUInteger)i];
    if (on) [a insertObject:Kept(video) atIndex:0];
    if (a.count > 100 && [key isEqualToString:HistoryKey]) [a removeLastObject];
    [[NSUserDefaults standardUserDefaults] setObject:a forKey:key];
    [[NSUserDefaults standardUserDefaults] synchronize];
}

+ (NSArray *)favorites { return Videos(Dictionaries(FavoritesKey)); }
+ (NSArray *)history { return Videos(Dictionaries(HistoryKey)); }
+ (BOOL)isFavorite:(HD2Video *)video { return [[Dictionaries(FavoritesKey) valueForKey:@"i"] containsObject:video.ident]; }
+ (void)setFavorite:(BOOL)on video:(HD2Video *)video { [self put:video key:FavoritesKey on:on]; }
+ (void)watched:(HD2Video *)video { [self put:video key:HistoryKey on:YES]; }

+ (void)clearHistory {
    [[NSUserDefaults standardUserDefaults] removeObjectForKey:HistoryKey];
    [[NSUserDefaults standardUserDefaults] synchronize];
}

@end
