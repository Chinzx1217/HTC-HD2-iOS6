// Maps for the HD2: our own app in the manner of iOS 6. Map, search and ways from OpenStreetMap; the rules of the services: NOTES.txt, part 5.
#import <CoreLocation/CoreLocation.h>
#import <QuartzCore/QuartzCore.h>
#import "HD2MapView.h"
#import "HD2Screens.h"

enum { BAR = 44, ASK = 80, SIGN = 72, OPTIONS = 330, SHADE = 20 };
typedef enum { HD2Search, HD2Asking, HD2Overview, HD2Stepping } HD2Mode;

// The small print at the edge of the map. The services want it to be seen all the time
@interface HD2Credit : UILabel
@end
@implementation HD2Credit
- (void)drawTextInRect:(CGRect)r {
    CGContextRef c = UIGraphicsGetCurrentContext();
    CGContextSetTextDrawingMode(c, kCGTextStroke);
    CGContextSetLineWidth(c, 2);
    CGContextSetLineJoin(c, kCGLineJoinRound);
    self.textColor = [UIColor colorWithWhite:1 alpha:0.85];
    [super drawTextInRect:r];
    CGContextSetTextDrawingMode(c, kCGTextFill);
    self.textColor = [UIColor colorWithWhite:0.2 alpha:1];
    [super drawTextInRect:r];
}
@end

@interface HD2Maps : UIViewController <HD2MapUser, UISearchBarDelegate, UITextFieldDelegate, UITableViewDataSource, UITableViewDelegate, CLLocationManagerDelegate>
- (void)sleep;
- (void)wake;
@end

@implementation HD2Maps {
    HD2MapView *_map;
    HD2Tiles *_tiles;
    HD2Service *_service;
    UINavigationBar *_top;
    UISearchBar *_search;
    UIView *_field, *_front, *_ask, *_sign;             // _field: all between the bars; _front: the map on it, which lifts from the options
    UIImageView *_curl;
    UIButton *_lid, *_plus, *_minus, *_corner;          // _corner: the corner of the page that is turned up
    UIButton *_arrow, *_listing, *_ways, *_right;       // on the map: the arrow, the list of a way. In the bar: directions; bookmarks, list or cancel
    BOOL _types;                                        // the search field has the keyboard
    UITableView *_list, *_options;                      // the list under the search field
    NSArray *_rows;
    UILabel *_word;                                     // a short message over the map
    UIActivityIndicatorView *_busy;
    HD2Mode _mode;
    HD2By _by;
    UISegmentedControl *_how;
    UITextField *_from, *_to, *_typing;
    HD2Place *_fromPlace, *_toPlace;
    HD2Route *_route;
    NSUInteger _step;
    UILabel *_signText, *_signNote;
    UIImageView *_signPicture;
    UIButton *_back, *_next;
    NSArray *_found;                                    // what the search gave
    HD2Place *_pin;                                     // the one that was dropped by hand
    CLLocationManager *_where;
    CLLocation *_last;
    BOOL _drives, _away;                                // _drives: the steps go on by themselves with the phone. Only then the receiver stays on when the app is left
    double _far;                                        // metres along the way
    NSData *_metres, *_marks;                           // of the points of its line, of its steps: core.h
    BOOL _follows, _locating, _waits;                   // _waits: the way is asked for as soon as the position is known
    int _asked;
    CGFloat _keys;
}

#pragma mark Building

static UIImage *Dark(NSString *ours) {                   // our white sign in the ink of Apple's
    UIImage *i = [UIImage imageNamed:ours];
    CGRect r = { CGPointZero, i.size };
    UIGraphicsBeginImageContextWithOptions(r.size, NO, i.scale);
    [i drawInRect:r];
    [[UIColor colorWithRed:0.17 green:0.20 blue:0.25 alpha:1] setFill];
    UIRectFillUsingBlendMode(r, kCGBlendModeSourceIn);
    i = UIGraphicsGetImageFromCurrentImageContext();
    UIGraphicsEndImageContext();
    return i;
}

static UIButton *Boxed(NSString *box, NSString *pressed, NSInteger cap, CGRect r, id target, SEL act) {
    UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
    b.frame = r;
    [b setBackgroundImage:[Art(box, nil) stretchableImageWithLeftCapWidth:cap topCapHeight:0] forState:UIControlStateNormal];
    [b setBackgroundImage:[Art(pressed, nil) stretchableImageWithLeftCapWidth:cap topCapHeight:0] forState:UIControlStateHighlighted];
    [b addTarget:target action:act forControlEvents:UIControlEventTouchUpInside];
    return b;
}

static UIButton *Plain(NSString *picture, id target, SEL act) {
    UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
    [b setImage:[UIImage imageNamed:picture] forState:UIControlStateNormal];
    [b addTarget:target action:act forControlEvents:UIControlEventTouchUpInside];
    return b;
}

- (UITextField *)lineWith:(NSString *)label y:(CGFloat)y {
    UITextField *f = [[UITextField alloc] initWithFrame:CGRectMake(44, y, 268, 31)];
    f.borderStyle = UITextBorderStyleRoundedRect;
    f.font = [UIFont systemFontOfSize:15];
    f.contentVerticalAlignment = UIControlContentVerticalAlignmentCenter;
    f.clearButtonMode = UITextFieldViewModeWhileEditing;
    f.autocorrectionType = UITextAutocorrectionTypeNo;
    f.returnKeyType = UIReturnKeyRoute;
    f.delegate = self;
    UILabel *l = [UILabel new];
    l.text = [NSString stringWithFormat:@" %@ ", label];
    l.font = f.font;
    l.textColor = [UIColor grayColor];
    l.backgroundColor = [UIColor clearColor];
    [l sizeToFit];
    f.leftView = l;
    f.leftViewMode = UITextFieldViewModeAlways;
    [f addTarget:self action:@selector(typed:) forControlEvents:UIControlEventEditingChanged];
    [_ask addSubview:f];
    return f;
}

