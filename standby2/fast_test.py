"""fast_test.py EMPTY-SCRATCH-DIR   PC test of leo_offfast on the real code, tree without the patch against tree with it.
Backlight: the functions of IOS7LeoBacklight.cpp, old and new side by side, 20000 random stories of keys, iOS requests and
bus failures. Without the switch the two must do the same bus writes and hold the same state at every step.
Keys: pollButtons and sendButtons of IOS7LeoHIDTouch.cpp the same way (packets, light calls, their order), and the switch's gain."""
import ctypes
import os
import re
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x40)
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apply  # noqa: E402

out = os.path.abspath(sys.argv[1])
os.makedirs(out, exist_ok=True)
GXX = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
new = {p: t.decode() for p, t in apply.build().items()}
old = {p: open(p, 'rb').read().decode() for p in new}


def func(text, head):
    at = text.index(head)
    return text[at:text.index('\n}\n', at) + 3]


def light(text, name):
    fields = re.search(r'    uint32_t appliedLevel,requestedLevel;.*?(?=public:)', text, re.S).group()
    init = '\n'.join(re.findall(r'^    (?:notes = 0;.*|physicalPressed=physicalPressOn.*|levelRetries=levelRetryTicks.*)$', text, re.M))
    body = ''.join(func(text, h) for h in ('IOReturn IOS7LeoBacklight::setProperties(', 'IOReturn IOS7LeoBacklight::setDisplayPower(',
                                           'void IOS7LeoBacklight::physicalPowerKey(', 'void IOS7LeoBacklight::retryPhysicalBlank('))
    a = body.index('    OSDictionary *dict'); b = body.index('        uint32_t requestedValue=')
    body = body[:a] + '    {\n' + body[b:]
    a = body.index('    OSCollectionIterator *keys'); b = body.index('    return kIOReturnSuccess;', a)
    body = body[:a] + body[b:]
    body = body.replace('(uint32_t)level->unsigned64BitValue()', 'wanted').replace('setProperties(OSObject *properties)', 'setProperties(uint32_t wanted)')
    return ('struct %s{unsigned notes;LeoPowerObservation powerObservation;IOLock *hardwareLock;\n%s int setProperties(uint32_t);int setDisplayPower(uint32_t);'
            'void physicalPowerKey(uint32_t,uint64_t);void retryPhysicalBlank();%s(){bzero(&powerObservation,sizeof(powerObservation));\n%s\n}};\n%s'
            % (name, fields, name, init, body.replace('IOS7LeoBacklight', name)))


def keys(text, name):
    body = func(text, 'void IOHIDEventService::sendButtons(') if 'IOHIDEventService::sendButtons(' in text else ''
    body += func(text, 'void IOHIDEventService::pollButtons(')
    return 'struct %s:KeysBase{void sendButtons();void pollButtons();};\n%s' % (name, body.replace('IOHIDEventService', name))


moving = func(new[apply.HID], 'static bool leo_buttons_moving(')
source = r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <vector>
#include <string>
#define CHECK(x) do{if(!(x)){printf("FAILED line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef uint32_t UInt32;typedef int IOReturn;typedef int IOLock;
#define kIOReturnSuccess 0
#define kIOReturnBadArgument 1
#define kIOReturnIOError 2
#define kIOReturnNotReady 3
#define IOLockAlloc() (new int(0))
#define IOLockLock(l) (void)0
#define IOLockUnlock(l) (void)0
#define IOLockTryLock(l) true
#define bzero(p,n) memset((void*)(p),0,n)
#define setProperty(a,b,c) (void)0
#define IOLog(...) (void)0
#define OSMemoryBarrier() (void)0
#include "IOS6LeoPowerObservation.h"
#include "IOS6LeoPowerButton.h"
#include "IOS6LeoBacklightProtocol.h"
#include "IOS6LeoButtons.h"
extern "C" volatile uint32_t ios6leo_off_fast;volatile uint32_t ios6leo_off_fast;
typedef std::vector<std::string> Trace;static Trace *trace;static uint64_t T;
static void say(const char *f,unsigned long long a,unsigned long long b=0){char s[99];snprintf(s,99,f,a,b);trace->push_back(s);}
static int *busBad;static int ios6leo_hardware_backlight(uint32_t level){int r=*busBad>0?(--*busBad,-1):0;say("write %llu bad %llu",level,r!=0);return r;}
extern "C" void ios6leo_sb_awake(void){}
static void ios6leo_ot_ask(unsigned){} static void ios6leo_ot_done(uint32_t){} static void ios6leo_ot_key(unsigned,uint64_t,uint64_t){}
@LIGHT@
template<class A,class B> static void same(const A &a,const B &b){
 CHECK(a.appliedLevel==b.appliedLevel&&a.requestedLevel==b.requestedLevel&&a.appliedKnown==b.appliedKnown&&a.displayOn==b.displayOn&&a.physicalBlank==b.physicalBlank);
 CHECK(a.physicalRetries==b.physicalRetries&&a.blankTicks==b.blankTicks&&a.levelRetries==b.levelRetries&&a.levelRetryTicks==b.levelRetryTicks);
 CHECK(!memcmp(&a.powerObservation,&b.powerObservation,sizeof(a.powerObservation)));}
