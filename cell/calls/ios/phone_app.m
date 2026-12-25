/* The phone screen of the HD2: keypad, call, messages, in the look of iOS 6. All drawings are made here in code.
 * Runs as the executable of /Applications/MobilePhone.app (its icon and name stay; Apple's own program needs CommCenter, which is off).
 * Talks only to leo-phone (leo_phone.h). It asks twice a second while it is in front and never by itself does anything that costs money.
 * Contacts: read only, and only after iOS has asked the person. Nothing is written to a file or a log. NOT FOR EMERGENCY CALLS: the keypad says so all the time. */
#import <UIKit/UIKit.h>
#import <AddressBook/AddressBook.h>
#import <AddressBookUI/AddressBookUI.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>
#include <unistd.h>
#include "leo_phone.h"

/* ---- words ---- */
static int language;
static NSString *T(NSString *en, NSString *hans, NSString *hant, NSString *ja) { return language == 1 ? hans : language == 2 ? hant : language == 3 ? ja : en; }
#define EMERGENCY T(@"Not for emergency calls – use another phone", @"不能用于紧急呼叫，请使用其他电话", @"不能用於緊急電話，請使用其他電話", @"緊急通報には使えません。別の電話を使ってください")
static void FindLanguage(void) {
	NSString *l = [[NSLocale preferredLanguages] count] ? [[NSLocale preferredLanguages] objectAtIndex:0] : @"en";
	language = [l hasPrefix:@"zh-Hant"] ? 2 : [l hasPrefix:@"zh"] ? 1 : [l hasPrefix:@"ja"] ? 3 : 0;
}
static void Tell(NSString *title, NSString *body) {
	[[[[UIAlertView alloc] initWithTitle:title message:body delegate:nil cancelButtonTitle:T(@"OK", @"好", @"好", @"OK") otherButtonTitles:nil] autorelease] show];
}

/* ---- leo-phone ---- */
typedef void (^Answer)(const struct leo_phone_say *say, NSData *list);  /* say = 0: leo-phone is not there */
static dispatch_queue_t line;
static BOOL Whole(int c, void *p, size_t n, BOOL out) {
	char *b = p;
	while (n) {
		ssize_t k = out ? send(c, b, n, 0) : recv(c, b, n, 0);
		if (k <= 0) return NO;
		b += k; n -= (size_t)k;
	}
	return YES;
}
static void Ask(unsigned what, unsigned value, NSString *number, NSString *text, Answer done) {
	struct leo_phone_ask *a = calloc(1, sizeof *a);
	if (!a) return;
	a->version = LEO_PHONE_VERSION; a->what = what; a->value = value;
	a->front = [UIApplication sharedApplication].applicationState == UIApplicationStateActive;
	if ((number && ![number getCString:a->number maxLength:sizeof a->number encoding:NSUTF8StringEncoding]) || (text && ![text getCString:a->text maxLength:sizeof a->text encoding:NSUTF8StringEncoding])) {
		free(a);
		struct leo_phone_say no; memset(&no, 0, sizeof no); no.result = LEO_SMS_E_LONG;
		if (done) done(&no, nil);
		return;
	}
	done = [[done copy] autorelease];
	dispatch_async(line, ^{
		struct leo_phone_say say; NSMutableData *list = nil; BOOL ok = NO; int on = 1;
		struct sockaddr_un s; memset(&s, 0, sizeof s);
		s.sun_len = sizeof s; s.sun_family = AF_UNIX; strlcpy(s.sun_path, LEO_PHONE_SOCKET, sizeof s.sun_path);
		struct timeval wait = { 3, 0 };
		int c = socket(AF_UNIX, SOCK_STREAM, 0);
		if (c >= 0) {
			setsockopt(c, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
			setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
			setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof wait);
			ok = !connect(c, (struct sockaddr *)&s, sizeof s) && Whole(c, a, sizeof *a, YES) && Whole(c, &say, sizeof say, NO) && say.version == LEO_PHONE_VERSION;
			if (ok && ((what == LEO_PHONE_LIST && say.count <= LEO_PHONE_KEEP) || (what == LEO_PHONE_RECENTS && say.recents <= LEO_PHONE_RECENTS_KEEP))) {
				list = [NSMutableData dataWithLength:what == LEO_PHONE_LIST ? say.count * sizeof(struct leo_phone_message) : say.recents * sizeof(struct leo_phone_recent)];
				if (!Whole(c, [list mutableBytes], [list length], NO)) list = nil;
			}
			close(c);
		}
		memset(a, 0, sizeof *a);
		free(a);
		if (done) dispatch_async(dispatch_get_main_queue(), ^{ done(ok ? &say : NULL, list); });
	});
}

/* what is known, on the main thread */
static struct leo_phone_say now;
static BOOL there;
static NSData *messages, *recents;
static NSString *const Changed = @"HD2PhoneChanged", *const NewList = @"HD2PhoneList", *const NewRecents = @"HD2PhoneRecents", *const NewNames = @"HD2PhoneNames";
static const struct leo_call *TheCall(void) {                             /* the one to show */
	const struct leo_call *best = NULL;
	static const unsigned char rank[8] = { 0, 5, 5, 6, 3, 4, 2, 1 };
	for (int i = 0; i < LEO_CALL_MAX; i++) if (now.call.call[i].state < 8 && rank[now.call.call[i].state] > (best ? rank[best->state] : 0)) best = &now.call.call[i];
	return best;
}
static NSString *Who(const char *n) { return n[0] ? [NSString stringWithUTF8String:n] : T(@"Unknown", @"未知号码", @"未知號碼", @"不明"); }
/* ---- iOS's address book. Only looked at; without the person's permission it stays empty ---- */
static ABAddressBookRef book;
static NSArray *people;                                                  /* ABRecordRef, in the order of the Contacts settings */
static NSDictionary *names;                                              /* the last 8 digits -> name */
static NSString *Digits(NSString *number) {
	NSMutableString *d = [NSMutableString string];
	for (NSUInteger i = 0; i < [number length]; i++) { const unichar c = [number characterAtIndex:i]; if (c >= '0' && c <= '9') [d appendFormat:@"%C", c]; }
	return [d length] > 8 ? [d substringFromIndex:[d length] - 8] : d;
}
static NSString *FullName(ABRecordRef one) {
	NSString *n = [(NSString *)ABRecordCopyCompositeName(one) autorelease];
	return [n length] ? n : T(@"No Name", @"无姓名", @"沒有姓名", @"名前なし");
}
static BOOL MayRead(void) { return ABAddressBookGetAuthorizationStatus() == kABAuthorizationStatusAuthorized; }
static void ReadBook(void) {
	if (!MayRead() || !book) return;
	NSArray *all = [(NSArray *)ABAddressBookCopyArrayOfAllPeopleInSourceWithSortOrdering(book, NULL, ABPersonGetSortOrdering()) autorelease];
	NSMutableDictionary *found = [NSMutableDictionary dictionary];
	for (id one in all) {
		ABMultiValueRef v = ABRecordCopyValue((ABRecordRef)one, kABPersonPhoneProperty);
		for (CFIndex i = 0; v && i < ABMultiValueGetCount(v); i++) {
			NSString *d = Digits([(NSString *)ABMultiValueCopyValueAtIndex(v, i) autorelease]);
			if ([d length] && ![found objectForKey:d]) [found setObject:FullName((ABRecordRef)one) forKey:d];
		}
		if (v) CFRelease(v);
	}
	[people release]; people = [all retain];
	[names release]; names = [found retain];
	[[NSNotificationCenter defaultCenter] postNotificationName:NewNames object:nil];
}
static void BookChanged(ABAddressBookRef b, CFDictionaryRef info, void *context) { (void)info; (void)context; ABAddressBookRevert(b); ReadBook(); }
static void OpenBook(BOOL ask) {                                         /* ask = iOS may show its question now */
	if (!book) {
		if (!ask && !MayRead()) return;
		book = ABAddressBookCreateWithOptions(NULL, NULL);
		if (!book) return;
		ABAddressBookRegisterExternalChangeCallback(book, BookChanged, NULL);
	}
	if (MayRead()) { if (!people) ReadBook(); return; }
	if (ask && ABAddressBookGetAuthorizationStatus() == kABAuthorizationStatusNotDetermined)
		ABAddressBookRequestAccessWithCompletion(book, ^(bool yes, CFErrorRef error) { (void)error; dispatch_async(dispatch_get_main_queue(), ^{ if (yes) { ABAddressBookRevert(book); ReadBook(); } else [[NSNotificationCenter defaultCenter] postNotificationName:NewNames object:nil]; }); });
}
static NSString *Name(NSString *number) { NSString *n = [names objectForKey:Digits(number)]; return n && [Digits(number) length] ? n : number; }

