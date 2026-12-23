#ifndef LEO_WIFI_BOOT_GATE_H
#define LEO_WIFI_BOOT_GATE_H
/* Numeric boot arguments always take precedence. Only an exact root folder
 * can opt in when the numeric flag is absent; no prefix or path match. */
enum leo_wifi_boot_mode {
 LEO_WIFI_BOOT_DEFAULT_OFF=0,
 LEO_WIFI_BOOT_NUMERIC_ON=1,
 LEO_WIFI_BOOT_NUMERIC_OFF=2,
 LEO_WIFI_BOOT_FOLDER_ON=3
};
static inline unsigned leo_wifi_boot_mode(int present,int value,const char *path,unsigned path_bytes){
 static const char folder[]="XNU6W";
 if(present)return value==1?LEO_WIFI_BOOT_NUMERIC_ON:LEO_WIFI_BOOT_NUMERIC_OFF;
 if(!path||path_bytes<sizeof(folder))return LEO_WIFI_BOOT_DEFAULT_OFF;
 for(unsigned i=0;i<sizeof(folder);i++){
  unsigned char c=(unsigned char)path[i];
  if(c>='a'&&c<='z')c=(unsigned char)(c-'a'+'A');
  if(c!=(unsigned char)folder[i])return LEO_WIFI_BOOT_DEFAULT_OFF;
 }
 return LEO_WIFI_BOOT_FOLDER_ON;
}
static inline int leo_wifi_boot_enabled(unsigned mode){
 return mode==LEO_WIFI_BOOT_NUMERIC_ON||mode==LEO_WIFI_BOOT_FOLDER_ON;
}
static inline const char *leo_wifi_boot_mode_name(unsigned mode){
 switch(mode){
 case LEO_WIFI_BOOT_DEFAULT_OFF:return "default-off";
 case LEO_WIFI_BOOT_NUMERIC_ON:return "numeric-on";
 case LEO_WIFI_BOOT_NUMERIC_OFF:return "numeric-off";
 case LEO_WIFI_BOOT_FOLDER_ON:return "folder-on";
 default:return "invalid-off";
 }
}
#endif
