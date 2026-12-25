#include "hd2s_fm.h"

enum { STARTS_AT_MOST = 60, AUX_COMMAND = 0x1c, AUX_REFUSED = 0x200, MODEM_IN_RESET = 0x40 };

static int runs(const struct hd2s_fm *f) { return f->state >= FM_STATE_ON && f->state <= FM_STATE_SEEKING; }

int hd2s_fm_receiver(const struct hd2s_fm *f)
{
	if (f->error == FM_ERROR_CHIP || (f->state == FM_STATE_STARTING && f->starting > STARTS_AT_MOST)) return FM_C_SILENT;
	return runs(f) ? FM_C_ANSWERS : f->state == FM_STATE_STARTING ? FM_C_STARTS : FM_C_OFF;
}
int hd2s_fm_path(const struct hd2s_fm *f)
{
	if (f->error == FM_ERROR_SOUND) return FM_P_CLOSED;
	if (f->error == FM_ERROR_AUX) return FM_P_NOT_JOINED;
	if (f->state == FM_STATE_OFF || f->error == FM_ERROR_CHIP) return FM_P_OFF;
	if (!runs(f)) return FM_P_WAITS;
	if (!(f->has & FM_H_PATH)) return FM_P_OPEN;            /* no error is all that this kernel tells */
	if (!f->path) return FM_P_WAITS;
	return (f->aux & 0xff) == AUX_COMMAND && !(f->aux & AUX_REFUSED) ? FM_P_OPEN : FM_P_NOT_JOINED;
}
int hd2s_fm_modem(const struct hd2s_fm *f)
{
	if (!(f->has & FM_H_MAILBOX)) return FM_M_NOT_TOLD;
	if (f->modem & MODEM_IN_RESET) return FM_M_STOPPED;
	return f->waits > 1 ? FM_M_BUSY : FM_M_RUNS;
}
int hd2s_fm_next(const struct hd2s_fm *f, int app)
{
	int receiver = hd2s_fm_receiver(f), path = hd2s_fm_path(f);
	int trouble = receiver == FM_C_SILENT || path == FM_P_CLOSED || path == FM_P_NOT_JOINED;
	if (trouble && hd2s_fm_modem(f) == FM_M_STOPPED) return FM_N_STOPPED;
	if (receiver == FM_C_SILENT) return FM_N_CHIP;
	if (path == FM_P_CLOSED) return FM_N_SOUND;
	if (path == FM_P_NOT_JOINED) return FM_N_AUX;
	if (f->state == FM_STATE_OFF) return !app ? FM_N_NO_APP : f->jack == FM_JACK_OUT ? FM_N_OPEN_PLUG : FM_N_OPEN_APP;
	if (f->jack == FM_JACK_OUT) return FM_N_PLUG;           /* also while it starts: without the cable nothing is heard */
	if (f->state != FM_STATE_ON || path != FM_P_OPEN) return FM_N_WAIT;
	return f->nofind ? FM_N_NOFIND : f->mute ? FM_N_MUTED : FM_N_GOOD;
}
