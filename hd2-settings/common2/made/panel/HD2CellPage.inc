/* ================ Mobile Data ================
 * Included by HD2SettingsController.m. Shown only when the kernel has kern.leocell. The page writes its preferences file (switches, APN,
 * user name) and hands the password over a socket to leo-cell, which keeps it in memory; it is in no file and never shown again.
 *
 * "Phone Radio" and "Test SIM" go straight to kern.leocell and into no file. The radio is off after every start of the phone. "On" needs a tap
 * and a Yes to the question: the kernel gives a number when the question is shown and takes it back once, within a minute, from this process. */
#include <sys/socket.h>
#include <sys/un.h>
#include "hd2s_cell.h"

@interface PSTextFieldSpecifier : PSSpecifier
- (void)setPlaceholder:(NSString *)text;
@end
@interface PSSpecifier (HD2Cell)
- (void)setKeyboardType:(int)type autoCaps:(int)caps autoCorrection:(int)correction;
@end

enum { KindCell = 15, KindCellText = 16, KindCellShown = 23, KindCellRadio = 80, KindCellAccess = 81 };
enum { CellData, CellRoaming, CellApn, CellUser, CellPassword };
enum { CellNetwork, CellSignal, CellSim, CellConnection, CellUsed };
static NSString *const cellNames[] = { @"CellData", @"CellRoaming", @"CellApn", @"CellUser" };

static BOOL AskCell(struct leo_cell_state *s) { return Ask("kern.leocell", s, sizeof *s, LEO_CELL_VERSION) && s->have; }
static BOOL SendPassword(const char *text) {
	struct sockaddr_un a;
	char t[LEO_CELL_LOGIN_MAX];
	int fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0) return NO;
	memset(&a, 0, sizeof a);
	a.sun_len = sizeof a;
	a.sun_family = AF_UNIX;
	strlcpy(a.sun_path, "/private/var/run/leo-cell.sock", sizeof a.sun_path);
	memset(t, 0, sizeof t);
	strlcpy(t, text, sizeof t);
	BOOL good = !connect(fd, (struct sockaddr *)&a, sizeof a) && send(fd, t, sizeof t, 0) == (ssize_t)sizeof t;
	memset(t, 0, sizeof t);
	__asm__ volatile("" : : "r"(t) : "memory");
	close(fd);
	return good;
}

/* an order to the kernel; the answer is the state after it. Returns at once, the modem is not waited for */
static BOOL CellOrder(unsigned key, unsigned value, struct leo_cell_state *now) {
	struct leo_cell_set in;
	struct leo_cell_state out;
	size_t n = sizeof out;
	memset(&in, 0, sizeof in);
	in.version = LEO_CELL_VERSION;
	in.key = key;
	in.value = value;
	if (sysctlbyname("kern.leocell", &out, &n, &in, sizeof in) || n != sizeof out || out.version != LEO_CELL_VERSION) return NO;
	*now = out;
	return YES;
}
static BOOL Typing(UIView *view) {
	if ([view isKindOfClass:[UITextField class]] && [view isFirstResponder]) return YES;
	for (UIView *v in [view subviews]) if (Typing(v)) return YES;
	return NO;
}

@interface HD2CellController : HD2Page <UIAlertViewDelegate> {
	struct leo_cell_state _hd2Cell;
	BOOL _hd2HasCell;
	uint64_t _hd2CellSays;
	int _hd2CellToken;
	unsigned _hd2Ticket;
	UIAlertView *_hd2Question;
}
@end

@implementation HD2CellController