static NSString *Refused(int r) {
	if (r == LEO_SMS_E_LONG) return T(@"The message is too long.", @"信息太长。", @"訊息太長。", @"メッセージが長すぎます。");
	if (r == LEO_SMS_E_NUMBER) return T(@"This is not a phone number.", @"这不是电话号码。", @"這不是電話號碼。", @"電話番号ではありません。");
	if (r == LEO_SMS_E_EMPTY || r == LEO_SMS_E_TEXT) return T(@"There is no text to send.", @"没有可以发送的文字。", @"沒有可以傳送的文字。", @"送信するテキストがありません。");
	if (now.call.ready != LEO_CALL_READY) return T(@"The modem does not answer.", @"基带没有回应。", @"基頻沒有回應。", @"モデムが応答しません。");
	return T(@"Not allowed yet. During the tests, “call allow yes” has to be typed on the serial line for each call and each message.", @"还没有允许。测试期间，每次通话和每条信息都要先在串口输入“call allow yes”。",
	         @"尚未允許。測試期間，每次通話和每則訊息都要先在序列埠輸入「call allow yes」。", @"まだ許可されていません。テスト中は、通話とメッセージごとにシリアル回線で「call allow yes」と入力する必要があります。");
}

/* ---- drawings ---- */
static UIColor *Grey(float w) { return [UIColor colorWithWhite:w alpha:1]; }
static UIColor *RGB(int c) { return [UIColor colorWithRed:(c >> 16 & 255) / 255.f green:(c >> 8 & 255) / 255.f blue:(c & 255) / 255.f alpha:1]; }
static void Fade(CGContextRef c, CGRect r, UIColor *top, UIColor *bottom) {
	CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
	CGFloat v[8];
	[top getRed:v green:v + 1 blue:v + 2 alpha:v + 3];
	[bottom getRed:v + 4 green:v + 5 blue:v + 6 alpha:v + 7];
	CGGradientRef g = CGGradientCreateWithColorComponents(space, v, NULL, 2);
	CGContextDrawLinearGradient(c, g, r.origin, CGPointMake(r.origin.x, CGRectGetMaxY(r)), 0);
	CGGradientRelease(g);
	CGColorSpaceRelease(space);
}
static UIImage *Plate(int top, int bottom, float round) {                /* a glossy button, stretchable */
	const CGRect r = CGRectMake(0, 0, 2 * round + 3, 46);
	UIGraphicsBeginImageContextWithOptions(r.size, NO, 0);
	CGContextRef c = UIGraphicsGetCurrentContext();
	UIBezierPath *p = [UIBezierPath bezierPathWithRoundedRect:CGRectInset(r, .5f, .5f) cornerRadius:round];
	CGContextSaveGState(c);
	[p addClip];
	Fade(c, r, RGB(top), RGB(bottom));
	[[UIColor colorWithWhite:1 alpha:.12f] set];
	UIRectFillUsingBlendMode(CGRectMake(0, 0, r.size.width, 23), kCGBlendModeNormal);
	CGContextRestoreGState(c);
	[[UIColor colorWithWhite:0 alpha:.55f] set];
	[p stroke];
	UIImage *i = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return [i stretchableImageWithLeftCapWidth:(int)round + 1 topCapHeight:22];
}
enum { SignKeys, SignBubble, SignBack };
static UIImage *Sign(int kind) {
	UIGraphicsBeginImageContextWithOptions(CGSizeMake(30, 30), NO, 0);
	[[UIColor whiteColor] set];
	if (kind == SignKeys) { for (int i = 0; i < 12; i++) [[UIBezierPath bezierPathWithRoundedRect:CGRectMake(4 + i % 3 * 8, 2 + i / 3 * 7, 6, 5) cornerRadius:1.5f] fill]; }
	else if (kind == SignBubble) {
		[[UIBezierPath bezierPathWithRoundedRect:CGRectMake(2, 4, 26, 18) cornerRadius:8] fill];
		UIBezierPath *p = [UIBezierPath bezierPath]; [p moveToPoint:CGPointMake(7, 19)]; [p addLineToPoint:CGPointMake(4, 27)]; [p addLineToPoint:CGPointMake(14, 21)]; [p fill];
	} else {
		UIBezierPath *p = [UIBezierPath bezierPath]; [p moveToPoint:CGPointMake(1, 15)]; [p addLineToPoint:CGPointMake(10, 6)]; [p addLineToPoint:CGPointMake(29, 6)]; [p addLineToPoint:CGPointMake(29, 24)]; [p addLineToPoint:CGPointMake(10, 24)]; [p closePath]; [p fill];
		[[UIColor blackColor] set];
		p = [UIBezierPath bezierPath]; p.lineWidth = 2; [p moveToPoint:CGPointMake(14, 11)]; [p addLineToPoint:CGPointMake(22, 19)]; [p moveToPoint:CGPointMake(22, 11)]; [p addLineToPoint:CGPointMake(14, 19)]; [p stroke];
	}
	UIImage *i = UIGraphicsGetImageFromCurrentImageContext();
	UIGraphicsEndImageContext();
	return i;
}
static UILabel *Words(UIView *in, CGRect r, float size, BOOL bold, UIColor *colour) {
	UILabel *l = [[[UILabel alloc] initWithFrame:r] autorelease];
	l.backgroundColor = [UIColor clearColor];
	l.textColor = colour;
	l.font = bold ? [UIFont boldSystemFontOfSize:size] : [UIFont systemFontOfSize:size];
	l.textAlignment = NSTextAlignmentCenter;
	l.adjustsFontSizeToFitWidth = YES;
	l.minimumScaleFactor = .5f;
	[in addSubview:l];
	return l;
}
static UIButton *Button(UIView *in, CGRect r, NSString *title, int top, int bottom, id target, SEL action) {
	UIButton *b = [UIButton buttonWithType:UIButtonTypeCustom];
	b.frame = r;
	[b setBackgroundImage:Plate(top, bottom, 9) forState:UIControlStateNormal];
	[b setTitle:title forState:UIControlStateNormal];
	b.titleLabel.font = [UIFont boldSystemFontOfSize:20];
	b.titleLabel.adjustsFontSizeToFitWidth = YES;
	b.titleLabel.shadowOffset = CGSizeMake(0, -1);
	[b setTitleShadowColor:[UIColor colorWithWhite:0 alpha:.5f] forState:UIControlStateNormal];
	[b addTarget:target action:action forControlEvents:UIControlEventTouchUpInside];
	[in addSubview:b];
	return b;
}

