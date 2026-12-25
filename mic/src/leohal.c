/* HTC HD2 (Leo) speaker output for iOS 6 CoreAudio: a PhysicalDevicePlugIn
 * (.pdev) for /Library/Audio/Plug-Ins/HAL.
 *
 * Contract reconstructed from two Apple plug-ins in the phone's own rootfs:
 *   NullHALPlugin.pdev     every property answer below is its answer, unless
 *                          marked LEO (the device identity is deliberately
 *                          the Null device's: transport 'null', UID "Null",
 *                          which VirtualAudio wraps as Device_Null_Aspen)
 *   BTAudioHALPlugIn.pdev  the real-IO model: Set 'goin' 1/0 starts/stops,
 *                          the zero time stamp is a software clock restarted
 *                          at 0 on every start (period = 'fsiz' frames,
 *                          seed 0), safety offset 0, and WriteToStream is a
 *                          plain FIFO (the time stamp argument is not used).
 * PCM goes to the kernel engine in IOS6LeoAudio.cpp through its user client
 * (shared ring, see IOS6LeoAudio.h). Without that service (no leo_audio=1)
 * this plug-in behaves exactly like the Null device: audio is accepted and
 * dropped, nothing blocks, nothing fails.
 * Nothing here waits: start only asks the kernel to start; frames are
 * dropped until the DSP stream is RUNNING.
 */
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <sys/types.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <CoreFoundation/CoreFoundation.h>
#include "IOS6LeoAudio.h"
#include "leo_check.h"

typedef struct { uint32_t selector, scope, element; } Address;
typedef struct Host Host;
struct Host { /* PhysicalDevicePlugInHostInfo, 28 bytes */
	OSStatus (*propertiesChanged)(Host *, uint32_t object, uint32_t count, const Address *addresses);
	OSStatus (*devicesCreated)(Host *, uint32_t count, const uint32_t *devices);
	OSStatus (*devicesDied)(Host *, uint32_t count, const uint32_t *devices);
	OSStatus (*requestConfigChange)(Host *, uint32_t device, void *info);
	uint32_t pluginID;
	void *owner;
	OSStatus (*objectsPublishedAndDied)(Host *, uint32_t owner, uint32_t created, const uint32_t *createdIDs, uint32_t died, const uint32_t *diedIDs);
};
#include <pthread.h>
#include <unistd.h>
extern int sysctlbyname(const char *, void *, size_t *, void *, size_t);
extern OSStatus AudioObjectCreate(uint32_t pluginID, uint32_t owner, uint32_t classID, uint32_t *outID);
/* IOKit has no public iOS headers; these are its real armv7 exports. */
extern CFMutableDictionaryRef IOServiceMatching(const char *name);
extern mach_port_t IOServiceGetMatchingService(mach_port_t master, CFDictionaryRef matching);
extern kern_return_t IOServiceOpen(mach_port_t service, task_port_t owner, uint32_t type, mach_port_t *connect);
extern kern_return_t IOServiceClose(mach_port_t connect);
extern kern_return_t IOObjectRelease(mach_port_t object);
extern kern_return_t IOConnectMapMemory(mach_port_t connect, uint32_t type, task_port_t task, vm_address_t *address, vm_size_t *size, uint32_t options);
extern kern_return_t IOConnectCallScalarMethod(mach_port_t connect, uint32_t selector, const uint64_t *in, uint32_t inCount, uint64_t *out, uint32_t *outCount);

#define FCC(a,b,c,d) ((uint32_t)(a)<<24|(uint32_t)(b)<<16|(uint32_t)(c)<<8|(uint32_t)(d))
/* 48000: the QDSP6 plays every PCM stream at the codec's 48 kHz, whatever rate the
 * stream was opened with (phone log 23 Dec: 10093 buffers of 1024 frames in 209-216 s,
 * 215 s at 48000, 234 s at 44100). iOS converts 44100 material itself. */
enum { RATE = 48000, PERIOD = 16384 /* zero time stamp period = 'fsiz', as BTAudio */, IO_FRAMES_MAX = 8192,
       LEAD = 4096, LEAD_MAX = 8192 /* frames (93, 186 ms) kept ahead of the DSP feed, which queues 93 ms more;
                                     * the longer one after the FIFO ran empty inside a sound */ };
enum { E_WHO = FCC('w','h','o','?'), E_SIZE = FCC('!','s','i','z'), E_OBJ = FCC('!','o','b','j'), E_UNOP = FCC('u','n','o','p'),
       E_WHAT = FCC('w','h','a','t') };

static struct {
	Host *host;
	uint32_t device, stream, control, input;   /* VirtualAudio needs an input stream on "Codec" */
	uint8_t *io;                    /* buffers handed to the host for one IO cycle: output, input */
	volatile int busy[2];
	/* software clock (BTAudio_Device::GetZeroTimeStamp) */
	volatile int running;
	uint64_t zeroHost, nextHost;
	double zeroSample, ticksPerFrame, offset0;
	int latched;
	/* kernel engine */
	mach_port_t connect;
	volatile uint32_t *shm;
	uint8_t *ring;
	uint32_t writePos, starts;
	uint32_t quiet, parked;         /* frames of silence in a row; 1 = DSP stopped because of it */
	int primed, tried;
	int64_t expect;                 /* sample time that follows the last write */
	uint64_t lastWrite;
	uint32_t lead, ringFrames;
	int early;                      /* the DSP is being opened: the sound waits in the ring from frame 0 on */
	double steer;                   /* clock correction in use */
	float volume[8];                /* by element: 0 master, 1 headphones, 4 speaker */
	uint32_t mute[8];               /* the same; [7] is 'dmut', the whole device */
	float micGain;                  /* dB that VirtualAudio sets for the microphone: only kept */
	uint32_t jack;                  /* 1: headphones, as iOS was told */
	int volumeSet;                  /* iOS has given the headphones a volume of their own */
	uint32_t micPos;
	int micFlow;                    /* 0 not reading, 1 waiting for enough frames, 2 reading */
} g;

