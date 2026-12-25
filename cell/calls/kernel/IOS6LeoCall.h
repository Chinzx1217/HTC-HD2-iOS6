/* Calls and messages in the kernel: puts leo_calls.h on the cell thread of IOS6LeoCell.h, whose AT channel it shares.
 * Included in IOS6LeoAudio.cpp behind IOS6LeoCell.h and in front of IOS6LeoVoice.h.
 *
 * Boot argument leo_call: 0 or missing = no memory, nothing sent; 1 = watch; 2 = also hang up, answer, dial, send. Needs leo_cell.
 * Nothing is said to the modem before kern.leocall gets LEO_CALL_WATCH (or `call watch on` is typed).
 * Dialling and sending need `call allow yes`, typed on the serial line each time. A number is never typed there: terminals keep a record.
 * Nothing here prints a number, a name or a text. */
#include "leo_calls.h"
static struct leo_calls *callM;static IOLock *callLock;static bool callGround,callWatching;
extern "C" void ios6leo_voice_want(int on,unsigned out,unsigned muted,unsigned level);
extern "C" unsigned ios6leo_voice_now(unsigned *out);

static int call_io_send(void *,const unsigned char *b,unsigned n){return chAt.ready&&chan_send(&chAt,b,n)?0:-1;}
static int call_io_pump(void *){if(!chAt.ready)return -1;cell_at_drain();return chAt.ready&&chan_is_open(&chAt)?0:-1;}
static unsigned long long call_io_ms(void *){return now_ns()/MS+1U;}
static void call_io_lock(void *){IOLockLock(callLock);}
static void call_io_unlock(void *){IOLockUnlock(callLock);}
static void call_io_wake(void *){IOLockLock(cellLock);cell_wake_locked();IOLockUnlock(cellLock);}
/* The sound follows the calls, also while a command waits for its answer. */
static void call_sound(void)
{
 IOLockLock(callLock);
 struct leo_call_state *s=&callM->now;
 /* also some seconds after its end: the NO CARRIER of a call can be late, it is not the end of the data connection */
 bool calls=false;for(unsigned i=0;i<(unsigned)LEO_CALL_MAX;i++)calls|=s->call[i].state!=LEO_CALL_NONE;
 const int talks=leo_calls_talks(callM);const unsigned out=s->out,muted=s->muted,level=s->level;
 IOLockUnlock(callLock);
 callTalks=calls;
 ios6leo_voice_want(talks,out,muted,level);
 const unsigned voice=ios6leo_voice_now(0);
 IOLockLock(callLock);if(s->voice!=voice){s->voice=voice;leo_calls_changed(callM);}IOLockUnlock(callLock);
}
static void call_io_nap(void *,unsigned ms){call_sound();cell_nap(ms);}

/* From IOS6LeoCell.h: bytes and lines that came while it had the channel. */
static void call_bytes(const uint8_t *b,uint32_t n){if(callWatching)leo_calls_feed(callM,b,n);}
static bool call_line(const char *line){return callWatching&&leo_calls_line(callM,line);}

/* Behind cell_step() on the same thread. Returns ms until there is something to do. */
static unsigned call_step(void)
{
 if(!callM)return CELL_FOREVER;
 IOLockLock(callLock);callWatching=callM->now.ready!=(unsigned)LEO_CALL_NOT_WATCHING;IOLockUnlock(callLock);
 if(!callWatching)return CELL_FOREVER;
 if(!OSCompareAndSwap(0,1,&atOwner))return 200;                  /* the `modem` command, some seconds */
 if(callM->silent>=3){callGround=false;callM->silent=0;}
 if(!callGround||!chAt.ready||!chan_is_open(&chAt))callGround=cell_ground();
 const unsigned r=leo_calls_step(callM,callGround);
 cell_at_leave();
 call_sound();
 return r;
}
static void call_register(void)
{
 int mode=0;(void)PE_parse_boot_argn("leo_call",&mode,sizeof(mode));
 if((mode!=1&&mode!=2)||!cellMode||callM)return;
 IOLock *lock=IOLockAlloc();struct leo_calls *m=(struct leo_calls *)IOMalloc(sizeof(*m));
 if(!lock||!m)return;
 bzero(m,sizeof(*m));
 m->mode=(unsigned)mode;m->now.level=2;
 m->io.send=call_io_send;m->io.pump=call_io_pump;m->io.nap=call_io_nap;m->io.ms=call_io_ms;m->io.lock=call_io_lock;m->io.unlock=call_io_unlock;m->io.wake=call_io_wake;
 callLock=lock;callM=m;
}

