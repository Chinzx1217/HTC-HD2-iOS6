#import <Foundation/Foundation.h>
#include "net.h"

// A film that is being loaded, for tube.c.
@interface HD2Stream : NSObject
- (instancetype)initWithFilm:(net_film *)film need:(int)bytes;  // takes over the film; BYTES in hand before it plays on
- (tube_source)picture;                         // each of the two once; they keep the film until tube.c lets go
- (tube_source)sound;
- (void)stop;                                   // also while tube_open is still at it
- (net_state)state;
@end
