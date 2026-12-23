/* Scoped iOS 6 check-in compatibility bridge. Linked into unused RX padding.
 * Only the original handler's helper call is redirected here. No common
 * entitlement helper or Security.framework implementation is replaced.
 */
typedef unsigned int gate_u32;
extern int original_helper(const gate_u32 *, const void *);
extern int gate_syscall(int, ...);
extern int gate_errno(void);

int original_springboard_gate(const gate_u32 *token);
int checkin_gate(const gate_u32 *token,const void *key)
{
    if(original_helper(token,key)&0xff)return 1;
    return original_springboard_gate(token);
}
/* Every compatibility caller must pass these checks. In particular, the
 * workspace path cannot use the Mach check-in's original-helper shortcut. */
int original_springboard_gate(const gate_u32 *token)
{
    static const unsigned char original_cdhash[20] = {
        0xa8,0xd1,0x16,0x73,0xe9,0x82,0x3b,0x38,0x18,0x11,
        0xfc,0xcb,0xc7,0x9e,0x0e,0x69,0x19,0xab,0xf2,0x32
    };
    unsigned char hash[20], header[8];
    unsigned int i;

    if (!token) return 0;
    if (token[1] != 501 || token[3] != 501 || token[5] == 0)
        return 0;
    /* The companion kernel supports audit-bound, transition-safe CDHASH.
     * An older kernel rejects operation 5, so this bridge fails closed. */
    if (gate_syscall(170, token[5], 5, hash, 20U, token) != 0)
        return 0;
    for (i = 0; i != 20; ++i)
        if (hash[i] != original_cdhash[i])
            return 0;
    /* XNU verifies the complete entitlement blob against special slot 5
     * before returning the ERANGE size probe. The pinned original manifest
     * binds its known true com.apple.backboard.client entitlement. */
    if (gate_syscall(170, token[5], 7, header, 8U, token) != -1 ||
        gate_errno() != 34)
        return 0;
    if (!(header[0] == 0 && header[1] == 0 && header[2] == 0 &&
           header[3] == 0 && header[4] == 0 && header[5] == 0 &&
           header[6] == 0x0f && header[7] == 0x44)) /* 3908 bytes */
        return 0;
    /* Operation 7 uses the legacy reader. Recheck the safe executable
     * snapshot after it, denying an exec/identity change between queries. */
    if (gate_syscall(170, token[5], 5, hash, 20U, token) != 0)
        return 0;
    for (i = 0; i != 20; ++i)
        if (hash[i] != original_cdhash[i])
            return 0;
    return 1;
}
