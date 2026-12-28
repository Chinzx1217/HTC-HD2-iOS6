// Places, ways, and the services that know them. Which services and under which rules: NOTES.txt, part 5.
#import <UIKit/UIKit.h>
#import "core.h"

#define L(s) NSLocalizedString(s, nil)

@interface HD2Place : NSObject
@property (nonatomic) degrees at;
@property (copy, nonatomic) NSString *name;             // may be nil: a dropped pin before its address is known
@property (copy, nonatomic) NSArray *lines;             // the address, as it is written on a letter
@property (copy, nonatomic) NSString *country;
@property (nonatomic) BOOL dropped;
@property (nonatomic) BOOL green;                      // the start of a way
@property (nonatomic) BOOL here;                       // where the phone is: `at` is filled in when it is needed
@property (nonatomic) degrees low, high;                // what belongs on the screen; the same place twice = only a point
- (NSString *)title;
- (NSString *)subtitle;
- (NSDictionary *)stored;
+ (HD2Place *)placeFrom:(NSDictionary *)stored;         // nil if it is damaged
@end

@interface HD2Step : NSObject
@property (copy, nonatomic) NSString *what, *road, *picture;
@property (nonatomic) double metres;
@property (nonatomic) degrees at;
@end

typedef enum { HD2Car, HD2Foot, HD2Bike } HD2By;

@interface HD2Route : NSObject
@property (nonatomic, readonly) const spot *points;     // the line, for drawing
@property (nonatomic, readonly) int count;
@property (nonatomic, readonly) spot low, high;
@property (copy, nonatomic) NSArray *steps;
@property (nonatomic) double metres, seconds;
@property (strong, nonatomic) HD2Place *from, *to;
@property (nonatomic) HD2By by;
@end

NSString *HD2Distance(double metres);
NSString *HD2Duration(double seconds);

@interface HD2Service : NSObject
+ (NSString *)address:(NSString *)name;                 // services.plist, or what the preferences say instead
// The answers come on the main thread. status 200, or what http.h says. A later question of the same kind makes the earlier one void.
- (void)find:(NSString *)text near:(degrees)c zoom:(double)zoom done:(void (^)(NSArray *places, int status))done;
- (void)nameOf:(degrees)at done:(void (^)(HD2Place *place))done;
- (void)wayFrom:(HD2Place *)a to:(HD2Place *)b by:(HD2By)by done:(void (^)(HD2Route *route, int status))done;
- (void)forgetWay;
- (void)left;                                           // the app is left: what breaks off now is asked once more
@end
