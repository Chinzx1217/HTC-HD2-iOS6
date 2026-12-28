"""edit_src.py   page\\src\\*.m out of the sources of the page that is on the phone (wifi-multi's list, wifi-panel\\next's rest). Each place once."""
import os

H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))


def make(path, edits, cuts=()):
    t = open(path, encoding='utf-8').read()
    for a, b, new in cuts:                                  # from a up to b (b stays)
        assert t.count(a) == 1, a
        i = t.index(a)
        t = t[:i] + new + t[t.index(b, i):]
    for a, b in edits:
        assert t.count(a) == 1, (t.count(a), a)
        t = t.replace(a, b)
    with open(os.path.join(H, 'src', os.path.basename(path)), 'w', encoding='utf-8', newline='\n') as f:
        f.write(t)


make(W + r'\wifi-multi\HD2WiFiController.m', [
    (' *   [ Other...                            >  ]\n', ' *   [ Other...                            >  ]\n *   [ Saved Networks                      >  ]    a page of its own, HD2WiFiSaved.m\n'),
    ('#import "Preferences.h"\n', '#import "HD2WiFiList.h"\n#import "HD2WiFiSaved.h"\n'),
    ('static NSString *HD2NetworkName(', 'NSString *HD2NetworkName('),
    ('#define HD2_RESCAN_TICKS 10          /* polls between scans while the page is open */\n',
     '/* Seconds between the end of one search and the next while the page is open. A search takes the radio, and Bluetooth\'s antenna, away\n'
     ' * for 7 to 15 s; the network we are in suffers from it. */\n#define HD2_RESCAN_TICKS 10\n#define HD2_RESCAN_JOINED_TICKS 60\n'),
    ('	_hd2Ticks++;\n	[self hd2ReadState];\n', '''	[self hd2ReadState];
	/* no new search while one runs, during a join, or with Settings in the background or the screen dark */
	if (_hd2Status.scanning || _hd2JoinPending || [UIApplication sharedApplication].applicationState != UIApplicationStateActive) _hd2Ticks = 0;
	else _hd2Ticks++;
'''),
    ('	    _hd2Ticks % HD2_RESCAN_TICKS == 0) hd2wifi_scan_start();\n',
     '	    _hd2Ticks >= (_hd2Status.state == HD2WIFI_STATE_JOINED ? HD2_RESCAN_JOINED_TICKS : HD2_RESCAN_TICKS)) { hd2wifi_scan_start(); _hd2Ticks = 0; }\n'),
    ('	if (_hd2Status.available && _hd2Status.power) hd2wifi_scan_start();\n	_hd2Ticks = 0;\n',
     '	/* back from a page behind this one while joined: the list is fresh enough */\n'
     '	if (_hd2Status.available && _hd2Status.power && !(_hd2Looked && _hd2Status.state == HD2WIFI_STATE_JOINED)) { hd2wifi_scan_start(); _hd2Looked = YES; }\n'
     '	_hd2Ticks = 0;\n'),
    ('static BOOL HD2SameSSID(', 'BOOL HD2SameSSID('),
    ('static int HD2Bars(', 'int HD2Bars('),
    ('static int HD2CompareNetworks(', 'int HD2CompareNetworks('),
    ('HD2_MIX([HD2Profiles() count]); HD2_MIX(_hd2ShowSaved);', ''),
    ('''		return HD2MarkJoining;
	if (!HD2SameSSID(net''', '''		return HD2MarkJoining;
	if (HD2SameSSID(net->ssid, net->ssid_len, _hd2SeekTarget.ssid, _hd2SeekTarget.ssid_len)) return HD2MarkJoining;
	if (!HD2SameSSID(net'''),
    ('- (void)hd2Rebuild {\n	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hd2Rebuild) object:nil];\n',
     '- (void)hd2Rebuild {\n	[NSObject cancelPreviousPerformRequestsWithTarget:self selector:@selector(hd2Rebuild) object:nil];\n'
     '	if (!_hd2Timer) return;          /* under another page: viewWillAppear does it */\n'),
    ('	if (!on) _hd2JoinPending = NO;\n', '	if (!on) { _hd2JoinPending = NO; _hd2SeekTarget.ssid_len = 0; [_hd2PendingProfile release]; _hd2PendingProfile = nil; }\n'),
    ('if (_hd2PendingProfile) HD2Remember(_hd2PendingProfile);', 'if (_hd2PendingProfile) HD2RememberProfile(_hd2PendingProfile);'),
    ('	if ([self hd2PowerShown] && _hd2Status.power && !_hd2Status.scanning && !_hd2JoinPending &&\n', '''	if (_hd2SeekTarget.ssid_len) [self hd2SeekOn];
	if ([self hd2PowerShown] && _hd2Status.power && !_hd2Status.scanning && !_hd2JoinPending &&
'''),
    ('''	if ([self hd2Signature] != _hd2Shown) [self hd2Rebuild];
	if (!_hd2Timer)
		_hd2Timer = [NSTimer scheduledTimerWithTimeInterval:HD2_POLL_SECONDS target:self selector:@selector(hd2Poll:)
		                                           userInfo:nil repeats:YES];
''', '''	if (!_hd2Timer)
		_hd2Timer = [NSTimer scheduledTimerWithTimeInterval:HD2_POLL_SECONDS target:self selector:@selector(hd2Poll:)
		                                           userInfo:nil repeats:YES];
	if ([self hd2Signature] != _hd2Shown) [self hd2Rebuild];
'''),
    ('''	if ([row propertyForKey:HD2KeyOther]) {
''', '''	if ([row propertyForKey:HD2SavedListRow]) {
		[tableView deselectRowAtIndexPath:indexPath animated:YES];
		HD2WiFiSavedController *page = [[HD2WiFiSavedController alloc] initWithList:self];
		[page setRootController:[self rootController]];
		[page setParentController:self];
		[self pushController:page];
		[page release];
		return;
	}
	if ([row propertyForKey:HD2KeyOther]) {
'''),
    ('	hd2wifi_network net = _hd2Networks[i];\n	NSString *name', '''	hd2wifi_network net = _hd2Networks[i];
	_hd2SeekTarget.ssid_len = 0;
	[self hd2Choose:&net];
}

/* a network that is there was tapped, in this list or on the page of the saved ones */
- (void)hd2Choose:(const hd2wifi_network *)chosen {
	hd2wifi_network net = *chosen;
	NSString *name'''),
    ('''	case HD2WIFI_TAP_PASSWORD:
''', '''	case HD2WIFI_TAP_PASSWORD:
		if (!ask && [HD2ProfileKey(&net) length]) { [self hd2JoinProfile:&net]; break; }
'''),
    ('	[self presentViewController:nav animated:YES completion:nil];\n', '	[self.navigationController presentViewController:nav animated:YES completion:nil];\n'),
    ('- (void)hd2PasswordCancelled {\n	[self dismiss', '- (void)hd2PasswordCancelled {\n	[self.navigationController dismiss'),
    ('- (void)hd2PasswordEntered:(NSString *)password {\n	[self dismiss', '- (void)hd2PasswordEntered:(NSString *)password {\n	[self.navigationController dismiss'),
    ('nil : password];\n	}\n	[self dismiss', 'nil : password];\n	}\n	[self.navigationController dismiss'),
    ('/* from that page: a join of this network is no longer wanted */\n- (void)hd2Forgot:(NSData *)ssid {\n', '''/* from that page: a join of this network is no longer wanted */
- (void)hd2Forgot:(NSData *)ssid {
	if (HD2SameSSID([ssid bytes], (unsigned)[ssid length], _hd2SeekTarget.ssid, _hd2SeekTarget.ssid_len)) _hd2SeekTarget.ssid_len = 0;
'''),
    ('	_hd2JoinPending = _hd2AskAgain = NO;\n	memset(', '	_hd2JoinPending = _hd2AskAgain = NO;\n	[_hd2PendingProfile release]; _hd2PendingProfile = nil;\n	memset('),
    ('- (void)hd2Join:(const hd2wifi_network *)net password:(NSString *)password {\n', '''/* with the key of the page's own file */
- (void)hd2JoinProfile:(const hd2wifi_network *)net {
	NSData *key = HD2ProfileKey(net);
	_hd2JoinTarget = *net;
	_hd2JoinPending = _hd2JoinSaved = YES; _hd2JoinTicks = 0;
	_hd2JoinStarted = key && hd2wifi_join_with_key(net->ssid, net->ssid_len, net->security, [key bytes], [key length]) == HD2WIFI_OK;
	if (!_hd2JoinStarted) [self hd2JoinFailed];
	if ([self hd2Signature] != _hd2Shown) [self hd2Rebuild];
}

/* ---- the saved ones -------------------------------------------------- */

- (int)hd2Saved:(hd2wifi_network *)out max:(int)max {
	int n = HD2SavedNetworks(&_hd2Status, _hd2Networks, _hd2Count, out, max);
	if (![self hd2PowerShown]) for (int i = 0; i < n; ++i) out[i].rssi = 0;
	return n;
}

- (BOOL)hd2IsHeard:(hd2wifi_network *)net {
	for (int i = 0; i < _hd2Count; ++i)
		if (net->security == _hd2Networks[i].security && HD2SameSSID(net->ssid, net->ssid_len, _hd2Networks[i].ssid, _hd2Networks[i].ssid_len)) {
			*net = _hd2Networks[i];
			return YES;
		}
	return NO;
}

- (void)hd2ChooseSaved:(const hd2wifi_network *)net {
	hd2wifi_network target = *net;
	if (_hd2JoinPending || ![self hd2PowerShown]) return;
	_hd2SeekTarget.ssid_len = 0;
	if ([self hd2IsHeard:&target]) { [self hd2Choose:&target]; return; }
	_hd2SeekTarget = target;
	_hd2SeekTicks = 0;
	_hd2SeekGeneration = _hd2Status.scan_generation;
	hd2wifi_scan_start();
}

- (void)hd2SeekOn {
	hd2wifi_network target = _hd2SeekTarget;
	BOOL heard = [self hd2IsHeard:&target];
	++_hd2SeekTicks;
	if (!heard && _hd2SeekTicks < HD2_SEEK_TICKS && (_hd2SeekTicks < 2 || _hd2Status.scanning || _hd2SeekGeneration == _hd2Status.scan_generation)) return;
	_hd2SeekTarget.ssid_len = 0;
	if (heard) { [self hd2Choose:&target]; return; }
	_hd2PromptTarget = target;
	UIAlertView *alert = [[UIAlertView alloc]
		initWithTitle:[NSString stringWithFormat:HD2WiFiOwnText(HD2OwnNotFound), HD2NetworkName(target.ssid, target.ssid_len)]
		      message:HD2WiFiOwnText(HD2OwnNotFoundWhy) delegate:self
		cancelButtonTitle:HD2WiFiText(@"AirPort", @"WIFI_ERROR_OK", @"Dismiss") otherButtonTitles:HD2WiFiOwnText(HD2OwnTryAnyway), nil];
	[alert show];
	[alert release];
}

- (void)alertView:(UIAlertView *)alert clickedButtonAtIndex:(NSInteger)button {
	if (button != alert.cancelButtonIndex && button >= 0 && !_hd2JoinPending) [self hd2Choose:&_hd2PromptTarget];
}

- (void)hd2Join:(const hd2wifi_network *)net password:(NSString *)password {
'''),
], [
    ('static NSString *const HD2ProfilesDomain', '#define HD2_RESCAN_TICKS', 'static NSString *const HD2SavedListRow = @"hd2.saved.list";\n\n#define HD2_SEEK_TICKS 12            /* a look for a saved network that was not there */\n'),
    ('@interface HD2WiFiController : PSListController {', 'static NSString *HD2NetworkName(', ''),
    ('        NSArray *saved = HD2Profiles();\n', '	}\n	return list;\n', '''		PSSpecifier *saved = [PSSpecifier preferenceSpecifierNamed:HD2WiFiOwnText(HD2OwnSavedNetworks) target:self
		                                                       set:NULL get:NULL detail:Nil cell:linkCell edit:Nil];
		[saved setProperty:[HD2WiFiNetworkCell class] forKey:@"cellClass"];
		[saved setProperty:[NSNumber numberWithBool:YES] forKey:HD2KeyOther];
		[saved setProperty:[NSNumber numberWithBool:YES] forKey:HD2SavedListRow];
		[list addObject:saved];
'''),
    ('    if ([row propertyForKey:HD2SavedListRow]) {\n', '	if ([row propertyForKey:HD2KeyOther]) {\n', ''),
    ('- (void)hd2ShowDetail:(UIButton *)sender {', '/* from that page:', '''- (void)hd2ShowDetail:(UIButton *)sender {
	int i = (int)sender.tag;
	if (i >= 0 && i < _hd2Count) [self hd2PushDetail:&_hd2Networks[i] from:self];
}

- (void)hd2PushDetail:(const hd2wifi_network *)net from:(PSViewController *)under {
	HD2WiFiDetailController *page = [[HD2WiFiDetailController alloc]
		initWithName:HD2NetworkName(net->ssid, net->ssid_len) ssid:[NSData dataWithBytes:net->ssid length:net->ssid_len] list:self];
	[page setRootController:[self rootController]];
	[page setParentController:under];
	[under pushController:page];
	[page release];
}

'''),
])

