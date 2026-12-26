"""make_app.py   the Flashlight app of torch\\app\\main.m, which also uses the saved fine step -> flashlight-level\\app\\new\\Flashlight (program only).
Look and rows as before. The three buttons still work; a tap on one of them forgets the fine step. torch\\ is only read."""
import os
import shutil
import sys
from pathlib import Path

sys.dont_write_bytecode = True
H = Path(__file__).resolve().parents[1]
W, A = H.parent, H / 'app'
EDITS = [
    ('	return IORegistryEntrySetCFProperties(service, (CFTypeRef)[NSDictionary dictionaryWithObject:[NSNumber numberWithInt:level] forKey:@"level"]);\n',
     '''	NSMutableDictionary *order = [NSMutableDictionary dictionaryWithObject:[NSNumber numberWithInt:level] forKey:@"level"];
	/* the brightness set in Settings; a kernel without steps ignores it */
	NSInteger step = [[NSUserDefaults standardUserDefaults] integerForKey:@"step"];
	if (level && step >= 1 && step <= 23) [order setObject:[NSNumber numberWithInteger:step] forKey:@"step"];
	return IORegistryEntrySetCFProperties(service, (CFTypeRef)order);
'''),
    ('	[[NSUserDefaults standardUserDefaults] setInteger:_wanted forKey:@"level"];\n',
     '	[[NSUserDefaults standardUserDefaults] setInteger:_wanted forKey:@"level"];\n	[[NSUserDefaults standardUserDefaults] removeObjectForKey:@"step"];\n'),
    ('- (void)toggle { [self set:TorchLevel() > 0 ? 0 : _wanted]; }\n',
     '''- (void)toggle {
	if (TorchLevel() <= 0) {                        /* it may have been changed in Settings meanwhile */
		[[NSUserDefaults standardUserDefaults] synchronize];
		int level = (int)[[NSUserDefaults standardUserDefaults] integerForKey:@"level"];
		if (level >= 1 && level <= 3) { _wanted = level; _levels.selectedSegmentIndex = level - 1; }
	}
	[self set:TorchLevel() > 0 ? 0 : _wanted];
}
'''),
]
text = (W / 'torch' / 'app' / 'main.m').read_text(encoding='utf-8')
for a, b in EDITS:
    assert text.count(a) == 1, a
    text = text.replace(a, b)
t = A / 'tree'                                       # build_app.py works below its own parent folder
(t / 'app').mkdir(parents=True, exist_ok=True)
(t / 'app' / 'main.m').write_text(text, encoding='utf-8', newline='\n')
tool = (W / 'torch' / 'tools' / 'build_app.py').read_text(encoding='utf-8')
for a, b in (('HERE = Path(__file__).resolve().parents[1]', 'HERE = Path(%r)' % str(t)), ("str(HERE.parent / 'wifi-panel' / 'tools')", repr(str(W / 'wifi-panel' / 'tools')))):
    assert tool.count(a) == 1, a
    tool = tool.replace(a, b)
exec(compile(tool, 'build_app.py', 'exec'), {'__name__': '__main__', '__file__': str(t)})
os.makedirs(A / 'new', exist_ok=True)
shutil.copyfile(t / 'out' / 'Flashlight.app' / 'Flashlight', A / 'new' / 'Flashlight')
shutil.rmtree(t)
