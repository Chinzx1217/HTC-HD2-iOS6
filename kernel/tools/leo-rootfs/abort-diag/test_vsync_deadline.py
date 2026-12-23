"""Run production timer/emit/close methods against deterministic clock and IPC."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]
DRIVER=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
def method(s,start):
 a=s.index(start);b=s.index('{',a);depth=1;i=b+1
 while depth:
  depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
class VsyncDeadlineTests(unittest.TestCase):
 def test_real_methods_keep_epoch_skip_missed_slots_and_preserve_ipc(self):
  s=(DRIVER/'IOS7LeoDisplay.cpp').read_text()
  bodies='\n'.join(method(s,x) for x in ['IOReturn IOS7LabFramebufferClient::applyVsyncTimer(', 'void IOS7LabFramebufferClient::emitVsyncGated(', 'void IOS7LabFramebufferClient::stopVsyncGated('])
  code=(Path(__file__).with_name('vsync_fixture.h')).read_text()+bodies+r'''
int main(){
 IOS7LabFramebufferClient c;tick=0;assert(c.applyVsyncTimer(true,1)==0&&c.timer.target==16667);
 tick=16667;sendEnd=19667;c.emitVsyncGated(&c.timer);
 assert(sends==1&&c.vsyncCount==1&&portRefs==0);assert(payload[0]==16667&&payload[4]==16667);
 assert(c.timer.target==33334); // RED: relative rearm produces36334, drifting each callback.
 tick=41000;sendEnd=45000;c.emitVsyncGated(&c.timer);assert(c.timer.target==50001&&sends==2&&payload[0]==41000);
 tick=50001;sendEnd=50001;c.emitVsyncGated(&c.timer);assert(c.timer.target==66668&&sends==3);
 tick=66668;sendEnd=269000;c.emitVsyncGated(&c.timer);assert(c.timer.target==283339&&sends==4); // no burst
 unsigned before=c.timer.arms;c.applyVsyncTimer(false,1);assert(!c.timer.target);++c.vsyncGeneration;tick=300000;
 assert(c.applyVsyncTimer(true,2)==0&&c.timer.target==316667);uint64_t target=c.timer.target;
 assert(c.applyVsyncTimer(true,1)!=0&&c.timer.target==target&&c.timer.arms==before+1); // old generation cannot change timer
 c.stopVsyncGated();before=sends;tick=320000;sendEnd=330000;c.emitVsyncGated(&c.timer);assert(sends==before&&!c.timer.target);
 IOS7LabFramebufferClient fail;tick=0;fail.applyVsyncTimer(true,1);sendResult=-4;tick=16667;sendEnd=17000;fail.emitVsyncGated(&fail.timer);assert(!fail.vsyncEnabled&&!fail.timer.target&&portRefs==0);sendResult=0;
 IOS7LabFramebufferClient copy;tick=0;copy.applyVsyncTimer(true,1);failCopy=true;copy.emitVsyncGated(&copy.timer);assert(!copy.vsyncEnabled&&!copy.timer.target&&portRefs==0);failCopy=false;
 IOS7LabFramebufferClient tm;tick=0;tm.timer.result=-9;assert(tm.applyVsyncTimer(true,1)==-9&&!tm.vsyncEnabled&&!tm.timer.target);
 IOS7LabFramebufferClient stale;tick=0;stale.applyVsyncTimer(true,1);before=stale.timer.arms;stale.changeGenerationOnSend=true;tick=16667;sendEnd=19000;stale.emitVsyncGated(&stale.timer);assert(stale.timer.arms==before&&portRefs==0);
 IOS7LabFramebufferClient overflow;tick=UINT64_MAX-10;assert(overflow.applyVsyncTimer(true,1)!=0&&!overflow.vsyncEnabled&&!overflow.timer.target);
}
'''
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'test.cpp').write_text(code)
   subprocess.run(['c++','-std=c++11','-fsanitize=address,undefined','-I',str(DRIVER),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   r=subprocess.run([str(p/'test')],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
if __name__=='__main__':unittest.main()
