"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   the SD card comes back after an error instead of being given up until the
next start. Changes leo_sdcc.c, leo_sdcc.h, IOS7LeoSDCC2.cpp and IOS7LeoHFSFile.cpp (all in AppleARMPlatform). Contains storage2\\apply.py
(a card may be busy for 5 s after a write); do not apply that one as well.
A failed command: reset of controller and card, at most 3 tries (the last one switches the card's supply off for 0.1 s and on again at the
same voltage), then the same read, or the same sector with the same bytes, once more. After two writes that fail for good, writing stops
until the next start; reading goes on. If all 3 tries fail, a later read tries again, at most every 3 s. Another card is never accepted.
Boot arguments: leo_save_write=0  leo-save only reads HD2SAVE.BIN (default 1).
  leo_sd_fail=N  test only, default 0 = off: kind + 16 * how many + 4096 * how many good ones before; kind 1 a write fails, 2 a single read
  fails, 3 a write fails and the next "how many" resets fail too, 4 a multi-sector read fails. 4 good ones, then 1 failure: 1+16+4*4096."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
C, H, D, F = 'leo_sdcc.c', 'leo_sdcc.h', 'IOS7LeoSDCC2.cpp', 'IOS7LeoHFSFile.cpp'

EDITS = [
    (H, 1, ''' int wide_enable,wide_result,wide_error,cmd18_verified,burst,stall_test;
};''', ''' int wide_enable,wide_result,wide_error,cmd18_verified,burst,stall_test;
 /* Recovery after a failed command. errors counts them, first_* describe the latest
  * (before the restart overwrites it); test_* is the forced failure, 0 = off. */
 uint32_t errors,recoveries,recover_failed,write_failures,multi_drops,card_changed;
 int error_result;uint32_t error_stage,error_command,error_status,error_words,error_write;uint64_t error_sector;
 uint32_t test_kind,test_count,test_skip,test_restarts;
};
#define LEO_SD_WRITES_GIVEN_UP 2U /* that many writes failed twice each: no more writes until the next start */
/* Owner mutex held; after leo_sd_read/write returned an error and left `faulted` set: try the restart again. */
int leo_sd_revive(struct leo_sd_card *,uint8_t scratch[512]);'''),
    (C, 1, '#define SECOND 1000000000ULL\n', '''#define SECOND 1000000000ULL
#define WRITE_BUSY (5ULL*SECOND) /* a card that is late once must not cost the whole start */
#define RECOVER_TRIES 3U
/* Forced failure for tests (leo_sd_fail); test_kind is 0 in normal use. */
static int forced(struct leo_sd_card *c,uint32_t kind)
{
 if(c->test_kind!=kind||!c->test_count)return 0;
 if(c->test_skip){--c->test_skip;return 0;}
 --c->test_count;return 1;
}
'''),
    (C, 1, 'static int leave_wide(struct leo_sd_card *c,int error,uint8_t scratch[512]);\n', '''static int leave_wide(struct leo_sd_card *c,int error,uint8_t scratch[512]);
static int recover(struct leo_sd_card *c,int error,uint64_t sector,int writing,uint8_t scratch[512]);
'''),
    # single reads
    (C, 1, ''' if(r==LEO_SD_OK&&sector==0U&&c->requested_clock_hz==144000U)c->slow_read0_ok=1;
''', ''' if(r==LEO_SD_OK&&c->test_kind==2U&&forced(c,2U))r=LEO_SD_TIMEOUT;
 if(r==LEO_SD_OK&&sector==0U&&c->requested_clock_hz==144000U)c->slow_read0_ok=1;
'''),
    (C, 1, ''' int r=read_single(c,sector,bytes);
 /* 4-bit mode only: leave it (full restart, 1-bit) and repeat the read once
  * before the failure is treated as it always was. bytes is the scratch. */
 if(r!=LEO_SD_OK&&r!=LEO_SD_ARGUMENT&&r!=LEO_SD_FAULTED&&c->bus_width==4U){
  r=leave_wide(c,r,bytes);if(r)return r;
  r=read_single(c,sector,bytes);
 }
 if(r!=LEO_SD_OK&&r!=LEO_SD_ARGUMENT&&r!=LEO_SD_FAULTED)c->faulted=1;
 return r;
''', ''' int r=read_single(c,sector,bytes),back;unsigned n;
 /* Restart the card (4-bit mode is left by that) and repeat, twice at most.
  * If it still fails only this read is lost: the card was restarted once more
  * and later reads go on. bytes is the scratch. */
 for(n=0;r!=LEO_SD_OK&&r!=LEO_SD_ARGUMENT&&r!=LEO_SD_FAULTED&&n<3U;++n){
  back=recover(c,r,sector,0,bytes);if(back)return back;
  if(n<2U)r=read_single(c,sector,bytes);
 }
 return r;
'''),
    # restart
    (C, 1, 'static int restart(struct leo_sd_card *c,uint8_t scratch[512])\n{\n struct leo_sd_card keep=*c;int r;\n',
     '''static int restart_card(struct leo_sd_card *c,uint8_t scratch[512],int supply)
{
 struct leo_sd_card keep=*c;int r;unsigned i;
'''),
    (C, 1, ''' if(delay(c,10000U)){c->faulted=1;return LEO_SD_CLOCK;}
 leo_sd_init(c,&keep.io);
''', ''' if(delay(c,10000U)){c->faulted=1;return LEO_SD_CLOCK;}
 /* Last resort: the card's supply (GP6) off and on; power_clock sets the same 2850 mV again. */
 if(supply){
  r=rpc_values(c,30U,23U,0U);
  for(i=0;!r&&i<10U;++i)r=delay(c,10000U);
  {int on=rpc_values(c,30U,23U,1U);if(!r)r=on;}
  for(i=0;!r&&i<3U;++i)r=delay(c,10000U);
  if(r){c->faulted=1;return r;}
 }
 leo_sd_init(c,&keep.io);
 /* Known from the first start; needed to try again if this restart fails. */
 c->sectors=keep.sectors;c->high_capacity=keep.high_capacity;
 for(i=0;i<4U;++i)c->cid[i]=keep.cid[i];
 c->errors=keep.errors;c->recoveries=keep.recoveries;c->recover_failed=keep.recover_failed;
 c->write_failures=keep.write_failures;c->multi_drops=keep.multi_drops;
 c->error_result=keep.error_result;c->error_stage=keep.error_stage;c->error_command=keep.error_command;
 c->error_status=keep.error_status;c->error_words=keep.error_words;c->error_write=keep.error_write;c->error_sector=keep.error_sector;
 c->test_kind=keep.test_kind;c->test_count=keep.test_count;c->test_skip=keep.test_skip;c->test_restarts=keep.test_restarts;
'''),
    (C, 1, ''' r=leo_sd_start(c);if(r)return r;
 r=leo_sd_read_sector(c,0U,scratch);if(r)return r;
 return leo_sd_transfer_clock(c,scratch);
}
''', ''' r=leo_sd_start(c);
 /* Never go on with another card: writes would land in somebody else's file. */
 if(r==LEO_SD_OK&&(c->sectors!=keep.sectors||c->cid[0]!=keep.cid[0]||c->cid[1]!=keep.cid[1]||c->cid[2]!=keep.cid[2]||c->cid[3]!=keep.cid[3])){
  c->card_changed=1;c->faulted=1;r=LEO_SD_PROTOCOL;
 }
 if(r){c->sectors=keep.sectors;c->high_capacity=keep.high_capacity;for(i=0;i<4U;++i)c->cid[i]=keep.cid[i];return r;}
 r=read_single(c,0U,scratch);if(r){c->faulted=1;return r;}
 r=leo_sd_transfer_clock(c,scratch);
 if(r==LEO_SD_OK&&c->test_restarts){--c->test_restarts;c->faulted=1;r=LEO_SD_TIMEOUT;}
 return r;
}
static int restart(struct leo_sd_card *c,uint8_t scratch[512])
{ return restart_card(c,scratch,0); }
/* After any failed command: restart on the boot path, RECOVER_TRIES times at
 * most. CMD18 is switched on again only if its self-test passed in this boot. */
static int recover(struct leo_sd_card *c,int error,uint64_t sector,int writing,uint8_t scratch[512])
{
 unsigned n,i;int r=error;
 c->errors++;c->error_result=error;c->error_stage=c->stage;c->error_command=c->command;c->error_status=c->status;
 c->error_words=c->write_words;c->error_write=(uint32_t)writing;c->error_sector=sector;
 for(n=0;n<RECOVER_TRIES&&!c->rpc_uncertain&&!c->card_changed;++n){
  for(i=0;n&&i<20U;++i)if(delay(c,10000U))break;
  r=restart_card(c,scratch,n+1U==RECOVER_TRIES);
  if(r==LEO_SD_OK){if(c->cmd18_verified)c->multi_block_ok=1;c->recoveries++;return r;}
 }
 c->recover_failed++;c->faulted=1;return r?r:LEO_SD_FAULTED;
}
int leo_sd_revive(struct leo_sd_card *c,uint8_t scratch[512])
{
 if(!c||!scratch)return LEO_SD_ARGUMENT;
 if(!c->faulted)return LEO_SD_OK;
 if(c->rpc_uncertain||c->card_changed||!c->sectors)return LEO_SD_FAULTED;
 return recover(c,LEO_SD_FAULTED,c->error_sector,0,scratch);
}
'''),
    (C, 1, ''' c->wide_result=LEO_SD_WIDE_RUNTIME;c->wide_error=error;c->wide_status=c->status;
 r=restart(c,scratch);if(r)return r;
 if(c->cmd18_verified)c->multi_block_ok=1;
 return LEO_SD_OK;
''', ''' c->wide_result=LEO_SD_WIDE_RUNTIME;c->wide_error=error;c->wide_status=c->status;
 r=recover(c,error,0U,0,scratch);
 return r;
'''),
    # multi-sector reads
    (C, 1, '''  r=read_multi(c,sector,count,words);
  if(r==LEO_SD_OK){c->multi_reads++;return r;}
  c->multi_failures++;c->last_multi_error=r;
  if(c->bus_width==4U){''', '''  r=read_multi(c,sector,count,words);
  if(r==LEO_SD_OK&&c->test_kind==4U&&forced(c,4U))r=LEO_SD_TIMEOUT;
  if(r==LEO_SD_OK){c->multi_reads++;return r;}
  c->multi_failures++;c->last_multi_error=r;
  /* One bad moment must not cost the speed of the whole start: restart and
   * repeat, but only for the first few failures. */
  if(c->bus_width!=4U&&c->multi_drops<3U){
   c->multi_drops++;
   r=recover(c,r,sector,0,(uint8_t *)words);if(r)return r;
   r=c->multi_block_ok?read_multi(c,sector,count,words):LEO_SD_DATA;
   if(r==LEO_SD_OK){c->multi_reads++;return r;}
   c->multi_failures++;c->last_multi_error=r;
  }
  if(c->bus_width==4U){'''),
    (C, 1, '''   r=restart(c,(uint8_t *)words);if(r)return r;
  }
 }
''', '''   r=recover(c,r,sector,0,(uint8_t *)words);if(r)return r;
  }
 }
'''),
    # writes
    (C, 3, ',SECOND,', ',WRITE_BUSY,'),            # only inside write_ready, see build()
    (C, 1, '''  if(r==LEO_SD_OK)r=write_ready(c);
''', '''  if(r==LEO_SD_OK)r=write_ready(c);
  if(r==LEO_SD_OK&&c->test_kind==1U&&forced(c,1U))r=LEO_SD_TIMEOUT;
  if(r==LEO_SD_OK&&c->test_kind==3U&&!c->test_skip&&c->test_count){c->test_restarts=c->test_count;c->test_count=0;r=LEO_SD_TIMEOUT;}
  else if(c->test_kind==3U&&c->test_skip)--c->test_skip;
'''),
    (C, 1, ''' int issued=0,r=write_once(c,sector,bytes,&issued);
 /* 4-bit mode only: leave it and repeat the same single-block write once on
  * the 1-bit bus (same sector, same data) before the fault is latched. */
 if(r!=LEO_SD_OK&&issued&&c->bus_width==4U){
  uint8_t scratch[512];
  r=leave_wide(c,r,scratch);if(r){c->write_result=r;return r;}
  r=write_once(c,sector,bytes,&issued);
 }
 if(r!=LEO_SD_OK&&issued)c->faulted=1;
 return r;
''', ''' int issued=0,r,back;uint8_t scratch[512];
 if(c&&c->write_failures>=LEO_SD_WRITES_GIVEN_UP)return LEO_SD_WRITE_PROTECTED;
 r=write_once(c,sector,bytes,&issued);
 if(r==LEO_SD_OK||!issued)return r;
 /* Restart, then the same sector with the same data once more: whether or not
  * the first attempt reached the card, the result is the same. A second failure
  * is reported, the card restarted again, and reads go on. */
 back=recover(c,r,sector,1,scratch);
 if(back){c->write_failures++;c->write_result=back;return back;}
 r=write_once(c,sector,bytes,&issued);
 if(r!=LEO_SD_OK&&issued){c->write_failures++;(void)recover(c,r,sector,1,scratch);c->write_result=r;}
 return r;
'''),
    # clock switch: called by the restart itself, so no recovery inside it; and by start() after a recovered read
    (C, 1, ' if(!c->slow_read0_ok||c->requested_clock_hz!=144000U||c->transfer_clock_attempted)\n', ''' if(c->recoveries&&c->transfer_clock_attempted)return LEO_SD_OK; /* the recovery has done it */
 if(!c->slow_read0_ok||c->requested_clock_hz!=144000U||c->transfer_clock_attempted)
'''),
    (C, 1, 'r=leo_sd_read_sector(c,0U,verified);if(r)goto fail;', 'r=read_single(c,0U,verified);if(r)goto fail;'),
    # the owner
    (D, 1, ' void speed(uint32_t [8]);\n};\n', ''' void speed(uint32_t [8]);
 bool alive();void note();
};
/* Under the mutex. A card that was given up is tried again, every 3 s at most. */
static UInt32 notedErrors,notedFailed;static UInt64 lastRevive;
static int saveWrites=1; /* leo_save_write=0: HD2SAVE.BIN is only read */
bool IOS7LeoSDCC2::alive()
{
 if(!card.faulted)return true;
 if(!initialized||!chunk)return false;
 UInt64 now=mach_absolute_time();if(lastRevive&&now-lastRevive<3000000000ULL)return false;
 aheadCount=0;int r=leo_sd_revive(&card,(uint8_t *)chunk);lastRevive=mach_absolute_time();note();return r==LEO_SD_OK;
}
void IOS7LeoSDCC2::note()
{
 if(card.errors==notedErrors&&card.recover_failed==notedFailed)return;
 notedErrors=card.errors;notedFailed=card.recover_failed;
 if(card.errors>40U)return;
 IOLog("Leo SDCC2 ERROR %u: %s sector=%llu result=%d stage=%u cmd=%u status=%08x written-words=%u; card %s, resets=%u recovered=%u not=%u writes-lost=%u%s\\n",
  (unsigned)card.errors,card.error_write?"write":"read",(unsigned long long)card.error_sector,card.error_result,(unsigned)card.error_stage,
  (unsigned)card.error_command,(unsigned)card.error_status,(unsigned)card.error_words,card.faulted?"NOT BACK":"back",(unsigned)card.restarts,
  (unsigned)card.recoveries,(unsigned)card.recover_failed,(unsigned)card.write_failures,
  card.card_changed?" OTHER CARD":card.write_failures>=LEO_SD_WRITES_GIVEN_UP?" no more writes":"");
}
'''),
    (D, 1, ' if(card.faulted){IOLockUnlock(mutex);return kIOReturnNotReady;}\n', ' if(!alive()){IOLockUnlock(mutex);return kIOReturnNotReady;}\n'),
    (D, 1, ' ioStats.sd_requests++;', ' note();ioStats.sd_requests++;'),
    (D, 1, 'IOLockLock(mutex);*present=initialized&&!card.faulted;*changed=false;IOLockUnlock(mutex);',
     'IOLockLock(mutex);*present=initialized&&alive();*changed=false;IOLockUnlock(mutex);'),
    (D, 1, 'if(verified[i]!=bytes[i]){result=LEO_SD_PROTOCOL;break;}\n IOLockUnlock(mutex);return result;\n',
     'if(verified[i]!=bytes[i]){result=LEO_SD_PROTOCOL;break;}\n note();IOLockUnlock(mutex);return result;\n'),
    (D, 1, '''{result=leo_sd_read_sector(&card,e->physical_lba+(logical-e->logical_lba),bytes);break;}}
 IOLockUnlock''', '''{result=leo_sd_read_sector(&card,e->physical_lba+(logical-e->logical_lba),bytes);break;}}
 note();IOLockUnlock'''),
    (D, 1, ' *sectors=slotSectors[1];\n return op==1', ' *sectors=slotSectors[1];if(op==2&&!saveWrites)return LEO_SD_WRITE_PROTECTED;\n return op==1'),
    (D, 1, ' initialized=true;slotDevice=this;\n', ''' int failing=0;(void)PE_parse_boot_argn("leo_save_write",&saveWrites,sizeof(saveWrites));
 (void)PE_parse_boot_argn("leo_sd_fail",&failing,sizeof(failing));
 if(!saveWrites)IOLog("Leo SDCC2: HD2SAVE.BIN is only read (leo_save_write=0)\\n");
 if(failing>0){
  card.test_skip=(uint32_t)failing>>12;card.test_count=((uint32_t)failing>>4)&255U;card.test_kind=(uint32_t)failing&15U;
  IOLog("Leo SDCC2: TEST, forced card errors: kind=%u count=%u after=%u\\n",(unsigned)card.test_kind,(unsigned)card.test_count,(unsigned)card.test_skip);
 }
 initialized=true;slotDevice=this;
'''),
    # the root file: a failed read is that read's failure. The base is only read and new data is in memory, so nothing can be half done.
    (F, 1, ' if(backendFailed)faulted=true;\n', ' (void)backendFailed; /* the card driver brings the card back; later reads go on */\n'),
]
WR = ('static int write_ready(struct leo_sd_card *c)\n', '/* One CMD24 attempt.')