/* The file may have 16384 bytes and its first two pages are full: tables and strings live in the half empty data page. */
#define ROOMY(type) __attribute__((section("__DATA,__data"))) type
static ROOMY(char) S_CHECK[] = "kern.leocheck", S_ENGINE[] = "IOS6LeoAudio", S_MODEL[] = "hw.model", S_VAR[] = "/private/var",
	S_VA[] = "VirtualAudio", S_CEL[] = "/Celestial";

/* ---- counters: words the kernel's "astat" prints ---- */
static uint32_t cleared;
static void count(uint32_t which, uint32_t n)
{
	g.shm[LEO_AUDIO_SHM_CLIENT + which] += n;
}
static void count_max(uint32_t which, uint32_t v)
{
	if (v > g.shm[LEO_AUDIO_SHM_CLIENT + which]) g.shm[LEO_AUDIO_SHM_CLIENT + which] = v;
}

/* ---- kernel engine ---- */
static void engine_connect(void)
{
	if (g.shm || g.tried) return;
	g.tried = 1;                    /* once per load: no service means "Null device" for good */
	CFMutableDictionaryRef match = IOServiceMatching(S_ENGINE);
	mach_port_t service = match ? IOServiceGetMatchingService(0, match) : 0;   /* consumes match */
	if (!service) return;
	mach_port_t connect = 0;
	kern_return_t kr = IOServiceOpen(service, mach_task_self(), 0, &connect);
	IOObjectRelease(service);
	if (kr || !connect) return;
	/* The stream is opened as 44100, the format that has always worked on the phone. Opened as 48000
	 * (24 Dec) the DSP stopped answering at a WRITE. It plays 48000 frames/s either way. */
	uint64_t in = 44100, out[4];
	uint32_t count = 4;
	vm_address_t address = 0;
	vm_size_t size = 0;
	if (IOConnectCallScalarMethod(connect, LEO_AUDIO_CALL_OPEN, &in, 1, out, &count) || count != 4 ||
	    out[1] < 16384 || (out[1] & (out[1] - 1)) ||
	    IOConnectMapMemory(connect, 0, mach_task_self(), &address, &size, 1 /* kIOMapAnywhere */) ||
	    size < LEO_AUDIO_SHM_HEADER_BYTES + out[1] * 4 || ((volatile uint32_t *)address)[LEO_AUDIO_SHM_MAGIC] != LEO_AUDIO_SHM_MAGIC_VALUE) {
		IOServiceClose(connect);
		return;
	}
	g.connect = connect;
	g.ringFrames = (uint32_t)out[1];
	g.ring = (uint8_t *)address + LEO_AUDIO_SHM_HEADER_BYTES;
	g.shm = (volatile uint32_t *)address;
}
static void engine_call(uint32_t selector, const uint64_t *in, uint32_t inCount)
{
	uint32_t count = 0;
	if (g.shm) (void)IOConnectCallScalarMethod(g.connect, selector, in, inCount, 0, &count);
}
static void engine_gain(void)
{
	uint32_t at = g.jack ? 1 : 4;
	float v = g.mute[0] | g.mute[at] | g.mute[7] ? 0.0f : g.volume[0] * g.volume[at];
	/* scalar volume -> linear gain; headphones: the same at the top, silent at 0, 11 dB less at the lowest step */
	float w = v;
	if (g.jack) w *= 0.25f + 0.75f * v;
	uint64_t gain = (uint64_t)(v * w * 32768.0f);
	if (gain > 32768) gain = 32768;
	engine_call(LEO_AUDIO_CALL_VOLUME, &gain, 1);
}
/* The headphone contact. Until 24 Dec nobody set g.jack: iOS took the plug for its
 * loudspeaker, and for that one VirtualAudio (N81: DSPReformatter, 'dmix') makes one
 * channel out of two and puts it on both sides. The kernel has the contact in
 * kern.leocheck after the first sound; without that the output of the last run counts.
 * Two equal answers in a row, half a second apart. Own thread: the host's IO thread and
 * its property calls must not wait for a route change. */
static void *jack_thread(void *none)
{
	static ROOMY(Address) where = { FCC('j','a','c','k'), FCC('o','u','t','p'), 0 };
	uint32_t before = 0;
	(void)none;
	for (;;) {
		struct leo_check_state s;
		size_t n = sizeof s;
		uint32_t now = g.shm[LEO_AUDIO_SHM_JACK];
		usleep(500000);
		if (!sysctlbyname(S_CHECK, &s, &n, 0, 0) && s.version == LEO_CHECK_VERSION && s.jack != LEO_JACK_UNKNOWN)
			now = s.jack == LEO_JACK_IN;
		if (now == before && now != g.jack) {
			if (!g.volumeSet) g.volume[1] = g.volume[4];    /* never louder than the loudspeaker was set */
			g.jack = now;
			engine_gain();
			g.host->propertiesChanged(g.host, g.device, 1, &where);
		}
		before = now;
	}
	return 0;
}
/* Consistent copy of the kernel's frame clock. */
static void engine_clock(uint32_t *done, uint64_t *host, uint32_t *fed)
{
	volatile uint32_t *h = g.shm;
	for (int i = 0; i < 8; i++) {
		uint32_t seq = h[LEO_AUDIO_SHM_SEQ];
		*done = h[LEO_AUDIO_SHM_DONE];
		*host = (uint64_t)h[LEO_AUDIO_SHM_HOST_HI] << 32 | h[LEO_AUDIO_SHM_HOST_LO];
		*fed = h[LEO_AUDIO_SHM_FED];
		if (!(seq & 1) && seq == h[LEO_AUDIO_SHM_SEQ]) return;
	}
}
static void ring_copy(const uint8_t *pcm, uint32_t frames)
{
	uint32_t at = g.writePos & (g.ringFrames - 1), first = g.ringFrames - at;
	if (first > frames) first = frames;
	memcpy(g.ring + at * 4, pcm, first * 4);
	memcpy(g.ring, pcm + first * 4, (frames - first) * 4);
	g.writePos += frames;
	g.shm[LEO_AUDIO_SHM_WRITE_END] = g.writePos;
}
static void ring_silence(uint32_t from, uint32_t frames)
{
	uint32_t at = from & (g.ringFrames - 1), first = g.ringFrames - at;
	if (first > frames) first = frames;
	memset(g.ring + at * 4, 0, first * 4);
	memset(g.ring, 0, (frames - first) * 4);
}
/* The ring is a FIFO, but its clock is the host's sample time: when the host
 * skips time (its IO thread was late), the same length of silence goes in, so
 * the distance to the DSP stays what it was and the skips cannot add up. */
