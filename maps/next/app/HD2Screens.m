#import "HD2Screens.h"
#import "HD2MapView.h"

static UIImage *Wide(NSString *name, NSInteger cap) { UIImage *i = Art(name, nil); return [i stretchableImageWithLeftCapWidth:cap topCapHeight:0]; }

static NSDictionary *Ink(BOOL light, CGFloat size) {
    return @{ UITextAttributeFont: [UIFont boldSystemFontOfSize:size], UITextAttributeTextColor: light ? [UIColor whiteColor] : [UIColor colorWithRed:0.29 green:0.31 blue:0.35 alpha:1],
              UITextAttributeTextShadowColor: light ? [UIColor colorWithWhite:0 alpha:0.5] : [UIColor colorWithWhite:1 alpha:0.75],
              UITextAttributeTextShadowOffset: [NSValue valueWithUIOffset:UIOffsetMake(0, light ? -1 : 1)] };
}

void HD2Look(void) {
    UIImage *bar = Art(@"SilverBackground_fromuikit_", nil), *button = Wide(@"NavbarButtonNormal", 5);
    if (!bar || !button) return;                        // then the bars stay blue, and all is still there to be used
    UINavigationBar *n = [UINavigationBar appearance];
    [n setBackgroundImage:bar forBarMetrics:UIBarMetricsDefault];
    [n setTitleTextAttributes:Ink(NO, 20)];
    UIBarButtonItem *b = [UIBarButtonItem appearance];
    [b setBackgroundImage:button forState:UIControlStateNormal barMetrics:UIBarMetricsDefault];
    [b setBackgroundImage:Wide(@"NavbarButtonPressed", 5) forState:UIControlStateHighlighted barMetrics:UIBarMetricsDefault];
    [b setBackgroundImage:Wide(@"SilverDoneButton_fromuikit_", 6) forState:UIControlStateNormal style:UIBarButtonItemStyleDone barMetrics:UIBarMetricsDefault];
    [b setBackgroundImage:Wide(@"SilverDoneButtonPressed_fromuikit_", 6) forState:UIControlStateHighlighted style:UIBarButtonItemStyleDone barMetrics:UIBarMetricsDefault];
    [b setTitleTextAttributes:Ink(NO, 12) forState:UIControlStateNormal];
    UISegmentedControl *s = [UISegmentedControl appearance];
    [s setBackgroundImage:Wide(@"SegmentButtonSilver_fromuikit_", 6) forState:UIControlStateNormal barMetrics:UIBarMetricsDefault];
    [s setBackgroundImage:Wide(@"SegmentButtonHighlightedSilver_fromuikit_", 6) forState:UIControlStateSelected barMetrics:UIBarMetricsDefault];
    [s setDividerImage:Art(@"SegmentDividerSilver_fromuikit_", nil) forLeftSegmentState:UIControlStateNormal rightSegmentState:UIControlStateNormal barMetrics:UIBarMetricsDefault];
    [s setDividerImage:Art(@"SegmentDividerHighlightedSilver_fromuikit_", nil) forLeftSegmentState:UIControlStateSelected rightSegmentState:UIControlStateNormal barMetrics:UIBarMetricsDefault];
    [s setDividerImage:Art(@"SegmentDividerHighlightedSilver_fromuikit_", nil) forLeftSegmentState:UIControlStateNormal rightSegmentState:UIControlStateSelected barMetrics:UIBarMetricsDefault];
    [s setTitleTextAttributes:Ink(NO, 12) forState:UIControlStateNormal];
    [s setTitleTextAttributes:Ink(YES, 12) forState:UIControlStateSelected];
}

UIBarButtonItem *HD2Done(NSString *title, id target, SEL act) {
    UIBarButtonItem *b = title ? [[UIBarButtonItem alloc] initWithTitle:title style:UIBarButtonItemStyleDone target:target action:act]
                               : [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemDone target:target action:act];
    [b setTitleTextAttributes:Ink(YES, 12) forState:UIControlStateNormal];
    return b;
}

