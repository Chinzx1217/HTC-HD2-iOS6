"""page_test.py [chrome.exe or msedge.exe]     the web page in a real browser (hidden, own empty profile) against out\\pc_host.exe; run_pc.py must have built that.
Pictures of the page go to out\\web-*.png"""
import asyncio
import base64
import io
import json
import os
import random
import shutil
import subprocess
import sys
import time
import urllib.request

import websockets
from PIL import Image

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BROWSER = sys.argv[1] if sys.argv[1:] else r'C:\Program Files\Google\Chrome\Application\chrome.exe'
D, T, PORT, DEBUG = H + r'\out\pc', H + r'\out\browser', 8099, 9344
low = 0x08000000 | 0x4000
checks = 0


def ok(what, good, *more):
    global checks
    checks += 1
    if not good:
        raise SystemExit('FAILED: %s %s' % (what, more))


def files():
    os.makedirs(T + r'\files')
    r = random.Random(3)
    im = Image.effect_noise((400, 300), 60).convert('RGB').resize((4000, 3000))
    im.paste((220, 30, 30), (0, 0, 4000, 700))                  # red on top; the note says: turn it, so red is on the right
    ex = Image.Exif()
    ex[0x112] = 6
    im.save(T + r'\files\big.jpg', exif=ex, quality=92)
    Image.effect_noise((500, 400), 50).convert('RGB').save(T + r'\files\small.png')
    Image.effect_noise((900, 700), 50).convert('RGB').save(T + r'\files\new.webp')
    im.resize((640, 480)).save(T + r'\files\asis.jpg')
    with open(T + '\\files\\Song \u4e00.mp3', 'wb') as f:
        f.write(b'ID3\x03\0\0\0\0\0\0' + r.randbytes(900000))
    with open(T + r'\files\film.mp4', 'wb') as f:
        f.write(b'\0\0\0\x18ftypisom' + bytes(5000))
    with open(T + r'\files\broken.jpg', 'wb') as f:
        f.write(b'not a picture at all, really not')


class Tab:
    async def cmd(self, method, **p):
        self.n += 1
        n = self.n
        await self.ws.send(json.dumps({'id': n, 'method': method, 'params': p}))
        while True:
            m = json.loads(await asyncio.wait_for(self.ws.recv(), 90))
            if m.get('method') in ('Runtime.exceptionThrown', 'Log.entryAdded'):
                self.bad.append(json.dumps(m['params'])[:400])
            if m.get('method') == 'Network.requestWillBeSent':
                self.urls.append(m['params']['request']['url'])
            if m.get('id') == n:
                assert 'error' not in m, m
                return m['result']

    async def js(self, code):
        r = await self.cmd('Runtime.evaluate', expression=code, returnByValue=True, awaitPromise=True, userGesture=True)
        assert 'exceptionDetails' not in r, r
        return r['result'].get('value')

    async def until(self, code, wait=60):
        end = time.time() + wait
        while time.time() < end:
            if v := await self.js(code):
                return v
            await asyncio.sleep(.2)
        await self.shot('failed')
        raise SystemExit('FAILED: waited for ' + code + ' | ' + str(self.bad))

    async def shot(self, name):
        r = await self.cmd('Page.captureScreenshot', format='png')
        with open(H + r'\out\web-%s.png' % name, 'wb') as f:
            f.write(base64.b64decode(r['data']))

    async def size(self, w, h, scale=1, mobile=False):
        await self.cmd('Emulation.setDeviceMetricsOverride', width=w, height=h, deviceScaleFactor=scale, mobile=mobile)

    async def give(self, box, *names):
        doc = await self.cmd('DOM.getDocument')
        node = await self.cmd('DOM.querySelector', nodeId=doc['root']['nodeId'], selector=box)
        await self.cmd('DOM.setFileInputFiles', nodeId=node['nodeId'], files=[T + '\\files\\' + n for n in names])