static void engine_write(const uint8_t *pcm, uint32_t frames, const void *time)
{
	volatile uint32_t *h = g.shm;
	if (!h) return;
	/* LEO: the host keeps its IO running long after the last sound. After three
	 * seconds of silence the DSP stream is closed; the next sound opens it. */
	const uint32_t *word = (const uint32_t *)pcm;
	uint32_t n = 0;
	while (n < frames && !word[n]) n++;
	if (h[LEO_AUDIO_SHM_CLEAR] != cleared) {
		cleared = h[LEO_AUDIO_SHM_CLEAR];
		for (int i = 0; i < LEO_AUDIO_C_COUNT; i++) if (i != LEO_AUDIO_C_LEAD) h[LEO_AUDIO_SHM_CLIENT + i] = 0;
		h[LEO_AUDIO_SHM_CLIENT + LEO_AUDIO_C_MIN_AHEAD] = g.ringFrames;
		g.lastWrite = 0;
	}
	if (n < frames) {
		if (g.primed && g.quiet && g.quiet < RATE) count(LEO_AUDIO_C_HOLES, 1);
		g.quiet = 0;
		if (g.parked) { g.parked = 0; engine_call(LEO_AUDIO_CALL_START, 0, 0); }
	} else if (g.parked) return;
	else if ((g.quiet += frames) > 3 * RATE) { g.parked = 1; g.primed = 0; g.lead = LEAD; engine_call(LEO_AUDIO_CALL_STOP, 0, 0); return; }
	uint32_t state = h[LEO_AUDIO_SHM_STATE], starts = h[LEO_AUDIO_SHM_STARTS];
	if (state != LEO_AUDIO_STATE_RUNNING) {
		/* Opening the DSP takes longer than many system sounds last: keep the
		 * sound from its first frame; the new run starts reading at frame 0. */
		g.primed = 0;
		if (state != LEO_AUDIO_STATE_STARTING) { g.early = 0; return; }
		if (!g.early || starts != g.starts) {
			if (n == frames) { g.early = 0; h[LEO_AUDIO_SHM_WRITE_END] = 0; return; }   /* the new run must not start with the old one's frames */
			g.early = 1;
			g.starts = starts;
			ring_silence(0, 1024);
			g.writePos = 1024;
		}
		if (g.writePos + frames <= g.ringFrames - 2048) ring_copy(pcm, frames);
		return;
	}
	uint32_t done, fed;
	uint64_t host;
	engine_clock(&done, &host, &fed);
	int32_t ahead = (int32_t)(g.writePos - fed);
	int64_t sample = g.expect, jump = 0;
	if (time && (((const uint32_t *)time)[14] & 1)) {     /* AudioTimeStamp: mFlags, kAudioTimeStampSampleTimeValid */
		double s;
		memcpy(&s, time, 8);
		sample = (int64_t)s;
	}
	if (g.primed) {
		uint64_t now = mach_absolute_time();
		if (g.lastWrite) count_max(LEO_AUDIO_C_LATE_MAX, (uint32_t)((double)(now - g.lastWrite) / g.ticksPerFrame * (1e6 / RATE)));
		g.lastWrite = now;
		jump = sample - g.expect;
		if (jump > 0) { count(LEO_AUDIO_C_JUMPS, 1); count(LEO_AUDIO_C_JUMPED, (uint32_t)jump); }
		if (jump < 0) { count(LEO_AUDIO_C_BACK, 1); jump = 0; }
		if (starts == g.starts) {
			uint32_t low = ahead < 0 ? 0 : (uint32_t)ahead;
			if (low < h[LEO_AUDIO_SHM_CLIENT + LEO_AUDIO_C_MIN_AHEAD]) h[LEO_AUDIO_SHM_CLIENT + LEO_AUDIO_C_MIN_AHEAD] = low;
			if (ahead <= 0) g.lead = LEAD_MAX;
		}
	} else {
		g.lastWrite = 0;
		if (g.early && starts == g.starts + 1 && ahead > 0) {
			g.starts = starts;
			g.primed = 1;
			g.latched = 0;
			count(LEO_AUDIO_C_PRIMES, 1);
			h[LEO_AUDIO_SHM_CLIENT + LEO_AUDIO_C_EARLY] = g.writePos;
		}
	}
	g.early = 0;
	/* More than needed is waiting (a slow start, or gaps before): silence is left out until it is not. */
	if (g.primed && g.quiet > 2 * frames && ahead > (int32_t)(g.lead + frames)) { g.expect = sample + frames; return; }
	g.expect = sample + frames;
	count(LEO_AUDIO_C_CYCLES, 1);
	h[LEO_AUDIO_SHM_CLIENT + LEO_AUDIO_C_FRAMES] = frames;
	h[LEO_AUDIO_SHM_CLIENT + LEO_AUDIO_C_SAMPLE] = (uint32_t)sample;
	count_max(LEO_AUDIO_C_FRAMES_MAX, frames);
	if (!g.primed || starts != g.starts || ahead <= 0) {
		/* (re)start of the FIFO, or it ran empty: LEAD frames of silence first,
		 * so the DSP feed always finds whole periods */
		ring_silence(fed, g.lead + g.ringFrames / 16);
		g.writePos = fed + g.lead;
		g.starts = starts;
		g.primed = 1;
		g.latched = 0;
		ahead = (int32_t)g.lead;
		jump = 0;
		count(LEO_AUDIO_C_PRIMES, 1);
		h[LEO_AUDIO_SHM_CLIENT + LEO_AUDIO_C_LEAD] = g.lead;
	}
	if (jump > 0) {
		int64_t room = g.ringFrames - 2048 - (int64_t)frames - ahead;
		if (jump > room) jump = room;
		if (jump > 0) { ring_silence(g.writePos, (uint32_t)jump); g.writePos += (uint32_t)jump; ahead += (int32_t)jump; }
	}
	count_max(LEO_AUDIO_C_MAX_AHEAD, (uint32_t)ahead + frames);
	if ((uint32_t)ahead + frames > g.ringFrames - 2048) { count(LEO_AUDIO_C_DROPPED, 1); return; }   /* ring full: drop, never block */
	ring_copy(pcm, frames);
}

