"""web_data.py   the search engines of Safari's search field and the bookmarks folder "Sites That Work". Our own data, nothing of Apple's in it.
All addresses were asked on 28 Dec 2026 with the header lines of iOS 6.1.6's Safari (tools\\look.py)."""
import datetime
import plistlib
import sqlite3
import uuid

# ---- search engines -----------------------------------------------------------------------------------------------------------------------
# DuckDuckGo's html page has no scripts at all and answers this Safari with results. Bing's results are text too. Google refuses the search of this
# browser ("Update your browser"); it stays in the list because its own page says so. Yahoo Japan is shown only when the language is Japanese.
ENGINES = [
    dict(ShortName='DuckDuckGo', ScriptingName='DuckDuckGo', SearchEngineID=7, Default=True,
         SearchURLTemplate='https://html.duckduckgo.com/html/?q={searchTerms}',
         SuggestionsURLTemplate='https://duckduckgo.com/ac/?q={searchTerms}&type=list'),
    dict(ShortName='Bing', ScriptingName='Bing', SearchEngineID=5,
         SearchURLTemplate='https://www.bing.com/search?q={searchTerms}&form=APIPH1',
         SuggestionsURLTemplate='https://api.bing.com/osjson.aspx?query={searchTerms}'),
    dict(ShortName='Yahoo!', ScriptingName='Yahoo', SearchEngineID=3, Language=['ja-jp'],
         SearchURLTemplate='https://search.yahoo.co.jp/search?p={searchTerms}&ei=UTF-8'),
    dict(ShortName='Google', ScriptingName='Google', SearchEngineID=2,
         SearchURLTemplate='https://www.google.com/search?q={searchTerms}&ie=UTF-8&oe=UTF-8&hl={languageCode}&client=safari',
         SuggestionsURLTemplate='https://clients1.google.com/complete/search?json=t&nolabels=t&client=iphonesafari&q={searchTerms}'),
    dict(ShortName='Yahoo!', ScriptingName='Yahoo', SearchEngineID=4, SearchURLTemplate='https://search.yahoo.com/search?p={searchTerms}'),
    dict(ShortName='Baidu', ScriptingName='Baidu', SearchEngineID=6, SearchURLTemplate='https://m.baidu.com/s?word={searchTerms}'),
]


def engines():
    return plistlib.dumps({'Version': 1, 'SearchProviderList': ENGINES}, sort_keys=False)


# Safari fetches Apple's list of 2016 when SearchEngineConfigLastSpamDate is further away than SearchEngineSpamInterval (seconds): both are Apple's names
KEEP = {'SearchEngineConfigLastSpamDate': datetime.datetime(2026, 12, 28), 'SearchEngineSpamInterval': 1e11}


def settings(old):
    """com.apple.mobilesafari.plist with our three values; everything else in it stays. The chosen engine is only set the first time."""
    p = plistlib.loads(old) if old else {}
    new = dict(p, **KEEP)
    if p.get('SearchEngineSpamInterval') != KEEP['SearchEngineSpamInterval']:
        new['SearchEngineStringSetting'] = 'DuckDuckGo'
    return old if new == p else plistlib.dumps(new, fmt=plistlib.FMT_BINARY)


