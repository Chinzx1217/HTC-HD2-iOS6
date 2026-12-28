"""trace.py [write | undo]   (no word = look only)   boot word leo_iotrace=1: a line for each of the first 3000 reads of the volume:
"IOTRACE ms us-it-took program first-sector sectors". For measuring only, off without the word (one comparison per read)."""
import os
import sys
F = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoPersist.h'
EDITS = [
    ('IOReturn IOS7LeoHFSFile::persistReadWrite(', '''extern "C" void proc_selfname(char *,int);
static int persistTrace=-1;static uint32_t persistTraced;   /* leo_iotrace=1 */
IOReturn IOS7LeoHFSFile::persistReadWrite('''),
    (' if(in){fileStats.file_requests++;s->lastRead=mach_absolute_time();}\n', ''' if(in){fileStats.file_requests++;s->lastRead=mach_absolute_time();}
 if(persistTrace<0){int on=0;(void)PE_parse_boot_argn("leo_iotrace",&on,sizeof(on));persistTrace=on==1;}
 const uint64_t traceAt=persistTrace?mach_absolute_time():0;
'''),
    (''' cowStatus(result,!in&&index,false);
 IOLockUnlock(mutex);
''', ''' cowStatus(result,!in&&index,false);
 IOLockUnlock(mutex);
 if(persistTrace&&in&&persistTraced<3000U){
  char me[17];bzero(me,sizeof(me));proc_selfname(me,sizeof(me));persistTraced++;
  IOLog("IOTRACE %u %u %s %llu %llu\\n",(unsigned)(traceAt/1000000ULL),(unsigned)((mach_absolute_time()-traceAt)/1000ULL),me,(unsigned long long)block,(unsigned long long)count);
 }
'''),
]
word = sys.argv[1] if sys.argv[1:] else ''
if word not in ('', 'write', 'undo'):
    sys.exit(__doc__)
raw = open(F, 'rb').read()
t = raw.decode('latin1').replace('\r\n', '\n')
for old, new in reversed(EDITS) if word == 'undo' else EDITS:
    a, b = (new, old) if word == 'undo' else (old, new)
    if t.count(a) != 1 or (word != 'undo' and new in t):
        sys.exit('NOTHING WRITTEN: found %d times: %.60r' % (t.count(a), a))
    t = t.replace(a, b)
print('all %d places found' % len(EDITS))
if word:
    open(F, 'wb').write((t.replace('\n', '\r\n') if b'\r\n' in raw else t).encode('latin1'))
    print('WRITTEN' if word == 'write' else 'UNDONE')