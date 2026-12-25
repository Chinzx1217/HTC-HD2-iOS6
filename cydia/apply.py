"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   permanent overlay HD2DATA.BIN (leo_persist=1) into the kernel tree. Without a word: check only.
Off by default: without the boot argument leo_persist the kernel behaves as before.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back.
Places are found by their text, so other changes to the same files do not matter."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
HFS, SD, SER = A + 'IOS7LeoHFSFile.cpp', A + 'IOS7LeoSDCC2.cpp', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
FILES, EXEC, SHUT = X + r'\iokit\conf\files.arm', X + r'\bsd\kern\kern_exec.c', X + r'\bsd\kern\kern_shutdown.c'
C = W + r'\cydia'
NEW = {A + 'leo_persist.c': C + r'\persist\leo_persist.c', A + 'leo_persist.h': C + r'\persist\leo_persist.h',
       A + 'IOS6LeoPersist.h': C + r'\src\IOS6LeoPersist.h', A + 'IOS6LeoPersistCard.h': C + r'\src\IOS6LeoPersistCard.h'}
PLATFORM = 'iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/'
CARD_API = '''#define IOS6_LEO_PERSIST_AREAS 64U
extern "C" int ios6leo_persist_bind(const struct fl32_extent *,uint32_t);
extern "C" int ios6leo_persist_read(uint64_t,uint32_t,uint8_t *);
extern "C" int ios6leo_persist_write(uint64_t,uint32_t,const uint8_t *);
'''

# (file, old text, new text); the old text must be there exactly once
def after(f, at, add): return (f, at, at + add)
def before(f, at, add): return (f, at, add + at)


