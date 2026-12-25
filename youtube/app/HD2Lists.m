// The lists and the page behind the blue arrow, in the manner of the old built-in video app.
#import "HD2Lists.h"
#import "HD2OnlineSource.h"
#import "HD2Player.h"

@interface HD2ListScreen () <UIActionSheetDelegate>
@end

NSString *HD2Clock(double s) {
    int n = s < 0 ? 0 : (int)(s + 0.5);
    return n >= 3600 ? [NSString stringWithFormat:@"%d:%02d:%02d", n / 3600, n / 60 % 60, n % 60] : [NSString stringWithFormat:@"%d:%02d", n / 60, n % 60];
}

static NSString *Views(long long n) {
    if (n == 1) return L(@"1 view");
    return [NSString stringWithFormat:L(@"%@ views"), [NSNumberFormatter localizedStringFromNumber:@(n) numberStyle:NSNumberFormatterDecimalStyle]];
}

static NSString *Stars(double s) {
    int n = (int)(MIN(5, s) + 0.5);
    return [[@"\u2605\u2605\u2605\u2605\u2605" substringToIndex:(NSUInteger)n] stringByAppendingString:[@"\u2606\u2606\u2606\u2606\u2606" substringToIndex:(NSUInteger)(5 - n)]];
}

static void Play(UIViewController *from, NSArray *videos, NSInteger at, id<HD2Source> source) {
    HD2Player *on = (HD2Player *)from.navigationController.parentViewController;     // the page below a film: the player is there already
    if ([on isKindOfClass:[HD2Player class]]) { [on playVideos:videos at:at]; return; }
    [from presentViewController:[[HD2Player alloc] initWithVideos:videos at:at source:source] animated:NO completion:nil];
}

#pragma mark - Row

@implementation HD2Cell {
    UIImageView *_still;
    UILabel *_title, *_seen, *_length, *_who;
    NSString *_ident;
}

+ (CGFloat)height { return 91; }

static UILabel *Text(UIView *in, CGRect r, UIFont *font, UIColor *colour) {
    UILabel *l = [[UILabel alloc] initWithFrame:r];
    l.font = font;
    l.textColor = colour;
    l.highlightedTextColor = [UIColor whiteColor];
    l.backgroundColor = [UIColor whiteColor];
    [in addSubview:l];
    return l;
}

- (instancetype)initWithStyle:(UITableViewCellStyle)style reuseIdentifier:(NSString *)name {
    if ((self = [super initWithStyle:style reuseIdentifier:name])) {
        UIView *v = self.contentView;
        _still = [[UIImageView alloc] initWithFrame:CGRectMake(0, 0, 120, 90)];
        _still.backgroundColor = [UIColor blackColor];
        _still.contentMode = UIViewContentModeCenter;
        _still.clipsToBounds = YES;
        [v addSubview:_still];
        _title = Text(v, CGRectMake(127, 5, 158, 36), [UIFont boldSystemFontOfSize:14], [UIColor blackColor]);
        _title.numberOfLines = 2;
        UIColor *grey = [UIColor colorWithWhite:0.45 alpha:1];
        _seen = Text(v, CGRectMake(127, 46, 104, 16), [UIFont systemFontOfSize:12], grey);
        _length = Text(v, CGRectMake(233, 46, 52, 16), [UIFont systemFontOfSize:12], grey);
        _length.textAlignment = NSTextAlignmentRight;
        _who = Text(v, CGRectMake(127, 66, 158, 16), [UIFont boldSystemFontOfSize:12], grey);
    }
    return self;
}

+ (HD2Cell *)cellIn:(UITableView *)table video:(HD2Video *)v source:(id<HD2Source>)source {
    HD2Cell *c = [table dequeueReusableCellWithIdentifier:@"video"];
    if (!c) {
        c = [[HD2Cell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"video"];
        if (table.style == UITableViewStyleGrouped) for (UILabel *l in @[ c->_title, c->_seen, c->_length, c->_who ]) l.backgroundColor = [UIColor clearColor];     // the box is not white
    }
    [c show:v source:source];
    [c setNeedsLayout];
    return c;
}

// A box is narrower than the screen: the words end before its arrow. A short title stands at the top, not in the middle of its two lines.
- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat right = MIN(285, self.contentView.bounds.size.width - 4), w = right - 127;
    CGFloat h = [_title.text sizeWithFont:_title.font constrainedToSize:CGSizeMake(w, 36) lineBreakMode:NSLineBreakByTruncatingTail].height;
    _title.frame = CGRectMake(127, 5, w, MIN(36, h));
    _seen.frame = CGRectMake(127, 46, w - 54, 16);
    _length.frame = CGRectMake(right - 52, 46, 52, 16);
    _who.frame = CGRectMake(127, 66, w, 16);
}