# ---- bookmarks ----------------------------------------------------------------------------------------------------------------------------
LANGS = ('en', 'zh-Hans', 'zh-Hant', 'ja')
FOLDER = ('Sites That Work', '可以用的网站', '可以用的網站', '使えるサイト')
WIKI = ('https://en.m.wikipedia.org/', 'https://zh.m.wikipedia.org/', 'https://zh.m.wikipedia.org/', 'https://ja.m.wikipedia.org/')
BBC = ('https://www.bbc.com/news', 'https://www.bbc.com/zhongwen/simp', 'https://www.bbc.com/zhongwen/trad', 'https://www.bbc.com/japanese')
SITES = [
    (('DuckDuckGo (Search)', 'DuckDuckGo（搜索）', 'DuckDuckGo（搜尋）', 'DuckDuckGo（検索）'), 'https://html.duckduckgo.com/html/'),
    (('Bing (Search)', 'Bing（搜索）', 'Bing（搜尋）', 'Bing（検索）'), 'https://www.bing.com/search?q=news'),
    (('Wiby (Small, Simple Pages)', 'Wiby（简单小网站）', 'Wiby（簡單小網站）', 'Wiby（シンプルなサイト）'), 'http://wiby.me/'),
    (('Wikipedia', '维基百科', '維基百科', 'ウィキペディア'), WIKI),
    (('BBC News', 'BBC 中文', 'BBC 中文', 'BBC ニュース'), BBC),
    (('68k News (Very Light)', '68k News（非常轻巧）', '68k News（非常輕巧）', '68k News（とても軽い）'), 'http://68k.news/'),
    (('NPR (Text Only)', 'NPR（纯文字）', 'NPR（純文字）', 'NPR（テキストのみ）'), 'https://text.npr.org/'),
    (('Zaobao', '联合早报', '聯合早報', '聯合早報 (Zaobao)'), 'https://www.zaobao.com.sg/'),
    ('The Guardian', 'https://www.theguardian.com/international'),
    (('Weather (timeanddate)', '天气（timeanddate）', '天氣（timeanddate）', '天気 (tenki.jp)'),
     ('https://www.timeanddate.com/weather/',) * 3 + ('https://tenki.jp/',)),
    ('Hacker News', 'https://news.ycombinator.com/'),
    ('GSMArena', 'https://www.gsmarena.com/'),
    (('Cambridge Dictionary', '剑桥词典', '劍橋詞典', 'ケンブリッジ辞典'), 'https://dictionary.cambridge.org/'),
    (('Free Books (Gutenberg)', '免费电子书（Gutenberg）', '免費電子書（Gutenberg）', '無料の本 (Gutenberg)'), 'https://www.gutenberg.org/'),
    ('GitHub', 'https://github.com/'),
]
# opens and closes the reading mode of out\\repair.js on the page that is shown; does nothing where that is not installed
READ = (('Reading Mode', '阅读模式', '閱讀模式', 'リーディングモード'), 'javascript:void(window.leoRead&&leoRead())')
SPACE = uuid.UUID('5b3c5a52-6f0b-4c52-9f0e-0d3e4b1a6c11')


def one(x, n):
    return x if isinstance(x, str) else x[n]


def ident(name):
    return str(uuid.uuid5(SPACE, name)).upper()


def language(global_preferences):
    code = (plistlib.loads(global_preferences).get('AppleLanguages') or ['en'])[0] if global_preferences else 'en'
    return code if code in LANGS else 'en'


def bookmarks(db, lang, read=False):
    """Bookmarks.db with the folder at the end of the first page; unchanged bytes when it is there already. Raises ValueError when something is not as expected."""
    if db[:16] != b'SQLite format 3\0' or db[18] != 1 or db[19] != 1:
        raise ValueError('Bookmarks.db is not an ordinary SQLite file')
    n, c = LANGS.index(lang), sqlite3.connect(':memory:', isolation_level=None)
    c.deserialize(db)
    if c.execute('PRAGMA integrity_check').fetchall() != [('ok',)]:
        raise ValueError('Bookmarks.db is damaged')
    if c.execute('SELECT title FROM bookmarks WHERE id = 0').fetchall() != [('Root',)]:
        raise ValueError('Bookmarks.db has no root folder')
    have = [bool(c.execute('SELECT 1 FROM bookmarks WHERE external_uuid = ?', (ident(x),)).fetchone()) for x in ('folder', 'read')]
    if have[0] and (have[1] or not read):
        return db
    c.execute('BEGIN')

    def put(title, url, parent, place, name):
        return c.execute('INSERT INTO bookmarks (title, url, parent, type, external_uuid, order_index) VALUES (?, ?, ?, ?, ?, ?)',
                         (title, url, parent, 0 if url else 1, ident(name), place)).lastrowid
    def top():
        return c.execute('SELECT COALESCE(MAX(order_index) + 1, 0) FROM bookmarks WHERE parent = 0 AND id != 0 AND deleted = 0').fetchone()[0]
    if read and not have[1]:
        put(one(READ[0], n), READ[1], 0, top(), 'read')
        c.execute('UPDATE bookmarks SET num_children = num_children + 1 WHERE id = 0')
    if not have[0]:
        folder = put(FOLDER[n], None, 0, top(), 'folder')
        c.execute('INSERT INTO folder_ancestors (folder_id, ancestor_id) VALUES (?, 0)', (folder,))
        for k, (title, url) in enumerate(SITES):
            put(one(title, n), one(url, n), folder, k, 'site %d' % k)
        c.execute('UPDATE bookmarks SET num_children = ? WHERE id = ?', (len(SITES), folder))
        c.execute('UPDATE bookmarks SET num_children = num_children + 1 WHERE id = 0')
    c.execute('COMMIT')
    if c.execute('PRAGMA integrity_check').fetchall() != [('ok',)]:
        raise ValueError('the new Bookmarks.db is not right')
    return c.serialize()