// Apple's small signs have different sizes; the words beside them begin at one line
static UIImage *Sign(NSString *ours) {
    static NSMutableDictionary *had;
    static NSDictionary *theirs;
    if (!had) {
        had = [NSMutableDictionary dictionary];
        theirs = @{ @"Row-here.png": @"ListCurrentLoc", @"Row-pin.png": @"SmallPinRed", @"Row-search.png": @"ListSearchGlyph" };
    }
    if (had[ours]) return had[ours];
    UIImage *i = theirs[ours] ? Art(theirs[ours], nil) : nil;
    if (!i) return [UIImage imageNamed:ours];
    UIGraphicsBeginImageContextWithOptions(CGSizeMake(22, 22), NO, i.scale);
    [i drawAtPoint:CGPointMake(floorf((22 - i.size.width) / 2), floorf((22 - i.size.height) / 2))];
    had[ours] = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return had[ours];
}

@implementation HD2Row
+ (HD2Row *)title:(NSString *)title note:(NSString *)note picture:(NSString *)picture {
    HD2Row *r = [HD2Row new];
    r.title = title;
    r.note = note;
    r.picture = picture;
    return r;
}
@end

UITableViewCell *HD2Cell(UITableView *t, HD2Row *r) {
    UITableViewCell *c = [t dequeueReusableCellWithIdentifier:@"row"] ?: [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"row"];
    c.textLabel.text = r.title;
    c.textLabel.font = [UIFont boldSystemFontOfSize:17];
    c.detailTextLabel.text = r.note;
    c.imageView.image = r.picture ? Sign(r.picture) : nil;
    c.accessoryType = UITableViewCellAccessoryNone;
    return c;
}

static HD2Row *RowOf(id what) {
    if ([what isKindOfClass:[HD2Place class]]) {
        HD2Place *p = what;
        return [HD2Row title:p.title note:p.subtitle picture:p.here ? @"Row-here.png" : @"Row-pin.png"];
    }
    return [HD2Row title:what note:nil picture:@"Row-search.png"];
}

#pragma mark - What is kept

@implementation HD2Saved

+ (NSArray *)read:(NSString *)key {
    NSMutableArray *a = [NSMutableArray array];
    for (id x in [[NSUserDefaults standardUserDefaults] arrayForKey:key]) {
        if ([x isKindOfClass:[NSString class]]) [a addObject:x];
        else { HD2Place *p = [HD2Place placeFrom:x]; if (p) [a addObject:p]; }
    }
    return a;
}

+ (void)write:(NSArray *)all key:(NSString *)key {
    NSMutableArray *a = [NSMutableArray array];
    for (id x in all) [a addObject:[x isKindOfClass:[HD2Place class]] ? [(HD2Place *)x stored] : x];
    [[NSUserDefaults standardUserDefaults] setObject:a forKey:key];
    [[NSUserDefaults standardUserDefaults] synchronize];
}

+ (NSArray *)bookmarks {
    NSMutableArray *a = [NSMutableArray array];
    for (id x in [self read:@"Bookmarks"]) if ([x isKindOfClass:[HD2Place class]]) [a addObject:x];
    return a;
}

+ (void)keepBookmarks:(NSArray *)places { [self write:places key:@"Bookmarks"]; }
+ (NSArray *)recent { return [self read:@"Recent"]; }
+ (void)keepRecent:(NSArray *)all { [self write:all key:@"Recent"]; }

static BOOL Same(id a, id b) {
    if ([a isKindOfClass:[NSString class]]) return [b isKindOfClass:[NSString class]] && [a caseInsensitiveCompare:b] == NSOrderedSame;
    return [b isKindOfClass:[HD2Place class]] && metres_between([(HD2Place *)a at], [(HD2Place *)b at]) < 5;
}

+ (void)remember:(id)what {
    if (!what || ([what isKindOfClass:[HD2Place class]] && [(HD2Place *)what here])) return;
    NSMutableArray *a = [NSMutableArray arrayWithObject:what];
    for (id x in [self recent]) if (!Same(x, what) && a.count < 20) [a addObject:x];
    [self keepRecent:a];
}

+ (NSArray *)matching:(NSString *)text {
    NSMutableArray *a = [NSMutableArray array];
    for (id x in [[self recent] arrayByAddingObjectsFromArray:[self bookmarks]]) {
        HD2Row *r = RowOf(x);
        BOOL fits = !text.length || [r.title rangeOfString:text options:NSCaseInsensitiveSearch | NSDiacriticInsensitiveSearch].length || [r.note rangeOfString:text options:NSCaseInsensitiveSearch | NSDiacriticInsensitiveSearch].length;
        for (id y in a) if (Same(x, y)) fits = NO;
        if (fits) [a addObject:x];
    }
    return a;
}

