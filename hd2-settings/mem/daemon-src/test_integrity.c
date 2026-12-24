/* Tests the actual kernel predicate; no duplicate predicate implementation. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../xnu/bsd/sys/leo_wifi_dhcp_integrity.h"
int main(void)
{
    static const unsigned char exact[20] = {
        0xeb,0x98,0x2b,0xe0,0x3c,0x6f,0xa0,0x77,0x60,0xc6,
        0x28,0x06,0x90,0x37,0xd6,0x56,0xaf,0xfe,0xf8,0xa0
    };
    unsigned char other[20];
    unsigned int bit;
    assert(!leo_wifi_dhcp_requires_hard_validation(NULL));
    assert(leo_wifi_dhcp_requires_hard_validation(exact));
    for (bit = 0; bit < 160; bit++) {
        memcpy(other, exact, sizeof(other));
        other[bit / 8] ^= (unsigned char)(1U << (bit % 8));
        assert(!leo_wifi_dhcp_requires_hard_validation(other));
    }
    memset(other, 0, sizeof(other));
    assert(!leo_wifi_dhcp_requires_hard_validation(other));
    memset(other, 0xff, sizeof(other));
    assert(!leo_wifi_dhcp_requires_hard_validation(other));
    puts("PASS actual kernel DHCP hard-validation predicate: exact, NULL, 160 single-bit mutations, zero and FF");
    return 0;
}
