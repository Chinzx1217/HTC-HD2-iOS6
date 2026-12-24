#import "HD2WiFiPasswordController.h"
#import "HD2WiFiViews.h"
#import "hd2wifi.h"

static BOOL HD2AllHex(NSString *text) {
	for (unsigned i = 0; i < [text length]; i++) {
		unichar c = [text characterAtIndex:i];
		if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return NO;
	}
	return YES;
}

static UITextField *HD2Field(id owner, NSString *placeholder) {
	UITextField *field = [[UITextField alloc] initWithFrame:CGRectZero];
	field.autocorrectionType = UITextAutocorrectionTypeNo;
	field.autocapitalizationType = UITextAutocapitalizationTypeNone;
	field.returnKeyType = UIReturnKeyJoin;
	field.enablesReturnKeyAutomatically = YES;
	field.contentVerticalAlignment = UIControlContentVerticalAlignmentCenter;
	field.font = [UIFont systemFontOfSize:17];
	field.textColor = [UIColor colorWithRed:0.22f green:0.33f blue:0.53f alpha:1];
	field.placeholder = placeholder;
	field.delegate = owner;
	[field addTarget:owner action:@selector(hd2TextChanged:) forControlEvents:UIControlEventEditingChanged];
	return field;
}

/* The pushed "Security" list: only what the driver can join. */
@interface HD2WiFiSecurityController : UITableViewController {
@public
	int *_choice;                     /* in the sheet below, which outlives this list */
}
@end
@implementation HD2WiFiSecurityController
- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView { (void)tableView; return 1; }
- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section { (void)tableView; (void)section; return 2; }
- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)indexPath {
	(void)tableView;
	UITableViewCell *cell = [[[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault reuseIdentifier:nil] autorelease];
	BOOL secure = indexPath.row != 0;
	cell.textLabel.text = secure ? HD2WiFiText(@"Other Network", @"WPA2", @"WPA2") : HD2WiFiText(@"Other Network", @"None", @"None");
	if (secure == (*_choice != HD2WIFI_SEC_OPEN)) cell.accessoryType = UITableViewCellAccessoryCheckmark;
	return cell;
}
- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)indexPath {
	*_choice = indexPath.row ? HD2WIFI_SEC_WPA2_PSK : HD2WIFI_SEC_OPEN;
	[tableView reloadData];
}
@end

@implementation HD2WiFiPasswordController
- (NSString *)hd2NetworkName { return _ssidName ? _ssidName : _nameField.text; }
- (int)hd2Security { return _security; }
- (NSString *)hd2Password { return [[_field.text copy] autorelease]; }

