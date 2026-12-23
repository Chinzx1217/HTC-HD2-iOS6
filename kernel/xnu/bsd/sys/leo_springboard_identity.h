#ifndef _SYS_LEO_SPRINGBOARD_IDENTITY_H_
#define _SYS_LEO_SPRINGBOARD_IDENTITY_H_
/* Exact local manifests: validation must stay enabled for approved UI code. */
static inline int leo_springboard_requires_hard_validation(const unsigned char *hash)
{
    static const unsigned char original[20]={
        0xa8,0xd1,0x16,0x73,0xe9,0x82,0x3b,0x38,0x18,0x11,
        0xfc,0xcb,0xc7,0x9e,0x0e,0x69,0x19,0xab,0xf2,0x32};
    static const unsigned char audio_unavailable[20]={
        0x46,0x8c,0xde,0x2c,0xe7,0x6d,0x56,0x78,0x36,0xab,
        0xa6,0x16,0x18,0x81,0xef,0xd4,0x63,0xb7,0x79,0x90};
    unsigned int i, original_diff=0, audio_diff=0;
    if (!hash) return 0;
    for (i=0;i<20;i++) {
        original_diff |= hash[i]^original[i];
        audio_diff |= hash[i]^audio_unavailable[i];
    }
    return original_diff==0 || audio_diff==0;
}
#endif
