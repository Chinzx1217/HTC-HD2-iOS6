#import <UIKit/UIKit.h>

/* The iOS 6 "Enter Password" sheet: Cancel / Join in the bar, one secure
 * "Password" row. Presented modally inside a UINavigationController.
 * target (not retained) receives  -action:(NSString *)password  on Join and
 * -cancelAction on Cancel; the presenter dismisses the sheet.
 * (Table/text-field protocols are implemented but deliberately not declared:
 * declaring them would emit the newer SDK's protocol metadata into the binary.) */
@interface HD2WiFiPasswordController : UIViewController {
	NSString *_ssidName;
	int _security;
	id _target;
	SEL _joinAction, _cancelAction;
	UITableView *_tableView;
	UITextField *_field;
	UITextField *_nameField;          /* only in the "Other Network" sheet */
	BOOL _picking;                    /* the security list is on top of this sheet */
}
- (id)initWithNetworkName:(NSString *)name security:(int)security
                   target:(id)target join:(SEL)join cancel:(SEL)cancel;
/* name nil = Apple's "Other Network" sheet: Name, Security (None / WPA2), Password */
- (NSString *)hd2NetworkName;
- (int)hd2Security;
- (NSString *)hd2Password;
@end
