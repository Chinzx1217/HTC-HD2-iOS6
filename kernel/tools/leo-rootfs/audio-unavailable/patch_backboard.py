"""Update only the exact approved SpringBoard code identity, retain audit/entitlement checks."""
import hashlib
import legacy_sign,patch_springboard
INPUT_SHA='90c5c18ea38813fc99c4a52de933fedf8c5d07a2b2a580738b1bf45b7e233058'
OLD_CDHASH=bytes.fromhex('a8d11673e9823b381811fccbc79e0e6919abf232')
NEW_SB_SHA='92a545e0e9b19509092e57ab847f2f0a5b5c123385a73c100036671d64ca5368'
NEW_CDHASH=bytes.fromhex('468cde2ce76d567836aba6161881efd463b77990')
PIN_OFFSET=0x1300
def patch(original,springboard):
 if hashlib.sha256(original).hexdigest()!=INPUT_SHA:raise ValueError('not pinned backboardd')
 if hashlib.sha256(springboard).hexdigest()!=NEW_SB_SHA:raise ValueError('not exact approved SpringBoard')
 sb=legacy_sign.verify_legacy(springboard)
 if hashlib.sha1(sb['blobs'][0]).digest()!=NEW_CDHASH:raise ValueError('unexpected approved CDHash')
 before=legacy_sign.verify_legacy(original)
 if original.count(OLD_CDHASH)!=1 or original[PIN_OFFSET:PIN_OFFSET+20]!=OLD_CDHASH:raise ValueError('original identity pin mismatch')
 out=bytearray(original);out[PIN_OFFSET:PIN_OFFSET+20]=NEW_CDHASH;out=legacy_sign.rehash_existing(out);after=legacy_sign.verify_legacy(out)
 if before['identifier']!=after['identifier'] or any(after['blobs'].get(k)!=v for k,v in before['blobs'].items() if k):raise ValueError('protected signing metadata changed')
 return out
