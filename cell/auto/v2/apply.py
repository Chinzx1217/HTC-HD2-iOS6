r"""apply.py [write|undo|out DIR]   over cell\auto\apply.py (in the tree since B18). No argument = only look. For the helper "kernel"; no new boot word:
everything works only with leo_modem2=2 (instead of 1), leo_modem=1 leo_cell=2 leo_call=2 as now. Changes IOS6LeoCell.h, IOS6LeoCall.h, leo_cell_nets.h (2 copies).
kern_exec.c stays, but has to be compiled again: it includes leo_cell_nets.h.
 - an order that could not be carried out (AT channel busy or silent) ends as "failed" and not as "searching" for ever
 - a new search while one still runs is not queued behind it; a call, an answer or "hang up" ends a running search at once
 - names of networks: only visible ASCII, never half a character; a network known by number only is asked for its name (AT+COPS=3,0)
 - a chosen network counts as chosen only when the phone is registered there; else the reason is read and the choice goes back to automatic
 - new orders: 2G / 3G (AT+WS46, only if the modem itself offers it), and why a network refuses (AT+CREG=3, AT+CEER, forbidden list of the SIM; only read)
 - the switch "start the SIM by itself": the steps begin only after the word of leo-cell or of the page (order START); off = the AT channel stays shut
 - GPS goes first: the automatic start waits for it (15 minutes at most) instead of giving up, and leaves it a gap between two steps
 - airplane mode at the start: the modem is not asked twice a minute
 - every automatic step says one line in the kernel log"""
import importlib.util
import os
import sys
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
X = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'xnu-hd2', 'xnu'))
A = os.path.join(X, 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform')


def old_texts():
    """HEADER and NETS of cell\\auto\\apply.py, without running it"""
    import ast
    with open(os.path.join(os.path.dirname(HERE), 'apply.py'), encoding='utf-8') as f:
        tree = ast.parse(f.read())
    return {n.targets[0].id: ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign) and getattr(n.targets[0], 'id', '') in ('HEADER', 'NETS', 'AUTO')}


OLD = old_texts()
THREAD = 'static void cell_auto_thread(void *,wait_result_t)'
with open(os.path.join(HERE, 'start.inc'), encoding='utf-8', newline='') as f:
    START = f.read().replace('\r\n', '\n')
with open(os.path.join(HERE, 'leo_cell_nets.h'), encoding='utf-8', newline='') as f:
    HEADER = f.read().replace('\r\n', '\n')

