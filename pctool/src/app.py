"""HD2-Songs: the window, with the pages Music, Photos and Apps. The work on the card is in card.py, songs.py, photos.py and apps.py and
runs in one worker thread, so the window never stands still."""
import ctypes
import os
import queue
import sys
import threading
import time
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

import apps
import card
import photos
import songs
from words import LANGUAGES, TEXT

GREY, LINE, BLUE, RED, GREEN, PALE = '#5c6470', '#d5d9df', '#0b5cad', '#b3261e', '#1b6e3c', '#eef3f9'
PAGES = ('music', 'photos', 'apps')
COLUMNS = {'music': ('lyrics', 'size'), 'photos': ('date', 'size'), 'apps': ('version', 'size')}
BUTTONS = {'music': ('music_add', 'music_delete', 'music_copy'), 'photos': ('photos_add', 'photos_copy', 'photos_all'), 'apps': ('apps_add', 'apps_delete')}


def amount(size):
    return '%.1f MB  ' % (size / 1048576) if size >= 104858 else '%d KB  ' % ((size + 1023) >> 10)


class Tip:
    """a short text below a button while the mouse rests on it"""

    def __init__(self, app, button, word):
        self.app, self.button, self.word, self.top, self.wait = app, button, word, None, None
        button.bind('<Enter>', lambda _e: self.start(), '+')
        for e in ('<Leave>', '<ButtonPress>', '<Destroy>'):
            button.bind(e, lambda _e: self.stop(), '+')

    def start(self):
        self.stop()
        self.wait = self.button.after(450, self.show)

    def show(self):
        self.wait = None
        self.top = t = tk.Toplevel(self.button)
        t.wm_overrideredirect(True)
        tk.Label(t, text=self.app.t(self.word), bg='#fffbe6', fg='#222222', relief='solid', bd=1, padx=8, pady=4, font=self.app.small).pack()
        t.update_idletasks()
        x = min(self.button.winfo_rootx(), self.button.winfo_screenwidth() - t.winfo_reqwidth() - 8)
        t.wm_geometry('+%d+%d' % (x, self.button.winfo_rooty() + self.button.winfo_height() + 4))

    def stop(self):
        if self.wait:
            self.button.after_cancel(self.wait)
            self.wait = None
        if self.top:
            self.top.destroy()
            self.top = None


