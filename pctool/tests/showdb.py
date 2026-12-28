import sqlite3
import sys

c = sqlite3.connect(sys.argv[1])
c.row_factory = sqlite3.Row
for t in ('ZGENERICASSET', 'ZADDITIONALASSETATTRIBUTES', 'ZGENERICALBUM', 'ZALBUMLIST', 'Z_8ASSETS', 'Z_7ALBUMLISTS', 'Z_PRIMARYKEY'):
    print('==', t)
    for r in c.execute('select * from ' + t):
        print({k: (v if not isinstance(v, bytes) else v[:160]) for k, v in zip(r.keys(), r) if v is not None})
print([tuple(r) for r in c.execute("select type,name,sql from sqlite_master where type='trigger' or sql is null")])
print(c.execute('pragma journal_mode').fetchone()[0], c.execute('pragma user_version').fetchone()[0], c.execute('pragma integrity_check').fetchone()[0])
