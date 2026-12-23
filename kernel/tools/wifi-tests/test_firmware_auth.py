"""Exercise the real session/CDC state machine against firmware-auth replies.

PSK_SUP may not carry an explicit BSSID (stock firmware passes NULL to the
ROM event constructor). Firmware identity AND current auth state must win.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1] / "xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform"


class FirmwareAuthTests(unittest.TestCase):
    def run_case(self, body, *, status=6, size=4, peer=10, delay=0, rejected=False, interrupt=None):
        source = (HERE / "association_fixture.c").read_text()
        source = source.replace('static uint8_t pmk[32];',
            'static uint8_t pmk[32];\nstatic unsigned auth_queries;\n'
            'static uint64_t auth_ready_ns;\n'
            'static uint8_t pending_auth_reply[32];static unsigned pending_auth_size;\n'
            'static int auth_delay_read(uint32_t a,uint32_t*v){'
            'if(a==0x18002020U&&pending_auth_size&&bf_rx_offset>=bf_rx_length){'
            'wire_frame(0,pending_auth_reply,pending_auth_size);pending_auth_size=0;}'
            'int h=extra_read(a,v);'
            'if(a==0x18002020U&&S.ns<auth_ready_ns)*v&=~0x40U;return h;}')
        old = 'store32(out,firmware_auth_status);size=4;'
        new = ('++auth_queries;'
               f'auth_ready_ns=S.ns+{delay}ULL;firmware_auth_status={status}U;'
               f'store32(out,firmware_auth_status);size={size}U;'
               + ('store32(out+12,0xffffffe9U);store32(out,cmd);store32(out+8,flags|1U);wire_frame(0,out,16);return 1;' if rejected else ''))
        self.assertIn(old, source)
        source = source.replace(old, new)
        source = source.replace('bf_live_reply=associate_reply;for(unsigned i=0;',
            'bf_live_reply=associate_reply;rt_extra_read=auth_delay_read;for(unsigned i=0;')
        if interrupt is not None:
            old_reply = 'wire_frame(0,reply,16+size);return 1;'
            queued = (f'if(cmd==262U&&!strcmp((const char*)b+28,"sup_auth_status")){{'
                'memcpy(pending_auth_reply,reply,16+size);pending_auth_size=16+size;'
                'uint8_t indication[74]={0};indication[0]=0x10;uint8_t*e=indication+4;'
                'netput(e+12,0x886c,2);netput(e+14,0x8001,2);e[20]=0x10;e[21]=0x18;'
                'netput(e+22,1,2);netput(e+24,1,2);'
                f'netput(e+28,{interrupt}U,4);e[48]=2;e[53]=(uint8_t){9 if interrupt==12 else 8};'
                'wire_frame(1,indication,74);return 1;}' + old_reply)
            self.assertIn(old_reply, source)
            source = source.replace(old_reply, queued)
        source = source.replace('e[48]=2;e[53]=9;wire_frame',
            f'e[48]=2;e[53]=type==46U?{peer}U:9U;wire_frame')
        # Events are polled through actual SDIO but qualification is explicit,
        # so every call and the publication boundary can be asserted.
        source = source.replace('wire_frame(1,b,sizeof(b));poll_ok(1);}',
            'wire_frame(1,b,sizeof(b));assert(leo_wifi_session_poll(live,8,1000000U)>=0);}')
        point = ' wrong_bssid=!strcmp(argv[1],"wrongbssid");'
        self.assertIn(point, source)
        source = source.replace(point, body + '\nclose_live();return 0;\n' + point)
        with tempfile.TemporaryDirectory() as td:
            p = Path(td)
            (p / 'case.c').write_text(source)
            exe = p / 'case'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                '-Darm=1', '-fsanitize=address,undefined', '-I'+str(SRC),
                '-I'+str(HERE), str(p/'case.c'), str(SRC/'leo_wifi_sdio.c'),
                str(SRC/'leo_wifi_download.c'), '-o', str(exe)], check=True)
            r = subprocess.run([str(exe), 'wpa'], capture_output=True,
                text=True, timeout=30)
            self.assertEqual(r.returncode, 0, r.stdout+r.stderr)

    def test_nonpeer_keyed_does_not_erase_link_and_requires_firmware_auth(self):
        self.run_case(r'''
event(16,0,1);assert(state().raw_link&&!state().link_up);
event(46,6,0);assert(state().raw_link&&!state().link_up);
event(0,0,0);assert(state().raw_link&&!state().link_up);
unsigned before=command_n;
assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up&&command_n==before+1&&commands[command_n-1]==25U);
assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up&&command_n==before+2&&commands[command_n-1]==23U);
assert(leo_wifi_session_qualify(live,2000000U)==0&&state().link_up&&auth_queries==1&&command_n==before+3&&commands[command_n-1]==262U);
''')

    def test_matching_peer_event_cannot_replace_current_auth_query(self):
        for status in (0,4,5,7):
            with self.subTest(status=status):
                self.run_case(r'''
event(16,0,1);event(0,0,0);event(46,6,0);
for(unsigned i=0;i<3;i++)assert(leo_wifi_session_qualify(live,2000000U)==0);
assert(!state().link_up&&!state().fault&&auth_queries==1);
''', status=status, peer=9)

    def test_full_request_length_auth_reply_accepts_the_uint32_value(self):
        self.run_case(r'''
event(16,0,1);event(0,0,0);event(46,6,0);
for(unsigned i=0;i<3;i++)assert(leo_wifi_session_qualify(live,2000000U)==0);
assert(state().link_up&&!state().fault&&auth_queries==1);
''', size=16, peer=9)

    def test_short_auth_reply_never_publishes(self):
        self.run_case(r'''
event(16,0,1);event(0,0,0);event(46,6,0);
for(unsigned i=0;i<3;i++)assert(leo_wifi_session_qualify(live,2000000U)==0);
assert(!state().link_up&&!state().fault&&auth_queries==1);
''', size=3, peer=9)

    def test_auth_query_error_never_publishes(self):
        self.run_case(r'''
event(16,0,1);event(0,0,0);event(46,6,0);
assert(leo_wifi_session_qualify(live,2000000U)==0);
assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up);
assert(leo_wifi_session_qualify(live,2000000U)==-19&&!state().link_up&&auth_queries==1);
''', rejected=True, peer=9)

    def test_expiry_during_auth_query_never_publishes(self):
        self.run_case(r'''
event(16,0,1);event(0,0,0);event(46,6,0);
assert(leo_wifi_session_qualify(live,2000000U)==0);
assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up);
S.ns+=29500000000ULL;
assert(leo_wifi_session_qualify(live,2000000U)==0);
assert(!state().link_up&&!state().association&&state().association_result==-2&&auth_queries==1);
''', delay=1100000000, peer=9)

    def test_disconnect_or_peer_change_during_auth_reply_invalidates_epoch(self):
        for event_type in (12,0):
            with self.subTest(event_type=event_type):
                self.run_case(r'''
event(16,0,1);event(0,0,0);event(46,6,0);
for(unsigned i=0;i<3;i++)assert(leo_wifi_session_qualify(live,2000000U)==0);
assert(!state().link_up&&!state().fault&&auth_queries==1);
''', peer=9, interrupt=event_type)

    def test_disconnect_before_auth_query_discards_all_phases(self):
        self.run_case(r'''
event(16,0,1);event(0,0,0);event(46,6,0);
assert(leo_wifi_session_qualify(live,2000000U)==0);
assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up);
event(12,0,0);
assert(leo_wifi_session_qualify(live,2000000U)==0&&!state().link_up&&auth_queries==0);
''', peer=9)


if __name__ == '__main__':
    unittest.main()