- (void)show:(HD2Video *)v source:(id<HD2Source>)source {
    _ident = v.ident;
    _title.text = v.title;
    BOOL stars = v.stars >= 0;
    _seen.text = stars ? Stars(v.stars) : v.views >= 0 ? Views(v.views) : nil;
    _seen.textColor = stars ? [UIColor colorWithRed:0.85 green:0.45 blue:0 alpha:1] : _length.textColor;
    _length.text = v.length > 0 ? HD2Clock(v.length) : nil;
    _who.text = v.uploader ?: v.kind;
    _still.image = nil;
    __weak HD2Cell *me = self;
    [source stillOf:v done:^(UIImage *i) {
        HD2Cell *c = me;
        if (!c || ![c->_ident isEqualToString:v.ident]) return;         // the row shows another film by now
        c->_still.image = i;
        if (v.length > 0) c->_length.text = HD2Clock(v.length);
    }];
}

@end

#pragma mark - List

@implementation HD2ListScreen {
    HD2List _list;
    id<HD2Source> _source;
    NSArray *_videos;
    UISearchBar *_search;
    int _asked;
    HD2Video *_owner;                               // the page of its uploader
}

+ (NSString *)titleOf:(HD2List)list {
    switch (list) {
        case HD2Featured: return L(@"Featured");
        case HD2MostViewed: return L(@"Most Viewed");
        case HD2Search: return L(@"Search");
        case HD2Favorites: return L(@"Favorites");
        case HD2MostRecent: return L(@"Most Recent");
        default: return L(@"History");
    }
}

- (instancetype)initWithList:(HD2List)list source:(id<HD2Source>)source {
    static NSString *const pictures[HD2Lists] = { @"Tab-featured", @"Tab-viewed", @"Tab-search", @"Tab-favorites", @"Tab-recent", @"Tab-history" };
    if ((self = [super initWithStyle:UITableViewStylePlain])) {
        _list = list;
        _source = source;
        self.title = [HD2ListScreen titleOf:list];
        self.tabBarItem = [[UITabBarItem alloc] initWithTitle:self.title image:[UIImage imageNamed:pictures[list]] tag:list];
    }
    return self;
}

- (instancetype)initWithUploaderOf:(HD2Video *)video source:(id<HD2Source>)source {
    if ((self = [self initWithList:HD2MostRecent source:source])) {
        _owner = video;
        self.title = video.uploader;
    }
    return self;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.tableView.rowHeight = [HD2Cell height];
    if (_list == HD2Search) {
        _search = [[UISearchBar alloc] initWithFrame:CGRectMake(0, 0, 320, 44)];
        _search.placeholder = L(@"Search");
        _search.delegate = self;
        self.navigationItem.titleView = _search;
    } else if (_list == HD2Featured) {
        self.navigationItem.rightBarButtonItem = [[UIBarButtonItem alloc] initWithTitle:L(@"Quality") style:UIBarButtonItemStyleBordered target:self action:@selector(chooseQuality)];
    }
}

- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    if (!_videos.count || _list == HD2Favorites || _list == HD2History) [self ask];     // a list that is there stays; an empty one is asked for again
}

- (void)chooseQuality {
    UIActionSheet *s = [[UIActionSheet alloc] initWithTitle:L(@"Quality") delegate:self cancelButtonTitle:nil destructiveButtonTitle:nil otherButtonTitles:nil];
    for (int q = 0; q < HD2Qualities; q++) {
        NSString *name = [HD2OnlineSource nameOf:(HD2Quality)q];
        if (name) [s addButtonWithTitle:q == (int)[HD2OnlineSource quality] ? [@"\u2713 " stringByAppendingString:name] : name];
    }
    s.cancelButtonIndex = [s addButtonWithTitle:L(@"Cancel")];
    [s showFromTabBar:self.tabBarController.tabBar];
}

- (void)actionSheet:(UIActionSheet *)sheet clickedButtonAtIndex:(NSInteger)at {
    if (at < 0 || at == sheet.cancelButtonIndex) return;
    for (int q = 0; q < HD2Qualities; q++) if ([HD2OnlineSource nameOf:(HD2Quality)q] && !at--) { [HD2OnlineSource setQuality:(HD2Quality)q]; return; }
}