@end

#pragma mark - Bookmarks and recents

@implementation HD2SavedPage {
    void (^_picked)(id);
    NSMutableArray *_all;
    UISegmentedControl *_which;
}

- (instancetype)initWithPicked:(void (^)(id))picked {
    if ((self = [super initWithStyle:UITableViewStylePlain])) _picked = [picked copy];
    return self;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    _which = [[UISegmentedControl alloc] initWithItems:@[ L(@"Bookmarks"), L(@"Recents") ]];
    _which.segmentedControlStyle = UISegmentedControlStyleBar;
    _which.selectedSegmentIndex = [HD2Saved bookmarks].count ? 0 : 1;
    [_which addTarget:self action:@selector(load) forControlEvents:UIControlEventValueChanged];
    self.navigationItem.titleView = _which;
    self.navigationItem.rightBarButtonItem = HD2Done(nil, self, @selector(close));
    [self load];
}

- (void)load {
    BOOL marks = _which.selectedSegmentIndex == 0;
    _all = [(marks ? [HD2Saved bookmarks] : [HD2Saved recent]) mutableCopy];
    self.navigationItem.leftBarButtonItem = marks ? self.editButtonItem : [[UIBarButtonItem alloc] initWithTitle:L(@"Clear") style:UIBarButtonItemStyleBordered target:self action:@selector(clear)];
    self.navigationItem.leftBarButtonItem.enabled = _all.count > 0;
    if (!marks) self.editing = NO;
    [self.tableView reloadData];
}

- (void)setEditing:(BOOL)on animated:(BOOL)a {
    [super setEditing:on animated:a];
    [self.editButtonItem setTitleTextAttributes:Ink(on, 12) forState:UIControlStateNormal];
}

- (void)keep { if (_which.selectedSegmentIndex == 0) [HD2Saved keepBookmarks:_all]; else [HD2Saved keepRecent:_all]; }
- (void)clear { [_all removeAllObjects]; [self keep]; [self load]; }
- (void)close { [self dismissViewControllerAnimated:YES completion:nil]; }

- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { return (NSInteger)_all.count; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)i { return HD2Cell(t, RowOf(_all[(NSUInteger)i.row])); }
- (BOOL)tableView:(UITableView *)t canMoveRowAtIndexPath:(NSIndexPath *)i { return _which.selectedSegmentIndex == 0; }

- (void)tableView:(UITableView *)t moveRowAtIndexPath:(NSIndexPath *)a toIndexPath:(NSIndexPath *)b {
    id x = _all[(NSUInteger)a.row];
    [_all removeObjectAtIndex:(NSUInteger)a.row];
    [_all insertObject:x atIndex:(NSUInteger)b.row];
    [self keep];
}

- (void)tableView:(UITableView *)t commitEditingStyle:(UITableViewCellEditingStyle)e forRowAtIndexPath:(NSIndexPath *)i {
    if (e != UITableViewCellEditingStyleDelete) return;
    [_all removeObjectAtIndex:(NSUInteger)i.row];
    [self keep];
    [t deleteRowsAtIndexPaths:@[ i ] withRowAnimation:UITableViewRowAnimationAutomatic];
    self.navigationItem.leftBarButtonItem.enabled = _all.count > 0;
}

- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)i {
    id x = _all[(NSUInteger)i.row];
    [self close];
    _picked(x);
}

@end

#pragma mark - One place

@implementation HD2InfoPage {
    HD2Place *_place;
    void (^_act)(HD2Act);
    BOOL _marked;
}

- (instancetype)initWithPlace:(HD2Place *)place act:(void (^)(HD2Act))act {
    if ((self = [super initWithStyle:UITableViewStyleGrouped])) {
        _place = place;
        _act = [act copy];
        for (HD2Place *p in [HD2Saved bookmarks]) _marked |= Same(p, place);
    }
    return self;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = L(@"Info");
    self.navigationItem.leftBarButtonItem = [[UIBarButtonItem alloc] initWithTitle:L(@"Map") style:UIBarButtonItemStyleBordered target:self action:@selector(close)];
    UIView *top = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 320, 78)];
    UIImageView *pin = [[UIImageView alloc] initWithImage:_place.dropped ? Art(@"PinPurple", @"Pin-purple.png") : Art(@"Pin", @"Pin-red.png")];
    pin.center = CGPointMake(44, 46);
    UILabel *name = [[UILabel alloc] initWithFrame:CGRectMake(72, 14, 234, 60)];
    name.text = _place.title;
    name.numberOfLines = 2;
    name.font = [UIFont boldSystemFontOfSize:18];
    name.adjustsFontSizeToFitWidth = YES;
    name.backgroundColor = [UIColor clearColor];
    name.shadowColor = [UIColor whiteColor];
    name.shadowOffset = CGSizeMake(0, 1);
    [top addSubview:pin];
    [top addSubview:name];
    self.tableView.tableHeaderView = top;
}

