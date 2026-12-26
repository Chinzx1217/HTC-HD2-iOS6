/* ================ Mobile Data > Access Points ================
 * Included by HD2CellPage.inc before HD2CellController. Several access points are kept in this page's own preferences file (CellProfiles, CellProfile);
 * the one with the tick is copied into CellApn, CellUser and CellPassword, which leo-cell reads (the password not yet). Nothing here talks to the kernel. */
@interface PSListController (HD2Apn)
- (id)controllerForSpecifier:(PSSpecifier *)specifier;
- (void)pushController:(id)controller;
- (PSSpecifier *)specifier;
@end

enum { KindNetType = 82, KindProfile = 83, KindProfileText = 84, KindProtocol = 85 };
enum { PName, PApn, PUser, PPassword, PProxy, PPort, PServer, PMmsc, PMmsProxy, PMmsPort, PMcc, PMnc, PAuth, PType, PEnd };
enum { ProfilesMost = 20 };
static NSString *const profileKeys[PEnd] = { @"Name", @"Apn", @"User", @"Password", @"Proxy", @"Port", @"Server", @"MmsCenter", @"MmsProxy", @"MmsPort",
	@"Mcc", @"Mnc", @"AuthType", @"ApnType" };      /* AuthType 0 none, 1 PAP, 2 CHAP, 3 PAP or CHAP */

static id Stored(NSString *key, Class kind) {
	id v = [(id)CFPreferencesCopyAppValue((CFStringRef)key, HD2S_DOMAIN) autorelease];
	return [v isKindOfClass:kind] ? v : nil;
}
static void Store(NSString *key, id value) { CFPreferencesSetAppValue((CFStringRef)key, (CFPropertyListRef)value, HD2S_DOMAIN); }
static NSString *ProfileText(NSDictionary *p, int key) {
	id v = [p objectForKey:profileKeys[key]];
	return [v isKindOfClass:[NSString class]] ? v : @"";
}
static NSString *ProfileName(NSDictionary *p) {
	NSString *n = ProfileText(p, PName);
	return [n length] ? n : ProfileText(p, PApn);
}
/* the list, and the one with the tick into what leo-cell reads; -1 = none */
static void SaveProfiles(NSArray *list, int used) {
	NSDictionary *p = used >= 0 && used < (int)[list count] ? [list objectAtIndex:used] : nil;
	NSString *const to[3] = { @"CellApn", @"CellUser", @"CellPassword" };
	BOOL password = NO;
	Store(@"CellProfiles", list);
	Put(@"CellProfile", p ? used : -1);
	for (int i = 0; i < 3; ++i) {
		NSString *new = ProfileText(p, PApn + i), *old = Stored(to[i], [NSString class]);
		if ([new isEqualToString:old ? old : @""]) continue;
		if (i == 2) password = YES;
		Store(to[i], [new length] ? new : nil);
	}
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	struct leo_cell_state s;
	if (password && AskCell(&s) && s.have & LEO_CELL_CAN_DATA) {
		char text[LEO_CELL_LOGIN_MAX];
		if (hd2s_cell_text([ProfileText(p, PPassword) UTF8String], text, sizeof text)) (void)SendPassword(text);
		memset(text, 0, sizeof text);
	}
}
static NSMutableDictionary *Preset(NSString *name, NSString *apn, NSString *mnc) {        /* mnc: of Malaysia, nil = not known */
	NSMutableDictionary *p = [NSMutableDictionary dictionaryWithObjectsAndKeys:name, profileKeys[PName], apn, profileKeys[PApn], @"default", profileKeys[PType], nil];
	if (mnc) { [p setObject:@"502" forKey:profileKeys[PMcc]]; [p setObject:mnc forKey:profileKeys[PMnc]]; }
	return p;
}
/* The first time: three operators. An APN saved by an older page keeps its tick, as one of the three or as one of its own. */
static NSMutableArray *FirstProfiles(int *used) {
	NSMutableArray *list = [NSMutableArray arrayWithObjects:Preset(@"U Mobile", @"my3g", @"18"), Preset(@"Celcom (CelcomDigi)", @"celcom3g", @"19"), Preset(@"Digi (CelcomDigi)", @"diginet", @"16"), nil];
	NSString *const from[PEnd] = { nil, @"CellApn", @"CellUser", @"CellPassword", nil, nil, nil, @"MmsCenter", @"MmsProxy" };
	NSString *apn = Stored(@"CellApn", [NSString class]);
	*used = 0;
	if ([apn length]) {
		int n = 0;
		while (n < (int)[list count] && ![ProfileText([list objectAtIndex:n], PApn) isEqualToString:apn]) ++n;
		if (n == (int)[list count]) { [list insertObject:Preset(apn, apn, nil) atIndex:0]; n = 0; }
		*used = n;
	}
	for (int i = PUser; i < PEnd; ++i) {
		NSString *t = from[i] ? Stored(from[i], [NSString class]) : nil;
		if ([t length]) [[list objectAtIndex:*used] setObject:t forKey:profileKeys[i]];
	}
	return list;
}
static NSMutableArray *Profiles(int *used) {
	NSArray *stored = Stored(@"CellProfiles", [NSArray class]);
	if (!stored) {
		NSMutableArray *first = FirstProfiles(used);
		SaveProfiles(first, *used);
		return first;
	}
	NSMutableArray *list = [NSMutableArray array];
	for (id p in stored) [list addObject:[p isKindOfClass:[NSDictionary class]] ? [NSMutableDictionary dictionaryWithDictionary:p] : [NSMutableDictionary dictionary]];
	long long n = Number(@"CellProfile");
	*used = n >= 0 && n < (long long)[list count] ? (int)n : -1;
	return list;
}
static void RemoveProfile(int i) {
	int used;
	NSMutableArray *list = Profiles(&used);
	if (i < 0 || i >= (int)[list count]) return;
	[list removeObjectAtIndex:i];
	if (used == i) used = [list count] ? 0 : -1;
	else if (used > i) --used;
	SaveProfiles(list, used);
}

