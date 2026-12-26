"""make_songs.py FOLDER   songs for the emulator, all made here: a tone that changes with every line, own words, 40 s each.
01 .lrc UTF-8, translation   02 .lrc GBK   03 words in the MP3 tag (put there by patches\\lyrtag.py)   04 M4A tag, Japanese   05 plain words   06 none
Needs ffmpeg on the PATH for mp3 and m4a."""
import math
import os
import struct
import subprocess
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, H + r'\patches')
import lyrtag  # noqa: E402

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)
RATE, EVERY = 22050, 3


def sound(name, title, *codec):
    pcm = b''.join(struct.pack('<h', int(5000 * math.sin(2 * math.pi * (330 + 55 * (i // RATE // EVERY % 8)) * i / RATE))) for i in range(40 * RATE))
    p = os.path.join(OUT, name)
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 's16le', '-ar', str(RATE), '-ac', '1', '-i', '-', '-metadata', 'title=' + title, '-metadata', 'artist=HD2 Test',
                    '-map_metadata', '-1', *codec, p], input=pcm, check=True)
    return p


def lrc(words):
    return '[ti:test]\n' + ''.join('[00:%02d.00]%s\n' % (i * EVERY, w) for i, w in enumerate(words) if w)


def put(name, data):
    with open(os.path.join(OUT, name), 'wb') as f:
        f.write(data)


mp3, aac = ('-c:a', 'libmp3lame', '-b:a', '64k', '-id3v2_version', '3'), ('-c:a', 'aac', '-b:a', '64k')
sound('L1 utf8.mp3', 'L1 utf8', *mp3)
two = [None] + ['Line %d begins at second %d' % (i, i * 3) for i in range(1, 13)]
put('L1 utf8.lrc', (lrc(two) + '[00:06.00]第二句，从第六秒开始\n[00:12.00]这一句很长很长，长到屏幕的一行放不下，所以要分成两行来显示\n').encode())
sound('L2 gbk.mp3', 'L2 gbk', *mp3)
put('L2 gbk.lrc', lrc([None] + ['第%d句歌词，第%d秒' % (i, i * 3) for i in range(1, 13)]).encode('gbk'))
for name, words, codec in (('L3 tag.mp3', ['Tag line %d' % i for i in range(1, 13)], mp3), ('L4 tag.m4a', ['うたの%dぎょうめ' % i for i in range(1, 13)], aac)):
    p = sound(name, name[:-4], *codec)
    put(name[:-4] + '.lrc', lrc([None] + words).encode())
    with open(p, 'rb') as f:
        data = f.read()
    made = lyrtag.with_words(p, data)
    assert made != data and lyrtag.with_words(p, made).count(b'USLT' if name.endswith('3') else b'\xa9lyr') == 1
    put(name, made)
    os.remove(os.path.join(OUT, name[:-4] + '.lrc'))
    subprocess.run(['ffmpeg', '-v', 'error', '-xerror', '-i', p, '-f', 'null', '-'], check=True)       # still a good sound file
sound('L5 plain.mp3', 'L5 plain', *mp3)
put('L5 plain.lrc', ('\n'.join('Plain words without times, line %d' % i + ('\n' if i % 4 == 0 else '') for i in range(1, 25))).encode())
sound('L6 none.mp3', 'L6 none', *mp3)
print(*sorted(x for x in os.listdir(OUT) if x[0] == 'L'), sep='\n')
