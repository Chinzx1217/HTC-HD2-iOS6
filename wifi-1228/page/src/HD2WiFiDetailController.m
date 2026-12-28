#import "HD2WiFiDetailController.h"
#import "HD2WiFiSaved.h"
#import "HD2WiFiViews.h"
#import "hd2wifi.h"
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <notify.h>

/* SystemConfiguration has these two on iOS 6, but no public iOS header for them */
extern CFTypeRef SCDynamicStoreCreate(CFAllocatorRef, CFStringRef, void *, void *);
extern CFPropertyListRef SCDynamicStoreCopyValue(CFTypeRef, CFStringRef);

/* leo-wifi-dhcp keeps the state of this at 1 while it listens; a post asks for a new lease */
#define HD2RenewName "org.htcleo.wifi.renew"
#define HD2LookSeconds 0.5
#define HD2ForgetLooks 20             /* 10 seconds: the card is tried three times long before that */
enum { SheetForget = 1, SheetRenew };
enum { SectionForget = 1, SectionAddress, SectionRenew };

static BOOL HD2CanRenew(void) {
	int token = 0;
	uint64_t state = 0;
	if (notify_register_check(HD2RenewName, &token)) return NO;
	BOOL there = !notify_get_state(token, &state) && state == 1;
	notify_cancel(token);
	return there;
}

static NSString *HD2AddressText(const struct sockaddr *address) {
	char text[INET_ADDRSTRLEN];
	if (!address || !inet_ntop(AF_INET, &((const struct sockaddr_in *)(const void *)address)->sin_addr, text, sizeof text)) return @"";
	return [NSString stringWithUTF8String:text];
}

static NSDictionary *HD2NetworkState(CFTypeRef store, NSString *key) {
	id value = store ? [(id)SCDynamicStoreCopyValue(store, (CFStringRef)key) autorelease] : nil;
	return [value isKindOfClass:[NSDictionary class]] ? value : nil;
}

static NSString *HD2Joined(id list) {
	return [list isKindOfClass:[NSArray class]] ? [list componentsJoinedByString:@", "] : [list isKindOfClass:[NSString class]] ? list : @"";
}

/* address, mask, router, DNS, search domains of this interface as the system has them now */
static NSArray *HD2Addresses(const char *interface) {
	NSString *ip = @"", *mask = @"", *router = @"", *dns = @"", *search = @"";
	struct ifaddrs *all = NULL;
	if (interface[0] && !getifaddrs(&all)) {
		for (struct ifaddrs *a = all; a; a = a->ifa_next)
			if (a->ifa_addr && a->ifa_addr->sa_family == AF_INET && !strcmp(a->ifa_name, interface)) {
				ip = HD2AddressText(a->ifa_addr);
				mask = HD2AddressText(a->ifa_netmask);
				break;
			}
		freeifaddrs(all);
	}
	if ([ip length]) {
		CFTypeRef store = SCDynamicStoreCreate(NULL, CFSTR("org.htcleo.preferences.wifi"), NULL, NULL);
		NSDictionary *v4 = HD2NetworkState(store, @"State:/Network/Global/IPv4"), *names = HD2NetworkState(store, @"State:/Network/Global/DNS");
		if ([[v4 objectForKey:@"PrimaryInterface"] isEqual:[NSString stringWithUTF8String:interface]]) {
			router = HD2Joined([v4 objectForKey:@"Router"]);
			dns = HD2Joined([names objectForKey:@"ServerAddresses"]);
			search = HD2Joined([names objectForKey:@"SearchDomains"]);
			if (![search length]) search = HD2Joined([names objectForKey:@"DomainName"]);
		}
		if (store) CFRelease(store);
	}
	return [NSArray arrayWithObjects:ip, mask, router, dns, search, nil];
}

@implementation HD2WiFiDetailController
- (id)initWithName:(NSString *)name ssid:(NSData *)ssid list:(id)list {
	if ((self = [super init])) {
		_name = [name copy];
		_ssid = [ssid copy];
		_list = list;
		self.title = name;
	}
	return self;
}

- (void)hd2Stop {
	[_timer invalidate];
	_timer = nil;                     /* the run loop owned it */
}

- (void)dealloc {
	[self hd2Stop];
	_table.dataSource = nil;
	_table.delegate = nil;
	[_table release];
	[_values release];
	[_ssid release];
	[_name release];
	[super dealloc];
}

- (void)loadView {
	_table = [[UITableView alloc] initWithFrame:[[UIScreen mainScreen] applicationFrame] style:UITableViewStyleGrouped];
	_table.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	_table.dataSource = (id)self;
	_table.delegate = (id)self;
	self.view = _table;
}

/* ---- what is so now ---- */
- (void)hd2Pop {
	[self hd2Stop];
	[self.navigationController popViewControllerAnimated:YES];
}

- (void)hd2Look:(NSTimer *)timer {
	hd2wifi_status_t now;
	const uint8_t *ssid = [_ssid bytes];
	size_t length = [_ssid length];
	hd2wifi_status(&now);
	if (_waiting) {
		if (hd2wifi_forgotten(&now, ssid, length)) { [self hd2Pop]; return; }
		if (!--_waiting) {
			UIAlertView *alert = [[UIAlertView alloc] initWithTitle:_name message:HD2WiFiOwnText(HD2OwnNotForgotten) delegate:nil
			                                      cancelButtonTitle:HD2WiFiText(@"AirPort", @"WIFI_ERROR_OK", @"Dismiss") otherButtonTitles:nil];
			[alert show];
			[alert release];
			[_table reloadData];
		}
		return;
	}
	BOOL joined = now.state == HD2WIFI_STATE_JOINED && hd2wifi_is_current(&now, ssid, length);
	BOOL forget = HD2IsProfile(_ssid) || (now.can_forget && (hd2wifi_is_saved(&now, ssid, length) || hd2wifi_is_current(&now, ssid, length)));
	BOOL renew = joined && HD2CanRenew();
	NSArray *values = HD2Addresses(joined ? now.interface_name : "");
	if (_values && forget == _forget && renew == _renew && [values isEqualToArray:_values]) return;
	_forget = forget;
	_renew = renew;
	[_values release];
	_values = [values retain];
	if (timer) [_table reloadData];
}

- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self hd2Look:nil];
	[_table reloadData];
	if (!_timer)
		_timer = [NSTimer scheduledTimerWithTimeInterval:HD2LookSeconds target:self selector:@selector(hd2Look:) userInfo:nil repeats:YES];
}

- (void)viewWillDisappear:(BOOL)animated {
	[self hd2Stop];                   /* the timer retains self: never leave it running */
	[super viewWillDisappear:animated];
}

/* ---- table ---- */
- (int)hd2Kind:(NSInteger)section {
	if (!_forget) ++section;
	return section == 0 ? SectionForget : section == 1 ? SectionAddress : SectionRenew;
}

- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView { (void)tableView; return 1 + (_forget ? 1 : 0) + (_renew ? 1 : 0); }

- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section {
	(void)tableView;
	return [self hd2Kind:section] == SectionAddress ? 5 : 1;
}

- (NSString *)tableView:(UITableView *)tableView titleForHeaderInSection:(NSInteger)section {
	(void)tableView;
	return [self hd2Kind:section] == SectionAddress ? HD2WiFiText(@"Settings", @"IP Address", @"IP Address") : nil;
}

- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)indexPath {
	static NSString *const keys[5] = {@"IP Address", @"Subnet Mask", @"Router", @"DNS", @"Search Domains"};
	int kind = [self hd2Kind:indexPath.section];
	BOOL address = kind == SectionAddress;
	NSString *reuse = address ? @"address" : @"button";
	UITableViewCell *cell = [tableView dequeueReusableCellWithIdentifier:reuse];
	if (!cell) {
		cell = [[[UITableViewCell alloc] initWithStyle:address ? UITableViewCellStyleValue1 : UITableViewCellStyleDefault reuseIdentifier:reuse] autorelease];
		if (address) cell.selectionStyle = UITableViewCellSelectionStyleNone;
		else cell.textLabel.textAlignment = NSTextAlignmentCenter;
	}
	if (address) {
		cell.textLabel.text = HD2WiFiText(@"Settings", keys[indexPath.row], keys[indexPath.row]);
		cell.detailTextLabel.text = [_values objectAtIndex:indexPath.row];
		return cell;
	}
	BOOL busy = kind == SectionForget && _waiting;
	cell.textLabel.text = kind == SectionForget ? HD2WiFiText(@"Settings", @"FORGET_BUTTON", @"Forget this Network")
	                                            : HD2WiFiText(@"Settings", @"Renew Lease", @"Renew Lease");
	cell.textLabel.textColor = busy ? [UIColor grayColor] : [UIColor blackColor];
	cell.selectionStyle = busy ? UITableViewCellSelectionStyleNone : UITableViewCellSelectionStyleBlue;
	return cell;
}

- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)indexPath {
	[tableView deselectRowAtIndexPath:indexPath animated:YES];
	int kind = [self hd2Kind:indexPath.section];
	if (kind == SectionAddress || _waiting) return;
	BOOL forget = kind == SectionForget;
	NSString *title = forget ? [NSString stringWithFormat:HD2WiFiText(@"Settings", @"FORGET_SHEET_MESSAGE", @"Forget \u201c%@\u201d to stop automatically joining this network."), _name]
	                         : HD2WiFiText(@"Settings", @"Renew Lease?", @"Renew Lease?");
	NSString *ok = forget ? HD2WiFiText(@"Settings", @"FORGET_SHEET_OK", @"Forget") : HD2WiFiText(@"Settings", @"Renew Lease Confirmation", @"Renew");
	UIActionSheet *sheet = [[UIActionSheet alloc] initWithTitle:title delegate:(id)self
	                                          cancelButtonTitle:HD2WiFiText(@"Settings", @"FORGET_SHEET_CANCEL", @"Cancel")
	                                     destructiveButtonTitle:forget ? ok : nil otherButtonTitles:forget ? nil : ok, nil];
	sheet.tag = forget ? SheetForget : SheetRenew;
	[sheet showInView:self.view.window];
	[sheet release];
}

- (void)actionSheet:(UIActionSheet *)sheet clickedButtonAtIndex:(NSInteger)button {
	if (button == sheet.cancelButtonIndex || button < 0) return;
	if (sheet.tag == SheetRenew) { notify_post(HD2RenewName); return; }
	[_list performSelector:@selector(hd2Forgot:) withObject:_ssid];
	hd2wifi_status_t now;
	BOOL profile = HD2ForgetProfile(_ssid);
	hd2wifi_status(&now);
	if (profile && !hd2wifi_is_saved(&now, [_ssid bytes], [_ssid length]) && !hd2wifi_is_current(&now, [_ssid bytes], [_ssid length])) {
		[self hd2Pop];                /* the driver does not know it */
		return;
	}
	/* the page stays until the name and the key are really gone; a refused command ends in the same alert */
	_waiting = hd2wifi_forget([_ssid bytes], [_ssid length]) == HD2WIFI_OK ? HD2ForgetLooks : 1;
	[_table reloadData];
}
@end
