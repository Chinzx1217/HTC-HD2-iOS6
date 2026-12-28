r"""apply.py [look|write|undo]   over cell\auto\v2\apply.py, for the helper "kernel". Changes only IOS6LeoCell.h; no new boot word.
A call goes before mobile data: while data is being dialled (or the phone attaches for data), an order to dial, answer or hang up ends that at once, and no data
is dialled while there is a call. A connection that is up stays; on 2G the modem itself pauses it during the call.
No card: with the radio on, three answers "no card" in a row over a minute -> AT+CFUN=0 once, then no question any more in this start of the phone
(cellNoCard, for call_step() too; verdict stays LEO_CELL_V_NO_SIM, so the status bar can say it). The radio by hand or the end of airplane mode begins again.
Screen dark: a round of questions at most every 10 minutes (with a data connection every minute, because of roaming), and one when it comes on.
Needs call_waits() and callTalks as they are in IOS6LeoCall.h now. Test: check_data.py."""
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
FILE = os.path.normpath(os.path.join(HERE, r'..\..\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoCell.h'))
EDITS = [
    (' const bool search=!strncmp(command,"AT+COPS=?",10);                   /* minutes: also to a person who calls, answers or hangs up */\n',
     ' /* minutes, and for data up to half a minute: these also give way to a person who calls, answers or hangs up */\n'
     ' const bool search=!strncmp(command,"AT+COPS=?",10)||!strncmp(command,"AT+CGATT=1",11)||!strncmp(command,"ATD*99",6);\n'),
    ('!cellGone&&now_ns()-start<7000ULL*MS)cell_nap(10);', '!cellGone&&!call_waits()&&now_ns()-start<7000ULL*MS)cell_nap(10);'),
    ('now_ns()-start<90000ULL*MS&&cell_still_wanted()){', 'now_ns()-start<90000ULL*MS&&cell_still_wanted()&&!call_waits()){'),
    (' const bool dial=want&&!off&&(!up||again)&&now_ns()>=cellDialNext;\n',
     ' const bool dial=want&&!off&&!cellNoCard&&(!up||again)&&now_ns()>=cellDialNext&&!callTalks&&!call_waits();     /* a call goes first */\n'),
    (' if(cellNow.data_wanted&&cellNow.link!=(unsigned)LEO_CELL_LINK_UP){', ' if(cellNow.data_wanted&&!callTalks&&!cellNoCard&&cellNow.link!=(unsigned)LEO_CELL_LINK_UP){'),
    ('static uint64_t cellAskNext,cellDialNext,cellTraffic;',
     '/* no card: judged with the radio on, then the radio is off and nobody asks any more. cellRounds: what leo-cell wants, for when somebody begins again */\n'
     'static bool cellNoCard;static unsigned cellNoCards,cellRounds;static uint64_t cellNoCardFrom;\n'
     'extern "C" int ios6leo_display_is_dark(void);\n'
     'static uint64_t cellAskNext,cellDialNext,cellTraffic;'),
    ('/* ---- text ---- */\n', '/* The caller owns the AT channel and has just asked. Only for a start by itself: with typed commands a person looks. */\n'
     'static void cell_card(void)\n{\n'
     ' IOLockLock(cellLock);const uint64_t now=now_ns();\n'
     ' const bool none=cellAutoDone&&cellNow.asked==(unsigned)LEO_CELL_ASK_DONE&&cellNow.radio==(unsigned)LEO_CELL_RADIO_ON&&cellNow.sim==(unsigned)LEO_CELL_SIM_NONE;\n'
     ' if(!none)cellNoCards=0;else if(!cellNoCards++)cellNoCardFrom=now;\n'
     ' const bool sure=none&&cellNoCards>=3U&&now-cellNoCardFrom>=60000ULL*MS;IOLockUnlock(cellLock);\n'
     ' if(!sure)return;\n'
     ' cellNoCards=0;if(!cell_radio_off())return;                      /* not confirmed: the next three answers try again */\n'
     ' IOLockLock(cellLock);\n'
     ' if(!cellWant.on){cellNoCard=true;cellNow.radio_allowed=0;cellNow.verdict=LEO_CELL_V_NO_SIM;cellRounds=cellWant.every;cellWant.every=0;}\n'
     ' IOLockUnlock(cellLock);\n'
     ' IOLog("leo-cell: no SIM card: radio off, no more questions\\n");\n'
     '}\n\n/* ---- text ---- */\n'),
    (' return cellWant.every?cellWant.every:cellNow.link==(unsigned)LEO_CELL_LINK_UP?60U:0U;\n',
     ' const bool up=cellNow.link==(unsigned)LEO_CELL_LINK_UP;const unsigned every=cellWant.every?cellWant.every:up?60U:0U,least=up?60U:600U;\n'
     ' return every&&every<least&&ios6leo_display_is_dark()?least:every;\n'),
    (' const unsigned every=cell_every();const bool due=every&&now>=cellAskNext;\n',
     ' static bool wasDark;const bool dark=ios6leo_display_is_dark()!=0;\n'
     ' if(wasDark&&!dark){const uint64_t soon=cellAnsweredAt+30000ULL*MS;if(!cellAnsweredAt||soon<now)cellAskNext=0;else if(cellAskNext>soon)cellAskNext=soon;}   /* somebody looks at the bar again */\n'
     ' wasDark=dark;\n'
     ' const unsigned every=cell_every();const bool due=every&&now>=cellAskNext;\n'),
    ('  else if(on||ask||due||!fresh)(void)cell_look();\n', '  else if(on||ask||due||!fresh){(void)cell_look();cell_card();}\n'),
    (' cellNow.radio_allowed=1;cellNow.verdict=LEO_CELL_V_NONE;', ' if(cellNoCard){cellNoCard=false;if(!cellWant.every)cellWant.every=cellRounds;}cellNoCards=0;\n cellNow.radio_allowed=1;cellNow.verdict=LEO_CELL_V_NONE;'),
    (' case LEO_CELL_ASK:\n', ' case LEO_CELL_ASK:\n  if(cellNoCard&&!typed&&v!=1U&&(!v||(v>=(unsigned)CELL_ASK_MIN&&v<=(unsigned)CELL_ASK_MAX))){cellRounds=v;break;}\n'),
]


def change(undo, raw):
    eol = b'\r\n' if raw.count(b'\r\n') * 2 > raw.count(b'\n') else b'\n'
    pairs = [tuple(x.encode().replace(b'\n', eol) for x in e) for e in EDITS]
    if not undo and all(raw.count(b) == 1 for _a, b in pairs) or undo and all(raw.count(a) == 1 for a, _b in pairs) and not any(b in raw for _a, b in pairs):
        return raw
    for a, b in (((b, a) for a, b in reversed(pairs)) if undo else pairs):
        if raw.count(a) != 1:
            sys.exit('not the file this was made for: %d times %r' % (raw.count(a), a[:70]))
        raw = raw.replace(a, b)
    return raw


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'look'
    if what not in ('look', 'write', 'undo'):
        sys.exit(__doc__)
    with open(FILE, 'rb') as f:
        raw = f.read()
    new = change(what == 'undo', raw)
    if what != 'look' and new != raw:
        with open(FILE, 'wb') as f:
            f.write(new)
    print('nothing to do' if new == raw else 'IOS6LeoCell.h: ' + {'look': 'fits, not written', 'write': 'written', 'undo': 'as before'}[what])
