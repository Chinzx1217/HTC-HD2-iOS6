#import "HD2WiFiViews.h"

#define HD2SpinnerTag 0x48443253

UIImage *HD2WiFiImage(NSString *name) {
	NSString *path = [@"/System/Library/PreferenceBundles/AirPortSettings.bundle" stringByAppendingPathComponent:name];
	return [UIImage imageWithContentsOfFile:path];
}

static NSBundle *HD2AppleBundle(void) { return [NSBundle bundleWithPath:@"/System/Library/PreferenceBundles/AirPortSettings.bundle"]; }

NSString *HD2WiFiText(NSString *table, NSString *key, NSString *otherwise) {
	NSString *text = [HD2AppleBundle() localizedStringForKey:key value:otherwise table:table];
	return [text length] ? text : otherwise;
}

NSString *HD2WiFiOwnText(int which) {
	static NSString *const texts[][4] = {
		{@"Its security type is not supported. Only open and WPA2 Personal networks can be joined.",
		 @"不支持该网络的安全类型。只能加入开放网络和 WPA2 个人级网络。",
		 @"不支援此網路的安全類型。只能加入開放網路和 WPA2 個人級網路。",
		 @"このネットワークのセキュリティには対応していません。接続できるのは、セキュリティなしとWPA2パーソナルのネットワークだけです。"},
		{@"The network could not be removed from the memory card. Please try again.",
		 @"无法从存储卡上删除此网络。请再试一次。",
		 @"無法從記憶卡上刪除此網路。請再試一次。",
		 @"メモリカードからネットワークを削除できませんでした。もう一度お試しください。"},
		{@"Saved Networks", @"已保存的网络", @"已儲存的網路", @"保存済みネットワーク"},
		{@"Not in Range", @"不在范围内", @"不在範圍內", @"圏外"},
		{@"No saved networks. A network is saved here once this phone has joined it.",
		 @"没有已保存的网络。这台手机加入过的网络会保存在这里。",
		 @"沒有已儲存的網路。這部手機加入過的網路會儲存在這裡。",
		 @"保存済みのネットワークはありません。このiPhoneで一度接続したネットワークがここに保存されます。"},
		{@"\u201c%@\u201d was not found", @"找不到\u201c%@\u201d", @"找不到「%@」", @"\u201c%@\u201dが見つかりません"},
		{@"The network is not in range. A hidden network is not listed, but can be tried anyway.",
		 @"该网络不在范围内。隐藏的网络不会列出，但可以直接尝试加入。",
		 @"此網路不在範圍內。隱藏的網路不會列出，但可以直接嘗試加入。",
		 @"このネットワークは圏外です。非公開のネットワークは一覧に表示されませんが、接続を試すことはできます。"},
		{@"Try Anyway", @"仍然尝试", @"仍要嘗試", @"接続を試す"}};
	NSArray *used = [HD2AppleBundle() preferredLocalizations];
	NSString *language = [used count] ? [used objectAtIndex:0] : @"";
	int i = [language isEqualToString:@"zh_CN"] || [language isEqualToString:@"zh-Hans"] ? 1
	      : [language isEqualToString:@"zh_TW"] || [language isEqualToString:@"zh-Hant"] ? 2
	      : [language isEqualToString:@"Japanese"] || [language isEqualToString:@"ja"] ? 3 : 0;
	return texts[which][i];
}

/* Transparent image, so names line up whether or not a row has the check mark. */
static UIImage *HD2BlankImage(CGSize size) {
	UIGraphicsBeginImageContextWithOptions(size, NO, 0);
	UIImage *image = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return image;
}

static UIView *HD2Accessory(BOOL secure, int bars, int network) {
	if (bars > 3) bars = 3;
	UIImage *lock = secure ? HD2WiFiImage(@"Lock.png") : nil;
	UIImage *signal = bars < 0 ? nil : HD2WiFiImage([NSString stringWithFormat:@"Wi-Fi Black %d.png", bars]);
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
