#ifndef LEO_WIFI_SECURITY_H
#define LEO_WIFI_SECURITY_H
/* Shared explicit configuration/wire policy. No automatic downgrade. */
enum leo_wifi_security { LEO_WIFI_SECURITY_NONE=0,LEO_WIFI_SECURITY_OPEN=1,
 LEO_WIFI_SECURITY_WPA2_PSK=2,
 /* Scan classification only (WEP, WPA1/TKIP-only, 802.1X, SAE...): never a
  * joinable configuration value. */
 LEO_WIFI_SECURITY_OTHER=3 };
#endif
