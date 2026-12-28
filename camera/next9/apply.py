"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   camera: pictures that keep running, for kernel B25. Goes on a tree with next8.
Four files: IOS6LeoCamera.h, IOS6LeoCameraTest.h and leo_camtest.h (AppleARMPlatform and bsd\\kern). Every place has to be found exactly once, else nothing is written.
Nothing runs at boot. No new modem command, clock, voltage, sensor register or address.
1 the two picture buffers are cached memory, their lines are thrown away after every finished picture (as IOS6LeoVdec.h does). Off: boot word leo_camera_fast=0
  = uncached as before. The test on the settings page keeps its own uncached buffer.
2 a bus overflow drops this picture and the next and goes on; five without a good picture in between: the block is restarted.
3 AXI error or "violation" (no source says what that is on this chip): the block is stopped at once. Restart only if both guards are whole and the block still
  holds exactly our two addresses; else the camera ends and stays off until the phone is restarted.
4 no picture for 0.5 s: the block is restarted; if that does not help, sensor, clocks and block once completely; then the app says it.
5 a restart only after the bus interface has said that it stands still (vfe_stop). If it does not: as before, buffers and clocks are kept, no more camera.
6 LEO_CAMTEST_KEEP 1: a passed test counts after a restart too. It opens the app, it switches nothing on.
7 how the last use went (reason, pictures, overflows, copy time ...) goes into the log and beside the record of the camera test on the card."""
import os
import sys

N = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(N))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
CAM, TEST, KEEP1, KEEP2 = A + 'IOS6LeoCamera.h', A + 'IOS6LeoCameraTest.h', A + 'leo_camtest.h', W + r'\xnu-hd2\xnu\bsd\kern\leo_camtest.h'
KEEP = ('#define LEO_CAMTEST_KEEP 0\n', '#define LEO_CAMTEST_KEEP 1\n')

EDITS = [
    (KEEP1, *KEEP),
    (KEEP2, *KEEP),
    (CAM, 'static IOBufferMemoryDescriptor *cam_buffer(uint8_t **va,uint32_t *pa)\n', 'static IOBufferMemoryDescriptor *cam_buffer(uint8_t **va,uint32_t *pa,bool cached=false)\n'),
    (CAM, 'kIOMemoryMapperNone|kIOMapInhibitCache,CAM_BYTES,4096);', 'kIOMemoryMapperNone|(cached?0:kIOMapInhibitCache),CAM_BYTES,4096);'),
    (CAM, '''static IOBufferMemoryDescriptor *camLive[2];static uint8_t *camLiveVa[2];static uint32_t camLivePa[2];
''', '''static IOBufferMemoryDescriptor *camLive[2];static uint8_t *camLiveVa[2];static uint32_t camLivePa[2];
static bool camLiveCached;                                          /* chosen at the first use, leo_camera_fast=0 = uncached */
/* How the last use of the app went. IOS6LeoCameraTest.h puts it on the card behind its record. */
enum{CAM_LAST_MAGIC=0x4c4d4143};
static struct{uint32_t magic,why,pictures,dropped,overflows,errors,blockStarts,wholeStarts,irq,bus,copyMax,copyAll,ms,fast,spare[2];}camLast;
static void cam_live_lines(unsigned i){if(camLiveCached)flush_dcache((vm_offset_t)camLiveVa[i],CAM_BYTES,0);} /* the processor's copy goes out and is forgotten */
'''),
    (CAM, '''{
 for(unsigned i=0;i<2U;i++){
  if(!camLive[i])camLive[i]=cam_buffer(&camLiveVa[i],&camLivePa[i]);
''', '''{
 if(!camLive[0]&&!camLive[1]){int fast=1;(void)PE_parse_boot_argn("leo_camera_fast",&fast,sizeof(fast));camLiveCached=fast!=0;}
 for(unsigned i=0;i<2U;i++){
  if(!camLive[i])camLive[i]=cam_buffer(&camLiveVa[i],&camLivePa[i],camLiveCached);
'''),
    (CAM, '''[at]=CAM_BLANK;
 }
 CAM_SYNC();return true;
''', '''[at]=CAM_BLANK;
  cam_live_lines(i);
 }
 CAM_SYNC();return true;
'''),
    (CAM, '''/* Runs until somebody says stop, pictures stay away for 2 s, or a fault. CAM_END_... */
static unsigned cam_pictures(const LeoCamTaker *t)
{
 const uint32_t DONE=1U<<18,FATAL=1U<<20|1U<<30|1U<<31,SYNC=1U|1U<<6;  /* bus overflow, AXI error, violation; CAMIF error, overflow */
 uint64_t last=IOS6LeoCameraBus::now(),lit=last;uint32_t seen=0,torn=0,bad=0,lines=0,gain=0;unsigned step=6;
''', '''/* Runs until somebody says stop, pictures stay away for 0.5 s, or a fault. CAM_END_... good = pictures handed over */
static unsigned cam_pictures(const LeoCamTaker *t,uint32_t *good)
{
 const uint32_t DONE=1U<<18,OVER=1U<<20,FATAL=1U<<30|1U<<31,SYNC=1U|1U<<6; /* bus overflow; AXI error, violation; CAMIF error, overflow */
 uint64_t last=IOS6LeoCameraBus::now(),lit=last;uint32_t seen=0,torn=0,bad=0,lines=0,gain=0;unsigned step=6,dirty=0,many=0;
'''),
    (CAM, '''  if(irq&FATAL){cam_status((unsigned)camEdges);return CAM_END_FAULT;}
''', '''  if(irq&FATAL){++camLast.errors;camLast.irq=irq;cam_status((unsigned)camEdges);return CAM_END_FAULT;}
  if(irq&OVER){                                                       /* memory was too slow for the camera: this picture and the one under way have holes */
   vfe_write(0x1c,OVER);dirty=2;++camLast.overflows;
   if(++many>=5U){camLast.irq=irq;cam_status((unsigned)camEdges);return CAM_END_FAULT;}
  }
'''),
    (CAM, '''   if(++seen>2U&&t->wants(t->who)){                                   /* the first two have no settled exposure */
''', '''   if(dirty){--dirty;++camLast.dropped;++seen;}
   else if(++seen>2U&&t->wants(t->who)){                              /* the first two have no settled exposure */
'''),
    (CAM, '''    if(!cam_guard(done)){cam_say("written behind the picture\\n");return CAM_END_FAULT;}
    t->take(t->who,camLiveVa[done],false,false);
''', '''    const uint64_t from=IOS6LeoCameraBus::now();
    cam_live_lines(done);
    if(!cam_guard(done)){cam_say("written behind the picture\\n");return CAM_END_FAULT;}
    t->take(t->who,camLiveVa[done],false,false);
    const uint32_t us=(uint32_t)((IOS6LeoCameraBus::now()-from)/1000ULL);camLast.copyAll+=us;if(us>camLast.copyMax)camLast.copyMax=us;
'''),
    (CAM, '''    if(!late||++torn>=3U){t->take(t->who,0,true,late);torn=0;}
''', '''    if(!late||++torn>=3U){t->take(t->who,0,true,late);torn=0;many=0;++*good;++camLast.pictures;}else ++camLast.dropped;
'''),
    (CAM, 'else if(now-last>2000000000ULL){cam_status((unsigned)camEdges);return CAM_END_NO_PICTURE;}', 'else if(now-last>500000000ULL){camLast.irq=irq;cam_status((unsigned)camEdges);return CAM_END_NO_PICTURE;}'),
    (CAM, '''/* One whole use of the camera on the caller's thread: everything on, pictures, everything off. camBusy must be ours. */
static unsigned cam_session(const LeoCamTaker *t)
{
 unsigned why=CAM_END_START;
''', '''/* The bus interface stands still. Has it written only where it should, and does the block still hold exactly our two addresses? */
static bool cam_sound(uint32_t a,uint32_t b)
{
 for(unsigned i=0;i<2U;i++)cam_live_lines(i);
 const bool guards=cam_guard(0)&&cam_guard(1),same=a==camLivePa[0]&&b==camLivePa[1];
 if(!guards||!same)cam_say("NOT SOUND: guards %u addresses %08x %08x, ours %08x %08x: no camera before a restart\\n",guards?1U:0U,(unsigned)a,(unsigned)b,(unsigned)camLivePa[0],(unsigned)camLivePa[1]);
 return guards&&same;
}
/* One whole use of the camera on the caller's thread: everything on, pictures, everything off. camBusy must be ours. */
static unsigned cam_session(const LeoCamTaker *t)
{
 unsigned why=CAM_END_START;bool unsound=false;
'''),
    (CAM, ''' camStartLimit=IOS6LeoCameraBus::now()+4000000000ULL;camTaker=t;
 if(cam_live_buffers()&&cam_map()){
  if(cam_identify()&&cam_stream()&&!cam_quit()&&vfe_start((unsigned)camEdges,camLivePa[0],camLivePa[1])){
   camStartLimit=0;why=cam_pictures(t);
   (void)cam_alive();vfe_write(0x110,0);IOSleep(60);                 /* stop at the end of a frame, then for good */
   if(!vfe_stop())why=CAM_END_STUCK;
  }
  if(why==CAM_END_START){unsigned asked=t->quit(t->who);if(asked)why=asked;}
  camTaker=0;camStartLimit=0;
  cam_off();if(camDead)camStuck=true;                                 /* reset low stops the sensor; no I2C, so no finger can delay this */
 }
 camTaker=0;camStartLimit=0;
 if(!camStuck)for(unsigned i=0;i<2U;i++)if(camLive[i])bzero(camLiveVa[i],CAM_BYTES);
 return why;
''', ''' const uint64_t begun=IOS6LeoCameraBus::now();bzero(&camLast,sizeof(camLast));camLast.magic=CAM_LAST_MAGIC;
 camTaker=t;
 if(cam_live_buffers()&&cam_map())for(unsigned whole=0;;whole++){    /* a second time at most: everything off, everything on */
  unsigned block=0;bool on=false;uint32_t good=0;
  camStartLimit=IOS6LeoCameraBus::now()+4000000000ULL;camTaker=t;
  if(cam_identify()&&cam_stream()&&!cam_quit())on=vfe_start((unsigned)camEdges,camLivePa[0],camLivePa[1]);
  if(on)++camLast.wholeStarts;
  while(on){
   camStartLimit=0;good=0;why=cam_pictures(t,&good);
   const bool fault=why==CAM_END_FAULT,again=fault||why==CAM_END_NO_PICTURE;
   (void)cam_alive();camLast.bus=vfe_read(0x10c);const uint32_t ping=vfe_read(0x40),pong=vfe_read(0x44); /* as Linux reads them, while it runs */
   if(!fault){(void)cam_alive();vfe_write(0x110,0);IOSleep(60);}     /* stop at the end of a frame, then for good; after a fault at once */
   on=false;
   if(!vfe_stop()){why=CAM_END_STUCK;break;}                          /* it still writes: nothing is started and no buffer is touched again */
   if(!again)break;
   if(!cam_sound(ping,pong)){unsound=true;why=CAM_END_FAULT;break;}
   if(good>=150U){block=0;whole=0;}                                   /* it ran well in between: a new case */
   if(block++||t->quit(t->who))break;
   camStartLimit=IOS6LeoCameraBus::now()+4000000000ULL;
   cam_say("block restarted, reason %u after %u pictures\\n",why,(unsigned)good);
   on=vfe_start((unsigned)camEdges,camLivePa[0],camLivePa[1]);
   if(on)++camLast.blockStarts;
  }
  const unsigned asked=t->quit(t->who);
  if(asked&&why!=CAM_END_STUCK&&!unsound)why=asked;
  camTaker=0;camStartLimit=0;
  cam_off();if(camDead||unsound)camStuck=true;                        /* reset low stops the sensor; no I2C, so no finger can delay this */
  if(camStuck||asked||whole||(why!=CAM_END_FAULT&&why!=CAM_END_NO_PICTURE))break;
  cam_say("everything once more, reason %u\\n",why);IOSleep(20);
 }
 camTaker=0;camStartLimit=0;
 if(!camStuck||unsound)for(unsigned i=0;i<2U;i++)if(camLive[i]){bzero(camLiveVa[i],CAM_BYTES);cam_live_lines(i);}
 camLast.why=why;camLast.ms=(uint32_t)((IOS6LeoCameraBus::now()-begun)/1000000ULL);camLast.fast=camLiveCached?1U:0U;
 cam_say("use: reason=%u pictures=%u dropped=%u in %u ms, copy mean=%u max=%u us\\n",why,(unsigned)camLast.pictures,(unsigned)camLast.dropped,(unsigned)camLast.ms,
  (unsigned)(camLast.pictures+camLast.dropped?camLast.copyAll/(camLast.pictures+camLast.dropped):0U),(unsigned)camLast.copyMax);
 cam_say("use: overflows=%u errors=%u block starts=%u whole starts=%u irq=%08x bus=%08x cached=%u\\n",(unsigned)camLast.overflows,(unsigned)camLast.errors,(unsigned)camLast.blockStarts,
  (unsigned)camLast.wholeStarts,(unsigned)camLast.irq,(unsigned)camLast.bus,(unsigned)camLast.fast);
 return why;
'''),
    (TEST, '''typedef char LeoCamTestOneSector[sizeof(struct leo_camtest_record)<=512?1:-1];
''', '''typedef char LeoCamTestOneSector[sizeof(struct leo_camtest_record)<=CT_LAST_AT&&CT_LAST_AT+sizeof(camLast)<=512?1:-1];
'''),
    (TEST, '''extern "C" int ios6leo_save_io(''', '''enum{CT_LAST_AT=64};                                                /* in the same sector: camLast of IOS6LeoCamera.h, tools: read_result.py shows it */
extern "C" int ios6leo_save_io('''),
    (TEST, 'bcopy(&ctRecord,s,sizeof(ctRecord));ok=', 'bcopy(&ctRecord,s,sizeof(ctRecord));bcopy(&camLast,s+CT_LAST_AT,sizeof(camLast));ok='),
    (TEST, '''   r.runs=0;ctRecord=r;
''', '''   r.runs=0;ctRecord=r;
   if(!camLast.magic){uint32_t m;bcopy(s+CT_LAST_AT,&m,sizeof(m));if(m==CAM_LAST_MAGIC)bcopy(s+CT_LAST_AT,&camLast,sizeof(camLast));} /* stays readable when a test step writes */
'''),
]

def read(p):
    with open(p, 'rb') as f:
        return f.read()


def texts(undo):
    got, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        t = got.setdefault(path, read(path))
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and b not in a and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:80]))
            bad = 1
            continue
        got[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return got


def main(args):
    what = args[0] if args else 'check'
    if what not in ('check', 'write', 'undo', 'out') or (what == 'out' and len(args) != 2):
        sys.exit(__doc__)
    new = texts(what == 'undo')
    if what == 'out':
        os.makedirs(args[1], exist_ok=True)
        for p, t in new.items():
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    if what in ('write', 'undo'):
        lock = W + r'\out\BUILD.lock'
        if os.path.exists(lock) and (len(args) < 2 or args[1] not in open(lock, errors='replace').read()):
            sys.exit('BUILD.lock belongs to somebody else: ' + open(lock, errors='replace').read())
        for p, t in new.items():
            with open(p, 'wb') as f:
                f.write(t)
    print(what, 'OK', [os.path.basename(p) for p in new])


if __name__ == '__main__':
    main(sys.argv[1:])