- (void)close { [self dismissViewControllerAnimated:YES completion:nil]; }

- (NSString *)address {
    NSMutableArray *a = [NSMutableArray array];
    if (_place.dropped && _place.name) [a addObject:_place.name];
    for (NSString *s in _place.lines) if (![a containsObject:s]) [a addObject:s];
    if (!a.count) [a addObject:[NSString stringWithFormat:@"%.5f, %.5f", _place.at.lat, _place.at.lon]];
    return [a componentsJoinedByString:@"\n"];
}

- (NSInteger)numberOfSectionsInTableView:(UITableView *)t { return _place.dropped ? 4 : 3; }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { return s == 1 ? 2 : 1; }

- (CGFloat)tableView:(UITableView *)t heightForRowAtIndexPath:(NSIndexPath *)i {
    if (i.section) return 44;
    return MAX(44, [[self address] sizeWithFont:[UIFont boldSystemFontOfSize:15] constrainedToSize:CGSizeMake(205, 400)].height + 22);
}

- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)i {
    if (!i.section) {
        UITableViewCell *c = [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleValue2 reuseIdentifier:nil];
        c.textLabel.text = L(@"address");
        c.detailTextLabel.text = [self address];
        c.detailTextLabel.numberOfLines = 0;
        c.selectionStyle = UITableViewCellSelectionStyleNone;
        return c;
    }
    UITableViewCell *c = [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:nil];
    c.textLabel.textAlignment = NSTextAlignmentCenter;
    c.textLabel.font = [UIFont boldSystemFontOfSize:15];
    c.textLabel.textColor = [UIColor colorWithRed:0.22 green:0.33 blue:0.53 alpha:1];
    c.textLabel.text = i.section == 1 ? (i.row ? L(@"Directions From Here") : L(@"Directions To Here")) : i.section == 2 ? L(@"Add to Bookmarks") : L(@"Remove Pin");
    if (i.section == 2 && _marked) {
        c.textLabel.text = L(@"In Bookmarks");
        c.textLabel.textColor = [UIColor grayColor];
        c.selectionStyle = UITableViewCellSelectionStyleNone;
    }
    return c;
}

- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)i {
    [t deselectRowAtIndexPath:i animated:YES];
    if (i.section == 2 && !_marked) {
        HD2Place *p = [HD2Place placeFrom:_place.stored];
        if (p.dropped) { p.dropped = NO; if (!p.name) p.name = p.lines.count ? p.lines[0] : [self address]; }
        [HD2Saved keepBookmarks:[[HD2Saved bookmarks] arrayByAddingObject:p]];
        _marked = YES;
        [t reloadData];
    }
    if (i.section != 1 && i.section != 3) return;
    [self close];
    _act(i.section == 3 ? HD2RemovePin : i.row ? HD2WayFrom : HD2WayTo);
}

@end

#pragma mark - A list

@implementation HD2ListPage {
    NSArray *_rows;
    void (^_picked)(NSUInteger);
}

- (instancetype)initWithTitle:(NSString *)title rows:(NSArray *)rows picked:(void (^)(NSUInteger))picked {
    if ((self = [super initWithStyle:UITableViewStylePlain])) {
        self.title = title;
        _rows = [rows copy];
        _picked = [picked copy];
    }
    return self;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.navigationItem.rightBarButtonItem = HD2Done(nil, self, @selector(close));
}

- (void)close { [self dismissViewControllerAnimated:YES completion:nil]; }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { return (NSInteger)_rows.count; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)i { return HD2Cell(t, _rows[(NSUInteger)i.row]); }
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)i { [self close]; _picked((NSUInteger)i.row); }

@end
