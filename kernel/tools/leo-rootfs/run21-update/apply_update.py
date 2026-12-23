#!/usr/bin/env python3
"""Create a separate, verified run21 build from the pinned run20 ROOTFS (Python 3.8+)."""
from pathlib import Path
import argparse, hashlib, json, os, shutil, sys
INPUT_SHA = 'a04c292bf6da78c50075c68343b931555d6959b891359887069282ec3b837c0a'
OUTPUT_SHA = 'f46e24a13d6f3a9ee204717ae39bb43caadf6da733ac6f34aaf8be48c43786eb'
ROOT_SIZE = 1782611968
PATCHES = [{'offset': 1160373004, 'old': '15f042ec', 'new': '01f036f8'}, {'offset': 1160519386, 'old': '844b8970f5eaf71bfe73d9db5e7dca1c3cb5003e', 'new': '0da85a93e3c723de80c333c87c77cad51542dd92'}]
BOOT_HASHES = {'XNU6/zImage': '57274af6806725ec852b6fcc341818988be4decf2e27bf438bdfe43a0764d696', 'XNU6/startup.txt': '2ed98b858b77c5f6e341a25e683c3be94290f5baff9651501d903cc3f7b1096b', 'XNU6/startup_CPU.txt': 'fa3ad85fc1714dbd879a17d2e4f68b2fc4507d42cb54947c706f6d64e95bc617', 'IOS7/BOOTLOG8.BIN': '2ff20dcb0b92d7f8d372391feb0baedc33e6bc9fa175d5fb644460bd32a914e3'}

def sha(path):
 h=hashlib.sha256()
 with Path(path).open('rb') as f:
  while True:
   data=f.read(4<<20)
   if not data:break
   h.update(data)
 return h.hexdigest()

def apply(source, output, bundle):
 source=Path(source).resolve();output=Path(output).absolute();bundle=Path(bundle).resolve()
 if output.exists() or output.is_symlink():raise ValueError('La cartella di destinazione esiste già: nessun file verrà sovrascritto.')
 if not output.parent.is_dir():raise ValueError('La cartella superiore della destinazione non esiste.')
 if not source.is_file() or source.stat().st_size!=ROOT_SIZE or sha(source)!=INPUT_SHA:
  raise ValueError('ROOTFS.HFS non è la run20 prevista: aggiornamento rifiutato.')
 d=json.loads((bundle/'rootfs-configd-delta.json').read_text())
 if (d.get('input_sha256'),d.get('output_sha256'),d.get('bytes'),d.get('patches'))!=(INPUT_SHA,OUTPUT_SHA,ROOT_SIZE,PATCHES):
  raise ValueError('La descrizione della patch non corrisponde alla build prevista.')
 if not BOOT_HASHES:raise ValueError('Manifesto boot mancante.')
 for name,expected in BOOT_HASHES.items():
  if sha(bundle/name)!=expected:raise ValueError('File boot alterato: '+name)
 with source.open('rb') as f:
  for p in PATCHES:
   before=bytes.fromhex(p['old']);after=bytes.fromhex(p['new'])
   if len(before)!=len(after) or p['offset']<0 or p['offset']+len(before)>ROOT_SIZE:raise ValueError('Intervallo patch invalido.')
   f.seek(p['offset'])
   if f.read(len(before))!=before:raise ValueError('Byte originali della patch non corrispondenti.')
 required=ROOT_SIZE+sum((bundle/n).stat().st_size for n in BOOT_HASHES)+(32<<20)
 if shutil.disk_usage(output.parent).free<required:raise ValueError('Servono circa 1,9 GB liberi per la nuova copia.')
 # No overwrite, unlink, rename or in-place change of the original source.
 output.mkdir();(output/'ios6').mkdir();target=output/'ios6/ROOTFS.HFS'
 with source.open('rb') as src,target.open('xb') as dst:
  shutil.copyfileobj(src,dst,4<<20)
 with target.open('r+b') as f:
  for p in PATCHES:
   before=bytes.fromhex(p['old']);f.seek(p['offset'])
   if f.read(len(before))!=before:raise ValueError('Copia non valida prima della patch; originale conservato.')
   f.seek(p['offset']);f.write(bytes.fromhex(p['new']))
  f.flush();os.fsync(f.fileno())
 if sha(target)!=OUTPUT_SHA:raise ValueError('Verifica finale ROOTFS fallita: non avviare questa copia.')
 for name,expected in BOOT_HASHES.items():
  dest=output/name;dest.parent.mkdir(parents=True,exist_ok=True)
  with (bundle/name).open('rb') as src,dest.open('xb') as dst:shutil.copyfileobj(src,dst)
  if sha(dest)!=expected:raise ValueError('Verifica finale boot fallita: '+name)
 with (output/'SHA256SUMS.txt').open('x') as f:
  for name,h in {'ios6/ROOTFS.HFS':OUTPUT_SHA,**BOOT_HASHES}.items():f.write(h+'  '+name+'\n')
 print('Build verificata in: '+str(output))
 print('Copia ios6, IOS7 e XNU6 nella radice della microSD. MAGLDR: AD SD Dir = XNU6, poi Boot AD SD.')
 print('La ROOTFS originale è conservata. Questa è una preparazione sul computer, non un aggiornamento avviato sul telefono.')

def main():
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('rootfs',type=Path,help='ROOTFS.HFS originale run20')
 p.add_argument('destinazione',type=Path,help='nuova cartella inesistente per le tre cartelle bootabili')
 a=p.parse_args()
 try:apply(a.rootfs,a.destinazione,Path(__file__).resolve().parent)
 except (ValueError,OSError,json.JSONDecodeError) as e:
  print('Aggiornamento interrotto: '+str(e),file=sys.stderr);return 1
 return 0
if __name__=='__main__':sys.exit(main())
