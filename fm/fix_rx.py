"""fix_rx.py [write [my-lock] | undo [my-lock] | out DIR]   On top of apply.py + fix_load.py + fix_page.py. Without a word: check only.
Only IOS6LeoFM.h. Volume: a low iOS volume no longer becomes 0 in the receiver. Serial, to try settings with one kernel:
 fm y          signal of all channels 87.5-108.0 (about 20 s), strongest ones first; fm r HEX [n]   read a receiver register
 fm i 0|1|2|3  start sequence: 0 ours, 1 CyanogenMod's HD2 driver, 2 the order recorded from HTC's app, 3 Spirit2
 fm m 0|1      soft mute (register 05 bit 0); fm h 0|1 HiLo injection (register 01 bit 4); fm p 0|1 AUX input off/on
Sources: CyanogenMod gingerbread android_hardware_fm_bcm4325.cpp, mikereidis/spirit2_free tnr_bch.c, Linux radio-bcm2048.c.
Defaults are as before, apart from the volume."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
FM = A + 'IOS6LeoFM.h'
EDITS = [
    (FM, "R_FMRSSI=0x0f,R_MASK", "R_CARRIER=0x0e,R_FMRSSI=0x0f,R_MASK"),
    (FM, """struct FmRds{
""", """/* Volume of iOS (0..32768, linear) -> register f8 (0..255). Square root: a low volume stays above 0, 0 stays 0, full is full. */
static int fm_volume(uint32_t gain){
 if(gain>32768U)gain=32768U;
 uint32_t v=0;while(v<255U&&(v+1U)*(v+1U)*32768U<=gain*65025U)v++;
 return gain&&!v?1:(int)v;
}
struct FmRds{
"""),
    (FM, """static uint32_t fmWantKhz;""", """/* tries over the serial line */
static volatile bool fmWantSoft,fmWantHiLo,fmWantScan,fmWantAux=true;static bool fmAuxOn=true;
static volatile uint32_t fmWantRead;static volatile unsigned fmWantStart;static unsigned fmStart;
static uint32_t fmWantKhz;"""),
    (FM, "const int v=0x1c|(quiet?0x02:0)|(fmWantUs?0x40:0);", "const int v=0x1c|(quiet?0x02:0)|(fmWantUs?0x40:0)|(fmWantSoft?0x01:0);"),
    (FM, " const int v=fmWantMono?0x08:0x02;\n", " const int v=(fmWantMono?0x08:fmStart==1U?0x04:fmStart==3U?0x06:0x02)|(fmWantHiLo?0x10:0);\n"),
    (FM, """ if((r=fm_set1(R_SYS,3)))return r;                 /* FM on, RDS on */
 IOSleep(300);
""", """ fmStart=fmWantStart;                              /* fm i N */
 if(fmStart==1U||fmStart==3U){                     /* both write the power register twice */
  const uint8_t power=fmStart==1U?1:3;             /* 1: FM without RDS */
  if((r=fm_set1(R_SYS,power)))return r;
  IOSleep(50);if((r=fm_set1(R_SYS,power)))return r;
  IOSleep(300);
  if(fmStart==1U){if((r=fm_mode()))return r;if(!fm_get(R_REV,1,b))fmRevision=b[0];return fm_audio(true);}
 }else{
 if((r=fm_set1(R_SYS,3)))return r;                 /* FM on, RDS on */
 IOSleep(300);
 }
"""),
    (FM, " (void)fm_set2(R_SSTEP,FM_STEP);\n", " if(fmStart!=2U)(void)fm_set2(R_SSTEP,FM_STEP);    /* not in the order recorded from HTC's app */\n"),
    (FM, " if((r=fm_set2(R_FREQ,khz-FM_BASE))||(r=fm_get", """ if(fmStart==1U){const uint32_t v=khz-FM_BASE;if(fm_set1(R_FREQ,(uint8_t)v)||fm_set1(R_FREQ+1,(uint8_t)(v>>8)))return -1;}
 else if(fm_set2(R_FREQ,khz-FM_BASE))return -1;
 if((r=fm_get"""),
    (FM, " const int r=fm_set1(R_RDS0,2);(void)fm_set2(R_MASK,0x0200);", " if(fmStart==1U){fm_publish_rds();return 0;}        /* no RDS */\n const int r=fm_set1(R_RDS0,2);(void)fm_set2(R_MASK,0x0200);"),
    (FM, "  fmAuxRun=s[0];uint32_t status=0;", "  fmAuxRun=s[0];fmAuxOn=true;uint32_t status=0;"),
    (FM, """ int volume=fmWantVolume>=0?fmWantVolume:(int)(s[2]>>7);if(volume>255)volume=255;
""", """ if(s[0]&&fmAuxOn!=fmWantAux){fmAuxOn=fmWantAux;uint32_t status=0;const int r=ios6leo_audio_fm_aux(fmAuxOn?1:0,&status);fmAuxStatus=status;IOLog("leo-fm: AUX %s, r=%d status=%x\\n",fmAuxOn?"on":"off",r,(unsigned)status);}
 int volume=fmWantVolume>=0?fmWantVolume:fm_volume(s[2]);if(volume>255)volume=255;
"""),
    (FM, """/* Twice a second or so: RDS,""", """/* fm r: one register, only read. */
static void fm_read(uint32_t what){
 uint8_t b[4]={0,0,0,0};unsigned n=0;const int r=fm_get((uint8_t)what,(uint8_t)(what>>8),b,&n);
 IOLog("leo-fm: register %02x r=%d n=%u: %02x %02x %02x %02x\\n",(unsigned)(what&0xffU),r,n,b[0],b[1],b[2],b[3]);
}
/* fm y: signal and carrier error of every channel, silent meanwhile; then back to where it was. false: the chip does not answer. */
static bool fm_scan(void){
 enum{CHANNELS=(FM_HIGH-FM_LOW)/FM_STEP+1};
 static int8_t level[CHANNELS],error[CHANNELS];const uint32_t from=fmKhz;unsigned n=0;
 fm_state(FM_SEEKING);(void)fm_audio(true);
 IOLog("leo-fm: scan, start sequence %u, control %x\\n",fmStart,(unsigned)fmCtrlNow);
 for(;n<(unsigned)CHANNELS&&!fm_newer();n++){
  uint8_t b[1];if(fm_search(FM_LOW+n*FM_STEP,1,true)<0)return false;
  IOSleep(30);if(fm_get(R_FMRSSI,1,b))return false;
  level[n]=(int8_t)b[0];if(fm_get(R_CARRIER,1,b))return false;
  error[n]=(int8_t)b[0];
 }
 for(unsigned i=0;i<n;i+=10U){
  char t[90];unsigned at=0;t[0]=0;
  for(unsigned k=i;k<n&&k<i+10U;k++)at+=(unsigned)snprintf(t+at,sizeof(t)-at," %d",(int)level[k]);
  IOLog("leo-fm: %u:%s\\n",(unsigned)(FM_LOW+i*FM_STEP),t);
 }
 for(unsigned round=0;round<12U&&n;round++){
  unsigned best=0;for(unsigned k=1;k<n;k++)if(level[k]>level[best])best=k;
  if(level[best]<=-110)break;
  IOLog("leo-fm: strong %u kHz rssi %d carrier error %d\\n",(unsigned)(FM_LOW+best*FM_STEP),(int)level[best],(int)error[best]);
  level[best]=-128;
 }
 return fm_tune(from)>=0;
}
/* Twice a second or so: RDS,"""),
    (FM, """  if(good&&dump)fm_dump();
""", """  if(good&&dump)fm_dump();
  if(good&&fmWantRead){const uint32_t what=fmWantRead;fmWantRead=0;fm_read(what);}
  if(good&&fmWantScan){fmWantScan=false;good=fm_scan();}
  if(good&&fmWantStart!=fmStart){IOLog("leo-fm: start sequence %u\\n",fmWantStart);(void)fm_set1(R_SYS,0);IOSleep(100);good=false;}
"""),
    (FM, """ else if(c=='q'){""", """ else if(c=='i'&&digits&&v<=3){fmWantStart=(unsigned)v;fm_wish(-1,0,0,0);}
 else if(c=='m'&&digits){fmWantSoft=v!=0;fm_wish(-1,0,0,0);}
 else if(c=='h'&&digits){fmWantHiLo=v!=0;fm_wish(-1,0,0,0);}
 else if(c=='p'&&digits){fmWantAux=v!=0;fm_wish(-1,0,0,0);}
 else if(c=='y'){if(fmState==(uint32_t)FM_OFF){emit("fm y: switch it on first\\n");return;}fmWantScan=true;fm_wish(-1,0,0,0);emit("fm y: about 20 s\\n");return;}
 else if(c=='r'){                                    /* hexadecimal register, bytes 1..4; not the RDS store */
  const char *p=rest+1;uint32_t reg=0;unsigned got=0;int n=0;while(*p==' ')p++;
  for(;got<2U;p++,got++){const char x=*p;if(x>='0'&&x<='9')reg=reg*16U+(uint32_t)(x-'0');else if(x>='a'&&x<='f')reg=reg*16U+(uint32_t)(x-'a')+10U;else break;}
  if(!fm_number(p,&n))n=1;
  if(!got||n<1||n>4||!(reg<=0x29U||reg==0x4dU||reg==0x90U||reg>=0xf8U)||fmState==(uint32_t)FM_OFF){emit("fm r HEX [1-4], radio on, registers 00-29 4d 90 f8-ff\\n");return;}
  fmWantRead=reg|(uint32_t)n<<8;fm_wish(-1,0,0,0);return;
 }
 else if(c=='q'){"""),
    (FM, "| l N limit | q registers\\n", "| l N limit | q registers | y scan | r HEX [n] read | i 0-3 start sequence | m 0|1 soft mute | h 0|1 HiLo | p 0|1 AUX\\n"),
]


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo, texts, bad = args[:1] == ['undo'], {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1:
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    print('all places found')
    if not args:
        return
    if args[0] != 'out' and os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    if args[0] == 'out':
        os.makedirs(args[1], exist_ok=True)
    for p, t in texts.items():
        with open(os.path.join(args[1], os.path.basename(p)) if args[0] == 'out' else p, 'wb') as f:
            f.write(t)
    print('UNDONE' if undo else 'WRITTEN')


main()
