#include "hd2s_cydia.h"

int hd2s_cydia_ready(const struct hd2s_cydia *c)
{
	return c->storage && c->app && c->helper && !c->busy;
}
const char *hd2s_cydia_note(const struct hd2s_cydia *c)
{
	if (!c->storage) return "CYDIA_NO_STORE";
	if (!c->app) return "CYDIA_NO_APP";
	if (!c->helper) return "CYDIA_NO_TOOL";
	if (c->error) return "CYDIA_FAILED";
	if (c->busy) return "CYDIA_BUSY";
	if (c->waits) return "CYDIA_WAITS";
	return c->addons ? "CYDIA_ADDONS" : "CYDIA_NOTE";
}