- (void)loadView {
    CGRect r = [UIScreen mainScreen].applicationFrame;
    CGFloat w = r.size.width, h = r.size.height;
    self.view = [[UIView alloc] initWithFrame:r];
    self.view.backgroundColor = [UIColor blackColor];
    _service = [HD2Service new];
    _tiles = [[HD2Tiles alloc] initWithAddress:[HD2Service address:@"Tile"] agent:[HD2Service address:@"Agent"]];

    _field = [[UIView alloc] initWithFrame:CGRectMake(0, BAR, w, h - BAR)];
    _field.clipsToBounds = YES;
    [self.view addSubview:_field];
    CGRect all = _field.bounds;
    _options = [[UITableView alloc] initWithFrame:CGRectMake(0, all.size.height - OPTIONS, w, OPTIONS) style:UITableViewStyleGrouped];
    _options.backgroundView = nil;
    _options.backgroundColor = [UIColor clearColor];
    _options.dataSource = self;
    _options.delegate = self;
    _options.rowHeight = 40;
    _options.hidden = YES;
    _field.backgroundColor = [UIColor underPageBackgroundColor];
    [_field addSubview:_options];
    _front = [[UIView alloc] initWithFrame:all];
    [_field addSubview:_front];
    _curl = [[UIImageView alloc] initWithFrame:CGRectMake(0, all.size.height, w, SHADE)];
    _curl.image = [UIImage imageNamed:@"Curl.png"];
    _curl.hidden = YES;
    [_front addSubview:_curl];
    _map = [[HD2MapView alloc] initWithFrame:all];
    _map.tiles = _tiles;
    _map.user = self;
    _tiles.user = _map;
    [_front addSubview:_map];

    HD2Credit *credit = [HD2Credit new];
    credit.text = @"\u00a9 OpenStreetMap contributors";
    credit.font = [UIFont systemFontOfSize:10];
    credit.backgroundColor = [UIColor clearColor];
    [credit sizeToFit];
    credit.frame = CGRectMake(w - credit.bounds.size.width - 48, all.size.height - 16, credit.bounds.size.width + 4, 15);
    credit.textAlignment = NSTextAlignmentCenter;
    [_front addSubview:credit];

    for (int i = 0; i < 2; i++) {
        UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
        [b setImage:[UIImage imageNamed:i ? @"Zoom-out.png" : @"Zoom-in.png"] forState:UIControlStateNormal];
        b.frame = CGRectMake(w - 46, all.size.height - 150 + 42 * i, 42, 42);
        [b addTarget:_map action:i ? @selector(zoomOut) : @selector(zoomIn) forControlEvents:UIControlEventTouchUpInside];
        [_front addSubview:b];
        if (i) _minus = b; else _plus = b;
    }
    _plus.hidden = _minus.hidden = ![[NSUserDefaults standardUserDefaults] boolForKey:@"ZoomButtons"];

    _word = [[UILabel alloc] initWithFrame:CGRectMake(20, all.size.height - 104, w - 72, 36)];
    _word.backgroundColor = [UIColor colorWithWhite:0 alpha:0.7];
    _word.textColor = [UIColor whiteColor];
    _word.font = [UIFont boldSystemFontOfSize:13];
    _word.textAlignment = NSTextAlignmentCenter;
    _word.numberOfLines = 2;
    _word.adjustsFontSizeToFitWidth = YES;
    _word.layer.cornerRadius = 8;
    _word.alpha = 0;
    [_front addSubview:_word];

    _arrow = Boxed(@"SilverButton", @"SilverButtonPressed", 9, CGRectMake(4, all.size.height - 39, 45, 37), self, @selector(locate));
    _arrow.imageEdgeInsets = UIEdgeInsetsMake(0, 0, 2, 0);
    [_front addSubview:_arrow];
    [self setFollows:NO];
    _listing = Boxed(@"SilverButton", @"SilverButtonPressed", 9, CGRectMake(48, all.size.height - 39, 45, 37), self, @selector(showList));
    [_listing setImage:Art(@"ListViewButton", @"List.png") forState:UIControlStateNormal];
    _listing.imageEdgeInsets = _arrow.imageEdgeInsets;
    [_front addSubview:_listing];
    _corner = Plain(nil, self, @selector(turnPage));
    [_corner setImage:Art(@"PageCornerCurl", @"Page.png") forState:UIControlStateNormal];
    _corner.adjustsImageWhenHighlighted = NO;
    _corner.frame = CGRectMake(w - 42, all.size.height - 61, 42, 61);
    [_front addSubview:_corner];

    _lid = [UIButton buttonWithType:UIButtonTypeCustom];
    _lid.frame = all;
    _lid.hidden = YES;
    [_lid addTarget:self action:@selector(turnPage) forControlEvents:UIControlEventTouchUpInside];
    [_front addSubview:_lid];

    [self buildSign:w];
    [self buildAsk:w];

    _list = [[UITableView alloc] initWithFrame:all style:UITableViewStylePlain];
    _list.dataSource = self;
    _list.delegate = self;
    _list.hidden = YES;
    [_field addSubview:_list];
    [_field bringSubviewToFront:_ask];

    _top = [[UINavigationBar alloc] initWithFrame:CGRectMake(0, 0, w, BAR)];
    [self.view addSubview:_top];
    _ways = Boxed(@"NavbarButtonNormal", @"NavbarButtonPressed", 5, CGRectMake(6, 7, 30, 30), self, @selector(askWay));
    [_ways setImage:Art(@"DirectionArrow", @"Ways.png") forState:UIControlStateNormal];
    _right = Boxed(@"NavbarButtonNormal", @"NavbarButtonPressed", 5, CGRectMake(w - 36, 7, 30, 30), self, @selector(rightTapped));
    _right.titleLabel.font = [UIFont boldSystemFontOfSize:12];
    [_right setTitleColor:[UIColor colorWithRed:0.29 green:0.31 blue:0.35 alpha:1] forState:UIControlStateNormal];
    _right.titleLabel.shadowOffset = CGSizeMake(0, 1);
    [_right setTitleShadowColor:[UIColor colorWithWhite:1 alpha:0.75] forState:UIControlStateNormal];
    _search = [[UISearchBar alloc] initWithFrame:CGRectMake(38, 0, w - 75, BAR)];
    _search.backgroundImage = [UIImage new];
    _search.placeholder = L(@"Search or Address");
    _search.autocorrectionType = UITextAutocorrectionTypeNo;
    _search.delegate = self;

    _busy = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleGray];
    [self.view addSubview:_busy];

    NSArray *v = [[NSUserDefaults standardUserDefaults] arrayForKey:@"View"];
    degrees at = { 20, 0 };
    double zoom = ZOOM_MIN;
    if (v.count == 3) {
        double n[3];
        for (NSUInteger i = 0; i < 3; i++) n[i] = [v[i] isKindOfClass:[NSNumber class]] ? [v[i] doubleValue] : NAN;
        if (isfinite(n[0]) && isfinite(n[1]) && isfinite(n[2]) && fabs(n[0]) < 86 && fabs(n[1]) <= 180) { at.lat = n[0]; at.lon = n[1]; zoom = n[2]; }
    }
    [_map layoutIfNeeded];
    [_map goTo:at zoom:zoom animated:NO];
    [self setMode:HD2Search];
    NSNotificationCenter *c = [NSNotificationCenter defaultCenter];
    [c addObserver:self selector:@selector(keys:) name:UIKeyboardWillShowNotification object:nil];
    [c addObserver:self selector:@selector(keys:) name:UIKeyboardWillHideNotification object:nil];
}

