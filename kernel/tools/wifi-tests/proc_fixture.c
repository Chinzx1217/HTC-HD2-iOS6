#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_proc_comm.h"
struct sim {pthread_mutex_t mutex; uint32_t app,status,a,b;uint64_t t;unsigned writes,locks,unlocks;int ready,complete,stalled;};
static uint32_t rd(void *p,unsigned off){struct sim *s=p;if(!s->stalled)s->t+=10000000;return off==0?s->app:off==4?s->status:off==8?s->a:off==12?s->b:off==20?(unsigned)s->ready:0;}
static void wr(void *p,unsigned off,uint32_t v){struct sim *s=p;++s->writes;if(off==0)s->app=v;else if(off==8)s->a=v;else if(off==12)s->b=v;}
static void ring(void *p){struct sim *s=p;if(s->complete){s->app=1;s->a+=1;s->b+=2;}}
static uint64_t now(void *p){return ((struct sim*)p)->t;}
static int lock(void *p){struct sim *s=p;pthread_mutex_lock(&s->mutex);s->locks++;return 1;}
static void unlock(void *p){struct sim *s=p;s->unlocks++;pthread_mutex_unlock(&s->mutex);}
static void yield(void *p){struct sim *s=p;if(!s->stalled)s->t+=10000000;}
static struct sim S;static struct leo_proc_state state;static struct leo_proc_io io;
static void reset(void){memset(&S,0,sizeof(S));pthread_mutex_init(&S.mutex,0);memset(&state,0,sizeof(state));io=(struct leo_proc_io){&S,rd,wr,ring,now,yield,lock,unlock,100};S.ready=S.complete=1;S.status=3;}
static int call(uint32_t *a,uint32_t *b,uint32_t *st){return leo_proc_call(&io,&state,50,a,b,st);}
static void done(void){assert(S.locks==S.unlocks);pthread_mutex_destroy(&S.mutex);}
static void *client(void *p){unsigned i;for(i=0;i<100;i++){uint32_t a=(uint32_t)(uintptr_t)p,b=20,st;assert(call(&a,&b,&st)==0);assert(a==(uint32_t)(uintptr_t)p+1&&b==22&&st==3);}return 0;}
int main(void){uint32_t a,b,st;unsigned count;pthread_t t1,t2;
 reset();a=10;b=20;assert(call(&a,&b,&st)==0);assert(a==11&&b==22&&st==3&&S.app==0);done();
 reset();S.app=99;a=10;b=20;assert(call(&a,&b,&st)==-3);assert(S.writes==0&&st==UINT32_MAX);done();
 reset();S.ready=0;a=10;b=20;assert(call(&a,&b,&st)==-2);assert(!S.writes&&!state.uncertain);done();
 reset();S.status=4;a=10;b=20;assert(call(&a,&b,&st)==-4);assert(a==10&&b==20&&st==4&&S.app==0);done();
 reset();S.complete=0;S.stalled=1;a=10;b=20;assert(call(&a,&b,&st)==-5);assert(state.uncertain&&S.app==50);count=S.writes;S.app=1;S.complete=1;assert(call(&a,&b,&st)==-5);assert(S.writes==count&&S.app==1);done();
 reset();assert(leo_proc_call(&io,&state,0,&a,&b,&st)==-1);assert(leo_proc_call(&io,&state,5,0,&b,&st)==-1);assert(S.locks==0&&!S.writes);done();
 reset();pthread_create(&t1,0,client,(void*)10);pthread_create(&t2,0,client,(void*)100);pthread_join(t1,0);pthread_join(t2,0);assert(S.locks==200);done();
 puts("PASS proc_comm: success, busy, ready-timeout, failed-reply, stalled-clock, shared-poison, invalid, pthread concurrency");return 0;}
