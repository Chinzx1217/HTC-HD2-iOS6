"""Characterize existing physical volume path; this is not phone/HUD proof.

Pin positions are independently established by pinned Linux board-htcleo-keypad.c:
KEYMAP_INDEX(0,0) is VolumeUp, KEYMAP_INDEX(0,1) is VolumeDown.
The harness executes production scanning, debounce, FIFO and native serialization.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

from test_buttons import HARNESS, HERE

VOLUME_HARNESS = HARNESS.split("int main(){", 1)[0] + r"""
int main() {
 for (unsigned key=0; key<2; ++key) {
  Model m={0xa5a5a5a5,0x5a5a5a5a,0x5a5a5a5a,0,0xffffffffU,0,0,0};
  LeoButtonsIO io={&m,rd,wr,delay,mapped};LeoButtonsState s;LeoButtonFIFO fifo={};
  REQUIRE(leo_buttons_init(&s,&io));uint32_t mask=99;
  REQUIRE(leo_buttons_poll(&s,100000000,&mask)&&mask==0);
  REQUIRE(leo_button_capture(&fifo,mask,100000000,9)&&fifo.count==0);
  m.matrix=1U<<key;
  REQUIRE(leo_buttons_poll(&s,110000000,&mask)&&mask==0);
  REQUIRE(leo_button_capture(&fifo,mask,110000000,9)&&fifo.count==0);
  REQUIRE(leo_buttons_poll(&s,115000000,&mask)&&mask==(4U<<key));
  REQUIRE(leo_button_capture(&fifo,mask,115000000,9)&&fifo.count==1);
  REQUIRE(leo_buttons_poll(&s,160000000,&mask)&&mask==(4U<<key));
  REQUIRE(leo_button_capture(&fifo,mask,160000000,9)&&fifo.count==1);
  m.matrix=0;
  REQUIRE(leo_buttons_poll(&s,170000000,&mask)&&mask==(4U<<key));
  REQUIRE(leo_button_capture(&fifo,mask,170000000,9)&&fifo.count==1);
  REQUIRE(leo_buttons_poll(&s,175000000,&mask)&&mask==0);
  REQUIRE(leo_button_capture(&fifo,mask,175000000,9)&&fifo.count==2);
  for(unsigned edge=0;edge<2;++edge) {
   LeoButtonPacket packet;REQUIRE(leo_button_peek(&fifo,&packet));
   REQUIRE(packet.page==12&&packet.usage==0xe9U+key&&packet.down==1U-edge);
   REQUIRE(packet.timeStamp==(edge?175000000U:115000000U)&&packet.sender==9);
   REQUIRE(packet.headerOptions==0&&packet.options==0&&packet.type==3&&packet.size==40);
   uint32_t usage=0;REQUIRE(leo_button_filter_usage(&packet,sizeof(packet),&usage));
   REQUIRE(usage==0xe9U+key);leo_button_pop(&fifo);
  }
  REQUIRE(fifo.count==0);
 }
 puts("independent VolumeUp/VolumeDown physical scan -> debounce -> FIFO -> native down/up pass");
 return 0;
}
"""


class VolumePipelineTests(unittest.TestCase):
    def test_each_physical_volume_key_reaches_native_edges_without_repeat(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp)
            (p / "test.cpp").write_text(VOLUME_HARNESS)
            subprocess.run([
                "c++", "-fsanitize=address,undefined", "-I", str(HERE),
                str(p / "test.cpp"), "-o", str(p / "test"),
            ], check=True)
            result = subprocess.run([str(p / "test")], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            print(result.stdout.strip())


if __name__ == "__main__":
    unittest.main()
