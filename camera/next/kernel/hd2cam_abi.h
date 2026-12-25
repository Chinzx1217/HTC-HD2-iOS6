/* Between leo-camera.dylib inside Apple's Camera app (next/lib, next/app) and the kernel (IOS6LeoCameraDevice.h). Own interface, own code.
 * Service class HD2CAM_SERVICE exists only with leo_camera=1. IOServiceOpen(type 0) is refused unless, in this boot,
 * "camera id" found the chip and one "camera raw" was good; it is given to one client, the program HD2CAM_PROGRAM. */
#ifndef HD2CAM_ABI_H
#define HD2CAM_ABI_H
#define HD2CAM_SERVICE "IOS6LeoCameraDevice"
#define HD2CAM_PROGRAM "Camera"          /* /Applications/Camera.app/Camera */
enum {
	HD2CAM_WIDTH = 648, HD2CAM_HEIGHT = 480,
	HD2CAM_ROW = 864,                       /* 6 pixels in 8 bytes, 10 bits each, lowest bits first */
	HD2CAM_BYTES = HD2CAM_ROW * HD2CAM_HEIGHT,
	/* calls */
	HD2CAM_START = 0,       /* out: address of the picture in the caller, its bytes. Returns at once; the start itself takes about 1 s */
	HD2CAM_PICTURE = 1,     /* in: longest wait in ms (at most 500). out: state, why, number of the picture, mixed (0/1) */
	HD2CAM_LIGHT = 2,       /* in: lines 4..986, gain 32..512 (32 = 1x) */
	HD2CAM_STOP = 3,        /* asks for the end; the kernel needs up to 0.5 s for it */
	/* state */
	HD2CAM_WAITING = 0,     /* nothing yet, ask again */
	HD2CAM_NEW = 1,         /* a picture lies at the address; it stays as it is until the next HD2CAM_PICTURE */
	HD2CAM_ENDED = 2        /* everything is off, or on its way; why = the reason below */
	/* why: 1 closed, 2 nobody took pictures for 3 s, 3 no picture for 2 s, 4 fault, 5 did not start, 6 screen off, 7 bus does not stop */
};
#endif
