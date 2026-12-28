"""apply.py PAGE-DIR [write | undo]   the switch "Wi-Fi Location" for the page "HTC HD2", into a copy of the page's source folder
(hd2-settings\\check\\made\\panel = page 524FA74C, or cell\\ios\\made\\panel = the one with Mobile Data). No second word = only look.
Changes HD2SettingsController.m and texts.py. Undo puts exactly the old text back. Off until somebody switches it on; it writes
WifiLocation into org.htcleo.hd2settings.plist, which leo-wifiloc.dylib reads itself: no daemon, no kernel command.
The part is shown only when /usr/lib/leo-wifiloc.dylib is on the card."""
import os
import sys

M = 'HD2SettingsController.m'
LIB = '/usr/lib/leo-wifiloc.dylib'
TEXTS = {
    'WIFILOC': ('Wi-Fi Location', 'Wi-Fi 定位', 'Wi-Fi 定位', 'Wi-Fi 位置情報'),
    'WIFILOC_NOTE': ('On: when an app asks where you are, the hardware addresses of the Wi-Fi networks nearby are sent to Apple, and Apple answers with an approximate position. '
                     'It also works indoors. Location Services has to be on and Wi-Fi connected. Off: nothing is sent.',
                     '打开：App 需要位置时，会把附近 Wi-Fi 网络的硬件地址发送给 Apple，由 Apple 返回大概位置，室内也能用。需要打开定位服务并连接 Wi-Fi。关闭：不会发送任何内容。',
                     '開啟：App 需要位置時，會把附近 Wi-Fi 網路的硬體位址傳送給 Apple，由 Apple 傳回大概位置，室內也能用。需要開啟定位服務並連接 Wi-Fi。關閉：不會傳送任何內容。',
                     'オン：App が位置を求めると、近くの Wi-Fi ネットワークのハードウェアアドレスを Apple に送信し、Apple からおおよその位置を受け取ります。屋内でも使えます。位置情報サービスと Wi-Fi 接続が必要です。オフ：何も送信しません。'),
}
EDITS = [
    (M, '\tcase KindGps: return [NSNumber numberWithBool:hd2s_gps_on(', '\tcase KindWifiLocation: return [NSNumber numberWithBool:Number(@"WifiLocation") == 1];\n\tcase KindGps: return [NSNumber numberWithBool:hd2s_gps_on('),
    (M, 'enum { KindGpsShown = 22 };\n', 'enum { KindGpsShown = 22, KindWifiLocation = 71 };      /* the switch that gps/assist/src/leo_wifiloc.c reads */\n'),
    (M, '\tif (kind == KindGps) {\n\t\tPut(@"Gps",', '''	if (kind == KindWifiLocation) {
		Put(@"WifiLocation", [value boolValue]);
		CFPreferencesAppSynchronize(HD2S_DOMAIN);
		[row setProperty:[self hd2Now:row] forKey:SHOWN];
		return;
	}
	if (kind == KindGps) {
		Put(@"Gps",'''),
    (M, '\tBOOL turns = _hd2HasTest &&', '''	if (!access("%s", 0)) {
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"WIFILOC_NOTE"]]];
		[list addObject:[self hd2Switch:@"WIFILOC" kind:KindWifiLocation key:0 enabled:YES]];
	}
	BOOL turns = _hd2HasTest &&''' % LIB),
    ('texts.py', "LANGUAGES = ('English', ", 'WIFILOC = %s\nassert not set(WIFILOC) & set(NEW)\nNEW.update(WIFILOC)\nLANGUAGES = (\'English\', ' % ascii(TEXTS)),
]


def change(texts, undo):
    bad = 0
    for name, old, new in reversed(EDITS) if undo else EDITS:
        t = texts[name]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', name, t.count(a), repr(old[:80]))
            bad = 1
            continue
        texts[name] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    if not args or args[1:] not in ([], ['write'], ['undo']):
        sys.exit(__doc__)
    src, undo = os.path.abspath(args[0]) + '\\', args[1:] == ['undo']
    texts = {}
    for n in (M, 'texts.py'):
        with open(src + n, 'rb') as f:
            texts[n] = f.read()
    change(texts, undo)
    print('all places found')
    if args[1:]:
        for n, t in texts.items():
            with open(src + n, 'wb') as f:
                f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
