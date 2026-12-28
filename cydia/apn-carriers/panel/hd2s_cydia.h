#ifndef HD2S_CYDIA_H
#define HD2S_CYDIA_H
/* The switch "Show Cydia": which note belongs under it and whether it can be moved. Nothing here asks the phone. */
struct hd2s_cydia {
	int storage;                    /* permanent storage is in use in this start */
	int app, helper;                /* Cydia.app and /usr/libexec/leo-cydia are there */
	int addons;                     /* somebody installed add-ons that would have to run inside other programs */
	int busy, waits;                /* the helper works; changed, but the home screen has not restarted since */
	int error;                      /* what the helper said last, 0 = nothing */
};
const char *hd2s_cydia_note(const struct hd2s_cydia *c);
int hd2s_cydia_ready(const struct hd2s_cydia *c);
#endif
