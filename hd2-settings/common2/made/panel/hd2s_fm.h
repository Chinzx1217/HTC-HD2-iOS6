#ifndef HD2S_FM_H
#define HD2S_FM_H
/* What the page "FM Radio" says. The numbers are properties of the kernel service "leo-fm" (fm\src\IOS6LeoFM.h); has: bits of the
 * fields the kernel gave, because path, aux, serial, check and modem come only with fm\fix_page.py. */
enum { FM_H_STATE = 1, FM_H_PATH = 2, FM_H_MAILBOX = 4 };
enum { FM_STATE_OFF, FM_STATE_STARTING, FM_STATE_ON, FM_STATE_TUNING, FM_STATE_SEEKING };
enum { FM_ERROR_CHIP = 1, FM_ERROR_SOUND, FM_ERROR_AUX };
enum { FM_JACK_UNKNOWN, FM_JACK_OUT, FM_JACK_IN };
struct hd2s_fm {
	unsigned has, state, error, jack, khz, nofind, mute, path, aux, serial, check, modem;
	int signal;
	unsigned starting;                      /* seconds it has been starting while this page looked */
	unsigned waits;                         /* looks one after the other with a command the modem has not finished */
};
enum { FM_C_OFF, FM_C_STARTS, FM_C_ANSWERS, FM_C_SILENT, FM_C_END };                    /* receiver */
enum { FM_P_OFF, FM_P_WAITS, FM_P_OPEN, FM_P_CLOSED, FM_P_NOT_JOINED, FM_P_END };       /* sound path */
enum { FM_M_NOT_TOLD, FM_M_RUNS, FM_M_BUSY, FM_M_STOPPED, FM_M_END };                   /* modem */
enum { FM_N_NO_APP, FM_N_STOPPED, FM_N_CHIP, FM_N_SOUND, FM_N_AUX, FM_N_OPEN_APP, FM_N_OPEN_PLUG, FM_N_WAIT, FM_N_PLUG, FM_N_MUTED, FM_N_NOFIND, FM_N_GOOD, FM_N_END };
int hd2s_fm_receiver(const struct hd2s_fm *f);
int hd2s_fm_path(const struct hd2s_fm *f);
int hd2s_fm_modem(const struct hd2s_fm *f);
int hd2s_fm_next(const struct hd2s_fm *f, int app);
#endif