/* The kernel records from the first read until a second after the last one
 * (leo_mic=8000|16000); the host only reads the input for a client that uses it. */
static void mic_read(int16_t *out, uint32_t frames)
{
	volatile uint32_t *h = g.shm;
	if (!h) return;
	h[LEO_AUDIO_SHM_MIC_CLIENT]++;
	uint32_t offset = h[LEO_AUDIO_SHM_MIC_OFFSET], size = h[LEO_AUDIO_SHM_MIC_FRAMES], end = h[LEO_AUDIO_SHM_MIC_END];
	if (!offset) return;
	g.quiet = 0;                    /* silent output must not stop the engine: it carries the microphone */
	if (g.parked) { g.parked = 0; engine_call(LEO_AUDIO_CALL_START, 0, 0); }
	uint32_t have = end - g.micPos;
	if (h[LEO_AUDIO_SHM_MIC_STATE] != LEO_AUDIO_STATE_RUNNING) { g.micFlow = 0; return; }
	if (!g.micFlow || have > size - 2048) { g.micPos = end; g.micFlow = 1; return; }
	if (have < frames + (g.micFlow == 1 ? 3072 : 0)) { g.micFlow = 1; return; }
	g.micFlow = 2;
	const int16_t *ring = (const int16_t *)((const uint8_t *)h + offset);
	for (uint32_t i = 0; i < frames; i++) { int16_t v = ring[g.micPos++ & (size - 1)]; *out++ = v; *out++ = v; }
}

/* ---- software clock ---- */
static double nominal_ticks_per_frame(void)
{
	mach_timebase_info_data_t tb;
	mach_timebase_info(&tb);
	return 1e9 / RATE * tb.denom / tb.numer;
}
static void clock_start(void)
{
	g.ticksPerFrame = nominal_ticks_per_frame();
	g.zeroSample = 0;
	g.zeroHost = mach_absolute_time();
	g.nextHost = g.zeroHost + (uint64_t)(g.ticksPerFrame * PERIOD);
	g.latched = 0;
}
/* LEO: steer the software clock toward the DSP's own frame clock so the FIFO
 * neither fills nor drains (BTAudio does the same job in
 * CalculateAudioConsumptionRate). At most +-0.5 %; with two crystals it stays
 * near zero, and "astat" shows it. */
static double clock_period_ticks(void)
{
	double scale = 1.0;
	if (g.shm && g.primed && g.shm[LEO_AUDIO_SHM_STATE] == LEO_AUDIO_STATE_RUNNING) {
		uint32_t done, fed;
		uint64_t host;
		engine_clock(&done, &host, &fed);
		double kernel = (double)done + (double)(int64_t)(g.zeroHost - host) / g.ticksPerFrame;
		double offset = g.zeroSample - kernel;
		if (!g.latched || offset - g.offset0 > 4096.0 || offset - g.offset0 < -4096.0) { g.offset0 = offset; g.latched = 1; count(LEO_AUDIO_C_LATCHES, 1); }
		double correction = (offset - g.offset0) / PERIOD * 0.03125;
		if (correction > 0.005) correction = 0.005;
		if (correction < -0.005) correction = -0.005;
		/* slow and in steps of 50 ppm per period, because the music's pitch follows it: the reading has the jitter of the kernel's polling in it */
		if (correction > g.steer + 0.00005) correction = g.steer + 0.00005;
		if (correction < g.steer - 0.00005) correction = g.steer - 0.00005;
		g.steer = correction;
		int32_t ppm = (int32_t)(correction * 1e6);
		g.shm[LEO_AUDIO_SHM_CLIENT + LEO_AUDIO_C_PPM] = (uint32_t)ppm;
		count_max(LEO_AUDIO_C_PPM_MAX, (uint32_t)(ppm < 0 ? -ppm : ppm));
		scale += correction;            /* software clock ahead: longer period */
	}
	return g.ticksPerFrame * PERIOD * scale;
}

/* ---- the model VirtualAudio routes for ----
 * VirtualAudio 404.21 picks its routing tables by hw.model. "qsd8250,htcleo" is
 * not in its list: the first route change then fails with 'nort', and it leaves
 * its routing mutex locked. Inside this process only, its own hw.model query is
 * answered with the iPod touch 4 (speaker, headphones, no Apple baseband). The
 * callback runs before VirtualAudio's initialisers. */
extern uint32_t _dyld_image_count(void);
extern const char *_dyld_get_image_name(uint32_t);
extern const void *_dyld_get_image_header(uint32_t);
extern void _dyld_register_func_for_add_image(void (*)(const void *, intptr_t));
enum { VA_SYSCTL = 0x2295a0 /* lazy pointer */, VA_HWMODEL = 0x227912 /* the string */,
       VA_SETSIZE = 0x22a3d8 /* vtable slot of VirtualAudio_Device::Do_SetIOBufferFrameSize, then ::Do_SetQuietIOBufferFrameSize */,
       VA_SETSIZE_FN = 0x57a75, VA_SETQUIET_FN = 0x57bf9 };
