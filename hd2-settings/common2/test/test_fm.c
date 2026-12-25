#include <stdio.h>
#include "hd2s_fm.h"
static int fails;
static void is(const char *name, struct hd2s_fm f, int receiver, int path, int modem, int next)
{
	int r = hd2s_fm_receiver(&f), p = hd2s_fm_path(&f), m = hd2s_fm_modem(&f), n = hd2s_fm_next(&f, 1);
	if (r != receiver || p != path || m != modem || n != next) { printf("FAILED %s: %d %d %d %d\n", name, r, p, m, n); ++fails; }
}
#define F(...) (struct hd2s_fm){ __VA_ARGS__ }
int main(void)
{
	enum { OLD = FM_H_STATE, NEW = FM_H_STATE | FM_H_PATH | FM_H_MAILBOX };
	is("off", F(.has = OLD), FM_C_OFF, FM_P_OFF, FM_M_NOT_TOLD, FM_N_OPEN_APP);
	is("off, unplugged", F(.has = OLD, .jack = 1), FM_C_OFF, FM_P_OFF, FM_M_NOT_TOLD, FM_N_OPEN_PLUG);
	is("starting", F(.has = OLD, .state = 1, .jack = 2, .starting = 20), FM_C_STARTS, FM_P_WAITS, FM_M_NOT_TOLD, FM_N_WAIT);
	is("starting for ever", F(.has = OLD, .state = 1, .jack = 2, .starting = 61), FM_C_SILENT, FM_P_WAITS, FM_M_NOT_TOLD, FM_N_CHIP);
	is("on, old kernel", F(.has = OLD, .state = 2, .jack = 2), FM_C_ANSWERS, FM_P_OPEN, FM_M_NOT_TOLD, FM_N_GOOD);
	is("on, new kernel", F(.has = NEW, .state = 2, .jack = 2, .path = 1, .aux = 0x11c, .serial = 5, .check = 5), FM_C_ANSWERS, FM_P_OPEN, FM_M_RUNS, FM_N_GOOD);
	is("on, path not yet", F(.has = NEW, .state = 2, .jack = 2), FM_C_ANSWERS, FM_P_WAITS, FM_M_RUNS, FM_N_WAIT);
	is("aux refused", F(.has = NEW, .state = 2, .jack = 2, .path = 1, .aux = 0x31c), FM_C_ANSWERS, FM_P_NOT_JOINED, FM_M_RUNS, FM_N_AUX);
	is("error 3", F(.has = OLD, .state = 2, .error = 3, .jack = 1), FM_C_ANSWERS, FM_P_NOT_JOINED, FM_M_NOT_TOLD, FM_N_AUX);
	is("error 3, modem stopped", F(.has = NEW, .state = 2, .error = 3, .path = 1, .modem = 0x40), FM_C_ANSWERS, FM_P_NOT_JOINED, FM_M_STOPPED, FM_N_STOPPED);
	is("error 2", F(.has = OLD, .state = 2, .error = 2, .jack = 2), FM_C_ANSWERS, FM_P_CLOSED, FM_M_NOT_TOLD, FM_N_SOUND);
	is("error 1, given up", F(.has = OLD, .error = 1, .jack = 2), FM_C_SILENT, FM_P_OFF, FM_M_NOT_TOLD, FM_N_CHIP);
	is("unplugged", F(.has = OLD, .state = 2, .jack = 1), FM_C_ANSWERS, FM_P_OPEN, FM_M_NOT_TOLD, FM_N_PLUG);
	is("searching", F(.has = OLD, .state = 4, .jack = 2), FM_C_ANSWERS, FM_P_OPEN, FM_M_NOT_TOLD, FM_N_WAIT);
	is("nothing found", F(.has = OLD, .state = 2, .jack = 2, .nofind = 1), FM_C_ANSWERS, FM_P_OPEN, FM_M_NOT_TOLD, FM_N_NOFIND);
	is("muted", F(.has = OLD, .state = 2, .jack = 2, .mute = 1), FM_C_ANSWERS, FM_P_OPEN, FM_M_NOT_TOLD, FM_N_MUTED);
	is("modem busy", F(.has = NEW, .waits = 2), FM_C_OFF, FM_P_OFF, FM_M_BUSY, FM_N_OPEN_APP);
	is("one look busy", F(.has = NEW, .waits = 1), FM_C_OFF, FM_P_OFF, FM_M_RUNS, FM_N_OPEN_APP);
	struct hd2s_fm none = { 0 };
	if (hd2s_fm_next(&none, 0) != FM_N_NO_APP) { puts("FAILED no app"); ++fails; }
	puts(fails ? "FM page: FAILED" : "FM page: 19 cases good");
	return fails != 0;
}
