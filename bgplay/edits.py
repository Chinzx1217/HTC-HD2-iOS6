"""edits.py   the changes of bgplay to the Music app's source, for everybody who builds that app:
    import edits; text = edits.apply(text)          text = music.m with \\n line ends (switches\\nowplaying\\src\\music.m or a later version of it)
Each change looks for its own few words; a missing or doubled place stops with that place's name.

What it does: "play" without a player goes on with the last song (or starts the first one). Apple's mediaremoted starts Music in the background with
music://playImmediately when play is pressed and no app plays; until now our app did not read that address."""

EDITS = [
    # the last song and its place, written only when something changes
    ('@interface Engine : NSObject <AVAudioPlayerDelegate>\n@end\n',
     '''@interface Engine : NSObject <AVAudioPlayerDelegate>
- (void)begin;
- (void)remember;
@end
'''),
    ('static int artworkOf = -1;\n@implementation Engine\n',
     '''static int artworkOf = -1;
static double startAt;                  /* seconds, for the next open: only */
static NSString *const LastSong = @"HD2LastSong", *const LastTime = @"HD2LastTime";
static UIBackgroundTaskIdentifier holding;
static BOOL PlayNow(NSURL *url) {       /* what mediaremoted opens when play is pressed and no app plays */
	return [[url scheme] isEqualToString:@"music"] && [[url host] caseInsensitiveCompare:@"playImmediately"] == NSOrderedSame;
}
@implementation Engine
- (void)remember {
	if (current < 0 || !player) return;
	NSUserDefaults *d = [NSUserDefaults standardUserDefaults];
	[d setObject:((Song *)[songs objectAtIndex:current])->_path forKey:LastSong];
	[d setDouble:player.currentTime forKey:LastTime];
	[d synchronize];
}
/* Play from outside: go on where it stopped, else the last song at its place, else the first song. No songs: nothing. */
- (void)begin {
	if (player) { if (!player.playing) [self toggle]; return; }
	if (![songs count]) return;
	NSUserDefaults *d = [NSUserDefaults standardUserDefaults];
	NSString *last = [d stringForKey:LastSong];
	int index = 0;
	for (int i = 0; last && i < (int)[songs count]; i++)
		if ([((Song *)[songs objectAtIndex:i])->_path isEqualToString:last]) { index = i; startAt = [d doubleForKey:LastTime]; break; }
	NSLog(@"HD2Music begins with song %d at %d s", index + 1, (int)startAt);
	[self open:index];
}
'''),
    ('	if (event.type != UIEventTypeRemoteControl || !player) return;\n',
     '''	if (event.type != UIEventTypeRemoteControl) return;
	if (!player) {
		if ((int)event.subtype == UIEventSubtypeRemoteControlPlay || (int)event.subtype == UIEventSubtypeRemoteControlTogglePlayPause) [self begin];
		return;
	}
'''),
    ('	player.delegate = self;\n',
     '''	player.delegate = self;
	if (startAt > 0 && startAt < player.duration - 1) player.currentTime = startAt;
	startAt = 0;
'''),
    # Music opened, nothing played yet, then play from the lock screen: the command must find us
    ('	songs = [[NSMutableArray alloc] init];\n',
     '''	/* As Apple's Music says it to mediaserverd: without it no app may begin a song in the background unless it was the last one to play. */
	NSError *refused = nil;
	[[NSClassFromString(@"AVSystemController") sharedAVSystemController] setAttribute:[NSNumber numberWithBool:YES]
	                                                                          forKey:@"AVSystemController_IAmTheiPodAppAttribute" error:&refused];
	if (refused) NSLog(@"HD2Music is not the iPod app: %@", refused);
	[application beginReceivingRemoteControlEvents];
	songs = [[NSMutableArray alloc] init];
'''),
    ('@interface Song : NSObject {\n',
     '''@interface NSObject (Celestial)
+ (id)sharedAVSystemController;
- (BOOL)setAttribute:(id)value forKey:(NSString *)key error:(NSError **)error;
@end

@interface Song : NSObject {
'''),
    ('	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(tell) name:PlayerChanged object:nil];\n',
     '''	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(tell) name:PlayerChanged object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:engine selector:@selector(remember) name:PlayerChanged object:nil];
'''),
    # started in the background: the list is made later, its button must be there then
    ('	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(changed) name:PlayerChanged object:nil];\n}\n',
     '''	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(changed) name:PlayerChanged object:nil];
	if (player) [self changed];
}
'''),
    ('- (void)remoteControlReceivedWithEvent:(UIEvent *)event { [engine obey:event]; }\n',
     '''- (void)remoteControlReceivedWithEvent:(UIEvent *)event { [engine obey:event]; }
- (BOOL)application:(UIApplication *)application openURL:(NSURL *)url sourceApplication:(NSString *)from annotation:(id)note {
	(void)application; (void)from; (void)note;
	NSLog(@"HD2Music opens %@", url);
	if (PlayNow(url) && [songs count]) {
		/* Between SpringBoard's own hold on a starting app and mediaremoted's there is a gap: the app counts as suspended for a
		   moment and mediaserverd stops the song that has just begun. Ten seconds of our own go over it. */
		if (!holding) {
			holding = [application beginBackgroundTaskWithExpirationHandler:nil];
			[self performSelector:@selector(letGo:) withObject:application afterDelay:10];
		}
		[engine begin];
	}
	return YES;
}
- (void)letGo:(UIApplication *)application { [application endBackgroundTask:holding]; holding = 0; }
- (void)applicationDidEnterBackground:(UIApplication *)application { (void)application; [engine remember]; }
- (void)applicationWillTerminate:(UIApplication *)application { (void)application; [engine remember]; }
'''),
]


def apply(text):
    for old, new in EDITS:
        if text.count(old) != 1:
            raise SystemExit('bgplay: this place is there %d times: %r' % (text.count(old), old[:90]))
        text = text.replace(old, new)
    return text
