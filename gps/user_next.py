"""user_next.py daemon GPS.C OUT-DIR | page HD2SettingsController.m TEXTS.PY OUT-DIR
Two patches for files that belong to other agents. Reads the files named, writes the changed copies into OUT-DIR (not the same folder).

daemon  AutoShutdownDelay 3 -> 60: locationd keeps the receiver on for 60 s after the last app stopped asking, so a search is not thrown
        away by leaving Maps for a moment. Price: up to 57 s more receiver per use. Location Services stays off after every restart.
page    Receiver row: after 60 s of searching without one signal it says so and what to do, instead of "Searching" for ever."""
import os
import sys

DAEMON = [('<key>AutoShutdownDelay</key><integer>3</integer>', '<key>AutoShutdownDelay</key><integer>60</integer>')]
CONTROLLER = [('\t\treturn state == LEO_GPS_FAILED ? [NSString stringWithFormat:[self hd2Text:states[state]], _hd2Gps.error]',
               '\t\tif (state == LEO_GPS_SEARCHING && !_hd2Gps.heard && _hd2Gps.seconds >= 60) return [self hd2Text:@"GPS_NO_SKY"];\n'
               '\t\treturn state == LEO_GPS_FAILED ? [NSString stringWithFormat:[self hd2Text:states[state]], _hd2Gps.error]')]
TEXTS = [("    'GPS_FOUND': (", "    'GPS_NO_SKY': ('No Signal, Go to a Window', '无信号，请到窗边', '無訊號，請到窗邊', '信号なし、窓際へ'),\n    'GPS_FOUND': (")]


def patch(path, edits, out):
    with open(path, 'rb') as f:
        t = f.read()
    eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
    for old, new in edits:
        a, b = (x.encode().replace(b'\n', eol) for x in (old, new))
        if t.count(a) != 1 or t.count(b):
            sys.exit('NOTHING WRITTEN: no single match in %s: %s' % (path, old.strip()[:60]))
        t = t.replace(a, b)
    to = os.path.join(out, os.path.basename(path))
    if os.path.abspath(to).lower() == os.path.abspath(path).lower():
        sys.exit('NOTHING WRITTEN: OUT-DIR is the folder of the file')
    return to, t


def main(a):
    if len(a) == 3 and a[0] == 'daemon':
        jobs = [patch(a[1], DAEMON, a[2])]
    elif len(a) == 4 and a[0] == 'page':
        jobs = [patch(a[1], CONTROLLER, a[3]), patch(a[2], TEXTS, a[3])]
    else:
        sys.exit(__doc__)
    os.makedirs(a[-1], exist_ok=True)
    for to, t in jobs:
        with open(to, 'wb') as f:
            f.write(t)
        print('written', to)


if __name__ == '__main__':
    main(sys.argv[1:])
