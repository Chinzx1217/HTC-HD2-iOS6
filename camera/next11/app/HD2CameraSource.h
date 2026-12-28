// The camera as the app sees it: starts on a thread of its own, gives pictures, ends by itself.
#import <UIKit/UIKit.h>

typedef enum { HD2EndNotReady = 1, HD2EndNoPicture, HD2EndStopped } HD2End;

@protocol HD2CameraSourceTaker <NSObject>         // all on the main thread; never after -stop
- (void)cameraPicture:(CGImageRef)picture;
- (void)cameraPhoto:(UIImage *)photo;
- (void)cameraEnded:(HD2End)why;
@end

extern void HD2Note(NSString *line);                       // leocamera.m: system log and /var/mobile/Media/leo-camera.txt
@interface HD2CameraSource : NSObject
- (id)initWithTaker:(id<HD2CameraSourceTaker>)taker;
- (void)start;                                    // once per object
- (void)stop;                                     // returns at once; the kernel switches everything off within about half a second
- (void)takePhoto;                                // the next whole picture comes as cameraPhoto:
@end
