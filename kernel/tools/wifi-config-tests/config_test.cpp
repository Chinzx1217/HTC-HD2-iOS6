#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <array>
#include <map>
#include <string>
#include <vector>
#include "leo_wifi_config.h"
typedef std::array<uint8_t,512> Sector;
static const uint8_t NAME[11]={'H','D','2','W','I','F','I',' ','C','F','G'};
static const char *OPEN="SSID_HEX=48004432\nSECURITY=OPEN\n";
static const char *PMK="000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";
static unsigned cases=0;
static bool zero(const void *p,size_t n){const uint8_t *b=(const uint8_t *)p;while(n--)if(*b++)return false;return true;}
static void put16(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static void big32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[3-i]=(uint8_t)(v>>(i*8));}
struct Disk {
 std::map<uint64_t,Sector> sectors;
 uint64_t count,fail;unsigned calls;uint32_t total,spf,reserved;unsigned spc,nf;
 Disk():count(0),fail(UINT64_MAX),calls(0),total(66762),spf(600),reserved(32),spc(1),nf(2){
  count=2048+total;Sector &m=sectors[0];m[510]=0x55;m[511]=0xaa;m[450]=0x0c;put32(&m[454],2048);put32(&m[458],total);
  Sector &b=sectors[2048];put16(&b[11],512);b[13]=(uint8_t)spc;put16(&b[14],(uint16_t)reserved);b[16]=(uint8_t)nf;
  put32(&b[28],2048);put32(&b[32],total);put32(&b[36],spf);put32(&b[44],2);b[510]=0x55;b[511]=0xaa;
  fat(2,0x0fffffff);fat(3,0x0fffffff);
 }
 uint64_t data()const{return 2048+reserved+nf*spf;}
 uint64_t lba(uint32_t c)const{return data()+(c-2)*spc;}
 void fat(unsigned c,uint32_t next,int copy=-1){
  for(unsigned i=0;i<nf;i++)if(copy<0||i==(unsigned)copy)put32(&sectors[2048+reserved+i*spf+c/128][(c%128)*4],next);
 }
 void entry(uint32_t dir,unsigned index,const uint8_t name[11],uint32_t first,uint32_t size,uint8_t attr=0x20){
  uint8_t *p=&sectors[lba(dir)+index/16][(index%16)*32];memcpy(p,name,11);p[11]=attr;put16(p+20,(uint16_t)(first>>16));put16(p+26,(uint16_t)first);put32(p+28,size);
 }
 void text(const std::string &t,uint32_t first=3,unsigned index=0){
  entry(2,index,NAME,first,(uint32_t)t.size());size_t n=t.size();if(n>512)n=512;memcpy(&sectors[lba(first)][0],t.data(),n);
 }
 static int read(void *v,uint64_t lba,uint8_t out[512]){
  Disk *d=(Disk *)v;d->calls++;assert(lba<d->count);if(lba==d->fail)return -77;
  std::map<uint64_t,Sector>::const_iterator it=d->sectors.find(lba);if(it==d->sectors.end())memset(out,0,512);else memcpy(out,it->second.data(),512);return 0;
 }
 fl32_io io(){return fl32_io{this,read,count};}
};
static fl32_limits limits(){return fl32_limits{4096,128,0};}
static int readfile(Disk &d,uint8_t *out,uint32_t cap,uint32_t *n,fl32_work *w=0,const fl32_limits *l=0){
 fl32_work local={};fl32_io io=d.io();fl32_limits lim=limits();if(!w)w=&local;if(l)lim=*l;
 return fl32_read_root_file(&io,&lim,w,NAME,out,cap,n);
}
static void file_error(Disk &d,int want){
 uint8_t out[1024];memset(out,0xa5,sizeof(out));uint32_t n=123;int r=readfile(d,out,1024,&n);
 assert(r==want);assert(n==0&&zero(out,sizeof(out)));cases++;
}
static void parser_error(const std::string &t){
 leo_wifi_config c;memset(&c,0xa5,sizeof(c));assert(leo_wifi_config_parse((const uint8_t *)t.data(),(uint32_t)t.size(),&c)==LEO_WIFI_CONFIG_INVALID);
 assert(zero(&c,sizeof(c)));cases++;
}
static void parser_tests(){
 leo_wifi_config c;assert(leo_wifi_config_parse((const uint8_t *)OPEN,(uint32_t)strlen(OPEN),&c)==LEO_WIFI_CONFIG_OK);
 assert(c.ssid_length==4&&c.ssid[0]=='H'&&c.ssid[1]==0&&c.ssid[2]=='D'&&c.security==LEO_WIFI_SECURITY_OPEN&&zero(c.pmk,32));cases++;
 std::string wpa=std::string("SECURITY=WPA2_PSK\r\nPMK_HEX=")+PMK+"\r\nSSID_HEX=486432";
 assert(leo_wifi_config_parse((const uint8_t *)wpa.data(),(uint32_t)wpa.size(),&c)==LEO_WIFI_CONFIG_OK);
 assert(c.security==LEO_WIFI_SECURITY_WPA2_PSK&&c.ssid_length==3&&c.pmk[0]==0&&c.pmk[31]==31);cases++;
 assert(leo_wifi_config_parse(0,0,&c)==LEO_WIFI_CONFIG_NONE&&zero(&c,sizeof(c)));cases++;
 std::string blank="\r\n\n";assert(leo_wifi_config_parse((const uint8_t *)blank.data(),(uint32_t)blank.size(),&c)==LEO_WIFI_CONFIG_NONE);cases++;
 std::vector<std::string> invalid={"SSID_HEX=48\n","SECURITY=OPEN\n","SSID_HEX=\nSECURITY=OPEN\n","SSID_HEX=4\nSECURITY=OPEN\n","SSID_HEX=4g\nSECURITY=OPEN\n","SSID_HEX=48\nSECURITY=WPA\n","SSID_HEX=48\nSECURITY=WPA2_PSK\n","SSID_HEX=48\nSECURITY=OPEN\nPMK_HEX="+std::string(PMK)+"\n","SSID_HEX=48\nSECURITY=OPEN\nSSID_HEX=49\n","SSID_HEX=48\nSECURITY=OPEN\nSECURITY=OPEN\n","SSID_HEX=48\nSECURITY=WPA2_PSK\nPMK_HEX="+std::string(PMK)+"\nPMK_HEX="+std::string(PMK)+"\n","SSID_HEX=48\nSECURITY=OPEN\nOTHER=x\n","SSID_HEX="+std::string(66,'0')+"\nSECURITY=OPEN\n","SSID_HEX=48\nSECURITY=WPA2_PSK\nPMK_HEX=00\n","SSID_HEX=48\nSECURITY=OPEN\rSECURITY=OPEN"," SSID_HEX=48\nSECURITY=OPEN\n","SSID_HEX=48\nSECURITY=OPEN \n"};
 for(size_t i=0;i<invalid.size();i++)parser_error(invalid[i]);
 std::string nul=OPEN;nul.insert(4,1,'\0');parser_error(nul);
 std::string ascii=OPEN;ascii.push_back((char)255);parser_error(ascii);
 std::string maxssid="SSID_HEX="+std::string(64,'A')+"\nSECURITY=OPEN";assert(leo_wifi_config_parse((const uint8_t *)maxssid.data(),(uint32_t)maxssid.size(),&c)==LEO_WIFI_CONFIG_OK&&c.ssid_length==32&&c.ssid[31]==0xaa);cases++;
 std::string exact=OPEN;exact.resize(1024,'\n');assert(leo_wifi_config_parse((const uint8_t *)exact.data(),1024,&c)==LEO_WIFI_CONFIG_OK);cases++;
 exact.push_back('\n');parser_error(exact);
 assert(leo_wifi_config_parse(0,1,&c)==LEO_WIFI_CONFIG_INVALID&&zero(&c,sizeof(c)));cases++;
 assert(leo_wifi_config_parse((const uint8_t *)OPEN,1,0)==LEO_WIFI_CONFIG_INVALID);cases++;
 // Random byte input exercises actual bounded parser; output cannot survive failure.
 uint32_t rng=0x12345678;for(unsigned n=0;n<12000;n++){
  uint8_t b[1030];rng=rng*1664525U+1013904223U;unsigned len=rng%1031;
  for(unsigned j=0;j<len;j++){rng=rng*1664525U+1013904223U;b[j]=(uint8_t)(rng>>24);}
  memset(&c,0xa5,sizeof(c));int result=leo_wifi_config_parse(b,len,&c);
  if(result!=LEO_WIFI_CONFIG_OK)assert(zero(&c,sizeof(c)));
  else assert(c.ssid_length>=1&&c.ssid_length<=32&&(c.security==LEO_WIFI_SECURITY_OPEN||c.security==LEO_WIFI_SECURITY_WPA2_PSK));
 }cases++;
}
static void fat_tests(){
 uint8_t out[1024];uint32_t n=0;Disk d;d.text(OPEN);assert(readfile(d,out,1024,&n)==0&&n==strlen(OPEN)&&!memcmp(out,OPEN,n));cases++;
 std::string bytes(1024,'x');for(unsigned i=0;i<1024;i++)bytes[i]=(char)(i&255);
 Disk fragmented;fragmented.text(bytes);fragmented.fat(3,5);fragmented.fat(5,0xfffffff);memcpy(fragmented.sectors[fragmented.lba(5)].data(),bytes.data()+512,512);
 assert(readfile(fragmented,out,1024,&n)==0&&n==1024&&!memcmp(out,bytes.data(),1024));cases++;
 Disk missing;file_error(missing,FL32_NOT_FOUND);
 Disk empty;empty.entry(2,0,NAME,0,0);assert(readfile(empty,out,1024,&n)==0&&n==0&&zero(out,1024));cases++;
 Disk emptybad;emptybad.entry(2,0,NAME,2,0);file_error(emptybad,FL32_FORMAT);
 Disk duplicate;duplicate.text(OPEN);duplicate.entry(2,1,NAME,3,(uint32_t)strlen(OPEN));file_error(duplicate,FL32_DUPLICATE);
 Disk dir;dir.text(OPEN);dir.sectors[dir.lba(2)][11]=0x10;file_error(dir,FL32_FORMAT);
 Disk huge;huge.text(OPEN);put32(&huge.sectors[huge.lba(2)][28],1025);file_error(huge,FL32_LIMIT);
 Disk self;self.text(OPEN);self.fat(3,3);file_error(self,FL32_CHAIN);
 Disk early;early.text(bytes);file_error(early,FL32_CHAIN);
 Disk cycle;cycle.text(bytes);cycle.fat(3,5);cycle.fat(5,3);file_error(cycle,FL32_CHAIN);
 Disk rootcross;rootcross.text(bytes);rootcross.fat(3,2);file_error(rootcross,FL32_CHAIN);
 Disk rootcycle;rootcycle.text(OPEN);rootcycle.fat(2,6);rootcycle.fat(6,2);file_error(rootcycle,FL32_CHAIN);
 Disk mirrorroot;mirrorroot.text(OPEN);mirrorroot.fat(2,6,1);file_error(mirrorroot,FL32_MIRROR);
 Disk mirrorfile;mirrorfile.text(OPEN);mirrorfile.fat(3,5,1);file_error(mirrorfile,FL32_MIRROR);
 Disk active;active.text(OPEN);put16(&active.sectors[2048][40],0x81);active.fat(2,0,0);active.fat(3,0,0);
 assert(readfile(active,out,1024,&n)==0);cases++;
 Disk badref;badref.text(OPEN);badref.fat(3,1);file_error(badref,FL32_CHAIN);
 Disk reserved;reserved.text(OPEN);reserved.fat(3,0xffffff7);file_error(reserved,FL32_CHAIN);
 Disk range;range.text(OPEN);put32(&range.sectors[0][458],(uint32_t)range.count);file_error(range,FL32_RANGE);
 Disk sig;sig.text(OPEN);sig.sectors[0][510]=0;file_error(sig,FL32_FORMAT);
 Disk bpb;bpb.text(OPEN);bpb.sectors[2048][13]=0;file_error(bpb,FL32_FORMAT);
 Disk ioerr;ioerr.text(OPEN);ioerr.fail=ioerr.lba(3);fl32_work work={};fl32_limits lim=limits();
 memset(out,0xa5,1024);assert(readfile(ioerr,out,1024,&n,&work)==FL32_IO&&work.backend_error==-77&&n==0&&zero(out,1024));cases++;
 Disk budget;budget.text(OPEN);lim.read_budget=2;assert(readfile(budget,out,1024,&n,0,&lim)==FL32_LIMIT);cases++;
 Disk dircap;dircap.text(OPEN);dircap.fat(2,6);dircap.fat(6,0xfffffff);lim=limits();lim.directory_clusters=1;
 assert(readfile(dircap,out,1024,&n,0,&lim)==FL32_LIMIT);cases++;
 Disk cap;cap.text(OPEN);assert(readfile(cap,out,1,&n)==FL32_LIMIT&&n==0);cases++;
 Disk rootdup;rootdup.text(OPEN);for(unsigned i=1;i<16;i++)rootdup.sectors[rootdup.lba(2)][i*32]=0xe5;
 rootdup.fat(2,6);rootdup.fat(6,0xfffffff);rootdup.entry(6,0,NAME,3,(uint32_t)strlen(OPEN));file_error(rootdup,FL32_DUPLICATE);
 // Missing/empty config never means joined; loader clears all secret scratch.
 leo_wifi_config_work cw;leo_wifi_config conf;int storage=999;fl32_io io=missing.io();lim=limits();
 memset(&cw,0xa5,sizeof(cw));memset(&conf,0xa5,sizeof(conf));
 assert(leo_wifi_config_load(&io,&lim,&cw,&conf,&storage)==LEO_WIFI_CONFIG_NONE&&storage==FL32_NOT_FOUND&&zero(&conf,sizeof(conf))&&zero(&cw,sizeof(cw)));cases++;
 io=empty.io();assert(leo_wifi_config_load(&io,&lim,&cw,&conf,&storage)==LEO_WIFI_CONFIG_NONE&&storage==0);cases++;
 io=d.io();assert(leo_wifi_config_load(&io,&lim,&cw,&conf,&storage)==LEO_WIFI_CONFIG_OK&&conf.ssid_length==4&&storage==0&&zero(&cw,sizeof(cw)));cases++;
 io=mirrorfile.io();assert(leo_wifi_config_load(&io,&lim,&cw,&conf,&storage)==LEO_WIFI_CONFIG_STORAGE&&storage==FL32_MIRROR&&zero(&conf,sizeof(conf))&&zero(&cw,sizeof(cw)));cases++;
 memset(&cw,0xa5,sizeof(cw));assert(leo_wifi_config_load(&io,&lim,&cw,0,&storage)==LEO_WIFI_CONFIG_INVALID&&zero(&cw,sizeof(cw)));cases++;

 // Partial-sector/cluster reads do not expose padding or partially successful data.
 Disk partial;std::string shortfile(513,'q');partial.text(shortfile);partial.fat(3,5);partial.fat(5,0xfffffff);
 memset(partial.sectors[partial.lba(5)].data(),0xa5,512);partial.sectors[partial.lba(5)][0]='q';
 assert(readfile(partial,out,1024,&n)==0&&n==513&&!memcmp(out,shortfile.data(),513)&&zero(out+513,511));cases++;
 partial.fail=partial.lba(5);file_error(partial,FL32_IO);
 Disk largecluster;largecluster.spc=128;largecluster.total=32+1200+65530U*128U;largecluster.count=2048+largecluster.total;
 largecluster.sectors[2048][13]=128;put32(&largecluster.sectors[2048][32],largecluster.total);put32(&largecluster.sectors[0][458],largecluster.total);
 largecluster.text(bytes);memcpy(largecluster.sectors[largecluster.lba(3)+1].data(),bytes.data()+512,512);
 assert(readfile(largecluster,out,1024,&n)==0&&n==1024&&!memcmp(out,bytes.data(),1024));cases++;
 Disk largechain;largechain.text(OPEN);largechain.fat(3,70000);largechain.fat(70000,0xfffffff);file_error(largechain,FL32_CHAIN);
 Disk filezero;filezero.text(OPEN);put16(&filezero.sectors[filezero.lba(2)][26],0);file_error(filezero,FL32_FORMAT);
 Disk badattribute;badattribute.text(OPEN);badattribute.sectors[badattribute.lba(2)][11]=0x80;file_error(badattribute,FL32_FORMAT);
 Disk ambiguity;ambiguity.text(OPEN);ambiguity.sectors[0][466]=0x0b;put32(&ambiguity.sectors[0][470],100);put32(&ambiguity.sectors[0][474],100);file_error(ambiguity,FL32_FORMAT);
 Disk overlap;overlap.text(OPEN);overlap.sectors[0][466]=0x83;put32(&overlap.sectors[0][470],1000);put32(&overlap.sectors[0][474],2000);file_error(overlap,FL32_RANGE);
 Disk partialbudget=fragmented;lim=limits();lim.read_budget=6;memset(out,0xa5,1024);
 assert(readfile(partialbudget,out,1024,&n,0,&lim)==FL32_LIMIT&&n==0&&zero(out,1024));cases++;
 // Loading real WPA2 bytes erases raw ASCII PMK, leaving only caller-owned binary.
 std::string wpatext=std::string("SSID_HEX=486432\nSECURITY=WPA2_PSK\nPMK_HEX=")+PMK+"\n";Disk wpafat;wpafat.text(wpatext);io=wpafat.io();lim=limits();
 assert(leo_wifi_config_load(&io,&lim,&cw,&conf,&storage)==LEO_WIFI_CONFIG_OK&&conf.security==LEO_WIFI_SECURITY_WPA2_PSK&&conf.pmk[31]==31&&zero(&cw,sizeof(cw)));cases++;
 leo_wifi_config_clear(&conf);assert(zero(&conf,sizeof(conf)));cases++;
 Disk invalidfile;invalidfile.text("SSID_HEX=48\n");io=invalidfile.io();
 assert(leo_wifi_config_load(&io,&lim,&cw,&conf,&storage)==LEO_WIFI_CONFIG_INVALID&&storage==0&&zero(&conf,sizeof(conf))&&zero(&cw,sizeof(cw)));cases++;
}
static void rootfs_regression(){
 Disk d;static const uint8_t dirname[11]={'I','O','S','6',' ',' ',' ',' ',' ',' ',' '};
 static const uint8_t filename[11]={'R','O','O','T','F','S',' ',' ','H','F','S'};
 d.entry(2,0,dirname,10,0,0x10);d.fat(10,0xfffffff);d.entry(10,0,filename,20,4096);
 const uint32_t chain[]={20,30,21,31,22,32,23,33};
 for(unsigned i=0;i<8;i++)d.fat(chain[i],i==7?0xfffffff:chain[i+1]);
 Sector header={};header[0]=0x48;header[1]=0x2b;header[3]=4;big32(&header[4],0x100);big32(&header[40],4096);big32(&header[44],1);
 d.sectors[d.lba(21)]=header;d.sectors[d.lba(23)]=header;
 fl32_io io=d.io();fl32_limits lim=limits();fl32_work w={};fl32_image im={};fl32_extent ex[16];
 assert(fl32_locate(&io,&lim,&w,ex,16,&im)==0&&im.magic==FL32_IMAGE_MAGIC&&im.file_bytes==4096);
 uint64_t physical=0;uint32_t run=0;assert(fl32_translate(&im,ex,16,2,&physical,&run)==0&&physical==d.lba(21));
 assert(fl32_translate(&im,ex,16,8,&physical,&run)==FL32_ARGUMENT);cases++;
 d.fat(30,20);assert(fl32_locate(&io,&lim,&w,ex,16,&im)==FL32_CHAIN&&!im.magic);cases++;
 d.fat(30,21);d.sectors[d.lba(23)][3]=5;assert(fl32_locate(&io,&lim,&w,ex,16,&im)==FL32_HFS&&!im.magic);cases++;
 d.sectors[d.lba(23)][3]=4;d.fat(21,31,0);d.fat(21,32,1);assert(fl32_locate(&io,&lim,&w,ex,16,&im)==FL32_MIRROR&&!im.magic);cases++;
}
int main(){parser_tests();fat_tests();rootfs_regression();printf("WiFi config/FAT: %u grouped checks +12000 random inputs passed\n",cases);return 0;}
