"""Behavioral tests for the offline image verifier; no guest or kernel is changed."""
import hashlib
import json
import os
from pathlib import Path
import struct
import unittest

from provider import VerificationError, verify_image

# Test fixture: hand-laid-out ARM Mach-O, two code pages, three superblob slots.
# Mutations exercise validation branches, rather than accepting by fixture name.
def fixture(entitlements=b'<plist version="1.0"><dict><key>platform-application</key><true/><key>seatbelt-profiles</key><array><string>TestProfile</string></array></dict></plist>'):
    image = bytearray(5000)
    struct.pack_into("<7I", image, 0, 0xfeedface, 12, 9, 2, 1, 16, 0)
    struct.pack_into("<4I", image, 28, 0x1d, 16, 5000, 0)
    identifier = b"test.identity\0"
    requirements = struct.pack(">II", 0xfade0c01, 8)
    ent = struct.pack(">II", 0xfade7171, 8 + len(entitlements)) + entitlements
    cd = bytearray(48 + len(identifier) + 5*20 + 2*20)
    ho = 48 + len(identifier) + 5*20
    struct.pack_into(">9I4BII", cd, 0, 0xfade0c02, len(cd), 0x20100, 2,
                     ho, 48, 5, 2, 5000, 20, 1, 0, 12, 0, 0)
    cd[48:48+len(identifier)] = identifier
    cd[ho-5*20:ho-4*20] = hashlib.sha1(ent).digest()
    cd[ho-2*20:ho-20] = hashlib.sha1(requirements).digest()
    total = 36 + len(cd) + len(requirements) + len(ent)
    struct.pack_into("<I", image, 40, total)
    cd[ho:ho+20] = hashlib.sha1(image[:4096]).digest()
    cd[ho+20:ho+40] = hashlib.sha1(image[4096:5000]).digest()
    sb = bytearray(struct.pack(">III", 0xfade0cc0, total, 3))
    sb += struct.pack(">6I", 0, 36, 2, 36+len(cd), 5, 36+len(cd)+len(requirements))
    sb += cd + requirements + ent
    image += sb
    pin = {"image_sha256": hashlib.sha256(image).hexdigest(),
           "cdhash": hashlib.sha1(cd).hexdigest(), "identifier": "test.identity",
           "entitlements_sha1": hashlib.sha1(ent).hexdigest(),
           "entitlements_length": len(ent), "allowed_uids": [501]}
    return bytes(image), pin