static uint32_t va_slide;
static int model_sysctl(const char *name, void *old, size_t *length, void *new, size_t newLength)
{
#ifdef LEO_LOCKTRACE
	((void (*)(void))(uintptr_t)(va_slide + 0x86ed))();     /* its log settings, then full detail */
	((uint32_t *)(va_slide + 0x236980))[1] = ((uint32_t *)(va_slide + 0x236980))[2] = 5;
#endif
	if (!strcmp(name, S_MODEL) && old && length && *length >= 6) {
		memcpy(old, "N81AP", 6);
		*length = 6;
		return 0;
	}
	return sysctlbyname(name, old, length, new, newLength);
}
#ifdef LEO_LOCKTRACE
/* Test build only: VirtualAudio's own log at full detail, as text at
 * 0x28000004 (word 0 = length; read with the monitor's peek). */
#include <stdarg.h>
#include <stdio.h>
#undef vsnprintf
#define LT ((volatile uint32_t *)0x28000000)
static int lt_on;
static void lt_put(const char *p, uint32_t n)
{
	if (!lt_on) return;
	uint32_t at = __sync_fetch_and_add(LT, n);
	if (at + n < 0x7f000) memcpy((char *)0x28000004 + at, p, n);
}
static void lt_sel(uint32_t s, uint32_t e, uint32_t miss)
{
	char t[7] = { (char)(s >> 24), (char)(s >> 16), (char)(s >> 8), (char)s, (char)('0' + (e & 63)), miss ? '-' : '+', ' ' };
	lt_put(t, 7);
}
static int lt_print(char *out, size_t size, const char *format, va_list list)
{
	int r = vsnprintf(out, size, format, list);
	lt_put(out, strlen(out));
	lt_put("\n", 1);
	return r;
}
#endif
/* LEO: CoreAudio works in buffers of 1024 frames (23 ms) while the screen is on.
 * Its IO thread is often later than that on this CPU, and each time it then
 * leaves out about 100 ms of the sound. With 4096 frames (93 ms, what iOS itself
 * uses with the screen off) it has time to be late. */
static void set_buffer_size(void *device, uint32_t frames)
{
	((void (*)(void *, uint32_t))(uintptr_t)(va_slide + VA_SETSIZE_FN))(device, frames < 4096 ? 4096 : frames);
}
static void set_quiet_size(void *device, uint32_t frames)       /* the same while sound is running */
{
	((void (*)(void *, uint32_t))(uintptr_t)(va_slide + VA_SETQUIET_FN))(device, frames < 4096 ? 4096 : frames);
}
/* The recorder (Celestial, in this process) refuses to record, error -12670, while the volume has less free than a
 * reserve of 160 MB or more; our whole root volume has about 150 MB free. It asks for the reserve only while its own
 * variable is 0, so the value goes there: a recording may take REC_ROOM bytes. It looks again every second and ends
 * the recording by itself then, before the kernel's write buffer for the root volume (30 MB of RAM) is full. */
enum { REC_ROOM = 8 << 20, CEL_CHECK = 0x33d84680 /* _figrecorder_checkLowDiskSpaceAtPath */, CEL_RESERVE = 0x3992a260 };
extern int statfs64(const char *, void *);
static uint64_t *recReserve;
static void recorder_room(void)
{
	union { uint32_t bsize; uint64_t w[270]; } fs;      /* w[2] = free blocks */
	if (recReserve && !statfs64(S_VAR, &fs)) {
		uint64_t room = fs.w[2] * fs.bsize;
		*recReserve = room > 2 * REC_ROOM ? room - REC_ROOM : REC_ROOM;
	}
}
static void image_added(const void *mh, intptr_t slide)
{
	uint32_t i = 0, n = _dyld_image_count();
	while (i < n && _dyld_get_image_header(i) != mh) i++;
	if (i < n && strstr(_dyld_get_image_name(i), S_CEL) && *(const uint32_t *)(slide + CEL_CHECK) == 0xaf02b5b0)
		recReserve = (uint64_t *)(slide + CEL_RESERVE);
	if (va_slide || i == n || !strstr(_dyld_get_image_name(i), S_VA)) return;
	if (strcmp((const char *)(slide + VA_HWMODEL), S_MODEL)) return;   /* another version: leave it alone */
	va_slide = (uint32_t)slide;
	*(uint32_t *)(slide + VA_SYSCTL) = (uint32_t)(uintptr_t)model_sysctl;
	uint32_t *slot = (uint32_t *)(slide + VA_SETSIZE);
	if (slot[0] == va_slide + VA_SETSIZE_FN && slot[1] == va_slide + VA_SETQUIET_FN) {
		slot[0] = (uint32_t)(uintptr_t)set_buffer_size;
		slot[1] = (uint32_t)(uintptr_t)set_quiet_size;
	}
#ifdef LEO_LOCKTRACE
	*(uint32_t *)(slide + 0x2295bc) = (uint32_t)(uintptr_t)lt_print;
	lt_put("\nVA loaded\n", 11);
#endif
}

