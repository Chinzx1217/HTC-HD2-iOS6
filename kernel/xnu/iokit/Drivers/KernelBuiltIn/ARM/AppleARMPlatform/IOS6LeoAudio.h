#ifndef IOS6_LEO_AUDIO_H
#define IOS6_LEO_AUDIO_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* HTC Leo QDSP6 PCM playback self-test (see IOS6LeoAudio.cpp). Nothing here
 * runs at boot: the first call brings up SMD/DAL/RPC by polling.
 * Call only from a thread that may sleep (interrupts enabled); calls are
 * serialized and every wait is bounded (worst case a few seconds per failing
 * step). Returns 0 after all PCM buffers were acknowledged by the DSP with
 * the speaker path enabled, otherwise a negative LEO_AUDIO_E_* stage code. */
int ios6leo_audio_beep(unsigned hz,unsigned ms);
/* The same tone through the earpiece, quiet (-27 dBFS, device volume -20 dB). */
int ios6leo_audio_ear(unsigned hz,unsigned ms);
/* Details of the last call for a debug command; any pointer may be NULL.
 * words[0]=stage reached, [1]=last failing DAL/RPC status, [2]=flags
 * (LEO_AUDIO_F_*), [3]=buffers written, [4]=BUF_DONE events, [5]=ACDB bytes,
 * [6]=PMIC server pid<<16|cid low bits, [7]=PMIC RPC failures. */
void ios6leo_audio_last(uint32_t words[8]);
/* Built-in microphone self-test: records ms (100..3000) of 8 kHz 16-bit mono
 * from the handset mic through the QDSP6 (same calling rules as the beep).
 * out[0]=stage reached (11 = done), [1]=last failing status, [2]=buffers read,
 * [3]=total samples, [4]=min sample, [5]=max sample (both as int32),
 * [6]=mean absolute level, [7]=flags (LEO_AUDIO_F_*). */
int ios6leo_audio_mic_test(unsigned ms,uint32_t out[8]);
enum {
 LEO_AUDIO_E_CONTEXT=-1,   /* called with interrupts disabled */
 LEO_AUDIO_E_MAP=-2,       /* SMEM/CSR mapping or DMA memory */
 LEO_AUDIO_E_SMSM=-3,      /* shared state missing or modem in RESET */
 LEO_AUDIO_E_CHANNEL=-4,   /* SMD channel missing or did not open */
 LEO_AUDIO_E_ATTACH=-5,    /* DAL attach / INIT of an audio client */
 LEO_AUDIO_E_CONTROL=-6,   /* control session OPEN_DEV */
 LEO_AUDIO_E_CODEC=-7,     /* ACDB/ADIE attach */
 LEO_AUDIO_E_CLOCK=-8,     /* proc_comm icodec RX clock */
 LEO_AUDIO_E_ROUTE=-9,     /* device switch prepare/standby/commit */
 LEO_AUDIO_E_OPEN=-10,     /* stream OPEN_WRITE or its async event */
 LEO_AUDIO_E_START=-11,    /* SESSION_START */
 LEO_AUDIO_E_WRITE=-12,    /* a buffer was never acknowledged */
 LEO_AUDIO_E_ARGS=-13,
 LEO_AUDIO_E_READ=-14,     /* a capture buffer never came back */
 LEO_AUDIO_E_BUSY=-15,     /* the playback engine or another self-test is using the DSP */
 LEO_AUDIO_E_DISABLED=-16  /* engine not registered (boot-arg leo_audio=1 missing) */
};
/* ---- playback engine interface (IOService "IOS6LeoAudio", user client type 0) ----
 * Shared with the user-space HAL plug-in (work/audio-hal/src): this part of
 * the header must stay plain C with no kernel types.
 * IOConnectMapMemory type 0 = LEO_AUDIO_SHM_BYTES: a header of uint32 words
 * followed at LEO_AUDIO_SHM_HEADER_BYTES by the ring, LEO_AUDIO_RING_FRAMES
 * frames of interleaved little-endian s16 stereo. Frame number F lives at
 * ring index F mod LEO_AUDIO_RING_FRAMES. Frame counters are 32-bit and wrap.
 * The client writes frames and then stores the frame number after its last
 * one in word WRITE_END; all other words are written by the kernel. */