- (void)ask {
    int mine = ++_asked;
    if (!_videos.count && (_list != HD2Search || _search.text.length)) [self say:_list == HD2Search ? L(@"Searching\u2026") : L(@"Loading\u2026") again:NO];
    __weak HD2ListScreen *me = self;
    HD2Found done = ^(NSArray *videos, NSString *why) {
        HD2ListScreen *s = me;
        if (!s || mine != s->_asked) return;        // an older question
        if (s->_videos.count && !s->_owner && s->_list <= HD2MostViewed &&         // the list of last time is there: it stays if nothing came, and while it is being read
            (!videos.count || (s.tableView.contentOffset.y > 0 && ![[videos[0] ident] isEqual:[s->_videos[0] ident]]))) return;
        s->_videos = videos;
        [s.tableView reloadData];
        [s sayIfEmpty:why];
    };
    if (_owner) [_source videosBy:_owner done:done];
    else [_source videosIn:_list text:_search.text done:done];
}

- (void)sayIfEmpty:(NSString *)why {
    BOOL waiting = _list == HD2Search && !_search.text.length;
    if (_list == HD2History || _list == HD2Favorites) self.navigationItem.rightBarButtonItem = !_videos.count ? nil : _list == HD2Favorites ? self.editButtonItem :
        [[UIBarButtonItem alloc] initWithTitle:L(@"Clear") style:UIBarButtonItemStyleBordered target:self action:@selector(clear)];
    if (_videos.count || waiting) { self.tableView.tableFooterView = [UIView new]; return; }
    [self say:why ?: [_source emptyText:_list] again:_list != HD2Favorites && _list != HD2History];
}

- (void)say:(NSString *)what again:(BOOL)again {
    UIView *f = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 320, 200)];
    UILabel *l = [[UILabel alloc] initWithFrame:CGRectMake(20, 30, 280, 90)];
    l.text = what;
    l.numberOfLines = 0;
    l.textAlignment = NSTextAlignmentCenter;
    l.font = [UIFont systemFontOfSize:15];
    l.textColor = [UIColor grayColor];
    [f addSubview:l];
    if (again) {
        UIButton *b = [UIButton buttonWithType:UIButtonTypeRoundedRect];
        b.frame = CGRectMake(90, 130, 140, 40);
        [b setTitle:L(@"Try Again") forState:UIControlStateNormal];
        [b addTarget:self action:@selector(ask) forControlEvents:UIControlEventTouchUpInside];
        [f addSubview:b];
    }
    self.tableView.tableFooterView = f;
}

- (void)clear {
    [HD2Store clearHistory];
    [self ask];
}

- (void)searchBar:(UISearchBar *)bar textDidChange:(NSString *)text { if (!text.length) [self ask]; }
- (void)searchBarSearchButtonClicked:(UISearchBar *)bar {            // only now: the words go to the server
    [bar resignFirstResponder];
    _videos = nil;
    [self.tableView reloadData];
    [self ask];
}
- (void)scrollViewWillBeginDragging:(UIScrollView *)scroll { [_search resignFirstResponder]; }

- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { return (NSInteger)_videos.count; }

- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)path {
    HD2Cell *c = [HD2Cell cellIn:t video:_videos[(NSUInteger)path.row] source:_source];
    c.accessoryType = UITableViewCellAccessoryDetailDisclosureButton;
    return c;
}

- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)path {
    [t deselectRowAtIndexPath:path animated:YES];
    [_search resignFirstResponder];
    Play(self, _videos, path.row, _source);
}

- (void)tableView:(UITableView *)t accessoryButtonTappedForRowWithIndexPath:(NSIndexPath *)path {
    [_search resignFirstResponder];
    [self.navigationController pushViewController:[[HD2DetailScreen alloc] initWithVideo:_videos[(NSUInteger)path.row] source:_source] animated:YES];
}

- (BOOL)tableView:(UITableView *)t canEditRowAtIndexPath:(NSIndexPath *)path { return _list == HD2Favorites; }

