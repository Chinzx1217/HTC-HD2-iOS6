r"""make.py   the Wi-Fi page of Settings as it is on the phone (switches\wifipage\make.py), with a better "Other Network" sheet:
security starts as WPA2 instead of None, so the password row is there from the first moment (None is one tap away, for open networks);
the sheet scrolls above the keyboard, so the row candidates of a Chinese or Japanese keyboard do not cover the password.
Output: page\out\panel-iokit\HD2WiFiSettings.bundle, for wifi-panel\next\tools\card_wifipage.py with HD2_PAGE."""
import sys
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
W = HERE.parents[1]
SRC, MAKE = W / 'wifi-panel' / 'next' / 'src', W / 'switches' / 'wifipage' / 'make.py'
EDITS = {
    'HD2WiFiController.m': [
        ('[self hd2ShowSheet:nil security:HD2WIFI_SEC_OPEN join:@selector(hd2OtherEntered:)]',
         '[self hd2ShowSheet:nil security:HD2WIFI_SEC_WPA2_PSK join:@selector(hd2OtherEntered:)]'),
    ],
    'HD2WiFiPasswordController.m': [
        ('- (void)dealloc {\n	_tableView.dataSource = nil;\n',
         '- (void)dealloc {\n	[[NSNotificationCenter defaultCenter] removeObserver:self];\n	_tableView.dataSource = nil;\n'),
        ('	self.view = _tableView;\n}\n', """	self.view = _tableView;
	NSNotificationCenter *center = [NSNotificationCenter defaultCenter];
	[center addObserver:self selector:@selector(hd2Keyboard:) name:UIKeyboardWillShowNotification object:nil];
	[center addObserver:self selector:@selector(hd2Keyboard:) name:UIKeyboardWillChangeFrameNotification object:nil];
	[center addObserver:self selector:@selector(hd2Keyboard:) name:UIKeyboardWillHideNotification object:nil];
}

/* the row being typed in stays visible */
- (void)hd2ShowField {
	BOOL name = !_ssidName && ![_field isFirstResponder];
	int section = _ssidName || name ? 0 : 1, row = _ssidName || name ? 0 : [self tableView:_tableView numberOfRowsInSection:1] - 1;
	if (section < [_tableView numberOfSections] && row < [_tableView numberOfRowsInSection:section])
		[_tableView scrollToRowAtIndexPath:[NSIndexPath indexPathForRow:row inSection:section] atScrollPosition:UITableViewScrollPositionNone animated:YES];
}

- (void)hd2Keyboard:(NSNotification *)note {
	if (!_tableView.window) return;
	CGRect keys = [_tableView convertRect:[[[note userInfo] objectForKey:UIKeyboardFrameEndUserInfoKey] CGRectValue] fromView:nil];
	float covered = CGRectGetMaxY(_tableView.bounds) - CGRectGetMinY(keys);
	if (covered < 0 || [[note name] isEqualToString:UIKeyboardWillHideNotification]) covered = 0;
	UIEdgeInsets inset = _tableView.contentInset;
	inset.bottom = covered;
	_tableView.contentInset = inset;
	_tableView.scrollIndicatorInsets = inset;
	if (covered > 0) [self hd2ShowField];
}

- (void)textFieldDidBeginEditing:(UITextField *)textField {
	(void)textField;
	[self performSelector:@selector(hd2ShowField) withObject:nil afterDelay:0];
}
"""),
        ('	[_ssidName || [_nameField.text length] ? _field : _nameField becomeFirstResponder];\n',
         '	[_ssidName || ([_nameField.text length] && _security != HD2WIFI_SEC_OPEN) ? _field : _nameField becomeFirstResponder];\n'),
    ],
}
(HERE / 'made').mkdir(exist_ok=True)
for name, edits in EDITS.items():
    text = (SRC / name).read_text(encoding='utf-8')
    for a, b in edits:
        assert text.count(a) == 1, a
        text = text.replace(a, b)
    (HERE / 'made' / name).write_text(text, encoding='utf-8', newline='\n')
(HERE / 'made' / 'HD2WiFiController.m').write_bytes((W / 'wifi-multi' / 'HD2WiFiController.m').read_bytes())
make = MAKE.read_text(encoding='utf-8')
for a, b in (("HERE = Path(__file__).resolve().parent\nW = HERE.parents[1]\n", 'HERE, W = Path(%r), Path(%r)\n' % (str(HERE), str(W))),
             ("(OUT / 'made' if x.startswith('hd2wifi_transport') else src)", "(OUT / 'made' if (OUT / 'made' / x).is_file() else src)")):
    assert make.count(a) == 1, a
    make = make.replace(a, b)
exec(compile(make, str(MAKE), 'exec'), {'__file__': str(MAKE), '__name__': '__main__'})
