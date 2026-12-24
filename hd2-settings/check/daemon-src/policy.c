#include "policy.h"
static leo_bool same(const LeoDHCPConfiguration *a,const LeoDHCPConfiguration *b) {
 if(a->generation!=b->generation)return 0;
 for(unsigned i=0;i<5;++i)if(a->name[i]!=b->name[i])return 0;
 return 1;
}
leo_bool leo_dhcp_name_valid(const char *s) {
 if(!s||s[0]!='e'||s[1]!='n')return 0;
 if(s[2]>='0'&&s[2]<='9'&&!s[3])return 1;
 return s[2]=='1'&&s[3]>='0'&&s[3]<='5'&&!s[4];
}
static leo_bool integer(CFTypeRef value,leo_i64 *number) {
 return value&&CFGetTypeID(value)==CFNumberGetTypeID()&&
  !CFNumberIsFloatType(value)&&CFNumberGetValue(value,LEO_CF_SINT64,number);
}
leo_bool leo_dhcp_parse(CFTypeRef property,const LeoDHCPKeys *keys,LeoDHCPConfiguration *out) {
 if(!out)return 0;
 *out=(LeoDHCPConfiguration){0};
 if(!property||!keys||CFGetTypeID(property)!=CFDictionaryGetTypeID())return 0;
 CFTypeRef version=CFDictionaryGetValue(property,keys->version);
 CFTypeRef ready=CFDictionaryGetValue(property,keys->ready);
 CFTypeRef qualified=CFDictionaryGetValue(property,keys->qualified);
 CFTypeRef name=CFDictionaryGetValue(property,keys->name);
 CFTypeRef generation=CFDictionaryGetValue(property,keys->generation);
 leo_i64 v=0,g=0;
 if(!integer(version,&v)||v!=1||!integer(generation,&g)||g<=0||
  !ready||CFGetTypeID(ready)!=CFBooleanGetTypeID()||
  !qualified||CFGetTypeID(qualified)!=CFBooleanGetTypeID()||
  !name||CFGetTypeID(name)!=CFStringGetTypeID()||
  CFStringGetLength(name)<3||CFStringGetLength(name)>4||
  !CFStringGetCString(name,out->name,sizeof(out->name),LEO_CF_ASCII)||
  !leo_dhcp_name_valid(out->name)){*out=(LeoDHCPConfiguration){0};return 0;}
 for(CFIndex i=0;i<CFStringGetLength(name);++i)if(!out->name[i]){*out=(LeoDHCPConfiguration){0};return 0;}
 out->generation=(leo_u64)g;
 out->eligible=CFBooleanGetValue(ready)&&CFBooleanGetValue(qualified);
 return 1;
}
enum LeoDHCPAction leo_dhcp_update(LeoDHCPPolicy *s,const LeoDHCPConfiguration *c,leo_u64 now) {
 if(!c||!c->eligible){
  s->eligible=0;return s->child?LEO_DHCP_CANCEL:LEO_DHCP_NONE;
 }
 if(!s->eligible||!same(&s->target,c)){
  s->target=*c;s->eligible=1;s->attempts=0;s->request_completed=0;s->due=now;
 }
 if(s->child)return same(&s->child_target,&s->target)?LEO_DHCP_NONE:LEO_DHCP_CANCEL;
 if(s->request_completed||s->attempts>=LEO_DHCP_MAX_ATTEMPTS||now<s->due)return LEO_DHCP_NONE;
 ++s->attempts;s->child=1;s->child_target=s->target;return LEO_DHCP_SPAWN;
}
/* asked for by hand: once more from the first attempt; one that is running is the answer already */
void leo_dhcp_renew(LeoDHCPPolicy *s,leo_u64 now) {
 if(!s->eligible||s->child)return;
 s->request_completed=0;s->attempts=0;s->due=now;
}
void leo_dhcp_child_finished(LeoDHCPPolicy *s,leo_u64 now,leo_bool command_exited_zero) {
 s->child=0;
 if(!s->eligible||!same(&s->target,&s->child_target))return;
 if(command_exited_zero){s->request_completed=1;return;} /* command only, no lease claim */
 unsigned delay=1U<<(s->attempts>5?5:s->attempts);
 s->due=now>(~(leo_u64)0)-delay?~(leo_u64)0:now+delay;
}
