#include "IOS6LeoWiFiNetwork.h"
#include <IOKit/IOLib.h>
#include <libkern/c++/OSObject.h>
extern "C" {
#include <sys/errno.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <sys/kpi_mbuf.h>
#include <sys/kern_event.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_media.h>
#include <net/if_types.h>
#include <net/if_ether.h>
#include <net/kpi_interface.h>
#include <net/kpi_protocol.h>
#include <net/bpf.h>
/* Exact in-tree dlil.h declaration; avoid its private classq header tree. */
struct net_event_data;
void dlil_post_msg(ifnet_t,uint32_t,uint32_t,struct net_event_data *,uint32_t);
}
/* Uses only the BSD network stack already built into this kernel. Does not
 * fabricate an IOEthernetInterface/IO80211 registry or Settings protocol. */
class IOS6LeoWiFiNetwork : public OSObject {
 OSDeclareDefaultStructors(IOS6LeoWiFiNetwork)
 LeoWiFiNetworkBackend backend;void *context;
 IOLock *dataLock,*lifecycleLock;ifnet_t interface;
 bool enabled,physical,quiescing,attached;
 uint8_t address[6],transmitFrame[LEO_WIFI_NETWORK_MAX_FRAME];
 char bsdName[IFNAMSIZ];
 mbuf_t pending[64];uint32_t head,count;
 void flushGated() {
  while(count){mbuf_freem(pending[head]);pending[head]=0;head=(head+1U)%64U;--count;}
 }
 void pumpGated() {
  /* Fast-path callback: bounded four frames, backend enqueue MUST NOT block. */
  for(unsigned budget=0;budget<4&&count&&enabled&&physical&&!quiescing;++budget){
   mbuf_t packet=pending[head];size_t bytes=mbuf_pkthdr_len(packet);
   int result=-1;
   if(bytes>=LEO_WIFI_NETWORK_MIN_FRAME&&bytes<=LEO_WIFI_NETWORK_MAX_FRAME&&
    !mbuf_copydata(packet,0,bytes,transmitFrame))
    result=backend.transmit(context,transmitFrame,(uint32_t)bytes);
   if(result==LEO_WIFI_TX_RETRY)break; /* keep the same owned mbuf for credit */
   pending[head]=0;head=(head+1U)%64U;--count;
   ifnet_stat_increment_out(interface,result==LEO_WIFI_TX_ACCEPTED?1:0,
    result==LEO_WIFI_TX_ACCEPTED?(uint32_t)bytes:0,result==LEO_WIFI_TX_ACCEPTED?0:1);
   mbuf_freem(packet);
  }
 }
 static errno_t output(ifnet_t ifp,mbuf_t packet) {
  IOS6LeoWiFiNetwork *s=(IOS6LeoWiFiNetwork *)ifnet_softc(ifp);
  if(!s||!packet){if(packet)mbuf_freem(packet);return ENETDOWN;}
  IOLockLock(s->dataLock);
  errno_t error=0;size_t bytes=mbuf_pkthdr_len(packet);
  if(s->quiescing||!s->enabled||!s->physical)error=ENETDOWN;
  else if(bytes<LEO_WIFI_NETWORK_MIN_FRAME||bytes>LEO_WIFI_NETWORK_MAX_FRAME)error=EMSGSIZE;
  else if(s->count==64U)error=ENOBUFS;
  if(error){IOLockUnlock(s->dataLock);mbuf_freem(packet);return error;}
  bpf_tap_out(ifp,DLT_EN10MB,packet,0,0);
  s->pending[(s->head+s->count)%64U]=packet;++s->count;s->pumpGated();
  IOLockUnlock(s->dataLock);return 0; /* driver owns queued or freed packet */
 }
 errno_t changeEnabled(bool up) {
  IOLockLock(lifecycleLock);IOLockLock(dataLock);
  if(quiescing){IOLockUnlock(dataLock);IOLockUnlock(lifecycleLock);return ENETDOWN;}
  if(enabled==up){IOLockUnlock(dataLock);IOLockUnlock(lifecycleLock);return 0;}
  if(!up){enabled=false;flushGated();}
  IOLockUnlock(dataLock);
  errno_t error=0;
  if(up){
   uint8_t mac[6]={0};
   if(!backend.ready(context,mac)||bcmp(mac,address,6))error=ENETDOWN;
   else if(backend.enable(context)){backend.disable(context);error=EIO;}
   if(!error){IOLockLock(dataLock);enabled=true;IOLockUnlock(dataLock);}
  }else backend.disable(context);
  IOLockLock(dataLock);bool effective=enabled&&physical&&!quiescing;IOLockUnlock(dataLock);
  ifnet_set_flags(interface,effective?IFF_RUNNING:0,IFF_RUNNING);
  if(!error)dlil_post_msg(interface,KEV_DL_SUBCLASS,effective?KEV_DL_LINK_ON:KEV_DL_LINK_OFF,0,0);
  IOLockUnlock(lifecycleLock);return error;
 }
 static errno_t ioctl(ifnet_t ifp,unsigned long cmd,void *data) {
  IOS6LeoWiFiNetwork *s=(IOS6LeoWiFiNetwork *)ifnet_softc(ifp);if(!s)return ENETDOWN;
  switch(cmd){
   case SIOCSIFADDR:
    ifnet_set_flags(ifp,IFF_UP,IFF_UP);return s->changeEnabled(true);
   case SIOCSIFFLAGS:
    if(ifnet_flags(ifp)&(IFF_PROMISC|IFF_ALLMULTI))return EOPNOTSUPP;
    return s->changeEnabled((ifnet_flags(ifp)&IFF_UP)!=0);
   case SIOCSIFMTU: {
    if(!data)return EINVAL;int mtu=((struct ifreq *)data)->ifr_mtu;
    return mtu>=68&&mtu<=1500?ifnet_set_mtu(ifp,(uint32_t)mtu):EINVAL;
   }
   case SIOCGIFMEDIA32:
   case SIOCGIFMEDIA64: {
    if(!data)return EINVAL;struct ifmediareq *m=(struct ifmediareq *)data;
    IOLockLock(s->dataLock);bool up=s->enabled&&s->physical&&!s->quiescing;IOLockUnlock(s->dataLock);
    m->ifm_current=IFM_ETHER|IFM_AUTO;m->ifm_active=up?(IFM_ETHER|IFM_AUTO):IFM_ETHER;
    m->ifm_status=IFM_AVALID|(up?IFM_ACTIVE:0);m->ifm_count=0;return 0;
   }
   /* Multicast/promiscuous and MAC changes require real firmware support. */
   default:return EOPNOTSUPP;
  }
 }
 static void detached(ifnet_t ifp) {
  IOS6LeoWiFiNetwork *s=(IOS6LeoWiFiNetwork *)ifnet_softc(ifp);if(!s)return;
  IOLockLock(s->dataLock);s->interface=0;s->attached=false;IOLockUnlock(s->dataLock);
  ifnet_release(ifp);s->release(); /* held before attach; final native callback */
 }
public:
 virtual bool init() {
  dataLock=lifecycleLock=0;interface=0;context=0;enabled=physical=attached=false;quiescing=true;
  head=count=0;bzero(&backend,sizeof(backend));bzero(address,6);bzero(bsdName,sizeof(bsdName));bzero(pending,sizeof(pending));
  if(!OSObject::init())return false;dataLock=IOLockAlloc();lifecycleLock=IOLockAlloc();return dataLock&&lifecycleLock;
 }
 bool start(const LeoWiFiNetworkBackend *ops,void *ctx) {
  if(!ops||ops->version!=LEO_WIFI_NETWORK_BACKEND_VERSION||!ops->ready||
   !ops->enable||!ops->disable||!ops->transmit)return false;
  if(!ops->ready(ctx,address)||!leo_wifi_network_mac_valid(address))return false;
  backend=*ops;context=ctx;
  struct ifnet_init_params p={};p.uniqueid=address;p.uniqueid_len=6;p.name="en";
  bool unitFound=false;
  for(unsigned unit=0;unit<16;++unit){
   snprintf(bsdName,sizeof(bsdName),"en%u",unit);ifnet_t existing=0;
   if(ifnet_find_by_name(bsdName,&existing)){p.unit=unit;unitFound=true;break;}
   ifnet_release(existing);
  }
  if(!unitFound)return false;
  p.family=IFNET_FAMILY_ETHERNET;p.type=IFT_ETHER;p.output=output;p.demux=ether_demux;
  p.add_proto=ether_add_proto;p.del_proto=ether_del_proto;p.check_multi=ether_check_multi;
  p.framer=ether_frameout;p.softc=this;p.ioctl=ioctl;p.detach=detached;
  static const uint8_t broadcast[6]={255,255,255,255,255,255};p.broadcast_addr=broadcast;p.broadcast_len=6;
  if(ifnet_allocate(&p,&interface))return false;
  if(ifnet_set_mtu(interface,1500)||ifnet_set_addrlen(interface,6)||
   ifnet_set_hdrlen(interface,14)||ifnet_set_offload(interface,0)||
   ifnet_set_baudrate(interface,0)||ifnet_set_flags(interface,IFF_BROADCAST|IFF_SIMPLEX,0xffff)){
   ifnet_release(interface);interface=0;return false;
  }
  struct sockaddr_dl link={};link.sdl_len=sizeof(link);link.sdl_family=AF_LINK;
  link.sdl_type=IFT_ETHER;link.sdl_alen=6;bcopy(address,LLADDR(&link),6);
  retain(); /* protects softc through asynchronous ifnet_detach completion */
  if(ifnet_attach(interface,&link)){release();ifnet_release(interface);interface=0;return false;}
  attached=true;quiescing=false;
  /* Real IPv4+ARP plumbing; no assumption of automatic configd/Settings ABI. */
  if(bpf_attach(interface,DLT_EN10MB,14,0,0)||proto_plumb(PF_INET,interface)){quiesce();ifnet_detach(interface);return false;}
  return true;
 }
 void quiesce() {
  IOLockLock(lifecycleLock);IOLockLock(dataLock);
  quiescing=true;bool wasEnabled=enabled;enabled=false;physical=false;flushGated();
  ifnet_t ifp=interface;IOLockUnlock(dataLock);
  if(wasEnabled)backend.disable(context);
  if(ifp){ifnet_set_flags(ifp,0,IFF_RUNNING);dlil_post_msg(ifp,KEV_DL_SUBCLASS,KEV_DL_LINK_OFF,0,0);}
  IOLockUnlock(lifecycleLock);
 }
 void stop() {
  quiesce();IOLockLock(dataLock);ifnet_t ifp=interface;bool active=attached;IOLockUnlock(dataLock);
  if(ifp&&active)ifnet_detach(ifp); /* final callback releases native ref */
 }
 bool receive(const uint8_t *frame,uint32_t bytes) {
  if(!leo_wifi_network_frame_valid(frame,bytes))return false;
  IOLockLock(dataLock);ifnet_t ifp=interface;bool active=enabled&&physical&&!quiescing&&ifp;
  IOLockUnlock(dataLock);if(!active)return false;
  mbuf_t packet=0;if(mbuf_getpacket(MBUF_DONTWAIT,&packet))return false;
  if(mbuf_copyback(packet,0,bytes,frame,MBUF_DONTWAIT)||mbuf_pkthdr_setrcvif(packet,ifp)){
   mbuf_freem(packet);return false;
  }
  mbuf_pkthdr_setlen(packet,bytes);bpf_tap_in(ifp,DLT_EN10MB,packet,0,0);mbuf_pkthdr_setheader(packet,mbuf_data(packet));
  /* Preserve the original Ethernet header before payload for ether_demux,
   * exactly as native IONetworkInterface::inputPacket does. */
  mbuf_adj(packet,14);
  struct ifnet_stat_increment_param stats={};stats.packets_in=1;stats.bytes_in=bytes;
  return ifnet_input(ifp,packet,&stats)==0; /* owns/frees packet on all results */
 }
 void link(bool up) {
  IOLockLock(lifecycleLock);IOLockLock(dataLock);
  if(quiescing||!interface){IOLockUnlock(dataLock);IOLockUnlock(lifecycleLock);return;}
  bool changed=physical!=up;physical=up;if(!up)flushGated();ifnet_t ifp=interface;
  bool effective=enabled&&physical;
  if(effective)pumpGated();IOLockUnlock(dataLock);
  ifnet_set_flags(ifp,effective?IFF_RUNNING:0,IFF_RUNNING);
  if(enabled&&changed)dlil_post_msg(ifp,KEV_DL_SUBCLASS,effective?KEV_DL_LINK_ON:KEV_DL_LINK_OFF,0,0);
  IOLockUnlock(lifecycleLock);
 }
 void txReady(){IOLockLock(dataLock);pumpGated();IOLockUnlock(dataLock);}
 bool copyName(char *out,uint32_t capacity) {
  if(!out||capacity<=strlen(bsdName))return false;
  bcopy(bsdName,out,strlen(bsdName)+1);return true;
 }
 virtual void free() {
  if(dataLock)IOLockFree(dataLock);if(lifecycleLock)IOLockFree(lifecycleLock);OSObject::free();
 }
};
OSDefineMetaClassAndStructors(IOS6LeoWiFiNetwork,OSObject)
extern "C" LeoWiFiNetworkHandle *leo_wifi_network_start(void *provider,
 const LeoWiFiNetworkBackend *ops,void *context) {
 (void)provider;IOS6LeoWiFiNetwork *s=new IOS6LeoWiFiNetwork;if(!s)return 0;
 if(!s->init()||!s->start(ops,context)){s->release();return 0;}return (LeoWiFiNetworkHandle *)s;
}
extern "C" void leo_wifi_network_stop(LeoWiFiNetworkHandle *handle) {
 IOS6LeoWiFiNetwork *s=(IOS6LeoWiFiNetwork *)handle;if(s){s->stop();s->release();}
}
extern "C" bool leo_wifi_network_receive_ethernet(LeoWiFiNetworkHandle *handle,const uint8_t *data,uint32_t bytes) {
 return handle&&((IOS6LeoWiFiNetwork *)handle)->receive(data,bytes);
}
extern "C" void leo_wifi_network_physical_link(LeoWiFiNetworkHandle *handle,bool up) {
 if(handle)((IOS6LeoWiFiNetwork *)handle)->link(up);
}
extern "C" void leo_wifi_network_tx_ready(LeoWiFiNetworkHandle *handle) {
 if(handle)((IOS6LeoWiFiNetwork *)handle)->txReady();
}
extern "C" bool leo_wifi_network_copy_name(LeoWiFiNetworkHandle *handle,char *out,uint32_t capacity) {
 return handle&&((IOS6LeoWiFiNetwork *)handle)->copyName(out,capacity);
}