- (void)tableView:(UITableView *)t commitEditingStyle:(UITableViewCellEditingStyle)style forRowAtIndexPath:(NSIndexPath *)path {
    if (style != UITableViewCellEditingStyleDelete) return;
    [HD2Store setFavorite:NO video:_videos[(NSUInteger)path.row]];
    NSMutableArray *left = [_videos mutableCopy];
    [left removeObjectAtIndex:(NSUInteger)path.row];
    _videos = left;
    [t deleteRowsAtIndexPaths:@[ path ] withRowAnimation:UITableViewRowAnimationFade];
    if (!left.count) {
        [self setEditing:NO animated:YES];
        [self sayIfEmpty:nil];
    }
}

@end

#pragma mark - Comments

@interface HD2CommentScreen : UITableViewController
@end

@implementation HD2CommentScreen {
    HD2Video *_video;
    id<HD2Source> _source;
    NSArray *_comments;
}

- (instancetype)initWithVideo:(HD2Video *)video source:(id<HD2Source>)source {
    if ((self = [super initWithStyle:UITableViewStylePlain])) {
        _video = video;
        _source = source;
        self.title = L(@"Comments");
    }
    return self;
}

- (void)say:(NSString *)what {
    UILabel *l = [[UILabel alloc] initWithFrame:CGRectMake(0, 0, 320, 120)];
    l.text = what;
    l.numberOfLines = 0;
    l.textAlignment = NSTextAlignmentCenter;
    l.font = [UIFont systemFontOfSize:15];
    l.textColor = [UIColor grayColor];
    self.tableView.tableFooterView = what ? l : [UIView new];
}

- (void)viewDidLoad {
    [super viewDidLoad];
    [self say:L(@"Loading\u2026")];
    __weak HD2CommentScreen *me = self;
    [_source commentsOn:_video done:^(NSArray *found, NSString *why) {
        HD2CommentScreen *s = me;
        if (!s) return;
        s->_comments = found;
        [s.tableView reloadData];
        [s say:found.count ? nil : why ?: L(@"No comments.")];
    }];
}

- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { return (NSInteger)_comments.count; }

- (CGFloat)tableView:(UITableView *)t heightForRowAtIndexPath:(NSIndexPath *)path {
    HD2Video *c = _comments[(NSUInteger)path.row];
    return 34 + [c.about sizeWithFont:[UIFont systemFontOfSize:14] constrainedToSize:CGSizeMake(296, 2000)].height;
}

- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)path {
    UITableViewCell *c = [t dequeueReusableCellWithIdentifier:@"comment"];
    if (!c) {
        c = [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"comment"];
        c.textLabel.font = [UIFont boldSystemFontOfSize:13];
        c.textLabel.textColor = [UIColor colorWithRed:0.22 green:0.33 blue:0.53 alpha:1];
        c.detailTextLabel.font = [UIFont systemFontOfSize:14];
        c.detailTextLabel.textColor = [UIColor blackColor];
        c.detailTextLabel.numberOfLines = 0;
        c.selectionStyle = UITableViewCellSelectionStyleNone;
    }
    HD2Video *v = _comments[(NSUInteger)path.row];
    c.textLabel.text = v.uploader;
    c.detailTextLabel.text = v.about;
    return c;
}

@end

#pragma mark - Details

enum { Film, About, Buttons, Related, Sections };

@implementation HD2DetailScreen {
    id<HD2Source> _source;
    HD2Video *_video;
    NSArray *_like, *_facts;                        // _facts: pairs of name and value
}

- (instancetype)initWithVideo:(HD2Video *)video source:(id<HD2Source>)source {
    if ((self = [super initWithStyle:UITableViewStyleGrouped])) {
        _video = video;
        _source = source;
        self.title = L(@"Details");
    }
    return self;
}

- (void)viewWillAppear:(BOOL)animated {
    [super viewWillAppear:animated];
    [self gatherFacts];
    [self.tableView reloadData];
    [self askLike];
}

- (void)setWaits:(BOOL)waits {
    if (_waits == waits) return;
    _waits = waits;
    if (!waits) [self askLike];
}

- (void)askLike {
    if (_like.count || _waits) return;
    __weak HD2DetailScreen *me = self;
    [_source videosLike:_video done:^(NSArray *videos, NSString *why) {
        HD2DetailScreen *s = me;
        if (!s) return;
        s->_like = videos;
        [s gatherFacts];
        [s.tableView reloadData];
    }];
}

