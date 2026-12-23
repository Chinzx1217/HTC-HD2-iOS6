"""Restore the original image-format data at the native Photos fallback path.

No binaries, TCC database, entitlements or unrelated device capabilities are
changed. The complete preserved source is approved before parsing.
"""
import hashlib,plistlib
SOURCE_SHA256='dd7365d25ebb33c49b1504cfae61c59812012cf1152c888a07b403c9fda48844'
SOURCE_BYTES=49541
TARGET='/System/Library/Lockdown/Checkpoint.xml'
def prepare(source):
 if type(source)is not bytes or len(source)!=SOURCE_BYTES or hashlib.sha256(source).hexdigest()!=SOURCE_SHA256:
  raise ValueError('unapproved original CoreServices Checkpoint.xml')
 value=plistlib.loads(source);specifications=value.get('ImageSpecifications')
 if type(specifications)is not list or len(specifications)!=24:raise ValueError('original image specification layout')
 ids=set()
 for i in range(0,len(specifications),2):
  key,spec=specifications[i:i+2]
  if type(key)is not str or type(spec)is not dict or key!=str(spec.get('FormatId')) or key in ids:
   raise ValueError('original image specification identity')
  ids.add(key)
  if any(type(spec.get(k))is not int or not 0<spec[k]<=8192 for k in ('RenderWidth','RenderHeight')):
   raise ValueError('original image specification dimensions')
 # Copy only the static image data used by PLAssetFormats; the source also
 # contains unrelated hardware capabilities that must not be advertised.
 return plistlib.dumps({'ImageSpecifications':specifications},fmt=plistlib.FMT_XML,sort_keys=True)
