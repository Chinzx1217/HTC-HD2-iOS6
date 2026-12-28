/* ================ Mobile Data > Start by itself, Carriers, Refused Network ================
 * Included by HD2CellPage.inc before HD2CellController. All of it goes through kern.leocellnets (cell\auto\v2\leo_cell_nets.h, VERSION 2).
 * Shown is only what the modem said; nothing on the SIM is changed and no order is given without a tap, except the search while Carriers is open. */
#include "leo_cell_nets.h"

enum { KindStart = 86, KindCarrier = 87, KindCause = 88 };

static BOOL AskNets(struct leo_cell_nets *n) { return Ask("kern.leocellnets", n, sizeof *n, LEO_NETS_VERSION); }
static BOOL NetsOrder(unsigned what, NSString *number, unsigned access, unsigned value) {
	struct leo_cell_nets_order o;
	memset(&o, 0, sizeof o);
	o.version = LEO_NETS_VERSION;
	o.what = what;
	o.access = access;
	o.value = value;
	if (number && ![number getCString:o.number maxLength:sizeof o.number encoding:NSASCIIStringEncoding]) return NO;
	return !sysctlbyname("kern.leocellnets", NULL, NULL, &o, sizeof o);
}
/* search, choose, ask why: only with the radio on and no data connection, which needs the modem for itself */
static BOOL NetsReady(const struct leo_cell_state *c) { return c->radio_allowed && !c->plane && c->link != LEO_CELL_LINK_UP; }

/* on until somebody switches it off; it always shows what the person chose, also after a start that did not work */
static BOOL StartShown(void) {
	long long v = Number(@"CellStart");
	return v == Off || v > 0;
}
static NSString *StartNote(BOOL there, const struct leo_cell_nets *n) {
	if (!there) return @"START_NOT_HERE";
	switch (n->start) {
	case LEO_START_OFF: return @"START_IS_OFF";
	case LEO_START_DONE: return @"START_DONE";
	case LEO_START_FAILED: return @"START_FAILED";
	case LEO_START_RESET: return @"START_RESET";
	case LEO_START_NEXT: return @"START_NEXT";
	case LEO_START_NOT_HERE: return @"START_NOT_HERE";
	}
	return @"START_RUNS";
}
/* the choice 2G / 3G: what became of it */
static NSString *TypeNote(BOOL there, const struct leo_cell_nets *n) {
	if (!there || n->start == LEO_START_NOT_HERE) return @"NET_NOTE";
	switch (n->type_state) {
	case LEO_TYPE_TRYING: return @"NET_TRYING";
	case LEO_TYPE_SET: return @"NET_SET";
	case LEO_TYPE_NOT_OFFERED: return @"NET_NOT_OFFERED";
	case LEO_TYPE_REFUSED: return @"NET_REFUSED";
	}
	return @"NET_LATER";
}
/* 3GPP 24.008, 10.5.3.6 */
static NSString *CauseNote(const struct leo_cell_nets *n) {
	if (!n->cause) return @"REFUSE_SILENT";
	if (n->cause_kind) return @"REFUSE_OTHER";
	switch (n->cause) {
	case 2: case 3: return @"REFUSE_SIM";
	case 5: case 6: return @"REFUSE_PHONE";
	case 11: return @"REFUSE_NETWORK";
	case 12: case 13: case 15: return @"REFUSE_AREA";
	case 17: case 22: return @"REFUSE_BUSY";
	}
	return @"REFUSE_OTHER";
}

