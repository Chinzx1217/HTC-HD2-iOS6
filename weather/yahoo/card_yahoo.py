"""card_yahoo.py TARGET [--back] [--write]   Weather with the look of iOS 6 again: Apple's own Yahoo! badges in front and in Notification Centre, on the back Yahoo!'s logo
and below it the true source (weather\\yahoo\\make.py). Seven pictures, nothing else; the data go on coming from open-meteo.com. --back: the pictures of 24 Dec.
Through cell\\calls\\card\\into_storage.py. Without --write: plan and check only."""
import json
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
import steps as s  # noqa: E402


def plan(c, args):
    with open(H + r'\FILES.json') as f:
        table = json.load(f)
    todo = []
    for path, h in table.items():
        key = 'ours' if '--back' in args else 'new'
        with open((W + r'\weather\out\pictures' if key == 'ours' else H + r'\out') + path.replace('/', '\\'), 'rb') as f:
            data = f.read()
        if s.sha(data) != h[key]:
            s.stop(path + ' is not the picture that was tested')
        there = s.sha(c.v.read_file(path))
        if there not in h.values():
            s.stop('%s on this card is one I do not know (%s)' % (path, there[:8]))
        if there != h[key]:
            todo.append((path, data))
    for path, data in todo:
        c.put(path, data)
    return '%d pictures of Weather' % len(todo) if todo else None


if __name__ == '__main__':
    s.run(__doc__, plan, ('--back',))
