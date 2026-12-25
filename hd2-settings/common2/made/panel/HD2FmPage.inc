/* ================ FM Radio ================
 * Included by HD2SettingsController.m behind HD2Page. Shown only when the kernel has the service "leo-fm" (leo_fm=1).
 * Only reads what the receiver says. The one thing it sends is look=1, which renews the numbers and switches nothing on;
 * the radio itself is started in the app Radio. */
#include "hd2s_fm.h"

extern CFMutableDictionaryRef IOServiceNameMatching(const char *);
extern int IORegistryEntrySetCFProperties(unsigned int, CFTypeRef);
extern int IORegistryEntryCreateCFProperties(unsigned int, CFMutableDictionaryRef *, CFAllocatorRef, unsigned int);
enum { KindFm = 73 };           /* key: one of these */
enum { FM_ROW_RECEIVER, FM_ROW_JACK, FM_ROW_PATH, FM_ROW_STATION, FM_ROW_SIGNAL, FM_ROW_MODEM };
#define FM_APP "/Applications/Radio.app/Radio"

static unsigned int HD2FmService(void) {
	static unsigned int service;
	if (!service) service = IOServiceGetMatchingService(0, IOServiceNameMatching("leo-fm"));
	return service;
}
static BOOL HD2FmThere(void) { return HD2FmService() != 0; }

@interface HD2FmController : HD2Page {
	struct hd2s_fm _hd2Fm;
	CFAbsoluteTime _hd2FmSince;             /* starting since, 0 = is not starting */
	BOOL _hd2FmAsks;                        /* the background thread is at work */
}
@end

@implementation HD2FmController

- (void)hd2FmLook {                             /* a first look at the headphones can take the modem a moment: not on the main thread */
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	(void)IORegistryEntrySetCFProperties(HD2FmService(), (CFDictionaryRef)[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:1] forKey:@"look"]);
	[self performSelectorOnMainThread:@selector(hd2FmLooked) withObject:nil waitUntilDone:NO];
	[pool release];
}
- (void)hd2FmLooked { _hd2FmAsks = NO; }

- (void)hd2Read {                               /* the other pages' numbers are not needed here */
	CFMutableDictionaryRef raw = NULL;
	if (!HD2FmThere() || IORegistryEntryCreateCFProperties(HD2FmService(), &raw, NULL, 0) || !raw) return;
	NSDictionary *d = [(NSDictionary *)raw autorelease];
	struct hd2s_fm f = { 0 };
	struct { NSString *name; unsigned *to; } fields[] = {
		{ @"state", &f.state }, { @"error", &f.error }, { @"jack", &f.jack }, { @"khz", &f.khz }, { @"nofind", &f.nofind }, { @"mute", &f.mute },
		{ @"path", &f.path }, { @"aux", &f.aux }, { @"serial", &f.serial }, { @"check", &f.check }, { @"modem", &f.modem } };
	for (unsigned i = 0; i < sizeof fields / sizeof *fields; ++i) *fields[i].to = [[d objectForKey:fields[i].name] unsignedIntValue];
	f.signal = (int)[[d objectForKey:@"rssi"] unsignedIntValue];
	f.has = FM_H_STATE | ([d objectForKey:@"path"] ? FM_H_PATH : 0) | ([d objectForKey:@"modem"] ? FM_H_MAILBOX : 0);
	CFAbsoluteTime now = CFAbsoluteTimeGetCurrent();
	if (f.state != FM_STATE_STARTING) _hd2FmSince = 0;
	else if (!_hd2FmSince || now < _hd2FmSince) _hd2FmSince = now;
	else f.starting = (unsigned)(now - _hd2FmSince);
	if (f.has & FM_H_MAILBOX && f.serial != f.check) f.waits = _hd2Fm.waits + 1;
	_hd2Fm = f;
	if (f.state == FM_STATE_OFF && !_hd2FmAsks) {   /* while it is on the kernel renews the numbers by itself */
		_hd2FmAsks = YES;
		[self performSelectorInBackground:@selector(hd2FmLook) withObject:nil];
	}
}
- (id)hd2Now:(PSSpecifier *)row {
	static NSString *const receiver[FM_C_END] = { @"FM_OFF", @"FM_STARTS", @"FM_ANSWERS", @"FM_SILENT" };
	static NSString *const path[FM_P_END] = { @"FM_NOTHING", @"FM_NOT_YET", @"FM_OPEN", @"FM_CLOSED", @"FM_NOT_JOINED" };
	static NSString *const modem[FM_M_END] = { @"FM_NOT_TOLD", @"FM_RUNS", @"FM_BUSY", @"FM_STOPPED" };
	if ([[row propertyForKey:KIND] intValue] != KindFm) return [super hd2Now:row];
	BOOL on = hd2s_fm_receiver(&_hd2Fm) == FM_C_ANSWERS;
	switch ([[row propertyForKey:KEY] intValue]) {
	case FM_ROW_RECEIVER: return [self hd2Text:receiver[hd2s_fm_receiver(&_hd2Fm)]];
	case FM_ROW_JACK: return [self hd2Text:_hd2Fm.jack == FM_JACK_IN ? @"FM_IN" : _hd2Fm.jack == FM_JACK_OUT ? @"FM_OUT" : @"FM_UNKNOWN"];
	case FM_ROW_PATH: return [self hd2Text:path[hd2s_fm_path(&_hd2Fm)]];
	case FM_ROW_STATION: return on ? [NSString stringWithFormat:@"%u.%u MHz", _hd2Fm.khz / 1000, _hd2Fm.khz / 100 % 10] : [self hd2Text:@"FM_NOTHING"];
	case FM_ROW_SIGNAL: return on ? [NSString stringWithFormat:@"%d", _hd2Fm.signal] : [self hd2Text:@"FM_NOTHING"];
	case FM_ROW_MODEM: return [self hd2Text:modem[hd2s_fm_modem(&_hd2Fm)]];
	}
	return nil;
}
- (void)hd2Fill:(NSMutableArray *)list {
	static NSString *const next[FM_N_END] = { @"FM_N_NO_APP", @"FM_N_STOPPED", @"FM_N_CHIP", @"FM_N_SOUND", @"FM_N_AUX", @"FM_N_OPEN_APP", @"FM_N_OPEN_PLUG", @"FM_N_WAIT",
	                                          @"FM_N_PLUG", @"FM_N_MUTED", @"FM_N_NOFIND", @"FM_N_GOOD" };
	static NSString *const rows[] = { @"FM_RECEIVER", @"FM_JACK", @"FM_PATH", @"FM_STATION", @"FM_SIGNAL", @"FM_MODEM" };
	if (!_hd2Fm.has) return;
	[list addObject:[self hd2Group:nil footer:[self hd2Text:next[hd2s_fm_next(&_hd2Fm, !access(FM_APP, F_OK))]]]];
	for (int key = FM_ROW_RECEIVER; key <= FM_ROW_PATH; ++key) [list addObject:[self hd2Row:rows[key] cell:@"PSTitleValueCell" kind:KindFm key:key enabled:YES]];
	[list addObject:[self hd2Group:nil footer:[self hd2Text:@"FM_SIGNAL_NOTE"]]];
	for (int key = FM_ROW_STATION; key <= FM_ROW_MODEM; ++key) [list addObject:[self hd2Row:rows[key] cell:@"PSTitleValueCell" kind:KindFm key:key enabled:YES]];
}
- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[self setTitle:[self hd2Text:@"FM_TITLE"]];
}
@end
