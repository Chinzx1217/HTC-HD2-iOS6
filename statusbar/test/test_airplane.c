/* PC test of leo_airplane_step (daemon/airplane.c) against a small model of the Wi-Fi driver. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "airplane.h"

static int state, busy, refuse, deaf, slow, offs, ons, delay, next;
static int order(int off)
{
	if (refuse) return -1;
	if (off) ++offs; else ++ons;
	int to = off ? LEO_AIR_RADIO_OFF : LEO_AIR_CONNECTED;
	if (!deaf && !(delay && next == to)) { next = to; delay = 1 + slow; } /* the same order again does not start it anew */
	return 0;
}
static struct leo_airplane a;
static int bad;
#define OK(x) do { if (!(x)) { printf("WRONG line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
static int linked(void) { return state == LEO_AIR_CONNECTED || state == LEO_AIR_JOINING || state == LEO_AIR_STARTING; }
static int second(int on)
{
	if (delay && !--delay) state = next;
	return leo_airplane_step(&a, on, state, busy, order);
}
static void fresh(int s) { memset(&a, 0, sizeof a); a.age = 1000; state = s; busy = refuse = deaf = slow = offs = ons = delay = 0; }
/* seconds until it says that Wi-Fi is off */
static int until_off(int limit)
{
	for (int i = 1; i <= limit; ++i)
		if (second(1)) { OK(!linked()); return i; }
	return 0;
}

int main(void)
{
	fresh(LEO_AIR_CONNECTED);                                /* the switch never used: the driver is left alone */
	for (int i = 0; i < 300; ++i) OK(!second(0));
	OK(!offs && !ons);
	int t = until_off(20);
	OK(t && offs == 1);
	printf("connected: known to be off after %d s\n", t);
	for (int i = 0; i < 300; ++i) OK(second(1));
	OK(offs == 1 && !ons);
	for (int i = 0; i < 6; ++i) OK(!second(0));
	OK(ons == 1 && state == LEO_AIR_CONNECTED);

	fresh(LEO_AIR_IDLE); second(0);                          /* Wi-Fi not in use before: not switched on afterwards */
	OK(until_off(20)); second(0); second(0); OK(!ons);

	fresh(LEO_AIR_CONNECTED); second(0); slow = 9;            /* a slow driver */
	OK(until_off(60) > 9);

	fresh(LEO_AIR_CONNECTED); second(0); deaf = 1;            /* it takes the order and does nothing: asked again */
	OK(!until_off(60)); OK(offs > 5);

	fresh(LEO_AIR_CONNECTED); second(0); refuse = 1;          /* it refuses, later not */
	OK(!until_off(30)); refuse = 0; OK(until_off(20)); OK(offs == 1);

	fresh(LEO_AIR_NO_DRIVER); a.age = 0;                       /* start of the phone with the plane on: no driver, not ready, then it joins */
	OK(!until_off(5)); state = LEO_AIR_RADIO_OFF; refuse = 1; OK(!until_off(10)); refuse = 0; state = LEO_AIR_JOINING;
	OK(until_off(10)); second(0); OK(ons == 1);
	fresh(LEO_AIR_RADIO_OFF); a.age = 0;                       /* the order came before the driver began: joined later all the same */
	OK(until_off(10)); second(0); OK(ons == 1);

	fresh(LEO_AIR_CONNECTED); second(0); OK(until_off(20));   /* joined by hand with the plane on: left alone */
	state = LEO_AIR_CONNECTED;
	for (int i = 0; i < 10; ++i) second(1);
	OK(offs == 1); second(0); second(0); OK(!ons);

	fresh(LEO_AIR_CONNECTED); second(0); busy = 1;            /* scanning is not off */
	OK(!until_off(20)); busy = 0; OK(until_off(20));

	fresh(LEO_AIR_CONNECTED); second(0); second(1);            /* on and off within seconds: ends connected */
	for (int i = 0; i < 8; ++i) second(0);
	OK(state == LEO_AIR_CONNECTED);

	fresh(LEO_AIR_CONNECTED); second(0); until_off(20);        /* off while the driver refuses, then on again */
	refuse = 1; second(0); second(0); refuse = 0; OK(until_off(20)); second(0); OK(ons == 1);

	srand(1);                                               /* anything at any time: "off" is never said of a driver that is linked or scans */
	for (int n = 0; n < 200000; ++n) {
		if (n % 50 == 0) fresh(rand() % 7 - 1);
		int on = rand() % 4 != 0, was = a.phase, before = offs;
		busy = rand() % 5 == 0; refuse = rand() % 3 == 0; slow = rand() % 4;
		int off = second(on);
		OK(on || (!off && offs == before));
		if (off && was != a.phase) OK(!busy && !linked());
	}
	puts(bad ? "WRONG" : "airplane: ALL OK");
	return bad;
}