- (void)gatherFacts {
    NSMutableArray *f = [NSMutableArray array];
    if (_video.about.length) [f addObject:@[ L(@"Description"), _video.about ]];
    if (_video.kind.length) [f addObject:@[ L(@"File"), _video.kind ]];
    if (_video.length > 0) [f addObject:@[ L(@"Length"), HD2Clock(_video.length) ]];
    if (_video.added) [f addObject:@[ L(@"Added"), [NSDateFormatter localizedStringFromDate:_video.added dateStyle:NSDateFormatterMediumStyle timeStyle:NSDateFormatterNoStyle] ]];
    _facts = f;
}

- (NSInteger)numberOfSectionsInTableView:(UITableView *)t { return _like.count ? Sections : Related; }

- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s {
    return s == About ? (NSInteger)_facts.count : s == Related ? (NSInteger)_like.count : s == Buttons ? (_video.owner.length ? 3 : 2) : 1;
}

- (NSString *)tableView:(UITableView *)t titleForHeaderInSection:(NSInteger)s { return s == Related ? L(@"Related Videos") : nil; }

- (HD2Video *)videoAt:(NSIndexPath *)path { return path.section == Related ? _like[(NSUInteger)path.row] : _video; }

- (CGFloat)tableView:(UITableView *)t heightForRowAtIndexPath:(NSIndexPath *)path {
    if (path.section == Film || path.section == Related) return [HD2Cell height];
    if (path.section == Buttons) return 44;
    NSString *text = _facts[(NSUInteger)path.row][1];
    CGFloat h = [text sizeWithFont:[UIFont boldSystemFontOfSize:14] constrainedToSize:CGSizeMake(190, 2000)].height;
    return MAX(40, h + 20);
}

- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)path {
    if (path.section == Film || path.section == Related) {
        HD2Cell *c = [HD2Cell cellIn:t video:[self videoAt:path] source:_source];
        c.accessoryType = path.section == Related ? UITableViewCellAccessoryDetailDisclosureButton : UITableViewCellAccessoryNone;
        return c;
    }
    NSString *name = path.section == About ? @"fact" : @"button";
    UITableViewCell *c = [t dequeueReusableCellWithIdentifier:name];
    if (!c) c = [[UITableViewCell alloc] initWithStyle:path.section == About ? UITableViewCellStyleValue2 : UITableViewCellStyleDefault reuseIdentifier:name];
    if (path.section == About) {
        c.textLabel.text = _facts[(NSUInteger)path.row][0];
        c.detailTextLabel.text = _facts[(NSUInteger)path.row][1];
        c.detailTextLabel.font = [UIFont boldSystemFontOfSize:14];
        c.detailTextLabel.numberOfLines = 0;
        c.selectionStyle = UITableViewCellSelectionStyleNone;
    } else {
        c.textLabel.text = path.row == 1 ? L(@"Comments") : path.row == 2 ? [NSString stringWithFormat:L(@"More from %@"), _video.uploader]
                         : [HD2Store isFavorite:_video] ? L(@"Remove from Favorites") : L(@"Add to Favorites");
        c.accessoryType = path.row ? UITableViewCellAccessoryDisclosureIndicator : UITableViewCellAccessoryNone;
        c.textLabel.textAlignment = NSTextAlignmentCenter;
        c.textLabel.font = [UIFont boldSystemFontOfSize:15];
        c.textLabel.textColor = [UIColor colorWithRed:0.22 green:0.33 blue:0.53 alpha:1];
    }
    return c;
}

- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)path {
    [t deselectRowAtIndexPath:path animated:YES];
    if (path.section == Film) Play(self, @[ _video ], 0, _source);
    else if (path.section == Related) Play(self, _like, path.row, _source);
    else if (path.section == Buttons && path.row == 1) [self.navigationController pushViewController:[[HD2CommentScreen alloc] initWithVideo:_video source:_source] animated:YES];
    else if (path.section == Buttons && path.row == 2) [self.navigationController pushViewController:[[HD2ListScreen alloc] initWithUploaderOf:_video source:_source] animated:YES];
    else if (path.section == Buttons) {
        [HD2Store setFavorite:![HD2Store isFavorite:_video] video:_video];
        [t reloadRowsAtIndexPaths:@[ path ] withRowAnimation:UITableViewRowAnimationNone];
    }
}

- (void)tableView:(UITableView *)t accessoryButtonTappedForRowWithIndexPath:(NSIndexPath *)path {
    [self.navigationController pushViewController:[[HD2DetailScreen alloc] initWithVideo:[self videoAt:path] source:_source] animated:YES];
}

@end
