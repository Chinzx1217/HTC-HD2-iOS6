#import "HD2Source.h"

typedef enum { HD2Automatic, HD2Small, HD2Normal, HD2Better, HD2High, HD2Qualities } HD2Quality;

@interface HD2OnlineSource : NSObject <HD2Source>
+ (HD2Quality)quality;
+ (double)limits;                                   // 1; less only on the test card
+ (void)setQuality:(HD2Quality)quality;
+ (NSString *)nameOf:(HD2Quality)quality;           // nil: this app cannot play it
@end
