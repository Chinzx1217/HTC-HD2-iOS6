#include <stdio.h>
#include <string.h>
#include "hd2s_cydia.h"
#define IS(note, ready, ...) do { struct hd2s_cydia c = { __VA_ARGS__ }; if (strcmp(hd2s_cydia_note(&c), note) || !!hd2s_cydia_ready(&c) != ready) { printf("WRONG line %d: %s\n", __LINE__, hd2s_cydia_note(&c)); bad = 1; } } while (0)
int main(void)
{
	int bad = 0;
	IS("CYDIA_NO_STORE", 0, 0);
	IS("CYDIA_NO_STORE", 0, .app = 1, .helper = 1);
	IS("CYDIA_NO_APP", 0, .storage = 1, .helper = 1);
	IS("CYDIA_NO_TOOL", 0, .storage = 1, .app = 1);
	IS("CYDIA_NOTE", 1, .storage = 1, .app = 1, .helper = 1);
	IS("CYDIA_ADDONS", 1, .storage = 1, .app = 1, .helper = 1, .addons = 1);
	IS("CYDIA_BUSY", 0, .storage = 1, .app = 1, .helper = 1, .busy = 1, .waits = 1);
	IS("CYDIA_WAITS", 1, .storage = 1, .app = 1, .helper = 1, .waits = 1);
	IS("CYDIA_FAILED", 1, .storage = 1, .app = 1, .helper = 1, .error = 1);
	printf(bad ? "FAILED\n" : "switch logic: all right\n");
	return bad;
}