/* ---- why a network refuses ---- */
@interface HD2RefusedPage : HD2Page <UIAlertViewDelegate> {
	struct leo_cell_nets _nets;
	BOOL _there, _ready;
	UIAlertView *_ask;
}
@end
@implementation HD2RefusedPage
- (void)hd2Read {
	struct leo_cell_state c;
	_there = AskNets(&_nets);
	_ready = _there && AskCell(&c) && NetsReady(&c);
}
- (id)hd2Now:(PSSpecifier *)row {
	if ([[row propertyForKey:KIND] intValue] != KindCause) return [super hd2Now:row];
	return _nets.cause ? [NSString stringWithFormat:@"%u", _nets.cause] : [self hd2Text:@"CELL_WAITS"];
}
- (void)hd2Fill:(NSMutableArray *)list {
	BOOL runs = _there && _nets.asked == LEO_NETS_SEARCHING;
	[list addObject:[self hd2Group:nil footer:[self hd2Text:!_there ? @"CARRIER_UNAVAILABLE" : runs ? @"REFUSE_RUNS" : _ready ? @"REFUSE_NOTE" : @"CARRIER_WAIT"]]];
	[list addObject:[self hd2Button:@"REFUSE_ASK" action:@selector(hd2Ask:) enabled:_ready && !runs]];
	if (_there && _nets.asked == LEO_NETS_FAILED) [list addObject:[self hd2Group:nil footer:[self hd2Text:@"REFUSE_NO_ANSWER"]]];
	if (_there && _nets.asked == LEO_NETS_DONE) {
		char why[LEO_NETS_WHY_MAX];
		NSMutableString *note = [NSMutableString stringWithString:[self hd2Text:CauseNote(&_nets)]];
		strlcpy(why, _nets.why, sizeof why);
		NSString *words = [NSString stringWithUTF8String:why];
		if ([words length]) [note appendFormat:@"\n\n%@ %@", [self hd2Text:@"REFUSE_WORDS"], words];
		if (_nets.barred_count) {
			[note appendFormat:@"\n\n%@", [self hd2Text:@"REFUSE_BARRED"]];
			for (unsigned i = 0; i < _nets.barred_count && i < LEO_NETS_BARRED; ++i) {
				char number[8];
				strlcpy(number, _nets.barred[i], sizeof number);
				[note appendFormat:i ? @", %s" : @" %s", number];
			}
		}
		[list addObject:[self hd2Group:@"REFUSE_ANSWER" footer:note]];
		[list addObject:[self hd2Row:@"REFUSE_CAUSE" cell:@"PSTitleValueCell" kind:KindCause key:0 enabled:YES]];
	}
	[list addObject:[self hd2Group:@"REFUSE_TRY_TITLE" footer:[self hd2Text:@"REFUSE_TRY"]]];
}
- (void)hd2Ask:(PSSpecifier *)row {
	(void)row;
	if (_ask) return;
	_ask = [[UIAlertView alloc] initWithTitle:[self hd2Text:@"REFUSE_ASK"] message:[self hd2Text:@"REFUSE_ASK_NOTE"] delegate:self
	                        cancelButtonTitle:[self hd2Text:@"CELL_CANCEL"] otherButtonTitles:[self hd2Text:@"REFUSE_YES"], nil];
	[_ask show];
}
- (void)alertView:(UIAlertView *)alert didDismissWithButtonIndex:(NSInteger)index {
	if (alert != _ask) return;
	BOOL yes = index >= 0 && index != [alert cancelButtonIndex];
	[_ask setDelegate:nil];
	[_ask autorelease];
	_ask = nil;
	if (!yes) return;
	if (!NetsOrder(LEO_NETS_WHY, nil, 0, 0)) {
		UIAlertView *no = [[UIAlertView alloc] initWithTitle:[self hd2Text:@"CELL_TRY"] message:[self hd2Text:@"CARRIER_WAIT"] delegate:nil
		                                   cancelButtonTitle:[self hd2Text:@"CELL_OK"] otherButtonTitles:nil];
		[no show];
		[no release];
	}
	[self hd2Look:nil];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"REFUSE_TITLE"]];
}
- (void)dealloc {
	[_ask setDelegate:nil];
	[_ask release];
	[super dealloc];
}
@end

