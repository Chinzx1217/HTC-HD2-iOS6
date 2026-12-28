/* PC test of cell.c with the model of the modem side */
#include "modem_model.h"
#include "cell.h"
static int fails, address, keeps, up_fails, changes;
#define OK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
static int up(const struct leo_cell_state *s) { if (up_fails) return -1; OK(!address); address = s->ip[3]; ++changes; return 0; }
static void down(void) { OK(address); address = 0; ++changes; }
static void keep(const struct leo_cell_state *s) { (void)s; OK(address); ++keeps; }
static const struct leo_cell_ops ops = { modem_set, up, down, keep };
static struct leo_cell_brain b;
static struct leo_cell_want w;
static int wifi;
static void begin(int mode) { modem_new(mode); memset(&b, 0, sizeof b); memset(&w, 0, sizeof w); wifi = address = keeps = up_fails = changes = 0; }
static void run(int seconds) { while (seconds--) { leo_cell_step(&b, &modem.s, &w, wifi, &ops); modem_second(); } }

int main(void)
{
	/* nothing set: only questions, never data */
	begin(2); run(300);
	OK(modem.every == 60 && modem.orders == 1 && !modem.s.data_wanted && !address);
	/* leo_cell=1: questions, no data, no plane order */
	begin(1); w.data = 1; strcpy(w.apn, "internet"); run(100); w.plane = 1; run(100);
	OK(!modem.s.data_wanted && !modem.planes && modem.every == 0 && !address);
	/* switch on but no APN */
	begin(2); w.data = 1; run(200); OK(!modem.s.data_wanted && modem.orders == 1);
	/* the normal way: 45 s for Wi-Fi after a start, then dialled */
	begin(2); w.data = 1; strcpy(w.apn, "internet"); strcpy(w.user, "u"); strcpy(w.password, "p");
	run(44); OK(!modem.s.data_wanted && modem.s.apn_set && !strcmp(modem.password, "p") && modem.apns == 1);
	run(2); OK(modem.s.data_wanted && modem.every == 30);
	run(6); OK(address == 1 && changes == 1);
	int n = modem.orders; run(1000); OK(modem.orders == n && keeps >= 190 && address == 1);       /* quiet */
	/* a short sight of Wi-Fi changes nothing, a real one ends it, a short gap does not bring it back */
	wifi = 1; run(8); wifi = 0; run(3); OK(modem.s.data_wanted && address);
	wifi = 1; run(9); OK(modem.s.data_wanted); run(4); OK(!modem.s.data_wanted && !address);
	wifi = 0; run(3); wifi = 1; run(3); OK(!modem.s.data_wanted); wifi = 0; run(12); OK(modem.s.data_wanted && address == 2);
	/* a new connection has a new address */
	modem.s.link_count = 7; modem.s.ip[3] = 7; run(2); OK(address == 7);
	/* the connection is lost and comes back by the modem side */
	modem.s.link = LEO_CELL_LINK_WAITING; modem.dial = 0; run(1); OK(!address); run(6); OK(address == 8);
	/* another APN; one the kernel does not take: once every 10 s, not each second */
	strcpy(w.apn, "other"); run(1); OK(!strcmp(modem.apn, "other"));
	strcpy(w.apn, "bad apn\""); n = modem.orders; run(100); OK(!strcmp(modem.apn, "other") && modem.orders - n >= 9 && modem.orders - n <= 11);
	strcpy(w.apn, "good"); run(12); OK(!strcmp(modem.apn, "good"));
	/* the plane */
	w.plane = 1; run(2); OK(modem.planes == 1 && !modem.s.data_wanted && modem.every == 0 && modem.s.radio == LEO_CELL_RADIO_OFF); run(100); OK(modem.planes == 1 && !address);
	w.plane = 0; run(20); OK(modem.planes == 2 && modem.s.data_wanted && modem.s.radio == LEO_CELL_RADIO_OFF && !address);   /* nobody switches the radio on */
	modem.s.radio = LEO_CELL_RADIO_ON; run(6); OK(address);                                       /* the owner did */
	/* switch off */
	w.data = 0; run(3); OK(!modem.s.data_wanted && !address);
	/* plane at the start of the phone */
	begin(2); w.plane = 1; w.data = 1; strcpy(w.apn, "a"); run(100); OK(modem.planes == 1 && !modem.s.data_wanted);
	/* roaming only if allowed */
	begin(2); w.data = 1; strcpy(w.apn, "a"); modem.s.data = LEO_CELL_REG_ROAMING; run(80); OK(modem.s.data_wanted && !address); w.roaming = 1; run(8); OK(address); w.roaming = 0; run(3); OK(!address);
	/* Wi-Fi from the start: never dialled; the kernel forgot the APN: it gets it again */
	begin(2); w.data = 1; strcpy(w.apn, "a"); wifi = 1; run(500); OK(!modem.s.data_wanted); modem.s.apn_set = 0; run(2); OK(modem.s.apn_set && modem.apns == 2);
	/* no interface yet */
	begin(2); w.data = 1; strcpy(w.apn, "a"); up_fails = 1; run(100); OK(!address && !b.configured); up_fails = 0; run(1); OK(address);
	/* everything refused: no flood */
	begin(2); w.data = 1; strcpy(w.apn, "a"); modem.refuse = 1; run(200); OK(modem.orders <= 21); modem.refuse = 0; run(30); OK(address);

	/* the counter */
	struct leo_cell_used u = { 0, 0, 0 };
	OK(!leo_cell_used_start(&u, 0)); OK(!leo_cell_used_step(&u, 0, 0, 0));
	OK(!leo_cell_used_step(&u, 500, 0, 1)); OK(leo_cell_used_step(&u, 700, 0, 0) && u.before == 0 && u.now == 700);           /* ended */
	for (int i = 0; i < 700; ++i) OK(!leo_cell_used_step(&u, 700, 0, 0));
	int wrote = 0; for (int i = 0; i < 700; ++i) wrote += leo_cell_used_step(&u, 700 + i * 10, 0, 1); OK(wrote >= 1 && wrote <= 2);
	OK(leo_cell_used_step(&u, 9000, 0, 0) && u.now == 9000);
	struct leo_cell_used again = u; OK(!leo_cell_used_start(&again, 9100) && again.before + 9100 == 9100);                    /* only the program ended */
	OK(leo_cell_used_start(&u, 0) && u.before == 9000 && u.now == 0);                                                         /* the phone was started */
	OK(leo_cell_used_step(&u, 300, 1, 1) && u.before + 300 == 0 && u.reset == 1); OK(leo_cell_used_step(&u, 400, 1, 0) && u.before + 400 == 100);
	OK(leo_cell_used_start(&u, 0) && u.before == 100);
	puts(fails ? "FAILED" : "PASSED");
	return fails != 0;
}