/* ---- plug-in entry points ---- */
OSStatus PhysicalDevicePlugIn_Teardown(void)
{
	Host *host = g.host;
	if (g.running) { g.running = 0; engine_call(LEO_AUDIO_CALL_STOP, 0, 0); }
	if (host && g.device) {
		host->objectsPublishedAndDied(host, g.device, 0, 0, 1, &g.stream);
		host->objectsPublishedAndDied(host, g.device, 0, 0, 1, &g.control);
		host->objectsPublishedAndDied(host, g.device, 0, 0, 1, &g.input);
		host->devicesDied(host, 1, &g.device);
	}
	g.device = g.stream = g.control = g.input = 0;
	g.io = 0;
	return 0;
}
OSStatus PhysicalDevicePlugIn_Initialize(Host *host)
{
	if (!host) return E_WHAT;
	g.host = host;
	g.lead = LEAD;
	g.volume[0] = g.volume[1] = g.volume[4] = 1.0f;
#ifdef LEO_LOCKTRACE
	vm_address_t at = 0x28000000;
	lt_on = !vm_allocate(mach_task_self(), &at, 0x80000, 0);
#endif
	_dyld_register_func_for_add_image(image_added);
	g.io = malloc(IO_FRAMES_MAX * 4 * 2);
	if (!g.io) return E_WHAT;
	OSStatus status = AudioObjectCreate(host->pluginID, 1 /* system object */, FCC('r','d','e','v') /* physical: only these are in 'rdv#', which VirtualAudio reads */, &g.device);
	if (!status) status = AudioObjectCreate(host->pluginID, g.device, FCC('a','s','t','r'), &g.stream);
	if (!status) status = AudioObjectCreate(host->pluginID, g.device, FCC('d','s','r','c'), &g.control);
	if (!status) status = AudioObjectCreate(host->pluginID, g.device, FCC('a','s','t','r'), &g.input);
	if (status) { PhysicalDevicePlugIn_Teardown(); return status; }
	host->devicesCreated(host, 1, &g.device);
	host->objectsPublishedAndDied(host, g.device, 1, &g.stream, 0, 0);
	host->objectsPublishedAndDied(host, g.device, 1, &g.control, 0, 0);
	host->objectsPublishedAndDied(host, g.device, 1, &g.input, 0, 0);
	return 0;
}
OSStatus PhysicalDevicePlugIn_PerformDeviceConfigChange(uint32_t device, void *info)
{
	(void)device; (void)info;
	return 0;
}

static ROOMY(uint32_t) zeros[] = { FCC('c','e','l','m'), FCC('c','l','k','d'), FCC('d','f','l','t'), FCC('g','o','n','e'), FCC('i','s','u','b'),
	FCC('l','c','d','v'), FCC('l','c','s','d'), FCC('l','c','s','v'), FCC('l','t','n','c'), FCC('m','d','d','#'), FCC('m','d','d','s'),
	FCC('p','l','u','g'), FCC('s','a','f','t'), FCC('s','c','h','n'), FCC('s','f','l','t'), FCC('s','m','u','t'),
	FCC('s','o','l','o'), FCC('v','2','d','b'), 0 };
static ROOMY(uint32_t) ones[] = { FCC('h','i','d','n'), FCC('l','i','v','n'), FCC('s','c','a','i'), FCC('s','c','c','i'), 0 };
static int in_list(const uint32_t *list, uint32_t selector)
{
	for (; *list; list++) if (*list == selector) return 1;
	return 0;
}
static void format(void *p)
{
	uint32_t *w = p;
	double rate = RATE;
	memcpy(p, &rate, 8);
	w[2] = FCC('l','p','c','m'); w[3] = 12 /* signed integer, packed */; w[4] = 4; w[5] = 1; w[6] = 4; w[7] = 2; w[8] = 16; w[9] = 0;
}
static CFStringRef bundle_path(void)
{
	CFStringRef path = 0;
	CFBundleRef bundle = CFBundleGetBundleWithIdentifier(CFSTR(LEO_BUNDLE_ID));
	CFURLRef url = bundle ? CFBundleCopyBundleURL(bundle) : 0;
	if (url) { path = CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle); CFRelease(url); }
	return path;
}
/* Value into v (at most 64 bytes); returns its size, or -1 unknown, -2 wrong object. */
static int value(uint32_t object, const Address *a, void *v)
{
	uint32_t *w = v, s = a->selector;
	double d;
	memset(v, 0, 64);
	/* Codec elements: 0 master, 1 headphones, 2 line out, 3 receiver, 4 built-in speaker.
	 * VirtualAudio makes one port for each element that has a volume. */
	/* The microphone needs a dB gain too: the route table asks for up to +32 dB. Without one VirtualAudio takes an empty
	 * control (0..0 dB), refuses every route with a microphone and the recorder ends at once with -10851. */
	if (a->scope == FCC('i','n','p','t') && !a->element && object == g.device) {
		if (s == FCC('v','o','l','d')) { memcpy(v, &g.micGain, 4); return 4; }
		if (s == FCC('v','d','b','#')) { double r[2] = { -96.0, 96.0 }; memcpy(v, r, 16); return 16; }
	}
	if ((s == FCC('v','o','l','m') || s == FCC('m','u','t','e') || s == FCC('v','o','l','d') || s == FCC('v','d','b','#')) &&
	    (a->scope == FCC('i','n','p','t') || (a->element > 1 && a->element != 4))) return -1;
	if (in_list(zeros, s)) return 4;
	if (in_list(ones, s)) { w[0] = 1; return 4; }
	switch (s) {
	case FCC('a','k','i','n'): return 0;
	case FCC('s','s','c','#'): case FCC('s','s','r','c'): w[0] = a->scope == FCC('i','n','p','t') ? FCC('i','m','i','c') : 1; return 4;   /* built-in microphone */
	case FCC('s','d','i','r'): w[0] = object == g.input; return 4;
	case FCC('s','a','c','t'): return 4;   /* 0 as Null: with 1 VirtualAudio and the HAL deadlock at start (tested) */
	case FCC('g','o','i','n'): w[0] = g.running; return 4;                    /* LEO: Null says 0 */
	case FCC('m','u','t','e'): w[0] = g.mute[a->element & 7]; return 4;                               /* LEO: Null says 1 */
	case FCC('v','o','l','m'): memcpy(v, &g.volume[a->element & 7], 4); return 4;                     /* LEO: Null says 0 */
	case FCC('d','m','u','t'): w[0] = g.mute[7]; return 4;
	case FCC('v','o','l','d'): { float f = (g.volume[a->element & 7] - 1.0f) * 30.0f; memcpy(v, &f, 4); return 4; }   /* scalar 0..1 = -30..0 dB */
	case FCC('j','a','c','k'): if (a->scope != FCC('o','u','t','p')) return -1; w[0] = g.jack; return 4;   /* 1: headphones in */
	case FCC('a','s','r','t'): case FCC('n','s','r','t'): d = RATE; memcpy(v, &d, 8); return 8;
	case FCC('n','s','r','#'): d = RATE; memcpy(v, &d, 8); memcpy(w + 2, &d, 8); return 16;
	case FCC('b','c','l','s'): if (object != g.control) return -2; w[0] = FCC('s','l','c','t'); return 4;
	case FCC('c','l','a','s'): w[0] = object == g.device ? FCC('r','d','e','v') : object == g.control ? FCC('d','s','r','c') : FCC('a','s','t','r');
		return 4;
	case FCC('c','s','c','p'): w[0] = object == g.control ? FCC('o','u','t','p') : FCC('g','l','o','b'); return 4;
	case FCC('d','c','h','2'): w[1] = 1; return 8;
	case FCC('f','s','i','z'): w[0] = PERIOD; return 4;                               /* LEO: Null 11025, BTAudio 16384 */
	case FCC('l','m','a','k'): w[0] = (uint32_t)CFSTR("Apple Inc."); return 4;
	case FCC('l','n','a','m'): if (object != g.device) return -2; /* fall through */
	case FCC('u','i','d',' '): case FCC('m','u','i','d'): case FCC('s','c','i','n'): w[0] = (uint32_t)CFSTR(LEO_DEVICE_UID); return 4;
	case FCC('n','a','m','e'): memcpy(v, LEO_DEVICE_UID, sizeof(LEO_DEVICE_UID)); return sizeof(LEO_DEVICE_UID);
	case FCC('o','i','n','k'): w[0] = 0xffffffffU; return 4;
	case FCC('o','w','n','d'): if (object != g.device) return -2; w[0] = g.input; w[1] = g.stream; w[2] = g.control; return 12;
	case FCC('p','f','t',' '): case FCC('s','f','m','t'): format(v); return 40;
	case FCC('p','f','t','a'): case FCC('s','f','m','a'): format(v); d = RATE; memcpy(w + 10, &d, 8); memcpy(w + 12, &d, 8); return 56;
	case FCC('r','s','r','c'): w[0] = (uint32_t)bundle_path(); return 4;
	case FCC('s','l','a','y'): w[0] = 1; w[1] = 2; return 16;
	case FCC('s','p','a','n'): w[0] = 0x3f000000; return 4;                           /* 0.5f */
	case FCC('s','r','n','d'): w[0] = 0x650002; w[2] = 2; w[3] = 1; w[8] = 2; return 52;  /* stereo layout */
	case FCC('s','t','m','#'): w[0] = a->scope == FCC('o','u','t','p') ? g.stream : g.input; w[1] = g.stream;
		return a->scope == FCC('g','l','o','b') ? 8 : 4;
	case FCC('t','e','r','m'): w[0] = object == g.input ? FCC('m','i','c','r') : FCC('s','p','k','r'); return 4;
	case FCC('t','r','a','n'): w[0] = LEO_TRANSPORT; return 4;
	case FCC('v','d','b','#'): d = -30.0; memcpy(v, &d, 8); return 16;
	}
	return -1;
}
/* LEO: Null says 0 to everything. VirtualAudio builds its speaker, headphone
 * and microphone ports from these answers; with none it has no route at all. */
