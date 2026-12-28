/* The switch "Show Cydia" on the page HTC HD2. What counts is the tag "hidden" in Cydia's own Info.plist: that is the setting, there is no second one.
 * The files belong to root, so /usr/libexec/leo-cydia (setuid root, three fixed words) changes them. */
#include "hd2s_cydia.h"
#include <sys/wait.h>
#define CYDIA_INFO "/Applications/Cydia.app/Info.plist"
#define CYDIA_TOOL "/usr/libexec/leo-cydia"
enum { KindCydia = 75 };
static struct hd2s_cydia cydia;                /* busy and waits outlive the page; Settings ends with the home screen, so "waits" ends then too */

static BOOL CydiaShown(void) {
	NSArray *tags = [[NSDictionary dictionaryWithContentsOfFile:@CYDIA_INFO] objectForKey:@"SBAppTags"];
	return ![tags isKindOfClass:[NSArray class]] || ![tags containsObject:@"hidden"];
}
static BOOL CydiaHasAddons(void) {
	NSArray *files = [[NSFileManager defaultManager] contentsOfDirectoryAtPath:@"/Library/MobileSubstrate/DynamicLibraries" error:NULL];
	for (NSString *name in files) if ([name hasSuffix:@".dylib"]) return YES;
	return NO;
}
static void ReadCydia(int storage) {
	cydia.storage = storage;
	cydia.app = !access(CYDIA_INFO, R_OK);
	cydia.helper = !access(CYDIA_TOOL, X_OK);
	cydia.addons = CydiaHasAddons();
}

@interface HD2CydiaAsk : NSObject <UIAlertViewDelegate>
+ (void)ask:(BOOL)on;
+ (void)run:(NSString *)word;
@end
@implementation HD2CydiaAsk
static NSString *CydiaText(NSString *key) { return [[NSBundle bundleForClass:[HD2CydiaAsk class]] localizedStringForKey:key value:@"" table:@"HD2Settings"]; }
+ (void)ask:(BOOL)on {
	UIAlertView *alert = [[UIAlertView alloc] initWithTitle:CydiaText(@"CYDIA_ASK") message:CydiaText(on ? @"CYDIA_ASK_ON" : @"CYDIA_ASK_OFF") delegate:(id)[HD2CydiaAsk class]
	                                      cancelButtonTitle:CydiaText(@"CYDIA_LATER") otherButtonTitles:CydiaText(@"CYDIA_NOW"), nil];
	[alert show];
	[alert release];
}
/* the class itself is the delegate: it is still there when the page is closed under the question */
+ (void)alertView:(UIAlertView *)alert didDismissWithButtonIndex:(NSInteger)index {
	if (index != [alert cancelButtonIndex]) [self run:@"restart"];
}
+ (void)run:(NSString *)word {
	if (cydia.busy) return;
	cydia.busy = 1;
	cydia.error = 0;
	[self performSelectorInBackground:@selector(work:) withObject:word];
}
+ (void)work:(NSString *)word {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	char *run[] = { (char *)CYDIA_TOOL, (char *)[word UTF8String], 0 }, *with[] = { 0 };
	pid_t pid = 0, got;
	int status = -1;
	if (!posix_spawn(&pid, run[0], 0, 0, run, with)) {
		do got = waitpid(pid, &status, 0); while (got < 0 && errno == EINTR);
		if (got != pid) status = -1;
	}
	[self performSelectorOnMainThread:@selector(ended:) withObject:[NSArray arrayWithObjects:word, [NSNumber numberWithInt:status], nil] waitUntilDone:NO];
	[pool release];
}
+ (void)ended:(NSArray *)what {
	NSString *word = [what objectAtIndex:0];
	cydia.busy = 0;
	cydia.error = [[what objectAtIndex:1] intValue];
	if (!cydia.error && ![word isEqualToString:@"restart"]) {
		cydia.waits = !cydia.waits;    /* there and back again needs no restart */
		if (cydia.waits) [self ask:[word isEqualToString:@"show"]];
	}
}
@end
