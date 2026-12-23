#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <iostream>
#include <cerrno>
#include <vector>
#include <string>
#include <functional>
#include <pthread.h>
typedef int errno_t;typedef unsigned protocol_family_t;typedef unsigned ifnet_family_t;
inline std::string fail;inline int fail_after=0;
inline bool fault(const char*n){if(fail!=n)return false;if(fail_after>0){--fail_after;return false;}fail="";return true;}
inline int objects=0,locks=0,interfaces=0,attachments=0,detaches=0,linkOn=0,linkOff=0;
class OSObject{int refs=1;public:OSObject(){++objects;}virtual~OSObject(){--objects;}
 virtual bool init(){return !fault("init");}virtual void free(){};void retain(){++refs;}
 void release(){assert(refs>0);if(!--refs){free();delete this;}}};
#define OSDeclareDefaultStructors(C) public:C(){} virtual~C(){} private:
#define OSDefineMetaClassAndStructors(C,B)
struct IOLock{pthread_mutex_t m;};
inline IOLock*IOLockAlloc(){if(fault("lock"))return nullptr;++locks;auto*l=new IOLock;pthread_mutexattr_t a;pthread_mutexattr_init(&a);pthread_mutexattr_settype(&a,PTHREAD_MUTEX_ERRORCHECK);pthread_mutex_init(&l->m,&a);pthread_mutexattr_destroy(&a);return l;}
inline void IOLockLock(IOLock*l){assert(l&&pthread_mutex_lock(&l->m)==0);}
inline void IOLockUnlock(IOLock*l){assert(!pthread_mutex_unlock(&l->m));}
inline void IOLockFree(IOLock*l){assert(!pthread_mutex_destroy(&l->m));delete l;--locks;}
#define IFNAMSIZ 16
#define IFNET_FAMILY_ETHERNET 1
#define IFT_ETHER 6
#define AF_LINK 18
#define PF_INET 2
#define MBUF_DONTWAIT 0
#define IFF_UP 1
#define IFF_BROADCAST 2
#define IFF_RUNNING 4
#define IFF_PROMISC 8
#define IFF_ALLMULTI 16
#define IFF_SIMPLEX 32
#define SIOCSIFADDR 1
#define SIOCSIFFLAGS 2
#define SIOCSIFMTU 3
#define SIOCGIFMEDIA32 4
#define SIOCGIFMEDIA64 5
#define IFM_ETHER 32
#define IFM_AUTO 1
#define IFM_AVALID 1
#define IFM_ACTIVE 2
#define KEV_DL_SUBCLASS 2
#define KEV_DL_LINK_ON 10
#define KEV_DL_LINK_OFF 11
struct ifreq{int ifr_mtu;};struct ifmediareq{int ifm_current,ifm_active,ifm_status,ifm_count;};
struct sockaddr_dl{uint8_t sdl_len,sdl_family,sdl_type,sdl_alen;char sdl_data[14];};
#define LLADDR(s) ((s)->sdl_data)
struct Ifnet;typedef Ifnet*ifnet_t;
struct Packet{std::vector<std::vector<uint8_t>>chunks;size_t declared=0,offset=0;void*header=nullptr;ifnet_t receiveIf=nullptr;bool freed=false;};
typedef Packet*mbuf_t;inline std::vector<Packet*>packets;
inline Packet*packet(std::vector<std::vector<uint8_t>>d,size_t declared=0){
 auto*p=new Packet;p->chunks=d;for(auto&x:d)p->declared+=x.size();if(declared)p->declared=declared;packets.push_back(p);return p;}
inline void mbuf_freem(Packet*p){assert(p&&!p->freed);p->freed=true;}
inline size_t mbuf_pkthdr_len(Packet*p){assert(!p->freed);return p->declared;}
inline int mbuf_copydata(Packet*p,size_t off,size_t n,void*dst){
 assert(!p->freed);std::vector<uint8_t>b;for(auto&x:p->chunks)b.insert(b.end(),x.begin(),x.end());
 if(off+p->offset+n>b.size())return EINVAL;memcpy(dst,b.data()+off+p->offset,n);return 0;}
inline int mbuf_copyback(Packet*p,size_t off,size_t n,const void*src,int){
 assert(!p->freed);if(fault("copyback")||off)return ENOBUFS;p->chunks={{(const uint8_t*)src,(const uint8_t*)src+n}};p->declared=n;return 0;}
inline int mbuf_getpacket(int,Packet**out){if(fault("packet"))return ENOBUFS;*out=packet({{}});return 0;}
inline int mbuf_pkthdr_setrcvif(Packet*p,ifnet_t i){if(fault("rcvif"))return EINVAL;p->receiveIf=i;return 0;}
inline void mbuf_pkthdr_setlen(Packet*p,size_t n){p->declared=n;}
inline void*mbuf_data(Packet*p){return p->chunks[0].data()+p->offset;}
inline void mbuf_pkthdr_setheader(Packet*p,void*h){p->header=h;}
inline void mbuf_adj(Packet*p,int n){assert(n>=0&&(size_t)n<=p->declared);p->offset+=n;p->declared-=n;}
struct ifnet_init_params{
 const void*uniqueid;uint32_t uniqueid_len;const char*name;uint32_t unit;unsigned family,type;
 errno_t(*output)(ifnet_t,mbuf_t);int(*demux)();int(*add_proto)();int(*del_proto)();int(*check_multi)();int(*framer)();
 void*softc;errno_t(*ioctl)(ifnet_t,unsigned long,void*);void(*detach)(ifnet_t);
 const void*broadcast_addr;uint32_t broadcast_len;
};
struct Ifnet{ifnet_init_params p{};unsigned flags=0,mtu=0,addrlen=0,hdrlen=0;bool attached=false,reserved=false,bpf=false;int refs=1;
 uint64_t outPackets=0,outBytes=0,outErrors=0;uint8_t mac[6]={0};std::string name;};
