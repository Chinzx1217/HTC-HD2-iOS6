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
	HD2CAM_START = 0,       /* in, may be left out: HD2CAM_CAN_CHIP. out: address of the picture in the caller, its bytes. Returns at once; the start itself takes about 1 s */
	HD2CAM_PICTURE = 1,     /* in: longest wait in ms (at most 500). out: state, why, number of the picture, mixed (0/1), and as a fifth value if asked for: kind of picture */
	HD2CAM_LIGHT = 2,       /* in: lines 4..986, gain 32..512 (32 = 1x) */
	HD2CAM_STOP = 3,        /* asks for the end; the kernel needs up to 0.5 s for it */
	/* from next11 on; an older kernel answers "unsupported" */
	HD2CAM_PHOTO = 4,       /* one raw picture of the whole sensor, please; the preview rests for about a second. Refused if not HD2CAM_CAN_CHIP */
	HD2CAM_PHOTO_GET = 5,   /* out: state, address, width, height, bytes per row. The memory is read only and stays as it is until the next HD2CAM_PHOTO */
	HD2CAM_PROOF = 6,       /* out: state 0 not judged 1 good 2 refused, likeness in percent, then seven mean products, see below */
	HD2CAM_CAN_CHIP = 1,
	/* kind of picture. Not raw: a plane of brightness, one byte per point, then one of colour, half as wide and high, two bytes per point */
	HD2CAM_KIND_RAW = 0,
	HD2CAM_KIND_512 = 1,    /* 512 x 384 */
	HD2CAM_KIND_320 = 2,    /* 320 x 240 */
	HD2CAM_CHIP_BYTES = 512 * 384 * 3 / 2,
	HD2CAM_PHOTO_NONE = 2,  /* state of HD2CAM_PHOTO_GET besides WAITING and NEW: no memory or no good picture */
	/* HD2CAM_PROOF, x = blue - green and y = red - green of the raw picture, c and d = first and second colour byte - 128, all times 16:
	 * xx xy yy xc yc xd yd. From these the program finds out what the two colour bytes mean. */
	HD2CAM_PROOF_VALUES = 9,
	/* state */
	HD2CAM_WAITING = 0,     /* nothing yet, ask again */
	HD2CAM_NEW = 1,         /* a picture lies at the address; it stays as it is until the next HD2CAM_PICTURE */
	HD2CAM_ENDED = 2        /* everything is off, or on its way; why = the reason below */
	/* why: 1 closed, 2 nobody took pictures for 3 s, 3 no picture for 2 s, 4 fault, 5 did not start, 6 screen off, 7 bus does not stop */
};
#endif
