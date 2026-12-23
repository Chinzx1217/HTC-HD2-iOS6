#include "leo_proc_comm.h"
static int expired(const struct leo_proc_io *io,uint64_t start,uint32_t n)
{return n>=io->poll_bound||io->now_ns(io->cookie)-start>=1000000000ULL;}
int leo_proc_call(const struct leo_proc_io *io,struct leo_proc_state *s,uint32_t cmd,uint32_t *a,uint32_t *b,uint32_t *status)
{
 uint32_t n=0,st;uint64_t start;int result=0;
 if(status)*status=UINT32_MAX;
 if(!io||!s||!cmd||!a||!b||!status||!io->read||!io->write||!io->doorbell||!io->now_ns||!io->lock||!io->unlock||!io->poll_bound)return -1;
 if(!io->lock(io->cookie))return -3;
 if(s->uncertain){result=-5;goto out;}
 if(io->read(io->cookie,0)!=0){result=-3;goto out;}
 start=io->now_ns(io->cookie);
 while(io->read(io->cookie,0x14)!=1U){
  if(expired(io,start,++n)){result=-2;goto out;}
  if(io->yield&&(n&31U)==0)io->yield(io->cookie);
 }
 if(io->read(io->cookie,0)!=0){result=-3;goto out;}
 io->write(io->cookie,0,cmd);io->write(io->cookie,8,*a);io->write(io->cookie,12,*b);
 io->doorbell(io->cookie);start=io->now_ns(io->cookie);n=0;
 while(io->read(io->cookie,0)!=1U){
  if(expired(io,start,++n)){s->uncertain=1;result=-5;goto out;}
  if(io->yield&&(n&31U)==0)io->yield(io->cookie);
 }
 st=io->read(io->cookie,4);*status=st;
 if(st==3U){*a=io->read(io->cookie,8);*b=io->read(io->cookie,12);}else result=-4;
 io->write(io->cookie,0,0);
out:
 io->unlock(io->cookie);return result;
}
