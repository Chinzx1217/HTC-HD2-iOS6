/* Minimal private Preferences.framework interface for iOS 6.1.6 (armv7).
 *
 * Every class, method and its type encoding below was read out of the
 * phone's own dyld shared cache (tools/dyldcache.py ROOTFS.HFS class
 * /Preferences <Class>); nothing is taken from a later SDK. Cell-type
 * numbers are NOT hard-coded: ask +[PSTableCell cellTypeFromString:].
 */
#import <UIKit/UIKit.h>

@interface PSSpecifier : NSObject
+ (id)preferenceSpecifierNamed:(NSString *)name target:(id)target set:(SEL)set get:(SEL)get
                        detail:(Class)detail cell:(int)cellType edit:(Class)edit;
+ (id)groupSpecifierWithName:(NSString *)name;
+ (id)emptyGroupSpecifier;
- (id)propertyForKey:(NSString *)key;
- (void)setProperty:(id)value forKey:(NSString *)key;
- (NSString *)name;
- (NSString *)identifier;
@end

@interface PSViewController : UIViewController
- (id)rootController;
- (void)setRootController:(id)controller;
- (void)setParentController:(id)controller;
- (void)pushController:(id)controller;
@end

@interface PSListController : PSViewController <UITableViewDataSource, UITableViewDelegate>
- (id)specifiers;
- (void)setSpecifiers:(id)specifiers;
- (void)reloadSpecifiers;
- (id)specifierAtIndex:(int)index;
- (int)indexForIndexPath:(NSIndexPath *)indexPath;
- (int)indexOfGroup:(int)group;
- (UITableView *)table;
/* UITableView callbacks the superclass implements (so super may be called) */
- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)indexPath;
- (UIView *)tableView:(UITableView *)tableView viewForHeaderInSection:(int)section;
- (float)tableView:(UITableView *)tableView heightForHeaderInSection:(int)section;
@end

@interface PSTableCell : UITableViewCell
+ (int)cellTypeFromString:(NSString *)name;
- (void)refreshCellContentsWithSpecifier:(PSSpecifier *)specifier;
- (void)setCellEnabled:(BOOL)enabled;
@end
