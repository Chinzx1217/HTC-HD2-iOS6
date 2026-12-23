#ifndef LEO_WIFI_UI_MODEL_H
#define LEO_WIFI_UI_MODEL_H
#include "policy.h"
struct LeoWiFiUIState {int available,config_known,config_result,stopped,firmware,native,eligible,ipv4_kind;};
enum LeoWiFiUIStatus {LEO_UI_UNAVAILABLE,LEO_UI_STARTING,LEO_UI_NO_CONFIG,LEO_UI_BAD_CONFIG,LEO_UI_FAILED,LEO_UI_NO_LINK,LEO_UI_ASSOCIATED,LEO_UI_ADDRESSED,LEO_UI_LINKLOCAL};
int leo_wifi_ui_status(const struct LeoWiFiUIState *);
int leo_wifi_ui_same_link(const LeoDHCPConfiguration *,const LeoDHCPConfiguration *);
int leo_wifi_ui_ipv4_kind(const unsigned char bytes[4]);
#endif
