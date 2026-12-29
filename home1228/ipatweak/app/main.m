/* HD2 Test: our own small app for the first .ipa on the phone. It shows where iOS has put it and counts its starts; the number is saved twice, as a
 * setting and as a file in Documents, so a restart shows whether both stay. No network, no private call. */
#import <UIKit/UIKit.h>

static BOOL chinese;
static NSString *T(NSString *zh, NSString *en) { return chinese ? zh : en; }

@interface TestPage : UIViewController {
	UILabel *_text;
	int _taps, _setting, _file;
}
@end
@implementation TestPage
- (void)show {
	NSString *home = NSHomeDirectory();
	BOOL own = [home rangeOfString:@"/Applications/"].location != NSNotFound;
	_text.text = [NSString stringWithFormat:@"%@\n\n%@ %d / %d\n%@ %d\n\niOS %@\n%@\n%@", T(@"\u5b89\u88c5\u6210\u529f\uff01", @"It is installed."),
		T(@"\u6253\u5f00\u6b21\u6570", @"Started"), _setting, _file, T(@"\u70b9\u51fb\u6b21\u6570", @"Taps"), _taps, [[UIDevice currentDevice] systemVersion],
		own ? T(@"\u6709\u81ea\u5df1\u7684\u6587\u4ef6\u5939", @"It has a folder of its own") : T(@"\u7cfb\u7edf\u6587\u4ef6\u5939", @"It is in the system folder"), home];
}
- (void)tapped {
	_taps++;
	[self show];
}
- (void)viewDidLoad {
	[super viewDidLoad];
	NSUserDefaults *d = [NSUserDefaults standardUserDefaults];
	NSString *path = [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/starts.txt"];
	CGRect r = self.view.bounds;
	UIButton *b = [UIButton buttonWithType:UIButtonTypeRoundedRect];
	_setting = (int)[d integerForKey:@"starts"] + 1;
	[d setInteger:_setting forKey:@"starts"];
	[d synchronize];
	_file = [[NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:0] intValue] + 1;
	if (![[NSString stringWithFormat:@"%d", _file] writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:0]) _file = -1;
	self.view.backgroundColor = [UIColor colorWithRed:0.84 green:0.85 blue:0.87 alpha:1];     /* groupTableViewBackgroundColor is clear in apps linked for iOS 6: black text on the black window */
	_text = [[UILabel alloc] initWithFrame:CGRectMake(15, 20, r.size.width - 30, 300)];
	_text.numberOfLines = 0;
	_text.textAlignment = NSTextAlignmentCenter;
	_text.backgroundColor = [UIColor clearColor];
	_text.font = [UIFont systemFontOfSize:16];
	_text.textColor = [UIColor blackColor];
	[self.view addSubview:_text];
	b.frame = CGRectMake(60, 340, r.size.width - 120, 44);
	[b setTitle:T(@"\u70b9\u6211", @"Tap me") forState:UIControlStateNormal];
	[b addTarget:self action:@selector(tapped) forControlEvents:UIControlEventTouchUpInside];
	[self.view addSubview:b];
	[self show];
}
@end

@interface TestApp : UIResponder <UIApplicationDelegate> {
	UIWindow *_window;
}
@end
@implementation TestApp
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
	chinese = [[[NSLocale preferredLanguages] objectAtIndex:0] hasPrefix:@"zh"];
	_window = [[UIWindow alloc] initWithFrame:[[UIScreen mainScreen] bounds]];
	_window.backgroundColor = [UIColor whiteColor];
	_window.rootViewController = [[[TestPage alloc] init] autorelease];
	[_window makeKeyAndVisible];
	return YES;
}
@end

int main(int argc, char **argv) {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	int code = UIApplicationMain(argc, argv, nil, @"TestApp");
	[pool release];
	return code;
}
