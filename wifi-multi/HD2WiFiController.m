/* HTC HD2 iOS 6 Wi-Fi settings page, laid out like Apple's own:
 *
 *   [ Wi-Fi                      (switch) ]
 *   Choose a Network...  (spinner while scanning)
 *   [ (check/spinner) Name    (lock)(signal) ]  ...
 *   [ Other...                            >  ]
 *
 * It talks only to hd2wifi.h (our driver interface), never to wifid.
 *
 * PSListController precautions kept from the RUN55 status pane (and
 * re-checked in the phone's Preferences.framework with tools/disasm.py):
 *  - the specifier array is cached and retained by THIS class
 *    (_hd2Specifiers); the superclass getter is never called, because it
 *    loads a plist named after the Settings row with the wrong target;
 *  - it is published through [super setSpecifiers:], which is a no-op when
 *    the array is unchanged and otherwise retains it, rebuilds the group
 *    metadata and reloads the table;
 *  - setSpecifiers: can re-enter -specifiers, hence the _hd2Publishing guard;
 *  - -reloadSpecifiers releases and clears the superclass copy and then asks
 *    -specifiers again, so a rebuild = drop our cache + reloadSpecifiers;
 *  - manual retain/release, ARM-mode code, no ivar of the superclass touched.
 * No driver call ever blocks the main thread; PBKDF2 runs on a worker thread.
 */
#import "Preferences.h"
#import "HD2WiFiViews.h"
#import "HD2WiFiPasswordController.h"
#import "HD2WiFiDetailController.h"
#import "hd2wifi.h"
#include <string.h>

#define HD2_POLL_SECONDS 1.0
static NSString *const HD2ProfilesDomain = @"org.htcleo.wifi.profiles";
static NSString *const HD2SavedRow = @"hd2.saved.row";
static NSString *const HD2SavedListRow = @"hd2.saved.list";
static NSArray *HD2Profiles(void) {
 id stored = [(id)CFPreferencesCopyAppValue(CFSTR("Networks"), (CFStringRef)HD2ProfilesDomain) autorelease];
 return [stored isKindOfClass:[NSArray class]] ? stored : [NSArray array];
}
static void HD2Remember(NSDictionary *record) {
 NSMutableArray *all = [NSMutableArray arrayWithArray:HD2Profiles()];
 NSData *ssid = [record objectForKey:@"SSID"];
 for (NSInteger i = (NSInteger)[all count] - 1; i >= 0; --i)
  if ([[[all objectAtIndex:i] objectForKey:@"SSID"] isEqual:ssid]) [all removeObjectAtIndex:i];
 [all addObject:record];
 CFPreferencesSetAppValue(CFSTR("Networks"), (CFPropertyListRef)all, (CFStringRef)HD2ProfilesDomain);
 CFPreferencesAppSynchronize((CFStringRef)HD2ProfilesDomain);
}

#define HD2_RESCAN_TICKS 10          /* polls between scans while the page is open */
#define HD2_JOIN_TIMEOUT_TICKS 40
#define HD2_POWER_SETTLE_TICKS 10

@interface HD2WiFiController : PSListController {
	NSArray *_hd2Specifiers;
	BOOL _hd2Publishing;
	NSTimer *_hd2Timer;
	hd2wifi_status_t _hd2Status;
	hd2wifi_network _hd2Networks[HD2WIFI_MAX_NETWORKS];
	int _hd2Count;
	unsigned _hd2Shown;              /* signature of what the table shows */
	int _hd2Ticks;
	/* switch: what the user asked for, until the driver agrees */
	BOOL _hd2PowerPending, _hd2PowerWanted;
	int _hd2PowerTicks;
	/* join in progress (from the tap until joined / failed) */
	BOOL _hd2JoinPending, _hd2JoinStarted;
    BOOL _hd2ShowSaved;
	int _hd2JoinTicks;
	hd2wifi_network _hd2JoinTarget;  /* kept after the join: the only source for a hidden network's row */
	/* network waiting for its password sheet */
	hd2wifi_network _hd2PromptTarget;
	/* the saved key did not work: the next tap on that network asks for the password */
	BOOL _hd2JoinSaved, _hd2AskAgain;
	NSDictionary *_hd2PendingProfile;
	hd2wifi_network _hd2AskTarget;
}
@end

