#ifndef IOS6_LAUNCHD_FAULT_H
#define IOS6_LAUNCHD_FAULT_H
#include <stdint.h>

/* Offline identity: iPhone2,1 10B500 /sbin/launchd SHA256
 * 34740f82d27d6a210d46fd32b35b154aa5e91388f74248c78f40c2d7f6df38de.
 * Canonical addresses below are used only after its Mach-O/UUID matches.
 * No user pointer is dereferenced; every bounded read uses the callback.
 * -1 means rejected/not attempted; any other nonzero value is copyin's error. */
typedef int (*ios6_launchd_reader)(uint32_t, void *, uint32_t);
typedef struct {
    uint32_t address, words[4];
    int error;
} ios6_launchd_fault_site;
typedef struct {
    uint32_t identity, main_base, main_slide, cache_slide;
    int info_error, image_error, header_error, uuid_error, stack_error;
    ios6_launchd_fault_site pc, stub, lazy, expected, target, audit;
    uint32_t stack[12];
} ios6_launchd_fault_snapshot;

static void ios6_launchd_zero(void *p, uint32_t n)
{
    uint8_t *b = (uint8_t *)p;
    while (n--) *b++ = 0;
}

static int ios6_launchd_read(ios6_launchd_reader read_user, uint64_t address,
                            void *out, uint32_t bytes)
{
    int error;
    ios6_launchd_zero(out, bytes);
    if (address < 0x1000ULL || address >= 0x40000000ULL ||
        bytes > 0x40000000ULL-address) return -1;
    error = read_user((uint32_t)address, out, bytes);
    /* A failed copy may have copied a prefix. Do not print it as valid bytes. */
    if (error) ios6_launchd_zero(out, bytes);
    return error;
}

static void ios6_launchd_site(ios6_launchd_fault_site *site,
                             uint64_t address, uint32_t bytes,
                             ios6_launchd_reader read_user)
{
    if (address <= 0xffffffffULL) site->address = (uint32_t)address;
    site->error = ios6_launchd_read(read_user,address,site->words,bytes);
}

static void ios6_launchd_fault_collect(ios6_launchd_fault_snapshot *s,
                                     uint64_t info_address, uint64_t info_size,
                                     uint32_t pc, uint32_t sp,
                                     ios6_launchd_reader read_user)
{
    uint32_t info[21], image[3], h[7], uuid[6];
    ios6_launchd_zero(s, sizeof(*s));
    s->info_error=s->image_error=s->header_error=s->uuid_error=-1;
    s->pc.error=s->stub.error=s->lazy.error=s->expected.error=-1;
    s->target.error=s->audit.error=-1;
    /* Fault/stack reads remain useful even when identity/layout is rejected. */
    if (pc >= 4U) ios6_launchd_site(&s->pc,(pc & ~1U)-4U,16U,read_user);
    s->stack_error=ios6_launchd_read(read_user,sp,s->stack,sizeof(s->stack));
    if (info_size != 0x54ULL) return;
    s->info_error=ios6_launchd_read(read_user,info_address,info,sizeof(info));
    if (s->info_error || info[0] < 12U || !info[1] || info[1] > 1024U) return;
    s->image_error=ios6_launchd_read(read_user,info[2],image,sizeof(image));
    if (s->image_error || image[0] < 0x1000U || (image[0] & 0xfffU)) return;
    s->header_error=ios6_launchd_read(read_user,image[0],h,sizeof(h));
    if (s->header_error || h[0]!=0xfeedfaceU || h[1]!=12U || h[2]!=9U ||
        h[3]!=2U || h[4]!=17U || h[5]!=1516U || h[6]!=0x200085U) return;
    s->uuid_error=ios6_launchd_read(read_user,(uint64_t)image[0]+0x524U,
                                   uuid,sizeof(uuid));
    if (s->uuid_error || uuid[0]!=0x1bU || uuid[1]!=24U ||
        uuid[2]!=0x458dff10U || uuid[3]!=0xd1390204U ||
        uuid[4]!=0xdfcd79b4U || uuid[5]!=0x0eb5e629U ||
        (info[20] & 0xfffU) ||
        (uint64_t)info[20]+0x392835f4ULL+16U>0x40000000ULL) return;
    s->identity=1U;
    s->main_base=image[0];s->main_slide=image[0]-0x1000U;
    s->cache_slide=info[20]; /* iOS6 dyld_all_image_infos sharedCacheSlide, +80 */
    ios6_launchd_site(&s->stub,(uint64_t)s->main_base+0x1ecccU,16U,read_user);
    ios6_launchd_site(&s->lazy,(uint64_t)s->main_base+0x1f10cU,4U,read_user);
    ios6_launchd_site(&s->expected,(uint64_t)s->cache_slide+0x392835f4U,16U,read_user);
    if (!s->lazy.error)
        ios6_launchd_site(&s->target,s->lazy.words[0] & ~1U,16U,read_user);
    ios6_launchd_site(&s->audit,(uint64_t)s->cache_slide+0x3877a45cU,16U,read_user);
}
#endif
