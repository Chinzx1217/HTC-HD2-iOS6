"""Windows installer for the HTC HD2 Mobile Data settings update."""
import argparse
from pathlib import Path
import os
import subprocess
import sys
import uuid

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("card", help="SD card drive or a local rehearsal folder")
parser.add_argument("--write", action="store_true", help="apply changes after checking")
parser.add_argument("--undo", type=Path, help="use the undo journal from this update")
args = parser.parse_args()
root = Path(args.card + "\\" if len(args.card) == 2 and args.card[1] == ":" else args.card).resolve()
base = root / "ios6" / "ROOTFS.HFS"
if not (root / "XNUNEW" / "zImage").is_file() or not base.is_file():
    sys.exit("Expected XNUNEW/zImage and ios6/ROOTFS.HFS.")
if (root / "HD2DATA.BIN").exists():
    sys.exit("Unexpected storage location. No change made.")
here = Path(__file__).resolve().parent
package = here if (here / "cell").is_dir() else here.parents[1]
storage = (base.parent / "HD2DATA.BIN").is_file()
target = root.drive if root == Path(root.anchor) else str(base)
into = package / "cell/calls/card/into_storage.py"
page = package / "cydia/apn/card_page.py"
python = [sys.executable, "-B"]
env = os.environ.copy()
env.pop("HD2_UNDO", None)
if args.undo:
    journal = args.undo.resolve(strict=True)
    cmd = [into, "undo", journal, target] if storage else [package / "tools/undo.py", journal, base]
else:
    cmd = [into, "run", page, target] if storage else [page, target]
if args.write and not args.undo:
    subprocess.run(python + cmd, check=True, env=env)
    journal = here / ("settings-undo-" + uuid.uuid4().hex + ".bin")
    if journal.drive == root.drive and root == Path(root.anchor):
        sys.exit("Extract the update to your PC before writing the card.")
    env["HD2_UNDO"] = str(journal)
subprocess.run(python + cmd + (["--write"] if args.write else []), check=True, env=env)
if args.write and not args.undo:
    env.pop("HD2_UNDO", None)
    verify = subprocess.run(python + cmd, check=True, env=env, capture_output=True, text=True)
    if "already installed" not in verify.stdout:
        sys.exit("Could not confirm the five installed files.")
    print("All five settings files match.", flush=True)
    if journal.exists():
        print("Undo journal:", journal)