static NSString *HD2NetworkName(const uint8_t *ssid, unsigned length) {
	NSString *name = [[NSString alloc] initWithBytes:ssid length:length encoding:NSUTF8StringEncoding];
	if (!name) name = [[NSString alloc] initWithBytes:ssid length:length encoding:NSISOLatin1StringEncoding];
	return [name autorelease];
}

static BOOL HD2SameSSID(const uint8_t *a, unsigned al, const uint8_t *b, unsigned bl) {
	return al == bl && al && !memcmp(a, b, al);
}

static int HD2Bars(int rssi) { return rssi >= -60 ? 3 : rssi >= -75 ? 2 : 1; }

static int HD2CompareNetworks(const void *x, const void *y) {
	const hd2wifi_network *a = x, *b = y;
	unsigned n = a->ssid_len < b->ssid_len ? a->ssid_len : b->ssid_len;
	for (unsigned i = 0; i < n; i++) {
		int ca = a->ssid[i], cb = b->ssid[i];
		if (ca >= 'a' && ca <= 'z') ca -= 32;
		if (cb >= 'a' && cb <= 'z') cb -= 32;
		if (ca != cb) return ca - cb;
	}
	return (int)a->ssid_len - (int)b->ssid_len;
}

@implementation HD2WiFiController

/* ---- state ---------------------------------------------------------- */

- (BOOL)hd2PowerShown {
	return _hd2PowerPending ? _hd2PowerWanted : (_hd2Status.available && _hd2Status.power);
}

- (int)hd2MarkFor:(const hd2wifi_network *)net {
	if (_hd2JoinPending && HD2SameSSID(net->ssid, net->ssid_len, _hd2JoinTarget.ssid, _hd2JoinTarget.ssid_len))
		return HD2MarkJoining;
	if (!HD2SameSSID(net->ssid, net->ssid_len, _hd2Status.ssid, _hd2Status.ssid_len)) return HD2MarkNone;
	if (_hd2Status.state == HD2WIFI_STATE_JOINED) return _hd2JoinPending ? HD2MarkNone : HD2MarkJoined;
	if (_hd2Status.state == HD2WIFI_STATE_JOINING) return HD2MarkJoining;
	return HD2MarkNone;
}

/* Reads driver state; one row per network name (strongest), hidden ones
 * dropped, sorted by name like Apple's list. */
- (void)hd2ReadState {
	hd2wifi_status(&_hd2Status);
	static hd2wifi_network raw[HD2WIFI_MAX_NETWORKS];
	int n = [self hd2PowerShown] && _hd2Status.power ? hd2wifi_scan_results(raw, HD2WIFI_MAX_NETWORKS) : 0;
	int count = 0;
	for (int i = 0; i < n; i++) {
		if (!raw[i].ssid_len || raw[i].ssid_len > HD2WIFI_SSID_MAX) continue;
		int j = 0;
		for (; j < count; j++)
			if (HD2SameSSID(raw[i].ssid, raw[i].ssid_len, _hd2Networks[j].ssid, _hd2Networks[j].ssid_len)) break;
		if (j == count) _hd2Networks[count++] = raw[i];
		else if (raw[i].rssi > _hd2Networks[j].rssi) _hd2Networks[j] = raw[i];
	}
	/* a network that does not announce its name is not in the scan: show it while it is ours */
	const uint8_t *ssid = _hd2JoinPending ? _hd2JoinTarget.ssid : _hd2Status.ssid;
	unsigned length = _hd2JoinPending ? _hd2JoinTarget.ssid_len : _hd2Status.ssid_len;
	if ([self hd2PowerShown] && length && count < HD2WIFI_MAX_NETWORKS &&
	    (_hd2JoinPending || _hd2Status.state == HD2WIFI_STATE_JOINED || _hd2Status.state == HD2WIFI_STATE_JOINING)) {
		int j = 0;
		while (j < count && !HD2SameSSID(ssid, length, _hd2Networks[j].ssid, _hd2Networks[j].ssid_len)) j++;
		if (j == count) {
			hd2wifi_network *net = &_hd2Networks[count++];
			memset(net, 0, sizeof *net);
			memcpy(net->ssid, ssid, length);
			net->ssid_len = (uint8_t)length;
			net->security = HD2SameSSID(ssid, length, _hd2JoinTarget.ssid, _hd2JoinTarget.ssid_len)
				? _hd2JoinTarget.security : HD2WIFI_SEC_WPA2_PSK;
			net->rssi = _hd2Status.rssi ? _hd2Status.rssi : -70;
		}
	}
	qsort(_hd2Networks, (size_t)count, sizeof _hd2Networks[0], HD2CompareNetworks);
	_hd2Count = count;
}

