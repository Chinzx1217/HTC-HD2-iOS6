/* PC test of IOS6LeoCellNet.cpp: the real file, with a small model of the network stack and of the modem side. */
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
typedef int errno_t;typedef uint32_t protocol_family_t;typedef uint32_t u_int32_t;
#define KERNEL 1
#undef ENOPROTOOPT
#undef EOPNOTSUPP
#undef EINVAL
#undef ENOBUFS
#undef EAFNOSUPPORT
enum{PF_INET=2,ENOPROTOOPT=42,EOPNOTSUPP=102,EINVAL=22,ENOBUFS=55,EAFNOSUPPORT=47,IFNET_FAMILY_CELLULAR=15,IFT_CELLULAR=255,IFF_POINTOPOINT=0x10,IFF_RUNNING=0x40,
 IFEF_NOAUTOIPV6LL=0x2000,KEV_DL_SUBCLASS=2,KEV_DL_LINK_OFF=12,KEV_DL_LINK_ON=13,MBUF_DONTWAIT=1};
#define SIOCSIFFLAGS 1UL
#define SIOCSIFMTU 2UL
struct ifreq{int ifr_mtu;};struct sockaddr;struct ifnet_demux_desc;struct net_event_data;
struct Mbuf{unsigned char d[2048];size_t n;struct Ifnet *rcvif;void *header;};typedef Mbuf *mbuf_t;
static int live;
struct ifnet_stat_increment_param{uint32_t packets_in,bytes_in,errors_in;};
struct Ifnet;typedef Ifnet *ifnet_t;
struct ifnet_attach_proto_param{errno_t(*input)(ifnet_t,protocol_family_t,mbuf_t,char *);errno_t(*pre_output)(ifnet_t,protocol_family_t,mbuf_t *,const struct sockaddr *,void *,char *,char *);};
struct ifnet_init_params{const char *name;unsigned unit,family,type;errno_t(*output)(ifnet_t,mbuf_t);errno_t(*demux)(ifnet_t,mbuf_t,char *,protocol_family_t *);
 errno_t(*add_proto)(ifnet_t,protocol_family_t,const ifnet_demux_desc *,u_int32_t);errno_t(*del_proto)(ifnet_t,protocol_family_t);errno_t(*ioctl)(ifnet_t,unsigned long,void *);};
