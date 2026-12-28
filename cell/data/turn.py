"""turn.py   cell\\auto\\v2\\turn.py (only read) where HD2_BESIDE may be several pids (a,b) and HD2_BESIDE_LINE a pattern of lines without a pid, HD2_LOCK_AGREED the text of the BUILD.lock that is not in the way (as hd2-settings\\tools\\buildlock.py). All only when the coordinator allows it."""
import os
import sys

sys.dont_write_bytecode = True
tool = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'auto', 'v2', 'turn.py')
with open(tool, encoding='utf-8') as f:
    t = f.read()
for a, b in (("if p and p.group(1) == os.environ.get('HD2_BESIDE'):",
              "if p and p.group(1) in os.environ.get('HD2_BESIDE', '').split(',') or os.environ.get('HD2_BESIDE_LINE') and re.search(os.environ['HD2_BESIDE_LINE'], x):"),
             ("if os.path.exists(LOCK) else [])", "if os.path.exists(LOCK) and open(LOCK, errors='replace').read().strip() != os.environ.get('HD2_LOCK_AGREED') else [])")):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
exec(compile(t, tool, 'exec'), {'__file__': tool, '__name__': '__main__'})
