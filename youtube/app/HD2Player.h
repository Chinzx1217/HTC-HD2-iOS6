#import "HD2Source.h"

static NSString *const HD2TooMuchKey = @"HD2TooMuch";        // set by the player: 640x360 is too much for the processor

// Shows films over the whole screen, upright or lying, as the phone is held.
@interface HD2Player : UIViewController
- (instancetype)initWithVideos:(NSArray *)videos at:(NSInteger)which source:(id<HD2Source>)source;
- (void)playVideos:(NSArray *)videos at:(NSInteger)which;      // instead of the film that is on
@end
