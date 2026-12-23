"""sd_layers.py off|on DISK [FROM:TO] : take the BT/audio layers off (= the phone's card) or put them back.
Each layer is checked completely before anything is written."""
import json,sys,os
W=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0,W+r'\wifi-panel\tools')
import rootfs_patch as rp
L=['bt-rootfs/enable-bt-daemons.RUN55.delta.json','bt-rootfs/out/btserver-fix/ROOTFS-DELTA.json','audio-hal/out/mediaserverd/enable.json',
   'audio-hal/out/mediaserverd-ondemand/ROOTFS-DELTA.json','audio-hal/out/sound-restore/ROOTFS-DELTA.json','audio-hal/out/null-slot/ROOTFS-DELTA.json']
off=sys.argv[1]=='off'
if len(sys.argv)>3: a,b=map(int,sys.argv[3].split(':')); L=L[a:b]   # 0:2 = Bluetooth, 2:4 = mediaserverd, 4:5 = cache, 5:6 = plug-in
if rp.qemu_running(): sys.exit('qemu is running')
f,size=rp.open_target(sys.argv[2],'ios6/ROOTFS.HFS',True)
try:
    for name in (L[::-1] if off else L):
        d=json.load(open(W+'/'+name)); assert d['bytes']==size
        t=[(p['offset'],bytes.fromhex(p['old']),bytes.fromhex(p['new'])) for p in d['patches']]
        if off: t=[(o,n,w) for o,w,n in t]
        st=set()
        for o,a,b in t:
            f.seek(o); h=f.read(len(a)); st.add('new' if h==b else 'old' if h==a else 'other')
        print(name,len(t),st,flush=True)
        if st=={'new'}: continue
        if 'other' in st: sys.exit('mismatch, nothing written for this layer')
        for o,a,b in t: f.seek(o); f.write(b)
    f.flush()
finally: f.close()
print('done')