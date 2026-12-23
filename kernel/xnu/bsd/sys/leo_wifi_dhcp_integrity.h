#ifndef _SYS_LEO_WIFI_DHCP_INTEGRITY_H_
#define _SYS_LEO_WIFI_DHCP_INTEGRITY_H_
/*
 * Owned leo-wifi-dhcp, exact legacy ad-hoc CodeDirectory SHA1.
 * This predicate only requests CS_HARD and code-page hash validation.
 * It grants no Apple trust, entitlements, identity or execution authority.
 */
static inline int
leo_wifi_dhcp_requires_hard_validation(const unsigned char *hash)
{
    static const unsigned char owned_dhcp[20] = {
        0xeb,0x98,0x2b,0xe0,0x3c,0x6f,0xa0,0x77,0x60,0xc6,
        0x28,0x06,0x90,0x37,0xd6,0x56,0xaf,0xfe,0xf8,0xa0
    };
    unsigned int i, diff = 0;
    if (!hash)
        return 0;
    for (i = 0; i < sizeof(owned_dhcp); i++)
        diff |= hash[i] ^ owned_dhcp[i];
    return diff == 0;
}
#endif
