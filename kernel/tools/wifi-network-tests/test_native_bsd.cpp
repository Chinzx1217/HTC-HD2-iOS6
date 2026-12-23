#include "mock_bsd.h"
#include "../../xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoWiFiNetwork.cpp"
struct Backend{bool ready=true;uint8_t mac[6]={2,0xaa,0xbb,0xcc,0xdd,0xee};int enableResult=0,txResult=0,enables=0,disables=0,txs=0;std::vector<std::vector<uint8_t>>sent;};
static bool ready(void*c,uint8_t*m){auto*b=(Backend*)c;memcpy(m,b->mac,6);return b->ready;}
static int enable(void*c){auto*b=(Backend*)c;++b->enables;return b->enableResult;}
static void disable(void*c){++((Backend*)c)->disables;}
static int transmit(void*c,const uint8_t*f,uint32_t n){auto*b=(Backend*)c;++b->txs;if(!b->txResult)b->sent.push_back({f,f+n});return b->txResult;}
static LeoWiFiNetworkBackend ops={1,ready,enable,disable,transmit,nullptr,nullptr};
static std::vector<uint8_t>frame(unsigned n=60){std::vector<uint8_t>f(n);for(unsigned i=0;i<n;++i)f[i]=i^0x5a;return f;}
static int cases=0;static void pass(const char*s){++cases;std::cout<<"PASS "<<s<<"\n";}
static int admin(ifnet_t i,bool up){ifnet_set_flags(i,up?IFF_UP:0,IFF_UP);return i->p.ioctl(i,SIOCSIFFLAGS,nullptr);}
static void clean(){assert(objects==0&&locks==0&&interfaces==0);}
int main(){
 clean();
 for(int n=0;n<6;++n){Backend b;auto f=ops;if(n==0)b.ready=false;if(n==1)memset(b.mac,0,6);if(n==2)memset(b.mac,255,6);
 if(n==3)b.mac[0]=1;if(n==4)f.version=2;if(n==5)f.transmit=nullptr;int attached=attachments;
 assert(!leo_wifi_network_start(nullptr,&f,&b)&&attachments==attached);clean();pass("unready/invalid MAC/vtable never attaches");}
 Backend b;auto*h=leo_wifi_network_start(nullptr,&ops,&b);assert(h);ifnet_t i=lastIf;
 assert(i->attached&&!memcmp(i->mac,b.mac,6)&&i->mtu==1500&&i->addrlen==6&&i->hdrlen==14&&i->bpf);
 assert(!(i->flags&(IFF_UP|IFF_RUNNING|IFF_ALLMULTI|IFF_PROMISC)));char name[16];assert(leo_wifi_network_copy_name(h,name,16)&&!strcmp(name,"en0"));
 auto f=frame();assert(!leo_wifi_network_receive_ethernet(h,f.data(),f.size()));pass("real MAC, native IPv4/ARP plumbing and honest down/no filter claims");
 auto*p=packet({f});assert(i->p.output(i,p)==ENETDOWN&&p->freed);
 assert(admin(i,true)==0&&b.enables==1&&!(i->flags&IFF_RUNNING));
 int on=linkOn;leo_wifi_network_physical_link(h,true);assert((i->flags&IFF_RUNNING)&&linkOn==on+1);
 leo_wifi_network_physical_link(h,true);assert(linkOn==on+1);pass("only actual physical event sets running and emits one link-on");
 p=packet({{f.begin(),f.begin()+13},{f.begin()+13,f.end()}});assert(i->p.output(i,p)==0&&p->freed&&b.sent.back()==f);
 pass("fragmented native mbuf coalesces and accepted backend copy frees once");
 b.txResult=LEO_WIFI_TX_RETRY;p=packet({f});assert(i->p.output(i,p)==0&&!p->freed);int calls=b.txs;
 b.txResult=0;leo_wifi_network_tx_ready(h);assert(p->freed&&b.txs==calls+1&&b.sent.back()==f);
 pass("retry retains same owned packet until backend credit");
 b.txResult=-1;p=packet({f});assert(i->p.output(i,p)==0&&p->freed&&i->outErrors);b.txResult=0;
 p=packet({frame(1515)});assert(i->p.output(i,p)==EMSGSIZE&&p->freed);
 p=packet({frame(13)});assert(i->p.output(i,p)==EMSGSIZE&&p->freed);
 p=packet({frame(14)},60);assert(i->p.output(i,p)==0&&p->freed);pass("permanent error, short/oversize and malformed chain freed once");
 b.txResult=1;std::vector<Packet*>queued;
 for(unsigned n=0;n<64;++n){p=packet({f});assert(i->p.output(i,p)==0&&!p->freed);queued.push_back(p);}
 p=packet({f});assert(i->p.output(i,p)==ENOBUFS&&p->freed);
 assert(admin(i,false)==0&&b.disables==1&&!(i->flags&IFF_RUNNING));
 for(auto*q:queued)assert(q->freed);pass("bounded 64-packet queue full signals error; disable drains all owned mbufs");
 assert(admin(i,true)==0);b.txResult=0;leo_wifi_network_physical_link(h,true);
 input_hook=[&](ifnet_t iface){auto*q=packet({f});assert(!iface->p.output(iface,q)&&q->freed);};
 assert(leo_wifi_network_receive_ethernet(h,f.data(),f.size())&&received.back()==f);input_hook=nullptr;
 pass("RX retains Ethernet header and payload layout; native input reenters TX without lock deadlock");
 for(const char*what:{"packet","copyback","rcvif","input"}){fail=what;assert(!leo_wifi_network_receive_ethernet(h,f.data(),f.size()));pass(what);}
 assert(!leo_wifi_network_receive_ethernet(h,f.data(),13)&&!leo_wifi_network_receive_ethernet(h,nullptr,60));pass("invalid RX length/pointer rejected");
 ifreq mtu;mtu.ifr_mtu=1501;assert(i->p.ioctl(i,SIOCSIFMTU,&mtu)==EINVAL);mtu.ifr_mtu=1400;assert(!i->p.ioctl(i,SIOCSIFMTU,&mtu)&&i->mtu==1400);
 ifmediareq media{};assert(!i->p.ioctl(i,SIOCGIFMEDIA32,&media)&&media.ifm_status==(IFM_AVALID|IFM_ACTIVE));
 i->flags|=IFF_PROMISC;assert(i->p.ioctl(i,SIOCSIFFLAGS,nullptr)==EOPNOTSUPP);i->flags&=~IFF_PROMISC;
 assert(i->p.ioctl(i,999,nullptr)==EOPNOTSUPP);pass("MTU/media and unsupported filter ioctls report actual capabilities");
 deferDetach=true;leo_wifi_network_stop(h);assert(objects==1&&interfaces==1&&pendingDetach==i&&b.disables==2);
 p=packet({f});assert(i->p.output(i,p)==ENETDOWN&&p->freed);assert(admin(i,true)==ENETDOWN);
 completeDetach();deferDetach=false;clean();pass("asynchronous detach retains softc until final callback; late native requests quiesced");
 occupiedEn0=true;{Backend x;auto*t=leo_wifi_network_start(nullptr,&ops,&x);assert(t&&leo_wifi_network_copy_name(t,name,16)&&!strcmp(name,"en1"));leo_wifi_network_stop(t);clean();}occupiedEn0=false;
 pass("existing en0 preserved; actual free BSD unit returned");
 {Backend x;auto*t=leo_wifi_network_start(nullptr,&ops,&x);assert(t);auto*iface=lastIf;
  int oldOn=linkOn;leo_wifi_network_physical_link(t,true);assert(!(iface->flags&IFF_RUNNING)&&linkOn==oldOn);
  assert(!admin(iface,true)&&(iface->flags&IFF_RUNNING)&&linkOn==oldOn+1);
  assert(!admin(iface,false)&&!(iface->flags&IFF_RUNNING));assert(!admin(iface,true)&&(iface->flags&IFF_RUNNING));
  leo_wifi_network_stop(t);clean();pass("real pre-admin-up link cached, becomes running only after enable, survives data-only disable");}
 {Backend x;deferDetach=true;fail="plumb";assert(!leo_wifi_network_start(nullptr,&ops,&x));
  assert(objects==1&&locks==2&&interfaces==1&&pendingDetach);completeDetach();deferDetach=false;clean();
  pass("post-attach protocol fault retains softc through asynchronous failure cleanup");}
 for(const char*what:{"init","allocate","mtu","addrlen","hdrlen","offload","baudrate","flags","attach","bpf","plumb"}){
 Backend x;fail=what;assert(!leo_wifi_network_start(nullptr,&ops,&x));clean();pass(what);}
 for(int n=0;n<2;++n){Backend x;fail="lock";fail_after=n;assert(!leo_wifi_network_start(nullptr,&ops,&x));clean();pass("partial lock allocation cleanup");}
 {Backend x;auto*t=leo_wifi_network_start(nullptr,&ops,&x);assert(t);auto*iface=lastIf;x.enableResult=-1;assert(admin(iface,true)==EIO&&x.disables==1);
 x.enableResult=0;assert(!admin(iface,true));x.mac[1]^=1;assert(!admin(iface,false));assert(admin(iface,true)==ENETDOWN);leo_wifi_network_stop(t);clean();pass("enable failure and later MAC mismatch do not assert running");}
 for(auto*q:packets){assert(q->freed);delete q;}packets.clear();std::cout<<"TOTAL "<<cases<<" no object/lock/ifnet/mbuf leaks\n";
}
