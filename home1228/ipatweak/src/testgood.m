/* Our own test add-on, second version: a green strip with words at the lower edge of every navigation bar. The first one coloured the bar red, but Notes
 * draws a picture of its own there (-[NotesNavigationBar drawBackgroundInRect:withStyle:]), so nothing could be seen. Only for tests. */
#import <UIKit/UIKit.h>
extern void MSHookMessageEx(Class, SEL, IMP, IMP *);
static void (*layout)(id, SEL);
static void Layout(UINavigationBar *self, SEL sel) {
	layout(self, sel);
	UILabel *l = (UILabel *)[self viewWithTag:471128];
	if (!l) {
		l = [[[UILabel alloc] initWithFrame:CGRectMake(0, 0, 10, 14)] autorelease];
		l.tag = 471128;
		l.text = @"HD2 ADD-ON WORKS";
		l.font = [UIFont boldSystemFontOfSize:11];
		l.textAlignment = NSTextAlignmentCenter;
		l.textColor = [UIColor whiteColor];
		l.backgroundColor = [UIColor colorWithRed:0 green:0.55 blue:0.1 alpha:1];
		l.userInteractionEnabled = NO;
		[self addSubview:l];
	}
	l.frame = CGRectMake(0, self.bounds.size.height - 14, self.bounds.size.width, 14);
	[self bringSubviewToFront:l];
}
__attribute__((constructor)) static void start(void) {
	NSLog(@"HD2TestGood 2: loaded");
	MSHookMessageEx([UINavigationBar class], @selector(layoutSubviews), (IMP)Layout, (IMP *)&layout);
}
