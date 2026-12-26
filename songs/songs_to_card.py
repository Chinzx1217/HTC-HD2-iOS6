"""songs_to_card.py [--yes] [FILE_OR_FOLDER ...]     puts songs on the phone's card while the phone is in Mass Storage; nothing named = a window to choose
songs_to_card.py --undo [FILE] [--yes]            the last writing back (newest out\\undo-songs-*.bin)
These songs stay after a restart. Uses music\\card_songs.py (permanent storage is on) or music\\card_applemusic.py --only-songs (it is not).
First the plan, then a question, then the writing. Only iOS files in ios6 are changed, nothing of Android.
Letters made with subst do not count: the PC has some that look like a card (test folders of the emulator).
Exit code: 0 done, 1 nothing written, 2 the writing did not finish. HD2_DRIVES=T looks at drive T only, HD2_UNDO_DIR = place of the undo files (tests)."""
import argparse
import ctypes
import glob
import os
import re
import subprocess
import sys
import time

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KINDS = ('.mp3', '.m4a', '.aac', '.wav', '.aif', '.aiff', '.m4r')
UNDO = os.environ.get('HD2_UNDO_DIR') or W + r'\out'


def end(text, code=1):
    print('\n' + text, flush=True)
    sys.exit(code)


def real_drive(letter):
    """False for no drive and for a folder shown as a drive (subst): its device name starts with \\??\\"""
    name = ctypes.create_unicode_buffer(1024)
    return bool(ctypes.windll.kernel32.QueryDosDeviceW(letter + ':', name, 1024)) and not name.value.startswith('\\??\\')


def find_card():
    letters = os.environ.get('HD2_DRIVES') or [c for c in 'DEFGHIJKLMNOPQRSTUVWXYZ' if real_drive(c)]
    found = [d + ':' for d in letters if os.path.isfile(d + r':\ios6\ROOTFS.HFS') and os.path.isfile(d + r':\XNUNEW\zImage')]
    if not found:
        end('没有找到手机的存储卡，没有写入。\n请在手机的 MAGLDR 菜单打开 Mass Storage，等电脑出现磁盘后再试。')
    if len(found) > 1:
        end('找到两张手机存储卡（%s），没有写入。请只连接一张。' % '、'.join(found))
    return found[0]


def importer(card):
    """2 = our own player, it plays from Media/Music; 1 = another one and leo-music is there; 0 = nothing would show the songs. Read from ROOTFS.HFS."""
    sys.path.insert(0, W + r'\wifi-panel\tools')
    import hfs
    v = hfs.Volume(card + r'\ios6\ROOTFS.HFS')
    if b'/private/var/mobile/Media/Music\0' in v.read_file('/Applications/Music~iphone.app/Music~iphone'):
        return 2
    try:
        v.lookup('/usr/sbin/leo-music')
        return 1
    except FileNotFoundError:
        return 0


def choose():
    import tkinter
    from tkinter import filedialog
    top = tkinter.Tk()
    top.withdraw()
    top.attributes('-topmost', True)
    names = filedialog.askopenfilenames(parent=top, title='选择要放进手机的歌曲', filetypes=[('歌曲和铃声', ' '.join('*' + k for k in KINDS))])
    top.destroy()
    return [os.path.normpath(n) for n in names]