- (unsigned)hd2Signature {
	unsigned h = 2166136261u;
#define HD2_MIX(v) (h = (h ^ (unsigned)(v)) * 16777619u)
	HD2_MIX(_hd2Status.available); HD2_MIX([self hd2PowerShown]); HD2_MIX(_hd2Count); HD2_MIX([HD2Profiles() count]); HD2_MIX(_hd2ShowSaved);
	for (int i = 0; i < _hd2Count; i++) {
		const hd2wifi_network *net = &_hd2Networks[i];
		for (unsigned k = 0; k < net->ssid_len; k++) HD2_MIX(net->ssid[k]);
		HD2_MIX(net->security); HD2_MIX(HD2Bars(net->rssi)); HD2_MIX([self hd2MarkFor:net]); HD2_MIX(0x100);
	}
#undef HD2_MIX
	return h;
}

/* ---- specifiers ----------------------------------------------------- */

- (NSArray *)hd2BuildSpecifiers {
	NSMutableArray *list = [NSMutableArray array];
	[list addObject:[PSSpecifier emptyGroupSpecifier]];
	PSSpecifier *power = [PSSpecifier preferenceSpecifierNamed:HD2WiFiText(@"Networks", @"WI-FI", @"Wi-Fi") target:self
	                                                       set:@selector(hd2SetPower:specifier:) get:@selector(hd2Power:)
	                                                    detail:Nil cell:[PSTableCell cellTypeFromString:@"PSSwitchCell"] edit:Nil];
	if (!_hd2Status.available) [power setProperty:[NSNumber numberWithBool:NO] forKey:@"enabled"];
	[list addObject:power];
	if ([self hd2PowerShown]) {
		PSSpecifier *group = [PSSpecifier groupSpecifierWithName:HD2WiFiText(@"Networks", @"CHOOSE", @"Choose a Network\u2026")];
		[group setProperty:[NSNumber numberWithBool:YES] forKey:HD2KeyHeader];
		[list addObject:group];
		int linkCell = [PSTableCell cellTypeFromString:@"PSLinkCell"];
		for (int i = 0; i < _hd2Count; i++) {
			const hd2wifi_network *net = &_hd2Networks[i];
			PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:HD2NetworkName(net->ssid, net->ssid_len) target:self
			                                                     set:NULL get:NULL detail:Nil cell:linkCell edit:Nil];
			[row setProperty:[HD2WiFiNetworkCell class] forKey:@"cellClass"];
			[row setProperty:[NSNumber numberWithInt:i] forKey:HD2KeyNetwork];
			[row setProperty:[NSNumber numberWithBool:net->security != HD2WIFI_SEC_OPEN] forKey:HD2KeySecure];
			[row setProperty:[NSNumber numberWithInt:HD2Bars(net->rssi)] forKey:HD2KeyBars];
			[row setProperty:[NSNumber numberWithInt:[self hd2MarkFor:net]] forKey:HD2KeyMark];
			[list addObject:row];
		}
		PSSpecifier *other = [PSSpecifier preferenceSpecifierNamed:HD2WiFiText(@"Networks", @"OTHER", @"Other\u2026") target:self
		                                                       set:NULL get:NULL detail:Nil cell:linkCell edit:Nil];
		[other setProperty:[HD2WiFiNetworkCell class] forKey:@"cellClass"];
		[other setProperty:[NSNumber numberWithBool:YES] forKey:HD2KeyOther];
		[list addObject:other];
        NSArray *saved = HD2Profiles();
        PSSpecifier *savedLink = [PSSpecifier preferenceSpecifierNamed:@"Saved Networks" target:self set:NULL get:NULL detail:Nil cell:linkCell edit:Nil];
        [savedLink setProperty:[NSNumber numberWithBool:YES] forKey:HD2SavedListRow];
        [savedLink setProperty:[HD2WiFiNetworkCell class] forKey:@"cellClass"];
        [savedLink setProperty:[NSNumber numberWithBool:YES] forKey:HD2KeyOther];
        [list addObject:savedLink];
        if (_hd2ShowSaved) for (NSUInteger savedIndex = 0; savedIndex < [saved count]; ++savedIndex) {
            NSDictionary *entry = [saved objectAtIndex:savedIndex];
            NSData *ssid = [entry objectForKey:@"SSID"];
            if (![ssid isKindOfClass:[NSData class]] || ![ssid length] || [ssid length] > 32) continue;
            NSString *name = HD2NetworkName([ssid bytes], (unsigned)[ssid length]);
            PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:name target:self set:NULL get:NULL detail:Nil cell:linkCell edit:Nil];
            [row setProperty:entry forKey:HD2SavedRow];
            [row setProperty:[HD2WiFiNetworkCell class] forKey:@"cellClass"];
            [row setProperty:[NSNumber numberWithInt:-(int)savedIndex - 1] forKey:HD2KeyNetwork];
            [row setProperty:[NSNumber numberWithBool:[[entry objectForKey:@"Security"] intValue] != HD2WIFI_SEC_OPEN] forKey:HD2KeySecure];
            [row setProperty:[NSNumber numberWithInt:0] forKey:HD2KeyBars];
            [row setProperty:[NSNumber numberWithInt:HD2SameSSID([ssid bytes], (unsigned)[ssid length], _hd2Status.ssid, _hd2Status.ssid_len) && _hd2Status.state == HD2WIFI_STATE_JOINED ? HD2MarkJoined : HD2MarkNone] forKey:HD2KeyMark];
            [list addObject:row];
        }
	}
	return list;
}

