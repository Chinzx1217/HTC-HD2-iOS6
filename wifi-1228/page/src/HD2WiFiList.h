#import "Preferences.h"
#import "hd2wifi.h"

/* What the page of the saved networks uses of the list page (HD2WiFiController.m) */
@interface HD2WiFiController : PSListController {
	NSArray *_hd2Specifiers;
	BOOL _hd2Publishing;
	NSTimer *_hd2Timer;
	hd2wifi_status_t _hd2Status;
	hd2wifi_network _hd2Networks[HD2WIFI_MAX_NETWORKS];
	int _hd2Count;
	unsigned _hd2Shown;              /* signature of what the table shows */
	int _hd2Ticks;
	BOOL _hd2Looked;                 /* this page has searched once */
	/* switch: what the user asked for, until the driver agrees */
	BOOL _hd2PowerPending, _hd2PowerWanted;
	int _hd2PowerTicks;
	/* join in progress (from the tap until joined / failed) */
	BOOL _hd2JoinPending, _hd2JoinStarted;
	int _hd2JoinTicks;
	hd2wifi_network _hd2JoinTarget;  /* kept after the join: the only source for a hidden network's row */
	/* network waiting for its password sheet */
	hd2wifi_network _hd2PromptTarget;
	/* the saved key did not work: the next tap on that network asks for the password */
	BOOL _hd2JoinSaved, _hd2AskAgain;
	NSDictionary *_hd2PendingProfile;
	hd2wifi_network _hd2AskTarget;
	/* a saved network that was not in the list when it was tapped: one more look for it, the present network stays */
	hd2wifi_network _hd2SeekTarget;  /* ssid_len 0 = none */
	int _hd2SeekTicks;
	unsigned _hd2SeekGeneration;
}
- (int)hd2MarkFor:(const hd2wifi_network *)net;
- (int)hd2Saved:(hd2wifi_network *)out max:(int)max;
- (void)hd2Poll:(NSTimer *)timer;
- (void)hd2ChooseSaved:(const hd2wifi_network *)net;
- (void)hd2PushDetail:(const hd2wifi_network *)net from:(PSViewController *)page;
@end

BOOL HD2SameSSID(const uint8_t *a, unsigned al, const uint8_t *b, unsigned bl);
int HD2Bars(int rssi);
int HD2CompareNetworks(const void *x, const void *y);
