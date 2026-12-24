#import "HD2Source.h"

// Shows films over the whole screen. A lying film is drawn for a phone that lies with its keys on the right.
@interface HD2Player : UIViewController
- (instancetype)initWithVideos:(NSArray *)videos at:(NSInteger)which source:(id<HD2Source>)source;
@end