- (id)specifiers {
	if (!_hd2Specifiers) {
		[self hd2ReadState];
		_hd2Specifiers = [[self hd2BuildSpecifiers] retain];
		_hd2Shown = [self hd2Signature];
	}
	if (!_hd2Publishing) { _hd2Publishing = YES; [super setSpecifiers:_hd2Specifiers]; _hd2Publishing = NO; }
	return _hd2Specifiers;
}

- (void)hd2Rebuild {
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hd2Rebuild) object:nil];
	[_hd2Specifiers release];
	_hd2Specifiers = nil;
	[self reloadSpecifiers];
	[self hd2UpdateSpinner];
}

- (void)hd2UpdateSpinner {
	UIActivityIndicatorView *spinner = (UIActivityIndicatorView *)[[self table] viewWithTag:HD2HeaderSpinnerTag];
	if (!spinner) return;
	if (_hd2Status.scanning) [spinner startAnimating]; else [spinner stopAnimating];
}

/* ---- switch --------------------------------------------------------- */

- (id)hd2Power:(PSSpecifier *)specifier {
	(void)specifier;
	return [NSNumber numberWithBool:[self hd2PowerShown]];
}

- (void)hd2SetPower:(id)value specifier:(PSSpecifier *)specifier {
	(void)specifier;
	BOOL on = [value boolValue];
	_hd2PowerPending = YES; _hd2PowerWanted = on; _hd2PowerTicks = 0;
	if (!on) _hd2JoinPending = NO;
	hd2wifi_set_power(on);
	if (on) hd2wifi_scan_start();
	_hd2Ticks = 0;
	/* let the switch finish sliding before the table is reloaded */
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hd2Rebuild) object:nil];
	[self performSelector:@selector(hd2Rebuild) withObject:nil afterDelay:0.35];
}

