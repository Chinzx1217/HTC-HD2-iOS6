#ifndef IOS6_LAUNCHCTL_FAULT_H
#define IOS6_LAUNCHCTL_FAULT_H
#include "ios6_launchd_fault.h"

/* Original iPhone2,1 10B500 /bin/launchctl SHA256
 * 5a1cdde445b788eac70d2c1cba7e0dd747e3bc803353b22f16ea3b6d5d5d7d27.
 * Snapshot only. -1 is rejected/not attempted; zero is a complete copy.
 * Reuse the range/partial-copy clearing policy of the launchd witness. */
typedef struct {
    uint32_t address, next, lr;
    int error;
} ios6_launchctl_frame;
typedef struct {
    uint32_t info[21], image[3], header[7], uuid[6];
    uint32_t identity, main_base, main_slide, cache_slide;
    int info_error, image_error, header_error, uuid_error;
    ios6_launchd_fault_site pc, lr;
    uint32_t stack[48], format[16];
    int stack_error, format_error;
    ios6_launchctl_frame frames[4];
    uint32_t page_address, canonical_page, page_fnv;
    int page_error;
} ios6_launchctl_fault_snapshot;

static void ios6_launchctl_layout(ios6_launchctl_fault_snapshot *s,
                                 uint64_t info_address, uint64_t info_size,
                                 ios6_launchd_reader read_user)
{
    if (info_size != 0x54ULL) return;
    s->info_error=ios6_launchd_read(read_user,info_address,s->info,sizeof(s->info));
    /* sharedCacheSlide at +80 was added in version 12 (dyld_images.h).
     * Versions 2..11 are retained as raw bytes, never interpreted as a slide. */
    if (s->info_error || s->info[0] < 12U || !s->info[1] || s->info[1]>1024U) return;
    s->image_error=ios6_launchd_read(read_user,s->info[2],s->image,sizeof(s->image));
    if (s->image_error || s->image[0]<0x1000U || (s->image[0]&0xfffU)) return;
    s->header_error=ios6_launchd_read(read_user,s->image[0],s->header,sizeof(s->header));
    if (s->header_error || s->header[0]!=0xfeedfaceU || s->header[1]!=12U ||
        s->header[2]!=9U || s->header[3]!=2U || s->header[4]!=19U ||
        s->header[5]!=1560U || s->header[6]!=0x200085U) return;
    s->uuid_error=ios6_launchd_read(read_user,(uint64_t)s->image[0]+0x49cU,
                                   s->uuid,sizeof(s->uuid));
    if (s->uuid_error || s->uuid[0]!=0x1bU || s->uuid[1]!=24U ||
        s->uuid[2]!=0x27ad68baU || s->uuid[3]!=0x463b34afU ||
        s->uuid[4]!=0xc9bb33aaU || s->uuid[5]!=0x8b3e33a3U ||
        (s->info[20]&0xfffU) ||
        (uint64_t)s->info[20]+0x392d7000ULL>0x40000000ULL) return;
    s->identity=1U;s->main_base=s->image[0];
    s->main_slide=s->main_base-0x1000U;s->cache_slide=s->info[20];
}

static void ios6_launchctl_fault_collect(ios6_launchctl_fault_snapshot *s,
                                       uint64_t info_address, uint64_t info_size,
                                       uint32_t pc, uint32_t lr, uint32_t sp,
                                       uint32_t frame, uint32_t format,
                                       ios6_launchd_reader read_user,
                                       uint32_t page_scratch[1024])
{
    uint64_t ceiling=(uint64_t)sp+65536U;
    uint32_t previous=0U, i, pair[2], hash;
    const uint8_t *bytes=(const uint8_t *)page_scratch;
    ios6_launchd_zero(s,sizeof(*s));
    s->info_error=s->image_error=s->header_error=s->uuid_error=-1;
    s->pc.error=s->lr.error=s->stack_error=s->format_error=s->page_error=-1;
    for (i=0;i<4U;i++) s->frames[i].error=-1;
    if (pc>=4U) ios6_launchd_site(&s->pc,(pc&~1U)-4U,16U,read_user);
    if (lr>=4U) ios6_launchd_site(&s->lr,(lr&~1U)-4U,16U,read_user);
    s->stack_error=ios6_launchd_read(read_user,sp,s->stack,sizeof(s->stack));
    s->format_error=ios6_launchd_read(read_user,format,s->format,sizeof(s->format));
    ios6_launchctl_layout(s,info_address,info_size,read_user);
    if (ceiling>0x40000000ULL) ceiling=0x40000000ULL;
    for (i=0;i<4U;i++) {
        ios6_launchctl_frame *f=&s->frames[i];
        f->address=frame;
        if ((frame&3U) || frame<sp || frame<=previous ||
            (uint64_t)frame+sizeof(pair)>ceiling) break;
        f->error=ios6_launchd_read(read_user,frame,pair,sizeof(pair));
        if (f->error) break;
        f->next=pair[0];f->lr=pair[1];previous=frame;frame=pair[0];
    }
    s->page_address=pc&~0xfffU;
    if (s->identity && (uint64_t)s->page_address>=0x30000000ULL+s->cache_slide &&
        (uint64_t)s->page_address<0x392d7000ULL+s->cache_slide)
        s->canonical_page=s->page_address-s->cache_slide;
    s->page_error=ios6_launchd_read(read_user,s->page_address,page_scratch,4096U);
    if (!s->page_error) {
        hash=2166136261U;
        for (i=0;i<4096U;i++) hash=(hash^bytes[i])*16777619U;
        s->page_fnv=hash;
    }
}
#endif
