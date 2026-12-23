from pathlib import Path
import subprocess,tempfile,unittest
SOURCE=Path(__file__).resolve().parents[3]/'xnu/iokit/Kernel/IODeviceTreeSupport.cpp'
class DTOwnershipTest(unittest.TestCase):
 def test_actual_dt_table_preserves_leo_values_after_loader_buffer_reuse(self):
  s=SOURCE.read_text();start=s.index('static IORegistryEntry *\nMakeReferenceTable(');s=s[start:s.index('static void AddPHandle(',start)]
  pre=r"""
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include <map>
#include <vector>
struct OSSymbol {std::string owned;const char *borrowed;bool copy;OSSymbol(const char *p,bool c):owned(c?p:""),borrowed(p),copy(c){}const char *text()const{return copy?owned.c_str():borrowed;}void release()const{}static OSSymbol *withCString(const char*p){return new OSSymbol(p,true);}static OSSymbol *withCStringNoCopy(const char*p){return new OSSymbol(p,false);}};
struct OSData {std::vector<unsigned char> owned;void *borrowed;bool copy;OSData(void*p,unsigned n,bool c):borrowed(p),copy(c){if(c)owned.assign((unsigned char*)p,(unsigned char*)p+n);}void release(){}void *getBytesNoCopy(){return copy?&owned[0]:borrowed;}static OSData *withBytes(void*p,unsigned n){return new OSData(p,n,true);}static OSData *withBytesNoCopy(void*p,unsigned n){return new OSData(p,n,false);}};
struct OSDictionary {std::map<std::string,OSData*> objects;std::vector<const OSSymbol*> keys;void setObject(const OSSymbol*k,OSData*d){objects[k->text()]=d;keys.push_back(k);}void removeObject(const OSSymbol*){}};
struct IORegistryEntry {OSDictionary props;virtual bool init(){return true;}void release(){}OSDictionary*getPropertyTable(){return &props;}void setName(const OSSymbol*){}void setLocation(const char*){}};
struct IOService:IORegistryEntry {};
const OSSymbol *gIODTNameKey=0,*gIODTUnitKey=0;
struct Property {char name[32];char value[32];unsigned size;};
struct Entry {Property *props;unsigned count;};typedef Entry *DTEntry;
struct Iterator {Entry *entry;unsigned at;};typedef Iterator *DTPropertyIterator;
const int kSuccess=0;
int DTCreatePropertyIterator(DTEntry e,DTPropertyIterator *i){*i=new Iterator;(*i)->entry=e;(*i)->at=0;return 0;}
int DTIterateProperties(DTPropertyIterator i,char **name){if(i->at==i->entry->count)return -1;*name=i->entry->props[i->at++].name;return 0;}
int DTGetProperty(DTEntry e,const char *name,void **data,unsigned *size){for(unsigned i=0;i<e->count;++i)if(!strcmp(name,e->props[i].name)){*data=e->props[i].value;*size=e->props[i].size;return 0;}return -1;}
void DTDisposePropertyIterator(DTPropertyIterator i){delete i;}
"""
  main=r"""
int main(){Property p[2];memset(p,0,sizeof(p));strcpy(p[0].name,"compatible");strcpy(p[0].value,"qsd8250,htcleo");p[0].size=15;strcpy(p[1].name,"model");strcpy(p[1].value,"HTC Leo");p[1].size=8;Entry e={p,2};IORegistryEntry*r=MakeReferenceTable(&e,false);OSData*d=r->props.objects["compatible"];OSData*m=r->props.objects["model"];assert(d&&m);memset(p,0,sizeof(p));
#if BOARD_CONFIG_QSD8250_LEO
 assert(!strcmp((char*)d->getBytesNoCopy(),"qsd8250,htcleo"));assert(!strcmp((char*)m->getBytesNoCopy(),"HTC Leo"));assert(!strcmp(r->props.keys[0]->text(),"compatible"));
#else
 assert(((char*)d->getBytesNoCopy())[0]==0);assert(r->props.keys[0]->text()[0]==0);
#endif
 return 0;}
"""
  with tempfile.TemporaryDirectory() as d:
   for leo in [1,0]:
    c=Path(d)/'dt.cpp';e=Path(d)/'dt';c.write_text(pre+s+main);subprocess.run(['c++','-std=c++98','-DBOARD_CONFIG_QSD8250_LEO='+str(leo),str(c),'-o',str(e)],check=True);subprocess.run([str(e)],check=True)
if __name__=='__main__':unittest.main()
