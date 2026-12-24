"""What switches.c needs in b11\\daemon-src: {file: [(old, new)]}, each old text exactly once. settings.c and trial.c go away (GONE)."""
GONE = ('settings.c', 'trial.c')
EDITS = {
    'daemon.c': [
        ('extern void leo_settings_boot(void), leo_settings_tick(int last);\nextern void leo_trial_boot(void), leo_trial_tick(int last), leo_plain_tick(void), leo_gps_tick(void);\n',
         'extern void leo_switches_boot(void), leo_switches_tick(int last); /* switches.c */\nextern void leo_plain_tick(void), leo_gps_tick(void);\n'),
        (' leo_settings_boot();\n leo_trial_boot();\n', ' leo_switches_boot();\n'),
        ('  leo_settings_tick(0);\n  leo_trial_tick(0);\n', '  leo_switches_tick(0);\n'),
        # one sector, so it comes before the settings are saved: that can take longer than the system waits
        (' leo_settings_tick(1);\n leo_trial_tick(1);\n', ' leo_switches_tick(1);\n'),
    ],
    'save.c': [
        ('static void read_boot(int bad)\n{\n	(void)memcpy(',
         'static struct leo_clean_record mine;    /* what switches.c wrote last in this run */\nstatic int ours;\nstatic void read_boot(int bad)\n{\n	(void)memcpy('),
        (''' * Behind the counter is the record of the GPU switch (settings.c, leo_hd2.h). Files without it are read as before, and
 * a program that does not know it reads the counter and writes zeros over the rest: then there is no record.
 * Behind that is the record of the test features (trial.c, leo_test.h), with the same rule.
''', ''' * Bytes 8 to 63 held two records of older versions; they are not read any more and become zeros.
 * From byte 64 on is the record of the risky switches (switches.c, leo_clean.h). A program that does not know it reads the
 * counter and writes zeros over the rest: then there is no record.
'''),
        ('#include "leo_hd2.h"\n#include "leo_test.h"\n', '#include "leo_clean.h"\n'),
        ('typedef struct { leo_u32 magic, fails; struct leo_hd2_record gpu; struct leo_test_record trial; } Boot; /* at LEO_RECORD_AT, LEO_TEST_AT */\n'
         'typedef char Places[sizeof(struct leo_hd2_record) == 16 && sizeof(struct leo_test_record) == 40 && sizeof(Boot) == LEO_TEST_AT + 40 ? 1 : -1];\n',
         'typedef struct { leo_u32 magic, fails, older[14]; struct leo_clean_record clean; } Boot; /* at LEO_CLEAN_AT */\n'
         'typedef char Places[sizeof(struct leo_clean_record) == 64 && sizeof(Boot) == LEO_CLEAN_AT + 64 ? 1 : -1];\n'),
        ('	if (bad || sector0.magic != BOOT_MAGIC || !leo_hd2_record_good(&sector0.gpu)) (void)memset(&sector0.gpu, 0, sizeof sector0.gpu);\n'
         '	if (bad || sector0.magic != BOOT_MAGIC || !leo_test_good(&sector0.trial)) (void)memset(&sector0.trial, 0, sizeof sector0.trial);\n',
         '	(void)memset(sector0.older, 0, sizeof sector0.older);\n'
         '	if (ours) sector0.clean = mine;                 /* a mark that could not be erased must not come back from the card */\n'
         '	else if (bad || sector0.magic != BOOT_MAGIC || !leo_clean_good(&sector0.clean)) (void)memset(&sector0.clean, 0, sizeof sector0.clean);\n'),
        ('''/* for settings.c. -1 = no HD2SAVE.BIN, 0 = no record in it, 1 = read */
int leo_save_record(struct leo_hd2_record *out)
{
	if (call(OPEN, 0) || answer.sectors < 64) return -1;
	read_boot(call(READ, 0));
	*out = sector0.gpu;
	return out->magic != 0;
}

/* 0 = written; the kernel reads the sector back and compares */
int leo_save_set_record(leo_u32 want, leo_u32 state)
{
	struct leo_hd2_record r = { LEO_RECORD_MAGIC, want, state, 0 };
	r.check = leo_hd2_record_sum(&r);
	if (sector0.magic != BOOT_MAGIC) return 1;     /* never read: its counter is not known */
	sector0.gpu = r;
	return put_boot() != 0;
}

/* for trial.c, the same way */
int leo_save_trial(struct leo_test_record *out)
{
	if (call(OPEN, 0) || answer.sectors < 64) return -1;
	read_boot(call(READ, 0));
	*out = sector0.trial;
	return out->magic != 0;
}
int leo_save_set_trial(const struct leo_test_record *in)
{
	if (sector0.magic != BOOT_MAGIC) return 1;
	sector0.trial = *in;
	return put_boot() != 0;
}
''', '''/* for switches.c. -1 = no HD2SAVE.BIN or it cannot be read, 0 = no record in it, 1 = read */
int leo_save_clean(struct leo_clean_record *out)
{
	(void)memset(out, 0, sizeof *out);
	if (call(OPEN, 0) || answer.sectors < 64 || call(READ, 0)) return -1;
	read_boot(0);
	*out = sector0.clean;
	return out->magic != 0;
}

/* 0 = written; the kernel reads the sector back and compares */
int leo_save_set_clean(const struct leo_clean_record *in)
{
	if (sector0.magic != BOOT_MAGIC) return 1;     /* never read: its counter is not known */
	sector0.clean = mine = *in;
	ours = 1;
	return put_boot() != 0;
}
'''),
    ],
}