def swap(name, t, count, old, new):
    a, b = 0, len(t)
    if count == 3:
        if t.count(WR[0]) != 1:
            sys.exit('NOTHING WRITTEN: write_ready was not found')
        a = t.index(WR[0])
        b = t.index(WR[1], a)
    if t[a:b].count(old) != count:
        sys.exit('NOTHING WRITTEN: %s: %d instead of %d times: %s' % (name, t[a:b].count(old), count, old[:90]))
    return t[:a] + t[a:b].replace(old, new) + t[b:]


def build(undo=False):
    texts = {}
    for name in (C, H, D, F):
        with open(os.path.join(A, name), encoding='utf-8', newline='') as f:
            texts[name] = f.read()
    for name, count, old, new in reversed(EDITS) if undo else EDITS:
        texts[name] = swap(name, texts[name], count, *((new, old) if undo else (old, new)))
    return texts


def main():
    args = sys.argv[1:] or ['check']
    if args[0] not in ('check', 'write', 'undo', 'out') or args[0] == 'out' and len(args) != 2:
        sys.exit(__doc__)
    texts = build(args[0] == 'undo')
    print('all %d places found' % len(EDITS))
    if args[0] == 'check':
        return
    if args[0] != 'out' and os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    target = args[1] if args[0] == 'out' else A
    os.makedirs(target, exist_ok=True)
    for name, t in texts.items():
        with open(os.path.join(target, name), 'w', encoding='utf-8', newline='') as f:
            f.write(t)
    print({'out': 'copies made', 'undo': 'UNDONE', 'write': 'WRITTEN'}[args[0]])


if __name__ == '__main__':
    main()