class App:
    def __init__(self, dropped=()):
        self.root = root = tk.Tk()
        self.lang = {4: 1, 17: 2}.get(ctypes.windll.kernel32.GetUserDefaultUILanguage() & 0x3FF, 0)
        self.card, self.lists, self.free, self.stamp, self.page = None, {p: [] for p in PAGES}, 0, None, 'music'
        self.state, self.more = 'none', ()              # none, reading, ready, broken, or the word of a Problem
        self.result = None                              # (what was done, 'next' or None) after a finished job
        self.busy = self.writes = self.help = self.watching = False
        self.doing, self.shown, self.asked = None, None, set()
        self.dropped = list(dropped)
        self.jobs, self.answers = queue.Queue(), queue.Queue()
        scale = root.winfo_fpixels('1i') / 96
        self.px = lambda n: round(n * scale)
        have = root.tk.splitlist(root.tk.call('font', 'families'))
        family = next((f for f in (('Yu Gothic UI', 'Meiryo UI') if self.lang == 2 else ()) + ('Microsoft YaHei UI', 'Segoe UI') if f in have), 'Segoe UI')
        self.font, self.small, self.bold, self.big = (family, 10), (family, 9), (family, 10, 'bold'), (family, 13, 'bold')
        root.option_add('*Font', self.font)
        style = ttk.Style(root)
        style.configure('.', font=self.font)
        style.configure('TButton', padding=(self.px(8), self.px(4)))
        style.configure('Treeview', rowheight=self.px(26), font=self.font)
        style.configure('Treeview.Heading', font=self.small)
        root.configure(bg='white')
        self.build()
        w, h = self.px(820), self.px(590)
        root.minsize(self.px(760), self.px(500))
        root.geometry('%dx%d+%d+%d' % (w, h, (root.winfo_screenwidth() - w) // 2, max((root.winfo_screenheight() - h) // 3, 0)))
        root.protocol('WM_DELETE_WINDOW', self.close)
        self.draw()
        threading.Thread(target=self.worker, daemon=True).start()
        root.after(50, self.poll)
        root.after(100, self.watch)

    def t(self, word, *more):
        text = TEXT[word][self.lang]
        return text.format(*more) if more else text

    # ---- the window ----

    def build(self):
        p, root = self.px, self.root
        head = tk.Frame(root, bg='white')
        head.pack(fill='x', padx=p(16), pady=(p(12), p(6)))
        self.tabs = {}
        for name in PAGES:
            b = tk.Label(head, padx=p(18), pady=p(6), cursor='hand2', font=self.bold)
            b.pack(side='left', padx=(0, p(6)))
            b.bind('<Button-1>', lambda _e, name=name: self.turn(name))
            self.tabs[name] = b
        self.buttons = {}
        self.choice = ttk.Combobox(head, values=LANGUAGES, state='readonly', width=10)
        self.choice.current(self.lang)
        self.choice.bind('<<ComboboxSelected>>', lambda _e: self.speak(self.choice.current()))
        self.choice.pack(side='right')
        self.helper = ttk.Button(head, command=self.show_help)
        self.helper.pack(side='right', padx=p(8))
        top = tk.Frame(root, bg='white')
        top.pack(fill='x', padx=p(16), pady=(p(4), p(2)))
        self.line = tk.Label(top, bg='white', anchor='w', justify='left', font=self.bold)
        self.line.pack(fill='x')
        self.info = tk.Label(top, bg='white', fg=GREY, anchor='w', justify='left', font=self.small)
        self.info.pack(fill='x', pady=(p(3), 0))
        top.bind('<Configure>', lambda e: [w.configure(wraplength=max(e.width - p(8), 100)) for w in (self.line, self.info)])
        self.foot = tk.Frame(root, bg='white')
        self.foot.pack(side='bottom', fill='x', padx=p(16), pady=p(12))
        actions = dict(music_add=self.add, photos_add=self.add, apps_add=self.add, music_delete=self.delete, apps_delete=self.delete,
                       music_copy=self.copy, photos_copy=self.copy, photos_all=lambda: self.copy(True), undo=self.undo, refresh=self.refresh)
        for word, action in actions.items():
            self.buttons[word] = b = ttk.Button(self.foot, command=action)
            Tip(self, b, word + '_tip')
        self.bar = ttk.Progressbar(root, maximum=1000)
        self.middle = tk.Frame(root, bg='white', highlightbackground=LINE, highlightthickness=1)
        self.middle.pack(fill='both', expand=True, padx=p(16), pady=(p(6), 0))
        self.list = tk.Frame(self.middle, bg='white')
        self.tree = ttk.Treeview(self.list, columns=('a', 'b'), selectmode='extended')
        self.tree.column('#0', width=p(470), stretch=True)
        self.tree.column('a', width=p(130), stretch=False, anchor='center')
        self.tree.column('b', width=p(100), stretch=False, anchor='e')
        bar = ttk.Scrollbar(self.list, command=self.tree.yview)
        self.tree.configure(yscrollcommand=bar.set)
        bar.pack(side='right', fill='y')
        self.tree.pack(fill='both', expand=True)
        self.tree.bind('<<TreeviewSelect>>', lambda _e: self.enable())
        self.steps = tk.Frame(self.middle, bg='white')
        self.text = tk.Text(self.steps, bg='white', fg='#222222', bd=0, highlightthickness=0, wrap='word', padx=p(24), pady=p(10), cursor='arrow',
                            font=self.font, spacing1=p(3), spacing3=p(3), height=5, width=20)
        side = ttk.Scrollbar(self.steps, command=self.text.yview)
        self.text.configure(yscrollcommand=side.set)
        side.pack(side='right', fill='y')
        self.text.pack(fill='both', expand=True)
        self.text.tag_configure('big', font=self.big, spacing1=p(8), spacing3=p(6))
        self.text.tag_configure('step', lmargin2=p(28), tabs=(p(28),))
        self.text.tag_configure('number', font=self.bold, foreground=BLUE)
        self.text.tag_configure('grey', foreground=GREY, font=self.small, spacing1=p(10))

    def write_steps(self, parts):
        self.text.configure(state='normal')
        self.text.delete('1.0', 'end')
        for title, steps in parts:
            self.text.insert('end', title + '\n', 'big')
            for i, s in enumerate(steps, 1):
                self.text.insert('end', '%d.\t' % i, ('step', 'number'))
                self.text.insert('end', s + '\n', 'step')
        self.text.insert('end', self.t('need'), 'grey')
        self.text.configure(state='disabled')

    def draw(self):
        """everything that is seen, from the state"""
        self.root.title(self.t('title'))
        self.helper.configure(text=self.t('back' if self.help else 'help'))
        for name, b in self.tabs.items():
            on = name == self.page and not self.help
            b.configure(text=self.t(name), bg=BLUE if on else PALE, fg='white' if on else '#333333')
        for word, b in self.buttons.items():
            b.configure(text=self.t(word))
            b.pack_forget()
        for word in BUTTONS[self.page] + ('undo', 'refresh'):
            self.buttons[word].pack(side='left', padx=(0, self.px(8)))
        self.tree.heading('#0', text=self.t('name'), anchor='w')
        self.tree.heading('a', text=self.t(COLUMNS[self.page][0]))
        self.tree.heading('b', text=self.t(COLUMNS[self.page][1]), anchor='e')
        colour, info, items = '#222222', '', self.lists[self.page]
        if self.busy and self.doing:
            line, colour = self.t(self.doing), RED if self.doing in ('writing', 'undoing') else BLUE
        elif self.state == 'none':
            line = self.t('steps_title')
            if self.result and self.result[1]:
                line, colour = self.t('next_gone'), GREEN
        elif self.state == 'reading':
            line = self.t('reading')
        elif self.state == 'ready':
            line = self.t('ready', self.card.image[:2])
            info = self.t(self.page + '_info', len(items), self.free >> 20)
            if not items:
                info = self.t(self.page + '_none') + '\n' + info
            if self.result:
                line, colour = self.t(*self.result[0]), GREEN
                info = (self.t(self.result[1]) + '\n' if self.result[1] else '') + info
            if self.card.storage and self.card.off:
                line, colour = self.t('nostore'), RED
        else:
            line, colour = self.t(self.state, *self.more), RED
        self.line.configure(text=line, fg=colour)
        self.info.configure(text=info)
        page = 'help' if self.help else 'list' if self.state == 'ready' or self.state == 'reading' and any(self.lists.values()) else 'steps'
        if self.shown != (page, self.lang):
            self.shown = (page, self.lang)
            self.list.pack_forget()
            self.steps.pack_forget()
            if page == 'list':
                self.list.pack(fill='both', expand=True)
            else:
                steps = self.t('steps')
                self.write_steps([(self.t('steps_title'), steps)] if page == 'steps' else
                                 [(self.t('help_1'), steps), (self.t('help_2'), self.t('help_use')), (self.t('help_3'), self.t('help_end'))])
                self.text.yview_moveto(0)
                self.steps.pack(fill='both', expand=True)
        self.enable()

    def fill(self):
        self.tree.delete(*self.tree.get_children())
        for i, item in enumerate(self.lists[self.page]):
            if self.page == 'music':
                name, extra, size = card.shown(item[0]), '\u2713' if item[2] else '', item[1]
            elif self.page == 'photos':
                name, extra, size = item[0].split('/')[1], time.strftime('%Y-%m-%d %H:%M', time.localtime(item[2])) if item[2] > 0 else '', item[1]
            else:
                name, extra, size = item[1], item[2], item[3]
            self.tree.insert('', 'end', iid=str(i), text=' ' + name, values=(extra, amount(size)))

    def enable(self):
        ready = self.state == 'ready' and not self.busy and not self.help
        some = ready and bool(self.tree.selection())
        for word, b in self.buttons.items():
            on = some if word.endswith(('_delete', '_copy')) else ready and bool(self.lists['photos']) if word == 'photos_all' else ready
            if word == 'undo':
                on = ready or self.state == 'broken' and not self.busy
            elif word == 'refresh':
                on = not self.busy
            b.state(['!disabled' if on else 'disabled'])

    def turn(self, page):
        self.help = False
        if page != self.page:
            self.page = page
            if not self.busy:
                self.result = None
            self.fill()
        self.draw()

    def speak(self, lang):
        self.lang = lang
        self.choice.selection_clear()
        self.draw()

    def show_help(self):
        self.help = not self.help
        self.draw()

    # small windows; the tests put their own in place
    def tell(self, text, bad=False):
        (messagebox.showwarning if bad else messagebox.showinfo)(self.t('title'), text, parent=self.root)

    def ask(self, text):
        return messagebox.askyesno(self.t('title'), text, parent=self.root)

    def pick_files(self):
        kinds = {'music': songs.KINDS + (songs.WORDS,), 'photos': photos.KINDS, 'apps': ('.ipa',)}[self.page]
        kinds = [(self.t(self.page), ' '.join('*' + k for k in kinds))]
        if self.page == 'apps':
            name = filedialog.askopenfilename(parent=self.root, title=self.t('apps_add'), filetypes=kinds)
            return (name,) if name else ()
        return filedialog.askopenfilenames(parent=self.root, title=self.t(self.page + '_add'), filetypes=kinds)

    def pick_folder(self):
        return filedialog.askdirectory(parent=self.root, title=self.t('choose_folder'), mustexist=True)

    def names(self, names):
        return '\n'.join([card.shown(n) for n in names[:8]] + ([self.t('more', len(names) - 8)] if len(names) > 8 else []))

    def close(self):
        if self.busy and self.writes:
            self.tell(self.t('busy'))
        else:
            self.root.destroy()

    # ---- the worker ----

    def worker(self):
        while True:
            work, then = self.jobs.get()
            try:
                self.answers.put((then, work(), None))
            except Exception as e:                          # shown in the window; nothing may end the worker
                self.answers.put((then, None, e))

    def start(self, doing, work, then, writes=False):
        self.busy, self.doing, self.writes = True, doing, writes
        self.jobs.put((work, then))
        self.draw()

    def step(self, doing):
        """progress from the worker; the first step means that this has begun"""
        return lambda k, n: self.answers.put(('step', 1000 * k / max(n, 1), doing))

    def poll(self):
        try:
            while True:
                then, value, more = self.answers.get_nowait()
                if then == 'step':
                    if self.doing != more:
                        self.doing = more
                        self.draw()
                    if not self.bar.winfo_ismapped():
                        self.bar.pack(side='bottom', fill='x', padx=self.px(16), pady=(self.px(8), 0), before=self.middle)
                    self.bar['value'] = value
                    continue
                if then != self.watched:
                    self.busy = self.writes = False
                    self.bar.pack_forget()
                then(value, more)
        except queue.Empty:
            pass
        finally:
            self.root.after(50, self.poll)

    # ---- looking for the card ----

    def watch(self):
        """every two seconds: is there a card, is it another one, was it changed"""
        if not self.busy and not self.watching:
            self.watching = True
            self.jobs.put((self.glance, self.watched))
        self.root.after(2000, self.watch)

    @staticmethod
    def glance():
        image = card.find()
        if not image:
            return None
        s, folder = os.stat(image), os.path.dirname(image)
        d = os.path.join(folder, 'HD2DATA.BIN')
        return image, s.st_mtime_ns, s.st_size, os.stat(d).st_mtime_ns if os.path.exists(d) else 0, os.path.exists(os.path.join(folder, 'NOSTORE'))

    def watched(self, now, error):
        self.watching = False
        if self.busy:
            return
        if isinstance(error, card.Problem):
            now = (error.word, error.more)
        elif error:
            now = None
        if now == self.stamp:
            return
        self.stamp = now
        self.lists, self.free = {p: [] for p in PAGES}, 0
        self.fill()
        if now is None:
            self.card, self.state = None, 'none'            # the result stays, with it the last steps on the phone
            self.draw()
            return
        self.result = None
        if len(now) == 2:
            self.card, self.state, self.more = None, now[0], now[1]
            self.draw()
        else:
            self.card = card.Card(now[0])
            self.read()

    def read(self):
        k = self.card

        def work():
            broken = k.broken_here()                        # first: after a broken-off writing the rest may be unreadable
            if broken:
                return broken, None, 0, None
            music, free = songs.look(k)
            return None, dict(music=music, photos=photos.look(k)[0], apps=apps.look(k)[0]), free, self.glance()
        self.state = 'reading'
        self.start(None, work, self.was_read)

    def was_read(self, value, error):
        if error:
            problem = isinstance(error, card.Problem)
            self.state, self.more, self.lists = error.word if problem else 'read_error', error.more if problem else (), {p: [] for p in PAGES}
            self.fill()
            return self.draw()
        broken, lists, self.free, stamp = value
        self.lists = lists or {p: [] for p in PAGES}
        self.stamp = stamp or self.stamp
        self.state = 'broken' if broken else 'ready'
        self.fill()
        self.draw()
        if broken:
            if (self.stamp, broken) not in self.asked:
                self.asked.add((self.stamp, broken))
                if self.ask(self.t('ask_broken')):
                    self.take_back()
        elif self.dropped:
            paths, self.dropped = self.dropped, []
            self.page = 'apps' if paths[0].lower().endswith('.ipa') else 'photos' if photos.gather(paths)[0] and not songs.gather(paths)[0] else 'music'
            self.fill()
            files, other = self.gather(paths)
            if not files or self.ask(self.t('ask_add', len(files)) + '\n\n' + self.names([os.path.basename(s) for s in files])):
                self.put_in(files, other)

    # ---- the buttons ----

    def refresh(self):
        self.result = None
        if self.card:
            self.read()
        else:
            self.stamp = 'again'
            self.draw()

    def gather(self, paths):
        if self.page == 'apps':
            good = [p for p in paths if p.lower().endswith('.ipa')][:1]
            return good, len(paths) - len(good)
        return (songs if self.page == 'music' else photos).gather(paths)

    def add(self):
        paths = self.pick_files()
        if paths:
            self.put_in(*self.gather(paths))

    def put_in(self, files, other):
        k, page = self.card, self.page
        if self.busy or self.state != 'ready':              # the card went away while the files were chosen
            return
        if not files:
            return self.added(([], [], 0), None, other)
        step = self.step('writing')
        if page == 'apps':
            def work():
                name, version, _old = apps.install(k, files[0], step)
                return (name + ' ' + version).strip()
        elif page == 'photos':
            def work():
                return photos.add(k, files, step)
        else:
            def work():
                return songs.add(k, files, step) + (0,)
        self.start('checking', work, lambda v, e: self.added(v, e, other), True)

    def added(self, value, error, other):
        if error:
            return self.failed(error)
        if self.page == 'apps' and isinstance(value, str):
            self.result = (('apps_added', value), 'next')
            return self.read()
        new, left, changed = value
        lines = ['%s: %s' % (card.shown(n), self.t('why_' + why)) for n, why in left]
        if len(lines) > 10:
            lines = lines[:10] + [self.t('more', len(lines) - 10)]
        if other:
            lines.append(self.t('why_kind', other))
        self.result = ((self.page + '_added', len(new)), 'next') if new else (('nothing',), None)
        if new:
            self.read()
        else:
            self.draw()
        text = ([self.t('left') + '\n\n' + '\n'.join(lines)] if lines else []) + ([self.t('smaller', changed)] if changed and new else [])
        if text:
            self.tell('\n\n'.join(text))

    def chosen(self):
        return [self.lists[self.page][int(i)] for i in self.tree.selection()]

    def delete(self):
        items, k, page = self.chosen(), self.card, self.page
        if not items or not self.ask(self.t('ask_remove' if page == 'apps' else 'ask_delete') + '\n\n' + self.names([i[1 if page == 'apps' else 0] for i in items])):
            return
        if self.busy or self.state != 'ready':
            return
        step = self.step('writing')

        def work():
            if page == 'apps':
                apps.remove(k, [i[0] for i in items], step)
            else:
                songs.delete(k, [i[0] for i in items], step)
        self.start('checking', work, lambda _v, e: self.changed(('deleted', len(items)), e), True)

    def undo(self):
        if self.state == 'broken':
            return self.take_back()
        name = self.card.last()
        if not name:
            return self.tell(self.t('undo_none'))
        if self.ask(self.t('ask_undo')) and not self.busy and self.state == 'ready':
            self.take_back(name)

    def take_back(self, name=None):
        """name None = the broken-off writing"""
        k = self.card
        self.start('checking', lambda: k.undo(name or k.broken_here(), self.step('undoing')), lambda _v, e: self.changed(('undone',), e), True)

    def changed(self, words, error):
        if error:
            return self.failed(error)
        self.result = (words, 'next')
        self.read()

    def failed(self, error):
        """nothing written, or a writing that did not finish"""
        storage = self.card and self.card.storage
        self.result, self.stamp, self.state = None, 'again', 'reading'
        self.draw()
        if isinstance(error, card.Problem):
            self.tell(self.t(error.word, *error.more), True)
        elif isinstance(error, OSError):
            self.tell(self.t('stopped' if storage or not self.card else 'failed' if card.broken() else 'unfit'), True)
        else:
            self.tell(self.t('failed' if not storage and card.broken() else 'unfit'), True)

    def copy(self, everything=False):
        items, k, page = self.lists[self.page] if everything else self.chosen(), self.card, self.page
        folder = items and self.pick_folder()
        if folder and not self.busy:
            names, step = [i[0] for i in items], self.step('copying')
            self.start('copying', lambda: (songs if page == 'music' else photos).copy_out(k, names, folder, step), self.copied)

    def copied(self, value, error):
        if error:
            self.tell(self.t(error.word, *error.more) if isinstance(error, card.Problem) else self.t('copy_error'), True)
        else:
            self.result = (('copied', len(value)), None)
        self.draw()


def main():
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.SetErrorMode(1)                                       # no "insert a disk" windows for empty card readers
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except (AttributeError, OSError):
        pass
    # kept until the program ends; the older version has the same one. A test looks only at its own copy of a card and may run beside it
    k.CreateMutexW(None, False, 'HD2-Songs-one-window' + ('-test' if os.environ.get('HD2_DRIVES') else ''))
    if ctypes.get_last_error() == 183:
        top = tk.Tk()
        top.withdraw()
        messagebox.showinfo('HD2 Songs', TEXT['open'][{4: 1, 17: 2}.get(k.GetUserDefaultUILanguage() & 0x3FF, 0)], parent=top)
        return
    App(sys.argv[1:]).root.mainloop()


if __name__ == '__main__':
    main()
