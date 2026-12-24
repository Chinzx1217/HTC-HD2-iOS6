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

static NSArray *Dictionaries(NSString *key) {
    NSArray *a = [[NSUserDefaults standardUserDefaults] arrayForKey:key] ?: @[];
    return [a filteredArrayUsingPredicate:[NSPredicate predicateWithBlock:^BOOL(id d, NSDictionary *b) { return [d isKindOfClass:[NSDictionary class]] && d[@"i"] && d[@"t"]; }]];
}

static NSArray *Videos(NSString *key) {
    NSMutableArray *r = [NSMutableArray array];
    for (NSDictionary *d in Dictionaries(key)) {
        HD2Video *v = [HD2Video new];
        v.ident = d[@"i"]; v.title = d[@"t"]; v.uploader = d[@"u"]; v.about = d[@"a"]; v.owner = d[@"o"]; v.added = d[@"d"];
        v.length = [d[@"l"] doubleValue];
        v.views = [d[@"v"] longLongValue];
        [r addObject:v];
    }
    return r;
}

+ (void)put:(HD2Video *)video key:(NSString *)key on:(BOOL)on {
    NSMutableArray *a = [Dictionaries(key) mutableCopy];
    for (NSInteger i = (NSInteger)a.count - 1; i >= 0; i--) if ([a[(NSUInteger)i][@"i"] isEqual:video.ident]) [a removeObjectAtIndex:(NSUInteger)i];
    if (on) [a insertObject:Kept(video) atIndex:0];
    if (a.count > 100 && [key isEqualToString:HistoryKey]) [a removeLastObject];
    [[NSUserDefaults standardUserDefaults] setObject:a forKey:key];
    [[NSUserDefaults standardUserDefaults] synchronize];
}

+ (NSArray *)favorites { return Videos(FavoritesKey); }
+ (NSArray *)history { return Videos(HistoryKey); }
+ (BOOL)isFavorite:(HD2Video *)video { return [[Dictionaries(FavoritesKey) valueForKey:@"i"] containsObject:video.ident]; }
+ (void)setFavorite:(BOOL)on video:(HD2Video *)video { [self put:video key:FavoritesKey on:on]; }
+ (void)watched:(HD2Video *)video { [self put:video key:HistoryKey on:YES]; }

+ (void)clearHistory {
    [[NSUserDefaults standardUserDefaults] removeObjectForKey:HistoryKey];
    [[NSUserDefaults standardUserDefaults] synchronize];
}

@end
