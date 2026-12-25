/* Card side of leo_persist: raw reads, and writes that can only land inside
 * HD2DATA.BIN. Included at the end of IOS7LeoSDCC2.cpp.
 * The areas are set once, after the root driver has walked and checked the
 * cluster chain; nothing can add to them or move them afterwards. */
static struct fl32_extent persistArea[IOS6_LEO_PERSIST_AREAS];
static uint32_t persistAreas;
static int persistOwns(uint64_t lba,uint32_t count)
{
 for(uint32_t i=0;i<persistAreas;++i){const struct fl32_extent *e=persistArea+i;
  if(lba>=e->physical_lba&&lba-e->physical_lba<e->sectors&&count<=e->sectors-(lba-e->physical_lba))return 1;}
 return 0;
}
static int persistTouches(uint64_t lba)
{for(uint32_t i=0;i<persistAreas;++i)if(lba>=persistArea[i].physical_lba&&lba-persistArea[i].physical_lba<persistArea[i].sectors)return 1;return 0;}
int IOS7LeoSDCC2::persistBind(const struct fl32_extent *e,uint32_t count)
{
 if(!e||!count||count>IOS6_LEO_PERSIST_AREAS)return LEO_SD_ARGUMENT;
 int result=LEO_SD_OK;
 IOLockLock(mutex);
 if(!initialized||card.faulted||card.rpc_uncertain)result=LEO_SD_FAULTED;
 else if(card.csd_write_protected)result=LEO_SD_WRITE_PROTECTED;
 else if(persistAreas)result=LEO_SD_ARGUMENT;
 for(uint32_t i=0;result==LEO_SD_OK&&i<count;++i){
  uint64_t a=e[i].physical_lba,b=a+e[i].sectors;
  if(!a||!e[i].sectors||a>=card.sectors||e[i].sectors>card.sectors-a)result=LEO_SD_ARGUMENT;
  for(uint32_t j=0;j<i;++j)if(a<e[j].physical_lba+e[j].sectors&&e[j].physical_lba<b)result=LEO_SD_ARGUMENT;
  for(unsigned w=0;w<2;++w)for(uint32_t j=0;j<slotCount[w];++j)
   if(a<slotExtents[w][j].physical_lba+slotExtents[w][j].sectors&&slotExtents[w][j].physical_lba<b)result=LEO_SD_ARGUMENT;
  if(boundLogCapability)for(uint32_t j=0;j<boundLogCapability->extent_count;++j){const struct ios7leo_sd_log_extent *l=boundLogCapability->extents+j;
   if(a<l->card_sector+l->sectors&&l->card_sector<b)result=LEO_SD_ARGUMENT;}
 }
 if(result==LEO_SD_OK){for(uint32_t i=0;i<count;++i)persistArea[i]=e[i];persistAreas=count;}
 IOLockUnlock(mutex);return result;
}
int IOS7LeoSDCC2::persistRead(uint64_t lba,uint32_t count,uint8_t *bytes)
{
 int result;
 if(!bytes||!count||count>LEO_SD_MULTI_MAX||!chunk||lba>=card.sectors||count>card.sectors-lba)return LEO_SD_ARGUMENT;
 IOLockLock(mutex);
 if(!initialized||card.faulted||card.rpc_uncertain)result=LEO_SD_FAULTED;
 else{result=leo_sd_read_sectors(&card,lba,count,chunk);if(result==LEO_SD_OK)memcpy(bytes,chunk,count*512U);}
 IOLockUnlock(mutex);return result;
}
/* The card is given back after every sector, so a read never waits for more
 * than one of them; then everything is read back and compared. */
int IOS7LeoSDCC2::persistWrite(uint64_t lba,uint32_t count,const uint8_t *bytes)
{
 int result=LEO_SD_OK;
 if(!bytes||!count||count>LEO_SD_MULTI_MAX||!chunk||!persistOwns(lba,count))return LEO_SD_ARGUMENT;
 for(uint32_t i=0;result==LEO_SD_OK&&i<count;++i){
  IOLockLock(mutex);
  if(!initialized||card.faulted||card.rpc_uncertain)result=LEO_SD_FAULTED;
  else{
   if(aheadCount&&lba+i>=aheadBase&&lba+i-aheadBase<aheadCount)aheadCount=0;
   result=leo_sd_write_sector(&card,lba+i,bytes+i*512U);
  }
  IOLockUnlock(mutex);
 }
 if(result!=LEO_SD_OK)return result;
 IOLockLock(mutex);
 if(card.faulted||card.rpc_uncertain)result=LEO_SD_FAULTED;
 else{result=leo_sd_read_sectors(&card,lba,count,chunk);if(result==LEO_SD_OK&&memcmp(chunk,bytes,count*512U))result=LEO_SD_PROTOCOL;}
 IOLockUnlock(mutex);return result;
}
extern "C" int ios6leo_persist_bind(const struct fl32_extent *e,uint32_t count){return slotDevice?slotDevice->persistBind(e,count):LEO_SD_ARGUMENT;}
extern "C" int ios6leo_persist_read(uint64_t lba,uint32_t count,uint8_t *bytes){return slotDevice?slotDevice->persistRead(lba,count,bytes):LEO_SD_ARGUMENT;}
extern "C" int ios6leo_persist_write(uint64_t lba,uint32_t count,const uint8_t *bytes){return slotDevice?slotDevice->persistWrite(lba,count,bytes):LEO_SD_ARGUMENT;}
