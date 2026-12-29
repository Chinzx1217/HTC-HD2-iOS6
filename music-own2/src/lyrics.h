/* The lyrics side of Now Playing in our Music app: words from a .lrc file beside the song or from the song's own tag.
 * With times: line by line with the song. Without: plain text to scroll. None: "No Lyrics". */
#import <UIKit/UIKit.h>
#include "lrc.h"

@class HD2Words, HD2Places;
typedef struct { float at[3][3]; } HD2LyricSizes;                /* [lines at one time - 1][line] */

@interface HD2LyricsView : UIView <UIScrollViewDelegate> {
	NSString *_song;
	UIImageView *_ground;
	UIImage *_cover;
	UIView *_edge[2];
	UILabel *_none;
	UIScrollView *_scroll;
	UIFont *_font;
	HD2Words *_words;                                       /* nil while they are being read */
	HD2Places *_places;
	const hd2_lyr_line *_lines;                             /* of _words */
	const CGFloat *_top;                                    /* of _places: count + 1 */
	int _count, _now, _from, _to, _job;
	BOOL _timed, _byHand, _playing, _more, _grounded, _off;
	CGSize _size, _groundSize;
	NSMutableDictionary *_shown;                            /* line -> UILabel */
	NSMutableArray *_spare;
	NSTimer *_timer;
	double _at;
	CFTimeInterval _heard, _letGo;
	BOOL _large;
	HD2LyricSizes _sizes;
}
/* For the player on its side, where a point of this view is a pixel: large words without a picture behind them. One size for the whole song, as on the lock
 * screen: the largest at which nine of ten moments need one row a line; a moment of two or three lines gets its own sizes, never small ones. Before setSong:. */
- (void)large;
/* Has this song words? Reads its files once and keeps them; any thread. */
+ (BOOL)knows:(NSString *)path;
/* Reads, parses and measures the words of a song beside the main thread, so that they are there when they are wanted. */
+ (void)prepare:(NSString *)path;
/* Forgets the words of all other songs; a view keeps its own. nil = none is kept. */
+ (void)keepOnly:(NSString *)path and:(NSString *)other;
- (void)setSong:(NSString *)path;                               /* nil = clear */
- (void)setCover:(UIImage *)image;                              /* drawn dark behind the words; nil = black */
- (void)setTime:(double)seconds playing:(BOOL)playing;          /* every half second, and at pause and seek */
@property(nonatomic, readonly) BOOL hasLyrics;
@end