NETS = r'''
/* ---- looking for networks ---- */
static struct leo_cell_nets cellNets;static char cellNetsText[1400];
static unsigned cellPickAccess=LEO_NET_ANY;static bool cellNetsBusy;
/* Only visible ASCII, no spaces at the ends: half a character of another alphabet would spoil the whole text for iOS. */
static void cell_name(char *t)
{
 unsigned n=0;
 for(unsigned i=0;t[i];i++)if((unsigned char)t[i]>32U?(unsigned char)t[i]<127U:t[i]==' '&&n)t[n++]=t[i];
 while(n&&t[n-1U]==' ')n--;
 t[n]=0;
}
static bool cell_digits(const char *t){unsigned d=0;while(t[d]>='0'&&t[d]<='9')d++;return d&&!t[d];}
/* is the number v in "(12,22,25)" or "(0-3)"? */
static bool cell_listed(const char *t,unsigned v)
{
 unsigned from=0;bool range=false;
 while(*t){
  if(*t<'0'||*t>'9'){if(*t!='-')range=false;else range=true;t++;continue;}
  const unsigned n=number(&t);
  if(n==v||(range&&from<v&&v<n))return true;
  from=n;range=false;
 }
 return false;
}
static void cell_nets_scan(void)
{
 IOLockLock(cellLock);cellNetsBusy=true;IOLockUnlock(cellLock);
 const int r=cell_at("AT+COPS=?","+COPS:",cellNetsText,sizeof(cellNetsText),180000);
 static struct leo_net found[LEO_NETS_MAX];bzero(found,sizeof(found));unsigned n=0;     /* only this thread; too much for the stack */
 if(r==AT_OK)for(const char *p=cellNetsText;*p&&n<(unsigned)LEO_NETS_MAX;){      /* (status,"long","short","number"[,access]) */
  if(*p++!='(')continue;
  if(*p<'0'||*p>'3'||p[1]!=',')continue;
  struct leo_net e;bzero(&e,sizeof(e));e.status=(unsigned)(*p-'0');p++;
  char part[3][32];bzero(part,sizeof(part));unsigned k=0;
  while(*p==','&&k<3U){
   p++;while(*p==' ')p++;
   if(*p=='"'){unsigned i=0;for(p++;*p&&*p!='"';p++)if(i<31U)part[k][i++]=*p;if(*p)p++;}
   else while(*p&&*p!=','&&*p!=')')p++;
   cell_name(part[k]);k++;
  }
  if(*p==','&&p[1]>='0'&&p[1]<='9')e.access=(unsigned)(p[1]-'0');
  while(*p&&*p!=')')p++;
  const unsigned d=(unsigned)strlen(part[2]);
  if(k<3U||(d!=5U&&d!=6U)||!cell_digits(part[2]))continue;
  bool twice=false;for(unsigned i=0;i<n;i++)twice|=found[i].access==e.access&&!strncmp(found[i].number,part[2],sizeof(e.number));
  if(twice)continue;
  strlcpy(e.number,part[2],sizeof(e.number));strlcpy(e.name,part[0][0]?part[0]:part[1][0]?part[1]:part[2],sizeof(e.name));
  found[n++]=e;
 }
 bzero(cellNetsText,sizeof(cellNetsText));
 IOLockLock(cellLock);
 cellNetsBusy=false;
 if(cellNets.state==(unsigned)LEO_NETS_SEARCHING){                /* else the page was left meanwhile */
  if(r==AT_OK){memcpy(cellNets.net,found,sizeof(found));cellNets.count=n;}
  cellNets.state=r==AT_OK?LEO_NETS_DONE:LEO_NETS_FAILED;cellNets.round++;
 }
 IOLockUnlock(cellLock);
 IOLog("leo-cell: search for networks: %u found, %s\n",n,at_why(r));
}
/* Why is there no registration? Only questions: the reason of the last refusal (+CREG=3, if this modem has it), the modem's own words (+CEER) and the list
 * of forbidden networks on the SIM (EF FPLMN 6F7B, read with +CRSM). Nothing on the SIM is changed. */
static void cell_nets_why(void)
{
 char t[200];const char *p;unsigned kind=0,cause=0,n=0;static char words[LEO_NETS_WHY_MAX];char barred[LEO_NETS_BARRED][8];
 bzero(words,sizeof(words));bzero(barred,sizeof(barred));
 bool ok=false;
 if(cell_at("AT+CREG=?","+CREG:",t,sizeof(t),5000)==AT_OK&&cell_listed(t,3)&&cell_at("AT+CREG?","+CREG:",t,sizeof(t),5000)==AT_OK&&t[0]>='0'&&t[0]<='3'){
  char back[]="AT+CREG=0";back[8]=t[0];
  if(cell_at("AT+CREG=3",0,0,0,5000)==AT_OK){
   if(cell_at("AT+CREG?","+CREG:",t,sizeof(t),5000)==AT_OK){       /* 3,stat,[area],[cell],[access],kind,cause */
    ok=true;p=field(t,5);if(*p>='0'&&*p<='9'){kind=number(&p);p=field(t,6);if(*p>='0'&&*p<='9')cause=number(&p);}
   }
   (void)cell_at(back,0,0,0,5000);
  }
 }
 if(cell_at("AT+CEER","+CEER:",t,sizeof(t),5000)==AT_OK&&t[0]){ok=true;cell_name(t);cell_mask(t);strlcpy(words,t,sizeof(words));}
 if(cell_at("AT+CRSM=176,28539,0,0,12","+CRSM:",t,sizeof(t),10000)==AT_OK&&t[0]>='0'&&t[0]<='9'){      /* 144,0,"52F0.." */
  p=t;const unsigned sw=number(&p);p=field(t,2);if(*p=='"')p++;
  if(sw==144U){
   ok=true;
   for(unsigned k=0;k<(unsigned)LEO_NETS_BARRED;k++){
    unsigned h[6],i=0;for(;i<6U;i++,p++){const char c=*p;if(c>='0'&&c<='9')h[i]=(unsigned)(c-'0');else if(c>='A'&&c<='F')h[i]=(unsigned)(c-'A')+10U;else if(c>='a'&&c<='f')h[i]=(unsigned)(c-'a')+10U;else break;}
    if(i<6U)break;
    if(h[0]>9U||h[1]>9U||h[3]>9U||h[4]>9U||h[5]>9U)continue;      /* an empty place */
    char *o=barred[n++];o[0]=(char)('0'+h[1]);o[1]=(char)('0'+h[0]);o[2]=(char)('0'+h[3]);o[3]=(char)('0'+h[5]);o[4]=(char)('0'+h[4]);if(h[2]<10U)o[5]=(char)('0'+h[2]);
   }
  }
 }
 for(unsigned i=0;i<sizeof(t);i++)t[i]=0;                         /* area and cell */
 IOLockLock(cellLock);
 cellNets.asked=ok?LEO_NETS_DONE:LEO_NETS_FAILED;cellNets.cause_kind=kind;cellNets.cause=cause;cellNets.barred_count=n;
 memcpy(cellNets.why,words,sizeof(words));memcpy(cellNets.barred,barred,sizeof(barred));
 IOLockUnlock(cellLock);
 IOLog("leo-cell: why no registration: kind %u cause %u, forbidden on the SIM %u, \"%s\"\n",kind,cause,n,words);
}
static void cell_nets_pick(const char *number,unsigned access)
{
 char t[40];int r=AT_ERROR;
 if(number[0]){
  if(access<=(unsigned)LEO_NET_ANY-1U)snprintf(t,sizeof(t),"AT+COPS=1,2,\"%s\",%u",number,access);else snprintf(t,sizeof(t),"AT+COPS=1,2,\"%s\"",number);
  r=cell_at(t,0,0,0,90000);
  if(r==AT_OK){                                                   /* the modem took the order; is the phone really in? */
   unsigned now=LEO_CELL_REG_NONE;
   for(unsigned i=0;i<10U&&!cell_off_ordered();i++){
    if(i)cell_rest(2000);
    now=cell_registration("AT+CREG?","+CREG:");
    if(now==(unsigned)LEO_CELL_REG_HOME||now==(unsigned)LEO_CELL_REG_ROAMING||now==(unsigned)LEO_CELL_REG_DENIED)break;
   }
   if(now!=(unsigned)LEO_CELL_REG_HOME&&now!=(unsigned)LEO_CELL_REG_ROAMING)r=AT_ERROR;
  }
  if(r!=AT_OK&&!cell_off_ordered()&&cell_ground())cell_nets_why(); /* before the way back wipes the reason */
 }
 if(r!=AT_OK&&!cell_off_ordered())(void)cell_at("AT+COPS=0",0,0,0,60000);              /* never left without a network because one refused */
 IOLockLock(cellLock);
 cellNets.pick=!number[0]?LEO_PICK_AUTO:r==AT_OK?LEO_PICK_OK:LEO_PICK_REFUSED;
 if(r!=AT_OK)bzero(cellNets.picked,sizeof(cellNets.picked));
 IOLockUnlock(cellLock);
}
/* 2G, 3G or both: AT+WS46 of 3GPP 27.007. Written only if the modem lists it itself and has something else now. */
static void cell_nets_type(unsigned wanted)
{
 char t[80];const char *p;unsigned now=0,state=LEO_TYPE_REFUSED;
 if(cell_at("AT+WS46?","+WS46:",t,sizeof(t),5000)==AT_OK&&t[0]){p=t;if(*p=='"')p++;if(*p>='0'&&*p<='9')now=number(&p);}
 if(now==wanted||(now>(unsigned)LEO_TYPE_BOTH&&wanted==(unsigned)LEO_TYPE_BOTH))state=LEO_TYPE_SET;
 else if(cell_at("AT+WS46=?","+WS46:",t,sizeof(t),5000)!=AT_OK||!cell_listed(t,wanted))state=LEO_TYPE_NOT_OFFERED;
 else{
  snprintf(t,sizeof(t),"AT+WS46=%u",wanted);
  if(cell_at(t,0,0,0,30000)==AT_OK){now=wanted;state=LEO_TYPE_SET;}
 }
 IOLockLock(cellLock);cellNets.type=now;if(cellNets.type_wanted==wanted)cellNets.type_state=state;IOLockUnlock(cellLock);
 IOLog("leo-cell: network type %u: %s\n",wanted,state==(unsigned)LEO_TYPE_SET?"set":state==(unsigned)LEO_TYPE_NOT_OFFERED?"not offered by the modem":"refused");
}
/* the AT channel was busy or silent: nobody shall wait for ever */
static void cell_nets_lost(bool scan,bool pick,bool type,bool why)
{
 IOLockLock(cellLock);
 if(scan&&cellNets.state==(unsigned)LEO_NETS_SEARCHING){cellNets.state=LEO_NETS_FAILED;cellNets.round++;}
 if(pick&&cellNets.pick==(unsigned)LEO_PICK_TRYING){cellNets.pick=cellNets.picked[0]?LEO_PICK_REFUSED:LEO_PICK_AUTO;bzero(cellNets.picked,sizeof(cellNets.picked));}
 if(type&&cellNets.type_state==(unsigned)LEO_TYPE_TRYING)cellNets.type_state=LEO_TYPE_REFUSED;
 if(why&&cellNets.asked==(unsigned)LEO_NETS_SEARCHING)cellNets.asked=LEO_NETS_FAILED;
 IOLockUnlock(cellLock);
}
extern "C" void ios6leo_cell_nets(struct leo_cell_nets *s)
{
 bzero(s,sizeof(*s));s->version=LEO_NETS_VERSION;
 if(cellMode!=2){s->start=LEO_START_NOT_HERE;return;}
 const bool reset=modem_reset();
 IOLockLock(cellLock);
 if(reset&&cellNets.start==(unsigned)LEO_START_DONE&&now_ns()-cellStartDone<180000ULL*MS)cellNets.start=LEO_START_RESET;   /* so soon after: it was the start */
 *s=cellNets;IOLockUnlock(cellLock);
 s->version=LEO_NETS_VERSION;if(!autoOn)s->start=LEO_START_NOT_HERE;
}
extern "C" int ios6leo_cell_nets_order(const struct leo_cell_nets_order *o)
{
 if(cellMode!=2||o->version!=(unsigned)LEO_NETS_VERSION)return -1;
 if(o->what==(unsigned)LEO_NETS_PICK){unsigned d=0;while(d<7U&&o->number[d]>='0'&&o->number[d]<='9')d++;if((d!=5U&&d!=6U)||o->number[d]||o->access>(unsigned)LEO_NET_ANY)return -1;}
 if(o->what==(unsigned)LEO_NETS_TYPE&&o->value!=(unsigned)LEO_TYPE_GSM&&o->value!=(unsigned)LEO_TYPE_3G&&o->value!=(unsigned)LEO_TYPE_BOTH)return -1;
 if(o->what==(unsigned)LEO_NETS_START)return cell_start_order(o->value);
 int r=0;
 IOLockLock(cellLock);
 const bool can=dsAllowed&&cellNow.radio_allowed&&!cellNow.plane&&!callTalks&&cellNow.link!=(unsigned)LEO_CELL_LINK_UP;
 if(o->what==(unsigned)LEO_NETS_FORGET){bzero(cellNets.net,sizeof(cellNets.net));cellNets.count=0;cellNets.state=LEO_NETS_NONE;cellNetsScan=false;}
 else if(!can)r=-1;
 else if(o->what==(unsigned)LEO_NETS_SCAN){cellNets.state=LEO_NETS_SEARCHING;if(!cellNetsBusy)cellNetsScan=true;}
 else if(o->what==(unsigned)LEO_NETS_PICK){memcpy(cellNets.picked,o->number,sizeof(cellNets.picked));cellPickAccess=o->access;cellNets.pick=LEO_PICK_TRYING;cellNetsPick=true;}
 else if(o->what==(unsigned)LEO_NETS_AUTO){bzero(cellNets.picked,sizeof(cellNets.picked));cellNets.pick=LEO_PICK_TRYING;cellNetsPick=true;}
 else if(o->what==(unsigned)LEO_NETS_TYPE){cellNets.type_wanted=o->value;cellNets.type_state=LEO_TYPE_TRYING;cellNetsType=true;}
 else if(o->what==(unsigned)LEO_NETS_WHY){cellNets.asked=LEO_NETS_SEARCHING;cellNetsWhy=true;}
 else r=-1;
 if(!r)cell_wake_locked();
 IOLockUnlock(cellLock);
 return r;
}

'''
CELL = [
    ('static bool cellNetsScan,cellNetsPick,cellAutoDone;static volatile bool cellHeard;',
     'static bool cellNetsScan,cellNetsPick,cellNetsType,cellNetsWhy,cellAutoDone,cellStartWish,cellStartRuns;static uint64_t cellBorn,cellStartDone;static bool call_waits(void);static int cell_start_order(unsigned value);'),
    (' const bool slow=timeoutMs>=15000U&&!behind(command,"AT+CFUN=");      /* gives way at once to "radio off" */\n',
     ' const bool slow=timeoutMs>=15000U&&!behind(command,"AT+CFUN=");      /* gives way at once to "radio off" */\n'
     ' const bool search=!strncmp(command,"AT+COPS=?",10);                   /* minutes: also to a person who calls, answers or hangs up */\n'),
    ('&&!(slow&&cell_off_ordered())){', '&&!(slow&&cell_off_ordered())&&!(search&&call_waits())){'),
    ('  if(cell_at("AT+COPS?","+COPS:",t,sizeof(t),10000)==AT_OK){     /* mode[,format,"name"[,access]] */\n',
     '  for(unsigned again=0;again<2U;again++){\n'
     '   if(cell_at("AT+COPS?","+COPS:",t,sizeof(t),10000)!=AT_OK||t[0]==\'(\')break;   /* mode[,format,"name"[,access]]; "(" = a list of a search that was given up */\n'),
    ('   s.carrier[n]=0;cell_mask(s.carrier);\n', '   s.carrier[n]=0;cell_name(s.carrier);n=(unsigned)strlen(s.carrier);const bool only=cell_digits(s.carrier);cell_mask(s.carrier);\n'),
    ('s.access=v==0U||v==1U?LEO_CELL_ACCESS_GSM:v==3U?LEO_CELL_ACCESS_EDGE:v==2U?LEO_CELL_ACCESS_3G:v>=4U&&v<=6U?LEO_CELL_ACCESS_HSPA:LEO_CELL_ACCESS_NONE;}\n',
     's.access=v==0U||v==1U?LEO_CELL_ACCESS_GSM:v==3U?LEO_CELL_ACCESS_EDGE:v==2U?LEO_CELL_ACCESS_3G:v>=4U&&v<=6U?LEO_CELL_ACCESS_HSPA:LEO_CELL_ACCESS_NONE;}\n'
     '   if(!only||again||cell_at("AT+COPS=3,0",0,0,0,5000)!=AT_OK)break;  /* a number, as after choosing one by hand: ask for names */\n'
     '   bzero(s.carrier,sizeof(s.carrier));\n'),
    (OLD['NETS'].lstrip('\n'), NETS.lstrip('\n')),
    ('if(scan)cellNetsScan=false;if(pick)cellNetsPick=false;\n',
     'if(scan)cellNetsScan=false;if(pick)cellNetsPick=false;\n const bool type=cellNetsType&&!off&&!on,why=cellNetsWhy&&!off&&!on,net=scan||pick||type||why;if(type)cellNetsType=false;if(why)cellNetsWhy=false;\n'
     ' const unsigned pickAccess=cellPickAccess,typeWanted=cellNets.type_wanted;\n'),
    ('dial||test||scan||pick)&&cell_at_take()){\n', 'dial||test||net)&&cell_at_take()){\n'),
    ('  if((scan||pick)&&cell_ground()){if(pick)cell_nets_pick(number);if(scan)cell_nets_scan();cellAnsweredAt=0;}\n',
     '  if(net&&!cell_ground())cell_nets_lost(scan,pick,type,why);\n'
     '  else if(net){if(type)cell_nets_type(typeWanted);if(pick)cell_nets_pick(number,pickAccess);if(why)cell_nets_why();if(scan)cell_nets_scan();}\n'),
    ('  const bool fresh=cellAnsweredAt&&', '  const bool fresh=!net&&cellAnsweredAt&&'),
    ('  cell_at_leave();\n }\n if(say){cell_report();', '  cell_at_leave();\n }else if(net)cell_nets_lost(scan,pick,type,why);\n if(say){cell_report();'),
    (' if(cellNetsScan||cellNetsPick||cellWant.ask||', ' if(cellNetsScan||cellNetsPick||cellNetsType||cellNetsWhy||cellWant.ask||'),
    ('  modemBusy=0;\n  if(ok)return true;\n', '  modemBusy=0;\n  IOLog("leo-cell: automatic step %u: %s\\n",n,ok?"passed":atStep==99U?"the modem is in RESET":"not passed");\n  if(ok)return true;\n'),
    ('  if(!OSCompareAndSwap(0,1,&modemBusy))return false;              /* somebody types */\n',
     '  for(unsigned w=0;!OSCompareAndSwap(0,1,&modemBusy);w++){if(w>=900U||!cellStartWish)return false;IOSleep(1000);}   /* GPS goes first, or somebody types */\n'
     '  if(modem_reset()){modemBusy=0;return false;}\n'),
    (THREAD + OLD['AUTO'].split(THREAD)[1], START),
    (' t=THREAD_NULL;\n if(autoOn&&mode==2&&kernel_thread_start_priority(cell_auto_thread,0,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS)thread_deallocate(t);\n',
     ' cellBorn=now_ns();                                              /* the automatic start waits for the word of leo-cell, see cell_start_order() */\n'),
    (' if(!r&&!typed)cellHeard=true;\n return r;\n}\nextern "C" int ios6leo_cell_set(', ' return r;\n}\nextern "C" int ios6leo_cell_set('),
    # the helpers above are needed by cell_round()
    ('static bool cell_off_ordered(void);\n', 'static bool cell_off_ordered(void);static void cell_order_off(void);static void cell_start_done(void);static void cell_name(char *t);static bool cell_digits(const char *t);\n'),
]
CALL = [
    ('/* the phone rings only when somebody watches;', '/* a person wants to call, answer or hang up: a search for networks ends for that */\n'
     'static bool call_waits(void)\n{\n if(!callM)return false;\n IOLockLock(callLock);const bool w=(callM->orders&(1U<<LEO_CALL_DIAL|1U<<LEO_CALL_ANSWER|1U<<LEO_CALL_HANG))!=0;IOLockUnlock(callLock);\n return w;\n}\n'
     '/* the phone rings only when somebody watches;'),
]
FILES = {os.path.join(A, 'IOS6LeoCell.h'): CELL, os.path.join(A, 'IOS6LeoCall.h'): CALL,
         os.path.join(A, 'leo_cell_nets.h'): [(OLD['HEADER'], HEADER)], os.path.join(X, 'bsd', 'kern', 'leo_cell_nets.h'): [(OLD['HEADER'], HEADER)]}


def change(undo, path, raw=None):
    if raw is None:
        with open(path, 'rb') as f:
            raw = f.read()
    crlf = b'\r\n' in raw
    t = raw.decode('latin1').replace('\r\n', '\n')
    edits = [(b.encode().decode('latin1'), a.encode().decode('latin1')) if undo else (a.encode().decode('latin1'), b.encode().decode('latin1')) for a, b in FILES[path]]
    for old, new in reversed(edits) if undo else edits:
        if t.count(old) != 1:
            raise SystemExit('%s: found %d times: %.90r' % (os.path.basename(path), t.count(old), old))
        t = t.replace(old, new)
    return (t.replace('\n', '\r\n') if crlf else t).encode('latin1')


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else ''
    if what not in ('', 'write', 'undo', 'out'):
        raise SystemExit(__doc__)
    new = {p: change(what == 'undo', p) for p in FILES}          # all places first, then writing
    if what:
        for p, b in new.items():
            with open(os.path.join(sys.argv[2], os.path.basename(p)) if what == 'out' else p, 'wb') as f:
                f.write(b)
    print({'write': 'written', 'undo': 'taken back', 'out': 'copies made'}.get(what, 'all places found, nothing written'))
