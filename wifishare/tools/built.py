"""built.py   after build_app.py: writes wifishare\\BUILT.json, the whole SHA-256 of every file of out\\WiFiShare.app, and prints them.
Refuses when the app is older than its sources."""
import hashlib
import json
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
APP = HERE / 'out' / 'WiFiShare.app'
files = {q.relative_to(APP).as_posix(): q for q in APP.rglob('*') if q.is_file()}
source = max(q.stat().st_mtime for q in (HERE / 'app').iterdir())
if files['WiFiShare'].stat().st_mtime < source:
    raise SystemExit('STOP: the app is older than its sources, run build_app.py first')
if files['page.html'].read_bytes() != (HERE / 'app' / 'page.html').read_bytes():
    raise SystemExit('STOP: page.html is not the one of the sources')
new = {p: hashlib.sha256(q.read_bytes()).hexdigest() for p, q in sorted(files.items())}
(HERE / 'BUILT.json').write_text(json.dumps(new, indent=1), encoding='utf-8')
for p, h in new.items():
    print(p, h, files[p].stat().st_size)
