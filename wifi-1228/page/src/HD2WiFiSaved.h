#import "Preferences.h"
#import "hd2wifi.h"

/* The saved networks: one entry per name (SSID, Security, PMK) in the preferences of org.htcleo.wifi.profiles, where they have been since
 * 27 December. leo-wifi-dhcp reads the same file to join one of them by itself. The driver keeps one network of its own beside them. */
NSString *HD2NetworkName(const uint8_t *ssid, unsigned length);
void HD2RememberProfile(NSDictionary *profile);
BOOL HD2ForgetProfile(NSData *ssid);                    /* YES = there was one */
BOOL HD2IsProfile(NSData *ssid);
NSData *HD2ProfileKey(const hd2wifi_network *net);      /* nil = nothing saved for this name with this security */
unsigned HD2ProfilesSignature(void);
/* All of them by name, with the driver's own; rssi and security as in the list of networks that were heard, rssi 0 = not heard. */
int HD2SavedNetworks(const hd2wifi_status_t *now, const hd2wifi_network *heard, int count, hd2wifi_network *out, int max);

/* The page behind the row "Saved Networks". The list before it does the joining, this page only shows and passes on the taps. */
@interface HD2WiFiSavedController : PSListController {
	id _list;                         /* not retained: it is under this page */
	NSArray *_rows;
	BOOL _publishing;
	NSTimer *_timer;
	unsigned _shown;
	int _count;
	hd2wifi_network _networks[HD2WIFI_MAX_NETWORKS];
}
- (id)initWithList:(id)list;
@end