/* ---- the twelve keys ---- */
@interface Keys : UIView { id _target; SEL _action; int _down; }
- (id)initWithFrame:(CGRect)r target:(id)target action:(SEL)action;      /* action gets the key as NSString; "+" = 0 held down */
@end
@implementation Keys
- (id)initWithFrame:(CGRect)r target:(id)target action:(SEL)action {
	if ((self = [super initWithFrame:r])) { _target = target; _action = action; _down = -1; self.opaque = YES; self.multipleTouchEnabled = NO; self.contentMode = UIViewContentModeRedraw; }
	return self;
}
- (CGRect)key:(int)i { const float w = self.bounds.size.width / 3, h = self.bounds.size.height / 4; return CGRectIntegral(CGRectMake(i % 3 * w, i / 3 * h, w, h)); }
- (void)drawRect:(CGRect)dirty {
	(void)dirty;
	static NSString *const small[12] = { @"", @"ABC", @"DEF", @"GHI", @"JKL", @"MNO", @"PQRS", @"TUV", @"WXYZ", @"", @"+", @"" };
	CGContextRef c = UIGraphicsGetCurrentContext();
	for (int i = 0; i < 12; i++) {
		const CGRect r = [self key:i];
		if (i == _down) Fade(c, r, RGB(0x3f8df0), RGB(0x1157c4)); else Fade(c, r, RGB(0x2c3a4f), RGB(0x131b29));
		[Grey(0) set]; UIRectFrame(r);
		[[UIColor colorWithWhite:1 alpha:.13f] set]; UIRectFill(CGRectMake(r.origin.x + 1, r.origin.y + 1, r.size.width - 2, 1));
		[[UIColor whiteColor] set];
		const float h = [small[i] length] ? 48 : 38, y = r.origin.y + (r.size.height - h) / 2;
		[[NSString stringWithFormat:@"%C", (unichar)"123456789*0#"[i]] drawInRect:CGRectMake(r.origin.x, y, r.size.width, 38) withFont:[UIFont boldSystemFontOfSize:30] lineBreakMode:NSLineBreakByClipping alignment:NSTextAlignmentCenter];
		[Grey(.72f) set];
		[small[i] drawInRect:CGRectMake(r.origin.x, y + 34, r.size.width, 14) withFont:[UIFont boldSystemFontOfSize:i == 10 ? 14 : 11] lineBreakMode:NSLineBreakByClipping alignment:NSTextAlignmentCenter];
	}
}
- (void)give:(NSString *)key { [_target performSelector:_action withObject:key]; }
- (void)held { if (_down == 10) { _down = -1; [self setNeedsDisplay]; [self give:@"+"]; } }
- (void)touchesBegan:(NSSet *)touches withEvent:(UIEvent *)event {
	(void)event;
	const CGPoint p = [[touches anyObject] locationInView:self];
	for (int i = 0; i < 12; i++) if (CGRectContainsPoint([self key:i], p)) _down = i;
	if (_down == 10) [self performSelector:@selector(held) withObject:nil afterDelay:.6];
	[self setNeedsDisplay];
}
- (void)lift:(BOOL)counts {
	[NSObject cancelPreviousPerformRequestsWithTarget:self];
	const int i = _down;
	_down = -1;
	[self setNeedsDisplay];
	if (counts && i >= 0) [self give:[NSString stringWithFormat:@"%C", (unichar)"123456789*0#"[i]]];
}
- (void)touchesEnded:(NSSet *)touches withEvent:(UIEvent *)event { (void)event; (void)touches; [self lift:YES]; }
- (void)touchesCancelled:(NSSet *)touches withEvent:(UIEvent *)event { (void)event; (void)touches; [self lift:NO]; }
@end

/* ---- keypad ---- */
@interface Keypad : UIViewController { UILabel *_number, *_state; NSMutableString *_typed; }
- (void)take:(NSString *)number;
@end
@implementation Keypad
- (id)init {
	if ((self = [super init])) {
		_typed = [[NSMutableString alloc] init];
		self.tabBarItem = [[[UITabBarItem alloc] initWithTitle:T(@"Keypad", @"拨号键盘", @"數字鍵盤", @"キーパッド") image:Sign(SignKeys) tag:0] autorelease];
	}
	return self;
}
- (void)viewDidLoad {
	[super viewDidLoad];
	const float w = self.view.bounds.size.width, h = self.view.bounds.size.height - 49, top = 92, foot = 66;
	self.view.backgroundColor = RGB(0x1b2536);
	_number = Words(self.view, CGRectMake(12, 8, w - 24, 44), 36, NO, [UIColor whiteColor]);
	_state = Words(self.view, CGRectMake(8, 50, w - 16, 16), 12, NO, Grey(.7f));
	Words(self.view, CGRectMake(8, 68, w - 16, 18), 12, YES, RGB(0xffb03a)).text = EMERGENCY;
	[self.view addSubview:[[[Keys alloc] initWithFrame:CGRectMake(0, top, w, h - top - foot) target:self action:@selector(key:)] autorelease]];
	const float third = floorf(w / 3);
	(void)Button(self.view, CGRectMake(third - 40, h - foot + 9, third + 80, 48), T(@"Call", @"呼叫", @"通話", @"発信"), 0x63c95b, 0x1f8a1c, self, @selector(call));
	UIButton *b = Button(self.view, CGRectMake(w - 58, h - foot + 9, 50, 48), nil, 0x5a677c, 0x2a3344, self, @selector(back));
	[b setImage:Sign(SignBack) forState:UIControlStateNormal];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(changed) name:Changed object:nil];
	[self changed];
}
- (void)changed {
	const struct leo_call_state *s = &now.call;
	_state.text = !there ? T(@"Calls are switched off in this system", @"此系统未开启通话功能", @"此系統未開啟通話功能", @"このシステムでは通話が無効です")
		: s->ready == LEO_CALL_NO_MODEM ? T(@"The modem does not answer", @"基带没有回应", @"基頻沒有回應", @"モデムが応答しません")
		: s->ready != LEO_CALL_READY ? T(@"Starting…", @"正在启动…", @"正在啟動…", @"起動中…")
		: !(s->have & LEO_CALL_CAN_ACT) ? T(@"Incoming calls are only shown", @"仅显示来电", @"僅顯示來電", @"着信の表示のみ")
		: s->allowed_seconds ? [NSString stringWithFormat:T(@"One call or message allowed: %u s", @"允许一次通话或信息：%u 秒", @"允許一次通話或訊息：%u 秒", @"通話かメッセージを1回許可：%u 秒"), s->allowed_seconds] : @"";
	_number.text = _typed;
}
- (void)take:(NSString *)number { [_typed setString:number]; [self changed]; }
- (void)key:(NSString *)k { if ([_typed length] < 21 && (![k isEqualToString:@"+"] || ![_typed length])) [_typed appendString:k]; [self changed]; }
- (void)back { if ([_typed length]) [_typed deleteCharactersInRange:NSMakeRange([_typed length] - 1, 1)]; [self changed]; }
- (void)call {
	if (![_typed length]) return;
	if ([_typed rangeOfString:@"*"].length || [_typed rangeOfString:@"#"].length) {
		Tell(nil, T(@"Codes with * and # are not sent to the network by this phone.", @"此电话不会向网络发送带有 * 和 # 的代码。", @"此電話不會向網路傳送帶有 * 和 # 的代碼。", @"この電話は * や # を含むコードをネットワークに送信しません。"));
		return;
	}
	Ask(LEO_PHONE_DIAL, 0, _typed, nil, ^(const struct leo_phone_say *say, NSData *list) {
		(void)list;
		if (say && !say->result) { [_typed setString:@""]; [self changed]; }
		else Tell(T(@"No Call", @"无法呼叫", @"無法通話", @"発信できません"), say ? Refused(say->result) : _state.text);
	});
}
@end