/* ---- polling -------------------------------------------------------- */

- (void)hd2CannotJoin:(NSString *)name because:(NSString *)reason {
	NSString *title = [NSString stringWithFormat:HD2WiFiText(@"AirPort", @"WIFI_ERROR_3_6", @"Unable to join the network\n\u201c%@\u201d"), name];
	UIAlertView *alert = [[UIAlertView alloc] initWithTitle:title message:reason delegate:nil
	                                      cancelButtonTitle:HD2WiFiText(@"AirPort", @"WIFI_ERROR_OK", @"Dismiss") otherButtonTitles:nil];
	[alert show];
	[alert release];
}

- (void)hd2JoinFailed {
	NSString *name = HD2NetworkName(_hd2JoinTarget.ssid, _hd2JoinTarget.ssid_len);
	_hd2JoinPending = NO;
    [_hd2PendingProfile release]; _hd2PendingProfile = nil;
	if (_hd2JoinSaved) { _hd2AskAgain = YES; _hd2AskTarget = _hd2JoinTarget; }
	hd2wifi_join_over();
	[self hd2CannotJoin:name because:nil];
}

- (void)hd2Poll:(NSTimer *)timer {
	(void)timer;
	_hd2Ticks++;
	[self hd2ReadState];
	if (_hd2PowerPending) {
		BOOL actual = _hd2Status.available && _hd2Status.power;
		if (actual == _hd2PowerWanted || ++_hd2PowerTicks > HD2_POWER_SETTLE_TICKS) _hd2PowerPending = NO;
	}
	if (_hd2JoinPending && _hd2JoinStarted) {
		BOOL ours = HD2SameSSID(_hd2Status.ssid, _hd2Status.ssid_len, _hd2JoinTarget.ssid, _hd2JoinTarget.ssid_len);
		if (_hd2Status.state == HD2WIFI_STATE_JOINED && ours) {
            if (_hd2PendingProfile) HD2Remember(_hd2PendingProfile);
            [_hd2PendingProfile release]; _hd2PendingProfile = nil;
            _hd2JoinPending = _hd2AskAgain = NO;
        }
		else if (_hd2Status.state == HD2WIFI_STATE_FAILED || _hd2Status.state == HD2WIFI_STATE_OFF ||
		         ++_hd2JoinTicks > HD2_JOIN_TIMEOUT_TICKS) [self hd2JoinFailed];
	}
	if ([self hd2PowerShown] && _hd2Status.power && !_hd2Status.scanning && !_hd2JoinPending &&
	    _hd2Ticks % HD2_RESCAN_TICKS == 0) hd2wifi_scan_start();
	if ([self hd2Signature] != _hd2Shown) [self hd2Rebuild];
	else [self hd2UpdateSpinner];
}

- (void)hd2StopTimer {
	[_hd2Timer invalidate];
	_hd2Timer = nil;                 /* the run loop owned it */
	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hd2Rebuild) object:nil];
}

- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:HD2WiFiText(@"Networks", @"WI-FI", @"Wi-Fi")];
	[self hd2ReadState];
	if (_hd2Status.available && _hd2Status.power) hd2wifi_scan_start();
	_hd2Ticks = 0;
	if ([self hd2Signature] != _hd2Shown) [self hd2Rebuild];
	if (!_hd2Timer)
		_hd2Timer = [NSTimer scheduledTimerWithTimeInterval:HD2_POLL_SECONDS target:self selector:@selector(hd2Poll:)
		                                           userInfo:nil repeats:YES];
}

