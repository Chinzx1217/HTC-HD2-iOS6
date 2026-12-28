// The pages beside the map: bookmarks and recents, one place, a list. And what is kept of them on the phone.
#import "HD2Service.h"

@interface HD2Saved : NSObject
+ (NSArray *)bookmarks;                                 // HD2Place
+ (void)keepBookmarks:(NSArray *)places;
+ (NSArray *)recent;                                    // HD2Place, or an NSString that was searched for; the newest first
+ (void)keepRecent:(NSArray *)all;
+ (void)remember:(id)what;
+ (NSArray *)matching:(NSString *)text;                 // both, for the list under the search field. Nothing is asked from a server for it
@end

@interface HD2SavedPage : UITableViewController
- (instancetype)initWithPicked:(void (^)(id what))picked;
@end

typedef enum { HD2WayTo, HD2WayFrom, HD2RemovePin } HD2Act;

@interface HD2InfoPage : UITableViewController
- (instancetype)initWithPlace:(HD2Place *)place act:(void (^)(HD2Act act))act;
@end

@interface HD2Row : NSObject
@property (copy, nonatomic) NSString *title, *note, *picture;
+ (HD2Row *)title:(NSString *)title note:(NSString *)note picture:(NSString *)picture;
@end

@interface HD2ListPage : UITableViewController
- (instancetype)initWithTitle:(NSString *)title rows:(NSArray *)rows picked:(void (^)(NSUInteger row))picked;
@end

UITableViewCell *HD2Cell(UITableView *t, HD2Row *r);
void HD2Look(void);                                     // the silver bars and buttons of iOS 6's Maps
UIBarButtonItem *HD2Done(NSString *title, id target, SEL act);      // the blue one
