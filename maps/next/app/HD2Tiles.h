// The pictures of the map: from memory, from the store on the phone, from the server; in this order, and only those that are on the screen.
#import <UIKit/UIKit.h>

@protocol HD2TilesUser <NSObject>
- (void)tile:(uint64_t)key came:(UIImage *)image;
- (void)tilesStatus:(int)status;                        // 200 again, or why nothing comes (http.h)
@end

@interface HD2Tiles : NSObject
@property (weak, nonatomic) id<HD2TilesUser> user;
- (instancetype)initWithAddress:(NSString *)form agent:(NSString *)agent;
- (UIImage *)inHand:(uint64_t)key;
- (void)want:(NSArray *)keys;                           // all that are on the screen, the most important first; what is not named is no longer asked for
- (void)rest:(BOOL)yes;                                 // the app is left: nothing new is asked for; on its return at once again
- (void)freeMemory;
- (void)forgetStored;
@end