static BOOL ProfileWide(int key) { return key == PMmsc || key == PProxy || key == PServer || key == PMmsProxy || key == PType; }
static BOOL ProfileDigits(int key) { return key == PPort || key == PMmsPort || key == PMcc || key == PMnc; }
/* an address or a number: every visible ASCII character, or digits only */
static BOOL WideText(const char *in, char *out, size_t size, BOOL digits) {
	size_t n = 0;
	while (*in == ' ') ++in;
	for (; *in; ++in) {
		if (*in == ' ' && !in[strspn(in, " ")]) break;
		if (*in < 0x21 || *in > 0x7e || (digits && (*in < '0' || *in > '9')) || n + 1 >= size) return NO;
		out[n++] = *in;
	}
	out[n] = 0;
	return YES;
}

/* ---- one access point ---- */
@interface HD2ApnController : HD2Page <UIActionSheetDelegate> {
	UIActionSheet *_hd2Sheet;
	BOOL _hd2Gone;
}
@end
@implementation HD2ApnController
- (int)hd2Index { return [[[self specifier] propertyForKey:KEY] intValue]; }
- (NSMutableDictionary *)hd2Profile {
	int used, i = [self hd2Index];
	NSMutableArray *list = Profiles(&used);
	return !_hd2Gone && i >= 0 && i < (int)[list count] ? [list objectAtIndex:i] : nil;
}
- (PSSpecifier *)hd2Field:(NSString *)text key:(int)key hint:(NSString *)hint {
	PSTextFieldSpecifier *row = [PSTextFieldSpecifier preferenceSpecifierNamed:[self hd2Text:text] target:self set:@selector(hd2Set:specifier:) get:@selector(hd2Get:) detail:Nil
	                                                                      cell:[PSTableCell cellTypeFromString:key == PPassword ? @"PSSecureEditTextCell" : @"PSEditTextCell"] edit:Nil];
	[row setProperty:[NSNumber numberWithInt:KindProfileText] forKey:KIND];
	[row setProperty:[NSNumber numberWithInt:key] forKey:KEY];
	[row setPlaceholder:[self hd2Text:hint]];
	[row setKeyboardType:key == PName ? UIKeyboardTypeDefault : ProfileDigits(key) ? UIKeyboardTypeNumbersAndPunctuation : ProfileWide(key) ? UIKeyboardTypeURL : UIKeyboardTypeASCIICapable
	            autoCaps:key == PName ? UITextAutocapitalizationTypeWords : UITextAutocapitalizationTypeNone autoCorrection:UITextAutocorrectionTypeNo];
	return row;
}
- (void)hd2Fill:(NSMutableArray *)list {
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"APN_NOTE"]]];
	[list addObject:[self hd2Field:@"APN_TITLE" key:PName hint:@"CELL_HINT"]];
	[list addObject:[self hd2Field:@"CELL_APN" key:PApn hint:@"CELL_APN_HINT"]];
	[list addObject:[self hd2Field:@"CELL_USER" key:PUser hint:@"CELL_HINT"]];
	[list addObject:[self hd2Field:@"CELL_PASSWORD" key:PPassword hint:@"CELL_HINT"]];
	[list addObject:[self hd2Group:@"MORE_STORED" footer:[self hd2Text:@"MORE_NOTE"]]];
	[list addObject:[self hd2Field:@"MMS_PROXY" key:PProxy hint:@"CELL_HINT"]];
	[list addObject:[self hd2Field:@"MMS_PORT" key:PPort hint:@"CELL_HINT"]];
	[list addObject:[self hd2Field:@"APN_SERVER" key:PServer hint:@"CELL_HINT"]];
	[list addObject:[self hd2Field:@"MMS_CENTER" key:PMmsc hint:@"CELL_HINT"]];
	[list addObject:[self hd2Field:@"MMS_VIA" key:PMmsProxy hint:@"CELL_HINT"]];
	[list addObject:[self hd2Field:@"MMS_VIA_PORT" key:PMmsPort hint:@"CELL_HINT"]];
	[list addObject:[self hd2Field:@"APN_MCC" key:PMcc hint:@"CELL_HINT"]];
	[list addObject:[self hd2Field:@"APN_MNC" key:PMnc hint:@"CELL_HINT"]];
	[list addObject:[self hd2List:@"APN_AUTH" kind:KindProfileText key:PAuth values:[NSArray arrayWithObjects:@"0", @"1", @"2", @"3", nil]
	                       titles:[NSArray arrayWithObjects:[self hd2Text:@"AUTH_NONE"], [self hd2Text:@"AUTH_PAP"], [self hd2Text:@"AUTH_CHAP"], [self hd2Text:@"AUTH_BOTH"], nil] enabled:YES]];
	[list addObject:[self hd2Field:@"APN_KIND" key:PType hint:@"CELL_HINT"]];
	[list addObject:[self hd2Row:@"APN_PROTOCOL" cell:@"PSTitleValueCell" kind:KindProtocol key:0 enabled:YES]];
	[list addObject:[self hd2Group:nil footer:nil]];
	[list addObject:[self hd2Button:@"APN_DELETE" action:@selector(hd2DeleteAsk:) enabled:YES]];
}
- (id)hd2Now:(PSSpecifier *)row {
	int kind = [[row propertyForKey:KIND] intValue], key = [[row propertyForKey:KEY] intValue];
	if (kind == KindProtocol) return @"IPv4";
	if (kind != KindProfileText) return [super hd2Now:row];
	NSString *text = ProfileText([self hd2Profile], key);
	return key == PAuth && ![text length] ? @"0" : text;
}
/* making the rows again would lose a text that is being typed */
- (void)hd2Look:(NSTimer *)timer {
	if (![self isViewLoaded] || !Typing([self view])) [super hd2Look:timer];
}
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindProfileText) { [super hd2Set:value specifier:row]; return; }
	int key = [[row propertyForKey:KEY] intValue], used, i = [self hd2Index];
	NSMutableArray *list = Profiles(&used);
	if (_hd2Gone || i < 0 || i >= (int)[list count]) return;
	NSString *text = [value isKindOfClass:[NSString class]] ? value : @"";
	BOOL digits = ProfileDigits(key), port = key == PPort || key == PMmsPort, good;
	if (key == PName) {
		text = [text stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
		good = [text length] <= 40;
	} else {
		char out[256];
		const char *in = [text UTF8String];
		if (!in) in = "";
		good = digits || ProfileWide(key) ? WideText(in, out, port ? 6 : digits ? 4 : sizeof out, digits) && (!port || atoi(out) < 65536)
				&& (!*out || (key != PMcc && key != PMnc) || strlen(out) >= (key == PMcc ? 3 : 2))
			: hd2s_cell_text(in, out, key == PApn ? LEO_CELL_APN_MAX : LEO_CELL_LOGIN_MAX);
		if (good) text = [NSString stringWithUTF8String:out];
		memset(out, 0, sizeof out);
	}
	if (!good) {
		UIAlertView *alert = [[UIAlertView alloc] initWithTitle:[self hd2Text:@"CELL_NOT_TAKEN"]
		                                                message:[self hd2Text:key == PName ? @"APN_TOO_LONG" : port ? @"MMS_DIGITS" : digits ? @"APN_CODES" : ProfileWide(key) ? @"MMS_NO_SPACES" : @"CELL_LETTERS"]
		                                               delegate:nil cancelButtonTitle:[self hd2Text:@"CELL_OK"] otherButtonTitles:nil];
		[alert show];
		[alert release];
		[self performSelector:@selector(reloadSpecifier:) withObject:row afterDelay:0.4];     /* what is in the file again */
		return;
	}
	if (![text isEqualToString:ProfileText([list objectAtIndex:i], key)]) {
		[[list objectAtIndex:i] setObject:text forKey:profileKeys[key]];
		SaveProfiles(list, used);
	}
	[row setProperty:text forKey:SHOWN];
}
- (void)hd2DeleteAsk:(PSSpecifier *)row {
	(void)row;
	if (_hd2Sheet) return;
	[[self view] endEditing:YES];
	_hd2Sheet = [[UIActionSheet alloc] initWithTitle:[self hd2Text:@"APN_DELETE_ASK"] delegate:self cancelButtonTitle:[self hd2Text:@"CELL_CANCEL"]
	                          destructiveButtonTitle:[self hd2Text:@"APN_DELETE_YES"] otherButtonTitles:nil];
	[_hd2Sheet showInView:[self view]];
}
- (void)actionSheet:(UIActionSheet *)sheet didDismissWithButtonIndex:(NSInteger)index {
	if (sheet != _hd2Sheet) return;
	BOOL yes = index == [sheet destructiveButtonIndex];
	[_hd2Sheet setDelegate:nil];
	[_hd2Sheet autorelease];
	_hd2Sheet = nil;
	if (!yes || _hd2Gone) return;
	RemoveProfile([self hd2Index]);
	_hd2Gone = YES;                                /* the index now belongs to another one */
	[[self navigationController] popViewControllerAnimated:YES];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"APN_EDIT"]];
}
- (void)viewWillDisappear:(BOOL)animated {
	[[self view] endEditing:YES];                  /* a text without Return is stored too */
	[super viewWillDisappear:animated];
}
- (void)dealloc {
	[_hd2Sheet setDelegate:nil];
	[_hd2Sheet release];
	[super dealloc];
}
@end

/* a blue tick, or the same place empty */
static UIImage *TickImage(BOOL on) {
	UIGraphicsBeginImageContextWithOptions(CGSizeMake(18, 18), NO, 0);
	if (on) {
		UIBezierPath *p = [UIBezierPath bezierPath];
		[p moveToPoint:CGPointMake(2.5f, 9.5f)];
		[p addLineToPoint:CGPointMake(7, 14.5f)];
		[p addLineToPoint:CGPointMake(15, 3)];
		[p setLineWidth:2.6f];
		[[UIColor colorWithRed:0.22f green:0.33f blue:0.53f alpha:1] setStroke];
		[p stroke];
	}
	UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return image;
}
