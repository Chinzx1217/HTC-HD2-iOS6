/* The lyrics side of Now Playing in our Music app: words from a .lrc file beside the song or from the song's own tag.
 * With times: line by line with the song. Without: plain text to scroll. None: "No Lyrics". */
#import <UIKit/UIKit.h>
#include "lrc.h"

@interface HD2LyricsView : UIView <UIScrollViewDelegate> {
	NSString *_song;
	UIImageView *_ground;
	UIImage *_cover;
	UIView *_edge[2];
	UILabel *_none;
	UIScrollView *_scroll;
	UIFont *_font;
	hd2_lyr_line *_lines;
	CGFloat *_top;                                          /* count + 1 places */
	int _count, _now, _from, _to, _job;
	BOOL _timed, _byHand, _playing;
	CGSize _size;
	NSMutableDictionary *_shown;                            /* line -> UILabel */
	NSMutableArray *_spare;
	NSTimer *_timer;
	double _at;
	CFTimeInterval _heard, _letGo;
}
- (void)setSong:(NSString *)path;                               /* nil = clear */
- (void)setCover:(UIImage *)image;                              /* drawn dark behind the words; nil = black */
- (void)setTime:(double)seconds playing:(BOOL)playing;          /* every half second, and at pause and seek */
@property(nonatomic, readonly) BOOL hasLyrics;
@end