uint8_t PhysicalDevicePlugIn_ObjectHasProperty(uint32_t object, const Address *address)
{
	uint32_t v[16];
	if (!address) return 0;
	if (address->selector == FCC('l','s','c','n') || address->selector == FCC('r','s','r','c')) return 1;
	int n = value(object, address, v);
#ifdef LEO_LOCKTRACE
	lt_sel(address->selector, address->element + 16, n < 0);
#endif
	return n >= 0;
}
OSStatus PhysicalDevicePlugIn_ObjectGetPropertyDataSize(uint32_t object, const Address *address, uint32_t qualifierSize,
	const void *qualifier, uint32_t *size)
{
	uint32_t v[16];
	(void)qualifierSize; (void)qualifier;
	if (!address) return E_WHO;
	int n = address->selector == FCC('l','s','c','n') ? 16 : value(object, address, v);
#ifdef LEO_LOCKTRACE
	lt_sel(address->selector, address->element, n < 0);
#endif
	if (n < 0) return n == -2 ? E_OBJ : E_WHO;
	if (address->selector == FCC('r','s','r','c') && v[0]) CFRelease((CFTypeRef)v[0]);
	if (size) *size = (uint32_t)n;
	return 0;
}
OSStatus PhysicalDevicePlugIn_ObjectGetPropertyData(uint32_t object, const Address *address, uint32_t qualifierSize,
	const void *qualifier, uint32_t *ioSize, void *data)
{
	uint32_t v[16];
	(void)qualifierSize; (void)qualifier;
	if (!address || !ioSize) return E_WHO;
	if (address->selector == FCC('l','s','c','n')) {   /* AudioValueTranslation: output is a CFString */
		if (*ioSize < 16 || !data) return E_SIZE;
		void *out = ((void **)data)[2];
		if (out && ((uint32_t *)data)[3] >= 4) *(CFStringRef *)out = CFSTR(LEO_DEVICE_UID);
		*ioSize = 16;
		return 0;
	}
	int n = value(object, address, v);
	if (n < 0) return n == -2 ? E_OBJ : E_WHO;
	if (*ioSize < (uint32_t)n || (n && !data)) {
		if (address->selector == FCC('r','s','r','c') && v[0]) CFRelease((CFTypeRef)v[0]);
		return E_SIZE;
	}
	memcpy(data, v, (size_t)n);
	*ioSize = (uint32_t)n;
	return 0;
}
static ROOMY(uint32_t) settable[] = { FCC('d','m','u','t'), FCC('a','s','r','t'), FCC('c','d','f','t'), FCC('c','s','r','c'), FCC('g','o','i','n'), FCC('i','s','u','b'),
	FCC('l','c','s','v'), FCC('l','i','s','a'), FCC('l','i','s','r'), FCC('m','d','d','s'), FCC('m','u','t','e'), FCC('n','s','r','t'),
	FCC('o','i','n','k'), FCC('p','f','t',' '), FCC('s','a','c','t'), FCC('s','c','c','i'), FCC('s','f','m','t'), FCC('s','m','u','t'),
	FCC('s','o','l','o'), FCC('s','p','a','n'), FCC('s','s','r','c'), FCC('s','v','l','d'), FCC('v','o','l','d'), FCC('s','v','l','m'),
	FCC('v','o','l','m'), 0 };
