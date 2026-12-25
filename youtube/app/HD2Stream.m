#import "HD2Stream.h"

@implementation HD2Stream {
    net_film *_film;
    int _need;
}

- (instancetype)initWithFilm:(net_film *)film need:(int)bytes {
    if ((self = [super init])) {
        _film = film;
        _need = bytes;
    }
    return self;
}

- (void)dealloc { if (_film) net_release(_film); }
- (tube_source)picture { return net_source(_film, _need); }
- (tube_source)sound { return net_source(_film, 0); }

- (void)stop { net_stop(_film); }

- (net_state)state {
    net_state s;
    net_look(_film, &s);
    return s;
}

@end