- (id)initWithNetworkName:(NSString *)name security:(int)security
                   target:(id)target join:(SEL)join cancel:(SEL)cancel {
	if ((self = [super initWithNibName:nil bundle:nil])) {
		_ssidName = [name copy];
		_security = security;
		_target = target;
		_joinAction = join;
		_cancelAction = cancel;
		self.title = name ? HD2WiFiText(@"Other Network", @"SECURITY_TITLE", @"Enter Password")
		                  : HD2WiFiText(@"Other Network", @"Other Network", @"Other Network");
		self.navigationItem.prompt = name ? [NSString stringWithFormat:HD2WiFiText(@"Networks", @"SECURITY_PROMPT", @"Enter the password for \u201c%@\u201d"), name]
		                                  : HD2WiFiText(@"Networks", @"OTHER_PROMPT", @"Enter network information");
		UIBarButtonItem *cancelItem = [[UIBarButtonItem alloc] initWithTitle:HD2WiFiText(@"Networks", @"SECURITY_CANCEL", @"Cancel") style:UIBarButtonItemStyleBordered
		                                                              target:self action:@selector(hd2Cancel:)];
		UIBarButtonItem *joinItem = [[UIBarButtonItem alloc] initWithTitle:HD2WiFiText(@"Networks", @"SECURITY_OK", @"Join") style:UIBarButtonItemStyleDone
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
	_nameField.delegate = nil;
	[_nameField removeTarget:self action:NULL forControlEvents:UIControlEventAllEvents];
	[_tableView release];
	[_field release];
	[_nameField release];
	[_ssidName release];
	[super dealloc];
}

- (void)loadView {
	_tableView = [[UITableView alloc] initWithFrame:[[UIScreen mainScreen] applicationFrame] style:UITableViewStyleGrouped];
	_tableView.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	_tableView.dataSource = (id)self;
	_tableView.delegate = (id)self;
	_field = HD2Field(self, nil);
	_field.secureTextEntry = YES;
	if (!_ssidName) _nameField = HD2Field(self, HD2WiFiText(@"Other Network", @"Network Name", @"Network Name"));
	self.view = _tableView;
}

- (void)viewWillAppear:(BOOL)animated {
	[super viewWillAppear:animated];
	if (_picking) {                   /* back from the security list */
		_picking = NO;
		[_tableView reloadData];
		[self hd2TextChanged:nil];
	}
	[_ssidName || [_nameField.text length] ? _field : _nameField becomeFirstResponder];
}

- (BOOL)shouldAutorotateToInterfaceOrientation:(UIInterfaceOrientation)orientation {
	return orientation == UIInterfaceOrientationPortrait;
}

- (BOOL)hd2Acceptable {
	unsigned n = [_field.text length];
	if (!_ssidName) {
		unsigned bytes = [_nameField.text lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
		if (!bytes || bytes > HD2WIFI_SSID_MAX) return NO;
	}
	if (_security == HD2WIFI_SEC_OPEN) return YES;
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
	[self.view endEditing:YES];
	[_target performSelector:_cancelAction];
}

- (void)hd2Join:(id)sender {
	(void)sender;
	if (![self hd2Acceptable]) return;
	NSString *password = [[_field.text copy] autorelease];
	[self.view endEditing:YES];
	[_target performSelector:_joinAction withObject:_ssidName ? (id)password : (id)self];
}

- (BOOL)textFieldShouldReturn:(UITextField *)textField {
	if (![self hd2Acceptable]) {
		if (textField == _nameField && _security != HD2WIFI_SEC_OPEN) [_field becomeFirstResponder];
		return NO;
	}
	[self hd2Join:nil];
	return YES;
}

/* password sheet: Password.  Other Network: Name | Security, Password */
- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView { (void)tableView; return _ssidName ? 1 : 2; }
- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section {
	(void)tableView;
	return section && _security != HD2WIFI_SEC_OPEN ? 2 : 1;
}

- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)indexPath {
	(void)tableView;
	if (indexPath.section != 1 || indexPath.row) return;
	HD2WiFiSecurityController *list = [[HD2WiFiSecurityController alloc] initWithStyle:UITableViewStyleGrouped];
	list->_choice = &_security;
	list.title = HD2WiFiText(@"Other Network", @"SECURITY", @"Security");
	_picking = YES;
	[self.navigationController pushViewController:list animated:YES];
	[list release];
}

- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)indexPath {
	(void)tableView;
	BOOL kind = indexPath.section == 1 && indexPath.row == 0, name = !_ssidName && indexPath.section == 0;
	UITableViewCell *cell = [[[UITableViewCell alloc] initWithStyle:kind ? UITableViewCellStyleValue1 : UITableViewCellStyleDefault
	                                               reuseIdentifier:nil] autorelease];
	if (kind) {
		cell.textLabel.text = HD2WiFiText(@"Other Network", @"SECURITY", @"Security");
		cell.detailTextLabel.text = _security == HD2WIFI_SEC_OPEN ? HD2WiFiText(@"Other Network", @"None", @"None") : HD2WiFiText(@"Other Network", @"WPA2", @"WPA2");
		cell.accessoryType = UITableViewCellAccessoryDisclosureIndicator;
		return cell;
	}
	cell.selectionStyle = UITableViewCellSelectionStyleNone;
	cell.textLabel.text = name ? HD2WiFiText(@"Other Network", @"NAME", @"Name") : HD2WiFiText(@"Other Network", @"PASSWORD", @"Password");
	UITextField *field = name ? _nameField : _field;
	/* label on the left, field takes the rest of the row (as Apple's sheet) */
	float left = 110, width = cell.contentView.bounds.size.width;
	field.frame = CGRectMake(left, 0, width - left - 10, cell.contentView.bounds.size.height);
	field.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
	if ([field superview] != cell.contentView) [cell.contentView addSubview:field];
	return cell;
}
@end