enum {
 LEO_AUDIO_RING_FRAMES=32768, /* the plug-in takes the size from OPEN: a power of two */
 LEO_AUDIO_SHM_HEADER_BYTES=4096,
 LEO_AUDIO_SHM_BYTES=4096+LEO_AUDIO_RING_FRAMES*4,
 LEO_AUDIO_SHM_MAGIC_VALUE=0x4c454f41 /* 'LEOA' */
};
enum { /* header word indexes */
 LEO_AUDIO_SHM_MAGIC=0,
 LEO_AUDIO_SHM_VERSION=1,
 LEO_AUDIO_SHM_RING_FRAMES=2,
 LEO_AUDIO_SHM_PERIOD=3,     /* frames per DSP buffer: DONE advances in these steps */
 LEO_AUDIO_SHM_RATE=4,
 LEO_AUDIO_SHM_HEADER=5,     /* byte offset of the ring */
 LEO_AUDIO_SHM_STATE=6,      /* LEO_AUDIO_STATE_* */
 LEO_AUDIO_SHM_ERROR=7,      /* LEO_AUDIO_E_* of the last failed run */
 LEO_AUDIO_SHM_STAGE=8,
 LEO_AUDIO_SHM_SEQ=9,        /* odd while DONE/HOST/FED change; re-read until even and unchanged */
 LEO_AUDIO_SHM_DONE=10,      /* frames the DSP has acknowledged in this run */
 LEO_AUDIO_SHM_HOST_LO=11,   /* mach_absolute_time() when DONE last changed */
 LEO_AUDIO_SHM_HOST_HI=12,
 LEO_AUDIO_SHM_FED=13,       /* frames already taken from the ring (DONE + up to 2 periods) */
 LEO_AUDIO_SHM_UNDERRUNS=14,
 LEO_AUDIO_SHM_STARTS=15,    /* +1 each time the DSP stream is opened; DONE/FED restart at 0 */
 LEO_AUDIO_SHM_WRITE_END=16, /* CLIENT: frame number after the last frame written */
 LEO_AUDIO_SHM_GAIN=17,      /* current linear gain, Q15 */
 LEO_AUDIO_SHM_JACK=18,      /* 1: this run plays on the headphones */
 LEO_AUDIO_SHM_CLEAR=19,     /* +1: the client clears its counters below */
 LEO_AUDIO_SHM_CLIENT=32     /* CLIENT: 32 counter words, LEO_AUDIO_C_*, only ever printed */
};
enum { /* client counters (HAL plug-in) */
 LEO_AUDIO_C_CYCLES=0,       /* writes that went into the ring */
 LEO_AUDIO_C_JUMPS=1,        /* the host skipped time: writes whose sample time was later than expected */
 LEO_AUDIO_C_JUMPED=2,       /* ... frames skipped in total */
 LEO_AUDIO_C_BACK=3,         /* sample time went backwards */
 LEO_AUDIO_C_PRIMES=4,       /* (re)starts of the FIFO; the first one of a sound is normal */
 LEO_AUDIO_C_DROPPED=5,      /* ring full */
 LEO_AUDIO_C_MIN_AHEAD=6,    /* fewest frames ahead of the feed when a write arrived */
 LEO_AUDIO_C_FRAMES=7,       /* frames of the last write */
 LEO_AUDIO_C_HOLES=8,        /* all-silent writes between audible ones (source ran dry) */
 LEO_AUDIO_C_PPM=9,          /* clock steering now, signed */
 LEO_AUDIO_C_PPM_MAX=10,     /* largest steering, absolute */
 LEO_AUDIO_C_LATCHES=11,     /* steering reference taken anew */
 LEO_AUDIO_C_LATE_MAX=12,    /* longest time between two writes, microseconds */
 LEO_AUDIO_C_LEAD=13,        /* frames of silence put first at the last start */
 LEO_AUDIO_C_MAX_AHEAD=14,
 LEO_AUDIO_C_FRAMES_MAX=15,
 LEO_AUDIO_C_SAMPLE=16,      /* sample time of the last write, low word */
 LEO_AUDIO_C_EARLY=17,       /* frames kept from before the DSP ran, at the last start */
 LEO_AUDIO_C_COUNT=18
};
enum { LEO_AUDIO_STATE_IDLE=0, LEO_AUDIO_STATE_STARTING=1, LEO_AUDIO_STATE_RUNNING=2, LEO_AUDIO_STATE_ERROR=4 };
enum { /* IOConnectCallScalarMethod selectors */
 LEO_AUDIO_CALL_OPEN=0,     /* in: rate (44100|48000); out: version, ring frames, period frames, rate */
 LEO_AUDIO_CALL_START=1,    /* returns at once; poll STATE (bring-up takes up to a few seconds) */
 LEO_AUDIO_CALL_STOP=2,     /* stream lingers 5 s so a quick restart is instant */
 LEO_AUDIO_CALL_POSITION=3, /* out: state, error, done, host time, underruns, stage, starts, fed */
 LEO_AUDIO_CALL_VOLUME=4    /* in: linear gain 0..32768 */
};
#ifdef KERNEL
/* Debug: out[0]=bit0 registered, bit1 client open, bit2 thread alive, bit3
 * wanted; [1]=state, [2]=error, [3]=rate, [4]=fed, [5]=done, [6]=underruns, [7]=starts. */