- (void)viewWillDisappear:(BOOL)animated {
	[self hd2StopTimer];             /* the timer retains self: never leave it running */
	[super viewWillDisappear:animated];
}

- (void)dealloc {
	[self hd2StopTimer];
	[_hd2Specifiers release];
    [_hd2PendingProfile release];
	[super dealloc];
}

/* ---- table ---------------------------------------------------------- */

- (BOOL)hd2IsNetworksSection:(int)section {
	int index = [self indexOfGroup:section];
	if (index < 0 || index >= (int)[_hd2Specifiers count]) return NO;
	return [[_hd2Specifiers objectAtIndex:index] propertyForKey:HD2KeyHeader] != nil;
}

- (UIView *)tableView:(UITableView *)tableView viewForHeaderInSection:(int)section {
	if (![self hd2IsNetworksSection:section]) return [super tableView:tableView viewForHeaderInSection:section];
	UIView *header = HD2WiFiNetworksHeader(HD2WiFiText(@"Networks", @"CHOOSE", @"Choose a Network\u2026"), tableView.bounds.size.width);
	if (_hd2Status.scanning) [(UIActivityIndicatorView *)[header viewWithTag:HD2HeaderSpinnerTag] startAnimating];
	return header;
}

- (float)tableView:(UITableView *)tableView heightForHeaderInSection:(int)section {
	if (![self hd2IsNetworksSection:section]) return [super tableView:tableView heightForHeaderInSection:section];
	return HD2WiFiNetworksHeaderHeight();
}

- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)indexPath {
	int index = [self indexForIndexPath:indexPath];
	PSSpecifier *row = index >= 0 && index < (int)[_hd2Specifiers count] ? [_hd2Specifiers objectAtIndex:index] : nil;
	NSNumber *which = [row propertyForKey:HD2KeyNetwork];
    if ([row propertyForKey:HD2SavedListRow]) {
        _hd2ShowSaved = !_hd2ShowSaved;
        [self hd2Rebuild];
        return;
    }
    NSDictionary *saved = [row propertyForKey:HD2SavedRow];
    if (saved) {
        NSData *ssid = [saved objectForKey:@"SSID"], *key = [saved objectForKey:@"PMK"];
        NSNumber *security = [saved objectForKey:@"Security"];
        if (![ssid isKindOfClass:[NSData class]] || ![key isKindOfClass:[NSData class]] ||
            ![security isKindOfClass:[NSNumber class]] || ![ssid length] || [ssid length] > 32) return;
        hd2wifi_network net = {0};
        memcpy(net.ssid, [ssid bytes], [ssid length]); net.ssid_len = (uint8_t)[ssid length];
        net.security = [security intValue];
        _hd2JoinTarget = net; _hd2JoinPending = _hd2JoinStarted = YES; _hd2JoinSaved = YES;
        _hd2JoinTicks = 0;
        if (hd2wifi_join_with_key(net.ssid, net.ssid_len, net.security, [key bytes], [key length]) != HD2WIFI_OK)
            [self hd2JoinFailed];
        return;
    }
	if ([row propertyForKey:HD2KeyOther]) {
		[tableView deselectRowAtIndexPath:indexPath animated:YES];
		if (!_hd2JoinPending) [self hd2ShowSheet:nil security:HD2WIFI_SEC_WPA2_PSK join:@selector(hd2OtherEntered:)];
		return;
	}
	if (!which) { [super tableView:tableView didSelectRowAtIndexPath:indexPath]; return; }
	[tableView deselectRowAtIndexPath:indexPath animated:YES];
	int i = [which intValue];
	if (i < 0 || i >= _hd2Count) return;
	hd2wifi_network net = _hd2Networks[i];
	NSString *name = HD2NetworkName(net.ssid, net.ssid_len);
	BOOL ask = _hd2AskAgain && HD2SameSSID(net.ssid, net.ssid_len, _hd2AskTarget.ssid, _hd2AskTarget.ssid_len);
	/* the row may be older than the connection */
	hd2wifi_status(&_hd2Status);
	switch (hd2wifi_tap(&_hd2Status, &net, _hd2JoinPending, ask)) {
	case HD2WIFI_TAP_UNSUPPORTED: [self hd2CannotJoin:name because:HD2WiFiOwnText(HD2OwnUnsupported)]; break;
	case HD2WIFI_TAP_JOIN: [self hd2Join:&net password:nil]; break;
	case HD2WIFI_TAP_JOIN_SAVED: [self hd2JoinSaved:&net]; break;
	case HD2WIFI_TAP_PASSWORD:
		_hd2PromptTarget = net;
		[self hd2ShowSheet:name security:net.security join:@selector(hd2PasswordEntered:)];
		break;
	}
}

