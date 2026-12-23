"""Real present/release/wait methods with actual host-thread lock interleavings."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]
SOURCE=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS7LeoDisplay.cpp'
def method(s,name):
 a=s.index(name);b=s.index('{',a);depth=1;i=b+1
 while depth:
  depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
class ScanoutLeaseTests(unittest.TestCase):
 def test_real_surface_can_release_during_dma_without_freeing_inflight_backing(self):
  s=SOURCE.read_text();a=s.index('struct IOS7LabOffscreenSurface');z=s.index('};',a)+2;surface=s[a:z]
  first='static void ios7lab_scanout_source_consumed(' if 'static void ios7lab_scanout_source_consumed(' in s else 'static IOReturn ios7lab_present_owned_scanout('
  a=s.index(first);z=s.index('static IOReturn ios7lab_wait_owned_scanout(',a);present=s[a:z]
  wait=method(s,'static IOReturn ios7lab_wait_owned_scanout(');release=method(s,'void IOS7LabSurfaceClient::releaseOffscreen(')
  release=method(s,'static void ios7lab_delete_surface_reference(')+'\n'+release
  code=r'''
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <atomic>
#include <stdlib.h>
typedef int IOReturn;enum{kIOReturnSuccess=0,kIOReturnNotFound=-1,kIOReturnIOError=-2,kIOReturnNoResources=-3,kIOReturnNotReady=-4,kIODirectionInOut=3};
using IOLock=std::mutex;static IOLock primary,presentation;static IOLock *primaryLock=&primary,*presentationLock=&presentation;
static void IOLockLock(IOLock*p){p->lock();}static void IOLockUnlock(IOLock*p){p->unlock();}
struct IOMemoryDescriptor{std::atomic<unsigned>released{0},completed{0};void release(){assert(++released==1);}void complete(int d){assert(d==3&&++completed==1);}};
struct IOMemoryMap{uint8_t*p=0;std::atomic<unsigned>released{0};uintptr_t getAddress(){assert(!released);return (uintptr_t)p;}void release(){assert(++released==1);}};
static uint8_t data[4][614400];static IOMemoryDescriptor pixel[4],control[4];static IOMemoryMap kernel[4],kcontrol[4],clientpixels,clientcontrol;
static unsigned leoWidth=320,leoHeight=480,leoRow=1280,primaryBytes=614400;static IOMemoryMap *primaryKernelPixels=&kernel[3];
static const uint32_t primarySurfaceID=1;static uint32_t activeScanoutSurfaceID=4,offscreenHeapBytes=3*614400;static uint64_t scanoutSequence=8;static bool scanoutInFlight=false;
enum{IOS7LAB_MAX_OFFSCREEN=64};
'''+surface+r'''
static IOS7LabOffscreenSurface offscreenSurfaces[64];
class IOS7LabSurfaceClient{public:struct Map{uint32_t id;IOMemoryMap*pixels,*control;}offscreenMaps[64]={};void releaseOffscreen(unsigned);};
static std::mutex barrier;static std::condition_variable cv;static bool waiting,go;static unsigned mode;static std::atomic<unsigned>entries{0},activeBackend{0};static uint64_t sequence=8;
static int ios7leo_display_completed(uint64_t s){return s<=sequence;}
static int backend(uint64_t*out,void(*consumed)(void*),void*cookie){
 assert(++activeBackend==1);unsigned n=++entries;if(mode==1){--activeBackend;return 0;}
 // Snapshot is finished before this callback. No source accesses follow.
 if(consumed)consumed(cookie);
 if(n==1&&(mode==0||mode==2||mode==8)){
  std::unique_lock<std::mutex> l(barrier);waiting=true;cv.notify_all();cv.wait(l,[]{return go;});
 }
 if(mode==2){--activeBackend;return 0;}*out=++sequence;--activeBackend;return 1;
}
static int ios7leo_display_present(const uint8_t*,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint64_t*out){return backend(out,0,0);}
static int ios7leo_display_present_with_source_release(const uint8_t*,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint64_t*out,void(*f)(void*),void*c){return backend(out,f,c);}
'''+present+wait+release+r'''
int main(int argc,char**argv){mode=argc>1?atoi(argv[1]):0;
 for(unsigned i=0;i<4;i++)kernel[i].p=data[i];
 for(unsigned i=0;i<3;i++){auto&v=offscreenSurfaces[i];v.id=i+2;v.references=i==2?0:1;v.width=320;v.height=480;v.rowBytes=1280;v.allocationSize=v.chargedBytes=614400;v.pixelFormat=0x42475241;v.preparedUserBuffer=true;v.pixels=&pixel[i];v.control=&control[i];v.kernelPixels=&kernel[i];v.kernelControl=&kcontrol[i];}
 IOS7LabSurfaceClient client;client.offscreenMaps[0]={2,&clientpixels,&clientcontrol};
 if(mode==0||mode==2||mode==8){
  int result=-99,second=-99;std::thread first([&]{result=ios7lab_present_owned_scanout(2);});
  {std::unique_lock<std::mutex> l(barrier);assert(cv.wait_for(l,std::chrono::seconds(3),[]{return waiting;}));}
  // The old production method fails here: primaryLock covers the entire wait.
  assert(primary.try_lock());assert(scanoutSequence==8&&scanoutInFlight);primary.unlock();
  assert(!presentation.try_lock()); // second presentation must stay serialized
  assert(ios7lab_wait_owned_scanout(2)==kIOReturnNotReady);
  client.releaseOffscreen(0);assert(offscreenSurfaces[0].id==2&&offscreenSurfaces[0].references<=1);
  if(mode==8){IOMemoryMap borrowedPixels,borrowedControl;IOS7LabSurfaceClient borrowed;borrowed.offscreenMaps[0]={2,&borrowedPixels,&borrowedControl};borrowed.releaseOffscreen(0);assert(offscreenSurfaces[0].id==2&&!pixel[0].completed);}
  assert(!pixel[0].completed&&!kernel[0].released); // in-flight lease survives client teardown
  std::thread next;if(mode==0)next=std::thread([&]{second=ios7lab_present_owned_scanout(3);});
  {std::lock_guard<std::mutex> l(barrier);go=true;}cv.notify_all();first.join();if(next.joinable())next.join();
  assert(!scanoutInFlight&&activeBackend==0);assert(primary.try_lock());primary.unlock();assert(presentation.try_lock());presentation.unlock();
  if(mode==8){assert(result==0&&activeScanoutSurfaceID==2&&!pixel[0].completed);assert(ios7lab_present_owned_scanout(3)==0&&pixel[0].completed==1);}
  else if(mode==0){assert(result==0&&second==0&&entries==2&&activeScanoutSurfaceID==3&&scanoutSequence==10);assert(pixel[0].completed==1&&kernel[0].released==1&&pixel[2].completed==1);assert(offscreenSurfaces[1].references==1);}
  else{assert(result==kIOReturnIOError&&activeScanoutSurfaceID==4&&scanoutSequence==8);assert(!offscreenSurfaces[0].id&&pixel[0].completed==1&&!pixel[2].completed);}
 }else if(mode==1){assert(ios7lab_present_owned_scanout(2)==kIOReturnIOError&&!scanoutInFlight);assert(offscreenSurfaces[0].references==1&&activeScanoutSurfaceID==4);client.releaseOffscreen(0);assert(pixel[0].completed==1);}
 else if(mode==3){assert(ios7lab_present_owned_scanout(999)==kIOReturnNotFound&&entries==0&&!scanoutInFlight);}
 else if(mode==4){offscreenSurfaces[0].references=UINT32_MAX;assert(ios7lab_present_owned_scanout(2)==kIOReturnNoResources&&entries==0&&offscreenSurfaces[0].references==UINT32_MAX);}
 else if(mode==5){assert(ios7lab_present_owned_scanout(1)==0&&activeScanoutSurfaceID==1&&!scanoutInFlight&&pixel[2].completed==1);}
 assert(primary.try_lock());primary.unlock();assert(presentation.try_lock());presentation.unlock();return 0;
}
'''
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'test.cpp').write_text(code);subprocess.run(['c++','-std=c++11','-pthread','-fsanitize=address,undefined',str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   for n in [0,1,2,3,4,5,8]:
    r=subprocess.run([str(p/'test'),str(n)],capture_output=True,text=True,timeout=10);self.assertEqual(r.returncode,0,'case%d: '%n+r.stderr)
if __name__=='__main__':unittest.main()