- (void)buildAsk:(CGFloat)w {
    _ask = [[UIView alloc] initWithFrame:CGRectMake(0, 0, w, ASK)];
    _ask.backgroundColor = [UIColor colorWithPatternImage:Art(@"DirectionsBarPortrait", @"Ask.png")];
    _ask.hidden = YES;
    [_field addSubview:_ask];
    _from = [self lineWith:L(@"Start:") y:6];
    _to = [self lineWith:L(@"End:") y:43];
    UIButton *swap = Boxed(@"SilverButton_fromuikit_", @"SilverButtonPressed_fromuikit_", 6, CGRectMake(6, 25, 32, 30), self, @selector(swap));
    [swap setImage:Art(@"DirectionsSwapPortrait", @"Swap.png") forState:UIControlStateNormal];
    [_ask addSubview:swap];
    _how = [[UISegmentedControl alloc] initWithItems:@[ [UIImage imageNamed:@"By-car.png"], [UIImage imageNamed:@"By-foot.png"], [UIImage imageNamed:@"By-bike.png"] ]];
    _how.segmentedControlStyle = UISegmentedControlStyleBar;
    _how.frame = CGRectMake(0, 0, 138, 30);
    _how.selectedSegmentIndex = 0;
    [_how addTarget:self action:@selector(howChanged) forControlEvents:UIControlEventValueChanged];
    [self howChanged];
}

- (UILabel *)signLabel:(CGRect)r size:(CGFloat)size {
    UILabel *l = [[UILabel alloc] initWithFrame:r];
    l.backgroundColor = [UIColor clearColor];
    l.textColor = [UIColor whiteColor];
    l.font = [UIFont boldSystemFontOfSize:size];
    l.numberOfLines = 2;
    l.adjustsFontSizeToFitWidth = YES;
    l.shadowColor = [UIColor colorWithWhite:0 alpha:0.5];
    l.shadowOffset = CGSizeMake(0, -1);
    [_sign addSubview:l];
    return l;
}

- (void)buildSign:(CGFloat)w {
    _sign = [[UIView alloc] initWithFrame:CGRectMake(5, 5, w - 10, SIGN)];
    UIImageView *board = [[UIImageView alloc] initWithFrame:_sign.bounds];
    board.image = [UIImage imageNamed:@"Sign.png"];
    UIImage *green = Art(@"MNGuidanceSignBackgroundViewTeal", nil);
    if (green) {                                        // the top of Apple's green sheet, in a white frame
        UIGraphicsBeginImageContextWithOptions(board.bounds.size, NO, 1);
        [[UIBezierPath bezierPathWithRoundedRect:board.bounds cornerRadius:9] addClip];
        [green drawAtPoint:CGPointZero];
        UIBezierPath *edge = [UIBezierPath bezierPathWithRoundedRect:CGRectInset(board.bounds, 2, 2) cornerRadius:8];
        edge.lineWidth = 2;
        [[UIColor whiteColor] setStroke];
        [edge stroke];
        board.image = UIGraphicsGetImageFromCurrentImageContext();
        UIGraphicsEndImageContext();
    }
    [_sign addSubview:board];
    _signPicture = [[UIImageView alloc] initWithFrame:CGRectMake(36, 14, 44, 44)];
    [_sign addSubview:_signPicture];
    _signNote = [self signLabel:CGRectMake(88, 7, w - 134, 20) size:16];
    _signText = [self signLabel:CGRectMake(88, 27, w - 134, 40) size:15];
    _back = Plain(@"Back.png", self, @selector(stepBack));
    _back.frame = CGRectMake(0, 0, 36, SIGN);
    _next = Plain(@"Next.png", self, @selector(stepOn));
    _next.frame = CGRectMake(w - 46, 0, 36, SIGN);
    [_sign addSubview:_back];
    [_sign addSubview:_next];
    for (int i = 0; i < 2; i++) {
        UISwipeGestureRecognizer *g = [[UISwipeGestureRecognizer alloc] initWithTarget:self action:i ? @selector(stepBack) : @selector(stepOn)];
        g.direction = i ? UISwipeGestureRecognizerDirectionRight : UISwipeGestureRecognizerDirectionLeft;
        [_sign addGestureRecognizer:g];
    }
    _sign.hidden = YES;
    [_front addSubview:_sign];
}

#pragma mark What the bars show

- (UIBarButtonItem *)button:(NSString *)title act:(SEL)act done:(BOOL)done {
    return done ? HD2Done(title, self, act) : [[UIBarButtonItem alloc] initWithTitle:title style:UIBarButtonItemStyleBordered target:self action:act];
}