- (void)hd2ShowSheet:(NSString *)name security:(int)security join:(SEL)join {
	HD2WiFiPasswordController *sheet = [[HD2WiFiPasswordController alloc]
		initWithNetworkName:name security:security target:self join:join cancel:@selector(hd2PasswordCancelled)];
	UINavigationController *nav = [[UINavigationController alloc] initWithRootViewController:sheet];
	[self presentViewController:nav animated:YES completion:nil];
	[nav release];
	[sheet release];
}

/* The blue detail button of a row (sent up the responder chain by the cell): the network's own page, as Apple's. */
- (void)hd2ShowDetail:(UIButton *)sender {
	int i = (int)sender.tag;
	if (i < 0) {
		NSArray *saved = HD2Profiles();
		NSUInteger index = (NSUInteger)(-i - 1);
		if (index >= [saved count]) return;
		NSData *ssid = [[saved objectAtIndex:index] objectForKey:@"SSID"];
		if (![ssid isKindOfClass:[NSData class]] || ![ssid length] || [ssid length] > 32) return;
		HD2WiFiDetailController *page = [[HD2WiFiDetailController alloc]
			initWithName:HD2NetworkName([ssid bytes], (unsigned)[ssid length]) ssid:ssid list:self];
		[page setRootController:[self rootController]];
		[page setParentController:self];
		[self pushController:page];
		[page release];
		return;
	}
	if (i < 0 || i >= _hd2Count) return;
	const hd2wifi_network *net = &_hd2Networks[i];
	HD2WiFiDetailController *page = [[HD2WiFiDetailController alloc]
		initWithName:HD2NetworkName(net->ssid, net->ssid_len) ssid:[NSData dataWithBytes:net->ssid length:net->ssid_len] list:self];
	[page setRootController:[self rootController]];
	[page setParentController:self];
	[self pushController:page];
	[page release];
}

/* from that page: a join of this network is no longer wanted */
- (void)hd2Forgot:(NSData *)ssid {
	if (!HD2SameSSID([ssid bytes], (unsigned)[ssid length], _hd2JoinTarget.ssid, _hd2JoinTarget.ssid_len)) return;
	_hd2JoinPending = _hd2AskAgain = NO;
	memset(&_hd2JoinTarget, 0, sizeof _hd2JoinTarget);
}

/* ---- join ----------------------------------------------------------- */

- (void)hd2PasswordCancelled {
	[self dismissViewControllerAnimated:YES completion:nil];
}

- (void)hd2PasswordEntered:(NSString *)password {
	[self dismissViewControllerAnimated:YES completion:nil];
	[self hd2Join:&_hd2PromptTarget password:password];
}

