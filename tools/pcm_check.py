"""pcm_check.py PCM.bin SOURCE.caf|song.mp3 [FROM_S TO_S]
Compares what the emulated DSP played (HTCLEO_PCM tap) with the source sound:
runs, pauses between DSP buffers, silent gaps, and for windows of 2048 frames the best
matching source position: steady position differences = right pitch, no skips."""
import struct, subprocess, sys, os
import numpy as np
b=open(sys.argv[1],'rb').read(); p=0; bl=[]
while p+16<=len(b):
    t,r,n=struct.unpack_from('<qII',b,p); d=np.frombuffer(b[p+16:p+16+n],'<i2')
    if len(d)*2<n: break
    bl.append((t/1e9,r,d.reshape(-1,2)[:,0].astype(float))); p+=16+n
runs=[]
for x in bl:
    if not runs or x[0]-runs[-1][-1][0]>0.2: runs.append([])
    runs[-1].append(x)
def load(f):
    if f.endswith('.caf'):
        d=open(f,'rb').read(); i=d.index(b'desc'); rate=struct.unpack('>d',d[i+12:i+20])[0]; fl=struct.unpack('>I',d[i+24:i+28])[0]; ch=struct.unpack('>I',d[i+36:i+40])[0]
        j=d.index(b'data',i+40); s=np.frombuffer(d[j+16:j+16+(len(d)-j-16)//2*2],'<i2' if fl&2 else '>i2').reshape(-1,ch)[:,0].astype(float)
        assert rate==44100; return s
    raw=subprocess.run([r'E:\Download\Ai Project\VideoBoost\tools\ffmpeg\ffmpeg.exe','-v','error','-i',f,'-f','s16le','-ac','2','-ar','44100','-'],capture_output=True).stdout
    return np.frombuffer(raw,'<i2').reshape(-1,2)[:44100*95,0].astype(float)
src=load(sys.argv[2]) if len(sys.argv)>2 else None
lo=float(sys.argv[3]) if len(sys.argv)>3 else 0; hi=float(sys.argv[4]) if len(sys.argv)>4 else 1e9
for k,run in enumerate(runs):
    if run[-1][0]<lo or run[0][0]>hi: continue
    x=np.concatenate([d for _,_,d in run]); late=[(run[i+1][0]-run[i][0])*1e3 for i in range(len(run)-1)]
    per=1024/run[0][1]*1e3
    stall=[round(l-per,1) for l in late if l-per>0.5]
    nz=np.flatnonzero(np.abs(x)>1)
    print('run %d at %.2f s: %d buffers, rate %d, DSP starved %d times %s ms'%(k,run[0][0],len(run),run[0][1],len(stall),stall[:8]))
    if not len(nz): print('  all silent'); continue
    a,z=nz[0],nz[-1]; y=x[a:z+1]; q=np.abs(y)<=1; e=np.flatnonzero(np.diff(np.concatenate([[0],q.astype(int),[0]]))); g=[(int(u),int(v-u)) for u,v in zip(e[::2],e[1::2]) if v-u>=200]
    print('  sound %.3f s, peak %d, silent gaps >=200 frames inside: %d %s'%(len(y)/44100,np.abs(y).max(),len(g),g[:10]))
    if src is None: continue
    def cut(a):          # without the bass, which iOS itself takes out for the speaker
        X=np.fft.rfft(a); X[np.fft.rfftfreq(len(a),1/44100)<700]=0; return np.fft.irfft(X,len(a))
    src=cut(src); y=cut(y)
    W=4096; N=1
    while N<len(src)+W: N*=2
    S=np.fft.rfft(src,N); cs=np.concatenate([[0],np.cumsum(src**2)]); last=None; bad=0; tot=0; jumps=[]; cmin=1
    step=max(W,len(y)//100) if len(y)>W*130 else W//2
    for i in range(0,len(y)-W,step):
        w=y[i:i+W]; en=np.dot(w,w)
        if en<W*25: continue
        c=np.fft.irfft(S*np.conj(np.fft.rfft(w,N)),N)[:len(src)-W+1]; ee=cs[W:]-cs[:-W]
        nc=c/np.sqrt(np.maximum(ee,W*4.0)*en); m=int(nc.argmax()); tot+=1; cmin=min(cmin,nc[m])
        if nc[m]<0.7: bad+=1; continue
        off=m-i
        if last is not None and abs(off-last)>2: jumps.append((round(i/44100,2),off-last))
        last=off
    print('  compared %d windows: worst match %.4f, not found (<0.7, a gap inside): %d, position jumps %d %s'%(tot,cmin,bad,len(jumps),jumps[:10]))