async def test():
    for _ in range(150):
        try:
            tabs = json.load(urllib.request.urlopen('http://127.0.0.1:%d/json' % DEBUG, timeout=2))
            break
        except OSError:
            await asyncio.sleep(.3)
    t = Tab()
    t.n, t.bad, t.urls = 0, [], []
    async with websockets.connect(next(x for x in tabs if x['type'] == 'page')['webSocketDebuggerUrl'], max_size=1 << 26) as t.ws:
        for d in ('Page', 'Runtime', 'Log', 'Network', 'DOM'):
            await t.cmd(d + '.enable')
        await t.cmd('Emulation.setFocusEmulationEnabled', enabled=True)
        await t.size(1000, 1150)
        await t.cmd('Page.navigate', url='http://127.0.0.1:%d/' % PORT)
        await t.until('document.readyState=="complete"&&!!document.getElementById("form")')
        await t.shot('1-code')
        await t.js('document.getElementById("code").value="111111";document.querySelector("#form button").click()')
        await t.until('/Tries left: 4/.test(document.getElementById("doorsay").textContent)')
        await asyncio.sleep(2.2)
        t.bad.clear()                                           # the 403 of the wrong code
        await t.js('var c=document.getElementById("code");c.value="123456";c.oninput()')
        await t.until('!document.getElementById("in").hidden&&/MB/.test(document.getElementById("room").textContent)')
        rows = '[].map.call(document.querySelectorAll("#queue .row"),function(r){return r.textContent})'
        await t.give('#fp', 'big.jpg', 'small.png', 'new.webp', 'asis.jpg', 'broken.jpg')
        await t.give('#fs', 'Song \u4e00.mp3', 'film.mp4')
        await t.until('var a=%s;a.length==7&&a.every(function(x){return /Done|not work|cannot open/.test(x)})' % rows)
        got = await t.js(rows)
        ok('queue', [('Done' in x) for x in got] == [True, True, True, True, False, True, False], got)
        folder = D + r'\DCIM\100APPLE'
        new = sorted(os.listdir(folder))[-4:]
        ims = [Image.open(folder + '\\' + n) for n in new]
        ok('large one smaller and upright', ims[0].size == (1536, 2048) and ims[0].format == 'JPEG' and ims[0].getpixel((1500, 1000))[0] > 180 > 90 > ims[0].getpixel((1500, 1000))[1], ims[0].size)
        ok('png as it is', open(folder + '\\' + new[1], 'rb').read() == open(T + r'\files\small.png', 'rb').read())
        ok('webp made a jpeg', ims[2].format == 'JPEG' and ims[2].size == (900, 700))
        ok('jpeg as it is', open(folder + '\\' + new[3], 'rb').read() == open(T + r'\files\asis.jpg', 'rb').read())
        ok('song', open(D + '\\Music\\Song \u4e00.mp3', 'rb').read() == open(T + '\\files\\Song \u4e00.mp3', 'rb').read())
        # a picture pasted, as Ctrl+V gives it
        await t.js("""new Promise(function(done){var c=document.createElement('canvas');c.width=c.height=50;c.toBlob(function(b){
            var d=new DataTransfer();d.items.add(new File([b],'image.png',{type:'image/png'}));
            document.body.dispatchEvent(new ClipboardEvent('paste',{clipboardData:d,bubbles:true,cancelable:true}));done(1)})})""")
        await t.until('var a=%s;a.length==8&&/Done/.test(a[7])' % rows)
        # text both ways
        await t.js('document.getElementById("text").value="Aus dem Browser \u4f60\u597d <b>";document.getElementById("textgo").click()')
        await t.until('/is on the phone/.test(document.getElementById("textsay").textContent)')
        await t.js('document.getElementById("clipget").click()')
        await t.until('document.getElementById("clip").value=="Aus dem Browser \u4f60\u597d <b>"')
        ok('no browser clipboard needed', await t.js('typeof document.execCommand') == 'function')
        await t.js('document.getElementById("clipcopy").click()')
        await t.until('/Copied|by hand/.test(document.getElementById("clipsay").textContent)')
        print('copy says:', await t.js('document.getElementById("clipsay").textContent'))
        await t.js('document.getElementById("clippic").click()')
        await t.until('document.getElementById("clipimg").naturalWidth==300')
        # songs: list, question, delete
        with open(D + '\\Music\\Song \u4e00.lrc', 'wb') as f:
            f.write(b'[00:01.00]words')
        with open(D + r'\Music\stays.mp3', 'wb') as f:
            f.write(b'ID3' + bytes(3000))
        await t.js('document.getElementById("songsget").click()')
        await t.until('document.querySelectorAll("#songs label").length==3')
        await t.js('window.asked=[];window.confirm=function(q){asked.push(q);return asked.length>1};[].forEach.call(document.querySelectorAll("#songs label"),function(l){if(/^Song.*mp3/.test(l.textContent))l.querySelector("input").click()})')
        await t.js('document.getElementById("songshint").scrollIntoView(false)')
        await t.shot('6-songs')
        await t.js('document.getElementById("songsdel").click()')
        await asyncio.sleep(.5)
        ok('no is no', len(os.listdir(D + r'\Music')) == 3)
        await t.js('document.getElementById("songsdel").click()')
        await t.until('/Deleted: 2/.test(document.getElementById("songsay").textContent)')
        ok('song and words deleted', os.listdir(D + r'\Music') == ['stays.mp3'] and await t.js('asked') == ['Delete 2 files?'] * 2, os.listdir(D + r'\Music'))
        # the phone's photos
        await t.js('document.getElementById("photosget").click()')
        await t.until('var g=document.querySelectorAll("#grid img");g.length>=14&&[].every.call(g,function(x){return x.naturalWidth})')
        await t.size(1000, 1900)
        await t.js('scrollTo(0,0)')
        await t.shot('2-page')
        await t.js('document.querySelector("#grid button:nth-child(5)").click()')
        await t.until('document.querySelector("#bigpic img")&&document.querySelector("#bigpic img").naturalWidth>0')
        ok('save', await t.js('var a=document.getElementById("save");a.href.indexOf("blob:")==0&&/^IMG_\\d+\\.JPG$/.test(a.download)'))
        await t.size(390, 800, 2, True)
        await t.shot('3-picture')
        await t.js('document.getElementById("shut").click();document.querySelector("#grid button:last-child").scrollIntoView(false)')
        await t.shot('4-mobile-photos')
        ok('no sideways scrolling', await t.js('document.documentElement.scrollWidth<=innerWidth'))
        host = 'http://127.0.0.1:%d/' % PORT
        ok('nothing from elsewhere', all(u.startswith((host, 'blob:' + host, 'data:')) for u in t.urls), [u for u in t.urls if not u.startswith(host)][:5])
        t.bad = [b for b in t.bad if 'status of 415' not in b]     # the film
        ok('no errors in the page', not t.bad, t.bad)
        for lang in ('zh-CN', 'zh-TW', 'ja'):
            await t.cmd('Emulation.setUserAgentOverride', userAgent=await t.js('navigator.userAgent'), acceptLanguage=lang)
            await t.cmd('Page.navigate', url=host + '?' + lang)
            await asyncio.sleep(1)
            await t.until('document.readyState=="complete"&&document.documentElement.lang!="en"')
            await t.js('document.getElementById("code").value="123456";document.querySelector("#form button").click()')
            await t.until('!document.getElementById("in").hidden&&/MB/.test(document.getElementById("room").textContent)')
            ok('every word', await t.js('[].every.call(document.querySelectorAll("[data-t]"),function(e){return e.textContent&&e.textContent!=e.getAttribute("data-t")})'), lang)
            await t.size(390, 1250, 2, True)
            await t.shot('5-' + lang)
        # the phone's app is left: the page says so
        PHONE.stdin.write('\n')
        PHONE.stdin.flush()
        PHONE.wait(20)
        await t.js('document.getElementById("clipget").click()')
        await t.until('document.getElementById("clipsay").textContent.length>5')
        try:
            await t.cmd('Browser.close')
        except websockets.ConnectionClosed:
            pass


shutil.rmtree(T, ignore_errors=True)
os.makedirs(T)
files()
PHONE = subprocess.Popen([sys.executable, '-B', H + r'\tests\run_pc.py', 'serve', str(PORT)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, creationflags=low)
while 'http' not in (line := PHONE.stdout.readline()):
    assert line, 'the server did not start'
b = subprocess.Popen([BROWSER, '--headless=new', '--user-data-dir=' + T + r'\profile', '--remote-debugging-port=%d' % DEBUG, '--no-first-run', '--mute-audio', '--disable-breakpad', '--disable-crash-reporter', '--disable-gpu', '--lang=en-US',
                      '--accept-lang=en-US', '--disable-background-networking', '--disable-component-update', 'about:blank'], creationflags=low, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    asyncio.run(test())
    print('ALL OK, %d checks' % checks)
finally:
    if PHONE.poll() is None:
        PHONE.communicate('\n', 30)
    try:
        b.wait(15)
    except subprocess.TimeoutExpired:
        b.terminate()
    time.sleep(1)
    shutil.rmtree(T, ignore_errors=True)