make(W + r'\wifi-panel\next\src\HD2WiFiViews.h', [
    ('0..3 */', '0..3, -1 = not heard */'),
    ('HD2OwnNotForgotten };', 'HD2OwnNotForgotten, HD2OwnSavedNetworks, HD2OwnNotInRange, HD2OwnNoSaved, HD2OwnNotFound, HD2OwnNotFoundWhy, HD2OwnTryAnyway };'),
])
make(W + r'\wifi-panel\next\src\HD2WiFiViews.m', [
    ('texts[2][4]', 'texts[][4]'),
    ('もう一度お試しください。"}};', """もう一度お試しください。"},
		{@"Saved Networks", @"已保存的网络", @"已儲存的網路", @"保存済みネットワーク"},
		{@"Not in Range", @"不在范围内", @"不在範圍內", @"圏外"},
		{@"No saved networks. A network is saved here once this phone has joined it.",
		 @"没有已保存的网络。这台手机加入过的网络会保存在这里。",
		 @"沒有已儲存的網路。這部手機加入過的網路會儲存在這裡。",
		 @"保存済みのネットワークはありません。このiPhoneで一度接続したネットワークがここに保存されます。"},
		{@"\\u201c%@\\u201d was not found", @"找不到\\u201c%@\\u201d", @"找不到「%@」", @"\\u201c%@\\u201dが見つかりません"},
		{@"The network is not in range. A hidden network is not listed, but can be tried anyway.",
		 @"该网络不在范围内。隐藏的网络不会列出，但可以直接尝试加入。",
		 @"此網路不在範圍內。隱藏的網路不會列出，但可以直接嘗試加入。",
		 @"このネットワークは圏外です。非公開のネットワークは一覧に表示されませんが、接続を試すことはできます。"},
		{@"Try Anyway", @"仍然尝试", @"仍要嘗試", @"接続を試す"}};"""),
    ('	if (bars < 0) bars = 0;\n', ''),
    ('	UIImage *signal = HD2WiFiImage(', '	UIImage *signal = bars < 0 ? nil : HD2WiFiImage('),
])
make(W + r'\wifi-panel\next\src\HD2WiFiDetailController.m', [
    ('#import "HD2WiFiViews.h"\n', '#import "HD2WiFiSaved.h"\n#import "HD2WiFiViews.h"\n'),
    ('	BOOL forget = now.can_forget && (hd2wifi_is_saved(&now, ssid, length) || hd2wifi_is_current(&now, ssid, length));\n',
     '	BOOL forget = HD2IsProfile(_ssid) || (now.can_forget && (hd2wifi_is_saved(&now, ssid, length) || hd2wifi_is_current(&now, ssid, length)));\n'),
    ('	/* the page stays until', """	hd2wifi_status_t now;
	BOOL profile = HD2ForgetProfile(_ssid);
	hd2wifi_status(&now);
	if (profile && !hd2wifi_is_saved(&now, [_ssid bytes], [_ssid length]) && !hd2wifi_is_current(&now, [_ssid bytes], [_ssid length])) {
		[self hd2Pop];                /* the driver does not know it */
		return;
	}
	/* the page stays until"""),
])