- (void)setMode:(HD2Mode)mode {
    _mode = mode;
    for (UIView *v in @[ _search, _ways, _right ]) [v removeFromSuperview];
    UINavigationItem *i = [[UINavigationItem alloc] initWithTitle:@""];
    if (mode == HD2Search) {
        _types = NO;
    } else if (mode == HD2Asking) {
        i.leftBarButtonItem = [self button:L(@"Clear") act:@selector(endWay) done:NO];
        i.titleView = _how;
        i.rightBarButtonItem = [self button:L(@"Route") act:@selector(goAsk) done:YES];
    } else {
        i.leftBarButtonItem = [self button:L(@"End") act:@selector(endWay) done:NO];
        if (mode == HD2Overview) {
            i.title = [NSString stringWithFormat:@"%@ \u00b7 %@", HD2Duration(_route.seconds), HD2Distance(_route.metres)];
            i.rightBarButtonItem = [self button:L(@"Start") act:@selector(startSteps) done:YES];
        } else {
            i.title = [NSString stringWithFormat:L(@"%d of %d"), (int)_step + 1, (int)_route.steps.count];
            i.rightBarButtonItem = [self button:L(@"Overview") act:@selector(overview) done:NO];
        }
    }
    [_top setItems:@[ i ] animated:NO];
    if (mode == HD2Search) for (UIView *v in @[ _search, _ways, _right ]) [_top addSubview:v];
    _busy.center = mode == HD2Search ? CGPointMake(238, BAR / 2) : CGPointMake(64, BAR + _field.bounds.size.height - 22);
    _ask.hidden = mode != HD2Asking;
    _sign.hidden = mode != HD2Stepping;
    if (mode == HD2Search || mode == HD2Asking) return [self listItems];
    [self showRows:nil];
    [self listItems];
}

- (void)listItems {
    _listing.hidden = _mode == HD2Search || _mode == HD2Asking;
    BOOL some = _found.count > 0;                       // the list takes the place of the bookmarks; without the words in the field they are back
    NSString *title = _types ? L(@"Cancel") : nil;
    [_right setTitle:title forState:UIControlStateNormal];
    [_right setImage:title ? nil : some ? Art(@"ListViewButton", @"List.png") : Art(@"BookmarksNavbar", @"List.png") forState:UIControlStateNormal];
    CGFloat w = _top.bounds.size.width, b = title ? ceilf([title sizeWithFont:_right.titleLabel.font].width) + 18 : 30;
    [UIView animateWithDuration:_right.superview ? 0.2 : 0 animations:^{
        self->_right.frame = CGRectMake(w - 6 - b, 7, b, 30);
        self->_search.frame = CGRectMake(38, 0, w - b - 45, BAR);
        [self->_search layoutSubviews];
    }];
}

- (void)rightTapped {
    if (_types) { [self endTyping]; return; }
    if (_found.count) { [self showList]; return; }
    [self endTyping];
    [self open:[[HD2SavedPage alloc] initWithPicked:^(id x) { [self pick:x]; }]];
}

- (void)say:(NSString *)text {
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hush) object:nil];
    _word.text = text;
    [UIView animateWithDuration:0.2 animations:^{ self->_word.alpha = 1; }];
    [self performSelector:@selector(hush) withObject:nil afterDelay:5];
}

- (void)hush { [UIView animateWithDuration:0.3 animations:^{ self->_word.alpha = 0; }]; }

- (void)alert:(NSString *)title text:(NSString *)text {
    [[[UIAlertView alloc] initWithTitle:title message:text delegate:nil cancelButtonTitle:L(@"OK") otherButtonTitles:nil] show];
}

- (void)failed:(int)status title:(NSString *)title {
    NSString *why = status == 429 || status == 403 || status == 503 ? L(@"The service takes no more questions at the moment. Try again later.")
        : status == -5 ? L(@"The server could not prove who it is. Check the date and time of the phone.") : status > 0 ? L(@"The service gave no useful answer. Try again later.")
        : L(@"The server cannot be reached. Check the Wi-Fi connection.");
    [self alert:title text:why];
}

- (void)works:(BOOL)on {
    if (on) [_busy startAnimating]; else [_busy stopAnimating];
    [UIApplication sharedApplication].networkActivityIndicatorVisible = on;
}

#pragma mark Options, under the map

- (void)turnPage {
    BOOL open = _lid.hidden;
    [self endTyping];
    _lid.hidden = !open;
    if (open) _corner.hidden = YES;
    if (open) { [_options reloadData]; [_options setContentOffset:CGPointZero animated:NO]; }
    _options.hidden = _curl.hidden = NO;
    [UIView animateWithDuration:0.4 animations:^{ self->_front.transform = open ? CGAffineTransformMakeTranslation(0, -OPTIONS - SHADE) : CGAffineTransformIdentity; }
                     completion:^(BOOL ok) { if (ok && self->_lid.hidden) { self->_options.hidden = self->_curl.hidden = YES; self->_corner.hidden = NO; } }];
}

- (void)link:(NSString *)s { [[UIApplication sharedApplication] openURL:[NSURL URLWithString:s]]; }

- (void)option:(NSIndexPath *)i {
    if (i.section) { [self link:@[ @"https://www.openstreetmap.org/copyright", @"https://photon.komoot.io/", @"https://routing.openstreetmap.de/about.html" ][(NSUInteger)i.row]]; return; }
    if (i.row == 0) { [self turnPage]; [self dropPin:degrees_of(_map.look.c)]; }
    else if (i.row == 1) { [_tiles forgetStored]; [self turnPage]; [self say:L(@"The stored map pictures are deleted.")]; }
    else if (i.row == 2) [self link:@"https://www.openstreetmap.org/fixthemap"];
    else {
        BOOL off = !_plus.hidden;
        _plus.hidden = _minus.hidden = off;
        [[NSUserDefaults standardUserDefaults] setBool:!off forKey:@"ZoomButtons"];
        [_options reloadData];
    }
}

#pragma mark Tables

- (NSInteger)numberOfSectionsInTableView:(UITableView *)t { return t == _options ? 2 : 1; }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { return t == _options ? 4 - s : (NSInteger)_rows.count; }

- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)i {
    if (t == _list) {
        id x = _rows[(NSUInteger)i.row];
        HD2Place *p = [x isKindOfClass:[HD2Place class]] ? x : nil;
        return HD2Cell(t, [HD2Row title:p ? p.title : x note:p.subtitle picture:p ? (p.here ? @"Row-here.png" : @"Row-pin.png") : @"Row-search.png"]);
    }
    UITableViewCell *c = [t dequeueReusableCellWithIdentifier:@"option"] ?: [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"option"];
    c.textLabel.font = i.section ? [UIFont systemFontOfSize:13] : [UIFont boldSystemFontOfSize:16];
    c.textLabel.adjustsFontSizeToFitWidth = YES;
    c.textLabel.textAlignment = i.section ? NSTextAlignmentLeft : NSTextAlignmentCenter;
    c.accessoryType = i.section ? UITableViewCellAccessoryDisclosureIndicator : UITableViewCellAccessoryNone;
    c.textLabel.text = i.section ? @[ L(@"Map: \u00a9 OpenStreetMap contributors, ODbL"), L(@"Search: Photon by komoot"), L(@"Directions: OSRM, server of FOSSGIS e.V.") ][(NSUInteger)i.row]
                                 : @[ L(@"Drop Pin"), L(@"Delete Stored Map Pictures"), L(@"Report a Map Problem"), L(@"Zoom Buttons") ][(NSUInteger)i.row];
    if (!i.section && i.row == 3 && !_plus.hidden) c.accessoryType = UITableViewCellAccessoryCheckmark;
    return c;
}

- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)i {
    [t deselectRowAtIndexPath:i animated:YES];
    if (t == _options) { [self option:i]; return; }
    id x = _rows[(NSUInteger)i.row];
    if (_mode == HD2Asking) { [self fill:_typing ?: _to with:x]; return; }
    [self endTyping];
    [self pick:x];
}

- (void)showRows:(NSArray *)rows {
    _rows = rows;
    _list.hidden = !rows;
    if (!rows) return;
    CGRect r = _field.bounds;
    if (_mode == HD2Asking) { r.origin.y = ASK; r.size.height -= ASK; }
    _list.frame = r;
    UIEdgeInsets e = UIEdgeInsetsMake(0, 0, _keys, 0);
    _list.contentInset = _list.scrollIndicatorInsets = e;
    [_list reloadData];
}

- (void)keys:(NSNotification *)n {
    _keys = [n.name isEqualToString:UIKeyboardWillShowNotification] ? [n.userInfo[UIKeyboardFrameEndUserInfoKey] CGRectValue].size.height : 0;
    if (!_list.hidden) _list.contentInset = _list.scrollIndicatorInsets = UIEdgeInsetsMake(0, 0, _keys, 0);
}

- (void)endTyping {
    [self.view endEditing:YES];
    if (_types) { _types = NO; [self listItems]; }
    [self showRows:nil];
}

#pragma mark Search

- (BOOL)searchBarShouldBeginEditing:(UISearchBar *)b { if (!_lid.hidden) [self turnPage]; return YES; }

- (void)searchBarTextDidBeginEditing:(UISearchBar *)b {
    _types = YES;
    [self listItems];
    [self showRows:[HD2Saved matching:b.text]];
}

- (void)searchBar:(UISearchBar *)b textDidChange:(NSString *)s {
    if (!s.length) { _asked++; [self works:NO]; _found = nil; [self showPins]; [self listItems]; }
    if (b.isFirstResponder || !_list.hidden) [self showRows:[HD2Saved matching:s]];
}

static NSString *Trimmed(NSString *s) { return [s stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]]; }

- (void)searchBarSearchButtonClicked:(UISearchBar *)b {
    NSString *s = Trimmed(b.text);
    [self endTyping];
    if (s.length) [self find:s];
}

- (void)open:(UIViewController *)page { [self presentViewController:[[UINavigationController alloc] initWithRootViewController:page] animated:YES completion:nil]; }

- (void)pick:(id)x {                                    // out of bookmarks, recents, the list
    if ([x isKindOfClass:[NSString class]]) { _search.text = x; [self find:x]; return; }
    HD2Place *p = x;
    [HD2Saved remember:p];
    _search.text = p.title;
    [self showFound:@[ p ]];
}

- (void)find:(NSString *)s {
    [HD2Saved remember:s];
    int mine = ++_asked;
    [self works:YES];
    [_service find:s near:degrees_of(_map.look.c) zoom:_map.look.zoom done:^(NSArray *places, int status) {
        if (mine != self->_asked) return;
        [self works:NO];
        if (status != 200) [self failed:status title:L(@"Search Not Possible")];
        else if (!places.count) [self alert:L(@"No Results Found") text:nil];
        else [self showFound:places];
    }];
}

- (void)showFound:(NSArray *)places {
    [self letGo];
    _found = places;
    [self listItems];
    // as the first one is the best one: it is what the map goes to, with the others that lie near
    HD2Place *best = places[0];
    degrees lo = best.low, hi = best.high;
    if (metres_between(lo, hi) < 60000) for (HD2Place *p in places) if (metres_between(p.at, best.at) < 15000) {
        lo.lat = MIN(lo.lat, p.at.lat); lo.lon = MIN(lo.lon, p.at.lon);
        hi.lat = MAX(hi.lat, p.at.lat); hi.lon = MAX(hi.lon, p.at.lon);
    }
    [_map showLow:lo high:hi most:16 animated:YES];
    [self showPins];
    [self performSelector:@selector(chooseFirst) withObject:nil afterDelay:0.8];
}

- (void)chooseFirst { if (_mode == HD2Search && _found.count && !_map.chosen) _map.chosen = _found[0]; }

- (void)showPins {
    NSMutableArray *a = [NSMutableArray array];
    if (_mode == HD2Overview || _mode == HD2Stepping) {
        for (HD2Place *p in @[ _route.from, _route.to ]) if (!p.here) [a addObject:p];
    } else {
        [a addObjectsFromArray:_found ?: @[]];
        if (_pin) [a addObject:_pin];
    }
    _map.places = a;
}

- (void)showList {
    if (_mode == HD2Search) {
        NSMutableArray *rows = [NSMutableArray array];
        for (HD2Place *p in _found) [rows addObject:[HD2Row title:p.title note:p.subtitle picture:@"Row-pin.png"]];
        [self open:[[HD2ListPage alloc] initWithTitle:L(@"Results") rows:rows picked:^(NSUInteger i) {
            if (i >= self->_found.count) return;
            HD2Place *p = self->_found[i];
            [self letGo];
            [self->_map showLow:p.low high:p.high most:16 animated:NO];
            self->_map.chosen = p;
        }]];
        return;
    }
    NSMutableArray *rows = [NSMutableArray array];
    for (HD2Step *s in _route.steps) {
        NSString *far = s.metres >= 1 ? HD2Distance(s.metres) : nil;
        [rows addObject:[HD2Row title:s.what note:s.road && far ? [NSString stringWithFormat:@"%@ \u00b7 %@", s.road, far] : s.road ?: far picture:[@"Small-" stringByAppendingString:s.picture]]];
    }
    [self open:[[HD2ListPage alloc] initWithTitle:L(@"Directions") rows:rows picked:^(NSUInteger i) { [self goStep:i]; }]];
}