/* ---- a call, over everything ---- */
@interface CallView : UIView { UILabel *_who, *_state; UIButton *_end, *_answer, *_mute, *_keys, *_loud, *_second; Keys *_pad; }
- (void)changed;
@end
@implementation CallView
- (UIButton *)round:(int)i title:(NSString *)t action:(SEL)action {
	const float w = floorf((self.bounds.size.width - 40) / 3);
	UIButton *b = Button(self, CGRectMake(20 + i * w, 190, w, 90), t, 0x39465b, 0x1a2231, self, action);
	[b setBackgroundImage:Plate(0x6fa9f5, 0x1f62cc, 9) forState:UIControlStateSelected];
	b.titleLabel.font = [UIFont boldSystemFontOfSize:15];
	return b;
}
- (id)initWithFrame:(CGRect)r {
	if (!(self = [super initWithFrame:r])) return nil;
	const float w = r.size.width, h = r.size.height;
	self.backgroundColor = RGB(0x141c2a);
	_who = Words(self, CGRectMake(14, 36, w - 28, 44), 34, NO, [UIColor whiteColor]);
	_state = Words(self, CGRectMake(14, 82, w - 28, 24), 18, NO, Grey(.8f));
	_mute = [self round:0 title:T(@"mute", @"静音", @"靜音", @"消音") action:@selector(mute)];
	_keys = [self round:1 title:T(@"keypad", @"拨号键盘", @"數字鍵盤", @"キーパッド") action:@selector(keys)];
	_loud = [self round:2 title:T(@"speaker", @"免提", @"擴音", @"スピーカー") action:@selector(loud)];
	_second = Button(self, CGRectMake(20, 292, w - 40, 44), T(@"Decline the second call", @"拒绝第二个来电", @"拒絕第二個來電", @"2件目の着信を拒否"), 0x5a677c, 0x2a3344, self, @selector(second));
	_pad = [[[Keys alloc] initWithFrame:CGRectMake(20, 116, w - 40, h - 210) target:self action:@selector(tone:)] autorelease];
	_pad.hidden = YES;
	[self addSubview:_pad];
	_end = Button(self, CGRectMake(20, h - 74, w - 40, 54), nil, 0xe5564d, 0xa3130b, self, @selector(end));
	_answer = Button(self, CGRectMake(w / 2 + 6, h - 74, w / 2 - 26, 54), T(@"Answer", @"接听", @"接聽", @"応答"), 0x63c95b, 0x1f8a1c, self, @selector(answer));
	return self;
}
- (void)changed {
	const struct leo_call *c = TheCall();
	if (!c) return;
	const BOOL in = c->state == LEO_CALL_INCOMING, on = c->state == LEO_CALL_ACTIVE, over = c->state == LEO_CALL_ENDED;
	BOOL waits = NO;
	for (int i = 0; i < LEO_CALL_MAX; i++) if (now.call.call[i].state == LEO_CALL_WAITING) waits = YES;
	static NSString *ended[7];
	if (!ended[1]) {
		ended[1] = T(@"call ended", @"通话结束", @"通話結束", @"通話終了"); ended[2] = T(@"busy", @"忙线中", @"忙線中", @"話し中"); ended[3] = T(@"no answer", @"无人接听", @"無人接聽", @"応答なし");
		ended[4] = T(@"call failed", @"呼叫失败", @"通話失敗", @"発信できませんでした"); ended[5] = T(@"missed call", @"未接来电", @"未接來電", @"不在着信"); ended[6] = T(@"the modem is gone", @"基带断开", @"基頻中斷", @"モデムが切断されました"); ended[0] = ended[1];
	}
	_who.text = c->hidden ? T(@"No Caller ID", @"无主叫号码", @"無來電號碼", @"非通知") : Name(Who(c->number));
	NSString *t = in ? T(@"incoming call", @"来电", @"來電", @"着信") : over ? ended[now.call.ended < 7 ? now.call.ended : 0] : on ? [NSString stringWithFormat:@"%02u:%02u", c->seconds / 60, c->seconds % 60]
		: c->state == LEO_CALL_HELD ? T(@"on hold", @"保持中", @"保留中", @"保留中") : T(@"calling…", @"正在呼叫…", @"正在撥號…", @"発信中…");
	if (!in && !over && now.call.voice == LEO_CALL_VOICE_FAILED) t = [t stringByAppendingString:T(@"  – no sound", @"  – 没有声音", @"  – 沒有聲音", @"  – 音声なし")];
	_state.text = t;
	_mute.selected = now.call.muted != 0;
	_loud.selected = now.call.out == LEO_CALL_OUT_SPEAKER;
	_keys.enabled = on;
	if (!on) _pad.hidden = YES;
	_mute.hidden = _keys.hidden = _loud.hidden = in || !_pad.hidden;
	_second.hidden = !waits || !_pad.hidden;
	_answer.hidden = !in;
	_end.enabled = !over;
	CGRect r = _end.frame;
	r.size.width = in ? self.bounds.size.width / 2 - 26 : self.bounds.size.width - 40;
	_end.frame = r;
	[_end setTitle:in ? T(@"Decline", @"拒绝", @"拒絕", @"拒否") : !_pad.hidden ? T(@"Hide Keypad", @"隐藏键盘", @"隱藏鍵盤", @"キーパッドを隠す") : T(@"End", @"结束", @"結束", @"終了") forState:UIControlStateNormal];
}
- (void)mute { Ask(LEO_PHONE_MUTE, !now.call.muted, nil, nil, nil); _mute.selected = !_mute.selected; }
- (void)loud { Ask(LEO_PHONE_OUT, now.call.out == LEO_CALL_OUT_SPEAKER ? LEO_CALL_OUT_EAR : LEO_CALL_OUT_SPEAKER, nil, nil, nil); _loud.selected = !_loud.selected; }
- (void)keys { _pad.hidden = NO; [self changed]; }
- (void)tone:(NSString *)k { if (![k isEqualToString:@"+"]) Ask(LEO_PHONE_TONE, [k characterAtIndex:0], nil, nil, nil); }
- (void)end { if (!_pad.hidden) { _pad.hidden = YES; [self changed]; } else { Ask(LEO_PHONE_HANG, 0, nil, nil, nil); _end.enabled = NO; } }
- (void)second { Ask(LEO_PHONE_HANG_WAITING, 0, nil, nil, nil); }
- (void)answer { Ask(LEO_PHONE_ANSWER, 0, nil, nil, nil); _answer.hidden = YES; }
@end

