#import "HD2Source.h"

// One row: still, title, stars or views, length, uploader.
@interface HD2Cell : UITableViewCell
+ (CGFloat)height;
+ (HD2Cell *)cellIn:(UITableView *)table video:(HD2Video *)video source:(id<HD2Source>)source;
@end

// One tab.
@interface HD2ListScreen : UITableViewController <UISearchBarDelegate>
- (instancetype)initWithList:(HD2List)list source:(id<HD2Source>)source;
- (instancetype)initWithUploaderOf:(HD2Video *)video source:(id<HD2Source>)source;
+ (NSString *)titleOf:(HD2List)list;
@end

// What the blue arrow opens.
@interface HD2DetailScreen : UITableViewController
@property (nonatomic) BOOL waits;                   // YES: related videos are not asked for yet, the film needs the connection
- (instancetype)initWithVideo:(HD2Video *)video source:(id<HD2Source>)source;
@end

NSString *HD2Clock(double seconds);                 // 1:02:03
