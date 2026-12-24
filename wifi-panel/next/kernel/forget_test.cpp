/* PC test of "forget": the changed pieces of the driver are cut out of IOS6LeoWiFiController.cpp by check.py (pieces.inc)
 * and run against a made-up card file. No phone, no emulator. Names and keys are made up. */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#define IOLog(...) ((void)0)
#define bcopy(a, b, n) memcpy(b, a, n)
#define bcmp(a, b, n) memcmp(a, b, n)
typedef int IOLock;
static IOLock the_lock, *runtimeLock = &the_lock;
static int locked;
static void IOLockLock(IOLock *) { if (locked++) abort(); }
static void IOLockUnlock(IOLock *) { if (!locked--) abort(); }
#include "leo_wifi_config.h"
#include "leo_wifi_runtime.h"
static struct {
	uint32_t worker, requests, count;
	leo_wifi_config join, forget;
	leo_wifi_runtime_status status;
} runtimeShared;
static uint8_t card[1024];
static uint32_t card_sectors = 1;
static int card_error, writes;
extern "C" int ios6leo_sd_slot_open(const uint8_t *, const uint8_t *name, uint32_t *sectors, int *)
{
	if (locked || memcmp(name, "HD2WIFI CFG", 11)) abort();
	*sectors = card_sectors;
	return 0;
}
extern "C" int ios6leo_sd_slot_write(uint32_t at, const uint8_t *bytes)
{
	if (locked || at >= card_sectors) abort();
	++writes;
	if (card_error) { --card_error; return -5; }
	memcpy(card + 512 * at, bytes, 512);
	return 0;
}
#include "global.inc"
struct Driver {
	leo_wifi_config configuration, savedConfiguration, forgetting;
	uint32_t forgetTries, scanPhase;
	bool joinEnabled, forceJoin, forceDisconnect, retryWanted;
	void *session;
#include "member.inc"
	uint32_t pass() { uint32_t r = takeRequests(); forgetStep(); return r; }
};
static Driver d;
static int bad;
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
static leo_wifi_config made(const char *name, int key)
{
	leo_wifi_config c;
	memset(&c, 0, sizeof c);
	c.ssid_length = (uint32_t)strlen(name);
	memcpy(c.ssid, name, c.ssid_length);
	c.security = key ? LEO_WIFI_SECURITY_WPA2_PSK : LEO_WIFI_SECURITY_OPEN;
	memset(c.pmk, key, 32);
	return c;
}
static const uint8_t *u(const char *s) { return (const uint8_t *)s; }
static void on(const char *current, const char *saved)
{
	memset(&d, 0, sizeof d);
	memset(&runtimeShared, 0, sizeof runtimeShared);
	runtimeShared.worker = 1;
	d.session = &d;
	if (current) { d.configuration = made(current, 7); d.joinEnabled = true; }
	if (saved) d.savedConfiguration = made(saved, 7);
	memset(card, 'K', sizeof card);
	card_sectors = 1;
	card_error = writes = 0;
}
static int empty_card(void) { for (unsigned i = 0; i < 512 * card_sectors; ++i) if (card[i] != 0x0a) return 0; return 1; }
static int no_key(const leo_wifi_config &c) { for (unsigned i = 0; i < sizeof c; ++i) if (((const uint8_t *)&c)[i]) return 0; return 1; }