/* ---- messages: the talks, and one of them ---- */
static const struct leo_phone_message *At(unsigned i) { return (const struct leo_phone_message *)[messages bytes] + i; }
static unsigned Count(void) { return [messages length] / sizeof(struct leo_phone_message); }
static NSString *When(const struct leo_phone_message *m) { return m->year ? [NSString stringWithFormat:@"%u-%02u-%02u %02u:%02u", m->year, m->month, m->day, m->hour, m->minute] : @""; }
static UIImage *Bubble(BOOL ours) {
	static UIImage *made[2];
	if (!made[ours]) made[ours] = [Plate(ours ? 0xc6ee9b : 0xfafafa, ours ? 0x8ed14e : 0xd9dbe2, 15) retain];
	return made[ours];
}
@interface Talk : UIViewController <UITableViewDataSource, UITableViewDelegate, UITextFieldDelegate> { NSString *_who; UITableView *_table; NSMutableArray *_rows; UIView *_bar; UITextField *_to, *_text; }
- (id)initWithWho:(NSString *)who;                                       /* nil = a new message. A number that never wrote is fine too */
@end
@implementation Talk
- (id)initWithWho:(NSString *)who { if ((self = [super init])) { _who = [who copy]; _rows = [[NSMutableArray alloc] init]; self.hidesBottomBarWhenPushed = YES; } return self; }
- (void)dealloc { [[NSNotificationCenter defaultCenter] removeObserver:self]; _table.delegate = nil; _table.dataSource = nil; [_who release]; [_rows release]; [super dealloc]; }
- (UITextField *)field:(CGRect)r hint:(NSString *)hint in:(UIView *)v {
	UITextField *f = [[[UITextField alloc] initWithFrame:r] autorelease];
	f.borderStyle = UITextBorderStyleRoundedRect; f.placeholder = hint; f.delegate = self; f.contentVerticalAlignment = UIControlContentVerticalAlignmentCenter;
	[v addSubview:f];
	return f;
}
- (void)viewDidLoad {
	[super viewDidLoad];
	const float w = self.view.bounds.size.width, h = self.view.bounds.size.height, top = _who ? 0 : 44;
	self.view.backgroundColor = RGB(0xdbe2ed);
	self.title = _who ? Name(_who) : T(@"New Message", @"新信息", @"新訊息", @"新規メッセージ");
	_table = [[[UITableView alloc] initWithFrame:CGRectMake(0, top, w, h - 44 - top) style:UITableViewStylePlain] autorelease];
	_table.autoresizingMask = UIViewAutoresizingFlexibleHeight; _table.backgroundColor = [UIColor clearColor]; _table.separatorStyle = UITableViewCellSeparatorStyleNone; _table.dataSource = self; _table.delegate = self;
	[self.view addSubview:_table];
	if (!_who) { _to = [self field:CGRectMake(6, 6, w - 12, 32) hint:T(@"To: phone number", @"收件人：电话号码", @"收件人：電話號碼", @"宛先：電話番号") in:self.view]; _to.keyboardType = UIKeyboardTypePhonePad; }
	_bar = [[[UIView alloc] initWithFrame:CGRectMake(0, h - 44, w, 44)] autorelease];
	_bar.autoresizingMask = UIViewAutoresizingFlexibleTopMargin; _bar.backgroundColor = RGB(0xb8c0cd);
	[self.view addSubview:_bar];
	_text = [self field:CGRectMake(6, 6, w - 90, 32) hint:T(@"Text Message", @"短信", @"簡訊", @"SMS") in:_bar];
	(void)Button(_bar, CGRectMake(w - 78, 6, 72, 32), T(@"Send", @"发送", @"傳送", @"送信"), 0x6fa9f5, 0x1f62cc, self, @selector(send));
	NSNotificationCenter *n = [NSNotificationCenter defaultCenter];
	[n addObserver:self selector:@selector(fill) name:NewList object:nil];
	[n addObserver:self selector:@selector(keyboard:) name:UIKeyboardWillChangeFrameNotification object:nil];
	[self fill];
}
- (void)keyboard:(NSNotification *)n {
	const CGRect k = [self.view convertRect:[[[n userInfo] objectForKey:UIKeyboardFrameEndUserInfoKey] CGRectValue] fromView:nil];
	const float w = self.view.bounds.size.width, bottom = MIN(self.view.bounds.size.height, k.origin.y), top = _who ? 0 : 44;
	_bar.frame = CGRectMake(0, bottom - 44, w, 44);
	_table.frame = CGRectMake(0, top, w, bottom - 44 - top);
	[self toEnd];
}
- (void)toEnd { if ([_rows count]) [_table scrollToRowAtIndexPath:[NSIndexPath indexPathForRow:[_rows count] - 1 inSection:0] atScrollPosition:UITableViewScrollPositionBottom animated:NO]; }
- (void)fill {
	const NSUInteger before = [_rows count];
	[_rows removeAllObjects];
	for (unsigned i = 0; _who && i < Count(); i++) if ([Who(At(i)->who) isEqualToString:_who]) {
		[_rows addObject:[NSNumber numberWithUnsignedInt:i]];
		if (At(i)->is_new) Ask(LEO_PHONE_SEEN, At(i)->id, nil, nil, nil);
	}
	[_table reloadData];
	if (before != [_rows count]) [self toEnd];
}
- (const struct leo_phone_message *)row:(NSInteger)r { return At([[_rows objectAtIndex:r] unsignedIntValue]); }
- (NSString *)below:(const struct leo_phone_message *)m {
	if (!m->from_us) return m->cut ? [When(m) stringByAppendingString:T(@"  – a part is missing", @"  – 缺少一部分", @"  – 缺少一部分", @"  – 一部が届いていません")] : When(m);
	switch (m->sent) {
	case LEO_SMS_SEND_NOW: return T(@"Sending…", @"正在发送…", @"正在傳送…", @"送信中…");
	case LEO_SMS_SEND_DONE: return T(@"Sent", @"已发送", @"已傳送", @"送信済み");
	case LEO_SMS_SEND_PARTLY: return T(@"Only a part was sent", @"只发送了一部分", @"只傳送了一部分", @"一部だけ送信されました");
	case LEO_SMS_SEND_UNSURE: return T(@"Not known whether it was sent", @"不确定是否已发送", @"不確定是否已傳送", @"送信できたか不明");
	default: return T(@"Not sent", @"未发送", @"未傳送", @"未送信"); }
}
static CGSize Room(NSString *t, float width) { return [t sizeWithFont:[UIFont systemFontOfSize:16] constrainedToSize:CGSizeMake(width * .7f, 4000) lineBreakMode:NSLineBreakByWordWrapping]; }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { (void)t; (void)s; return [_rows count]; }
- (CGFloat)tableView:(UITableView *)t heightForRowAtIndexPath:(NSIndexPath *)p { return MAX(32, Room([NSString stringWithUTF8String:[self row:p.row]->text], t.bounds.size.width).height + 14) + 24; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)p {
	UITableViewCell *cell = [t dequeueReusableCellWithIdentifier:@"b"];
	if (!cell) {
		cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"b"] autorelease];
		cell.selectionStyle = UITableViewCellSelectionStyleNone;
		UIImageView *i = [[[UIImageView alloc] init] autorelease]; i.tag = 1; [cell.contentView addSubview:i];
		UILabel *l = Words(cell.contentView, CGRectZero, 16, NO, [UIColor blackColor]); l.tag = 2; l.numberOfLines = 0; l.adjustsFontSizeToFitWidth = NO; l.textAlignment = NSTextAlignmentLeft;
		Words(cell.contentView, CGRectZero, 11, NO, Grey(.4f)).tag = 3;
	}
	const struct leo_phone_message *m = [self row:p.row];
	NSString *text = [NSString stringWithUTF8String:m->text];
	const float w = t.bounds.size.width;
	const CGSize s = Room(text, w);
	const CGRect r = CGRectMake(m->from_us ? w - s.width - 34 : 8, 4, s.width + 26, MAX(32, s.height + 14));
	UIImageView *b = (UIImageView *)[cell.contentView viewWithTag:1]; b.image = Bubble(m->from_us != 0); b.frame = r;
	UILabel *l = (UILabel *)[cell.contentView viewWithTag:2]; l.text = text; l.frame = CGRectMake(r.origin.x + 13, r.origin.y + (r.size.height - s.height) / 2, s.width, s.height);
	l = (UILabel *)[cell.contentView viewWithTag:3]; l.text = [self below:m]; l.textAlignment = m->from_us ? NSTextAlignmentRight : NSTextAlignmentLeft; l.frame = CGRectMake(14, CGRectGetMaxY(r) + 1, w - 28, 14);
	return cell;
}
- (BOOL)tableView:(UITableView *)t canEditRowAtIndexPath:(NSIndexPath *)p { (void)t; (void)p; return YES; }
- (void)tableView:(UITableView *)t commitEditingStyle:(UITableViewCellEditingStyle)style forRowAtIndexPath:(NSIndexPath *)p {
	(void)t;
	if (style == UITableViewCellEditingStyleDelete) Ask(LEO_PHONE_DELETE, [self row:p.row]->id, nil, nil, ^(const struct leo_phone_say *say, NSData *list) { (void)list; if (!say || say->result) Tell(nil, T(@"It could not be deleted.", @"无法删除。", @"無法刪除。", @"削除できませんでした。")); });
}
- (void)send {
	NSString *to = _who ? _who : [[_to.text componentsSeparatedByCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@" -()"]] componentsJoinedByString:@""];
	Ask(LEO_PHONE_SEND, 0, to ? to : @"", _text.text ? _text.text : @"", ^(const struct leo_phone_say *say, NSData *list) {
		(void)list;
		if (!say || say->result) { Tell(T(@"Not Sent", @"未发送", @"未傳送", @"未送信"), Refused(say ? say->result : LEO_PHONE_REFUSED)); return; }
		_text.text = @"";
		if (!_who) { _who = [to copy]; self.title = Name(_who); [_to removeFromSuperview]; _to = nil; [self.view endEditing:YES]; }
	});
}
- (BOOL)textFieldShouldReturn:(UITextField *)f { [f resignFirstResponder]; return YES; }
@end

