/* sysctl kern.leocamtest: the camera test of the settings page "HTC HD2", step by step.
 * Read: anybody, struct leo_camtest_state. It only looks: no pin, no clock, no camera register.
 * Write: only Apple's Settings app, struct leo_camtest_set, one key of the fixed list. No address, no register, no value goes in.
 * Each step ends by itself and switches the camera off again. Before a step begins it is written down on the memory card; if that
 * does not work the step does not begin. So the next start knows at which step the phone stood still.
 * The same file is used by the kernel and by the page. Own code. */
#ifndef LEO_CAMTEST_H
#define LEO_CAMTEST_H
enum { LEO_CAMTEST_VERSION = 1 };
/* 0: the app may use the camera until the next restart. 1: a passed test counts after a restart too, until a step or the app
 * stands still. The page has HD2S_KEEP_CAMERA for its text; both have to be the same. */
#ifndef LEO_CAMTEST_KEEP
#define LEO_CAMTEST_KEEP 0
#endif
enum { LEO_CS_NONE, LEO_CS_ID, LEO_CS_POWER, LEO_CS_COUNT, LEO_CS_RAW, LEO_CS_APP, LEO_CS_END };
enum {
	LEO_CK_START = 1,       /* value: step 1..4, for RAW + 16 * polarity, + LEO_CK_AGAIN if the user was told that the phone stood still there */
	LEO_CK_STOP,            /* the running step ends as soon as it can */
	LEO_CK_FORGET,          /* the test picture is wiped */
	LEO_CK_PICTURE,         /* value: number of the part; the answer is LEO_CAMTEST_PART bytes instead of the state */
	LEO_CK_KEYS_END
};
enum { LEO_CK_AGAIN = 256 };
enum { LEO_CAMTEST_PART = 41472, LEO_CAMTEST_PARTS = 10 };      /* 864 bytes x 480 rows, as the sensor sent them */
enum { LEO_CR_NEVER, LEO_CR_RUNS, LEO_CR_PASSED, LEO_CR_FAILED, LEO_CR_LEFT };
/* why a step did not pass */
enum { LEO_CW_NONE, LEO_CW_NO_CHIP, LEO_CW_NO_CLOCK, LEO_CW_NO_ANSWER, LEO_CW_NO_SENSOR, LEO_CW_NO_SIGNAL, LEO_CW_NO_PICTURE, LEO_CW_BROKEN_PICTURE,
	LEO_CW_MEMORY, LEO_CW_RESTART, LEO_CW_END };
enum { LEO_CARD_NOT_ASKED, LEO_CARD_GOOD, LEO_CARD_NO };
struct leo_camtest_set { unsigned int version, key, value; };
struct leo_camtest_state {
	unsigned int version, have;     /* have 1 = this start of the phone allows the camera at all (leo_camera=1) */
	unsigned int step, result, why; /* of the last step in this start */
	unsigned int passed;            /* bits 1 << step, in this start */
	unsigned int good, whole;       /* COUNT: bit = this polarity gives whole pictures; of these: with exactly the size the sensor sends */
	unsigned int tried;             /* polarities RAW has used since the last COUNT */
	unsigned int open;              /* the Camera app may use the camera */
	unsigned int restart;           /* no more tests before a restart */
	unsigned int card;              /* LEO_CARD_... */
	unsigned int stopped;           /* the phone stood still or lost its power in this step, in an earlier start; 0 = no */
	unsigned int keeps;             /* LEO_CAMTEST_KEEP of this kernel */
	unsigned int sum;               /* FNV-1a over the test picture, 0 = none kept */
	unsigned int spare[5];
};
/* One sector of HD2SAVE.BIN, the third from its end. Settings that need the place win. */
enum { LEO_CAMTEST_MAGIC = 0x54534343 };
struct leo_camtest_record {
	unsigned int magic, version;
	unsigned int runs;              /* the step that has begun and not ended */
	unsigned int stopped;           /* as above; stays until that step has ended once */
	unsigned int passed, edge;      /* RAW passed, with this polarity */
	unsigned int keep;              /* LEO_CAMTEST_KEEP of the kernel that wrote it: a record of a kernel with 0 opens nothing */
	unsigned int check;
};
#endif
