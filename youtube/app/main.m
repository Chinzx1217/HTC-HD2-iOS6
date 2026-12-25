// An app in the manner of the old built-in video app.
#import "HD2OnlineSource.h"
#import "HD2Lists.h"

static NSString *const OrderKey = @"HD2Tabs";

@interface HD2App : UIResponder <UIApplicationDelegate, UITabBarControllerDelegate>
@property (strong, nonatomic) UIWindow *window;
@property (strong, nonatomic) id<HD2Source> source;
@end

// The lists stay upright; only the player turns.
@interface HD2Bar : UITabBarController
@end

@implementation HD2Bar
- (BOOL)shouldAutorotate { return NO; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations { return UIInterfaceOrientationMaskPortrait; }
@end

@implementation HD2App

- (BOOL)application:(UIApplication *)app didFinishLaunchingWithOptions:(NSDictionary *)options {
    id<HD2Source> source = [HD2OnlineSource new];     // the only place that says where the films come from
    self.source = source;
    NSMutableArray *order = [([[NSUserDefaults standardUserDefaults] arrayForKey:OrderKey] ?: @[]) mutableCopy];
    for (int i = 0; i < HD2Lists; i++) if (![order containsObject:@(i)]) [order addObject:@(i)];
    NSMutableArray *tabs = [NSMutableArray array];
    for (NSNumber *n in order) {
        if (n.intValue < 0 || n.intValue >= HD2Lists || ![source fills:(HD2List)n.intValue]) continue;
        [tabs addObject:[[UINavigationController alloc] initWithRootViewController:[[HD2ListScreen alloc] initWithList:(HD2List)n.intValue source:source]]];
    }
    UITabBarController *bar = [HD2Bar new];     // more than five: iOS makes "More" itself, with its Edit button
    bar.viewControllers = tabs;
    bar.delegate = self;
    self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
    self.window.rootViewController = bar;
    [self.window makeKeyAndVisible];
    [[UIDevice currentDevice] beginGeneratingDeviceOrientationNotifications];       // so that a film can begin the way the phone is held
    return YES;
}

// What the app as a whole may do. Info.plist says upright, for the start; this counts afterwards.
- (UIInterfaceOrientationMask)application:(UIApplication *)app supportedInterfaceOrientationsForWindow:(UIWindow *)window { return UIInterfaceOrientationMaskAllButUpsideDown; }

- (void)applicationDidReceiveMemoryWarning:(UIApplication *)app { [self.source freeMemory]; }

- (void)tabBarController:(UITabBarController *)bar didEndCustomizingViewControllers:(NSArray *)all changed:(BOOL)changed {
    if (!changed) return;
    NSMutableArray *order = [NSMutableArray array];
    for (UIViewController *n in all) [order addObject:@(n.tabBarItem.tag)];
    [[NSUserDefaults standardUserDefaults] setObject:order forKey:OrderKey];
}

@end

int main(int argc, char **argv) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, @"HD2App"); }
}