@interface Talks : UITableViewController { NSMutableArray *_last; }
@end
@implementation Talks
- (id)init {
	if ((self = [super initWithStyle:UITableViewStylePlain])) {
		self.title = T(@"Messages", @"信息", @"訊息", @"メッセージ");
		self.tabBarItem = [[[UITabBarItem alloc] initWithTitle:self.title image:Sign(SignBubble) tag:1] autorelease];
		_last = [[NSMutableArray alloc] init];
	}
	return self;
}
- (void)viewDidLoad {
	[super viewDidLoad];
	self.tableView.rowHeight = 62;
	self.navigationItem.rightBarButtonItem = [[[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemCompose target:self action:@selector(compose)] autorelease];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(fill) name:NewList object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(fill) name:NewNames object:nil];
	[self fill];
}
- (void)compose { [self.navigationController pushViewController:[[[Talk alloc] initWithWho:nil] autorelease] animated:YES]; }
- (void)fill {
	NSMutableSet *seen = [NSMutableSet set];
	[_last removeAllObjects];
	for (unsigned i = Count(); i--;) { NSString *w = Who(At(i)->who); if (![seen containsObject:w]) { [seen addObject:w]; [_last addObject:[NSNumber numberWithUnsignedInt:i]]; } }
	const BOOL full = now.call.sms_total && now.call.sms_used >= now.call.sms_total;
	self.navigationItem.prompt = full ? T(@"The SIM is full: delete messages to receive new ones", @"SIM 卡已满：请删除信息才能接收新信息", @"SIM 卡已滿：請刪除訊息才能接收新訊息", @"SIMがいっぱいです。受信するには削除してください") : nil;
	[self.tableView reloadData];
}
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { (void)t; (void)s; return [_last count] ? [_last count] : 3; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)p {
	UITableViewCell *cell = [t dequeueReusableCellWithIdentifier:@"t"];
	if (!cell) cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"t"] autorelease];
	const BOOL none = ![_last count];
	cell.textLabel.textAlignment = none ? NSTextAlignmentCenter : NSTextAlignmentLeft;
	cell.textLabel.textColor = none ? [UIColor grayColor] : [UIColor blackColor];
	cell.accessoryType = none ? UITableViewCellAccessoryNone : UITableViewCellAccessoryDisclosureIndicator;
	cell.selectionStyle = none ? UITableViewCellSelectionStyleNone : UITableViewCellSelectionStyleBlue;
	if (none) { cell.textLabel.text = p.row == 2 ? T(@"No Messages", @"无信息", @"沒有訊息", @"メッセージなし") : nil; cell.detailTextLabel.text = nil; return cell; }
	const struct leo_phone_message *m = At([[_last objectAtIndex:p.row] unsignedIntValue]);
	cell.textLabel.text = m->is_new ? [@"● " stringByAppendingString:Name(Who(m->who))] : Name(Who(m->who));
	cell.detailTextLabel.text = [NSString stringWithUTF8String:m->text];
	return cell;
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)p {
	[t deselectRowAtIndexPath:p animated:YES];
	if ([_last count]) [self.navigationController pushViewController:[[[Talk alloc] initWithWho:Who(At([[_last objectAtIndex:p.row] unsignedIntValue])->who)] autorelease] animated:YES];
}
@end

/* ---- a number that was touched: it never dials by itself, the green button does ---- */
static Keypad *keypad;
@interface Chooser : NSObject <UIActionSheetDelegate> { NSString *_number; }
@end
@implementation Chooser
- (void)actionSheet:(UIActionSheet *)s clickedButtonAtIndex:(NSInteger)i {
	UITabBarController *tabs = keypad.tabBarController;
	if (i == s.firstOtherButtonIndex) { (void)keypad.view; [keypad take:_number]; tabs.selectedIndex = 2; }
	else if (i == s.firstOtherButtonIndex + 1) {
		UINavigationController *n = [tabs.viewControllers objectAtIndex:3];
		tabs.selectedIndex = 3;
		[n popToRootViewControllerAnimated:NO];
		[n pushViewController:[[[Talk alloc] initWithWho:_number] autorelease] animated:NO];
	}
}
- (void)offer:(NSString *)number {
	NSMutableString *clean = [NSMutableString string];               /* as it is dialled: no spaces and brackets */
	for (NSUInteger i = 0; i < [number length]; i++) { const unichar c = [number characterAtIndex:i]; if ((c >= '0' && c <= '9') || c == '*' || c == '#' || (c == '+' && ![clean length])) [clean appendFormat:@"%C", c]; }
	if (![clean length] || [clean length] > 21) return;
	[_number release];
	_number = [clean copy];
	UIActionSheet *s = [[[UIActionSheet alloc] initWithTitle:Name(_number) delegate:self cancelButtonTitle:T(@"Cancel", @"取消", @"取消", @"キャンセル") destructiveButtonTitle:nil
	                                       otherButtonTitles:T(@"Put into the Keypad", @"填入拨号键盘", @"填入數字鍵盤", @"キーパッドに入力"), T(@"Send Message", @"发送信息", @"傳送訊息", @"メッセージを送信"), nil] autorelease];
	[s showFromTabBar:keypad.tabBarController.tabBar];
}
@end
static void Offer(NSString *number) { static Chooser *one; if (!one) one = [[Chooser alloc] init]; [one offer:number]; }