/* ---- the border ---- */
extern "C" void ios6leo_call_state(struct leo_call_state *s)
{
 bzero(s,sizeof(*s));s->version=LEO_CALL_VERSION;
 if(callM)leo_calls_state(callM,s);
}
extern "C" int ios6leo_call_set(const struct leo_call_set *s){return callM?leo_calls_set(callM,s):-1;}

/* call | call watch on|off | call hang | call allow [yes] */
extern "C" void ios6leo_call_command(const char *rest,void (*emit)(const char *))
{
 static const char *const state[8]={"","dialling","rings there","talking","held","rings here","waiting","ended"},*const ready[4]={"not watching","starting","ready","no modem"};
 static const char *const voice[4]={"off","starting","on","FAILED"},*const send[6]={"","being sent","sent","not sent","only partly sent","not known if it was sent"};
 static const char *const ended[7]={"","ended","busy","no answer","refused","missed","the modem is gone"};
 char what[10],arg[10],t[160];
 if(!callM){emit("call: off (needs leo_call=1 or 2, and leo_cell)\n");return;}
 rest=cell_word(rest,what,sizeof(what));(void)cell_word(rest,arg,sizeof(arg));
 if(!what[0]){
  struct leo_call_state *s=(struct leo_call_state *)IOMalloc(sizeof(*s));if(!s)return;
  ios6leo_call_state(s);
  snprintf(t,sizeof(t),"call: %s, %s, sound %s, yes for one call or message: %u s left\n",ready[s->ready&3U],s->have&LEO_CALL_CAN_ACT?"may act":"watches only",voice[s->voice&3U],s->allowed_seconds);emit(t);
  for(unsigned i=0;i<(unsigned)LEO_CALL_MAX;i++)if(s->call[i].state&&s->call[i].state<8U){
   snprintf(t,sizeof(t)," a call %s: %s, %u s, number %s\n",s->call[i].incoming?"to us":"from us",state[s->call[i].state],s->call[i].seconds,s->call[i].number[0]?"known":"not known");emit(t);
  }
  snprintf(t,sizeof(t)," last call %s; messages: %s, SIM %u of %u places%s%s\n",s->ended<7U?ended[s->ended]:"",s->sms_serial?"some to fetch":"none to fetch",s->sms_used,s->sms_total,s->send&&s->send<6U?", the last one ":"",s->send<6U?send[s->send]:"");emit(t);
  emit(" Do not rely on this phone for emergency calls.\n");
  bzero(s,sizeof(*s));IOFree(s,sizeof(*s));
  return;
 }
 struct leo_call_set *s=(struct leo_call_set *)IOMalloc(sizeof(*s));if(!s)return;
 bzero(s,sizeof(*s));s->version=LEO_CALL_VERSION;
 int r=2;
 if(!strncmp(what,"watch",6)&&(!strncmp(arg,"on",3)||!strncmp(arg,"off",4))){s->key=LEO_CALL_WATCH;s->value=arg[1]=='n';r=ios6leo_call_set(s);}
 else if(!strncmp(what,"hang",5)){s->key=LEO_CALL_HANG;r=ios6leo_call_set(s);}
 else if(!strncmp(what,"allow",6)&&callM->mode==2){
  if(strncmp(arg,"yes",4)){emit("call: lets the phone screen make ONE call or send ONE message in the next two minutes; it can cost money. The owner has to agree each time. To do it: call allow yes\n");IOFree(s,sizeof(*s));return;}
  leo_calls_allow(callM);r=0;
 }
 emit(r==0?"call: ok\n":r==2?"usage: call | call watch on|off | call hang | call allow (the last two need leo_call=2)\n":"call: refused\n");
 IOFree(s,sizeof(*s));
}
