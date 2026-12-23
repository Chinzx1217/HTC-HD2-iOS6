"""Create explicit HD2WIFI.CFG locally; no device/network access or logging of keys."""
import argparse,getpass,hashlib,os
from pathlib import Path
def config_bytes(ssid,passphrase,*,open_network=False):
 if type(ssid)is not bytes or not 1<=len(ssid)<=32:raise ValueError('SSID must be1..32bytes')
 first=b'SSID_HEX='+ssid.hex().encode()+b'\n'
 if open_network:
  if passphrase is not None:raise ValueError('open network cannot carry a password')
  return first+b'SECURITY=OPEN\n'
 if type(passphrase)is not str or not 8<=len(passphrase)<=63 or any(not 32<=ord(c)<=126 for c in passphrase):raise ValueError('WPA2 passphrase must be8..63 printableASCII characters')
 pmk=hashlib.pbkdf2_hmac('sha1',passphrase.encode('ascii'),ssid,4096,32)
 return first+b'SECURITY=WPA2_PSK\nPMK_HEX='+pmk.hex().encode()+b'\n'
def write_new(path,data):
 fd=os.open(path,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
 with os.fdopen(fd,'wb')as f:f.write(data)
def main():
 p=argparse.ArgumentParser();g=p.add_mutually_exclusive_group(required=True);g.add_argument('--ssid');g.add_argument('--ssid-hex');p.add_argument('--open',action='store_true',dest='open_network');p.add_argument('--output',type=Path,required=True);a=p.parse_args()
 ssid=bytes.fromhex(a.ssid_hex)if a.ssid_hex is not None else a.ssid.encode('utf-8')
 pw=None if a.open_network else getpass.getpass('WPA2 password (local input, not logged): ')
 data=config_bytes(ssid,pw,open_network=a.open_network);write_new(a.output,data)
 print('Configuration created; network and hardware are not tested by this tool.')
if __name__=='__main__':main()