void ios6leo_audio_engine_status(uint32_t out[8]);
/* Playback counters since the run began or were cleared: out[0]=silent periods
 * inside a sound, [1]=feeds that waited for a late client, [2]=fewest buffers
 * queued at the DSP, [3]=longest time between two looks at the DSP (us),
 * [4],[5],[6]=frames played over [5] s + [6] us (the DSP's real rate),
 * [7]=buffers queued normally; [8..]=client words, LEO_AUDIO_C_*. */
void ios6leo_audio_engine_counters(uint32_t out[8+LEO_AUDIO_C_COUNT],int clear);
/* Engine self-test with no user space (needs leo_audio=1): plays hz
 * (20..20000) for ms (100..10000) through the ring like the HAL plug-in.
 * Blocks for the duration; call from a thread that may sleep. 0 = every frame
 * was taken by the DSP feed. out[0]=state, [1]=error, [2]=fed, [3]=done,
 * [4]=underruns, [5]=starts, [6]=frames sent, [7]=stage. */
int ios6leo_audio_engine_test(unsigned hz,unsigned ms,uint32_t out[8]);
/* Also: extern "C" void ios6leo_register_audio(IOService *platform), declared
 * by its one caller (AppleARMPE.cpp); does nothing without leo_audio=1. */
#endif
enum {
 LEO_AUDIO_F_SMSM_SET=1,     /* this code wrote the apps SMSM state */
 LEO_AUDIO_F_HELLO_RX=2,     /* modem RPC router said HELLO */
 LEO_AUDIO_F_PMIC_SERVER=4,  /* pm_lib server announced */
 LEO_AUDIO_F_ACDB=8,         /* calibration table sent to the DSP */
 LEO_AUDIO_F_ADIE=16,        /* codec path reached DIGITAL_ANALOG_READY */
 LEO_AUDIO_F_SPEAKER=32,     /* every PMIC speaker call returned 0 */
 LEO_AUDIO_F_V1_FIFO=64,     /* an SMD channel used the v1 layout */
 LEO_AUDIO_F_MIC_BIAS=128,   /* GPIO 158 (mic bias) latch reads back high */
 LEO_AUDIO_F_MIC_UNTOUCHED=256 /* a returned buffer still held the fill pattern */
};
#ifdef __cplusplus
}
#endif
#endif
