#import <UIKit/UIKit.h>
#import "HD2Stream.h"

#define L(text) NSLocalizedString(text, nil)

@interface HD2Video : NSObject
@property (nonatomic, copy) NSString *ident, *title, *uploader, *owner, *about, *kind;     // ident: the same for the same film for ever
@property (nonatomic) double length;                // seconds; 0 = not known
@property (nonatomic) double stars;                 // 0..5; below 0 = not known
@property (nonatomic) long long views;              // below 0 = not known
@property (nonatomic, strong) NSDate *added;
@end

typedef enum { HD2Featured, HD2MostViewed, HD2Search, HD2Favorites, HD2MostRecent, HD2History, HD2Lists } HD2List;
typedef void (^HD2Found)(NSArray *videos, NSString *why);       // why: nil if it went well

// Where films come from. The screens know nothing else. All blocks are called on the main thread, perhaps at once.
@protocol HD2Source <NSObject>
- (BOOL)fills:(HD2List)list;                        // NO: this list gets no tab. Never YES for a list that is not real.
- (void)videosIn:(HD2List)list text:(NSString *)text done:(HD2Found)done;     // text: what is searched for
- (void)videosLike:(HD2Video *)video done:(HD2Found)done;
- (void)videosBy:(HD2Video *)video done:(HD2Found)done;                       // of the same uploader
- (void)commentsOn:(HD2Video *)video done:(HD2Found)done;                     // each one: uploader, about, added
- (void)freeMemory;
- (void)stillOf:(HD2Video *)video done:(void (^)(UIImage *still))done;        // may fill in the length as well
- (void)openVideo:(HD2Video *)video tell:(void (^)(NSString *what))tell done:(void (^)(HD2Stream *stream, NSString *why))done;    // tell: what it waits for
- (void)filmIsPlaying:(BOOL)on;                     // the processor belongs to the film
- (NSString *)emptyText:(HD2List)list;
@end

// What this phone remembers, and nobody else is told.
@interface HD2Store : NSObject
+ (NSArray *)favorites;                             // both: HD2Video, newest first
+ (NSArray *)history;
+ (BOOL)isFavorite:(HD2Video *)video;
+ (void)setFavorite:(BOOL)on video:(HD2Video *)video;
+ (void)clearHistory;
+ (void)watched:(HD2Video *)video;
// Lists and stills as they were last time: shown at once, until the server has answered. iOS may throw them away.
+ (NSArray *)kept:(HD2List)list;
+ (void)keep:(NSArray *)videos list:(HD2List)list;
+ (NSData *)still:(NSString *)ident;
+ (void)keepStill:(NSData *)jpeg of:(NSString *)ident;
+ (void)tidy;                                       // not more than 400 stills, 8 KB each on the card
@end
