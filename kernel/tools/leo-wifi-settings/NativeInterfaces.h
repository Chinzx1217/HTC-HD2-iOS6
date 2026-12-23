/* Only selectors established from the original iOS6 cache. MRC, no SDK replacement. */
typedef signed char BOOL;
#define YES ((BOOL)1)
#define NO ((BOOL)0)
#define nil ((id)0)
__attribute__((objc_root_class))
@interface NSObject
+ (id)alloc;
- (id)init;
- (id)retain;
- (oneway void)release;
- (void)dealloc;
@end
@interface NSString:NSObject
+ (id)stringWithUTF8String:(const char *)bytes;
@end
@interface NSArray:NSObject @end
@interface UIViewController:NSObject
- (void)viewWillAppear:(BOOL)animated;
- (void)setTitle:(NSString *)title;
@end
@interface PSListController:UIViewController
- (id)loadSpecifiersFromPlistName:(NSString *)name target:(id)target;
- (void)setSpecifiers:(id)specifiers;
- (void)reloadSpecifiers;
@end
