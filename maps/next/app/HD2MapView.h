// The map: tiles as layers, moved with the fingers. No OpenGL here; the system's own compositor draws it like every other view.
#import "HD2Service.h"
#import "HD2Tiles.h"

@class HD2MapView;
UIImage *Art(NSString *name, NSString *ours);           // Apple's own picture, as it lies in the system of the phone; else the one of this app
@protocol HD2MapUser <NSObject>
- (void)mapGrabbed:(HD2MapView *)map;                   // a finger moves it: it no longer follows the phone
- (void)mapRests:(HD2MapView *)map;
- (void)map:(HD2MapView *)map heldAt:(degrees)at;
- (void)map:(HD2MapView *)map wantsMoreOf:(HD2Place *)place;
- (void)map:(HD2MapView *)map wantsWayTo:(HD2Place *)place;
- (void)map:(HD2MapView *)map trouble:(int)status;      // 200: no more
@end

@interface HD2MapView : UIView <HD2TilesUser>
@property (weak, nonatomic) id<HD2MapUser> user;
@property (strong, nonatomic) HD2Tiles *tiles;
@property (nonatomic, readonly) view look;
@property (copy, nonatomic) NSArray *places;            // each gets a pin; those that are new fall down
@property (strong, nonatomic) HD2Place *chosen;         // the one with the callout
@property (strong, nonatomic) HD2Route *route;
- (void)goTo:(degrees)at zoom:(double)zoom animated:(BOOL)animated;
- (void)showLow:(degrees)low high:(degrees)high most:(double)most animated:(BOOL)animated;
- (void)showRouteAnimated:(BOOL)animated;
- (void)showPosition:(degrees)at metres:(double)metres;
- (void)hidePosition;
- (void)zoomIn;                                        // for the two buttons, off unless the options page turns them on
- (void)zoomOut;
- (void)renamed:(HD2Place *)place;                      // its address came
@end
