"""held(): is out\\BUILD.lock in the way? Only its owner can say no: HD2_LOCK_AGREED = the text of exactly that lock, set when its owner
has allowed single idle compiles that only read the tree and write into hd2-settings\\out. Another lock text blocks again."""
import os

LOCK = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'out', 'BUILD.lock')


def held():
    try:
        with open(LOCK, encoding='utf-8', errors='replace') as f:
            text = f.read().strip()
    except FileNotFoundError:
        return False
    return not text or text != os.environ.get('HD2_LOCK_AGREED', '').strip()
