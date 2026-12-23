#include "model.h"
int leo_wifi_ui_status(const struct LeoWiFiUIState *s){
 if(!s||!s->available)return LEO_UI_UNAVAILABLE;
 if(!s->config_known)return LEO_UI_STARTING;
 if(s->config_result==1)return LEO_UI_NO_CONFIG;
 if(s->config_result)return LEO_UI_BAD_CONFIG;
 if(s->stopped)return LEO_UI_FAILED;
 if(!s->firmware||!s->native)return LEO_UI_STARTING;
 if(!s->eligible)return LEO_UI_NO_LINK;
 if(s->ipv4_kind==2)return LEO_UI_ADDRESSED;
 if(s->ipv4_kind==1)return LEO_UI_LINKLOCAL;
 return LEO_UI_ASSOCIATED;
}
int leo_wifi_ui_same_link(const LeoDHCPConfiguration *a,const LeoDHCPConfiguration *b){
 if(!a||!b||!a->eligible||!b->eligible||!a->generation||a->generation!=b->generation)return 0;
 for(unsigned i=0;i<5;i++)if(a->name[i]!=b->name[i])return 0;
 return 1;
}
int leo_wifi_ui_ipv4_kind(const unsigned char b[4]){
 if(!b||!b[0]||b[0]==127||b[0]>=224)return 0;
 return b[0]==169&&b[1]==254?1:2;
}
