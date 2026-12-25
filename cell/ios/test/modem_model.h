/* A small model of the modem side: what kern.leocell answers and how it takes orders (same rules as IOS6LeoCell.h, ABI version 1).
 * Dialling takes 4 seconds. No packets. */
#ifndef MODEM_MODEL_H
#define MODEM_MODEL_H
#include <stdio.h>
#include <string.h>
#include "leo_cell_abi.h"
static struct { int mode, radio_allowed, refuse; unsigned every; int dial, orders, asks, planes, apns; char apn[64], user[32], password[32]; struct leo_cell_state s; } modem;
static void modem_new(int mode)
{
	memset(&modem, 0, sizeof modem);
	modem.mode = mode;
	modem.s.version = LEO_CELL_VERSION;
	modem.s.age = -1;
	modem.s.have = mode == 2 ? 3 : mode;
	if (!mode) return;
	modem.s.asked = LEO_CELL_ASK_DONE;
	modem.s.radio = LEO_CELL_RADIO_ON;
	modem.s.sim = LEO_CELL_SIM_READY;
	modem.s.voice = modem.s.data = LEO_CELL_REG_HOME;
	modem.s.access = LEO_CELL_ACCESS_3G;
	modem.s.bars = 4;
	strcpy(modem.s.carrier, "Test Net");
}
static int modem_text(const char *t, unsigned cap)
{
	for (unsigned i = 0; i < cap; ++i) {
		if (!t[i]) return 1;
		if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_@+", t[i])) return 0;
	}
	return 0;
}
static int modem_set(const struct leo_cell_set *s)
{
	++modem.orders;
	if (!modem.mode || modem.refuse || s->version != LEO_CELL_VERSION) return -1;
	switch (s->key) {
	case LEO_CELL_ASK:
		if (s->value && s->value != 1 && (s->value < 10 || s->value > 600)) return -1;
		if (s->value != 1) modem.every = s->value;
		++modem.asks;
		return 0;
	case LEO_CELL_APN:
		if (s->value || !modem_text(s->apn, 64) || !modem_text(s->user, 32) || !modem_text(s->password, 32)) return -1;
		strcpy(modem.apn, s->apn); strcpy(modem.user, s->user); strcpy(modem.password, s->password);
		modem.s.apn_set = s->apn[0] != 0;
		++modem.apns;
		return 0;
	case LEO_CELL_DATA:
		if (modem.mode != 2 || s->value > 1) return -1;
		modem.s.data_wanted = s->value;
		return 0;
	case LEO_CELL_ROAMING:
		if (s->value > 1) return -1;
		modem.s.roaming_allowed = s->value;
		return 0;
	case LEO_CELL_PLANE:
		if (modem.mode != 2 || s->value > 1) return -1;
		++modem.planes;
		if (s->value) { modem.s.data_wanted = 0; modem.s.radio = LEO_CELL_RADIO_OFF; modem.s.bars = 0; }
		return 0;
	}
	return -1;
}
static void modem_second(void)
{
	struct leo_cell_state *s = &modem.s;
	int may = s->data_wanted && s->apn_set && s->radio == LEO_CELL_RADIO_ON && s->sim == LEO_CELL_SIM_READY && (s->data == LEO_CELL_REG_HOME || (s->data == LEO_CELL_REG_ROAMING && s->roaming_allowed));
	if (!may) { s->link = LEO_CELL_LINK_DOWN; modem.dial = 0; memset(s->ip, 0, 4); memset(s->dns, 0, 8); return; }
	if (s->link == LEO_CELL_LINK_UP) return;
	s->link = LEO_CELL_LINK_DIALLING;
	if (++modem.dial < 4) return;
	s->link = LEO_CELL_LINK_UP;
	++s->link_count;
	s->ip[0] = 10; s->ip[3] = (unsigned char)s->link_count;
	s->dns[0][0] = 10; s->dns[0][3] = 53;
	s->mtu = 1500;
}
#endif
