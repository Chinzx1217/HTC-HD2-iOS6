"""apply.py [pacmark|mic|all] [check | write [my-lock] | undo [my-lock] | out DIR]     default: all check
pacmark  the pm_lib answers are read (rr_dispatch), a change on its own, off without the boot argument leo_rpc_reply=1
mic      capture beside playback, off without the boot argument leo_mic: 1 = serial `mic` only (reads by
         iOS are counted), 8000 or 16000 = iOS gets the microphone too, at that rate
Refuses to write while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo takes exactly these changes out again.
Places are found by their text, so other changes to the same files do not matter. The serial file is changed in
usb-serial (the build copies it into the tree)."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
CPP, H, SER = A + 'IOS6LeoAudio.cpp', A + 'IOS6LeoAudio.h', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
with open(W + r'\mic\src\capture.inc', newline='') as f:
    CAPTURE = f.read().replace('\r\n', '\n')

PACMARK = [
    (CPP, '''static void rr_dispatch(LeoChan *c)
{
''', '''/* One answer may come in several packets with the same message id; the modem
 * only marks the last one (smd_rpcrouter.c do_read_data). 28 bytes are enough:
 * everything pmic_call() looks at. */
static uint8_t rrPart[28];static uint32_t rrPartLen,rrPartMid;
static uint32_t rpcAnswers;static uint64_t rpcSentAt,rpcSlowest; /* ns */
static int rpcReplies; /* leo_rpc_reply=1; without it an answer is only taken with both marks set, as before */
static bool rpcNoWait; /* playback is running: send, do not wait */
static void rr_dispatch(LeoChan *c)
{
'''),
    (CPP, '''   uint32_t pm=get32(p),flen=pm&0xffffU;const uint8_t *f=p+4;
   if(flen>size-4U)flen=size-4U;
   /* Only single-fragment replies are produced by pm_lib set calls. */
   if((pm&0xc0000000U)==0xc0000000U&&flen>=24U&&getbe(f+4)==1U&&getbe(f)==rpcWant&&!rpcGot){
    rpcStatus=(getbe(f+8)||getbe(f+20)||flen<28U)?0xffffffffU:getbe(f+24);rpcGot=true;
   }
''', '''   uint32_t pm=get32(p),flen=pm&0xffffU,mid=pm>>16&0xffU;const uint8_t *f=rrPart;
   if(flen>size-4U)flen=size-4U;
   if(!rpcReplies||mid!=rrPartMid)rrPartLen=0;
   rrPartMid=mid;
   for(uint32_t i=0;i<flen&&rrPartLen<sizeof(rrPart);i++)rrPart[rrPartLen++]=p[4U+i];
   const uint32_t mark=rpcReplies?0x80000000U:0xc0000000U; /* PACMARK_LAST */
   if((pm&mark)==mark){
    flen=rrPartLen;rrPartLen=0;
    if(flen>=24U&&getbe(f+4)==1U&&getbe(f)==rpcWant&&!rpcGot){
     rpcStatus=(getbe(f+8)||getbe(f+20)||flen<28U)?0xffffffffU:getbe(f+24);rpcGot=true;
     uint64_t took=now_ns()-rpcSentAt;if(took>rpcSlowest)rpcSlowest=took;
     rpcAnswers++;
    }
   }
'''),
    (CPP, '''/* On the phone (23 Dec 2026) no pm_lib call was answered, yet the amplifier
 * played: the requests arrive, the replies do not. So: wait 80 ms for the first
 * two, then send the rest without waiting. An answer turns waiting on again. */
''', '''/* After two calls without an answer in 80 ms the rest is sent without waiting;
 * an answer turns waiting on again. The modem marks its answers with one bit
 * only, so they count as missing unless leo_rpc_reply=1. */
'''),
    (CPP, ' if(rpcMissed>=2U){if(rrTx>=5U)rrTx=0;}\n', ' const bool noWait=rpcMissed>=2U||(rpcReplies&&rpcNoWait);\n if(noWait){if(rrTx>=5U)rrTx=0;}\n'),
    (CPP, ' rrTx++;rpcWant=xid;rpcGot=false;\n', ' rrTx++;rpcWant=xid;rpcGot=false;rpcSentAt=now_ns();\n'),
    (CPP, ' if(rpcMissed>=2U){service();if(rpcGot)rpcMissed=0;return 0;}\n', ' if(noWait){service();if(rpcGot)rpcMissed=0;return 0;}\n'),
    (CPP, 'run.speakerOn=true;amp_enable(&run,true,false);}\n', 'run.speakerOn=true;rpcNoWait=true;amp_enable(&run,true,false);rpcNoWait=false;}\n'),
    (CPP, '{amp_enable(&run,false);run.speakerOn=false;}\n', '{rpcNoWait=true;amp_enable(&run,false);rpcNoWait=false;run.speakerOn=false;}\n'),
    (CPP, '''  IOLockUnlock(audioLock);
  IOLockLock(engineLock);
  if(result){engError=result;''', '''  if(rpcReplies)ALOG("pm_lib answers=%u slowest=%u ms",rpcAnswers,(uint32_t)(span_ns_ms(rpcSlowest)));
  IOLockUnlock(audioLock);
  IOLockLock(engineLock);
  if(result){engError=result;'''),
    (CPP, '''/* A late client: it has less than a period ready''', '''static uint32_t span_ns_ms(uint64_t ns){uint32_t ms=0;while(ns>=MS&&ms<10000U){ns-=MS;ms++;}return ms;} /* no 64-bit division here */
/* A late client: it has less than a period ready'''),
    (CPP, ' (void)PE_parse_boot_argn("leo_audio_warm",&engWarm,sizeof(engWarm));\n',
     ' (void)PE_parse_boot_argn("leo_audio_warm",&engWarm,sizeof(engWarm));\n (void)PE_parse_boot_argn("leo_rpc_reply",&rpcReplies,sizeof(rpcReplies));\n'),
]

MIC = [
    (H, ' LEO_AUDIO_SHM_CLIENT=32     /* CLIENT:', ''' /* the microphone, only with leo_mic: s16 mono, 48000 Hz, behind the playback ring */
 LEO_AUDIO_SHM_MIC_OFFSET=20,/* byte offset of its ring; 0: no microphone */
 LEO_AUDIO_SHM_MIC_FRAMES=21,/* its size, a power of two */
 LEO_AUDIO_SHM_MIC_END=22,   /* frame number after the last frame recorded; goes on from run to run */
 LEO_AUDIO_SHM_MIC_STATE=23, /* LEO_AUDIO_STATE_* */
 LEO_AUDIO_SHM_MIC_ERROR=24,
 LEO_AUDIO_SHM_MIC_CLIENT=25,/* CLIENT: +1 for every read; the microphone is on until 1 s after the last */
 LEO_AUDIO_SHM_CLIENT=32     /* CLIENT:'''),
    (H, ' LEO_AUDIO_SHM_MAGIC_VALUE=0x4c454f41 /* \'LEOA\' */\n', ' LEO_AUDIO_SHM_MAGIC_VALUE=0x4c454f41, /* \'LEOA\' */\n LEO_AUDIO_MIC_FRAMES=16384\n'),
    (H, 'int ios6leo_audio_mic_test(unsigned ms,uint32_t out[8]);\n', '''int ios6leo_audio_mic_test(unsigned ms,uint32_t out[8]);
/* With leo_mic the test goes through the playback engine (out[0]=failing step,
 * out[3]=samples at the opened rate); rate 0, 8000 or 16000 for this one test. */
int ios6leo_audio_mic_test_rate(unsigned ms,uint32_t rate,uint32_t out[8]);
void ios6leo_audio_mic_state(uint32_t out[8]);
'''),
    (CPP, 'static LeoSession sDummy,sControl,sStream;', 'static LeoSession sDummy,sControl,sStream,sCapture;'),
    (CPP, 'dalClients[5]={&sDummy.dal,&sControl.dal,&sStream.dal,&dAcdb,&dAdie};', 'dalClients[6]={&sDummy.dal,&sControl.dal,&sStream.dal,&dAcdb,&dAdie,&sCapture.dal};'),
    (CPP, 'sessions[3]={&sDummy,&sControl,&sStream};', 'sessions[4]={&sDummy,&sControl,&sStream,&sCapture};'),
    (CPP, 'for(unsigned i=0;i<3;i++){\n  LeoSession *s=sessions[i];', 'for(unsigned i=0;i<4;i++){\n  LeoSession *s=sessions[i];'),
    (CPP, 'for(unsigned i=0;i<5;i++)if(dalClients[i]->ch==c', 'for(unsigned i=0;i<6;i++)if(dalClients[i]->ch==c'),
    (CPP, 'static void mic_bias(bool on)\n', 'static void mic_bias(bool on,bool settle=true)\n'),
    (CPP, ' if(on){IOSleep(60);if(gpio1[0x818/4]&bit)last[2]|=LEO_AUDIO_F_MIC_BIAS;}\n', ' if(on){if(settle)IOSleep(60);if(gpio1[0x818/4]&bit)last[2]|=LEO_AUDIO_F_MIC_BIAS;}\n'),
    (CPP, 'extern "C" int ios6leo_audio_mic_test(unsigned ms,uint32_t out[8])\n{\n', '''static bool cap_ready(void);static int cap_test(unsigned,uint32_t,uint32_t *);
extern "C" int ios6leo_audio_mic_test(unsigned ms,uint32_t out[8]){return ios6leo_audio_mic_test_rate(ms,0,out);}
extern "C" int ios6leo_audio_mic_test_rate(unsigned ms,uint32_t rate,uint32_t out[8])
{
'''),
    (CPP, ' if(ms<100U||ms>3000U||!out)return LEO_AUDIO_E_ARGS;\n', ' if(ms<100U||ms>3000U||!out||(rate&&rate!=8000U&&rate!=16000U))return LEO_AUDIO_E_ARGS;\n if(cap_ready())return cap_test(ms,rate,out);\n'),
    (CPP, '\nstatic bool audio_try_lock(void)\n{\n', '\n' + CAPTURE + 'static bool audio_try_lock(void)\n{\n'),
    (CPP, '  bool leave=!engWant&&(', '  bool leave=!engWant&&!capTest&&('),
    (CPP, '   IOLockLock(engineLock);\n    eng_publish(); /* FED moved */\n', '   cap_step();\n    IOLockLock(engineLock);\n    eng_publish(); /* FED moved */\n'),
    (CPP, '  teardown(&run);\n  ALOG("engine run ended', '  cap_finish();\n  teardown(&run);\n  ALOG("engine run ended'),
    (CPP, ' if(engOwner!=owner)result=kIOReturnNotOpen;\n else if(engAlive&&rate!=engRate)', ' const uint32_t shmBytes=LEO_AUDIO_SHM_BYTES+(micMode?LEO_AUDIO_MIC_FRAMES*2U:0U);\n if(engOwner!=owner)result=kIOReturnNotOpen;\n else if(engAlive&&rate!=engRate)'),
    (CPP, 'kIOMemoryKernelUserShared,LEO_AUDIO_SHM_BYTES,4096)', 'kIOMemoryKernelUserShared,shmBytes,4096)'),
    (CPP, 'for(uint32_t i=0;i<(uint32_t)LEO_AUDIO_SHM_BYTES;i++)va[i]=0;\n', 'for(uint32_t i=0;i<shmBytes;i++)va[i]=0;\n   capSeen=0;\n   if(micMode>1U){engHeader[LEO_AUDIO_SHM_MIC_FRAMES]=LEO_AUDIO_MIC_FRAMES;engHeader[LEO_AUDIO_SHM_MIC_OFFSET]=LEO_AUDIO_SHM_BYTES;}\n'),
    (CPP, ' if(!enabled||!platform||engineLock)return;\n', ''' if(!enabled||!platform||engineLock)return;
 (void)PE_parse_boot_argn("leo_mic",&micMode,sizeof(micMode));
 if(micMode>1U&&micMode!=8000U&&micMode!=16000U)micMode=1;
 micRate=micMode==16000U?16000U:8000U;
'''),
    (SER, 'int ios6leo_audio_mic_test(unsigned ms,uint32_t out[8]);\n', 'int ios6leo_audio_mic_test(unsigned ms,uint32_t out[8]);\nint ios6leo_audio_mic_test_rate(unsigned ms,uint32_t rate,uint32_t out[8]);\n'),
    (SER, 'static unsigned micMs;', 'static unsigned micMs,micHz;'),
    (SER, 'ios6leo_audio_mic_test(micMs,micOut)', 'ios6leo_audio_mic_test_rate(micMs,micHz,micOut)'),
    (SER, '  usb_printf(" wifi            Wi-Fi state, network, RSSI\\n', '  usb_printf(" mic [MS [HZ]]   microphone level (numbers only), 100..3000 ms; mic 1 = result; HZ 8000|16000 with leo_mic\\n");\n  usb_printf(" wifi            Wi-Fi state, network, RSSI\\n'),
    (SER, 'unsigned ms=parse_number(&rest);if(!ms)ms=1000;\n  if(ms==1U||micBusy', 'unsigned ms=parse_number(&rest),rate=parse_number(&rest);if(!ms)ms=1000;\n  if(ms==1U||micBusy'),
    (SER, 'else{micMs=ms;micBusy=1;', 'else{micMs=ms;micHz=rate;micBusy=1;'),
    (SER, '(int)micOut[4],(int)micOut[5],micOut[6],micOut[7]);\n', '''(int)micOut[4],(int)micOut[5],micOut[6],micOut[7]);
  uint32_t s[8];ios6leo_audio_mic_state(s);
  usb_printf("mic peak=%d of 32767; leo_mic=%u step=%u error=%d opened=%u rate=%u over %u ms, reads by iOS=%u buffers=%u\\n",
   (int)micOut[5]>-(int)micOut[4]?(int)micOut[5]:-(int)micOut[4],s[0],s[1],(int)s[2],s[3],s[4],s[5],s[6],s[7]);
'''),
]


def build(edits, undo):
    texts, bad = {}, 0
    for path, old, new in edits:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        end = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', end) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


args = sys.argv[1:]
what = args.pop(0) if args[:1] and args[0] in ('pacmark', 'mic', 'all') else 'all'
mode = args[0] if args else 'check'
if mode not in ('check', 'write', 'undo', 'out') or mode == 'out' and len(args) != 2:
    sys.exit(__doc__)
edits = {'pacmark': PACMARK, 'mic': MIC, 'all': PACMARK + MIC}[what]
texts = build(edits[::-1] if mode == 'undo' else edits, mode == 'undo')
print(what, 'all', len(edits), 'places found;', len(texts), 'files would change')
if mode == 'out':
    os.makedirs(args[1], exist_ok=True)
    for p, t in texts.items():
        with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
            f.write(t)
elif mode in ('write', 'undo'):
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for p, t in texts.items():
        with open(p, 'wb') as f:
            f.write(t)
    print('UNDONE' if mode == 'undo' else 'WRITTEN')
