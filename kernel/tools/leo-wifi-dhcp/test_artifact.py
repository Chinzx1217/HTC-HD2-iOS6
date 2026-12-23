#!/usr/bin/env python3
"""Read-only checks of the produced owned ARM executable, never execute it."""
from pathlib import Path
import argparse,hashlib,importlib.util,json,plistlib,struct,sys
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
spec=importlib.util.spec_from_file_location("legacy",HERE.parent/"leo-rootfs/audio-unavailable/legacy_sign.py")
legacy=importlib.util.module_from_spec(spec);spec.loader.exec_module(legacy)
def check(artifact):
 folder=Path(artifact).resolve();data=(folder/"leo-wifi-dhcp").read_bytes();report=json.loads((folder/"BUILD.json").read_text())
 assert struct.unpack_from("<4I",data)==(0xfeedface,12,9,2)
 assert struct.unpack_from("<I",data,24)[0]&0x200000
 assert hashlib.sha256(data).hexdigest()==report["sha256"]
 assert hashlib.sha256(data).hexdigest()=="a2e19691fdd0c9a3f1c9098d279c674a5f360b2ee51318048d0da30b1e0b7d92","unapproved owned-helper bytes"
 info=legacy.verify_legacy(data)
 assert info["identifier"]=="org.htcleo.wifi-dhcp" and info["flags"]==2 and info["special"]==0
 assert set(info["blobs"])=={0,65536} and info["cms"]==struct.pack(">II",0xfade0b01,8)
 assert hashlib.sha1(info["blobs"][0]).hexdigest()==report["cdhash"]
 assert hashlib.sha1(info["blobs"][0]).hexdigest()=="eb982be03c6fa07760c628069037d656affef8a0","unapproved owned-helper CodeDirectory"
 text_vm=text_file=None;symtab=None;main_offset=None;loads=[];entry=None
 for c,p,n in legacy.commands(data):
  if c==1 and data[p+8:p+24].rstrip(b"\0")==b"__TEXT":
   text_vm=struct.unpack_from("<I",data,p+24)[0];text_file=struct.unpack_from("<I",data,p+32)[0]
  if c==2:symtab=struct.unpack_from("<4I",data,p+8)
  if c==0x80000028:main_offset=struct.unpack_from("<Q",data,p+8)[0]
  if c==0x25:assert struct.unpack_from("<I",data,p+8)[0]==0x60000
  if c==12:
   q=p+struct.unpack_from("<I",data,p+8)[0];loads.append(data[q:data.index(0,q)].decode())
 assert loads==report["loads"] and len(loads)==3
 so,ns,stro,_=symtab
 for i in range(ns):
  ix,t,se,desc,val=struct.unpack_from("<IBBHI",data,so+12*i)
  name=data[stro+ix:data.index(0,stro+ix)].decode()
  if name=="_leo_dhcp_start":entry=val
 assert entry==text_vm+main_offset-text_file and not(entry&1),"ARM entry wrapper, not raw C-main return"
 assert bytes.fromhex(report["ipconfig_sha256"])in data
 job=plistlib.loads((folder/"com.htcleo.wifi-dhcp.plist").read_bytes())
 assert job["Label"]=="com.htcleo.wifi-dhcp" and job["UserName"]=="root"
 assert job["ProgramArguments"]==["/usr/local/libexec/leo-wifi-dhcp"]
 assert job["KeepAlive"] is True and job["ThrottleInterval"]==30
 assert not any("Entitlement" in k or "Sandbox" in k for k in job)
 assert report["helper_executed"] is False and report["rootfs_modified"] is False
 print("PASS owned ARMv7 iOS6 PIE entry, pinned bytes/imports, all ad-hoc pages, no entitlements, launchdaemon contract")
if __name__=="__main__":
 p=argparse.ArgumentParser(description=__doc__);p.add_argument("artifact_directory");check(p.parse_args().artifact_directory)