- (void)hd2Read {
	_hd2HasCell = AskCell(&_hd2Cell);
	_hd2CellSays = 0;
	if (!_hd2CellToken && notify_register_check("org.htcleo.cell", &_hd2CellToken)) _hd2CellToken = 0;
	if (_hd2CellToken) (void)notify_get_state(_hd2CellToken, &_hd2CellSays);
}
- (NSString *)hd2CellFile:(int)key {
	NSString *t = [(NSString *)CFPreferencesCopyAppValue((CFStringRef)cellNames[key], HD2S_DOMAIN) autorelease];
	return [t isKindOfClass:[NSString class]] ? t : @"";
}
- (id)hd2Now:(PSSpecifier *)row {
	static NSString *const states[CELL_S_END] = { @"CELL_WAITS", @"CELL_PLANE", @"CELL_CONNECTED", @"CELL_CONNECTS", @"CELL_OFF", @"CELL_ON_WIFI", @"CELL_RADIO_OFF",
		@"CELL_NO_SIM", @"CELL_LOCKED", @"CELL_BAD_SIM", @"CELL_NO_APN", @"CELL_ROAMS", @"CELL_NO_NETWORK", @"CELL_LOGIN", @"CELL_FAILED" };
	static NSString *const sims[CELL_SIM_END] = { @"CELL_WAITS", @"CELL_SIM_READY", @"CELL_NO_SIM", @"CELL_LOCKED", @"CELL_BAD_SIM" };
	static NSString *const access[] = { nil, @"2G (GSM)", @"2G (EDGE)", @"3G", @"3G (HSPA)" };
	int key = [[row propertyForKey:KEY] intValue], n;
	char text[24];
	switch ([[row propertyForKey:KIND] intValue]) {
	case KindCell: return [NSNumber numberWithBool:Number(cellNames[key]) > 0];
	case KindCellRadio: n = hd2s_cell_radio(&_hd2Cell); return [NSNumber numberWithBool:n == CELL_R_ON || n == CELL_R_STUCK];
	case KindCellAccess: n = hd2s_cell_access(&_hd2Cell); return n ? access[n] : [self hd2Text:@"CELL_WAITS"];
	case KindCellText: return key == CellPassword ? @"" : [self hd2CellFile:key];
	case KindCellShown:
		switch (key) {
		case CellNetwork: {
			NSString *name = _hd2Cell.carrier[0] ? [[[NSString alloc] initWithBytes:_hd2Cell.carrier length:strnlen(_hd2Cell.carrier, sizeof _hd2Cell.carrier) encoding:NSUTF8StringEncoding] autorelease] : nil;
			return name ? name : [self hd2Text:@"CELL_WAITS"];
		}
		case CellSignal: return _hd2Cell.signal ? [NSString stringWithFormat:@"%d dBm", _hd2Cell.signal] : [self hd2Text:@"CELL_WAITS"];
		case CellSim: return [self hd2Text:sims[hd2s_cell_sim(&_hd2Cell)]];
		case CellConnection:
			n = hd2s_cell_state(&_hd2Cell, (unsigned)_hd2CellSays, Number(cellNames[CellData]) > 0);
			return n == CELL_S_FAILED ? [NSString stringWithFormat:[self hd2Text:states[n]], (int)_hd2Cell.link_error] : [self hd2Text:states[n]];
		case CellUsed: {
			NSDictionary *d = [NSDictionary dictionaryWithContentsOfFile:@"/private/var/mobile/Library/Preferences/org.htcleo.celldata.plist"];
			long long now = [[d objectForKey:@"Now"] longLongValue], before = [[d objectForKey:@"Before"] longLongValue];
			hd2s_cell_amount(hd2s_cell_used(before, now, &_hd2Cell), text, sizeof text);
			return [NSString stringWithUTF8String:text];
		}
		}
	}
	return [super hd2Now:row];
}
/* The footers change with the test; making the rows again would lose a text that is being typed. */
- (void)hd2Look:(NSTimer *)timer {
	if (![self isViewLoaded] || !Typing([self view])) [super hd2Look:timer];
}
- (void)hd2Say:(NSString *)title text:(NSString *)text {
	UIAlertView *alert = [[UIAlertView alloc] initWithTitle:[self hd2Text:title] message:[self hd2Text:text] delegate:nil
	                                      cancelButtonTitle:[self hd2Text:@"CELL_OK"] otherButtonTitles:nil];
	[alert show];
	[alert release];
}
/* the switch slides to what is true */
- (void)hd2RadioRow {
	for (PSSpecifier *row in _hd2Specifiers)
		if ([[row propertyForKey:KIND] intValue] == KindCellRadio) { [self reloadSpecifier:row]; break; }
}
- (void)hd2Radio:(BOOL)on {
	if (!on) {                                     /* no question, no waiting */
		if (!CellOrder(LEO_CELL_RADIO, 0, &_hd2Cell)) [self hd2Say:@"CELL_TRY" text:@"CELL_TRY_OFF"];
	} else if (_hd2Question || _hd2Cell.radio_allowed) {
		;
	} else if (CellOrder(LEO_CELL_RADIO_ASK, 1, &_hd2Cell) && _hd2Cell.ticket) {
		_hd2Ticket = _hd2Cell.ticket;
		_hd2Cell.ticket = 0;
		_hd2Question = [[UIAlertView alloc] initWithTitle:[self hd2Text:@"CELL_RADIO_ASK"] message:[self hd2Text:@"CELL_RADIO_ASK_NOTE"] delegate:self
		                                cancelButtonTitle:[self hd2Text:@"CELL_CANCEL"] otherButtonTitles:[self hd2Text:@"CELL_TURN_ON"], nil];
		[_hd2Question show];
		return;
	} else [self hd2Say:@"CELL_TRY" text:@"CELL_TRY_NOTE"];
	[self performSelector:@selector(hd2RadioRow) withObject:nil afterDelay:0.4];
	[self hd2Soon];
}
- (void)alertView:(UIAlertView *)alert didDismissWithButtonIndex:(NSInteger)index {
	if (alert != _hd2Question) return;
	unsigned ticket = _hd2Ticket;
	BOOL yes = index != [alert cancelButtonIndex] && index >= 0;
	_hd2Ticket = 0;
	[_hd2Question setDelegate:nil];
	[_hd2Question autorelease];
	_hd2Question = nil;
	if (yes && (!ticket || !CellOrder(LEO_CELL_RADIO, ticket, &_hd2Cell))) [self hd2Say:@"CELL_TRY" text:@"CELL_TRY_NOTE"];
	[self hd2RadioRow];
	[self hd2Soon];
}
- (void)hd2CellTest:(PSSpecifier *)row {
	(void)row;
	if (!CellOrder(LEO_CELL_TEST, 1, &_hd2Cell)) [self hd2Say:@"CELL_TRY" text:@"CELL_TRY_NOTE"];
	[self hd2Soon];
}
- (void)hd2Set:(id)value specifier:(PSSpecifier *)row {
	int kind = [[row propertyForKey:KIND] intValue], key = [[row propertyForKey:KEY] intValue];
	if (kind == KindCellRadio) { [self hd2Radio:[value boolValue]]; return; }
	if (kind == KindCell) Put(cellNames[key], [value boolValue]);
	else if (kind == KindCellText) {
		char text[LEO_CELL_APN_MAX];
		const char *typed = [value isKindOfClass:[NSString class]] ? [value UTF8String] : "";
		BOOL good = hd2s_cell_text(typed ? typed : "", text, key == CellApn ? LEO_CELL_APN_MAX : LEO_CELL_LOGIN_MAX);
		if (good && key == CellPassword) good = SendPassword(text);
		else if (good) CFPreferencesSetAppValue((CFStringRef)cellNames[key], (CFPropertyListRef)[NSString stringWithUTF8String:text], HD2S_DOMAIN);
		memset(text, 0, sizeof text);
		if (!good) {
			UIAlertView *alert = [[UIAlertView alloc] initWithTitle:[self hd2Text:@"CELL_NOT_TAKEN"] message:[self hd2Text:@"CELL_LETTERS"] delegate:nil
			                                      cancelButtonTitle:[self hd2Text:@"CELL_OK"] otherButtonTitles:nil];
			[alert show];
			[alert release];
			[self performSelector:@selector(reloadSpecifier:) withObject:row afterDelay:0.4];     /* what is in the file again */
			return;
		}
	} else { [super hd2Set:value specifier:row]; return; }
	CFPreferencesAppSynchronize(HD2S_DOMAIN);
	[row setProperty:[self hd2Now:row] forKey:SHOWN];
	[self hd2Soon];
}
- (PSSpecifier *)hd2Field:(NSString *)text key:(int)key hint:(NSString *)hint {
	PSTextFieldSpecifier *row = [PSTextFieldSpecifier preferenceSpecifierNamed:[self hd2Text:text] target:self set:@selector(hd2Set:specifier:) get:@selector(hd2Get:) detail:Nil
	                                                                      cell:[PSTableCell cellTypeFromString:key == CellPassword ? @"PSSecureEditTextCell" : @"PSEditTextCell"] edit:Nil];
	[row setProperty:[NSNumber numberWithInt:KindCellText] forKey:KIND];
	[row setProperty:[NSNumber numberWithInt:key] forKey:KEY];
	[row setPlaceholder:[self hd2Text:hint]];
	[row setKeyboardType:UIKeyboardTypeASCIICapable autoCaps:UITextAutocapitalizationTypeNone autoCorrection:UITextAutocorrectionTypeNo];
	return row;
}
- (void)hd2FillRadio:(NSMutableArray *)list {
	int n = hd2s_cell_radio(&_hd2Cell);
	NSString *note = [self hd2Text:@"CELL_RADIO_NOTE"];
	if (n == CELL_R_STOPS || n == CELL_R_STUCK) note = [NSString stringWithFormat:@"%@\n\n%@", [self hd2Text:n == CELL_R_STOPS ? @"CELL_RADIO_STOPS" : @"CELL_RADIO_STUCK"], note];
	[list addObject:[self hd2Group:nil footer:note]];
	[list addObject:[self hd2Switch:@"CELL_RADIO" kind:KindCellRadio key:0 enabled:!_hd2Cell.plane || n == CELL_R_ON || n == CELL_R_STUCK]];     /* off is always possible */
}
- (void)hd2FillTest:(NSMutableArray *)list {
	static NSString *const says[CELL_T_END] = { @"CELL_T_NONE", @"CELL_T_NO_MODEM", @"CELL_T_OPERATOR_LOCK", @"CELL_T_PIN", @"CELL_T_PUK", @"CELL_T_NO_SIM", @"CELL_T_NO_SIM_OFF",
		@"CELL_T_READY_OFF", @"CELL_T_ALL", @"CELL_T_CALLS", @"CELL_T_DATA", @"CELL_T_DENIED", @"CELL_T_SEARCHING", @"CELL_T_NO_SIGNAL", @"CELL_T_ON_FAILED", @"CELL_T_OFF_FAILED",
		@"CELL_T_STAYS_OFF", @"CELL_T_RUNS" };
	[list addObject:[self hd2Group:@"CELL_TEST_TITLE" footer:[self hd2Text:says[hd2s_cell_test(&_hd2Cell)]]]];
	[list addObject:[self hd2Row:@"CELL_ACCESS" cell:@"PSTitleValueCell" kind:KindCellAccess key:0 enabled:YES]];
	[list addObject:[self hd2Button:@"CELL_TEST" action:@selector(hd2CellTest:) enabled:!_hd2Cell.testing]];
}
- (void)hd2Fill:(NSMutableArray *)list {
	if (!_hd2HasCell) return;
	BOOL data = (_hd2Cell.have & LEO_CELL_CAN_DATA) != 0;
	BOOL radio = (_hd2Cell.have & LEO_CELL_CAN_RADIO) != 0;
	if (radio) [self hd2FillRadio:list];
	[list addObject:[self hd2Group:nil footer:[self hd2Text:!data ? @"CELL_NOTE_ASK" : radio ? @"CELL_NOTE_RADIO" : @"CELL_NOTE"]]];
	[list addObject:[self hd2Switch:@"CELL_TITLE" kind:KindCell key:CellData enabled:data]];
	[list addObject:[self hd2Switch:@"CELL_ROAMING" kind:KindCell key:CellRoaming enabled:data]];
	if (data) {
		[list addObject:[self hd2Group:@"CELL_POINT" footer:[self hd2Text:@"CELL_POINT_NOTE"]]];
		[list addObject:[self hd2Field:@"CELL_APN" key:CellApn hint:@"CELL_APN_HINT"]];
		[list addObject:[self hd2Field:@"CELL_USER" key:CellUser hint:@"CELL_HINT"]];
		[list addObject:[self hd2Field:@"CELL_PASSWORD" key:CellPassword hint:@"CELL_HINT"]];
	}
	[list addObject:[self hd2Group:@"STATUS" footer:nil]];
	[list addObject:[self hd2Row:@"CELL_NETWORK" cell:@"PSTitleValueCell" kind:KindCellShown key:CellNetwork enabled:YES]];
	[list addObject:[self hd2Row:@"CELL_SIGNAL" cell:@"PSTitleValueCell" kind:KindCellShown key:CellSignal enabled:YES]];
	[list addObject:[self hd2Row:@"CELL_SIM" cell:@"PSTitleValueCell" kind:KindCellShown key:CellSim enabled:YES]];
	if (!data) return;
	[list addObject:[self hd2Row:@"CELL_CONNECTION" cell:@"PSTitleValueCell" kind:KindCellShown key:CellConnection enabled:YES]];
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"CELL_USED_NOTE"]]];
	[list addObject:[self hd2Row:@"CELL_USED" cell:@"PSTitleValueCell" kind:KindCellShown key:CellUsed enabled:YES]];
	[list addObject:[self hd2Button:@"CELL_RESET" action:@selector(hd2CellReset:) enabled:YES]];
	if (radio) [self hd2FillTest:list];
}
- (void)hd2CellReset:(PSSpecifier *)row {
	(void)row;
	long long n = Number(@"CellReset");
	Put(@"CellReset", n > 0 && n < 1000000 ? n + 1 : 1);
	CFPreferencesAppSynchronize(HD2S_DOMAIN);        /* leo-cell sets the counter back; the row follows within two seconds */
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"CELL_TITLE"]];
}
- (void)dealloc {
	[_hd2Question setDelegate:nil];
	[_hd2Question release];
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hd2RadioRow) object:nil];
	if (_hd2CellToken) (void)notify_cancel(_hd2CellToken);
	[super dealloc];
}
@end

