/* The logic of the page "Mobile Data", without UIKit: tested on the PC. Own code. */
#ifndef HD2S_CELL_H
#define HD2S_CELL_H
#include "leo_cell_abi.h"
/* row "Connection": the first reason that applies */
enum { CELL_S_WAITS, CELL_S_PLANE, CELL_S_CONNECTED, CELL_S_CONNECTS, CELL_S_OFF, CELL_S_ON_WIFI, CELL_S_RADIO_OFF, CELL_S_NO_SIM, CELL_S_LOCKED, CELL_S_BAD_SIM,
	CELL_S_NO_APN, CELL_S_ROAMING, CELL_S_NO_NETWORK, CELL_S_LOGIN, CELL_S_FAILED, CELL_S_END };
/* row "SIM" */
enum { CELL_SIM_WAITS, CELL_SIM_READY, CELL_SIM_NONE, CELL_SIM_LOCKED, CELL_SIM_BAD, CELL_SIM_END };
/* bits of the notify state org.htcleo.cell, as in leo-cell's cell.h */
enum { HD2S_CELL_READY = 1, HD2S_CELL_PASSWORD = 2, HD2S_CELL_UP = 4, HD2S_CELL_WIFI = 8, HD2S_CELL_PLANE = 16 };
/* the switch "Phone Radio": STOPS = off is ordered, the modem has not said yes yet; STUCK = it did not say yes, the switch shows "on" so that off can be tapped again */
enum { CELL_R_OFF, CELL_R_ON, CELL_R_STOPS, CELL_R_STUCK };
int hd2s_cell_radio(const struct leo_cell_state *s);
/* the text under "Test SIM": LEO_CELL_V_... (0 = no result yet), or CELL_T_RUNS */
enum { CELL_T_RUNS = LEO_CELL_V_END, CELL_T_END };
int hd2s_cell_test(const struct leo_cell_state *s);
/* LEO_CELL_ACCESS_... to show; NONE without network or with the radio off */
int hd2s_cell_access(const struct leo_cell_state *s);
int hd2s_cell_state(const struct leo_cell_state *s, unsigned says, int on);
int hd2s_cell_sim(const struct leo_cell_state *s);
/* 1 = may be stored: it fits and has only characters the kernel takes. Spaces at both ends are not counted: out gets the text without them */
int hd2s_cell_text(const char *in, char *out, unsigned size);
/* all data in KB: the file of leo-cell says before and now, the kernel counts since the start of the phone */
long long hd2s_cell_used(long long before, long long now, const struct leo_cell_state *s);
/* "0 KB", "512 KB", "12.3 MB", "1.25 GB" */
void hd2s_cell_amount(long long kb, char *out, unsigned size);
#endif
