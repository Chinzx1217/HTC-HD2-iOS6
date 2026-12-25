/* Which packets may pass pdp_ip0. No kernel headers: test_kernel.cpp runs this on the PC. Own code. */
#ifndef LEO_CELL_RULES_H
#define LEO_CELL_RULES_H

/* A whole IPv4 packet in p: header length and total length fit into bytes */
static inline bool leo_cell_ip_ok(const unsigned char *p,unsigned bytes)
{
 if(bytes<20U||p[0]>>4!=4)return false;
 const unsigned head=(p[0]&15U)*4U,total=(unsigned)p[2]<<8|p[3];
 return head>=20U&&total>=head&&total<=bytes;
}
/* Out: only from the address the network gave us (a program may still use the one of Wi-Fi), never to a group or to everybody. */
static inline bool leo_cell_may_out(const unsigned char *p,unsigned bytes,const unsigned char own[4])
{
 if(!leo_cell_ip_ok(p,bytes))return false;
 for(unsigned i=0;i<4U;i++)if(p[12U+i]!=own[i])return false;
 return p[16]<224U&&p[16]!=127U&&p[16]!=0U;
}
/* In: only to our address. Nobody out there opens a connection to this old system: a TCP packet with SYN and without ACK is dropped. */
static inline bool leo_cell_may_in(const unsigned char *p,unsigned bytes,const unsigned char own[4])
{
 if(!leo_cell_ip_ok(p,bytes))return false;
 for(unsigned i=0;i<4U;i++)if(p[16U+i]!=own[i])return false;
 if(p[12]>=224U||p[12]==127U)return false;
 const unsigned head=(p[0]&15U)*4U,part=((unsigned)p[6]<<8|p[7])&0x1fffU,total=(unsigned)p[2]<<8|p[3];
 if(p[9]!=6U)return true;
 if(part)return part!=1U;                         /* a second part that would lie over the flags */
 return total>=head+20U&&(p[head+13U]&0x12U)!=0x02U;
}
#endif
