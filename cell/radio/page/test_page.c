/* PC test of hd2s_cell.c with the model of the modem side */
#include "modem_model.h"
#include "hd2s_cell.h"
static int fails;
#define OK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
static int state(unsigned says, int on) { return hd2s_cell_state(&modem.s, says, on); }
static const char *amount(long long kb) { static char t[24]; hd2s_cell_amount(kb, t, sizeof t); return t; }

int main(void)
{
	(void)modem_second;
	modem_new(2);
	OK(state(1, 0) == CELL_S_OFF && state(1 | 8, 1) == CELL_S_ON_WIFI && state(1, 1) == CELL_S_WAITS && state(16, 1) == CELL_S_PLANE);
	OK(hd2s_cell_sim(&modem.s) == CELL_SIM_WAITS);
	modem.s.age = 1;
	OK(state(1, 1) == CELL_S_NO_APN && hd2s_cell_sim(&modem.s) == CELL_SIM_READY);
	struct leo_cell_set set = { LEO_CELL_VERSION, LEO_CELL_APN, 0, "internet", "", "" };
	OK(!modem_set(&set) && state(1, 1) == CELL_S_CONNECTS);
	const struct { int error, shown; } e[] = { { LEO_CELL_E_NOT_REGISTERED, CELL_S_NO_NETWORK }, { LEO_CELL_E_ROAMING, CELL_S_ROAMING }, { LEO_CELL_E_LOGIN, CELL_S_LOGIN },
		{ LEO_CELL_E_DIAL, CELL_S_FAILED }, { LEO_CELL_E_LOST, CELL_S_FAILED }, { LEO_CELL_E_NO_MODEM, CELL_S_FAILED }, { LEO_CELL_E_RADIO_OFF, CELL_S_RADIO_OFF }, { LEO_CELL_E_SIM, CELL_S_BAD_SIM } };
	for (unsigned i = 0; i < sizeof e / sizeof *e; ++i) { modem.s.link_error = e[i].error; OK(state(1, 1) == e[i].shown); }
	for (unsigned sim = 0; sim < 12; ++sim) { modem.s.sim = sim; OK(hd2s_cell_sim(&modem.s) < CELL_SIM_END && state(1, 1) < CELL_S_END); }
	modem.s.sim = LEO_CELL_SIM_NEEDS_PIN; OK(state(1, 1) == CELL_S_LOCKED);
	modem.s.sim = LEO_CELL_SIM_NONE; OK(state(1, 1) == CELL_S_NO_SIM);
	modem.s.radio = LEO_CELL_RADIO_OFF; OK(state(1, 1) == CELL_S_RADIO_OFF);
	modem.s.link = LEO_CELL_LINK_LOGIN; OK(state(1, 1) == CELL_S_CONNECTS);
	modem.s.link = LEO_CELL_LINK_UP; OK(state(1, 1) == CELL_S_CONNECTS && state(1 | 4, 1) == CELL_S_CONNECTED);

	/* the phone radio and the test */
	struct leo_cell_state r; memset(&r, 0, sizeof r);
	OK(hd2s_cell_radio(&r) == CELL_R_OFF && hd2s_cell_test(&r) == LEO_CELL_V_NONE && !hd2s_cell_access(&r));
	r.radio = LEO_CELL_RADIO_ON; OK(hd2s_cell_radio(&r) == CELL_R_STOPS); r.verdict = LEO_CELL_V_OFF_FAILED; OK(hd2s_cell_radio(&r) == CELL_R_STUCK);
	r.radio_allowed = 1; OK(hd2s_cell_radio(&r) == CELL_R_ON); r.radio = LEO_CELL_RADIO_OFF; OK(hd2s_cell_radio(&r) == CELL_R_ON); r.radio_allowed = 0; OK(hd2s_cell_radio(&r) == CELL_R_OFF);
	for (unsigned v = 0; v < 40; ++v) { r.verdict = v; r.testing = 0; OK(hd2s_cell_test(&r) == (v < LEO_CELL_V_END ? (int)v : 0)); r.testing = 1; OK(hd2s_cell_test(&r) == CELL_T_RUNS); }
	r.access = LEO_CELL_ACCESS_3G; OK(!hd2s_cell_access(&r)); r.radio = LEO_CELL_RADIO_ON; OK(!hd2s_cell_access(&r)); r.data = LEO_CELL_REG_ROAMING; OK(hd2s_cell_access(&r) == LEO_CELL_ACCESS_3G);
	r.data = LEO_CELL_REG_DENIED; OK(!hd2s_cell_access(&r)); r.voice = LEO_CELL_REG_HOME; for (unsigned a = 0; a < 12; ++a) { r.access = a; OK(hd2s_cell_access(&r) == (a < 5 ? (int)a : 0)); }

	char t[LEO_CELL_LOGIN_MAX];
	OK(hd2s_cell_text("  a.b-c_d@e+1 ", t, sizeof t) && !strcmp(t, "a.b-c_d@e+1") && !t[31]);
	OK(hd2s_cell_text("", t, sizeof t) && !t[0]); OK(hd2s_cell_text("   ", t, sizeof t) && !t[0]);
	OK(!hd2s_cell_text("a b", t, sizeof t) && !hd2s_cell_text("a\"b", t, sizeof t) && !hd2s_cell_text("a,b", t, sizeof t) && !hd2s_cell_text("\xe4\xb8\xad", t, sizeof t) && !hd2s_cell_text("a\r", t, sizeof t));
	OK(hd2s_cell_text("1234567890123456789012345678901", t, sizeof t) && !hd2s_cell_text("12345678901234567890123456789012", t, sizeof t));
	/* what the page takes the kernel takes */
	for (int c = 1; c < 256; ++c) { char in[2] = { (char)c, 0 }; OK(hd2s_cell_text(in, t, sizeof t) == modem_text(in, 2) || c == ' '); }

	modem.s.in_kb = 300; modem.s.out_kb = 100;
	OK(hd2s_cell_used(0, 0, &modem.s) == 400 && hd2s_cell_used(1000, 350, &modem.s) == 1400 && hd2s_cell_used(1000, 5000, &modem.s) == 6400 && hd2s_cell_used(-400, 400, &modem.s) == 0 && hd2s_cell_used(-900, 0, &modem.s) == 0);
	OK(!strcmp(amount(0), "0 KB") && !strcmp(amount(1023), "1023 KB") && !strcmp(amount(1024), "1.0 MB") && !strcmp(amount(12600), "12.3 MB") && !strcmp(amount(1048575), "1023.9 MB"));
	OK(!strcmp(amount(1048576), "1.00 GB") && !strcmp(amount(1310720), "1.25 GB") && !strcmp(amount(1048576LL * 300), "300.00 GB"));
	puts(fails ? "FAILED" : "PASSED");
	return fails != 0;
}