class VerifierTests(unittest.TestCase):
    def setUp(self):
        self.image, self.pin = fixture()

    def reject(self, data, reason, pin=None, uid=501):
        with self.assertRaisesRegex(VerificationError, reason):
            verify_image(data, self.pin if pin is None else pin, uid=uid)

    def mutate(self, offset, fmt, value):
        data = bytearray(self.image)
        struct.pack_into(fmt, data, offset, value)
        return bytes(data)

    def test_exact_code_pages_and_typed_metadata_are_verified(self):
        try:
            record = verify_image(self.image, self.pin, uid=501)
        except VerificationError as error:
            self.fail(str(error))
        self.assertEqual(record.identifier, "test.identity")
        self.assertEqual(record.code_pages, 2)
        self.assertIs(record.entitlements["platform-application"], True)
        self.assertEqual(record.entitlements["seatbelt-profiles"], ("TestProfile",))

    def test_changed_page_rejects_with_original_cd_and_blob_intact(self):
        for offset in (100, 4096, 4999):
            data = bytearray(self.image); data[offset] ^= 1
            self.reject(bytes(data), "code page")

    def test_cdhash_is_a_trust_pin_not_a_successful_parse(self):
        pin = dict(self.pin, cdhash="00"*20)
        self.reject(self.image, "CodeDirectory pin", pin)

    def test_unapproved_identifier_rejects(self):
        self.reject(self.image, "identifier pin", dict(self.pin, identifier="other"))

    def test_blob_hash_and_length_are_both_pinned(self):
        self.reject(self.image, "entitlements pin", dict(self.pin, entitlements_sha1="00"*20))
        self.reject(self.image, "entitlements pin", dict(self.pin, entitlements_length=8))

    def test_full_image_digest_covers_unsigned_signature_and_tail(self):
        data = self.image + b"x"
        self.reject(data, "signature extent")
        self.reject(self.image, "image pin", dict(self.pin, image_sha256="00"*32))

    def test_uid_is_checked_and_bool_is_not_an_integer_uid(self):
        for uid in (0, 502, True, -1):
            self.reject(self.image, "UID", uid=uid)

    def test_immutable_output_cannot_promote_privilege(self):
        record = verify_image(self.image, self.pin, uid=501)
        with self.assertRaises(TypeError):
            record.entitlements["platform-application"] = False
        with self.assertRaises((AttributeError, TypeError)):
            record.identifier = "replacement"

    def test_non_arm32_or_non_executable_is_rejected(self):
        self.reject(self.mutate(4, "<I", 7), "ARM")
        self.reject(self.mutate(12, "<I", 6), "executable")

    def test_malformed_load_command_and_count_are_rejected(self):
        self.reject(self.mutate(32, "<I", 0), "load command")
        self.reject(self.mutate(16, "<I", 2), "load command")
        self.reject(self.mutate(20, "<I", 15), "load command")

    def test_duplicate_signature_command_rejects(self):
        data = bytearray(self.image)
        struct.pack_into("<II", data, 16, 2, 32)
        data[44:60] = data[28:44]
        self.reject(bytes(data), "duplicate signature")

    def test_signature_and_superblob_bounds_reject(self):
        self.reject(self.mutate(36, "<I", 0xfffffffc), "signature extent")
        self.reject(self.mutate(5004, ">I", 0xffffffff), "superblob")
        self.reject(self.mutate(5008, ">I", 0xffffffff), "superblob")
        self.reject(self.mutate(5016, ">I", 0), "slot bounds")

    def test_duplicate_and_overlapping_slots_reject(self):
        self.reject(self.mutate(5020, ">I", 0), "duplicate slot")
        self.reject(self.mutate(5024, ">I", 36), "overlapping")

    def test_code_directory_bounds_and_hash_format_reject(self):
        self.reject(self.mutate(5036+16, ">I", 1), "hash table")
        self.reject(self.mutate(5036+20, ">I", 0xffffffff), "identifier")
        self.reject(self.mutate(5036+36, "B", 32), "SHA1")
        self.reject(self.mutate(5036+37, "B", 2), "SHA1")
        self.reject(self.mutate(5036+39, "B", 0), "page size")
        self.reject(self.mutate(5036+44, ">I", 1), "scatter")
        self.reject(self.mutate(5036+32, ">I", 4999), "code coverage")

    def test_unsupported_code_directory_versions_reject(self):
        self.reject(self.mutate(5036+8, ">I", 0x20200), "version")

    def test_mismatched_special_slot_hash_rejects_before_metadata_parse(self):
        data = bytearray(self.image); data[-10] ^= 1
        # Original CD still approved; altered entitlement must match its special slot.
        self.reject(bytes(data), "special slot")

    def test_missing_required_entitlement_slot_rejects(self):
        data = bytearray(self.image); struct.pack_into(">I", data, 5028, 9)
        self.reject(bytes(data), "entitlements slot")

    def test_inconsistent_absent_entitlement_pin_rejects(self):
        self.reject(self.image, "entitlements pin", dict(self.pin, entitlements_sha1=None, entitlements_length=None))

    def test_duplicate_xml_keys_reject_even_when_explicitly_pinned(self):
        image, pin = fixture(b"<plist><dict><key>x</key><true/><key>x</key><false/></dict></plist>")
        self.reject(image, "duplicate entitlement key", pin)

    def test_wrong_native_entitlement_types_reject_even_when_pinned(self):
        for xml in (b"<plist><dict><key>platform-application</key><integer>1</integer></dict></plist>",
                    b"<plist><dict><key>seatbelt-profiles</key><array><true/></array></dict></plist>"):
            image, pin = fixture(xml); self.reject(image, "entitlement type", pin)

    def test_non_dict_and_invalid_xml_reject(self):
        for xml in (b"<plist><true/></plist>", b"<plist><dict>"):
            image, pin = fixture(xml); self.reject(image, "entitlement", pin)

    def test_excessively_nested_entitlements_reject_with_a_typed_error(self):
        xml = b"<plist><dict><key>x</key>" + b"<array>"*40 + b"<true/>" + b"</array>"*40 + b"</dict></plist>"
        image, pin = fixture(xml)
        self.reject(image, "entitlement depth", pin)

    def test_manifest_is_explicit_and_bounded(self):
        for field in ("cdhash", "identifier", "allowed_uids", "image_sha256"):
            pin = dict(self.pin); del pin[field]; self.reject(self.image, "manifest", pin)
        self.reject(self.image, "manifest", dict(self.pin, allowed_uids=[True]))
        self.reject(self.image, "manifest", dict(self.pin, cdhash="z"*40))

    def test_truncated_input_rejects_with_typed_error(self):
        for length in (0, 4, 27, 28, 43, 5000, len(self.image)-1):
            self.reject(self.image[:length], ".")

