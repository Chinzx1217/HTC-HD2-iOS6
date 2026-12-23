"""Pinned Linux LINK/NDIS_LINK compatibility through real SDPCM production C.

The fixture models firmware responses and MMIO, not RF. Removing event18 from
subscription or normalization must fail at least one case here.
"""
import unittest
import test_qualification as qualification


class NdisLinkTests(unittest.TestCase):
    def run_case(self, name, replacement, case='wpa'):
        qualification.QualificationTests.run_case(self, name, replacement, case)

    @staticmethod
    def ndis_events(source):
        # Preserve event shape and peer; only use the second Linux event ID.
        return source.replace('netput(e+28,type,4);',
                              'netput(e+28,type==16U?18U:type,4);')

    def test_ndis_up_uses_current_ssid_bssid_and_wpa2_qualification(self):
        for security in ('open', 'wpa'):
            with self.subTest(security=security):
                self.run_case('ndis-up', self.ndis_events, security)

    def test_ndis_down_revokes_an_established_native_link(self):
        def down(source):
            point = 'else {assert(state().link_up&&state().link_generation==1);'
            return source.replace(point, point +
                'event(18,0,0);assert(!state().link_up&&!state().association&&'
                'state().link_generation==2);close_live();return 0;')
        self.run_case('ndis-down', down)

    def test_ndis_candidate_still_rejects_wrong_firmware_bssid(self):
        self.run_case('ndis-wrong-bssid', self.ndis_events, 'wrongbssid')

    def test_ndis_candidate_still_requires_successful_key_exchange(self):
        self.run_case('ndis-key-fail', self.ndis_events, 'keyfail')

    def test_firmware_event_subscription_requests_ndis_link(self):
        self.run_case('ndis-subscription', lambda s: s.replace(
            'assert(cap==27U&&b[54]==0x80);',
            'assert(cap==27U&&b[54]==0x80);assert(b[41]&4U);'))