/* "Other Network": name and security were typed, nothing is known from a scan */
- (void)hd2OtherEntered:(HD2WiFiPasswordController *)sheet {
	hd2wifi_network net;
	memset(&net, 0, sizeof net);
	const char *name = [[sheet hd2NetworkName] UTF8String];
	size_t length = name ? strlen(name) : 0;
	NSString *password = [sheet hd2Password];
	net.security = (uint8_t)[sheet hd2Security];
	if (length && length <= HD2WIFI_SSID_MAX) {
		memcpy(net.ssid, name, length);
		net.ssid_len = (uint8_t)length;
		[self hd2Join:&net password:net.security == HD2WIFI_SEC_OPEN ? nil : password];
	}
	[self dismissViewControllerAnimated:YES completion:nil];
}

- (void)hd2JoinSaved:(const hd2wifi_network *)net {
	_hd2JoinTarget = *net;
	_hd2JoinPending = _hd2JoinSaved = YES; _hd2JoinTicks = 0;
	_hd2JoinStarted = hd2wifi_join_saved(net->ssid, net->ssid_len) == HD2WIFI_OK;
	if (!_hd2JoinStarted) [self hd2JoinFailed];
	if ([self hd2Signature] != _hd2Shown) [self hd2Rebuild];
}

- (void)hd2Join:(const hd2wifi_network *)net password:(NSString *)password {
	_hd2JoinTarget = *net;
	_hd2JoinSaved = NO;
	_hd2JoinPending = YES; _hd2JoinStarted = NO; _hd2JoinTicks = 0;
	NSDictionary *job = [NSDictionary dictionaryWithObjectsAndKeys:
		[NSData dataWithBytes:net length:sizeof *net], @"network", password, @"password", nil];
	/* PBKDF2 (4096 rounds) takes a noticeable time on this CPU: not on the main thread */
	[self performSelectorInBackground:@selector(hd2DeriveKey:) withObject:job];
	if ([self hd2Signature] != _hd2Shown) [self hd2Rebuild];
}

- (void)hd2DeriveKey:(NSDictionary *)job {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	hd2wifi_network net;
	[[job objectForKey:@"network"] getBytes:&net length:sizeof net];
	uint8_t key[HD2WIFI_KEY_MAX];
	int length = hd2wifi_derive_key(net.ssid, net.ssid_len, net.security,
	                                [[job objectForKey:@"password"] UTF8String], key);
	NSDictionary *result = [NSDictionary dictionaryWithObjectsAndKeys:
		[job objectForKey:@"network"], @"network", [NSNumber numberWithInt:length], @"length",
		[NSData dataWithBytes:key length:sizeof key], @"key", nil];
	memset(key, 0, sizeof key);
	[self performSelectorOnMainThread:@selector(hd2KeyReady:) withObject:result waitUntilDone:NO];
	[pool release];
}

- (void)hd2KeyReady:(NSDictionary *)result {
	hd2wifi_network net;
	[[result objectForKey:@"network"] getBytes:&net length:sizeof net];
	/* ignore a result that is no longer the join the user is waiting for */
	if (!_hd2JoinPending || _hd2JoinStarted ||
	    !HD2SameSSID(net.ssid, net.ssid_len, _hd2JoinTarget.ssid, _hd2JoinTarget.ssid_len)) return;
	int length = [[result objectForKey:@"length"] intValue];
	int status = length < 0 ? length
		: hd2wifi_join_with_key(net.ssid, net.ssid_len, net.security, [[result objectForKey:@"key"] bytes], (size_t)length);
	if (status < 0) { [self hd2JoinFailed]; if ([self hd2Signature] != _hd2Shown) [self hd2Rebuild]; return; }
    if (status == HD2WIFI_OK) {
        NSData *ssid = [NSData dataWithBytes:net.ssid length:net.ssid_len];
        NSDictionary *profile = [NSDictionary dictionaryWithObjectsAndKeys:
            ssid, @"SSID", [NSNumber numberWithInt:net.security], @"Security",
            [NSData dataWithBytes:[[result objectForKey:@"key"] bytes] length:(NSUInteger)length], @"PMK", nil];
        [_hd2PendingProfile release]; _hd2PendingProfile = [profile retain];
    }
	_hd2JoinStarted = YES; _hd2JoinTicks = 0;
}
@end
