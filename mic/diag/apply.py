"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   serial command "mic s" for the microphone. Without a word: check only.
Comes AFTER mic\\apply.py mic (in the tree since B2) and must be undone before it. Changes IOS6LeoAudio.cpp, IOS6LeoAudio.h in the
tree and usb-serial\\IOS6LeoUSBSerial.cpp (the build copies that one into the tree).
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo takes exactly the added text out again.

  mic s     leo_mic, the step the microphone is at, the last error; the level of the last second (also while iOS records);
            then every step of the last opening: result of the DSP / codec / clock call and ms since the opening began
Nothing runs without leo_mic: cap_step() returns before any of the added lines."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
CPP, H, SER = A + 'IOS6LeoAudio.cpp', A + 'IOS6LeoAudio.h', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'

# (file, text that is there, text that takes its place)
EDITS = [
    (H, 'void ios6leo_audio_mic_state(uint32_t out[8]);\n', '''void ios6leo_audio_mic_state(uint32_t out[8]);
/* "mic s": line 0..4 as text (at most cap bytes); returns 0 when there is no such line. */
int ios6leo_audio_mic_line(unsigned line,char *out,unsigned cap);
'''),
    (CPP, 'static int capLow,capHigh;static uint32_t capSum,capFrames,capBase,capReal;\n',
     '''static int capLow,capHigh;static uint32_t capSum,capFrames,capBase,capReal;
/* for "mic s": result and time of every step of the last opening, level of the last second */
static int capStepResult[CAP_DETACH+1];static uint32_t capStepMs[CAP_DETACH+1],capStepsDone,capStepsBad;static uint64_t capBeganAt;
static uint32_t capWinPeak,capWinSum,capWinCount,capPeakNow,capMeanNow;
static int capLastError; /* capError is cleared as soon as the client pauses */
'''),
    (CPP, ' capError=error;capStatus=(uint32_t)status;capFailedAt=capStep;\n', ' capError=capLastError=error;capStatus=(uint32_t)status;capFailedAt=capStep;\n'),
    (CPP, '  capSum+=(uint32_t)(v<0?-v:v);\n', '''  capSum+=(uint32_t)(v<0?-v:v);
  capWinSum+=(uint32_t)(v<0?-v:v);if((uint32_t)(v<0?-v:v)>capWinPeak)capWinPeak=(uint32_t)(v<0?-v:v);
'''),
    (CPP, ' if(untouched)capUntouched++;\n capFrames+=CAP_FRAMES;\n', ''' if(untouched)capUntouched++;
 if(++capWinCount>=micRate/(uint32_t)CAP_FRAMES){
  capPeakNow=capWinPeak;capMeanNow=capWinSum/(capWinCount*(uint32_t)CAP_FRAMES);capWinPeak=capWinSum=capWinCount=0;
 }
 capFrames+=CAP_FRAMES;
'''),
    (CPP, '  capOpens++;capRated=capClock=', '''  capBeganAt=now_ns();capStepsDone=capStepsBad=capStatus=capFailedAt=0;capLastError=0;capWinPeak=capWinSum=capWinCount=capPeakNow=capMeanNow=0;
  capOpens++;capRated=capClock='''),
    (CPP, '  ALOG("mic: closed error=%d buffers=%u real rate=%u",capError,capTaken,capReal);\n }\n cap_publish();\n', '''  ALOG("mic: closed error=%d buffers=%u real rate=%u",capError,capTaken,capReal);
 }
 if(capStep!=now){
  bool bad=capError&&capFailedAt==now;
  capStepResult[now]=bad&&!r?(capStatus?(int)capStatus:capError):r;capStepMs[now]=span_ns_ms(now_ns()-capBeganAt);
  capStepsDone|=1U<<now;if(bad)capStepsBad|=1U<<now;
 }
 cap_publish();
'''),
    (CPP, '/* out[0]=leo_mic, [1]=step now,', '''extern "C" int ios6leo_audio_mic_line(unsigned line,char *out,unsigned cap)
{
 static const char *const names[CAP_DETACH+1]={"off","bias","path","digital","analog","acdb","prepare","standby","commit","attach","open","wait","run",
  "close","unbias","analog-off","digital-off","detach"};
 if(line>4U||!out||cap<2U)return 0;
 if(line==0U){
  snprintf(out,cap,"mic s: leo_mic=%u now=%s opened=%u times, last error=%d at %s status=%x%s",
   micMode,names[capStep],capOpens,capLastError,names[capFailedAt],capStatus,capDead?", off until the next start":"");
  return 1;
 }
 if(line==1U){
  snprintf(out,cap,"mic s: last second peak=%u mean=%u of 32767, buffers=%u empty=%u, DSP gives %u Hz (asked %u), ring end=%u, reads by iOS=%u",
   capPeakNow,capMeanNow,capTaken,capUntouched,capReal,micRate,capEnd,engHeader?engHeader[LEO_AUDIO_SHM_MIC_CLIENT]:0U);
  return 1;
 }
 /* three lines: the console cuts a line at 255 characters */
 const unsigned first=line==2U?(unsigned)CAP_BIAS:line==3U?(unsigned)CAP_ATTACH:(unsigned)CAP_RUN,end=line==2U?(unsigned)CAP_ATTACH:line==3U?(unsigned)CAP_RUN:(unsigned)CAP_DETACH+1U;
 unsigned at=(unsigned)snprintf(out,cap,line==4U?"mic s: stop":"mic s: start");
 for(unsigned i=first;i<end&&at<cap;i++){
  if(!(capStepsDone&1U<<i))at+=(unsigned)snprintf(out+at,cap-at," %s=-",names[i]);
  else at+=(unsigned)snprintf(out+at,cap-at," %s=%x@%u%s",names[i],(uint32_t)capStepResult[i],capStepMs[i],capStepsBad&1U<<i?"!!":"");
 }
 return 1;
}
/* out[0]=leo_mic, [1]=step now,'''),
    (SER, 'int ios6leo_audio_mic_test_rate(unsigned ms,uint32_t rate,uint32_t out[8]);\n',
     'int ios6leo_audio_mic_test_rate(unsigned ms,uint32_t rate,uint32_t out[8]);\nint ios6leo_audio_mic_line(unsigned line,char *out,unsigned cap);\n'),
    (SER, 'mic 1 = result; HZ 8000|16000 with leo_mic\\n");\n',
     'mic 1 = result; HZ 8000|16000 with leo_mic\\n");\n  usb_printf(" mic s           microphone: step, last error, level now, result of every step\\n");\n'),
    (SER, '  /* Microphone self-test on its own thread; "mic 1" = last result only. */\n', '''  if(*rest=='s'){char text[250];for(unsigned n=0;ios6leo_audio_mic_line(n,text,sizeof(text));n++)usb_printf("%s\\n",text);usb_printf("hd2> ");return;}
  /* Microphone self-test on its own thread; "mic 1" = last result only. */
'''),
]


def build(undo):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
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
mode = args[0] if args else 'check'
if mode not in ('check', 'write', 'undo', 'out') or mode == 'out' and len(args) != 2:
    sys.exit(__doc__)
result = build(mode == 'undo')
print('all', len(EDITS), 'places found;', len(result), 'files would change')
if mode == 'out':
    os.makedirs(args[1], exist_ok=True)
    for p, t in result.items():
        with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
            f.write(t)
elif mode in ('write', 'undo'):
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for p, t in result.items():
        with open(p, 'wb') as f:
            f.write(t)
    print('UNDONE' if mode == 'undo' else 'WRITTEN')