EDITS = [
    after(FILES, PLATFORM + 'leo_cow.c standard\n', PLATFORM + 'leo_persist.c standard\n'),
    # ---- root file ----
    after(HFS, '#include "leo_cow.h"\n', '''#include "leo_persist.h" /* leo_persist=1: IOS6LeoPersist.h */
#include "IOS6LeoBackgroundThread.h"
#include <pexpert/pexpert.h>
extern "C" {
#include <mach/mach_time.h>
}
''' + CARD_API + 'struct LeoPersistState;\n'),
    after(HFS, ' bool initializeCow();void cowStatus(IOReturn,bool,bool);\n', ''' LeoPersistState *persist; /* IOS6LeoPersist.h; 0 = RAM overlay as before */
 static int persistPlace(LeoPersistState *,uint32_t,uint32_t,uint64_t *,uint32_t *);
 static int persistCardRead(void *,uint32_t,uint32_t,void *);static int persistCardWrite(void *,uint32_t,uint32_t,const void *);
 static int persistBaseRead(void *,uint32_t,uint32_t,void *);static void persistLock(void *);static void persistUnlock(void *);
 static void persistThread(void *,wait_result_t);void persistLoop();
 void persistLocate(const fl32_io *);bool persistBaseId(uint32_t *);bool initializePersist();void persistRelease();
 IOReturn persistReadWrite(IOMemoryDescriptor *,UInt64,UInt64,IOStorageCompletion *);
 UInt64 volumeSectors()const;
'''),
    (HFS, ' UInt64 fileBytes()const{return image.file_bytes;}\n', ' UInt64 fileBytes()const{return volumeSectors()*512U;}\n void persistFlush();void persistText(char *,unsigned);\n'),
    after(HFS, ' readCache=0;cacheDevice=0;lastCacheNote=0;cacheNotes=0;bulk=0;', 'persist=0;'),
    before(HFS, 'void IOS7LeoHFSFile::cowStatus(IOReturn error,bool wrote,bool synced)\n', '#include "IOS6LeoPersist.h"\n'),
    before(HFS, ' if(leoAhead){LeoReadAhead *done=leoAhead;', ' if(result==FL32_OK)persistLocate(&io);\n'),
    (HFS, ' if(!initializeCow()){phase(StorageFailed', ' if(!initializePersist()&&!initializeCow()){phase(StorageFailed'),
    (HFS, '!initialized||!cowReady||!count||block>=image.image_sectors||\n    count>image.image_sectors-block||',
     '!initialized||!cowReady||!count||block>=volumeSectors()||\n    count>volumeSectors()-block||'),
    before(HFS, ' IOStorageCompletion saved=*completion;UInt64 completed=0;IOReturn result=kIOReturnSuccess;UInt8 bytes[512];bool wrote=false',
           ' if(persist)return persistReadWrite(buffer,block,count,completion);\n'),
    (HFS, 'return kIOReturnNotReady;*v=image.image_sectors-1;', 'return kIOReturnNotReady;*v=volumeSectors()-1;'),
    # ---- card ----
    before(SD, 'class IOS7LeoSDCC2;\n', CARD_API),
    after(SD, ' int slotFetch(unsigned,uint32_t,uint8_t *);\n',
          ' int persistBind(const struct fl32_extent *,uint32_t);int persistRead(uint64_t,uint32_t,uint8_t *);int persistWrite(uint64_t,uint32_t,const uint8_t *);\n'),
    before(SD, 'int IOS7LeoSDCC2::slotWrite(unsigned which,', '#include "IOS6LeoPersistCard.h"\n'),
    after(SD, ' if(result==LEO_SD_OK&&(!physical||physical>=card.sectors))result=LEO_SD_ARGUMENT;\n',
          ' if(result==LEO_SD_OK&&persistTouches(physical))result=LEO_SD_ARGUMENT; /* HD2DATA.BIN belongs to leo_persist */\n'),
    # ---- how often SpringBoard was started; everything out before the power goes ----
    after(EXEC, 'static volatile uint32_t leo_save_starts;\n', 'uint32_t ios6leo_springboard_starts(void);\nuint32_t ios6leo_springboard_starts(void) { return (leo_save_starts); }\n'),
    before(SHUT, '#if NETWORKING\n\t/*\n\t * Can\'t just use an splnet()', '''#if defined(BOARD_CONFIG_QSD8250_LEO)
	if (paniced != RB_PANIC) {
		extern void ios6leo_persist_flush(void);
		ios6leo_persist_flush();	/* leo_persist=1: last changes onto the card */
	}
#endif
'''),
    # ---- USB console ----
    after(SER, 'void ios6leo_torch_command(int level,char *out,unsigned cap);\n', 'void ios6leo_persist_command(char *out,unsigned cap);\n'),
    after(SER, '  usb_printf(" torch 1|2|3|on|off  camera LED, on = 1; torch s = state\\n");\n', '  usb_printf(" persist         state of HD2DATA.BIN (leo_persist=1)\\n");\n'),
    before(SER, ' }else if(word(line,"sd",&rest)){\n', ''' }else if(word(line,"persist",&rest)){
  char text[460];ios6leo_persist_command(text,sizeof(text));
  for(const char *p=text;*p;){char part[120];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}
'''),
]


def build(undo):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        a, b = (x.encode() for x in ((new, old) if undo else (old, new)))
        if texts[path].count(a) != 1 or (not undo and texts[path].count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr(a[:70]))
            bad = 1
            continue
        texts[path] = texts[path].replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


args = sys.argv[1:]
undo = args[:1] == ['undo']
there = [n for n in NEW if os.path.exists(n)]
if undo and len(there) != len(NEW) or not undo and there:
    sys.exit('NOTHING WRITTEN: the new files are ' + ('not ' if undo else 'already ') + 'in the tree')
texts = build(undo)
print('all places found;', len(texts) + len(NEW), 'files would change')
new = {n: open(s, 'rb').read() for n, s in NEW.items()}
if args[:1] == ['out']:
    os.makedirs(args[1], exist_ok=True)
    for p, t in list(texts.items()) + list(new.items()):
        with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
            f.write(t)
elif args[:1] == ['write'] or undo:
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for p, t in texts.items():
        with open(p, 'wb') as f:
            f.write(t)
    for n, t in new.items():
        if undo:
            os.remove(n)
        else:
            with open(n, 'wb') as f:
                f.write(t)
    print('UNDONE' if undo else 'WRITTEN')
