"""apply.py [write | undo]   (no word = look only)   faster saving: a page of HD2DATA.BIN goes to the card as one CMD25 of 8 sectors, not as
eight CMD24. Boot word leo_sd_mwrite=1 switches it on; without the word nothing changes. Only persistWrite uses it (never the FAT, the log or
HD2SAVE.BIN), only inside HD2DATA.BIN, and every page is read back and compared as before. The first failure restarts the card, writes the
same data the old way and leaves CMD25 off until the next start ("Leo SDCC2: CMD25 off ..."). Test: leo_sd_fail=5+16*count+4096*after
breaks the CMD25 off in the middle of the page. Without the word persistWrite is its old text behind one comparison."""
import os
import sys
D = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
A = 'uint32_t leo_sd_csd_transfer_rate(const uint32_t words[4])\n'
MULTI = r'''/* One CMD25 of count sectors, then CMD12 and CMD13 until the card has them all.
 * Same checks as write_once. Nothing is retried here: after an error the card
 * is restarted and the caller writes the same data with CMD24. */
int leo_sd_write_sectors(struct leo_sd_card *c,uint64_t sector,uint32_t count,const uint8_t *bytes)
{
 uint32_t arg,resp[4],status,word,total,n=0,words=0;uint64_t begin;unsigned i;int r,back;uint8_t scratch[512];
 if(!c||!bytes||count<2U||count>LEO_SD_MULTI_WRITE||sector>=c->sectors||count>c->sectors-sector||
    c->sectors-sector-count<256U||!ios7lab_sd_command_address(sector,c->high_capacity,&arg))return LEO_SD_ARGUMENT;
 if(!c->initialized||c->faulted)return LEO_SD_FAULTED;
 if(c->csd_write_protected||c->write_failures>=LEO_SD_WRITES_GIVEN_UP)return LEO_SD_WRITE_PROTECTED;
 total=count*128U;c->write_words=0;c->stage=9;
 r=regwrite(c,0x2c,0);if(r)goto fail;
 status=rd(c,LEO_SDCC,STATUS);c->status=status;
 if(status&(BIT(11)|BIT(12)|BIT(13)|BIT(20)|BIT(21))){r=LEO_SD_DATA;goto fail;}
 r=ready(c);if(r)goto fail;
 r=regwrite(c,CLEAR,0x07c007ffU);if(r)goto fail;
 r=regwrite(c,0x24,0xffffffffU);if(r)goto fail;
 r=regwrite(c,0x28,count*512U);if(r)goto fail;
 r=regwrite(c,0x2c,(512U<<4)|BIT(0));if(r)goto fail;
 r=command(c,25U,arg,1U,0,1,resp);if(r)goto stop;
 if(resp[0]&R1ERR){r=LEO_SD_PROTOCOL;goto stop;}
 begin=c->io.now_ns(c->io.cookie);
 for(;;) {
  status=rd(c,LEO_SDCC,STATUS);c->status=status;
  if(status&DATAERR){r=status&BIT(3)?LEO_SD_TIMEOUT:LEO_SD_DATA;break;}
  if(status&CMDERR){r=status&BIT(2)?LEO_SD_TIMEOUT:LEO_SD_COMMAND;break;}
  if(status&BIT(8)) {
   if(words!=total||rd(c,LEO_SDCC,0x30U)!=0U){r=LEO_SD_SHORT;break;}
   if(!(status&BIT(20))&&(status&BIT(18))){r=LEO_SD_OK;break;}
  }else if((status&(BIT(14)|BIT(18)))&&!(status&BIT(16))&&words<total) {
   word=0;for(i=0;i<4U;++i)word|=(uint32_t)bytes[words*4U+i]<<(8U*i);
   wr(c,LEO_SDCC,0x80U,word);c->write_words=++words;n=0;
   if(!(words&127U))begin=c->io.now_ns(c->io.cookie);
   if(words==total/2U&&c->test_kind==5U&&forced(c,5U)){r=LEO_SD_DATA;break;}
   continue;
  }
  if(expired(c,begin,2ULL*SECOND,++n)){r=LEO_SD_TIMEOUT;break;}
 }
stop:
 {int stopped=regwrite(c,0x2c,0);if(r==LEO_SD_OK)r=stopped;}
 /* CMD12 also after an error, so that the card leaves the receive state. */
 {int stopped=command(c,12U,0U,1U,0,0,resp);if(r==LEO_SD_OK)r=stopped;if(r==LEO_SD_OK&&(resp[0]&R1ERR))r=LEO_SD_PROTOCOL;}
 if(r==LEO_SD_OK) {
  status=rd(c,LEO_SDCC,STATUS);c->status=status;
  if(status&(BIT(11)|BIT(12)|BIT(13)|BIT(20)|BIT(21)))r=LEO_SD_DATA;
  if(r==LEO_SD_OK)r=write_ready(c);
  if(r==LEO_SD_OK)return r;
 }
fail:
 back=recover(c,r,sector,1,scratch);
 return back?back:r;
}
'''
H = 'int leo_sd_write_sector(struct leo_sd_card *,uint64_t,const uint8_t [512]);\n'
H2 = '''/* 2 .. LEO_SD_MULTI_WRITE sectors with one CMD25 (leo_sd_mwrite=1). An error means: the card was restarted (or is faulted); write them singly. */
#define LEO_SD_MULTI_WRITE 16U
int leo_sd_write_sectors(struct leo_sd_card *,uint64_t,uint32_t count,const uint8_t *);
'''
P = ' for(uint32_t i=0;result==LEO_SD_OK&&i<count;++i){\n  IOLockLock(mutex);\n  if(!initialized||!alive()||card.rpc_uncertain)result=LEO_SD_FAULTED;\n  else{\n   if(aheadCount&&lba+i>='
P2 = ''' if(multiWrite==1&&count>=2U&&count<=LEO_SD_MULTI_WRITE&&card.sectors-lba>=count+256U){
  bool whole=false;
  IOLockLock(mutex);
  if(!initialized||!alive()||card.rpc_uncertain)result=LEO_SD_FAULTED;
  else{
   if(aheadCount&&lba<(uint64_t)aheadBase+aheadCount&&aheadBase<lba+count)aheadCount=0;
   leo_card_writing=1;int r=leo_sd_write_sectors(&card,lba,count,bytes);++leo_card_writes;leo_card_writing=0;
   ++multiWrites;whole=r==LEO_SD_OK;
   if(!whole){multiWrite=0;IOLog("Leo SDCC2: CMD25 off, error=%d after %u writes, status=%08x\\n",r,(unsigned)multiWrites,(unsigned)card.error_status);
    if(card.faulted||card.rpc_uncertain)result=LEO_SD_FAULTED;}
   if(whole&&multiWrites==1U)IOLog("Leo SDCC2: CMD25 writes on\\n");
   if(whole){
    result=leo_sd_read_sectors(&card,lba,count,chunk);
    if(result==LEO_SD_OK&&memcmp(chunk,bytes,count*512U)){result=LEO_SD_PROTOCOL;multiWrite=0;
     IOLog("Leo SDCC2: CMD25 off, read back wrong after %u writes\\n",(unsigned)multiWrites);}
   }
  }
  IOLockUnlock(mutex);
  if(whole||result!=LEO_SD_OK)return result;   /* otherwise the old way, below */
 }
'''
FILES = {
    'leo_sdcc.c': [(A, MULTI + A)],
    'leo_sdcc.h': [(H, H + H2)],
    'IOS6LeoPersistCard.h': [(P, P2 + P)],
    'IOS7LeoSDCC2.cpp': [('static int saveFast=1;', 'static int multiWrite;static uint32_t multiWrites; /* leo_sd_mwrite=1: CMD25 for HD2DATA.BIN */\nstatic int saveFast=1;'),
                         (' (void)PE_parse_boot_argn("leo_sd_fail",&failing,sizeof(failing));\n', ' (void)PE_parse_boot_argn("leo_sd_fail",&failing,sizeof(failing));\n (void)PE_parse_boot_argn("leo_sd_mwrite",&multiWrite,sizeof(multiWrite));\n')],
}


def main():
    word = sys.argv[1] if sys.argv[1:] else ''
    if word not in ('', 'write', 'undo'):
        sys.exit(__doc__)
    out, n = [], 0
    for name, edits in FILES.items():
        raw = open(D + name, 'rb').read()
        t = raw.decode('latin1').replace('\r\n', '\n')
        for old, new in edits:
            a, b = (new, old) if word == 'undo' else (old, new)
            if t.count(a) != 1 or (word != 'undo' and new in t):
                sys.exit('NOTHING WRITTEN: %s: found %d times: %.70r' % (name, t.count(a), a))
            t = t.replace(a, b)
            n += 1
        out.append((name, (t.replace('\n', '\r\n') if b'\r\n' in raw else t).encode('latin1')))
    print('all %d places found' % n)
    if word:
        for name, data in out:
            open(D + name, 'wb').write(data)
        print('WRITTEN' if word == 'write' else 'UNDONE')
    return out


if __name__ == '__main__':
    main()