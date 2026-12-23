#import "HD2WiFiPasswordController.h"
#import "hd2wifi.h"

static BOOL HD2AllHex(NSString *text) {
	for (unsigned i = 0; i < [text length]; i++) {
		unichar c = [text characterAtIndex:i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return NO;
	}
	return YES;
}

@implementation HD2WiFiPasswordController
- (id)initWithNetworkName:(NSString *)name security:(int)security
                   target:(id)target join:(SEL)join cancel:(SEL)cancel {
	if ((self = [super initWithNibName:nil bundle:nil])) {
		_ssidName = [name copy];
		_security = security;
		_target = target;
		_joinAction = join;
		_cancelAction = cancel;
		self.title = @"Enter Password";
		self.navigationItem.prompt = [NSString stringWithFormat:@"Enter the password for \u201c%@\u201d", name];
		UIBarButtonItem *cancelItem = [[UIBarButtonItem alloc] initWithTitle:@"Cancel" style:UIBarButtonItemStyleBordered
		                                                              target:self action:@selector(hd2Cancel:)];
		UIBarButtonItem *joinItem = [[UIBarButtonItem alloc] initWithTitle:@"Join" style:UIBarButtonItemStyleDone
		                                                            target:self action:@selector(hd2Join:)];
		joinItem.enabled = NO;
		self.navigationItem.leftBarButtonItem = cancelItem;
		self.navigationItem.rightBarButtonItem = joinItem;
		[cancelItem release];
		[joinItem release];
	}
	return self;
}

- (void)dealloc {
	_tableView.dataSource = nil;
	_tableView.delegate = nil;
	_field.delegate = nil;
	[_field removeTarget:self action:NULL forControlEvents:UIControlEventAllEvents];
	[_tableView release];
	[_field release];
	[_ssidName release];
	[super dealloc];
}

- (void)loadView {
	_tableView = [[UITableView alloc] initWithFrame:[[UIScreen mainScreen] applicationFrame] style:UITableViewStyleGrouped];
	_tableView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	_tableView.dataSource = (id)self;
	_tableView.delegate = (id)self;
	_field = [[UITextField alloc] initWithFrame:CGRectZero];
	_field.secureTextEntry = YES;
	_field.autocorrectionType = UITextAutocorrectionTypeNo;
	_field.autocapitalizationType = UITextAutocapitalizationTypeNone;
	_field.returnKeyType = UIReturnKeyJoin;
	_field.enablesReturnKeyAutomatically = YES;
	_field.contentVerticalAlignment = UIControlContentVerticalAlignmentCenter;
	_field.font = [UIFont systemFontOfSize:17];
	_field.textColor = [UIColor colorWithRed:0.22f green:0.33f blue:0.53f alpha:1];
	_field.delegate = (id)self;
	[_field addTarget:self action:@selector(hd2TextChanged:) forControlEvents:UIControlEventEditingChanged];
	self.view = _tableView;
}

- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	[_field becomeFirstResponder];
}

- (BOOL)shouldAutorotateToInterfaceOrientation:(UIInterfaceOrientation)orientation {
	return orientation == UIInterfaceOrientationPortrait;
}

- (BOOL)hd2Acceptable {
	unsigned n = [_field.text length];
	if (_security == HD2WIFI_SEC_WEP)
		return n == 5 || n == 13 || ((n == 10 || n == 26) && HD2AllHex(_field.text));
	return (n >= 8 && n <= 63) || (n == 64 && HD2AllHex(_field.text));
}

- (void)hd2TextChanged:(id)sender {
	(void)sender;
	self.navigationItem.rightBarButtonItem.enabled = [self hd2Acceptable];
}

- (void)hd2Cancel:(id)sender {
	(void)sender;
	[_field resignFirstResponder];
	[_target performSelector:_cancelAction];
}

- (void)hd2Join:(id)sender {
	(void)sender;
	if (![self hd2Acceptable]) return;
	NSString *password = [[_field.text copy] autorelease];
	[_field resignFirstResponder];
	[_target performSelector:_joinAction withObject:password];
}

- (BOOL)textFieldShouldReturn:(UITextField *)textField {
	(void)textField;
	if (![self hd2Acceptable]) return NO;
	[self hd2Join:nil];
	return YES;
}

- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView { (void)tableView; return 1; }
- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section { (void)tableView; (void)section; return 1; }

- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)indexPath {
	(void)indexPath;
	UITableViewCell *cell = [tableView dequeueReusableCellWithIdentifier:@"hd2Password"];
	if (!cell) {
		cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:@"hd2Password"] autorelease];
		cell.selectionStyle = UITableViewCellSelectionStyleNone;
		cell.textLabel.text = @"Password";
	}
	/* label on the left, field takes the rest of the row (as Apple's sheet) */
	float left = 110, width = cell.contentView.bounds.size.width;
	_field.frame = CGRectMake(left, 0, width - left - 10, cell.contentView.bounds.size.height);
	_field.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	if ([_field superview] != cell.contentView) [cell.contentView addSubview:_field];
	return cell;
}
@end
