"""put_db.py TARGET [--write]   test only: a Bookmarks.db as WebBookmarks of iOS 6 makes it (its own CREATE lines), with one bookmark of the owner's, on a test card"""
import os
import sqlite3
import sys

S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [os.path.dirname(S) + r'\cell\calls\ios']
import steps as s  # noqa: E402

SQL = """CREATE TABLE bookmarks (id INTEGER PRIMARY KEY, special_id INTEGER DEFAULT 0, parent INTEGER, type INTEGER, title TEXT, url TEXT COLLATE NOCASE,
 num_children INTEGER DEFAULT 0, editable INTEGER DEFAULT 1, deletable INTEGER DEFAULT 1, hidden INTEGER DEFAULT 0, hidden_ancestor_count INTEGER DEFAULT 0,
 order_index INTEGER NOT NULL, external_uuid TEXT, read INTEGER DEFAULT NULL, last_modified REAL DEFAULT NULL, server_id TEXT, sync_key TEXT, sync_data BLOB,
 added INTEGER DEFAULT 1, deleted INTEGER DEFAULT 0, extra_attributes BLOB DEFAULT NULL, local_attributes BLOB DEFAULT NULL, fetched_icon BOOL DEFAULT 0,
 icon BLOB DEFAULT NULL, dav_generation INTEGER DEFAULT 0, locally_added BOOL DEFAULT 0, archive_status INTEGER DEFAULT 0);
CREATE TABLE bookmark_title_words (id INTEGER PRIMARY KEY, bookmark_id INTEGER NOT NULL CONSTRAINT fk_bookmark_id REFERENCES bookmarks(id) ON DELETE CASCADE, word TEXT, word_index INTEGER);
CREATE TABLE folder_ancestors (id INTEGER PRIMARY KEY, folder_id INTEGER NOT NULL CONSTRAINT fk_ancestors_folder_id REFERENCES bookmarks(id) ON DELETE CASCADE, ancestor_id INTEGER NOT NULL);
CREATE INDEX special_id_index ON bookmarks (special_id);
CREATE INDEX autocomplete_index ON bookmarks (url);
CREATE INDEX folder_list_index ON bookmarks (parent, type, order_index);
CREATE INDEX group_index ON bookmarks (parent, order_index);
CREATE INDEX sync_index ON bookmarks (external_uuid);
INSERT INTO bookmarks (id, type, order_index, num_children, title, external_uuid) VALUES (0, 1, 0, 2, 'Root', 'Root');
INSERT INTO bookmarks (id, special_id, parent, type, order_index, num_children, editable, deletable, title, external_uuid) VALUES (1, 1, 0, 1, 0, 0, 0, 0, 'BookmarksBar', 'x');
INSERT INTO bookmarks (parent, type, order_index, title, url, external_uuid) VALUES (0, 0, 1, 'mine', 'http://example.com/', 'y');"""


def plan(c, _args):
    db = sqlite3.connect(':memory:')
    db.executescript(SQL)
    c.file('/private/var/mobile/Library/Safari/Bookmarks.db', db.serialize(), 501, 501, 0o644)
    return 'test Bookmarks.db'


s.run(__doc__, plan)