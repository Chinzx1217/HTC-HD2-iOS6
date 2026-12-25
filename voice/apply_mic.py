"""apply_mic.py [write [my-lock] | undo [my-lock] | out DIR]   microphone: louder on request, and its level in the log. One file: IOS6LeoAudio.cpp.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Places are found by their text.
leo_mic_gain=N   0..36 dB more for what iOS records (Voice Control, Voice Memos). Without it, or 0: every sample stays exactly as it is.
                 iOS sets a microphone gain itself, but the plug-in only keeps that number: nothing on this phone acts on it.
                 Loud parts are bent, not cut (above 20000 of 32767).
Always: the line "mic: closed ..." also says how loud the recording was before the gain: top = highest value, loud = mean of the loudest
second, quiet = mean of the quietest second. Numbers only."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(HERE)
AU = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoAudio.cpp'

EDITS = [
    ('static uint32_t micMode,micRate;        /* leo_mic; the rate the stream is opened with */\n',
     '''static uint32_t micMode,micRate;        /* leo_mic; the rate the stream is opened with */
static uint32_t micGainDb,micGain=256;  /* leo_mic_gain, and the same as a factor times 256 */
static uint32_t capRunTop,capRunLoud,capRunQuiet; /* of this recording: highest value, mean of its loudest and of its quietest second */
static int mic_louder(int v)
{
 if(micGain==256U)return v;
 uint32_t a=((uint32_t)(v<0?-v:v)*micGain)>>8;
 if(a>20000U){a-=20000U;if(a>300000U)a=300000U;a=20000U+a*12767U/(a+12767U);}
 return v<0?-(int)a:(int)a;
}
'''),
    ('(uint32_t)(v<0?-v:v)>capWinPeak)capWinPeak=(uint32_t)(v<0?-v:v);\n',
     '(uint32_t)(v<0?-v:v)>capWinPeak)capWinPeak=(uint32_t)(v<0?-v:v);\n  v=mic_louder(v);\n'),
    ('capWinPeak=capWinSum=capWinCount=0;\n }\n',
     '''capWinPeak=capWinSum=capWinCount=0;
  if(capPeakNow>capRunTop)capRunTop=capPeakNow;
  if(capMeanNow>capRunLoud)capRunLoud=capMeanNow;
  if(capMeanNow<capRunQuiet)capRunQuiet=capMeanNow;
 }
'''),
    ('capWinPeak=capWinSum=capWinCount=capPeakNow=capMeanNow=0;\n',
     'capWinPeak=capWinSum=capWinCount=capPeakNow=capMeanNow=0;capRunTop=capRunLoud=0;capRunQuiet=32768;\n'),
    ('ALOG("mic: closed error=%d buffers=%u real rate=%u",capError,capTaken,capReal);\n',
     'ALOG("mic: closed error=%d buffers=%u real rate=%u top=%u loud=%u quiet=%u gain=%u dB",capError,capTaken,capReal,capRunTop,capRunLoud,capRunQuiet,micGainDb);\n'),
    (' micRate=micMode==16000U?16000U:8000U;\n',
     ''' micRate=micMode==16000U?16000U:8000U;
 (void)PE_parse_boot_argn("leo_mic_gain",&micGainDb,sizeof(micGainDb));
 if(micGainDb>36U)micGainDb=0;
 {uint32_t g=4096;for(uint32_t i=0;i<micGainDb;i++)g=(g*1149U+512U)>>10;micGain=g>>4;} /* 1 dB = 1.122 */
'''),
]


def build(undo=False):
    with open(AU, 'rb') as f:
        t = f.read()
    eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
    bad = 0
    for old, new in reversed(EDITS) if undo else EDITS:
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', t.count(a), repr(old[:70]))
            bad = 1
            continue
        t = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return t


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    t = build(undo)
    print('all %d places found' % len(EDITS))
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        with open(args[1] + r'\IOS6LeoAudio.cpp', 'wb') as f:
            f.write(t)
    elif args:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        with open(AU, 'wb') as f:
            f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
