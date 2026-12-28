#import "HD2WiFiSaved.h"
#import "HD2WiFiList.h"
#import "HD2WiFiViews.h"
#include <string.h>

static CFStringRef const HD2ProfilesDomain = CFSTR("org.htcleo.wifi.profiles");

/* ---- the file ---- */
static NSArray *HD2Profiles(void) {
	id stored = [(id)CFPreferencesCopyAppValue(CFSTR("Networks"), HD2ProfilesDomain) autorelease];
	NSMutableArray *good = [NSMutableArray array];
	if (![stored isKindOfClass:[NSArray class]]) return good;
	for (id entry in stored) {
		if (![entry isKindOfClass:[NSDictionary class]]) continue;
		NSData *ssid = [entry objectForKey:@"SSID"], *key = [entry objectForKey:@"PMK"];
		if (![ssid isKindOfClass:[NSData class]] || ![ssid length] || [ssid length] > HD2WIFI_SSID_MAX ||
		    ![key isKindOfClass:[NSData class]] || ![[entry objectForKey:@"Security"] isKindOfClass:[NSNumber class]]) continue;
		[good addObject:entry];
	}
	return good;
}

static NSUInteger HD2ProfileIndex(NSArray *all, NSData *ssid) {
	for (NSUInteger i = 0; i < [all count]; ++i)
		if ([[[all objectAtIndex:i] objectForKey:@"SSID"] isEqual:ssid]) return i;
	return NSNotFound;
}

static void HD2StoreProfiles(NSArray *all) {
	CFPreferencesSetAppValue(CFSTR("Networks"), (CFPropertyListRef)all, HD2ProfilesDomain);
	CFPreferencesAppSynchronize(HD2ProfilesDomain);
}

BOOL HD2IsProfile(NSData *ssid) { return HD2ProfileIndex(HD2Profiles(), ssid) != NSNotFound; }

BOOL HD2ForgetProfile(NSData *ssid) {
	NSMutableArray *all = [NSMutableArray arrayWithArray:HD2Profiles()];
	NSUInteger i = HD2ProfileIndex(all, ssid);
	if (i == NSNotFound) return NO;
	[all removeObjectAtIndex:i];
	HD2StoreProfiles(all);
	return YES;
}

void HD2RememberProfile(NSDictionary *profile) {
	NSMutableArray *all = [NSMutableArray arrayWithArray:HD2Profiles()];
	NSUInteger i = HD2ProfileIndex(all, [profile objectForKey:@"SSID"]);
	if (i != NSNotFound) [all removeObjectAtIndex:i];
	[all addObject:profile];
	HD2StoreProfiles(all);
}

NSData *HD2ProfileKey(const hd2wifi_network *net) {
	NSArray *all = HD2Profiles();
	NSUInteger i = HD2ProfileIndex(all, [NSData dataWithBytes:net->ssid length:net->ssid_len]);
	if (i == NSNotFound || [[[all objectAtIndex:i] objectForKey:@"Security"] intValue] != net->security) return nil;
	return [[all objectAtIndex:i] objectForKey:@"PMK"];
}

unsigned HD2ProfilesSignature(void) {
	unsigned h = 0;
	for (NSDictionary *entry in HD2Profiles()) h = h * 31 + (unsigned)[[entry objectForKey:@"SSID"] hash] + 1;
	return h;
}

static void HD2AddSaved(const uint8_t *ssid, unsigned length, int security, const hd2wifi_network *heard, int count,
                        hd2wifi_network *out, int *n, int max) {
	for (int i = 0; i < *n; ++i) if (HD2SameSSID(ssid, length, out[i].ssid, out[i].ssid_len)) return;
	if (*n >= max) return;
	hd2wifi_network *net = &out[(*n)++];
	memset(net, 0, sizeof *net);
	memcpy(net->ssid, ssid, length);
	net->ssid_len = (uint8_t)length;
	net->security = (uint8_t)(security < 0 ? HD2WIFI_SEC_WPA2_PSK : security);
	for (int i = 0; i < count; ++i)
		/* the same name with another security is another network */
		if (HD2SameSSID(ssid, length, heard[i].ssid, heard[i].ssid_len) && (security < 0 || security == heard[i].security)) { *net = heard[i]; break; }
}

int HD2SavedNetworks(const hd2wifi_status_t *now, const hd2wifi_network *heard, int count, hd2wifi_network *out, int max) {
	int n = 0;
	for (NSDictionary *entry in HD2Profiles()) {
		NSData *ssid = [entry objectForKey:@"SSID"];
		HD2AddSaved([ssid bytes], (unsigned)[ssid length], [[entry objectForKey:@"Security"] intValue], heard, count, out, &n, max);
	}
	if (now->can_forget && now->saved_len) HD2AddSaved(now->saved, now->saved_len, -1, heard, count, out, &n, max);
	qsort(out, (size_t)n, sizeof *out, HD2CompareNetworks);
	return n;
}

