"""Private Leo firmware payload assembly; no RF settings invented or merged.

The caller explicitly selects a stable locally administered unicast identity.
It is port configuration, not measured handset/manufacturer identity. Only the
pinned historical CM/stock-RUU Leo firmware and unmodified HTC Linux board table are accepted.
No transfer, execution, association, CMS validation or redistribution claim.
"""
from pathlib import Path
import argparse,hashlib,json,re,secrets
FIRMWARE_SHA='de2aab526178827aa073cade0f26fbee367c2b63dfe4c11bb42553c2422a52b1'
FIRMWARE_PROFILES={
 'cm':{'sha256':FIRMWARE_SHA,'bytes':238296,'version':'4.218.161.0','version_offset':160021,'sup_wpa_string_present':False},
 'stock-ruu':{'sha256':'e872f540138887d690b368b8931495cfb5684a395950753d5f889b917b38862f','bytes':251976,'version':'4.218.93.0','version_offset':176625,'sup_wpa_string_present':True},
}
BOARD_SHA='3c18244764cd756bd7245caffcfea4b092c01182e2e2ee68b1ef016fb7000dbd'
KIND='locally-administered-port-configuration'
def require(ok,message):
 if not ok:raise ValueError(message)
def mac_bytes(mac):
 require(type(mac)is str and re.fullmatch(r'[0-9a-fA-F]{2}(?::[0-9a-fA-F]{2}){5}',mac),'canonical MAC syntax required')
 b=bytes.fromhex(mac.replace(':',''));require(b[0]&3==2,'explicit local/unicast MAC policy required');return b
def identity(path):
 path=Path(path)
 if path.exists():
  data=json.loads(path.read_text());require(type(data)is dict and set(data)=={'version','kind','mac'} and type(data['version'])is int and data['version']==1 and data['kind']==KIND,'invalid existing port identity; never replace silently');mac_bytes(data['mac']);return data
 b=bytearray(secrets.token_bytes(6));b[0]=(b[0]|2)&254;data={'version':1,'kind':KIND,'mac':':'.join('%02x'%v for v in b)}
 # Exclusive creation preserves a concurrently installed identity, never overwrites.
 try:
  with path.open('x')as f:f.write(json.dumps(data,indent=2)+'\n')
 except FileExistsError:return identity(path)
 return data
def build(firmware,board,mac,firmware_profile='cm'):
 require(type(firmware_profile)is str and firmware_profile in FIRMWARE_PROFILES,'unknown firmware profile')
 profile=FIRMWARE_PROFILES[firmware_profile]
 require(type(firmware)is bytes and len(firmware)==profile['bytes'] and hashlib.sha256(firmware).hexdigest()==profile['sha256'],'not pinned Leo firmware for '+firmware_profile)
 version=profile['version'].encode()+b'\0';offset=profile['version_offset']
 require(firmware[offset:offset+len(version)]==version,'pinned firmware version proof mismatch')
 require((b'sup_wpa\0'in firmware)==profile['sup_wpa_string_present'],'pinned supplicant string evidence mismatch')
 require(type(board)is bytes and len(board)==633 and hashlib.sha256(board).hexdigest()==BOARD_SHA,'not unmodified pinned Linux Leo board')
 address=mac_bytes(mac);entries=board.splitlines();seen=set()
 for row in entries:
  require(b'='in row and all(32<=v<=126 for v in row),'invalid board row')
  key,value=row.split(b'=',1);require(key and value and key not in seen and key!=b'macaddr','duplicate or existing MAC assignment');seen.add(key)
 # Exactly Linux nvs_mac_addr prefix + all original board entries in original order.
 nvram=b'macaddr='+mac.lower().encode()+b'\0'+b'\0'.join(entries)+b'\0\0'
 require(len(nvram)<2048,'NVRAM limit')
 return {'firmware':firmware,'nvram':nvram,'mac':address,'policy':2,'firmware_profile':firmware_profile}
def render(p):
 def array(name,blob):
  return 'static const unsigned char '+name+'[] = {\n'+''.join(' '+','.join('0x%02x'%v for v in blob[i:i+16])+',\n'for i in range(0,len(blob),16))+'};\n'
 return '/* Generated private pinned Leo payload; LOCALLY ADMINISTERED port address. */\n'+array('leo_wifi_port_firmware',p['firmware'])+array('leo_wifi_port_nvram',p['nvram'])+array('leo_wifi_port_mac',p['mac'])
def main():
 a=argparse.ArgumentParser();a.add_argument('--firmware-profile',choices=tuple(FIRMWARE_PROFILES),default='cm');a.add_argument('--firmware',type=Path,required=True);a.add_argument('--board',type=Path,required=True);a.add_argument('--identity',type=Path,required=True);a.add_argument('--output',type=Path,required=True);a.add_argument('--manifest',type=Path,required=True);o=a.parse_args()
 require(not o.output.exists() and not o.manifest.exists(),'preserve existing payload outputs')
 # A stock-RUU rebuild must reuse the existing port identity, never create a
 # second address merely because a different firmware image was selected.
 if o.firmware_profile=='stock-ruu':require(o.identity.is_file(),'stock-ruu requires the existing PORT-IDENTITY file')
 ident=identity(o.identity);p=build(o.firmware.read_bytes(),o.board.read_bytes(),ident['mac'],o.firmware_profile);text=render(p)
 profile=FIRMWARE_PROFILES[o.firmware_profile]
 with o.output.open('x')as f:f.write(text)
 m={'firmware_profile':o.firmware_profile,'firmware_version':profile['version'],'firmware_version_offset':profile['version_offset'],'sup_wpa_string_present':profile['sup_wpa_string_present'],'sup_wpa_runtime_verified':False,'firmware_sha256':profile['sha256'],'board_text_sha256':BOARD_SHA,'nvram_sha256':hashlib.sha256(p['nvram']).hexdigest(),'header_sha256':hashlib.sha256(text.encode()).hexdigest(),'firmware_bytes':len(p['firmware']),'nvram_bytes':len(p['nvram']),'identity':ident,'mac_policy':p['policy'],'rf_values_changed':False,'hardware_mac_measured':False,'firmware_executed':False,'network_connected':False}
 with o.manifest.open('x')as f:f.write(json.dumps(m,indent=2)+'\n')
 print(json.dumps(m,indent=2))
if __name__=='__main__':main()
