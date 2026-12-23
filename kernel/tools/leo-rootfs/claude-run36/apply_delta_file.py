"""Apply a rootfs byte delta in place to a plain ROOTFS.HFS file (e.g. on the mounted microSD).
Verifies full input hash, every old byte, then full output hash. usage: apply_delta_file.py ROOTFS.HFS DELTA.json"""
import sys,json,hashlib,os
path,dp=sys.argv[1:3];d=json.load(open(dp))
def h():
    x=hashlib.sha256()
    with open(path,'rb') as f:
        while True:
            b=f.read(1<<22)
            if not b:break
            x.update(b)
    return x.hexdigest()
assert os.path.getsize(path)==d['bytes'],'size mismatch'
cur=h()
if cur==d['output_sha256']:print('already applied',cur);sys.exit(0)
assert cur==d['input_sha256'],'input rootfs hash mismatch: '+cur
with open(path,'r+b') as f:
    for p in d['patches']:
        old=bytes.fromhex(p['old']);f.seek(p['offset']);assert f.read(len(old))==old,'old bytes mismatch at %x'%p['offset']
    for p in d['patches']:
        f.seek(p['offset']);f.write(bytes.fromhex(p['new']))
    f.flush();os.fsync(f.fileno())
out=h();assert out==d['output_sha256'],'output hash mismatch: '+out;print('ROOTFS verified',out)
