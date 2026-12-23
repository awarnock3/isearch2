SQLite 3.55.0 amalgamation (public domain), from
https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip
SHA3-256 d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214
(as published on https://www.sqlite.org/download.html).

Only sqlite3.c and sqlite3.h are used. They are compiled into the engine with
SQLITE_THREADSAFE=0, SQLITE_OMIT_LOAD_EXTENSION and SQLITE_ENABLE_FTS5, so no extra libraries are needed.