OSStatus PhysicalDevicePlugIn_ObjectIsPropertySettable(uint32_t object, const Address *address, uint8_t *out)
{
	(void)object;
	if (!address || !out) return E_WHO;
	*out = (uint8_t)in_list(settable, address->selector);
	return 0;
}
OSStatus PhysicalDevicePlugIn_ObjectSetPropertyData(uint32_t object, const Address *address, uint32_t qualifierSize,
	const void *qualifier, uint32_t size, const void *data)
{
	(void)object; (void)qualifierSize; (void)qualifier;
	if (!address) return E_WHO;
	uint32_t s = address->selector, word = 0;
#ifdef LEO_LOCKTRACE
	lt_sel(s, address->element + 32, size == 4 && data ? !*(const uint32_t *)data : 0);   /* a set: P + element, + nonzero, - zero */
#endif
	if (!in_list(settable, s)) return E_WHO;
	if (s == FCC('a','s','r','t') || s == FCC('n','s','r','t')) return size == 8 ? 0 : E_SIZE;
	if (size != 4 || !data) return 0;
	memcpy(&word, data, 4);
	if (address->scope == FCC('i','n','p','t') && s != FCC('g','o','i','n')) {   /* the microphone's own: never the speaker's */
		if (s == FCC('v','o','l','d')) memcpy(&g.micGain, data, 4);
	} else if (s == FCC('g','o','i','n')) {
		if (word && !g.running) {
			engine_connect();
			recorder_room();
			g.primed = 0;
			g.quiet = g.parked = 0;
			clock_start();
			g.running = 1;
			engine_gain();
			engine_call(LEO_AUDIO_CALL_START, 0, 0);
			pthread_t t;
			if (g.shm && g.tried == 1 && !pthread_create(&t, 0, jack_thread, 0)) g.tried = 2;
		} else if (!word && g.running) {
			g.running = 0;
			engine_call(LEO_AUDIO_CALL_STOP, 0, 0);
		}
	} else if (s == FCC('m','u','t','e')) {
		g.mute[address->element & 7] = word;
		engine_gain();
	} else if (s == FCC('d','m','u','t')) {
		g.mute[7] = word;
		engine_gain();
	} else if (s == FCC('v','o','l','m') || s == FCC('v','o','l','d')) {   /* VirtualAudio sets the dB one */
		float f;
		memcpy(&f, data, 4);
		if (s == FCC('v','o','l','d')) f = f <= -30.0f ? 0.0f : 1.0f + f / 30.0f;
		if (f >= 0.0f && f <= 1.0f) { g.volume[address->element & 7] = f; if (address->element == 1) g.volumeSet = 1; engine_gain(); }
	}
	return 0;
}
OSStatus PhysicalDevicePlugIn_GetZeroTimeStamp(uint32_t device, double *sampleTime, uint64_t *hostTime, uint64_t *seed)
{
	(void)device;
	if (g.running) {
		uint64_t now = mach_absolute_time();
		for (int i = 0; i < 64 && now >= g.nextHost; i++) {
			g.zeroHost = g.nextHost;
			g.zeroSample += PERIOD;
			g.nextHost += (uint64_t)clock_period_ticks();
		}
	}
	if (sampleTime) *sampleTime = g.zeroSample;
	if (hostTime) *hostTime = g.zeroHost;
	if (seed) *seed = 0;
	return 0;
}
OSStatus PhysicalDevicePlugIn_BeginIOCycle(uint32_t device, uint32_t frames, const void *t1, const void *t2, double a, double b)
{
	(void)device; (void)frames; (void)t1; (void)t2; (void)a; (void)b;
	return 0;
}
OSStatus PhysicalDevicePlugIn_EndIOCycle(uint32_t device, uint32_t frames, const void *t1, const void *t2, double a, double b)
{
	(void)device; (void)frames; (void)t1; (void)t2; (void)a; (void)b;
	return 0;
}
OSStatus PhysicalDevicePlugIn_AcquireIOBufferForStream(uint32_t device, uint32_t stream, uint32_t frames, const void *time,
	double a, double b, void **buffer)
{
	int in = stream == g.input;
	(void)device; (void)time; (void)a; (void)b;
	if (g.busy[in] || frames > IO_FRAMES_MAX || !g.io || !buffer) return E_UNOP;
	g.busy[in] = 1;
	*buffer = g.io + in * IO_FRAMES_MAX * 4;
	return 0;
}
OSStatus PhysicalDevicePlugIn_ReleaseIOBufferForStream(uint32_t device, uint32_t stream, uint32_t frames, const void *time,
	double a, double b, void *buffer)
{
	(void)device; (void)frames; (void)time; (void)a; (void)b; (void)buffer;
	g.busy[stream == g.input] = 0;
	return 0;
}
OSStatus PhysicalDevicePlugIn_ReadFromStream(uint32_t device, uint32_t stream, uint32_t frames, const void *time,
	double a, double b, void *buffer)
{
	(void)device; (void)stream; (void)time; (void)a; (void)b;
	if (buffer && frames <= IO_FRAMES_MAX) {
		memset(buffer, 0, frames * 4);
		if (g.running) mic_read(buffer, frames);
	}
	return 0;
}
OSStatus PhysicalDevicePlugIn_WriteToStream(uint32_t device, uint32_t stream, uint32_t frames, const void *time,
	double a, double b, void *buffer)
{
	(void)device; (void)stream; (void)a; (void)b;
	if (g.running && buffer && frames && frames <= IO_FRAMES_MAX) engine_write(buffer, frames, time);
	return 0;
}