int main()
{
	leo_wifi_config parsed;
	/* the present and saved one */
	on("one", "one");
	CHECK(leo_wifi_runtime_forget(u("one"), 3) == 0);
	d.pass();
	CHECK(empty_card() && writes == 1 && no_key(d.configuration) && no_key(d.savedConfiguration) && no_key(d.forgetting));
	CHECK(!d.joinEnabled && !d.forceJoin && d.forceDisconnect && !d.retryWanted);
	CHECK(leo_wifi_config_parse(card, 512, &parsed) == LEO_WIFI_CONFIG_NONE);      /* next boot: nothing to join */
	d.forceDisconnect = false;
	CHECK(leo_wifi_runtime_reconnect() == 0);                                       /* the switch off and on again */
	d.pass();
	CHECK(!d.joinEnabled && !d.forceJoin && writes == 1);
	/* the saved one while another is joined (not yet written) */
	on("two", "one");
	leo_wifi_runtime_forget(u("one"), 3);
	d.pass();
	CHECK(empty_card() && d.joinEnabled && !d.forceDisconnect && d.configuration.ssid_length == 3);
	/* the present one, another one is saved: that stays */
	on("two", "one");
	leo_wifi_runtime_forget(u("two"), 3);
	d.pass();
	CHECK(!writes && d.savedConfiguration.ssid_length == 3 && !d.joinEnabled && d.forceDisconnect && no_key(d.configuration));
	/* neither */
	on("one", "one");
	leo_wifi_runtime_forget(u("three"), 5);
	leo_wifi_runtime_forget(u("on"), 2);
	d.pass();
	CHECK(!writes && d.joinEnabled && !d.forceDisconnect && d.savedConfiguration.ssid_length == 3);
	/* the card says no once, then always */
	on("one", "one");
	card_error = 1;
	leo_wifi_runtime_forget(u("one"), 3);
	d.pass();
	CHECK(d.savedConfiguration.ssid_length == 3 && !d.joinEnabled);                 /* still shown as saved */
	d.forgetStep();
	CHECK(empty_card() && no_key(d.savedConfiguration));
	on("one", "one");
	card_error = 100;
	leo_wifi_runtime_forget(u("one"), 3);
	d.pass();
	for (int i = 0; i < 9; ++i) d.forgetStep();
	CHECK(writes == 3 && d.savedConfiguration.ssid_length == 3 && !d.joinEnabled);
	/* order of a join and a forget in one pass */
	on("one", "one");
	uint8_t pmk[32];
	memset(pmk, 9, 32);
	leo_wifi_runtime_join(u("one"), 3, LEO_WIFI_SECURITY_WPA2_PSK, pmk);
	leo_wifi_runtime_forget(u("one"), 3);
	d.pass();
	CHECK(!d.joinEnabled && d.forceDisconnect && empty_card() && no_key(runtimeShared.join));
	on("one", "one");
	leo_wifi_runtime_forget(u("one"), 3);
	leo_wifi_runtime_join(u("one"), 3, LEO_WIFI_SECURITY_WPA2_PSK, pmk);
	d.pass();
	CHECK(d.joinEnabled && d.forceJoin && !d.forceDisconnect && empty_card() && d.configuration.pmk[0] == 9);
	/* join with the saved key */
	on("two", "one");
	CHECK(leo_wifi_runtime_join_saved(u("one"), 3) == 0);
	CHECK(d.pass() & LEO_WIFI_RUNTIME_PENDING_JOIN);
	CHECK(d.joinEnabled && d.forceJoin && d.configuration.pmk[0] == 7 && d.configuration.security == LEO_WIFI_SECURITY_WPA2_PSK && no_key(runtimeShared.join));
	on("two", "one");
	leo_wifi_runtime_join_saved(u("three"), 5);
	CHECK(!(d.pass() & LEO_WIFI_RUNTIME_PENDING_JOIN));
	CHECK(!d.forceJoin && d.configuration.ssid_length == 3 && d.configuration.security != 255);
	on("one", "one");
	leo_wifi_runtime_forget(u("one"), 3);
	leo_wifi_runtime_join_saved(u("one"), 3);
	d.pass();
	CHECK(!d.joinEnabled && !d.forceJoin && empty_card());
	/* a file made by hand may have two sectors */
	on("one", "one");
	card_sectors = 2;
	leo_wifi_runtime_forget(u("one"), 3);
	d.pass();
	CHECK(empty_card() && writes == 2);
	CHECK(leo_wifi_runtime_forget(u(""), 0) == LEO_WIFI_RUNTIME_INVALID && leo_wifi_runtime_forget(0, 3) == LEO_WIFI_RUNTIME_INVALID);
	printf(bad ? "forget: FAILED\n" : "forget: OK\n");
	return bad;
}
