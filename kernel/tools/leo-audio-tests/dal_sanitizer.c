/* Host-only deterministic malformed-frame and transaction validation. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "leo_audio_dal.h"
static uint32_t random_word(uint32_t *s) {
    *s=*s*1664525U+1013904223U;return *s;
}
int main(void) {
    uint8_t storage[1060], output[528];
    uint32_t used, written, seed=0x4c454fU;
    leo_audio_dal_frame f;
    leo_audio_dal_client c;
    for(unsigned i=0;i<20000;i++) {
        for(unsigned j=0;j<sizeof(storage);j++) storage[j]=(uint8_t)random_word(&seed);
        uint32_t n=random_word(&seed)%1057U;
        /* Deliberately unaligned, with some structurally valid headers. */
        if(i%3==0 && n>=16) {
            uint32_t len=random_word(&seed)%600;
            storage[1]=(uint8_t)len;storage[2]=(uint8_t)(len>>8);
            storage[3]=0x11;storage[4]=0;
        }
        used=0xdeadbeefU;
        int r=leo_audio_dal_decode(storage+1,n,&f,&used);
        if(r==LEO_DAL_FRAME) {
            assert(used>=16 && used<=528 && used<=n);
            assert(f.length==used);
        } else assert(used==0);
        assert(leo_audio_dal_init(&c,0x1234)==LEO_DAL_OK);
        assert(leo_audio_dal_attach(&c,0x02000028,1,100,output,sizeof(output),&written)==0);
        r=leo_audio_dal_receive(&c,storage+1,n,2,&used);
        assert(r>=LEO_DAL_STATE && r<=LEO_DAL_IGNORED);
        r=leo_audio_dal_tick(&c,101);
        assert(r==LEO_DAL_TIMEOUT || r==LEO_DAL_STATE || r==LEO_DAL_OK);
    }
    return 0;
}
