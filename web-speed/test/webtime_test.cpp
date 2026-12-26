/* PC test of IOS6LeoWebTime.h: one page load made of frames, then broken frames. */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "IOS6LeoWebTime.h"
static LeoWebState w;static int bad;
#define CHECK(x) do{if(!(x)){printf("line %d: %s\n",__LINE__,#x);bad=1;}}while(0)
static void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static void put32(uint8_t *p,uint32_t v){put16(p,v>>16);put16(p+2,v&0xffff);}
static unsigned make(uint8_t *f,int in,int udp,unsigned port,unsigned far,uint32_t seq,unsigned flags,unsigned data)
{
    memset(f,0,1514);f[12]=8;f[14]=0x45;const unsigned h=udp?8U:20U;put16(f+16,20+h+data);f[23]=udp?17:6;
    put32(f+(in?26:30),0x01020304);put32(f+(in?30:26),0x0a00000f);
    put16(f+34,in?far:port);put16(f+36,in?port:far);if(!udp){put32(f+38,seq);f[46]=0x50;f[47]=(uint8_t)flags;}
    return 34+h+data;
}
static uint64_t ms(unsigned n){return 5000000000ULL+n*1000000ULL;}
static void tcp(unsigned at,int in,unsigned port,unsigned far,uint32_t seq,unsigned flags,unsigned data)
{uint8_t f[1514];unsigned n=make(f,in,0,port,far,seq,flags,data);leoWebFrame(&w,f,n,in,ms(at));}
static void dns(unsigned at,int in,unsigned id)
{uint8_t f[1514];unsigned n=make(f,in,1,5353,53,0,0,30);put16(f+42,id);leoWebFrame(&w,f,n,in,ms(at));}
int main()
{
    tcp(0,0,1000,443,1,2,0);CHECK(!w.running);              /* off: nothing */
    w.on=1;
    dns(0,0,7);dns(1000,0,7);dns(1040,1,7);                 /* asked twice, 1040 ms */
    tcp(1050,0,1000,443,100,2,0);tcp(1100,1,1000,443,900,0x12,0);tcp(1101,0,1000,443,101,0x10,0);
    tcp(1110,0,1000,443,101,0x18,200);                      /* hello */
    tcp(1200,1,1000,443,901,0x18,1400);tcp(1205,1,1000,443,2301,0x18,1000);
    tcp(1405,0,1000,443,301,0x18,100);                      /* 200 ms of our own work */
    tcp(1505,0,1000,443,401,0x18,300);                      /* 100 more before the question */
    tcp(1605,1,1000,443,3301,0x18,1400);
    tcp(1905,1,1000,443,6101,0x18,1400);                    /* hole, 300 ms pause */
    tcp(1955,1,1000,443,4701,0x18,1400);                    /* the missing one: late */
    tcp(2000,0,1000,443,701,0x18,300);                      /* next question on the same connection, 45 ms */
    CHECK(!leoWebOver(&w,ms(4999)));CHECK(leoWebOver(&w,ms(5000)));CHECK(!leoWebOver(&w,ms(9000)));
    const LeoWebSum &s=w.sum;
    CHECK(leoWebMs(s.end-s.begin)==2000);CHECK(s.dnsAsked==1&&s.dnsAgain==1&&s.dnsAnswered==1&&s.dnsMs==1040);
    CHECK(s.conns==1&&s.tlsConns==1&&s.connUp==1&&s.connectMs==50);CHECK(s.tlsPhoneMs==300&&s.tlsPhoneMax==200);CHECK(s.phoneMs==45);
    CHECK(s.serverMs==190&&s.serverMax==100);CHECK(s.holes==1&&s.again==1&&s.gapMax==300);CHECK(s.inFrames==5&&s.outFrames==4);
    leoWebAgain(&w);CHECK(!w.running&&!w.over&&w.conn[0].used);
    tcp(9000,0,1000,443,1001,0x18,300);CHECK(w.running&&!s.conns&&!s.phoneMs);  /* reuse: no connect, the reading pause is not counted */
    srand(1);for(unsigned i=0;i<3000000;i++){               /* broken frames: only that nothing is read outside (exact heap block) */
        const unsigned n=(unsigned)rand()%120;uint8_t *f=(uint8_t *)malloc(n?n:1);for(unsigned k=0;k<n;k++)f[k]=(uint8_t)rand();
        if(n>47){f[12]=8;f[13]=0;f[14]=0x45;f[20]&=0x40;f[21]=0;f[16]=0;f[17]=(uint8_t)(rand()%130);f[23]=rand()&1?6:17;if(rand()&1){f[34]=0;f[35]=53;f[36]=0;f[37]=53;}}
        leoWebFrame(&w,f,n,rand()&1,ms(9000+i));if(!(i%5000))leoWebAgain(&w);free(f);}
    printf(bad?"webtime FAILED\n":"webtime OK\n");return bad;
}
