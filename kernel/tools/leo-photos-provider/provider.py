"""Offline, locally pinned image verification. This is not a kernel AMFI service.

Only the thin ARM32, SHA1, 4 KiB, nonscatter CodeDirectory format observed in the
reviewed iOS 6 extracts is supported. No Apple CMS/signature claim is made.
Callers must supply a separately approved manifest, never one made from the
untrusted image being checked. This module cannot authenticate a live process.
"""
from dataclasses import dataclass
import hashlib
import hmac
import plistlib
import struct
from types import MappingProxyType
import xml.etree.ElementTree as ET

class VerificationError(ValueError):
    """Malformed, unsupported, or unapproved input; no metadata may be used."""

@dataclass(frozen=True)
class VerifiedImage:
    identifier: str
    cdhash: str
    image_sha256: str
    code_pages: int
    entitlements: object

def _require(condition, reason):
    if not condition:
        raise VerificationError(reason)

def _digest_matches(data, expected, algorithm):
    return hmac.compare_digest(hashlib.new(algorithm, data).hexdigest(), expected)

def _manifest(pin):
    _require(type(pin) is dict, "manifest must be an explicit dictionary")
    keys = {"image_sha256", "cdhash", "identifier", "entitlements_sha1",
            "entitlements_length", "allowed_uids"}
    _require(set(pin) == keys, "manifest fields")
    for key, length in (("image_sha256", 64), ("cdhash", 40)):
        _require(type(pin[key]) is str and len(pin[key]) == length
                 and all(c in "0123456789abcdef" for c in pin[key]), "manifest digest")
    _require(type(pin["identifier"]) is str and 0 < len(pin["identifier"]) <= 255
             and "\0" not in pin["identifier"], "manifest identifier")
    uids = pin["allowed_uids"]
    _require(type(uids) is list and 0 < len(uids) <= 32
             and all(type(x) is int and 0 <= x <= 0xffffffff for x in uids),
             "manifest UID constraints")
    digest, length = pin["entitlements_sha1"], pin["entitlements_length"]
    _require((digest is None and length is None) or
             (type(digest) is str and len(digest) == 40
              and all(c in "0123456789abcdef" for c in digest)
              and type(length) is int and 8 <= length <= 65536), "manifest entitlements")

def _signature(image):
    _require(len(image) >= 28, "truncated Mach-O")
    magic, cpu, subtype, filetype, count, size, flags = struct.unpack_from("<7I", image)
    _require(magic == 0xfeedface and cpu == 12, "requires thin ARM32")
    _require(filetype == 2, "requires executable")
    end = 28 + size
    _require(0 < count <= 1024 and count*8 <= size and end <= len(image),
             "load command bounds")
    position, signature = 28, None
    for _ in range(count):
        _require(position + 8 <= end, "load command bounds")
        command, length = struct.unpack_from("<II", image, position)
        _require(length >= 8 and length % 4 == 0 and position + length <= end,
                 "load command bounds")
        if command == 0x1d:
            _require(signature is None, "duplicate signature command")
            _require(length == 16, "signature load command size")
            signature = struct.unpack_from("<II", image, position + 8)
        position += length
    _require(position == end, "load command extent")
    _require(signature is not None, "missing signature command")
    offset, length = signature
    _require(offset >= end and length >= 12 and offset + length == len(image),
             "signature extent")
    return offset, image[offset:]

def _slots(signature):
    magic, length, count = struct.unpack_from(">III", signature)
    _require(magic == 0xfade0cc0 and 12 <= length <= len(signature)
             and 0 < count <= 16 and 12+count*8 <= length, "superblob bounds/type")
    _require(len(signature)-length <= 31 and not any(signature[length:]),
             "superblob padding")
    table_end = 12+count*8
    slots, ranges = {}, []
    for index in range(count):
        kind, offset = struct.unpack_from(">II", signature, 12+index*8)
        _require(kind not in slots, "duplicate slot")
        _require(table_end <= offset <= length-8, "slot bounds")
        blob_length = struct.unpack_from(">I", signature, offset+4)[0]
        _require(blob_length >= 8 and offset+blob_length <= length, "slot bounds")
        _require(all(offset+blob_length <= a or offset >= b for a,b in ranges),
                 "overlapping slots")
        slots[kind] = signature[offset:offset+blob_length]
        ranges.append((offset, offset+blob_length))
    _require(0 in slots, "missing CodeDirectory")
    return slots

def _directory(cd, signature_offset):
    _require(len(cd) >= 48, "CodeDirectory bounds")
    (magic, length, version, flags, hash_offset, ident_offset, special_count,
     code_count, code_limit, hash_size, hash_type, spare1, page_bits,
     spare2, scatter) = struct.unpack_from(">9I4BII", cd)
    _require(magic == 0xfade0c02 and length == len(cd), "CodeDirectory type/length")
    _require(version == 0x20100, "unsupported CodeDirectory version")
    _require(hash_size == 20 and hash_type == 1, "requires SHA1 slots")
    _require(page_bits == 12, "requires 4 KiB page size")
    _require(scatter == 0, "scatter is unsupported")
    _require(spare1 == 0 and spare2 == 0, "CodeDirectory reserved fields")
    first_hash = hash_offset-special_count*20
    _require(0 <= special_count <= 16 and first_hash >= 48
             and hash_offset+code_count*20 == len(cd), "CodeDirectory hash table")
    _require(48 <= ident_offset < first_hash, "CodeDirectory identifier bounds")
    nul = cd.find(b"\0", ident_offset, first_hash)
    _require(nul != -1 and 0 < nul-ident_offset <= 255, "CodeDirectory identifier bounds")
    try:
        identifier = cd[ident_offset:nul].decode("utf-8", errors="strict")
    except UnicodeError as error:
        raise VerificationError("CodeDirectory identifier encoding") from error
    _require(code_limit == signature_offset and code_count == (code_limit+4095)//4096,
             "CodeDirectory code coverage")
    return identifier, hash_offset, special_count, code_count, code_limit