def run(words, undo=None):
    env = dict(os.environ, PYTHONIOENCODING='utf-8')
    env.pop('HD2_UNDO', None)
    if undo:
        env['HD2_UNDO'] = undo
    p = subprocess.Popen([sys.executable, '-B'] + words, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
    text = ''
    for line in p.stdout:
        print('   ' + line, end='', flush=True)
        text += line
    return p.wait(), text


def agree(yes, question):
    if yes:
        return
    try:
        answer = input('\n' + question + ' 输入 y 再按回车: ')
    except EOFError:
        answer = ''
    if answer.strip().lower() != 'y':
        end('没有写入。')


def undo(card, stored, name, yes):
    if not name:
        files = sorted(glob.glob(glob.escape(UNDO) + r'\undo-songs-*.bin'), key=os.path.getmtime)
        if not files:
            end('没有撤销文件，没有写入。')
        name = files[-1]
    with open(name, 'rb') as f:
        of_storage = f.read(8) == b'HD2SONG1'
    if of_storage != stored:
        end('这个撤销文件是另一种存储状态时写的，不能用，没有写入。\n永久存储已打开时，请用 music\\card_songs.py --remove 取出歌曲。')
    words = [W + r'\music\card_songs.py', card, '--undo', name] if stored else [W + r'\tools\undo.py', name, card + r'\ios6\ROOTFS.HFS']
    print('撤销: ' + name, flush=True)
    if run(words)[0]:
        end('检查没有通过，没有写入。')
    agree(yes, '现在撤销吗？不要拔线。')
    if run(words + ['--write'])[0]:
        end('撤销没有完成。请不要启动手机，先看上面的说明。', 2)
    os.replace(name, name + '.done')
    end('已撤销，存储卡恢复到写入前。', 0)


def main():
    sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('songs', nargs='*')
    ap.add_argument('--undo', nargs='?', const='', default=None)
    ap.add_argument('--yes', action='store_true')
    a = ap.parse_args()
    card = find_card()
    stored = os.path.isfile(card + r'\ios6\HD2DATA.BIN')
    if a.undo is not None:
        undo(card, stored, a.undo, a.yes)
    sources, count, other = [], 0, []
    for s in a.songs or choose():
        s = os.path.abspath(s)
        if os.path.isdir(s):
            n = sum(x.lower().endswith(KINDS) for _t, _d, names in os.walk(s) for x in names)
            count += n
            if n:
                sources.append(s)
        elif not os.path.isfile(s):
            end('找不到文件: %s\n没有写入。文件名里有 & 等符号时，请直接双击本程序，在窗口里选择歌曲。' % s)
        elif s.lower().endswith(KINDS):
            sources.append(s)
            count += 1
        else:
            other.append(os.path.basename(s))
    if other:
        print('手机不支持，跳过: ' + '、'.join(other))
    if not sources:
        end('没有可用的歌曲，没有写入。支持 mp3 m4a aac wav aif aiff，铃声 m4r。')
    known = importer(card)
    if known == 2 and stored:
        end('永久存储已打开，而且手机用的是 HD2 自己的音乐 App：这个组合还不支持，没有写入。')
    if known == 2:
        songs = []
        for s in sources:
            songs += [os.path.join(t, x) for t, _d, names in os.walk(s) for x in sorted(names)] if os.path.isdir(s) else [s]
        os.environ['HD2_SONGS'] = '|'.join(x for x in songs if x.lower().endswith(KINDS[:-1]))
        if not os.environ['HD2_SONGS']:
            end('没有可用的歌曲（这个音乐 App 不用铃声），没有写入。')
    words = [W + r'\out\b10_step.py', W + r'\songs\card_songdir.py', card] if known == 2 else [W + r'\music\card_songs.py', card] + sources if stored else [W + r'\music\card_applemusic.py', card, '--only-songs', '--songs'] + sources
    print('%d 首歌 -> %s（%s）。先检查，还没有写入:' % (count, card, '永久存储已打开' if stored else '永久存储未打开，写进系统文件'), flush=True)
    code, text = run(words)
    if code:
        end('检查没有通过，存储卡没有改动。')
    new = len(re.findall(r'^  (?:Music|Ringtones)/.*, \d+ KB\s*$', text, re.M))
    if 'NO ROOM' in text:
        print('\n空间不够，上面 NO ROOM 的歌曲不会写入。')
    if not new:
        end('没有新歌可以写入，存储卡没有改动。')
    if not known:
        print('\n注意：这张卡上没有导入程序 leo-music。歌曲可以写入，但不会出现在“音乐”里。')
    agree(a.yes, '现在写入 %d 首歌吗？写入时不要拔线。' % new)
    os.makedirs(UNDO, exist_ok=True)
    name = UNDO + time.strftime(r'\undo-songs-%y%m%d-%H%M%S.bin')
    code, text = run(words + ['--write'], name)
    if code or 'WRITTEN AND READ BACK OK' not in text:
        end('写入没有完成。请不要启动手机，先运行 --undo。撤销文件: ' + name, 2)
    if ' in the next run' in text:
        print('\n歌曲太多，这次只写了一部分。请用同样的歌曲再运行一次。')
    end('完成，写入 %d 首并已读回核对。请在 Windows 里安全弹出，然后启动手机。\n%s\n撤销文件: %s'
        % (new, '开机后打开“音乐”就能看到，重启后也不会丢失。' if known == 2 else '开机约一分钟后歌曲会出现在“音乐”里，重启后也不会丢失。' if known else '没有 leo-music，歌曲不会出现在“音乐”里。', name), 0)


if __name__ == '__main__':
    main()
