/* What this version of the phone really has: the boot words say it, and for the add-ons of Cydia the loader's file. Not there = the page says so. */
static BOOL BootWord(const char *word) {                                /* "name=1", a whole word */
	char all[1024];
	size_t n = sizeof all - 1, l = strlen(word);
	if (sysctlbyname("kern.bootargs", all, &n, NULL, 0)) return NO;
	all[n < sizeof all ? n : sizeof all - 1] = 0;
	for (const char *p = all; (p = strstr(p, word)); p += l)
		if ((p == all || p[-1] == ' ') && (!p[l] || p[l] == ' ')) return YES;
	return NO;
}
static NSString *CallsNote(void) { return BootWord("leo_call_tap=1") ? @"CALLS_NOTE" : @"SOON_NOTE"; }
static NSString *AddonNote(const char *note) {                         /* add-ons inside apps: work\cydia\tweaks */
	if (access("/usr/lib/leo-tweaks.dylib", R_OK)) return [NSString stringWithUTF8String:note];
	if (!strcmp(note, "CYDIA_NOTE")) return @"CYDIA_NOTE_APPS";
	return strcmp(note, "CYDIA_ADDONS") ? [NSString stringWithUTF8String:note] : @"CYDIA_ADDONS_APPS";
}

/* Respring, a row of Extras. The library in SpringBoard does it; its notify state: 0 = not possible here (no row), 1 = too early (grey), 2 = ready */
static int RespringReady(void) {
	static int token = -1;
	uint64_t state = 0;
	if (token < 0 && notify_register_check("org.htcleo.hd2settings.respringready", &token)) { token = -1; return 0; }
	return notify_get_state(token, &state) || state > 2 ? 0 : (int)state;
}
@interface HD2RespringAsk : NSObject <UIAlertViewDelegate>             /* the class is the delegate: it outlives the page */
+ (void)ask;
@end
@implementation HD2RespringAsk
+ (void)ask {
	NSBundle *b = [NSBundle bundleForClass:self];
	NSString *name = [b localizedStringForKey:@"RESPRING" value:@"" table:@"HD2Settings"];
	UIAlertView *alert = [[UIAlertView alloc] initWithTitle:name message:[b localizedStringForKey:@"RESPRING_ASK" value:@"" table:@"HD2Settings"] delegate:(id)self
	                                      cancelButtonTitle:[b localizedStringForKey:@"CELL_CANCEL" value:@"" table:@"HD2Settings"] otherButtonTitles:name, nil];
	[alert show];
	[alert release];
}
+ (void)alertView:(UIAlertView *)alert didDismissWithButtonIndex:(NSInteger)index {
	if (index >= 0 && index != [alert cancelButtonIndex]) (void)notify_post("org.htcleo.hd2settings.respring");
}
@end
