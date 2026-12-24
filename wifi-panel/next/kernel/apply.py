"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   Wi-Fi: "Forget this Network" for the Settings page.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.
Places are found by their text; does not overlap wifi-drop\\fix\\apply.py, either order works. Undo puts exactly the old text back.

New, all through HD2WiFiCommand (nothing happens by itself):
  "forget" + SSID    leaves that network if it is the present one, never joins it again by itself, and overwrites the whole
                     HD2WIFI.CFG with empty lines (name and key gone, same size and place, read back by the card driver).
                     The file is one sector: a power cut leaves the old or the empty one. Another saved network is not touched.
  "join" + SSID + Saved=true   joins with the key that is already saved, only if it is saved for that name
  HD2WiFiStatus      CanForget = 1 and Saved = name of the saved network (never a key). Saved goes away only after the card
                     has the empty file, so the page can wait for it.
Log: BOOTWIFI network forgotten: result=0"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
RT, WIFI = A + 'leo_wifi_runtime.h', A + 'IOS6LeoWiFiController.cpp'


def before(path, at, add):
    return path, at, add + at


def after(path, at, add):
    return path, at, at + add


# (file, old text, new text)
EDITS = [
    (RT, ' LEO_WIFI_RUNTIME_PENDING_DISCONNECT=4,LEO_WIFI_RUNTIME_PENDING_RECONNECT=8 };\n',
     ' LEO_WIFI_RUNTIME_PENDING_DISCONNECT=4,LEO_WIFI_RUNTIME_PENDING_RECONNECT=8,LEO_WIFI_RUNTIME_PENDING_FORGET=16 };\n'),
    (RT, ' char interface_name[16];\n};\n',
     ' char interface_name[16];\n uint32_t saved_length;uint8_t saved[32]; /* name of the network in HD2WIFI.CFG; length0 = none */\n};\n'),
    before(RT, '/* Join the remembered network again (HD2WIFI.CFG or the last runtime join);\n',
           '/* Leave this network if it is the present one, never join it by itself again and empty HD2WIFI.CFG if it is the\n'
           ' * one saved there. Done when status.saved is no longer this name. */\n'
           'int leo_wifi_runtime_forget(const uint8_t *ssid,uint32_t ssid_length);\n'
           '/* Join the network of HD2WIFI.CFG with the key saved there; another name is ignored. */\n'
           'int leo_wifi_runtime_join_saved(const uint8_t *ssid,uint32_t ssid_length);\n'),
    after(WIFI, ' leo_wifi_config join; /* valid only while PENDING_JOIN is queued */\n',
          ' leo_wifi_config forget; /* name only, while PENDING_FORGET is queued */\n'),
    before(WIFI, 'extern "C" int leo_wifi_runtime_disconnect(void){\n', '''/* join.security of a queued join that takes the saved key; never leaves takeRequests(). */
#define LEO_WIFI_JOIN_SAVED 255U
static bool sameNetwork(const leo_wifi_config &a,const leo_wifi_config &b){
 return a.ssid_length&&a.ssid_length<=32U&&a.ssid_length==b.ssid_length&&!bcmp(a.ssid,b.ssid,a.ssid_length);
}
extern "C" int leo_wifi_runtime_join_saved(const uint8_t *ssid,uint32_t ssid_length){
 if(!ssid||!ssid_length||ssid_length>32U)return LEO_WIFI_RUNTIME_INVALID;
 if(!runtimeLock)return LEO_WIFI_RUNTIME_UNAVAILABLE;
 IOLockLock(runtimeLock);int result=LEO_WIFI_RUNTIME_UNAVAILABLE;
 if(runtimeShared.worker){
  leo_wifi_config_clear(&runtimeShared.join);
  bcopy(ssid,runtimeShared.join.ssid,ssid_length);runtimeShared.join.ssid_length=ssid_length;runtimeShared.join.security=LEO_WIFI_JOIN_SAVED;
  runtimeShared.requests=(runtimeShared.requests&~(uint32_t)(LEO_WIFI_RUNTIME_PENDING_DISCONNECT|LEO_WIFI_RUNTIME_PENDING_RECONNECT))|LEO_WIFI_RUNTIME_PENDING_JOIN;
  result=LEO_WIFI_RUNTIME_OK;
 }
 IOLockUnlock(runtimeLock);return result;
}
extern "C" int leo_wifi_runtime_forget(const uint8_t *ssid,uint32_t ssid_length){
 if(!ssid||!ssid_length||ssid_length>32U)return LEO_WIFI_RUNTIME_INVALID;
 if(!runtimeLock)return LEO_WIFI_RUNTIME_UNAVAILABLE;
 IOLockLock(runtimeLock);int result=LEO_WIFI_RUNTIME_UNAVAILABLE;
 if(runtimeShared.worker){
  leo_wifi_config_clear(&runtimeShared.forget);
  bcopy(ssid,runtimeShared.forget.ssid,ssid_length);runtimeShared.forget.ssid_length=ssid_length;
  /* A join that was asked for before is dropped, one asked for later wins. */
  if((runtimeShared.requests&LEO_WIFI_RUNTIME_PENDING_JOIN)&&sameNetwork(runtimeShared.join,runtimeShared.forget)){
   leo_wifi_config_clear(&runtimeShared.join);runtimeShared.requests&=~(uint32_t)LEO_WIFI_RUNTIME_PENDING_JOIN;
  }
  runtimeShared.requests|=LEO_WIFI_RUNTIME_PENDING_FORGET;result=LEO_WIFI_RUNTIME_OK;
 }
 IOLockUnlock(runtimeLock);return result;
}
'''),
    after(WIFI, ' leo_wifi_config configuration,savedConfiguration;leo_wifi_report report;\n',
          ' leo_wifi_config forgetting;uint32_t forgetTries; /* worker only: a name to take off the card */\n'),
    after(WIFI, '  putNumber(d,"ScanGeneration",s.scan_generation);putNumber(d,"ScanCount",s.scan_count);putNumber(d,"ScanResult",(uint32_t)s.scan_result);\n',
          '  putNumber(d,"CanForget",1);putData(d,"Saved",s.saved,s.saved_length<=32U?s.saved_length:0U);\n'),
    after(WIFI, '  next.state=state;next.fault=lastFault;next.boot_config=configResult;\n',
          '  if(savedConfiguration.ssid_length&&savedConfiguration.ssid_length<=32U){\n'
          '   next.saved_length=savedConfiguration.ssid_length;bcopy(savedConfiguration.ssid,next.saved,savedConfiguration.ssid_length);\n'
          '  }\n'),
    (WIFI, '  if(r&LEO_WIFI_RUNTIME_PENDING_JOIN){configuration=runtimeShared.join;leo_wifi_config_clear(&runtimeShared.join);}\n',
     '''  bool left=false;
  if(r&LEO_WIFI_RUNTIME_PENDING_FORGET){
   forgetting=runtimeShared.forget;leo_wifi_config_clear(&runtimeShared.forget);forgetTries=3;
   if(sameNetwork(configuration,forgetting)){leo_wifi_config_clear(&configuration);left=true;}
  }
  if((r&LEO_WIFI_RUNTIME_PENDING_JOIN)&&runtimeShared.join.security==LEO_WIFI_JOIN_SAVED){
   if(sameNetwork(savedConfiguration,runtimeShared.join)&&!(forgetTries&&sameNetwork(savedConfiguration,forgetting)))runtimeShared.join=savedConfiguration;
   else{leo_wifi_config_clear(&runtimeShared.join);r&=~(uint32_t)LEO_WIFI_RUNTIME_PENDING_JOIN;}
  }
  if(r&LEO_WIFI_RUNTIME_PENDING_JOIN){configuration=runtimeShared.join;leo_wifi_config_clear(&runtimeShared.join);}
'''),
    before(WIFI, '  if(r&LEO_WIFI_RUNTIME_PENDING_JOIN){joinEnabled=true;forceJoin=true;forceDisconnect=false;}\n',
           '  if(left){joinEnabled=false;forceJoin=false;forceDisconnect=true;retryWanted=false;}\n'),
    before(WIFI, ' /* One powered radio session: bring-up, then the poll loop until a fault or\n', ''' /* Take a forgotten network off the card: every byte of HD2WIFI.CFG becomes an empty line. The name stays
  * published as saved until that is done and read back; three tries, then the page is left waiting and says so.
  * No lock is held here, as in rememberNetwork(). */
 void forgetStep(){
  if(!forgetTries)return;
  if(sameNetwork(savedConfiguration,forgetting)){
   static const uint8_t name[11]={'H','D','2','W','I','F','I',' ','C','F','G'};
   uint8_t text[512];uint32_t sectors=0;int detail=0;
   for(unsigned i=0;i<sizeof(text);i++)text[i]=0x0a;
   int result=ios6leo_sd_slot_open(0,name,&sectors,&detail);
   if(!result&&(!sectors||sectors>2U))result=-100;
   for(uint32_t i=0;!result&&i<sectors;i++)result=ios6leo_sd_slot_write(i,text);
   IOLog("BOOTWIFI network forgotten: result=%d fat=%d sectors=%u\\n",result,detail,(unsigned)sectors);
   if(result){--forgetTries;return;}
   leo_wifi_config_clear(&savedConfiguration);
  }
  forgetTries=0;leo_wifi_config_clear(&forgetting);
 }
'''),
    after(WIFI, '   if(takeRequests()&(LEO_WIFI_RUNTIME_PENDING_JOIN|LEO_WIFI_RUNTIME_PENDING_RECONNECT)){attempts=0;nextJoin=0;}\n',
          '   forgetStep();\n'),
    after(WIFI, '   (void)takeRequests();\n', '   forgetStep();\n'),
    after(WIFI, 'bzero(&savedConfiguration,sizeof(savedConfiguration));', 'bzero(&forgetting,sizeof(forgetting));forgetTries=0;'),
    before(WIFI, '  else if(command->isEqualTo("join")){\n', '''  else if(command->isEqualTo("forget")||(command->isEqualTo("join")&&d->getObject("Saved")==kOSBooleanTrue)){
   OSData *ssid=OSDynamicCast(OSData,d->getObject("SSID"));
   if(!ssid||!ssid->getLength()||ssid->getLength()>32U)return kIOReturnBadArgument;
   const uint8_t *name=(const uint8_t *)ssid->getBytesNoCopy();
   result=command->isEqualTo("forget")?leo_wifi_runtime_forget(name,ssid->getLength()):leo_wifi_runtime_join_saved(name,ssid->getLength());
  }
'''),
]


def build(undo, texts=None):
    texts, bad = texts or {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    if args and args[0] not in ('write', 'undo', 'out') or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    texts = build(undo)
    print('all places found;', len(texts), 'files would change')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in texts.items():
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