/* ---- recents ---- */
static const struct leo_phone_recent *Recent(NSInteger row) {             /* the newest first */
	const NSInteger n = [recents length] / sizeof(struct leo_phone_recent);
	return row < n ? (const struct leo_phone_recent *)[recents bytes] + (n - 1 - row) : NULL;
}
@interface Recents : UITableViewController <UIActionSheetDelegate>
@end
@implementation Recents
- (id)init {
	if ((self = [super initWithStyle:UITableViewStylePlain])) self.tabBarItem = [[[UITabBarItem alloc] initWithTabBarSystemItem:UITabBarSystemItemRecents tag:0] autorelease];
	return self;
}
- (void)viewDidLoad {
	[super viewDidLoad];
	self.navigationItem.title = T(@"Recents", @"最近通话", @"通話記錄", @"履歴");
	self.tableView.rowHeight = 54;
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(fill) name:NewRecents object:nil];
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(fill) name:NewNames object:nil];
	[self fill];
}
- (void)fill {
	self.navigationItem.rightBarButtonItem = Recent(0) ? [[[UIBarButtonItem alloc] initWithTitle:T(@"Clear", @"清除", @"清除", @"消去") style:UIBarButtonItemStyleBordered target:self action:@selector(clear)] autorelease] : nil;
	[self.tableView reloadData];
}
- (void)clear {
	[[[[UIActionSheet alloc] initWithTitle:nil delegate:self cancelButtonTitle:T(@"Cancel", @"取消", @"取消", @"キャンセル") destructiveButtonTitle:T(@"Clear All Recents", @"清除所有最近通话", @"清除所有通話記錄", @"すべての履歴を消去") otherButtonTitles:nil] autorelease] showFromTabBar:self.tabBarController.tabBar];
}
- (void)actionSheet:(UIActionSheet *)s clickedButtonAtIndex:(NSInteger)i { if (i == s.destructiveButtonIndex) Ask(LEO_PHONE_FORGET, 0, nil, nil, nil); }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { (void)t; (void)s; return Recent(0) ? (NSInteger)([recents length] / sizeof(struct leo_phone_recent)) : 3; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)p {
	UITableViewCell *cell = [t dequeueReusableCellWithIdentifier:@"r"];
	if (!cell) {
		cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleSubtitle reuseIdentifier:@"r"] autorelease];
		UILabel *l = [[[UILabel alloc] initWithFrame:CGRectMake(0, 0, 90, 20)] autorelease];
		l.font = [UIFont systemFontOfSize:14]; l.textColor = RGB(0x3869b5); l.highlightedTextColor = [UIColor whiteColor]; l.textAlignment = NSTextAlignmentRight; l.backgroundColor = [UIColor clearColor];
		cell.accessoryView = l;
	}
	const struct leo_phone_recent *r = Recent(p.row);
	UILabel *when = (UILabel *)cell.accessoryView;
	cell.textLabel.textAlignment = r ? NSTextAlignmentLeft : NSTextAlignmentCenter;
	cell.selectionStyle = r && r->who[0] ? UITableViewCellSelectionStyleBlue : UITableViewCellSelectionStyleNone;
	when.hidden = !r;
	if (!r) { cell.textLabel.textColor = [UIColor grayColor]; cell.textLabel.text = p.row == 2 ? T(@"No Recents", @"无最近通话", @"沒有通話記錄", @"履歴なし") : nil; cell.detailTextLabel.text = nil; return cell; }
	cell.textLabel.textColor = r->kind == LEO_PHONE_MISSED ? RGB(0xc4100c) : [UIColor blackColor];
	cell.textLabel.text = r->hidden ? T(@"No Caller ID", @"无主叫号码", @"無來電號碼", @"非通知") : Name(Who(r->who));
	NSString *kind = r->kind == LEO_PHONE_OUTGOING ? T(@"outgoing", @"呼出", @"撥出", @"発信") : r->kind == LEO_PHONE_MISSED ? T(@"missed", @"未接", @"未接", @"不在着信") : r->kind == LEO_PHONE_DECLINED ? T(@"declined", @"已拒绝", @"已拒絕", @"拒否") : T(@"incoming", @"呼入", @"來電", @"着信");
	cell.detailTextLabel.text = r->seconds ? [NSString stringWithFormat:@"%@, %u:%02u", kind, r->seconds / 60, r->seconds % 60] : kind;
	static NSDateFormatter *clock, *day;
	if (!clock) { clock = [[NSDateFormatter alloc] init]; clock.timeStyle = NSDateFormatterShortStyle; clock.dateStyle = NSDateFormatterNoStyle; day = [[NSDateFormatter alloc] init]; day.dateStyle = NSDateFormatterShortStyle; }
	NSDate *date = [NSDate dateWithTimeIntervalSince1970:(NSTimeInterval)r->time];
	when.text = [[day stringFromDate:date] isEqualToString:[day stringFromDate:[NSDate date]]] ? [clock stringFromDate:date] : [day stringFromDate:date];
	return cell;
}
- (BOOL)tableView:(UITableView *)t canEditRowAtIndexPath:(NSIndexPath *)p { (void)t; return Recent(p.row) != NULL; }
- (void)tableView:(UITableView *)t commitEditingStyle:(UITableViewCellEditingStyle)style forRowAtIndexPath:(NSIndexPath *)p { (void)t; if (style == UITableViewCellEditingStyleDelete && Recent(p.row)) Ask(LEO_PHONE_FORGET, Recent(p.row)->id, nil, nil, nil); }
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)p { [t deselectRowAtIndexPath:p animated:YES]; if (Recent(p.row) && Recent(p.row)->who[0]) Offer(Who(Recent(p.row)->who)); }
@end

