"""fix_rx2.py [write [my-lock] | undo [my-lock] | out DIR]   On top of fix_rx.py. Without a word: check only.
Only IOS6LeoFM.h. To find out whether the antenna reaches the receiver, with numbers and without listening:
 fm g [s]      signal at the tuned frequency, one line a second for s seconds (20, at most 60): average, lowest, highest, carrier error,
               plug, microphone contact of the plug (GPIO 35, only read). Pull the plug or touch it meanwhile. The sound goes on.
 fm y          has one line more: middle and strongest of the band, how many channels reach -107 and -95
Volume: any iOS volume above 0 gives the receiver at least 32 of 255. iOS keeps an own volume for headphones; on 25 Dec it was 38 of
32768, which fix_rx.py makes 8 of 255, still hard to hear. 0 stays 0, full is full.
Numbers: BCM4329 data sheet 4329-DS105-R, table 24: RSSI -110 to -30 dBm, 26 dB signal to noise at -107 (typical) to -102 dBm."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
FM = A + 'IOS6LeoFM.h'
EDITS = [
    (FM, ''' return gain&&!v?1:(int)v;
}
''', ''' return gain&&v<32U?32:(int)v;                    /* the lowest steps would be below the hiss of the amplifier */
}
/* Middle and strongest of n readings, and how many reach the two marks. */
static void fm_band_numbers(const int8_t *p,unsigned n,int out[4]){
 out[0]=out[1]=-128;out[2]=out[3]=0;
 for(unsigned i=0;i<n;i++){
  unsigned below=0,same=0;for(unsigned k=0;k<n;k++){if(p[k]<p[i])below++;else if(p[k]==p[i])same++;}
  if(below<=n/2U&&below+same>n/2U)out[0]=p[i];
  if(p[i]>out[1])out[1]=p[i];
  if(p[i]>=-107)out[2]++;
  if(p[i]>=-95)out[3]++;
 }
}
'''),
    (FM, "static volatile uint32_t fmWantRead;", "static volatile uint32_t fmWantRead;static volatile unsigned fmWantLevel;"),
    (FM, ''' for(unsigned round=0;round<12U&&n;round++){
''', ''' int all[4];fm_band_numbers(level,n,all);
 IOLog("leo-fm: band of %u channels: middle %d, strongest %d, %d reach -107, %d reach -95\\n",n,all[0],all[1],all[2],all[3]);
 for(unsigned round=0;round<12U&&n;round++){
'''),
    (FM, '''/* Twice a second or so: RDS,''', '''static bool fm_look(bool slow);
/* fm g: the signal where it is tuned, ten readings a line. Sound and plug are looked after as in the thread. false: no answer. */
static bool fm_level(unsigned seconds){
 for(unsigned s=0;s<seconds&&!fm_newer();s++){
  const bool path=fm_sound();if(fm_audio(!path||!fmJack||fmWantMute))return false;
  int sum=0,low=127,high=-128;uint8_t b[1],c[1]={0};
  for(unsigned i=0;i<10U;i++){
   if(fm_get(R_FMRSSI,1,b))return false;
   const int v=(int8_t)b[0];sum+=v;if(v<low)low=v;if(v>high)high=v;
   IOSleep(90);
  }
  if(fm_get(R_CARRIER,1,c)||!fm_look(false))return false;
  uint32_t a[6];ios6leo_audio_fm_state(a);
  IOLog("leo-fm: level %u kHz: %d, %d to %d, carrier error %d, plug %u, microphone pin %u, volume %d, rds groups %u\\n",(unsigned)fmKhz,(sum-5)/10,low,high,
   (int)(int8_t)c[0],a[1]==2U?1U:0U,(unsigned)((rd(2,0xc20)>>(35U-16U))&1U),fmVolumeNow,(unsigned)fmRds.groups);
 }
 return true;
}
/* Twice a second or so: RDS,'''),
    (FM, '''  if(good&&fmWantScan){''', '''  if(good&&fmWantLevel){const unsigned s=fmWantLevel;fmWantLevel=0;good=fm_level(s);}
  if(good&&fmWantScan){'''),
    (FM, ''' else if(c=='y'){''', ''' else if(c=='g'){
  if(fmState==(uint32_t)FM_OFF){emit("fm g: switch it on first\\n");return;}
  fmWantLevel=!digits||v<1?20U:v>60?60U:(unsigned)v;fm_wish(-1,0,0,0);return;
 }
 else if(c=='y'){'''),
    (FM, "| y scan |", "| y scan | g [s] level |"),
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