/* ---- the networks that are really there ---- */
@interface HD2CarrierPage : HD2Page {
	struct leo_cell_nets _nets, _drawn;
	BOOL _there, _ready, _open;
	NSTimeInterval _next;
}
@end
@implementation HD2CarrierPage
- (void)hd2Read {
	struct leo_cell_state c;
	_there = AskNets(&_nets);
	_ready = _there && AskCell(&c) && NetsReady(&c);
	NSTimeInterval now = [NSDate timeIntervalSinceReferenceDate];
	if (!_open || !_ready || _nets.pick == LEO_PICK_TRYING) return;
	if (_nets.state == LEO_NETS_SEARCHING) { _next = now + 45; return; }        /* counted from the end of the search */
	if (now < _next) return;
	if (NetsOrder(LEO_NETS_SCAN, nil, 0, 0)) _nets.state = LEO_NETS_SEARCHING;
	_next = now + 10;
}
- (NSString *)hd2CarrierNote {
	if (!_there) return @"CARRIER_UNAVAILABLE";
	if (!_ready) return @"CARRIER_WAIT";
	if (_nets.pick == LEO_PICK_TRYING) return @"CARRIER_PICKING";
	if (_nets.pick == LEO_PICK_REFUSED) return @"CARRIER_REFUSED";
	if (_nets.state == LEO_NETS_SEARCHING || _nets.state == LEO_NETS_NONE) return @"CARRIER_SCAN";
	if (_nets.state == LEO_NETS_FAILED) return @"CARRIER_FAILED";
	return _nets.count ? @"CARRIER_AGAIN" : @"CARRIER_EMPTY";
}
- (PSSpecifier *)hd2Carrier:(NSString *)name number:(NSString *)number key:(int)key tick:(BOOL)tick {
	PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:name target:self set:NULL get:@selector(hd2Get:) detail:Nil cell:[PSTableCell cellTypeFromString:@"PSTitleValueCell"] edit:Nil];
	[row setProperty:[NSNumber numberWithInt:KindCarrier] forKey:KIND];
	[row setProperty:[NSNumber numberWithInt:key] forKey:KEY];
	[row setProperty:[NSNumber numberWithBool:tick] forKey:@"hd2Tick"];
	if (number) [row setProperty:number forKey:@"hd2Number"];
	if (!_ready || _nets.pick == LEO_PICK_TRYING) [row setProperty:[NSNumber numberWithBool:NO] forKey:ENABLED];
	return row;
}
- (id)hd2Now:(PSSpecifier *)row {
	int i = [[row propertyForKey:KEY] intValue];
	if ([[row propertyForKey:KIND] intValue] != KindCarrier) return [super hd2Now:row];
	if (i < 0 || i >= (int)_nets.count || i >= LEO_NETS_MAX) return @"";
	NSString *type = _nets.net[i].access == 2 ? @"3G" : _nets.net[i].access < 2 ? @"2G" : @"";
	return _nets.net[i].status == LEO_NET_FORBIDDEN ? [NSString stringWithFormat:@"%@ %@", type, [self hd2Text:@"CARRIER_FORBIDDEN"]] : type;
}
- (void)hd2Fill:(NSMutableArray *)list {
	_drawn = _nets;
	[list addObject:[self hd2Group:nil footer:[self hd2Text:[self hd2CarrierNote]]]];
	[list addObject:[self hd2Carrier:[self hd2Text:@"CARRIER_AUTO"] number:nil key:-1 tick:_there && (_nets.pick == LEO_PICK_AUTO || _nets.pick == LEO_PICK_REFUSED)]];
	BOOL first = YES;
	for (unsigned i = 0; _there && i < _nets.count && i < LEO_NETS_MAX; ++i) {
		struct leo_net e = _nets.net[i];
		e.name[sizeof e.name - 1] = e.number[sizeof e.number - 1] = 0;
		if (!e.number[0]) continue;
		NSString *number = [NSString stringWithUTF8String:e.number], *name = [NSString stringWithUTF8String:e.name];
		if (first) { [list addObject:[self hd2Group:@"CARRIER_FOUND" footer:nil]]; first = NO; }
		[list addObject:[self hd2Carrier:[name length] && ![name isEqualToString:number] ? [NSString stringWithFormat:@"%@ (%@)", name, number] : number
		                          number:number key:(int)i tick:e.status == LEO_NET_CURRENT]];
	}
	[list addObject:[self hd2Group:nil footer:nil]];
	[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"REFUSE_TITLE"] target:self set:NULL get:NULL detail:[HD2RefusedPage class]
	                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
}
- (void)hd2Look:(NSTimer *)timer {
	[super hd2Look:timer];
	if (!_hd2Specifiers || !memcmp(&_drawn, &_nets, sizeof _nets)) return;       /* ticks are not in the names of the rows */
	[self hd2Keep:[self hd2Build]];
	[self reloadSpecifiers];
}
- (PSSpecifier *)hd2RowAt:(NSIndexPath *)path {
	PSSpecifier *row = [self specifierAtIndex:[self indexForIndexPath:path]];
	return [[row propertyForKey:KIND] intValue] == KindCarrier ? row : nil;
}
- (UITableViewCell *)tableView:(UITableView *)table cellForRowAtIndexPath:(NSIndexPath *)path {
	UITableViewCell *cell = [super tableView:table cellForRowAtIndexPath:path];
	PSSpecifier *row = [self hd2RowAt:path];
	if (row) {
		[cell setAccessoryType:[[row propertyForKey:@"hd2Tick"] boolValue] ? UITableViewCellAccessoryCheckmark : UITableViewCellAccessoryNone];
		[cell setSelectionStyle:[row propertyForKey:ENABLED] ? UITableViewCellSelectionStyleNone : UITableViewCellSelectionStyleBlue];
	}
	return cell;
}
- (void)tableView:(UITableView *)table didSelectRowAtIndexPath:(NSIndexPath *)path {
	PSSpecifier *row = [self hd2RowAt:path];
	if (!row) { [super tableView:table didSelectRowAtIndexPath:path]; return; }
	[table deselectRowAtIndexPath:path animated:YES];
	if ([row propertyForKey:ENABLED]) return;
	int i = [[row propertyForKey:KEY] intValue];
	NSString *number = [row propertyForKey:@"hd2Number"];
	if (!number) (void)NetsOrder(LEO_NETS_AUTO, nil, 0, 0);
	else if (i >= 0 && i < LEO_NETS_MAX) (void)NetsOrder(LEO_NETS_PICK, number, _nets.net[i].access <= 7 ? _nets.net[i].access : LEO_NET_ANY, 0);
	[self hd2Soon];
}
- (void)viewWillAppear:(BOOL)animated {
	_open = YES;
	_next = 0;
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"CARRIERS"]];
}
- (void)viewWillDisappear:(BOOL)animated {
	_open = NO;
	[super viewWillDisappear:animated];
	if (_there) (void)NetsOrder(LEO_NETS_FORGET, nil, 0, 0);        /* the search ends with the page */
}
@end
