#include "leo_wifi_config.h"
#include <string.h>
static void erase(void *bytes,uint32_t n){
 volatile uint8_t *p=(volatile uint8_t *)bytes;while(n--)*p++=0;
}
void leo_wifi_config_clear(struct leo_wifi_config *out){if(out)erase(out,(uint32_t)sizeof(*out));}
static int digit(uint8_t c){
 if(c>='0'&&c<='9')return c-'0';
 if(c>='a'&&c<='f')return c-'a'+10;
 if(c>='A'&&c<='F')return c-'A'+10;
 return -1;
}
static int hex(const uint8_t *b,uint32_t n,uint8_t *out,uint32_t min,uint32_t max){
 if((n&1U)||n/2U<min||n/2U>max)return 0;
 for(uint32_t i=0;i<n;i+=2){
  int a=digit(b[i]),c=digit(b[i+1]);if(a<0||c<0)return 0;
  out[i/2U]=(uint8_t)((a<<4)|c);
 }
 return 1;
}
static int equals(const uint8_t *b,uint32_t n,const char *word,uint32_t size){
 return n==size&&!memcmp(b,word,size);
}
int leo_wifi_config_parse(const uint8_t *bytes,uint32_t length,struct leo_wifi_config *out){
 if(!out)return LEO_WIFI_CONFIG_INVALID;
 leo_wifi_config_clear(out);
 if(length>LEO_WIFI_CONFIG_MAX_BYTES||(!bytes&&length))return LEO_WIFI_CONFIG_INVALID;
 uint32_t pos=0,keys=0;
 while(pos<length){
  uint32_t start=pos;while(pos<length&&bytes[pos]!='\n')++pos;
  uint32_t end=pos;if(end>start&&bytes[end-1]=='\r'){
   if(pos==length)goto invalid;
   --end;
  }
  if(pos<length)++pos;
  for(uint32_t i=start;i<end;i++)if(bytes[i]<0x20U||bytes[i]>0x7eU)goto invalid;
  if(start==end)continue;
  uint32_t split=start;while(split<end&&bytes[split]!='=')++split;
  if(split==end)goto invalid;
  const uint8_t *value=bytes+split+1;uint32_t size=end-split-1,bit=0;
  if(equals(bytes+start,split-start,"SSID_HEX",8)){
   bit=1;if(keys&bit)goto invalid;
   if(!hex(value,size,out->ssid,1,32))goto invalid;
   out->ssid_length=size/2U;
  }else if(equals(bytes+start,split-start,"SECURITY",8)){
   bit=2;if(keys&bit)goto invalid;
   if(equals(value,size,"OPEN",4))out->security=LEO_WIFI_SECURITY_OPEN;
   else if(equals(value,size,"WPA2_PSK",8))out->security=LEO_WIFI_SECURITY_WPA2_PSK;
   else goto invalid;
  }else if(equals(bytes+start,split-start,"PMK_HEX",7)){
   bit=4;if(keys&bit)goto invalid;
   if(!hex(value,size,out->pmk,32,32))goto invalid;
  }else goto invalid;
  keys|=bit;
 }
 if(!keys)return LEO_WIFI_CONFIG_NONE;
 if((out->security==LEO_WIFI_SECURITY_OPEN&&keys==3U)||
    (out->security==LEO_WIFI_SECURITY_WPA2_PSK&&keys==7U))return LEO_WIFI_CONFIG_OK;
invalid:
 leo_wifi_config_clear(out);return LEO_WIFI_CONFIG_INVALID;
}
int leo_wifi_config_load(const struct fl32_io *io,const struct fl32_limits *limits,
 struct leo_wifi_config_work *work,struct leo_wifi_config *out,int *storage_error){
 if(storage_error)*storage_error=FL32_ARGUMENT;
 leo_wifi_config_clear(out);
 if(work)erase(work,(uint32_t)sizeof(*work));
 if(!work||!out)return LEO_WIFI_CONFIG_INVALID;
 static const uint8_t name[11]={'H','D','2','W','I','F','I',' ','C','F','G'};
 uint32_t n=0;int r=fl32_read_root_file(io,limits,&work->fat,name,work->bytes,
                                      LEO_WIFI_CONFIG_MAX_BYTES,&n);
 if(storage_error)*storage_error=r;
 int result=r==FL32_NOT_FOUND?LEO_WIFI_CONFIG_NONE:
            r!=FL32_OK?LEO_WIFI_CONFIG_STORAGE:leo_wifi_config_parse(work->bytes,n,out);
 erase(work,(uint32_t)sizeof(*work));return result;
}
