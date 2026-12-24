/* When Wi-Fi goes off by itself in the dark, and when it may join there. Own code, no I/O: the Wi-Fi worker asks once
 * per pass, the PC test (wifi-drop\lock\lock_test.c) asks with a made-up clock.
 *
 * "Always keep Wi-Fi on" off (default): LEO_LOCK_GRACE after the screen went dark the network is left once and nothing
 * is joined until the screen lights. The time starts again while there is a reason to stay: the charging cable is in,
 * data is sent (a download or a call acknowledges or talks all the time), or sound plays that was fed from the network.
 * On, or with such a reason: the link stays, and a lost one is joined again after growing pauses. */
#ifndef LEO_WIFI_LOCK_H
#define LEO_WIFI_LOCK_H
#define LEO_LOCK_S 1000000000ULL
#define LEO_LOCK_GRACE (30ULL*LEO_LOCK_S)
enum { LEO_LOCK_WINDOW=10,LEO_LOCK_FRAMES=10, /* 10 frames sent in 10 s = in use; idle links send a few a minute */
       LEO_LOCK_TRAFFIC=30,LEO_LOCK_SOUND=180, /* seconds after the last such window; players load minutes ahead */
       LEO_LOCK_LONG=300 };                    /* a link that lasted this long starts the pauses again */
struct leo_wifi_lock {
 uint64_t dark_at,window_at,busy_at,up_at;
 uint32_t dark,left,stay,busy,tx,tries,link;
};
struct leo_wifi_lock_in {
 uint64_t now;
 uint32_t dark,always,cable,sound,link,tx;
 uint32_t wanted;                              /* there is a network to keep joined */
 uint32_t wait;                                /* a scan or a check of the link runs: do not leave now */
 uint32_t asked;                               /* the user or the page just asked for a join or a scan */
};
/* A new radio session counts frames from 0. What was busy before stays known. */
static inline void leo_wifi_lock_begin(struct leo_wifi_lock *k,uint64_t now)
{k->dark=k->left=k->tx=k->tries=k->link=0;k->window_at=now;}
static inline uint32_t leo_wifi_lock_reason(const struct leo_wifi_lock *k,uint64_t now,uint32_t always,uint32_t cable,uint32_t sound)
{
 uint64_t quiet=now-k->busy_at;
 return always||cable||(k->busy&&(quiet<LEO_LOCK_TRAFFIC*LEO_LOCK_S||(sound&&quiet<LEO_LOCK_SOUND*LEO_LOCK_S)));
}
/* 1 = leave the network now. */
static inline int leo_wifi_lock_step(struct leo_wifi_lock *k,const struct leo_wifi_lock_in *in)
{
 if(in->now-k->window_at>=LEO_LOCK_WINDOW*LEO_LOCK_S){
  if(in->tx-k->tx>=(uint32_t)LEO_LOCK_FRAMES){k->busy=1;k->busy_at=in->now;}
  k->tx=in->tx;k->window_at=in->now;
 }
 if(in->link&&!k->link)k->up_at=in->now;
 if(!in->link&&k->link&&in->now-k->up_at>=LEO_LOCK_LONG*LEO_LOCK_S)k->tries=0;
 k->link=in->link;
 k->stay=leo_wifi_lock_reason(k,in->now,in->always,in->cable,in->sound);
 if(!in->dark){k->dark=k->left=k->tries=0;return 0;}
 if(!k->dark||in->asked){k->dark=1;k->left=0;k->tries=0;k->dark_at=in->now;}
 if(in->always&&k->left){k->left=0;k->tries=0;}
 if(k->left)return 0;
 if(k->stay){k->dark_at=in->now;return 0;}
 if(!in->wanted||in->wait||in->now-k->dark_at<LEO_LOCK_GRACE)return 0;
 k->left=1;k->link=0;return 1;
}
/* May the worker join by itself now? An explicit request does not ask. */
static inline int leo_wifi_lock_may_join(const struct leo_wifi_lock *k){return !k->dark||(k->stay&&!k->left);}
/* Pause before the next own attempt while dark. */
static inline uint64_t leo_wifi_lock_pause(struct leo_wifi_lock *k)
{
 static const uint16_t s[7]={10,30,60,120,300,600,900};
 return (uint64_t)s[k->tries<6U?k->tries++:6U]*LEO_LOCK_S;
}
#endif