#pragma mark The map says

- (void)mapGrabbed:(HD2MapView *)m { [self letGo]; }
- (void)mapRests:(HD2MapView *)m { }
- (void)map:(HD2MapView *)m heldAt:(degrees)at { if (_mode == HD2Search) [self dropPin:at]; }

- (void)map:(HD2MapView *)m wantsMoreOf:(HD2Place *)p {
    [self open:[[HD2InfoPage alloc] initWithPlace:p act:^(HD2Act act) {
        if (act == HD2RemovePin) { self->_pin = nil; [self showPins]; return; }
        HD2Place *here = [HD2Place new];
        here.here = YES;
        [self endWay];
        [self askFrom:act == HD2WayTo ? here : p to:act == HD2WayTo ? p : here];
        [self goAsk];
    }]];
}

- (void)map:(HD2MapView *)m wantsWayTo:(HD2Place *)p {  // the car in the callout
    HD2Place *here = [HD2Place new];
    here.here = YES;
    [self endWay];
    [self askFrom:here to:p];
    [self goAsk];
}

- (void)map:(HD2MapView *)m trouble:(int)status {
    if (status == 200) { [self hush]; return; }
    [self say:status == 403 || status == 418 || status == 429 || status == 503 ? L(@"The map server is busy. It is asked again later.")
        : status == -5 ? L(@"The server could not prove who it is. Check the date and time of the phone.") : L(@"No connection to the map server.")];
}

- (void)dropPin:(degrees)at {
    HD2Place *p = [HD2Place new];
    p.at = p.low = p.high = at;
    p.dropped = YES;
    if (_mode != HD2Search) [self endWay];
    _pin = p;
    [self showPins];
    [self performSelector:@selector(choosePin) withObject:nil afterDelay:0.35];
    [_service nameOf:at done:^(HD2Place *found) {
        if (!found || self->_pin != p) return;
        p.name = found.name;
        p.lines = found.lines;
        p.country = found.country;
        [self->_map renamed:p];
    }];
}

- (void)choosePin { if (_pin) _map.chosen = _pin; }

#pragma mark The way

- (void)askWay {
    HD2Place *here = [HD2Place new], *to = _map.chosen;
    here.here = YES;
    [self askFrom:here to:to];
    if (!to) [_to becomeFirstResponder];
}

- (void)askFrom:(HD2Place *)a to:(HD2Place *)b {
    if (!_lid.hidden) [self turnPage];
    [self endTyping];
    [self setMode:HD2Asking];
    [self put:a into:_from];
    if (b) [self put:b into:_to];
}

- (void)put:(HD2Place *)p into:(UITextField *)f {
    if (f == _from) _fromPlace = p; else _toPlace = p;
    f.text = p.title;
    if (p.dropped && p.name) f.text = p.name;
    f.textColor = p.here ? [UIColor colorWithRed:0.1 green:0.35 blue:0.9 alpha:1] : [UIColor blackColor];
}

- (void)fill:(UITextField *)f with:(id)x {
    if ([x isKindOfClass:[HD2Place class]]) [self put:x into:f];
    else { if (f == _from) _fromPlace = nil; else _toPlace = nil; f.text = x; f.textColor = [UIColor blackColor]; }
    UITextField *other = f == _from ? _to : _from;
    if (!_typing) return;
    if (!other.text.length) [other becomeFirstResponder]; else [self endTyping];
}

- (NSArray *)rowsFor:(NSString *)s {
    HD2Place *here = [HD2Place new];
    here.here = YES;
    return [@[ here ] arrayByAddingObjectsFromArray:[HD2Saved matching:s]];
}

- (void)textFieldDidBeginEditing:(UITextField *)f { _typing = f; [self showRows:[self rowsFor:(f == _from ? _fromPlace : _toPlace) ? @"" : f.text]]; }
- (void)textFieldDidEndEditing:(UITextField *)f { if (_typing == f) _typing = nil; }

- (void)typed:(UITextField *)f {
    if (f == _from) _fromPlace = nil; else _toPlace = nil;
    f.textColor = [UIColor blackColor];
    [self showRows:[self rowsFor:f.text]];
}

- (BOOL)textFieldShouldReturn:(UITextField *)f {
    UITextField *other = f == _from ? _to : _from;
    if (!other.text.length) [other becomeFirstResponder]; else [self goAsk];
    return YES;
}

- (void)swap {
    HD2Place *a = _fromPlace, *b = _toPlace;
    NSString *s = _from.text, *t = _to.text;
    UIColor *c = _from.textColor;
    _from.text = t; _from.textColor = _to.textColor; _fromPlace = b;
    _to.text = s; _to.textColor = c; _toPlace = a;
}

- (void)howChanged {                                     // the chosen one is white, the others are dark, as in iOS 6
    _by = (HD2By)_how.selectedSegmentIndex;
    if (!Art(@"SegmentButtonSilver_fromuikit_", nil)) return;
    for (int i = 0; i < 3; i++) {
        BOOL on = i == _how.selectedSegmentIndex;
        NSString *ours = @[ @"By-car.png", @"By-foot.png", @"By-bike.png" ][(NSUInteger)i], *name = i ? @"Walking" : @"Driving";
        [_how setImage:i == 2 ? (on ? [UIImage imageNamed:ours] : Dark(ours)) : Art(on ? [name stringByAppendingString:@"-selected"] : name, ours) forSegmentAtIndex:(NSUInteger)i];
    }
}

- (void)goAsk {
    if (!Trimmed(_from.text).length || !Trimmed(_to.text).length) { [(Trimmed(_from.text).length ? _to : _from) becomeFirstResponder]; return; }
    [self endTyping];
    [self resolve];
}

