"""HTC HD2 -> Extras: the row "Screen-Off Animation" shows short values (Original, AOSP), its choice page the long ones (Apple's own shortTitles). Seen cut in home's lib9 run.
For make_sim.py, last, after always_edits.py."""
FOLDER, FILES, INC_FILES, C_FILES = '', (), (), ()
X, T = 'HD2ExtrasPage.inc', 'extra_texts.py'
_row = """[list addObject:[self hd2List:@"EXTRA_LOCK_ANIMATION" kind:KindExtra key:ExtraLockLook values:[NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], nil]
		                       titles:[NSArray arrayWithObjects:[self hd2Text:@"EXTRA_LOCK_ANIMATION_OLD"], [self hd2Text:@"EXTRA_LOCK_ANIMATION_TV"], nil] enabled:runs]];
"""
EDITS = [
    (X, '/* ---- Hidden Apps: a tap', """@interface PSSpecifier (HD2Short)
- (void)setValues:(NSArray *)values titles:(NSArray *)titles shortTitles:(NSArray *)shortTitles;      /* the short ones stand in the row */
@end

/* ---- Hidden Apps: a tap"""),
    (X, _row, """NSArray *looks = [NSArray arrayWithObjects:[NSNumber numberWithInt:0], [NSNumber numberWithInt:1], nil];
		NSArray *names = [NSArray arrayWithObjects:[self hd2Text:@"EXTRA_LOCK_ANIMATION_OLD"], [self hd2Text:@"EXTRA_LOCK_ANIMATION_TV"], nil];
		PSSpecifier *look = [self hd2List:@"EXTRA_LOCK_ANIMATION" kind:KindExtra key:ExtraLockLook values:looks titles:names enabled:runs];
		[look setValues:looks titles:names shortTitles:[NSArray arrayWithObjects:[self hd2Text:@"EXTRA_LOCK_SHORT_OLD"], [self hd2Text:@"EXTRA_LOCK_SHORT_NEW"], nil]];
		[list addObject:look];
"""),
    (T, "    'EXTRA_LOCK_ANIMATION_OLD': (", """    'EXTRA_LOCK_SHORT_OLD': ('Original', '原版', '原版', 'オリジナル'),
    'EXTRA_LOCK_SHORT_NEW': ('AOSP', 'AOSP', 'AOSP', 'AOSP'),
    'EXTRA_LOCK_ANIMATION_OLD': ("""),
]