// ---- keys ----
struct LeoButtonPacket{uint32_t page,usage,down;uint64_t timeStamp,sender;};
struct Fifo{LeoButtonPacket p[64];unsigned count;};
static bool leo_button_peek(Fifo *f,LeoButtonPacket *p){if(!f->count)return false;*p=f->p[0];return true;}
static void leo_button_pop(Fifo *f){memmove(f->p,f->p+1,sizeof(f->p[0])*63);--f->count;}
struct Queue{bool full;UInt32 readerHead(){return 0;}UInt32 writerTail(){return 0;}bool enqueue(void *v,size_t){if(full)return false;LeoButtonPacket *p=(LeoButtonPacket*)v;say("packet %llx",p->usage*16+p->down);return true;}};
static uint32_t leoLastPhysicalButtonUsage,leoPowerQueueDown,leoPowerQueueUp,leoInputCount,leo_boot_keys_busy,leoRingerOn;static int leo_trace,leo_back_key;
static void ios6leo_boot_logo_tick(){} static void ios6leo_sb_tick(){} static uint64_t mach_absolute_time(){return T;}
static int PE_parse_boot_argn(const char*,void*,int){return 0;}
#define LEO_BACK_MESSAGE 1
struct KeysBase{Queue *queue;Fifo buttonFIFO;LeoButtonsState buttonState;LeoButtonPacket buttonLast;bool buttonLastValid;IOLock *lock;bool opened;
 UInt32 observedHead,readerLogs,buttonPolls,eventLogs,packetLogs,transferLogs;uint64_t buttonSampleAbsolute;uint32_t captured;
 uint64_t getRegistryEntryID(){return 7;} void messageClients(int,int,int){}};
static uint64_t nowNanoseconds(void*){return T;} static uint32_t readRegister(void*,uint32_t,uint32_t){return 0;}
static uint32_t *capturedOf;
static bool leo_button_capture(Fifo *f,uint32_t mask,uint64_t at,uint64_t who){static const uint32_t usage[4]={0x40,0x30,0xe9,0xea};
 for(int i=0;i<4;i++)if((mask^*capturedOf)>>i&1){LeoButtonPacket p={12,usage[i],mask>>i&1,at,who};f->p[f->count++]=p;*capturedOf^=1u<<i;}return true;}
