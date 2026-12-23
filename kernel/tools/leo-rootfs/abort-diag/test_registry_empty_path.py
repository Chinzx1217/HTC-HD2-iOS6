from pathlib import Path
import subprocess,tempfile,unittest
SOURCE=Path(__file__).resolve().parents[3]/'xnu/iokit/Kernel/IORegistryEntry.cpp'
class EmptyPathTest(unittest.TestCase):
 def test_actual_child_parser_does_not_descend_empty_component(self):
  s=SOURCE.read_text();start=s.index('IORegistryEntry * IORegistryEntry::getChildFromComponent(');s=s[start:s.index('const OSSymbol * IORegistryEntry::hasAlias(',start)]
  pre=r"""
#include <assert.h>
#include <string.h>
#include <stddef.h>
struct IORegistryPlane {};
class IORegistryEntry;
class OSArray {public: IORegistryEntry *items[3];void *getObject(unsigned i){return i<3?items[i]:0;}};
class IORegistryEntry {public: const char *name;OSArray *children;IORegistryEntry(const char*n):name(n),children(0){} const char *getName(const IORegistryPlane*){return name;} OSArray *getChildSetReference(const IORegistryPlane*){return children;} const char *matchPathLocation(const char*,const IORegistryPlane*){return 0;} IORegistryEntry *getChildFromComponent(const char **,const IORegistryPlane*);};
"""
  main=r"""
int main(){IORegistryPlane plane;IORegistryEntry root("device-tree"),unnamed(""),chosen("chosen"),arm("arm-io");OSArray a={{&unnamed,&chosen,&arm}};root.children=&a;const char *p="";assert(root.getChildFromComponent(&p,&plane)==0);assert(*p==0);
p="chosen";assert(root.getChildFromComponent(&p,&plane)==&chosen && *p==0);
p="chosen/foo";assert(root.getChildFromComponent(&p,&plane)==&chosen && strcmp(p,"/foo")==0);
p="chosennot";assert(root.getChildFromComponent(&p,&plane)==0 && strcmp(p,"chosennot")==0);
assert(root.getChildFromComponent(0,&plane)==0);p=0;assert(root.getChildFromComponent(&p,&plane)==0);return 0;}
"""
  with tempfile.TemporaryDirectory() as d:
   c=Path(d)/'parser.cpp';e=Path(d)/'parser';c.write_text(pre+s+main);subprocess.run(['c++','-std=c++98','-Wall','-Wextra','-Werror',str(c),'-o',str(e)],check=True);subprocess.run([str(e)],check=True)
if __name__=='__main__':unittest.main()