// One after the other: the start, the end, the position, the way
- (void)resolve {
    if (_mode != HD2Asking) return;
    int mine = ++_asked;
    [self works:YES];
    for (int i = 0; i < 2; i++) {
        if (i ? _toPlace : _fromPlace) continue;
        UITextField *f = i ? _to : _from;
        NSString *s = Trimmed(f.text);
        [HD2Saved remember:s];
        [_service find:s near:degrees_of(_map.look.c) zoom:_map.look.zoom done:^(NSArray *places, int status) {
            if (mine != self->_asked) return;
            if (places.count) { [self put:places[0] into:f]; [self resolve]; return; }
            [self works:NO];
            if (status == 200) [self alert:L(@"No Results Found") text:s]; else [self failed:status title:L(@"Search Not Possible")];
        }];
        return;
    }
    if (_fromPlace.here && _toPlace.here) { [self works:NO]; [self alert:L(@"Start and end are the same place.") text:nil]; return; }
    if (_fromPlace.here || _toPlace.here) {
        HD2Place *p = _fromPlace.here ? _fromPlace : _toPlace;
        if (!_last) {                                   // -locationManager:didUpdateLocations: goes on from here
            _waits = YES;
            if ([self startLocating]) [self say:L(@"Your position is being found\u2026")]; else { _waits = NO; [self works:NO]; }
            return;
        }
        degrees d = { _last.coordinate.latitude, _last.coordinate.longitude };
        p.at = p.low = p.high = d;
    }
    HD2Place *a = _fromPlace, *b = _toPlace;
    [_service wayFrom:a to:b by:_by done:^(HD2Route *route, int status) {
        if (mine != self->_asked || self->_mode != HD2Asking) return;
        [self works:NO];
        if (!route) {
            if (status == 400 || status == 404) [self alert:L(@"Directions Not Available") text:L(@"No way between these places was found.")];
            else [self failed:status title:L(@"Directions Not Available")];
            return;
        }
        HD2Place *start = [HD2Place placeFrom:a.stored];
        start.here = a.here;
        start.dropped = NO;
        start.green = YES;
        if (!start.name) start.name = a.title;
        route.from = start;
        self->_route = route;
        [HD2Saved remember:b];
        [self letGo];
        self->_map.chosen = nil;
        [self overview];
    }];
}

- (void)overview {
    [self setDrives:NO];
    [self setMode:HD2Overview];
    [self showPins];
    if (_map.route != _route) _map.route = _route;
    [_map showRouteAnimated:YES];
}

- (void)startSteps {
    if (_route.from.here && _last) { [self drive:NO]; return; }
    [self goStep:0];
}

- (void)setDrives:(BOOL)yes {
    _drives = yes;
    [UIApplication sharedApplication].idleTimerDisabled = yes && !_away;
}

// AFRESH: wherever on the way the phone is, also back again; else from the start on
- (void)drive:(BOOL)afresh {
    NSUInteger n = _route.steps.count;
    NSMutableData *cum = [NSMutableData dataWithLength:(NSUInteger)_route.count * sizeof(double)], *marks = [NSMutableData dataWithLength:n * sizeof(double)];
    NSMutableData *at = [NSMutableData dataWithLength:n * sizeof(spot)], *metres = [NSMutableData dataWithLength:n * sizeof(double)];
    for (NSUInteger i = 0; i < n; i++) {
        HD2Step *s = _route.steps[i];
        ((spot *)at.mutableBytes)[i] = spot_of(s.at);
        ((double *)metres.mutableBytes)[i] = s.metres;
    }
    way_lengths(_route.points, _route.count, cum.mutableBytes);
    way_marks(_route.points, cum.bytes, _route.count, at.bytes, metres.bytes, (int)n, marks.mutableBytes);
    _metres = cum;
    _marks = marks;
    [self setDrives:YES];
    _far = afresh ? -1 : 0;
    _step = 0;
    [self showSign];
    [self setFollows:YES];
    [self advance];
    degrees d = { _last.coordinate.latitude, _last.coordinate.longitude };
    [_map goTo:d zoom:MAX(16, MIN(17, _map.look.zoom)) animated:YES];
}

- (void)advance {
    double acc = _last.horizontalAccuracy;
    if (acc > 60) return;                               // too vague to say which street it is
    degrees here = { _last.coordinate.latitude, _last.coordinate.longitude };
    _far = way_far(_route.points, _metres.bytes, _route.count, spot_of(here), MAX(40, acc * 1.5), _far);
    NSUInteger now = (NSUInteger)way_step(_marks.bytes, (int)_route.steps.count, _far);
    if (now > _step) { _step = now; if (!_away) [self showSign]; }
    if (_far < ((const double *)_metres.bytes)[_route.count - 1] - 25) return;
    [self setDrives:NO];                                // there
    if (_away) [self stopLocating];
}

- (void)stepOn { if (_step + 1 < _route.steps.count) [self goStep:_step + 1]; }
- (void)stepBack { if (_step) [self goStep:_step - 1]; }

- (void)goStep:(NSUInteger)i {
    if (i >= _route.steps.count) return;
    _step = i;
    HD2Step *s = _route.steps[i];
    [self setDrives:NO];
    [self letGo];
    [self showSign];
    [_map goTo:s.at zoom:MAX(16, MIN(17, _map.look.zoom)) animated:YES];
}

- (void)showSign {
    NSUInteger i = _step;
    HD2Step *s = _route.steps[i], *before = i ? _route.steps[i - 1] : nil;
    [self setMode:HD2Stepping];
    _signPicture.image = [UIImage imageNamed:s.picture];
    _signNote.text = before && before.metres >= 1 ? [NSString stringWithFormat:L(@"After %@"), HD2Distance(before.metres)] : HD2Distance(_route.metres);
    _signText.text = s.road ? [NSString stringWithFormat:@"%@\n%@", s.what, s.road] : s.what;
    _back.enabled = i > 0;
    _next.enabled = i + 1 < _route.steps.count;
}

- (void)endWay {
    [self setDrives:NO];
    _asked++;
    _waits = NO;
    [_service forgetWay];
    [self works:NO];
    [self endTyping];
    _route = nil;
    _map.route = nil;
    _fromPlace = _toPlace = nil;
    _from.text = _to.text = @"";
    [self setMode:HD2Search];
    [self showPins];
}

#pragma mark Where the phone is

- (void)setFollows:(BOOL)yes {
    _follows = yes;
    [_arrow setImage:yes ? Art(@"TrackingLocation", @"Locate.png") : Art(@"TrackingOff", @"Locate.png") forState:UIControlStateNormal];
}