static bool leo_button_ringer(Fifo*,uint32_t,uint64_t,uint64_t){return true;}
void ios6leo_physical_power_tick(){} void ios6leo_physical_power_key(uint32_t d,uint64_t){say("light key %llu",d);}
@KEYS@
@MOVING@
static bool powerDown;static uint32_t regs[9][0x1000];
static uint32_t rd(void*,uint32_t r,uint32_t o){if(r==2&&o==0x858)return powerDown?0:1u<<26;if(r==3&&o==0xc20)return 7u<<24;return regs[r][o];}
static void wr(void*,uint32_t r,uint32_t o,uint32_t v){regs[r][o]=v;} static int dl(void*,uint32_t){return 1;} static int mp(void*){return 1;}
template<class K> static K *make(Queue *q){K *k=new K();memset((void*)k,0,sizeof(*k));k->queue=q;k->opened=true;LeoButtonsIO io={0,rd,wr,dl,mp};CHECK(leo_buttons_init(&k->buttonState,&io));return k;}
template<class K> static void look(K *k,Trace *t){trace=t;capturedOf=&k->captured;k->pollButtons();}
int main(){
 srand(1);unsigned writes=0,blanks=0;
 for(int story=0;story<20000;story++){
  OldLight a;NewLight b;Trace ta,tb;int fa=0,fb=0;uint64_t now=1000000000ULL;
  for(int step=0;step<300;step++){
   now+=20000000ULL;int what=rand()%40;uint32_t v=rand()%3?rand()%1025:0,s=rand()%4?rand()%2:1;int f=rand()%8?0:rand()%30;if(rand()%30==0)now+=1500000000ULL;
   for(int side=0;side<2;side++){trace=side?&tb:&ta;busBad=side?&fb:&fa;if(what==30)*busBad=f;
#define DO(x) do{if(side)b.x;else a.x;}while(0)
    if(what<3)DO(setProperties(v));else if(what<6)DO(setDisplayPower(s));else if(what<9)DO(physicalPowerKey(1,now));else if(what<12)DO(physicalPowerKey(0,now));
    DO(retryPhysicalBlank());}
   same(a,b);CHECK(ta==tb);}
  writes+=ta.size();blanks+=a.powerObservation.hardware_errors;}
 printf("light, switch absent: old and new the same in 20000 stories (%u writes, %u failed) OK\n",writes,blanks);
 for(int fast=0;fast<2;fast++){ios6leo_off_fast=fast;NewLight b;Trace t;trace=&t;int bad=0;busBad=&bad;b.setProperties(500);b.setDisplayPower(1);bad=8;
  b.physicalPowerKey(1,1000000000ULL);b.physicalPowerKey(0,1100000000ULL);b.setProperties(0);b.setDisplayPower(0);int ticks=0;while(ticks<1000&&!(b.appliedKnown&&!b.appliedLevel)){b.retryPhysicalBlank();++ticks;}
  size_t n=t.size();for(int i=0;i<500;i++)b.retryPhysicalBlank();CHECK(t.size()==n||!fast);
  if(fast)CHECK(ticks<1000);else CHECK(ticks==1000);
  printf("light, bus dead for 8 tries, switch %s: %s after %d looks\n",fast?"on":"off",ticks<1000?"dark":"STILL LIT",ticks);
  bad=0;b.setDisplayPower(1);b.setProperties(500);CHECK(b.appliedLevel==500);for(int i=0;i<300;i++)b.retryPhysicalBlank();CHECK(b.appliedLevel==500&&b.appliedKnown);}
 // waking while a retry is waiting must stay lit
 {NewLight b;Trace t;trace=&t;int bad=0;busBad=&bad;b.setProperties(500);b.setDisplayPower(1);bad=5;b.setDisplayPower(0);for(int i=0;i<10;i++)b.retryPhysicalBlank();bad=0;b.setDisplayPower(1);n_ok:for(int i=0;i<200;i++)b.retryPhysicalBlank();CHECK(b.appliedLevel==500&&b.appliedKnown);if(0)goto n_ok;puts("light: woken during a waiting retry stays lit OK");}

 ios6leo_off_fast=0;
 {Queue qa={},qb={};OldKeys *a=make<OldKeys>(&qa);NewKeys *b=make<NewKeys>(&qb);Trace ta,tb;T=1000000000ULL;
  for(int i=0;i<400000;i++){T+=20000000ULL;if(rand()%6==0)powerDown=!powerDown;bool full=rand()%50==0;qa.full=qb.full=full;if(rand()%5000==0)a->opened=b->opened=!a->opened;
   uint32_t ring=leoRingerOn;look(a,&ta);leoRingerOn=ring;look(b,&tb);CHECK(a->buttonFIFO.count==b->buttonFIFO.count&&a->captured==b->captured&&ta.size()==tb.size());}
  CHECK(ta==tb);printf("keys, switch absent: old and new the same (%u steps) OK\n",(unsigned)ta.size());}
 for(int fast=0;fast<2;fast++){ios6leo_off_fast=fast;powerDown=false;Queue q={};NewKeys *k=make<NewKeys>(&q);Trace t;T=1000000000ULL;uint64_t light=0,packet=0,worstL=0,worstP=0,sumP=0,sumL=0;const int N=2000;uint64_t next=T;
  for(int i=0;i<N;i++){for(int edge=0;edge<2;edge++){uint64_t at=next+200000000ULL+(uint64_t)(rand()%20000)*1000ULL;while(next<at){T=next;look(k,&t);next+=(leo_buttons_moving(&k->buttonState)&&ios6leo_off_fast)?6000000:20000000;}
    powerDown=!edge;t.clear();light=packet=0;while(!packet){T=next;look(k,&t);for(auto &s:t){if(s[0]=='l'&&!light)light=T-at;if(s[0]=='p'&&!packet){CHECK(light);packet=T-at;}}next+=(leo_buttons_moving(&k->buttonState)&&ios6leo_off_fast)?6000000:20000000;}
    if(edge){sumL+=light;sumP+=packet;if(light>worstL)worstL=light;if(packet>worstP)worstP=packet;}}}
  printf("keys, switch %s: release to light-off call %.0f ms average, %.0f worst; to iOS %.0f average, %.0f worst\n",fast?"on ":"off",sumL/1e6/N,worstL/1e6,sumP/1e6/N,worstP/1e6);}
 puts("ALL TESTS OK");}
'''
source = source.replace('@LIGHT@', light(old[apply.LIGHT], 'OldLight') + light(new[apply.LIGHT], 'NewLight'))
source = source.replace('@KEYS@', keys(old[apply.HID], 'OldKeys') + keys(new[apply.HID], 'NewKeys')).replace('@MOVING@', moving)
open(out + r'\fast_test.cpp', 'w', encoding='utf-8').write(source)
env = dict(os.environ, PATH=os.path.dirname(GXX) + os.pathsep + os.environ['PATH'])
subprocess.run([GXX, '-std=c++17', '-O1', '-w', '-static', '-iquote', apply.A, out + r'\fast_test.cpp', '-o', out + r'\fast_test.exe'], env=env, check=True)
sys.exit(subprocess.run([out + r'\fast_test.exe'], env=env).returncode)
