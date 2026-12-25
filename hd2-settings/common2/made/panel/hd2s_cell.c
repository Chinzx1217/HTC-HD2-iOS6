#include <stdio.h>
#include "hd2s_cell.h"

int hd2s_cell_radio(const struct leo_cell_state *s)
{
	if (s->radio_allowed) return CELL_R_ON;
	if (s->radio != LEO_CELL_RADIO_ON) return CELL_R_OFF;
	return s->verdict == LEO_CELL_V_OFF_FAILED ? CELL_R_STUCK : CELL_R_STOPS;
}

int hd2s_cell_test(const struct leo_cell_state *s)
{
	if (s->testing) return CELL_T_RUNS;
	return s->verdict < LEO_CELL_V_END ? (int)s->verdict : LEO_CELL_V_NONE;
}

static int there(unsigned reg) { return reg == LEO_CELL_REG_HOME || reg == LEO_CELL_REG_ROAMING; }
int hd2s_cell_access(const struct leo_cell_state *s)
{
	if (s->radio != LEO_CELL_RADIO_ON || !(there(s->voice) || there(s->data)) || s->access > LEO_CELL_ACCESS_HSPA) return LEO_CELL_ACCESS_NONE;
	return (int)s->access;
}

int hd2s_cell_sim(const struct leo_cell_state *s)
{
	if (s->age < 0) return CELL_SIM_WAITS;
	switch (s->sim) {
	case LEO_CELL_SIM_READY: return CELL_SIM_READY;
	case LEO_CELL_SIM_NONE: return CELL_SIM_NONE;
	case LEO_CELL_SIM_NEEDS_PIN: case LEO_CELL_SIM_NEEDS_PUK: return CELL_SIM_LOCKED;
	case LEO_CELL_SIM_REFUSED: return CELL_SIM_BAD;
	}
	return CELL_SIM_WAITS;
}

int hd2s_cell_state(const struct leo_cell_state *s, unsigned says, int on)
{
	static const int sims[CELL_SIM_END] = { 0, 0, CELL_S_NO_SIM, CELL_S_LOCKED, CELL_S_BAD_SIM };
	int sim = hd2s_cell_sim(s);
	if (says & HD2S_CELL_PLANE) return CELL_S_PLANE;
	if (s->link == LEO_CELL_LINK_UP) return says & HD2S_CELL_UP ? CELL_S_CONNECTED : CELL_S_CONNECTS;
	if (s->link == LEO_CELL_LINK_DIALLING || s->link == LEO_CELL_LINK_LOGIN) return CELL_S_CONNECTS;
	if (!on) return CELL_S_OFF;
	if (says & HD2S_CELL_WIFI) return CELL_S_ON_WIFI;
	if (s->age < 0) return CELL_S_WAITS;
	if (s->radio == LEO_CELL_RADIO_OFF) return CELL_S_RADIO_OFF;
	if (sims[sim]) return sims[sim];
	if (!s->apn_set) return CELL_S_NO_APN;
	switch (s->link_error) {
	case LEO_CELL_E_NONE: return CELL_S_CONNECTS;
	case LEO_CELL_E_RADIO_OFF: return CELL_S_RADIO_OFF;
	case LEO_CELL_E_SIM: return CELL_S_BAD_SIM;
	case LEO_CELL_E_NOT_REGISTERED: return CELL_S_NO_NETWORK;
	case LEO_CELL_E_ROAMING: return CELL_S_ROAMING;
	case LEO_CELL_E_NO_APN: return CELL_S_NO_APN;
	case LEO_CELL_E_LOGIN: return CELL_S_LOGIN;
	}
	return CELL_S_FAILED;
}

int hd2s_cell_text(const char *in, char *out, unsigned size)
{
	unsigned n = 0, i;
	while (*in == ' ') ++in;
	while (in[n]) ++n;
	while (n && in[n - 1] == ' ') --n;
	if (!size || n >= size) return 0;
	for (i = 0; i < n; ++i) {
		char c = in[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' || c == '@' || c == '+')) return 0;
		out[i] = c;
	}
	for (; i < size; ++i) out[i] = 0;
	return 1;
}

long long hd2s_cell_used(long long before, long long now, const struct leo_cell_state *s)
{
	long long kernel = (long long)s->in_kb + s->out_kb, all = before + kernel;
	if (kernel < now) all += now;               /* leo-cell has not yet written after this start of the phone */
	return all < 0 ? 0 : all;
}

void hd2s_cell_amount(long long kb, char *out, unsigned size)
{
	if (kb < 1024) (void)snprintf(out, size, "%d KB", (int)kb);
	else if (kb < 1024 * 1024) (void)snprintf(out, size, "%d.%d MB", (int)(kb / 1024), (int)(kb % 1024 * 10 / 1024));
	else (void)snprintf(out, size, "%d.%02d GB", (int)(kb / 1048576), (int)(kb % 1048576 * 100 / 1048576));
}