struct Ifnet{ifnet_init_params p;unsigned flags,mtu;ifnet_attach_proto_param proto;unsigned in,out,bad;};
static int made,events,lastEvent,mode,inputs,sent,allocFails,attachFails,mbufFails,queueFull;static unsigned char got[2048],wire[2048];static unsigned gotN,wireN;
static ifnet_t theIf;static errno_t(*plumb)(ifnet_t,protocol_family_t);
struct IOLock{int held;};
static IOLock *IOLockAlloc(){return new IOLock();}
static void IOLockLock(IOLock *l){if(l->held++){printf("lock taken twice\n");exit(1);}}
static void IOLockUnlock(IOLock *l){l->held--;}
#define bzero(p,n) memset(p,0,n)
#define bcopy(a,b,n) memmove(b,a,n)
#define IOLog printf
static int PE_parse_boot_argn(const char *,void *p,int){if(mode<0)return 0;*(int *)p=mode;return 1;}
static size_t mbuf_pkthdr_len(mbuf_t m){return m->n;}
static int mbuf_copydata(mbuf_t m,size_t o,size_t n,void *p){memcpy(p,m->d+o,n);return 0;}
static void mbuf_freem(mbuf_t m){delete m;live--;}
static int mbuf_getpacket(int,mbuf_t *m){if(mbufFails)return 1;*m=new Mbuf();live++;return 0;}
static int mbuf_copyback(mbuf_t m,size_t o,size_t n,const void *p,int){memcpy(m->d+o,p,n);return 0;}
static int mbuf_pkthdr_setrcvif(mbuf_t m,ifnet_t i){m->rcvif=i;return 0;}
static void mbuf_pkthdr_setlen(mbuf_t m,size_t n){m->n=n;}
static void mbuf_pkthdr_setheader(mbuf_t m,void *h){m->header=h;}
static void *mbuf_data(mbuf_t m){return m->d;}
static int ifnet_stat_increment_out(ifnet_t i,u_int32_t p,u_int32_t,u_int32_t e){i->out+=p;i->bad+=e;return 0;}
static int ifnet_stat_increment(ifnet_t i,const ifnet_stat_increment_param *s){i->bad+=s->errors_in;return 0;}
static int ifnet_set_mtu(ifnet_t i,u_int32_t m){i->mtu=m;return 0;}
static int ifnet_set_hdrlen(ifnet_t,int){return 0;}static int ifnet_set_addrlen(ifnet_t,int){return 0;}static int ifnet_set_offload(ifnet_t,int){return 0;}
static int ifnet_set_eflags(ifnet_t,unsigned,unsigned){return 0;}
static int ifnet_set_flags(ifnet_t i,unsigned f,unsigned m){i->flags=(i->flags&~m)|(f&m);return 0;}
static int ifnet_allocate(const ifnet_init_params *p,ifnet_t *i){if(allocFails)return 1;*i=new Ifnet();(*i)->p=*p;return 0;}
static int ifnet_attach(ifnet_t i,const void *){if(attachFails)return 1;made++;theIf=i;return 0;}
static void ifnet_release(ifnet_t i){delete i;}
static int ifnet_attach_protocol(ifnet_t i,protocol_family_t f,const ifnet_attach_proto_param *p){if(i->p.add_proto(i,f,0,0))return 1;i->proto=*p;return 0;}
static int proto_register_plumber(int,int,errno_t(*f)(ifnet_t,protocol_family_t),void *){if(plumb)return 1;plumb=f;return 0;}
static int proto_input(protocol_family_t f,mbuf_t m){if(f!=PF_INET)return 1;inputs++;gotN=(unsigned)m->n;memcpy(got,m->d,m->n);mbuf_freem(m);return 0;}
static int ifnet_input(ifnet_t i,mbuf_t m,const ifnet_stat_increment_param *s)
{
 protocol_family_t f=0;if(m->rcvif!=i||m->header!=m->d){printf("bad mbuf\n");exit(1);}
 i->in+=s->packets_in;i->p.demux(i,m,(char *)m->header,&f);return i->proto.input(i,f,m,(char *)m->header);
}
extern "C"{void dlil_post_msg(ifnet_t,uint32_t,uint32_t c,struct net_event_data *,uint32_t){events++;lastEvent=(int)c;}void ios6leo_cell_net_start(void);}
#include "../../leo_cell_abi.h"
static struct leo_cell_net modem;static int attached;
extern "C" int ios6leo_cell_attach(const struct leo_cell_net *n){if(attached)return -1;modem=*n;attached++;return 0;}
extern "C" int ios6leo_cell_output(const unsigned char *p,unsigned n){if(queueFull)return 1;sent++;wireN=n;memcpy(wire,p,n);return 0;}
#include "body.inc"
static int fails;
#define OK(x) do{if(!(x)){printf("FAILED line %d: %s\n",__LINE__,#x);fails++;}}while(0)
static mbuf_t packet(unsigned total,const unsigned char *s,const unsigned char *d,unsigned proto)
{
 mbuf_t m=new Mbuf();live++;m->n=total;m->d[0]=0x45;m->d[2]=(unsigned char)(total>>8);m->d[3]=(unsigned char)total;m->d[9]=(unsigned char)proto;memcpy(m->d+12,s,4);memcpy(m->d+16,d,4);
 for(unsigned i=20;i<total;i++)m->d[i]=(unsigned char)i;
 return m;
}
int main()
{
 const unsigned char own[4]={10,1,2,3},own2[4]={10,1,2,9},wifi[4]={192,168,1,5},far_[4]={8,8,4,4},group[4]={224,0,0,251},all[4]={255,255,255,255};
 for(int m=-1;m<2;m++){mode=m;ios6leo_cell_net_start();OK(!attached&&!cellNetLock);}
 mode=2;ios6leo_cell_net_start();ios6leo_cell_net_start();OK(attached==1&&!made);
 struct leo_cell_link l={};
 modem.link(0,&l);OK(!made&&!events);                                       /* down before anything was up */
 l.up=1;l.mtu=1500;memcpy(l.ip,own,4);
 allocFails=1;modem.link(0,&l);OK(!made);allocFails=0;attachFails=1;modem.link(0,&l);OK(!made);attachFails=0;
 mbuf_t early=packet(60,far_,own,17);modem.input(0,early->d,60);OK(!inputs);mbuf_freem(early);
 modem.link(0,&l);OK(made==1&&events==1&&lastEvent==KEV_DL_LINK_ON);
 OK(!strcmp(theIf->p.name,"pdp_ip")&&theIf->p.family==15&&theIf->p.type==255&&theIf->flags==(IFF_POINTOPOINT|IFF_RUNNING));
 OK(!plumb(theIf,PF_INET)&&plumb(theIf,30));
 OK(theIf->proto.pre_output(theIf,PF_INET,0,0,0,0,0)==0&&theIf->proto.pre_output(theIf,30,0,0,0,0,0));
 /* out */
 OK(!theIf->p.output(theIf,packet(1500,own,far_,6))&&sent==1&&wireN==1500&&wire[1499]==(unsigned char)1499&&theIf->out==1);
 theIf->p.output(theIf,packet(60,wifi,far_,6));theIf->p.output(theIf,packet(60,own,group,17));theIf->p.output(theIf,packet(60,own,all,17));OK(sent==1&&theIf->bad==3);
 theIf->p.output(theIf,packet(1501,own,far_,6));OK(sent==1);
 mbuf_t v6=packet(60,own,far_,6);v6->d[0]=0x60;theIf->p.output(theIf,v6);OK(sent==1);
 queueFull=1;OK(theIf->p.output(theIf,packet(60,own,far_,6))==ENOBUFS);queueFull=0;
 /* in */
 mbuf_t m=packet(1500,far_,own,17);modem.input(0,m->d,1500);OK(inputs==1&&gotN==1500&&!memcmp(got,m->d,1500));mbuf_freem(m);
 const struct{unsigned char flags;bool may;}tcp[]={{0x02,false},{0x12,true},{0x10,true},{0x04,true},{0xc2,false},{0x18,true}};
 for(auto &t:tcp){int b=inputs;m=packet(40,far_,own,6);m->d[33]=t.flags;modem.input(0,m->d,40);OK((inputs>b)==t.may);mbuf_freem(m);}
 {int b=inputs;m=packet(40,far_,own,6);m->d[7]=1;modem.input(0,m->d,40);m->d[7]=2;modem.input(0,m->d,40);OK(inputs==b+1);mbuf_freem(m);}
 {int b=inputs;m=packet(39,far_,own,6);modem.input(0,m->d,39);m->d[2]=9;modem.input(0,m->d,39);modem.input(0,m->d,19);mbuf_freem(m);
  m=packet(60,far_,wifi,17);modem.input(0,m->d,60);mbuf_freem(m);m=packet(60,group,own,17);modem.input(0,m->d,60);mbufFails=1;memcpy(m->d+12,far_,4);modem.input(0,m->d,60);mbufFails=0;mbuf_freem(m);OK(inputs==b);}
 /* mtu */
 struct ifreq r={1400};OK(!theIf->p.ioctl(theIf,SIOCSIFMTU,&r)&&theIf->mtu==1400);r.ifr_mtu=1501;OK(theIf->p.ioctl(theIf,SIOCSIFMTU,&r)==EINVAL);
 OK(theIf->p.ioctl(theIf,99,0)==EOPNOTSUPP&&!theIf->p.ioctl(theIf,SIOCSIFFLAGS,0));
 /* gone and back with another address */
 struct leo_cell_link d={};modem.link(0,&d);OK(!(theIf->flags&IFF_RUNNING)&&lastEvent==KEV_DL_LINK_OFF);
 int s=sent,b=inputs;theIf->p.output(theIf,packet(60,own,far_,6));m=packet(60,far_,own,17);modem.input(0,m->d,60);mbuf_freem(m);OK(sent==s&&inputs==b);
 memcpy(l.ip,own2,4);l.mtu=100;modem.link(0,&l);OK(made==1&&theIf->mtu==1400&&(theIf->flags&IFF_RUNNING));
 theIf->p.output(theIf,packet(60,own,far_,6));OK(sent==s);theIf->p.output(theIf,packet(60,own2,far_,6));OK(sent==s+1);
 OK(live==0);
 printf(fails?"FAILED\n":"PASSED\n");return fails!=0;
}