inline Ifnet reservedIf;inline bool occupiedEn0=false,deferDetach=false;inline ifnet_t pendingDetach=nullptr,lastIf=nullptr;
inline void*ifnet_softc(ifnet_t i){return i->p.softc;}
inline int ifnet_find_by_name(const char*n,ifnet_t*out){if(occupiedEn0&&!strcmp(n,"en0")){reservedIf.reserved=true;++reservedIf.refs;*out=&reservedIf;return 0;}return ENXIO;}
inline int ifnet_allocate(const ifnet_init_params*p,ifnet_t*out){
 if(fault("allocate"))return ENOMEM;auto*i=new Ifnet;i->p=*p;i->name=std::string(p->name)+std::to_string(p->unit);
 assert(p->family==IFNET_FAMILY_ETHERNET&&p->type==IFT_ETHER&&p->uniqueid_len==6);
 *out=i;lastIf=i;++interfaces;return 0;}
inline int ifnet_release(ifnet_t i){assert(i&&i->refs>0);if(!--i->refs){assert(!i->reserved);if(lastIf==i)lastIf=nullptr;delete i;--interfaces;}return 0;}
inline int ifnet_set_mtu(ifnet_t i,uint32_t n){if(fault("mtu"))return EINVAL;i->mtu=n;return 0;}
inline int ifnet_set_addrlen(ifnet_t i,uint8_t n){if(fault("addrlen"))return EINVAL;i->addrlen=n;return 0;}
inline int ifnet_set_hdrlen(ifnet_t i,uint8_t n){if(fault("hdrlen"))return EINVAL;i->hdrlen=n;return 0;}
inline int ifnet_set_offload(ifnet_t,unsigned){return fault("offload")?EINVAL:0;}
inline int ifnet_set_baudrate(ifnet_t,uint64_t speed){assert(!speed);return fault("baudrate")?EINVAL:0;}
inline int ifnet_set_flags(ifnet_t i,uint16_t f,uint16_t mask){if(fault("flags"))return EINVAL;i->flags=(i->flags&~mask)|(f&mask);return 0;}
inline uint16_t ifnet_flags(ifnet_t i){return i->flags;}
inline int ifnet_attach(ifnet_t i,const sockaddr_dl*s){
 if(fault("attach"))return EINVAL;assert(s->sdl_family==AF_LINK&&s->sdl_type==IFT_ETHER&&s->sdl_alen==6);
 memcpy(i->mac,s->sdl_data,6);i->attached=true;++attachments;return 0;}
inline int ifnet_detach(ifnet_t i){assert(i->attached);i->attached=false;i->bpf=false;++detaches;if(deferDetach)pendingDetach=i;else i->p.detach(i);return 0;}
inline void completeDetach(){assert(pendingDetach);auto*i=pendingDetach;pendingDetach=nullptr;i->p.detach(i);}
inline int ether_demux(){return 0;}inline int ether_add_proto(){return 0;}inline int ether_del_proto(){return 0;}
inline int ether_check_multi(){return 0;}inline int ether_frameout(){return 0;}
inline int proto_plumb(unsigned family,ifnet_t i){assert(family==PF_INET&&i->attached);return fault("plumb")?EIO:0;}
struct net_event_data {};
extern "C" inline void dlil_post_msg(ifnet_t,unsigned subclass,unsigned event,net_event_data*,uint32_t){
 assert(subclass==KEV_DL_SUBCLASS);if(event==KEV_DL_LINK_ON)++linkOn;else{assert(event==KEV_DL_LINK_OFF);++linkOff;}}
static const unsigned DLT_EN10MB=1;
inline int bpfInputs=0,bpfOutputs=0;
inline int bpf_attach(ifnet_t i,unsigned dlt,unsigned hdr,void*,void*){assert(dlt==DLT_EN10MB&&hdr==14);if(fault("bpf"))return EIO;i->bpf=true;return 0;}
inline void bpf_tap_in(ifnet_t i,unsigned dlt,Packet*p,void*,size_t){assert(i->bpf&&dlt==DLT_EN10MB&&p->offset==0);++bpfInputs;}
inline void bpf_tap_out(ifnet_t i,unsigned dlt,Packet*p,void*,size_t){assert(i->bpf&&dlt==DLT_EN10MB&&!p->freed);++bpfOutputs;}
struct ifnet_stat_increment_param{uint32_t packets_in,bytes_in,errors_in,packets_out,bytes_out,errors_out,collisions,dropped;};
inline int ifnet_stat_increment_out(ifnet_t i,unsigned packets,unsigned bytes,unsigned errors){
 i->outPackets+=packets;i->outBytes+=bytes;i->outErrors+=errors;return 0;}
inline std::vector<std::vector<uint8_t>>received;inline std::function<void(ifnet_t)> input_hook;
inline int ifnet_input(ifnet_t i,Packet*p,const ifnet_stat_increment_param*s){
 assert(p->header==p->chunks[0].data()&&p->offset==14&&p->receiveIf==i);
 assert(p->declared+14==s->bytes_in&&s->packets_in==1);
 received.push_back(p->chunks[0]);if(input_hook)input_hook(i);
 bool error=fault("input");mbuf_freem(p);return error?EIO:0;}