- (void)letGo { [self setFollows:NO]; }

- (BOOL)startLocating {
    if (![CLLocationManager locationServicesEnabled]) {
        [self alert:L(@"Location Services Are Off") text:L(@"Turn them on in Settings > Privacy > Location Services.")];
        return NO;
    }
    CLAuthorizationStatus s = [CLLocationManager authorizationStatus];
    if (s == kCLAuthorizationStatusDenied || s == kCLAuthorizationStatusRestricted) {
        [self alert:L(@"Maps May Not Use Your Location") text:L(@"Allow it in Settings > Privacy > Location Services.")];
        return NO;
    }
    [self beginLocating];
    return YES;
}

- (void)beginLocating {
    if (_locating) return;
    if (!_where) {
        _where = [CLLocationManager new];
        _where.delegate = self;
        _where.desiredAccuracy = kCLLocationAccuracyBest;
        _where.distanceFilter = 3;
        _where.pausesLocationUpdatesAutomatically = NO;
    }
    _locating = YES;
    [_where startUpdatingLocation];
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(noPlace) object:nil];
    [self performSelector:@selector(noPlace) withObject:nil afterDelay:40];
}

- (void)noPlace {                                       // it goes on trying, but it says so
    if (_last || !_locating) return;
    if (_waits) { _waits = NO; [self works:NO]; }
    if (_follows || _mode == HD2Asking) [self say:L(@"Your position cannot be found at the moment.")];
}

- (void)locate {
    if (_follows) { [self letGo]; return; }
    if (![self startLocating]) return;
    [self setFollows:YES];
    if (_last && _mode == HD2Stepping && _route.from.here) [self drive:YES];
    else if (_last) [self followFrom:YES];
}

- (void)followFrom:(BOOL)far {
    degrees d = { _last.coordinate.latitude, _last.coordinate.longitude };
    double zoom = _map.look.zoom;
    if (far) {                                          // the circle must fit on the screen
        double fits = log2(110 * 156543.03 * cos(d.lat * M_PI / 180) / MAX(30, _last.horizontalAccuracy));
        zoom = MAX(zoom, MIN(16, MAX(9, floor(fits))));
    }
    [_map goTo:d zoom:zoom animated:YES];
}

- (void)locationManager:(CLLocationManager *)m didUpdateLocations:(NSArray *)all {
    CLLocation *l = all.lastObject;
    if (l.horizontalAccuracy < 0 || !CLLocationCoordinate2DIsValid(l.coordinate) || -l.timestamp.timeIntervalSinceNow > 300) return;
    BOOL first = !_last;
    _last = l;
    if (_drives) [self advance];
    if (_away) { if (_drives) [self stayAwake]; return; }
    degrees d = { l.coordinate.latitude, l.coordinate.longitude };
    [_map showPosition:d metres:l.horizontalAccuracy];
    if (first && _follows && _mode == HD2Stepping && _route.from.here && _step + 1 < _route.steps.count) [self drive:YES];
    else if (_follows) [self followFrom:first];
    if (_waits) { _waits = NO; [self hush]; [self resolve]; }
}

- (void)locationManager:(CLLocationManager *)m didFailWithError:(NSError *)e {
    if (e.code != kCLErrorDenied) return;               // "not known yet": it goes on by itself
    [self stopLocating];
    [self letGo];
    if (_waits) { _waits = NO; [self works:NO]; }
}

- (void)stopLocating {
    _locating = NO;
    [_where stopUpdatingLocation];
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(noPlace) object:nil];
}

#pragma mark Coming and going

// Left while a way is driven: ten minutes without any position are enough
- (void)stayAwake {
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(giveUp) object:nil];
    [self performSelector:@selector(giveUp) withObject:nil afterDelay:600];
}

- (void)giveUp {
    if (!_away) return;
    [self setDrives:NO];
    [self stopLocating];
}

- (void)sleep {
    _away = YES;
    [_tiles rest:YES];
    [_service left];
    [self setDrives:_drives && _locating];
    if (_drives) [self stayAwake];
    else {                                              // the receiver goes off: it costs battery, and nobody looks at the map
        [self stopLocating];
        _last = nil;
        [_map hidePosition];
    }
    degrees d = degrees_of(_map.look.c);
    [[NSUserDefaults standardUserDefaults] setObject:@[ @(d.lat), @(d.lon), @(_map.look.zoom) ] forKey:@"View"];
    [[NSUserDefaults standardUserDefaults] synchronize];
    [_tiles freeMemory];
}

- (void)wake {                                          // by itself only where it may: no question and no alert before the arrow is touched
    _away = NO;
    [_tiles rest:NO];
    [NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(giveUp) object:nil];
    if (_mode == HD2Stepping) [self showSign];
    if (_drives && _locating) {
        [self setDrives:YES];
        if (!_last) return;
        degrees d = { _last.coordinate.latitude, _last.coordinate.longitude };
        [_map showPosition:d metres:_last.horizontalAccuracy];
        if (_follows) [self followFrom:NO];
        return;
    }
    if ([CLLocationManager locationServicesEnabled] && [CLLocationManager authorizationStatus] == kCLAuthorizationStatusAuthorized) [self beginLocating];
    else {
        [self letGo];
        if (_waits) { _waits = NO; [self works:NO]; }
    }
}

- (void)didReceiveMemoryWarning { [_tiles freeMemory]; }          // not super: it would let go of the whole map

- (BOOL)shouldAutorotate { return NO; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }

@end

@interface HD2App : UIResponder <UIApplicationDelegate>
@property (strong, nonatomic) UIWindow *window;
@end

@implementation HD2App {
    HD2Maps *_maps;
}

- (BOOL)application:(UIApplication *)a didFinishLaunchingWithOptions:(NSDictionary *)o {
    HD2Look();
    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    _maps = [HD2Maps new];
    self.window.rootViewController = _maps;
    [self.window makeKeyAndVisible];
    [_maps wake];
    return YES;
}

- (void)applicationDidEnterBackground:(UIApplication *)a { [_maps sleep]; }
- (void)applicationWillEnterForeground:(UIApplication *)a { [_maps wake]; }
- (void)applicationWillTerminate:(UIApplication *)a { [_maps sleep]; }

@end

int main(int argc, char **argv) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"HD2App"); }
}