/* ---- contacts ---- */
@interface Contacts : UITableViewController <UISearchBarDelegate, ABPersonViewControllerDelegate> { NSMutableArray *_sections; UISearchBar *_search; }
@end
@implementation Contacts
- (id)init {
	if ((self = [super initWithStyle:UITableViewStylePlain])) { self.tabBarItem = [[[UITabBarItem alloc] initWithTabBarSystemItem:UITabBarSystemItemContacts tag:1] autorelease]; _sections = [[NSMutableArray alloc] init]; }
	return self;
}
- (void)viewDidLoad {
	[super viewDidLoad];
	self.navigationItem.title = T(@"Contacts", @"通讯录", @"聯絡資訊", @"連絡先");
	_search = [[[UISearchBar alloc] initWithFrame:CGRectMake(0, 0, self.view.bounds.size.width, 44)] autorelease];
	_search.delegate = self;
	self.tableView.tableHeaderView = _search;
	[[NSNotificationCenter defaultCenter] addObserver:self selector:@selector(fill) name:NewNames object:nil];
	[self fill];
}
- (void)viewDidAppear:(BOOL)animated { [super viewDidAppear:animated]; OpenBook(YES); [self fill]; }
- (void)fill {
	UILocalizedIndexedCollation *order = [UILocalizedIndexedCollation currentCollation];
	const NSInteger n = [[order sectionTitles] count];
	[_sections removeAllObjects];
	for (NSInteger i = 0; i < n; i++) [_sections addObject:[NSMutableArray array]];
	for (id one in people) {
		NSString *name = FullName((ABRecordRef)one);
		if ([_search.text length] && [name rangeOfString:_search.text options:NSCaseInsensitiveSearch | NSDiacriticInsensitiveSearch].location == NSNotFound) continue;
		NSString *family = ABPersonGetSortOrdering() == kABPersonSortByLastName ? [(NSString *)ABRecordCopyValue((ABRecordRef)one, kABPersonLastNameProperty) autorelease] : nil;
		[[_sections objectAtIndex:[order sectionForObject:[family length] ? family : name collationStringSelector:@selector(description)]] addObject:one];
	}
	[self.tableView reloadData];
}
- (void)searchBar:(UISearchBar *)b textDidChange:(NSString *)t { (void)b; (void)t; [self fill]; }
- (void)searchBarSearchButtonClicked:(UISearchBar *)b { [b resignFirstResponder]; }
- (void)scrollViewWillBeginDragging:(UIScrollView *)v { (void)v; [_search resignFirstResponder]; }
- (NSInteger)numberOfSectionsInTableView:(UITableView *)t { (void)t; return [people count] ? (NSInteger)[_sections count] : 1; }
- (NSInteger)tableView:(UITableView *)t numberOfRowsInSection:(NSInteger)s { (void)t; return [people count] ? (NSInteger)[[_sections objectAtIndex:s] count] : 3; }
- (NSString *)tableView:(UITableView *)t titleForHeaderInSection:(NSInteger)s { (void)t; return [people count] && [[_sections objectAtIndex:s] count] ? [[[UILocalizedIndexedCollation currentCollation] sectionTitles] objectAtIndex:s] : nil; }
- (NSArray *)sectionIndexTitlesForTableView:(UITableView *)t { (void)t; return [people count] > 20 ? [[UILocalizedIndexedCollation currentCollation] sectionIndexTitles] : nil; }
- (NSInteger)tableView:(UITableView *)t sectionForSectionIndexTitle:(NSString *)title atIndex:(NSInteger)i { (void)t; (void)title; return [[UILocalizedIndexedCollation currentCollation] sectionForSectionIndexTitleAtIndex:i]; }
- (UITableViewCell *)tableView:(UITableView *)t cellForRowAtIndexPath:(NSIndexPath *)p {
	UITableViewCell *cell = [t dequeueReusableCellWithIdentifier:@"c"];
	if (!cell) cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"c"] autorelease];
	const BOOL none = ![people count];
	const ABAuthorizationStatus s = ABAddressBookGetAuthorizationStatus();
	cell.textLabel.textAlignment = none ? NSTextAlignmentCenter : NSTextAlignmentLeft;
	cell.textLabel.textColor = none ? [UIColor grayColor] : [UIColor blackColor];
	cell.textLabel.font = [UIFont boldSystemFontOfSize:none ? 14 : 20];
	cell.textLabel.numberOfLines = none ? 2 : 1;
	cell.selectionStyle = none ? UITableViewCellSelectionStyleNone : UITableViewCellSelectionStyleBlue;
	cell.textLabel.text = !none ? FullName((ABRecordRef)[[_sections objectAtIndex:p.section] objectAtIndex:p.row]) : p.row != 2 ? nil
		: s == kABAuthorizationStatusDenied || s == kABAuthorizationStatusRestricted ? T(@"Phone may not see your contacts. Settings > Privacy > Contacts", @"“电话”无权查看通讯录。设置 > 隐私 > 通讯录", @"「電話」無權檢視聯絡資訊。設定 > 隱私權 > 聯絡資訊", @"“電話”は連絡先を参照できません。設定 > プライバシー > 連絡先")
		: T(@"No Contacts", @"无联系人", @"沒有聯絡資訊", @"連絡先なし");
	return cell;
}
- (void)tableView:(UITableView *)t didSelectRowAtIndexPath:(NSIndexPath *)p {
	[t deselectRowAtIndexPath:p animated:YES];
	if (![people count]) return;
	ABPersonViewController *v = [[[ABPersonViewController alloc] init] autorelease];
	v.addressBook = book;
	v.displayedPerson = (ABRecordRef)[[_sections objectAtIndex:p.section] objectAtIndex:p.row];
	v.displayedProperties = [NSArray arrayWithObject:[NSNumber numberWithInt:kABPersonPhoneProperty]];
	v.allowsEditing = NO;
	v.allowsActions = NO;                                         /* else it offers FaceTime and Apple's Messages */
	v.personViewDelegate = self;
	[self.navigationController pushViewController:v animated:YES];
}
- (BOOL)personViewController:(ABPersonViewController *)v shouldPerformDefaultActionForPerson:(ABRecordRef)one property:(ABPropertyID)property identifier:(ABMultiValueIdentifier)which {
	(void)v;
	if (property != kABPersonPhoneProperty) return NO;
	ABMultiValueRef all = ABRecordCopyValue(one, property);
	const CFIndex i = all ? ABMultiValueGetIndexForIdentifier(all, which) : -1;
	if (i >= 0) Offer([(NSString *)ABMultiValueCopyValueAtIndex(all, i) autorelease]);
	if (all) CFRelease(all);
	return NO;
}
@end

/* ---- the app ---- */
@interface PhoneDelegate : UIResponder <UIApplicationDelegate> { UIWindow *_window; CallView *_call; NSTimer *_timer; BOOL _asking; unsigned _seen, _seenRecents; }
@end
@implementation PhoneDelegate
- (void)look {
	if (_asking) return;
	_asking = YES;
	Ask(LEO_PHONE_LOOK, 0, nil, nil, ^(const struct leo_phone_say *say, NSData *none) {
		(void)none;
		_asking = NO;
		there = say != NULL;
		if (say) now = *say; else memset(&now, 0, sizeof now);
		[self show];
		if (say && say->recents_change != _seenRecents) {
			const unsigned newer = say->recents_change;
			Ask(LEO_PHONE_RECENTS, 0, nil, nil, ^(const struct leo_phone_say *s, NSData *list) {
				if (!s || !list) return;
				_seenRecents = newer;
				[recents release];
				recents = [list retain];
				[[NSNotificationCenter defaultCenter] postNotificationName:NewRecents object:nil];
			});
		}
		if (!say || say->change == _seen) return;
		const unsigned change = say->change;
		Ask(LEO_PHONE_LIST, 0, nil, nil, ^(const struct leo_phone_say *s, NSData *list) {
			if (!s || !list) return;
			_seen = change;                                  /* a newer one is found by the next look */
			[messages release];
			messages = [list retain];
			[[NSNotificationCenter defaultCenter] postNotificationName:NewList object:nil];
		});
	});
}
- (void)show {
	const struct leo_call *c = TheCall();
	if (c && !_call) {
		[_window endEditing:YES];
		_call = [[CallView alloc] initWithFrame:[UIScreen mainScreen].applicationFrame];
		[_window addSubview:_call];
	} else if (!c && _call) { [_call removeFromSuperview]; [_call release]; _call = nil; }
	[_call changed];
	/* the screen goes dark at the ear; not with the loudspeaker, not while it rings */
	[UIDevice currentDevice].proximityMonitoringEnabled = c && c->state >= LEO_CALL_DIALLING && c->state <= LEO_CALL_HELD && now.call.out == LEO_CALL_OUT_EAR;
	[[NSNotificationCenter defaultCenter] postNotificationName:Changed object:nil];
}
- (void)applicationDidBecomeActive:(UIApplication *)a { (void)a; [self look]; if (!_timer) _timer = [NSTimer scheduledTimerWithTimeInterval:.5 target:self selector:@selector(look) userInfo:nil repeats:YES]; }
- (void)applicationDidEnterBackground:(UIApplication *)a { (void)a; [_timer invalidate]; _timer = nil; [UIDevice currentDevice].proximityMonitoringEnabled = NO; }
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
	(void)options;
	FindLanguage();
	line = dispatch_queue_create("org.htcleo.phone", NULL);
	application.statusBarStyle = UIStatusBarStyleBlackOpaque;
	_window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];
	UINavigationController *n = [[[UINavigationController alloc] initWithRootViewController:[[[Talks alloc] init] autorelease]] autorelease];
	UITabBarController *tabs = [[[UITabBarController alloc] init] autorelease];
	UINavigationController *r = [[[UINavigationController alloc] initWithRootViewController:[[[Recents alloc] init] autorelease]] autorelease];
	UINavigationController *c = [[[UINavigationController alloc] initWithRootViewController:[[[Contacts alloc] init] autorelease]] autorelease];
	keypad = [[Keypad alloc] init];
	tabs.viewControllers = [NSArray arrayWithObjects:r, c, keypad, n, nil];
	tabs.selectedIndex = 2;
	OpenBook(NO);
	_window.rootViewController = tabs;
	[_window makeKeyAndVisible];
	return YES;
}
- (UIWindow *)window { return _window; }
- (void)setWindow:(UIWindow *)window { (void)window; }
@end

int main(int argc, char **argv) {
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	int r = UIApplicationMain(argc, argv, nil, @"PhoneDelegate");
	[pool release];
	return r;
}
