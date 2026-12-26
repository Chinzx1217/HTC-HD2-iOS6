"""agg.py RUNS.txt   counts the snapshots of a runs.py file by the SpringBoard / UIKit / QuartzCore job they are in (one snapshot is about 16 ms)."""
import collections
import re
import sys

JOBS = [('keyboard', r'setShowsKeyboard|__becomeFirstResponder|_startObservingForKeyboard|UIKeyboard|UIKB|executeTransition|TextInput'),
        ('icon views made/recycled', r'showIconImagesFromColumn|recycleViewForIcon|iconViewForIcon'),
        ('page index', r'updateCurrentIconListIndexAndVisibility'),
        ('wallpaper + dimming', r'adjustViewsForTransition|SBWallpaperView'),
        ('rasterise', r'setShouldRasterize'),
        ('search results', r'updateResultsIfNecessary|SBSearchModel|SBSearchController'),
        ('scrollViewDidScroll other', r'scrollViewDidScroll'),
        ('display (drawing)', r'CA5Layer7displayEv|display_if_needed'),
        ('layout', r'layout_if_needed'),
        ('commit encode', r'commit_layer|commit_if_needed|Encoder|Render7Message|encode'),
        ('commit fence wait', r'Fence4wait'),
        ('commit other', r'commit_transaction|Transaction6commit'),
        ('gesture', r'GestureRecognizer'),
        ('event', r'PurpleEvent|HandleEvent'),
        ('idle wait', r'___CFRunLoopServiceMachPort')]
total, runs, now, last = collections.Counter(), [], None, ''
for line in open(sys.argv[1], encoding='utf-8'):
    if line.startswith('####'):
        now = collections.Counter()
        runs.append((line[5:].strip(), now))
    elif now is not None and ' st ' in line:
        stack = last if line.rstrip().endswith(' same') else line
        last = stack
        job = next((n for n, p in JOBS if re.search(p, stack)), 'other')
        now[job] += 1
        total[job] += 1
for n, c in total.most_common():
    print('%5d  %s' % (c, n))
for head, c in runs:
    print(head[:32], ', '.join('%s %d' % x for x in c.most_common()))
