/* pdp_ip0: the mobile connection as a network interface. Plain IPv4 packets come from and go to the modem side (leo_cell_abi.h).
 *
 * Point to point, no ARP, no broadcast, no multicast, no IPv6. It is made at the first connection, not before, and then stays; without
 * a connection it is not RUNNING and takes nothing. Address, route and DNS are set by the program leo-cell.
 * Without boot argument leo_cell=2 ios6leo_cell_attach() refuses, and nothing at all is made.
 * Uses only the BSD network stack built into this kernel, like IOS6LeoWiFiNetwork.cpp. Addresses are never printed. */
#include <IOKit/IOLib.h>
extern "C" {
#include <sys/errno.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <sys/kpi_mbuf.h>
#include <sys/kern_event.h>
#include <net/if.h>
#include <net/if_types.h>
#include <net/kpi_interface.h>
#include <net/kpi_protocol.h>
/* Exact in-tree dlil.h declaration; avoid its private classq header tree. */
struct net_event_data;
void dlil_post_msg(ifnet_t,uint32_t,uint32_t,struct net_event_data *,uint32_t);
extern void ios6leo_cell_net_start(void);
}
#include "leo_cell_abi.h"
#include "leo_cell_rules.h"

static IOLock *cellNetLock;                       /* the four below */
static ifnet_t cellNetIf;
static bool cellNetUp;
static unsigned char cellNetOwn[4];
static unsigned char cellNetOut[LEO_CELL_MTU];