class OriginalArtifactTests(unittest.TestCase):
    @unittest.skipUnless(os.environ.get("LEO_PHOTOS_FIXTURES"), "set original extracts")
    def test_original_springboard_preserves_native_photo_access_without_grants(self):
        pins=json.loads((Path(__file__).parent/"approved-images.json").read_text())
        self.assertIn("SpringBoard",pins)
        data=(Path(os.environ["LEO_PHOTOS_FIXTURES"])/"SpringBoard").read_bytes()
        record=verify_image(data,pins["SpringBoard"],uid=501)
        self.assertEqual(record.entitlements["com.apple.private.tcc.allow"],
            ("kTCCServiceAddressBook","kTCCServiceCalendar","kTCCServiceReminders","kTCCServicePhotos"))
        self.assertNotIn("com.apple.private.tcc.manager",record.entitlements)
        self.assertNotIn("platform-application",record.entitlements)

    @unittest.skipUnless(os.environ.get("LEO_PHOTOS_FIXTURES"), "set original extracts")
    def test_original_assistivetouch_restores_only_its_native_metadata(self):
        pins = json.loads((Path(__file__).parent/"approved-images.json").read_text())
        self.assertIn("assistivetouchd", pins)
        data = (Path(os.environ["LEO_PHOTOS_FIXTURES"])/"assistivetouchd").read_bytes()
        record = verify_image(data, pins["assistivetouchd"], uid=501)
        self.assertEqual(record.identifier, "com.apple.assistivetouchd")
        self.assertEqual(dict(record.entitlements), {key:True for key in (
            "com.apple.accessibility.api", "com.apple.assistivetouch.daemon",
            "com.apple.hid.manager.user-access", "com.apple.private.hid.client.event-filter",
            "com.apple.private.hid.manager.client")})
        self.assertNotIn("platform-application", record.entitlements)
        for uid in (0,502):
            with self.assertRaisesRegex(VerificationError,"UID"):
                verify_image(data,pins["assistivetouchd"],uid=uid)

    @unittest.skipUnless(os.environ.get("LEO_PHOTOS_FIXTURES"), "set LEO_PHOTOS_FIXTURES to original extracts")
    def test_original_images_and_no_manufactured_tccd_entitlements(self):
        pins = json.loads((Path(__file__).parent/"approved-images.json").read_text())
        results = {name:verify_image((Path(os.environ["LEO_PHOTOS_FIXTURES"])/name).read_bytes(), pin, uid=501)
                   for name,pin in pins.items()}
        self.assertTrue(results["MobileSlideShow"].entitlements["platform-application"])
        self.assertNotIn("platform-application", results["assetsd"].entitlements)
        self.assertEqual(results["tccd"].entitlements, {})
        self.assertEqual([results[n].code_pages for n in ("MobileSlideShow","assetsd","tccd")], [99,28,10])

    @unittest.skipUnless(os.environ.get("LEO_PHOTOS_FIXTURES"), "set LEO_PHOTOS_FIXTURES to original extracts")
    def test_every_original_code_page_rejects_a_changed_byte(self):
        pins = json.loads((Path(__file__).parent/"approved-images.json").read_text())
        limits = {"MobileSlideShow": 0x62450, "assetsd": 0x1b430, "tccd": 0x90e0, "assistivetouchd": 223744, "SpringBoard":2746640}
        for name, pin in pins.items():
            original = (Path(os.environ["LEO_PHOTOS_FIXTURES"])/name).read_bytes()
            for page in range((limits[name]+4095)//4096):
                data = bytearray(original)
                data[min((page+1)*4096, limits[name])-1] ^= 1
                with self.subTest(image=name, page=page):
                    with self.assertRaisesRegex(VerificationError, "code page"):
                        verify_image(bytes(data), pin, uid=501)

if __name__ == "__main__":
    unittest.main()
