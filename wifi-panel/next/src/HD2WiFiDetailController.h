#import "Preferences.h"

/* One network's page, behind the blue arrow, laid out like Apple's Settings.plist in AirPortSettings.bundle:
 *
 *   [ Forget this Network ]        only if the driver can and the network is saved or joined
 *   IP Address
 *   [ IP Address / Subnet Mask / Router / DNS / Search Domains ]     what the phone really uses; empty if not joined
 *   [ Renew Lease ]                only if joined and leo-wifi-dhcp offers it
 */
@interface HD2WiFiDetailController : PSViewController {
	NSString *_name;
	NSData *_ssid;
	id _list;                         /* the page before this one, not retained */
	UITableView *_table;
	NSTimer *_timer;
	NSArray *_values;                 /* five strings */
	BOOL _forget, _renew;             /* rows that are there now */
	int _waiting;                     /* looks left until the driver must have forgotten; 0 = not asked */
}
- (id)initWithName:(NSString *)name ssid:(NSData *)ssid list:(id)list;
@end