static errno_t cellnet_output(ifnet_t ifp,mbuf_t packet)
{
 const size_t bytes=mbuf_pkthdr_len(packet);
 int r=-1;
 IOLockLock(cellNetLock);
 if(cellNetUp&&bytes<=sizeof(cellNetOut)&&!mbuf_copydata(packet,0,bytes,cellNetOut)&&leo_cell_may_out(cellNetOut,(unsigned)bytes,cellNetOwn))
  r=ios6leo_cell_output(cellNetOut,(unsigned)bytes);
 IOLockUnlock(cellNetLock);
 mbuf_freem(packet);
 (void)ifnet_stat_increment_out(ifp,r?0U:1U,r?0U:(u_int32_t)bytes,r?1U:0U);
 return r==1?ENOBUFS:0;                           /* the packet is gone in every case */
}
static errno_t cellnet_demux(ifnet_t,mbuf_t,char *,protocol_family_t *protocol)
{
 *protocol=PF_INET;return 0;
}
static errno_t cellnet_add_proto(ifnet_t,protocol_family_t protocol,const struct ifnet_demux_desc *,u_int32_t)
{
 return protocol==PF_INET?0:ENOPROTOOPT;
}
static errno_t cellnet_del_proto(ifnet_t,protocol_family_t){return 0;}
static errno_t cellnet_ioctl(ifnet_t ifp,unsigned long command,void *data)
{
 if(command==SIOCSIFFLAGS)return 0;               /* ifioctl() has done it */
 if(command==SIOCSIFMTU&&data){
  const int mtu=((struct ifreq *)data)->ifr_mtu;
  return mtu>=576&&mtu<=(int)LEO_CELL_MTU?ifnet_set_mtu(ifp,(u_int32_t)mtu):EINVAL;
 }
 return EOPNOTSUPP;
}
static errno_t cellnet_proto_input(ifnet_t,protocol_family_t protocol,mbuf_t packet,char *)
{
 if(proto_input(protocol,packet))mbuf_freem(packet);
 return 0;
}
static errno_t cellnet_pre_output(ifnet_t,protocol_family_t protocol,mbuf_t *,const struct sockaddr *,void *,char *,char *)
{
 return protocol==PF_INET?0:EAFNOSUPPORT;
}
static errno_t cellnet_plumb(ifnet_t ifp,protocol_family_t protocol)
{
 struct ifnet_attach_proto_param p;bzero(&p,sizeof(p));
 p.input=cellnet_proto_input;p.pre_output=cellnet_pre_output;
 return ifnet_attach_protocol(ifp,protocol,&p);
}
static ifnet_t cellnet_make(void)
{
 static bool plumber;
 ifnet_t ifp=0;
 if(!plumber&&proto_register_plumber(PF_INET,IFNET_FAMILY_CELLULAR,cellnet_plumb,0))return 0;
 plumber=true;
 struct ifnet_init_params p;bzero(&p,sizeof(p));
 p.name="pdp_ip";p.unit=0;p.family=IFNET_FAMILY_CELLULAR;p.type=IFT_CELLULAR;
 p.output=cellnet_output;p.demux=cellnet_demux;p.add_proto=cellnet_add_proto;p.del_proto=cellnet_del_proto;p.ioctl=cellnet_ioctl;
 if(ifnet_allocate(&p,&ifp))return 0;
 if(ifnet_set_mtu(ifp,LEO_CELL_MTU)||ifnet_set_hdrlen(ifp,0)||ifnet_set_addrlen(ifp,0)||ifnet_set_offload(ifp,0)||
  ifnet_set_flags(ifp,IFF_POINTOPOINT,0xffff)||ifnet_set_eflags(ifp,IFEF_NOAUTOIPV6LL,IFEF_NOAUTOIPV6LL)||ifnet_attach(ifp,0)){
  ifnet_release(ifp);return 0;
 }
 return ifp;
}
/* Both only from the one thread of the modem side */
static void cellnet_link(void *,const struct leo_cell_link *link)
{
 if(link->up&&!cellNetIf){
  ifnet_t made=cellnet_make();
  if(!made){IOLog("leo-cell: no interface\n");return;}
  IOLockLock(cellNetLock);cellNetIf=made;IOLockUnlock(cellNetLock);
 }
 if(!cellNetIf)return;
 const bool up=link->up!=0;
 if(up&&link->mtu>=576U&&link->mtu<=(unsigned)LEO_CELL_MTU)(void)ifnet_set_mtu(cellNetIf,link->mtu);
 IOLockLock(cellNetLock);
 cellNetUp=up;
 if(up)bcopy(link->ip,cellNetOwn,4);else bzero(cellNetOwn,4);
 IOLockUnlock(cellNetLock);
 (void)ifnet_set_flags(cellNetIf,up?IFF_RUNNING:0,IFF_RUNNING);
 dlil_post_msg(cellNetIf,KEV_DL_SUBCLASS,up?KEV_DL_LINK_ON:KEV_DL_LINK_OFF,0,0);
}
static void cellnet_input(void *,const unsigned char *ip,unsigned int bytes)
{
 if(!cellNetIf||!cellNetUp||bytes>(unsigned)LEO_CELL_MTU)return;
 mbuf_t packet=0;
 struct ifnet_stat_increment_param s;bzero(&s,sizeof(s));
 if(leo_cell_may_in(ip,bytes,cellNetOwn)&&!mbuf_getpacket(MBUF_DONTWAIT,&packet)&&!mbuf_copyback(packet,0,bytes,ip,MBUF_DONTWAIT)&&
  !mbuf_pkthdr_setrcvif(packet,cellNetIf)){
  mbuf_pkthdr_setlen(packet,bytes);
  mbuf_pkthdr_setheader(packet,mbuf_data(packet));
  s.packets_in=1;s.bytes_in=bytes;
  (void)ifnet_input(cellNetIf,packet,&s);         /* the packet is gone in every case */
  return;
 }
 if(packet)mbuf_freem(packet);
 s.errors_in=1;(void)ifnet_stat_increment(cellNetIf,&s);
}
extern "C" void ios6leo_cell_net_start(void)
{
 int mode=0;
 if(cellNetLock||!PE_parse_boot_argn("leo_cell",&mode,sizeof(mode))||mode!=2||!(cellNetLock=IOLockAlloc()))return;
 struct leo_cell_net net={0,cellnet_link,cellnet_input};
 if(ios6leo_cell_attach(&net)){IOLog("leo-cell: the interface is not wanted\n");return;}
}
