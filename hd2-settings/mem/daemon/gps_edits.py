"""What gps.c needs in b8\\daemon-src: {file: [(old, new)]}, each old text exactly once."""
EDITS = {
    'daemon.c': [
        ('extern void leo_trial_boot(void), leo_trial_tick(int last), leo_plain_tick(void);\n',
         'extern void leo_trial_boot(void), leo_trial_tick(int last), leo_plain_tick(void), leo_gps_tick(void);\n'),
        ('  leo_plain_tick();\n', '  leo_plain_tick();\n  leo_gps_tick();\n'),
    ],
    # the settings are back and SpringBoard still waits: the place for Apple's location settings
    'save.c': [
        ('int leo_save_restore(void)\n{\n', 'extern void leo_location_keys(void); /* gps.c */\nint leo_save_restore(void)\n{\n'),
        ('\t\tif (storage && !kept) mark();\n\t\t(void)call(RESTORED, 0);\n', '\t\tif (storage && !kept) mark();\n\t\tleo_location_keys();\n\t\t(void)call(RESTORED, 0);\n'),
        ('\t\tready = 1;\n\t\t(void)call(RESTORED, 0);\n', '\t\tready = 1;\n\t\tleo_location_keys();\n\t\t(void)call(RESTORED, 0);\n'),
        ('\tif (storage) mark();\n\t(void)call(RESTORED, 0);\n', '\tif (storage) mark();\n\tleo_location_keys();\n\t(void)call(RESTORED, 0);\n'),
    ],
}