/* ---- the page ---- */
@implementation HD2WiFiSavedController
- (id)initWithList:(id)list {
	if ((self = [super init])) _list = list;
	return self;
}

- (void)hd2Stop {
	[_timer invalidate];
	_timer = nil;                     /* the run loop owned it */
}

- (void)dealloc {
	[self hd2Stop];
	[_rows release];
	[super dealloc];
}

- (unsigned)hd2Read {
	_count = [(HD2WiFiController *)_list hd2Saved:_networks max:HD2WIFI_MAX_NETWORKS];
	unsigned h = 2166136261u;
	for (int i = 0; i < _count; ++i) {
		const hd2wifi_network *net = &_networks[i];
		for (unsigned k = 0; k < net->ssid_len; ++k) h = (h ^ net->ssid[k]) * 16777619u;
		h = (h ^ (unsigned)(net->security | (net->rssi ? HD2Bars(net->rssi) : 7) << 4 | [(HD2WiFiController *)_list hd2MarkFor:net] << 8)) * 16777619u;
	}
	return h;
}

- (void)hd2AddRows:(BOOL)heard to:(NSMutableArray *)rows title:(NSString *)title {
	BOOL first = YES;
	for (int i = 0; i < _count; ++i) {
		const hd2wifi_network *net = &_networks[i];
		if ((net->rssi != 0) != heard) continue;
		if (first) [rows addObject:title ? [PSSpecifier groupSpecifierWithName:title] : [PSSpecifier emptyGroupSpecifier]];
		first = NO;
		PSSpecifier *row = [PSSpecifier preferenceSpecifierNamed:HD2NetworkName(net->ssid, net->ssid_len) target:self set:NULL get:NULL
		                                                  detail:Nil cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil];
		[row setProperty:[HD2WiFiNetworkCell class] forKey:@"cellClass"];
		[row setProperty:[NSNumber numberWithInt:i] forKey:HD2KeyNetwork];
		[row setProperty:[NSNumber numberWithBool:net->security != HD2WIFI_SEC_OPEN] forKey:HD2KeySecure];
		[row setProperty:[NSNumber numberWithInt:heard ? HD2Bars(net->rssi) : -1] forKey:HD2KeyBars];
		[row setProperty:[NSNumber numberWithInt:[(HD2WiFiController *)_list hd2MarkFor:net]] forKey:HD2KeyMark];
		[rows addObject:row];
	}
}

- (id)specifiers {
	if (!_rows) {
		_shown = [self hd2Read];
		NSMutableArray *rows = [[NSMutableArray alloc] init];
		if (_count) {
			[self hd2AddRows:YES to:rows title:nil];
			[self hd2AddRows:NO to:rows title:HD2WiFiOwnText(HD2OwnNotInRange)];
		} else {
			PSSpecifier *empty = [PSSpecifier emptyGroupSpecifier];
			[empty setProperty:HD2WiFiOwnText(HD2OwnNoSaved) forKey:@"footerText"];
			[rows addObject:empty];
		}
		_rows = rows;
	}
	/* as in the list: publishing can come back in here */
	if (!_publishing) { _publishing = YES; [super setSpecifiers:_rows]; _publishing = NO; }
	return _rows;
}

- (void)hd2Refresh {
	if ([self hd2Read] == _shown) return;
	[_rows release];
	_rows = nil;
	[self reloadSpecifiers];
}

- (void)hd2Tick:(NSTimer *)timer {
	[(HD2WiFiController *)_list hd2Poll:timer];
	[self hd2Refresh];
}

- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:HD2WiFiOwnText(HD2OwnSavedNetworks)];
	[self hd2Refresh];
	if (!_timer) _timer = [NSTimer scheduledTimerWithTimeInterval:1 target:self selector:@selector(hd2Tick:) userInfo:nil repeats:YES];
}

- (void)viewWillDisappear:(BOOL)animated {
	[self hd2Stop];                   /* the timer retains self: never leave it running */
	[super viewWillDisappear:animated];
}

- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)indexPath {
	int index = [self indexForIndexPath:indexPath];
	PSSpecifier *row = index >= 0 && index < (int)[_rows count] ? [_rows objectAtIndex:index] : nil;
	NSNumber *which = [row propertyForKey:HD2KeyNetwork];
	[tableView deselectRowAtIndexPath:indexPath animated:YES];
	if (!which || [which intValue] >= _count) return;
	hd2wifi_network net = _networks[[which intValue]];
	[(HD2WiFiController *)_list hd2ChooseSaved:&net];
	[self hd2Refresh];
}

/* the blue button, sent up the responder chain by the cell */
- (void)hd2ShowDetail:(UIButton *)sender {
	int i = (int)sender.tag;
	if (i >= 0 && i < _count) [(HD2WiFiController *)_list hd2PushDetail:&_networks[i] from:self];
}
@end
