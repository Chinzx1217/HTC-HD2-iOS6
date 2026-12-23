#import "HD2WiFiViews.h"

#define HD2SpinnerTag 0x48443253

UIImage *HD2WiFiImage(NSString *name) {
	NSString *path = [@"/System/Library/PreferenceBundles/AirPortSettings.bundle" stringByAppendingPathComponent:name];
	return [UIImage imageWithContentsOfFile:path];
}

/* Transparent image, so names line up whether or not a row has the check mark. */
static UIImage *HD2BlankImage(CGSize size) {
	UIGraphicsBeginImageContextWithOptions(size, NO, 0);
	UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return image;
}

static UIView *HD2Accessory(BOOL secure, int bars, int network) {
	if (bars < 0) bars = 0;
	if (bars > 3) bars = 3;
	UIImage *lock = secure ? HD2WiFiImage(@"Lock.png") : nil;
	UIImage *signal = HD2WiFiImage([NSString stringWithFormat:@"Wi-Fi Black %d.png", bars]);
	UIImage *signalLit = HD2WiFiImage([NSString stringWithFormat:@"Wi-Fi White %d.png", bars]);
	float signalWidth = signal ? signal.size.width : 0, lockWidth = lock ? lock.size.width : 0;
	/* Apple's row ends with the blue detail button; its action goes up the
	 * responder chain to the list controller (-hd2ShowDetail:), tag = network index */
	UIButton *detail = [UIButton buttonWithType:UIButtonTypeDetailDisclosure];
	float gap = 9, height = detail.frame.size.height > 24 ? detail.frame.size.height : 24;
	float iconsWidth = lockWidth + gap + signalWidth;
	UIView *view = [[[UIView alloc] initWithFrame:CGRectMake(0, 0, iconsWidth + gap + detail.frame.size.width, height)] autorelease];
	view.backgroundColor = [UIColor clearColor];
	detail.tag = network;
	detail.frame = CGRectMake(iconsWidth + gap, floorf((height - detail.frame.size.height) / 2), detail.frame.size.width, detail.frame.size.height);
	[detail addTarget:nil action:@selector(hd2ShowDetail:) forControlEvents:UIControlEventTouchUpInside];
	[view addSubview:detail];
	if (lock) {
		UIImageView *v = [[UIImageView alloc] initWithImage:lock];
		v.frame = CGRectMake(0, floorf((height - lock.size.height) / 2), lock.size.width, lock.size.height);
		[view addSubview:v];
		[v release];
	}
	if (signal) {
		UIImageView *v = [[UIImageView alloc] initWithImage:signal];
		if (signalLit) [v setHighlightedImage:signalLit];
		v.frame = CGRectMake(lockWidth + gap, floorf((height - signal.size.height) / 2), signal.size.width, signal.size.height);
		[view addSubview:v];
		[v release];
	}
	return view;
}

@implementation HD2WiFiNetworkCell
- (void)refreshCellContentsWithSpecifier:(PSSpecifier *)specifier {
	[super refreshCellContentsWithSpecifier:specifier];
	/* PSTableCell disables (grey title, no touches) a link cell whose specifier
	 * has no detail controller or action. This row is handled by the list
	 * controller's own didSelect, so switch it back on. */
	[self setCellEnabled:YES];
	self.selectionStyle = UITableViewCellSelectionStyleBlue;
	int mark = [[specifier propertyForKey:HD2KeyMark] intValue];
	UIImage *check = HD2WiFiImage(@"BlueCheck.png");
	CGSize size = check ? check.size : CGSizeMake(14, 14);
	self.imageView.image = (mark == HD2MarkJoined && check) ? check : HD2BlankImage(size);
	[self.imageView setHighlightedImage:mark == HD2MarkJoined ? HD2WiFiImage(@"WhiteCheck.png") : nil];
	self.textLabel.textColor = mark == HD2MarkJoined
		? [UIColor colorWithRed:0.22f green:0.33f blue:0.53f alpha:1] : [UIColor blackColor];
	BOOL other = [specifier propertyForKey:HD2KeyOther] != nil;
	self.accessoryType = other ? UITableViewCellAccessoryDisclosureIndicator : UITableViewCellAccessoryNone;
	self.accessoryView = other ? nil : HD2Accessory([[specifier propertyForKey:HD2KeySecure] boolValue],
	                                  [[specifier propertyForKey:HD2KeyBars] intValue],
	                                  [[specifier propertyForKey:HD2KeyNetwork] intValue]);
	UIActivityIndicatorView *spinner = (UIActivityIndicatorView *)[self.imageView viewWithTag:HD2SpinnerTag];
	if (mark == HD2MarkJoining) {
		if (!spinner) {
			spinner = [[[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleGray] autorelease];
			spinner.tag = HD2SpinnerTag;
			[self.imageView addSubview:spinner];
		}
		spinner.center = CGPointMake(size.width / 2, size.height / 2);
		[spinner startAnimating];
	} else if (spinner) {
		[spinner removeFromSuperview];
	}
}
@end

float HD2WiFiNetworksHeaderHeight(void) { return 36; }

UIView *HD2WiFiNetworksHeader(NSString *title, float width) {
	/* iOS 6 grouped-table header look: bold 17 pt, blue-grey with a white drop shadow */
	UIFont *font = [UIFont boldSystemFontOfSize:17];
	CGSize text = [title sizeWithFont:font];
	UIView *view = [[[UIView alloc] initWithFrame:CGRectMake(0, 0, width, HD2WiFiNetworksHeaderHeight())] autorelease];
	view.backgroundColor = [UIColor clearColor];
	UILabel *label = [[UILabel alloc] initWithFrame:CGRectMake(19, 7, text.width, 22)];
	label.backgroundColor = [UIColor clearColor];
	label.font = font;
	label.text = title;
	label.textColor = [UIColor colorWithRed:0.298f green:0.337f blue:0.424f alpha:1];
	label.shadowColor = [UIColor whiteColor];
	label.shadowOffset = CGSizeMake(0, 1);
	[view addSubview:label];
	[label release];
	UIActivityIndicatorView *spinner = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleGray];
	spinner.tag = HD2HeaderSpinnerTag;
	spinner.hidesWhenStopped = YES;
	spinner.center = CGPointMake(19 + text.width + 8 + 10, 18);
	[view addSubview:spinner];
	[spinner release];
	return view;
}
