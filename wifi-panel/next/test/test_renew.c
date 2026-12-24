#include "policy.c"
#include <stdio.h>
/* leo_dhcp_parse() is not run here */
#define ID(f) CFTypeID f(void) { return 0; }
ID(CFDictionaryGetTypeID) ID(CFStringGetTypeID) ID(CFBooleanGetTypeID) ID(CFNumberGetTypeID)
CFTypeID CFGetTypeID(CFTypeRef v) { (void)v; return 0; }
const void *CFDictionaryGetValue(CFDictionaryRef d, const void *k) { (void)d; (void)k; return 0; }
leo_bool CFBooleanGetValue(CFBooleanRef b) { (void)b; return 0; }
leo_bool CFNumberIsFloatType(CFNumberRef n) { (void)n; return 0; }
leo_bool CFNumberGetValue(CFNumberRef n, int k, void *o) { (void)n; (void)k; (void)o; return 0; }
CFIndex CFStringGetLength(CFStringRef s) { (void)s; return 0; }
leo_bool CFStringGetCString(CFStringRef s, char *o, CFIndex n, leo_u32 e) { (void)s; (void)o; (void)n; (void)e; return 0; }
static LeoDHCPPolicy p;
static int bad;
#define IS(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
int main(void) {
	LeoDHCPConfiguration c = {1, 7, "en0"}, off = {0};
	leo_dhcp_renew(&p, 1); IS(leo_dhcp_update(&p, &off, 1) == LEO_DHCP_NONE);          /* no network: nothing */
	IS(leo_dhcp_update(&p, &c, 2) == LEO_DHCP_SPAWN);
	leo_dhcp_renew(&p, 3); IS(leo_dhcp_update(&p, &c, 3) == LEO_DHCP_NONE);            /* already asking */
	leo_dhcp_child_finished(&p, 4, 1); IS(leo_dhcp_update(&p, &c, 500) == LEO_DHCP_NONE);
	leo_dhcp_renew(&p, 501); IS(leo_dhcp_update(&p, &c, 501) == LEO_DHCP_SPAWN);       /* asks once more */
	leo_dhcp_child_finished(&p, 502, 1); IS(leo_dhcp_update(&p, &c, 900) == LEO_DHCP_NONE);
	puts(bad ? "renew: FAILED" : "renew: OK");
	return bad;
}
