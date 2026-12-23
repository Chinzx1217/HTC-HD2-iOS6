#include "mock_network.h"
#include "../../xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoWiFiNetwork.cpp"
struct Backend{
 bool ready=true;uint8_t mac[6]={0x02,0xaa,0xbb,0xcc,0xdd,0xee};int enableResult=0,txResult=0,enables=0,disables=0,txs=0;
 IOS6LeoWiFiNetwork*controller=nullptr;std::vector<std::vector<uint8_t>>transmitted;
};
static bool ready(void*c,uint8_t*m){auto*b=(Backend*)c;memcpy(m,b->mac,6);return b->ready;}
static int enable(void*c){auto*b=(Backend*)c;++b->enables;return b->enableResult;}
static void disable(void*c){auto*b=(Backend*)c;++b->disables;if(b->controller){
 auto*q=b->controller->getOutputQueue();assert(!q->running&&q->capacity==0&&q->pending.empty());}}
static int transmit(void*c,const uint8_t*f,uint32_t n){auto*b=(Backend*)c;++b->txs;
 if(b->txResult==0)b->transmitted.push_back({f,f+n});return b->txResult;}
static LeoWiFiNetworkBackend ops={1,ready,enable,disable,transmit,nullptr,nullptr};
static int cases=0;
static void pass(const char*s){++cases;std::cout<<"PASS "<<s<<"\n";}
static std::vector<uint8_t> frame(unsigned n=60){std::vector<uint8_t>x(n);for(unsigned i=0;i<n;++i)x[i]=(uint8_t)(i^0x5a);return x;}
int main(){
 IOService provider;assert(provider.init());int baseline=objects;
 for(int test=0;test<6;++test){
  Backend b;auto f=ops;if(test==0)b.ready=false;if(test==1)memset(b.mac,0,6);
  if(test==2)memset(b.mac,255,6);if(test==3)b.mac[0]=1;if(test==4)f.version=2;if(test==5)f.transmit=nullptr;
  int registrations=interfaceRegistrations;assert(!leo_wifi_network_start(&provider,&f,&b));
  assert(interfaceRegistrations==registrations&&objects==baseline);pass("unready, invalid MAC or invalid vtable never registers");
 }
 Backend b;auto*h=leo_wifi_network_start(&provider,&ops,&b);assert(h);
 auto*c=(IOS6LeoWiFiNetwork*)h;b.controller=c;auto*q=c->getOutputQueue();
 assert(q&&!q->running&&q->capacity==0&&c->linkFlags==0);pass("real interface registered with no invented link or packet capacity");
 IOEthernetAddress mac;assert(c->getHardwareAddress(&mac)==0&&!memcmp(mac.bytes,b.mac,6));
 UInt32 filters=0;assert(c->getPacketFilters(&filters)==0&&filters==(kIOPacketFilterUnicast|kIOPacketFilterBroadcast));
 assert(c->setMulticastMode(true)==kIOReturnUnsupported&&c->setPromiscuousMode(true)==kIOReturnUnsupported);pass("actual hardware MAC and honest filter capabilities");
 auto f=frame();assert(!leo_wifi_network_receive_ethernet(h,f.data(),f.size()));
 assert(c->enable(nullptr)==kIOReturnNotReady);
 // Native interface argument is private, so the mock captures it at construction.
 auto*iface=IONetworkInterface::last;
 assert(c->enable(iface)==0&&b.enables==1&&q->running&&q->capacity==64&&c->linkFlags==0);
 auto*p=packet({f});q->enqueue(p);assert(q->stalled&&!p->freed&&b.txs==0);pass("enabled without physical event stalls same mbuf");
 leo_wifi_network_physical_link(h,true);assert(c->linkFlags==(kIONetworkLinkValid|kIONetworkLinkActive));q->pump();
 assert(p->freed&&b.transmitted.back()==f&&q->pending.empty());pass("real link event resumes original queued frame");
 b.txResult=LEO_WIFI_TX_RETRY;p=packet({{f.begin(),f.begin()+12},{f.begin()+12,f.end()}});q->enqueue(p);
 assert(!p->freed&&q->stalled&&q->pending.front()==p);int calls=b.txs;
 leo_wifi_network_tx_ready(h);b.txResult=0;q->pump();assert(p->freed&&b.txs==calls+1&&b.transmitted.back()==f);
 pass("backend backpressure preserves fragmented mbuf and credit retries exactly once");
 b.txResult=-1;p=packet({f});q->enqueue(p);assert(p->freed&&q->pending.empty());b.txResult=0;
 pass("permanent backend error drops and frees exactly once");
 calls=b.txs;p=packet({frame(1515)});q->enqueue(p);assert(p->freed&&b.txs==calls);
 p=packet({frame(13)});q->enqueue(p);assert(p->freed&&b.txs==calls);
 p=packet({frame(14)},60);q->enqueue(p);assert(p->freed&&b.txs==calls);pass("oversize, short header and malformed chain rejected before backend");
 assert(leo_wifi_network_receive_ethernet(h,f.data(),f.size())&&IONetworkInterface::received.back()==f);
 fail="packet-alloc";assert(!leo_wifi_network_receive_ethernet(h,f.data(),f.size()));
 fail="copyback";assert(!leo_wifi_network_receive_ethernet(h,f.data(),f.size()));
 assert(!leo_wifi_network_receive_ethernet(h,f.data(),13)&&!leo_wifi_network_receive_ethernet(h,nullptr,60));
 pass("RX native mbuf handoff and allocation/copy/length faults");
 leo_wifi_network_physical_link(h,false);assert(c->linkFlags==kIONetworkLinkValid);
 p=packet({f});q->enqueue(p);assert(!p->freed);assert(c->disable(iface)==0);
 assert(p->freed&&b.disables==1&&c->linkFlags==0&&q->pending.empty());
 int rx=IONetworkInterface::received.size();assert(!leo_wifi_network_receive_ethernet(h,f.data(),f.size()));
 leo_wifi_network_physical_link(h,true);leo_wifi_network_tx_ready(h);assert(c->linkFlags==0&&IONetworkInterface::received.size()==(size_t)rx);
 pass("dynamic disable stops and flushes before backend quiesce, rejects later data/link");
 assert(c->enable(iface)==0);leo_wifi_network_physical_link(h,true);p=packet({f});q->enqueue(p);assert(p->freed);
 pass("reenable requires fresh real link event then TX works");
 b.controller=nullptr;leo_wifi_network_stop(h);assert(objects==baseline);pass("synchronous interface teardown releases queue, medium and both workloop references");
 for(const char*faultName:{"init","attach","base-start","workloop","queue","dictionary","medium","add-medium","publish-medium","current-medium","interface"}){
  Backend x;fail=faultName;assert(!leo_wifi_network_start(&provider,&ops,&x));assert(objects==baseline);pass(faultName);
 }
 for(const char*faultName:{"capacity","queue-start"}){
  Backend x;auto*t=leo_wifi_network_start(&provider,&ops,&x);assert(t);auto*n=(IOS6LeoWiFiNetwork*)t;x.controller=n;
  fail=faultName;assert(n->enable(IONetworkInterface::last)!=0);assert(x.disables==1&&!n->getOutputQueue()->running&&n->getOutputQueue()->pending.empty());
  x.controller=nullptr;leo_wifi_network_stop(t);assert(objects==baseline);pass(faultName);
 }
 {Backend x;x.enableResult=-1;auto*t=leo_wifi_network_start(&provider,&ops,&x);assert(t);auto*n=(IOS6LeoWiFiNetwork*)t;
  assert(n->enable(IONetworkInterface::last)!=0&&x.disables==1);leo_wifi_network_stop(t);assert(objects==baseline);pass("backend enable failure quiesces and exposes no link");}
 for(auto*p:packets){assert(p->freed);delete p;}packets.clear();
 std::cout<<"TOTAL "<<cases<<" no leaked objects/packets\n";
}
