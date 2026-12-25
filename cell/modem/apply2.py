r"""apply2.py [write|undo|out DIR]   second part of the modem driver, on top of modem\apply.py and calls\kernel\apply.py.
leo_cell=2 stays like leo_cell=1 until a command is typed; `cell test`; late answers; operator lock; data attach."""
import os
import sys
X = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'xnu-hd2', 'xnu')
A = os.path.normpath(os.path.join(X, 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform'))
CELL = [
# --- nothing by itself
('static bool cellWake;\n', 'static bool cellWake;\nstatic bool cellArmed,cellHeld;                                  /* leo_cell=2 acts only after a typed command; a typed `data on` is kept */\nstatic bool cellLocked;static unsigned cellFun=99,cellPick=9;     /* only the thread: operator lock, +CFUN, how the network is chosen */\n'),
('static struct{bool ask,emit,off,on;unsigned every;}cellWant;', 'static struct{bool ask,emit,off,on,test;unsigned every;}cellWant;'),
('|(cellMode==2?(unsigned)LEO_CELL_CAN_DATA:0U);', '|(cellMode==2&&cellArmed?(unsigned)LEO_CELL_CAN_DATA:0U);'),
('extern "C" int ios6leo_cell_set(const struct leo_cell_set *s)\n{\n', 'static int cell_set(const struct leo_cell_set *s,bool typed)\n{\n'),
(' IOLockLock(cellLock);\n switch(s->key){\n', ''' IOLockLock(cellLock);
 if(data&&(s->key==(unsigned)LEO_CELL_DATA||s->key==(unsigned)LEO_CELL_PLANE)){
  if(typed)cellArmed=true;
  else if(!cellArmed){IOLockUnlock(cellLock);return -1;}         /* a saved switch must not make the first start act */
  if(s->key==(unsigned)LEO_CELL_DATA){
   if(typed)cellHeld=v==1U;
   else if(cellHeld&&!v){IOLockUnlock(cellLock);return 0;}       /* leo-cell would end it within a second: its switch is off */
  }else if(v)cellHeld=false;
 }
 switch(s->key){
'''),
('extern "C" int ios6leo_cell_attach(', 'extern "C" int ios6leo_cell_set(const struct leo_cell_set *s){return cell_set(s,false);}\nextern "C" int ios6leo_cell_attach('),
('emit(ios6leo_cell_set(&s)?', 'emit(cell_set(&s,true)?'),
# --- typed commands
(' const char *more=cell_word(rest,arg,sizeof(arg));\n', ''' if(!strncmp(what,"test",5)){
  IOLockLock(cellLock);cellWant.test=true;cell_wake_locked();IOLockUnlock(cellLock);
  emit("cell: testing, up to two minutes. Questions only, nothing is switched\\n");return;
 }
 const char *more=cell_word(rest,arg,sizeof(arg));
'''),
('cellWant.on=cellWant.emit=true;cellWant.off=false;', 'cellArmed=true;cellWant.on=cellWant.test=true;cellWant.off=false;'),
('emit("usage: cell | cell ask', 'emit("usage: cell | cell test | cell ask'),
('ask=cellWant.ask,say=cellWant.emit,', 'ask=cellWant.ask,say=cellWant.emit,test=cellWant.test,'),
('cellWant.off=cellWant.on=cellWant.ask=cellWant.emit=false;', 'cellWant.off=cellWant.on=cellWant.ask=cellWant.emit=cellWant.test=false;'),
('if((off||on||ask||due||dial)&&cell_at_take()){', 'if((off||on||ask||due||dial||test)&&cell_at_take()){'),
('  if(off||on||ask||due||!fresh)(void)cell_round();\n', '  if(test)cell_test();\n  else if(off||on||ask||due||!fresh)(void)cell_round();\n'),
('if(cellWant.ask||cellWant.emit||', 'if(cellWant.ask||cellWant.emit||cellWant.test||'),
# a hand-picked network (1, 4) of the last user of the phone would refuse every other SIM
("&&t[0]=='2'&&(!t[1]||t[1]==','))(void)cell_at(\"AT+COPS=0\"", "&&(t[0]=='1'||t[0]=='2'||t[0]=='4')&&(!t[1]||t[1]==','))(void)cell_at(\"AT+COPS=0\""),
# --- an OK that belongs to an earlier question
('int result=AT_TIMEOUT;bool body=false;\n while(result==AT_TIMEOUT&&now_ns()-start<(uint64_t)timeoutMs*MS){\n',
 'int result=AT_TIMEOUT;bool body=false;uint64_t bare=0;\n while(result==AT_TIMEOUT&&now_ns()-start<(uint64_t)timeoutMs*MS&&(!bare||now_ns()-bare<2000ULL*MS)){\n'),
('!strncmp(line,"0",2))result=AT_OK;\n', '!strncmp(line,"0",2)){if(out&&want&&!out[0]&&!bare)bare=now_ns();else result=AT_OK;}  /* no data yet: a late OK of the question before? */\n'),
(' for(unsigned i=0;i<sizeof(line);i++)line[i]=0;\n for(unsigned i=0;i<sizeof(text)', ' if(result==AT_TIMEOUT&&bare)result=AT_OK;\n for(unsigned i=0;i<sizeof(line);i++)line[i]=0;\n for(unsigned i=0;i<sizeof(text)'),
# --- what the test needs to know
(' char t[40];const int r=cell_at("AT+CPIN?"', ' cellLocked=false;\n char t[40];const int r=cell_at("AT+CPIN?"'),
('  return !strncmp(t,"SIM PUK",7)', '  cellLocked=!strncmp(t,"PH-",3);\n  return !strncmp(t,"SIM PUK",7)'),
(' if(r!=AT_CME)return LEO_CELL_SIM_UNKNOWN;\n', ' if(r!=AT_CME)return LEO_CELL_SIM_UNKNOWN;\n if((atCme>=5&&atCme<=7)||(atCme>=40&&atCme<=47)){cellLocked=true;return LEO_CELL_SIM_REFUSED;}\n'),
('{p=t;const unsigned v=number(&p);s.radio=', '{p=t;const unsigned v=number(&p);cellFun=v;s.radio='),
('/* mode[,format,"name"[,access]] */\n   unsigned n=0;p=t;', '/* mode[,format,"name"[,access]] */\n   cellPick=t[0]>=\'0\'&&t[0]<=\'4\'?(unsigned)(t[0]-\'0\'):9U;\n   unsigned n=0;p=t;'),
# --- data: attach by hand when only calls are registered; short form of the APN line
('  if(cell_at(command,0,0,0,10000)!=AT_OK)return LEO_CELL_E_DIAL;\n', '''  if(cell_at(command,0,0,0,10000)!=AT_OK){
   snprintf(command,sizeof(command),"AT+CGDCONT=1,\\"IP\\",\\"%s\\"",apn);
   if(cell_at(command,0,0,0,10000)!=AT_OK)return LEO_CELL_E_DIAL;
  }
'''),
('  if(dial&&cell_still_wanted()){\n   unsigned e=cell_may_dial();\n', '  if(dial&&cell_still_wanted()){\n   unsigned e=cell_may_dial();\n   if(e==(unsigned)LEO_CELL_E_NOT_REGISTERED&&cell_attach_data())e=cell_may_dial();\n'),
('/* ---- radio ---- */\n', r"""/* Registered for calls but not for data: ask for data once per try. Never after "denied". */
static bool cell_attach_data(void)
{
 IOLockLock(cellLock);const unsigned voice=cellNow.voice,had=cellNow.data;IOLockUnlock(cellLock);
 if((voice!=(unsigned)LEO_CELL_REG_HOME&&voice!=(unsigned)LEO_CELL_REG_ROAMING)||had==(unsigned)LEO_CELL_REG_DENIED)return false;
 if(cell_at("AT+CGATT=1",0,0,0,30000)!=AT_OK)return false;
 unsigned now=cell_registration("AT+CGREG?","+CGREG:");
 for(unsigned i=0;i<5U&&(now==(unsigned)LEO_CELL_REG_SEARCHING||now==(unsigned)LEO_CELL_REG_NONE);i++){cell_rest(2000);now=cell_registration("AT+CGREG?","+CGREG:");}
 if(now==(unsigned)LEO_CELL_REG_UNKNOWN)now=voice;               /* this modem does not know the question, the attach was accepted */
 IOLockLock(cellLock);cellNow.data=now;IOLockUnlock(cellLock);
 return true;
}

/* ---- radio ---- */
"""),
('/* ---- thread ---- */\n', r"""/* `cell test`: all questions, waits where waiting helps, one verdict, one next step. Switches nothing. The caller owns the AT channel. */
static bool cell_off_ordered(void){IOLockLock(cellLock);const bool off=cellWant.off;IOLockUnlock(cellLock);return off;}
static void cell_test(void)
{
 bool ok=false;
 for(unsigned i=0;i<4U&&!cell_off_ordered();i++){if(i)cell_rest(3000);ok=cell_round();if(ok)break;if(i<3U)cell_say("cell: no answer yet, again\n");}
 struct leo_cell_state s;
 for(unsigned i=0;;i++){                                          /* the card starts slowly; finding a network takes up to a minute */
  IOLockLock(cellLock);s=cellNow;IOLockUnlock(cellLock);
  if(!ok||cell_off_ordered())break;
  const bool on=s.voice==(unsigned)LEO_CELL_REG_HOME||s.voice==(unsigned)LEO_CELL_REG_ROAMING||s.data==(unsigned)LEO_CELL_REG_HOME||s.data==(unsigned)LEO_CELL_REG_ROAMING;
  const bool card=!cellLocked&&(s.sim==(unsigned)LEO_CELL_SIM_BUSY||s.sim==(unsigned)LEO_CELL_SIM_UNKNOWN||(s.sim!=(unsigned)LEO_CELL_SIM_READY&&s.radio==(unsigned)LEO_CELL_RADIO_ON&&s.sim!=(unsigned)LEO_CELL_SIM_NEEDS_PIN&&s.sim!=(unsigned)LEO_CELL_SIM_NEEDS_PUK));
  const bool net=s.radio==(unsigned)LEO_CELL_RADIO_ON&&s.sim==(unsigned)LEO_CELL_SIM_READY&&!on&&(i<6U||s.voice!=(unsigned)LEO_CELL_REG_DENIED);
  if(!((card&&i<4U)||(net&&i<15U)))break;
  if(!i)cell_say(card?"cell: waiting for the SIM card\n":"cell: waiting for a network\n");
  cell_rest(5000);ok=cell_round();
 }
 const char *what,*next;
 const bool off=s.radio==(unsigned)LEO_CELL_RADIO_OFF,home=s.voice==(unsigned)LEO_CELL_REG_HOME||s.voice==(unsigned)LEO_CELL_REG_ROAMING,
  data=s.data==(unsigned)LEO_CELL_REG_HOME||s.data==(unsigned)LEO_CELL_REG_ROAMING;
 cell_report();
 if(!ok){what="the modem does not answer";next="type `modem ch` and send the list. The SIM is not the cause";}
 else if(cellLocked){what="the phone is locked to another operator";next="stop. Use a SIM of that operator";}
 else if(s.sim==(unsigned)LEO_CELL_SIM_NEEDS_PIN||s.sim==(unsigned)LEO_CELL_SIM_NEEDS_PUK){what="the SIM is seen but wants its PIN or PUK";next="put it in another phone, switch the PIN off there, then test again";}
 else if(s.sim!=(unsigned)LEO_CELL_SIM_READY){
  if(cellFun==0U){
   what="no SIM seen, but the card may have no power (radio state 0)";
   next=cellMode==2?"type `cell radio off` (state 4: the card gets power, nothing is transmitted), then `cell test`":"needs leo_cell=2 to go on";
  }else{what="no working SIM seen";next="phone off, card out and in again, check the adapter, then test again";}
 }else if(off){what="the SIM is ready, the radio is off. No network can be seen yet";next=cellMode==2?"ONLY if the owner says yes now: `cell radio on yes`. It tests again by itself":"needs leo_cell=2 to go on";}
 else if(home&&data){what="registered, calls and data. The SIM works in this phone";next="send this text; mobile data is the next test";}
 else if(home){what="registered for calls and SMS, not yet for data";next="send this text; the driver asks for data itself when data is switched on";}
 else if(data){what="registered for data only";next="send this text";}
 else if(s.voice==(unsigned)LEO_CELL_REG_DENIED||s.data==(unsigned)LEO_CELL_REG_DENIED){what="a network is there but REFUSES this SIM or phone";next="stop, `cell radio off`. Try another operator's SIM or ask the operator about 2G";}
 else if(cellPick==2U){what="the modem is told to stay off every network";next=cellMode==2?"ONLY if the owner says yes now: `cell radio on yes`, it sets the automatic choice":"needs leo_cell=2 to go on";}
 else if(s.signal){what="a signal is there, but no registration yet";next="wait two minutes, `cell test` again";}
 else{what="SIM ready, radio on, but no 2G/3G signal found";next="go to a window or outside, `cell test` again. If it stays so, there is no 2G/3G for this SIM here";}
 cell_say("RESULT: %s.\n",what);cell_say("NEXT: %s.\nhd2> ",next);
 bzero(&s,sizeof(s));
}

/* ---- thread ---- */
"""),
]
USB = [('SIM and data: cell | ask S |', 'SIM and data: cell | test | ask S |')]
FILES = (('IOS6LeoCell.h', CELL), ('IOS6LeoUSBSerial.cpp', USB))


def change(undo):
    done = {}
    for name, edits in FILES:
        p = os.path.join(A, name)
        raw = open(p, 'rb').read()
        crlf = b'\r\n' in raw
        t = raw.decode('utf-8').replace('\r\n', '\n')
        for old, new in reversed(edits) if undo else edits:
            if undo:
                old, new = new, old
            if undo and not old:
                raise SystemExit('cannot undo')
            if t.count(old) != 1:
                raise SystemExit('%s: found %d times: %.70r' % (name, t.count(old), old))
            t = t.replace(old, new)
        done[p] = (t.replace('\n', '\r\n') if crlf else t).encode('utf-8')
    return done


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else ''
    new = change(what == 'undo')
    for p, t in new.items():
        if what in ('write', 'undo'):
            open(p, 'wb').write(t)
        elif what == 'out':
            open(os.path.join(sys.argv[2], os.path.basename(p)), 'wb').write(t)
    print({'write': 'written', 'undo': 'taken back', 'out': 'copies made'}.get(what, 'all places found, nothing written'))
