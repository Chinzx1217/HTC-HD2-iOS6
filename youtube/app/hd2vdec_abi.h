/* Between a player and the kernel's film decoder (IOS6LeoVdec.h). Own interface, own code; plain C.
 * The service HD2VDEC_SERVICE exists only with leo_vdec=1. IOServiceOpen(type 0) gives it to one program at a time.
 * Closing the connection, or the end of the program, closes the film. */
#ifndef HD2VDEC_ABI_H
#define HD2VDEC_ABI_H
#define HD2VDEC_SERVICE "IOS6LeoVideoDecoder"
enum { HD2VDEC_INTERFACE = 1, HD2VDEC_HEAD = 300, HD2VDEC_WAIT_MS = 100 };
enum { /* IOConnectCallMethod selectors; a call that the decoder refuses returns 0 and says so in out[0] */
	HD2VDEC_OPEN = 0,       /* struct in: SPS + PPS with start codes. out[11]: result, input address, input buffers, bytes of one,
	                           picture address, pictures, bytes of one, width and height as stored, longest queue, interface */
	HD2VDEC_SLOT = 1,       /* out: number of a free input buffer, or a result < 0 (HD2VDEC_BUSY: take pictures first) */
	HD2VDEC_SEND = 2,       /* in: input buffer, bytes, time (64 bit). One whole picture with start codes. out: result */
	HD2VDEC_NEXT = 3,       /* in: longest wait in ms (at most HD2VDEC_WAIT_MS). out[5]: kind, picture, time, damaged blocks, inputs at the DSP */
	HD2VDEC_GIVE = 4,       /* in: picture. out: result */
	HD2VDEC_FINISH = 5,     /* no more data. out: result; pictures still come, then HD2VDEC_END */
	HD2VDEC_FLUSH = 6       /* a jump: all inside is thrown away, pictures already taken stay. out: result */
};
enum { HD2VDEC_NONE = 0, HD2VDEC_FRAME = 1, HD2VDEC_ENDED = 2, HD2VDEC_FAILED = 3, HD2VDEC_LOST = 4 };
enum { /* results, as a signed number; the names in the kernel are VDEC_... */
	HD2VDEC_OK = 0, HD2VDEC_REFUSED = 1, HD2VDEC_SILENT = -1, HD2VDEC_DAMAGED = -2, HD2VDEC_NO_CHANNEL = -3,
	HD2VDEC_NOT_READY = -4, /* the sound has not run yet in this start: try again later */
	HD2VDEC_DEAD = -5, HD2VDEC_NO_MEMORY = -6, HD2VDEC_BAD_FILM = -7, HD2VDEC_BUSY = -8, HD2VDEC_BAD_CALL = -9
};
/* A picture: Y, width bytes a row, height rows; behind it V and U in turns (NV21), the same row length, half the rows. */
#endif