def _freeze(value):
    if type(value) is dict:
        return MappingProxyType({key:_freeze(item) for key,item in value.items()})
    if type(value) is list:
        return tuple(_freeze(item) for item in value)
    _require(type(value) in (str, bool, int), "unsupported entitlement type")
    return value

def _entitlements(blob):
    # Reject ambiguity before plistlib (which otherwise keeps the last duplicate).
    xml = blob[8:]
    _require(b"<!ENTITY" not in xml, "entitlement entity declaration")
    try:
        root = ET.fromstring(xml)
        _require(root.tag == "plist" and len(root) == 1 and root[0].tag == "dict",
                 "entitlement dictionary required")
        pending = [(root, 0)]
        while pending:
            node, depth = pending.pop()
            _require(depth <= 32, "entitlement depth limit")
            pending.extend((child, depth+1) for child in node)
        for dictionary in root.iter("dict"):
            children = list(dictionary)
            _require(len(children) % 2 == 0, "entitlement dictionary shape")
            seen = set()
            for index in range(0, len(children), 2):
                key = children[index]
                _require(key.tag == "key" and key.text is not None,
                         "entitlement dictionary key")
                _require(key.text not in seen, "duplicate entitlement key")
                seen.add(key.text)
        values = plistlib.loads(xml)
    except (ET.ParseError, plistlib.InvalidFileException, ValueError, TypeError) as error:
        if isinstance(error, VerificationError):
            raise
        raise VerificationError("invalid entitlement XML") from error
    _require(type(values) is dict, "entitlement dictionary required")
    for key in ("platform-application", "checklessPersistentURLTranslation",
                "com.apple.private.tcc.manager"):
        _require(key not in values or type(values[key]) is bool, "native entitlement type")
    for key in ("seatbelt-profiles", "com.apple.private.tcc.allow"):
        _require(key not in values or
                 (type(values[key]) is list and all(type(x) is str for x in values[key])),
                 "native entitlement type")
    return _freeze(values)

def verify_image(image, manifest, *, uid):
    """Return immutable metadata only after exact pins AND every code page match.

    uid is a supplied offline constraint, not a process credential lookup.
    Mutable bytearrays are refused. The manifest is supplied by the local trust
    authority and must not be concurrently edited during verification.
    """
    _manifest(manifest)
    _require(type(uid) is int and uid in manifest["allowed_uids"], "unapproved UID")
    _require(type(image) is bytes and 0 < len(image) <= 16*1024*1024, "image bounds/type")
    signature_offset, signature = _signature(image)
    slots = _slots(signature)
    cd = slots[0]
    identifier, ho, ns, count, limit = _directory(cd, signature_offset)
    _require(_digest_matches(cd, manifest["cdhash"], "sha1"), "CodeDirectory pin mismatch")
    _require(identifier == manifest["identifier"], "identifier pin mismatch")
    for slot, blob in slots.items():
        if 0 < slot <= ns:
            expected = cd[ho-slot*20:ho-(slot-1)*20]
            _require(hmac.compare_digest(hashlib.sha1(blob).digest(), expected),
                     "special slot hash mismatch")
    ent = slots.get(5)
    _require(ent is not None or ns < 5 or not any(cd[ho-100:ho-80]),
             "missing entitlements slot")
    if ent is None:
        _require(manifest["entitlements_sha1"] is None
                 and manifest["entitlements_length"] is None, "entitlements pin mismatch")
        entitlements = MappingProxyType({})
    else:
        _require(ns >= 5 and struct.unpack_from(">I", ent)[0] == 0xfade7171,
                 "entitlements slot type")
        _require(len(ent) == manifest["entitlements_length"]
                 and manifest["entitlements_sha1"] is not None
                 and _digest_matches(ent, manifest["entitlements_sha1"], "sha1"),
                 "entitlements pin mismatch")
        entitlements = _entitlements(ent)
    _require(set(slots) <= {0, 2, 5, 65536}, "unsupported signature slot")
    for page in range(count):
        start = page*4096
        expected = cd[ho+page*20:ho+(page+1)*20]
        _require(hmac.compare_digest(hashlib.sha1(image[start:min(start+4096,limit)]).digest(),
                                     expected), "code page hash mismatch: "+str(page))
    _require(_digest_matches(image, manifest["image_sha256"], "sha256"), "image pin mismatch")
    return VerifiedImage(identifier, manifest["cdhash"], manifest["image_sha256"],
                         count, entitlements)
