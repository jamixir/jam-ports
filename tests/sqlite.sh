#!/bin/bash
# Needs the built SQLite port. Simulate an interrupted transaction on a private
# fixture and let the guest recover it. The original host files must not change.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
work=$(mktemp -d "$PWD/build/tests/sqlite.XXXXXX")
mkdir "$work/root"
python3 - "$work/root/hot.db" <<'PY'
import os, sqlite3, sys
db = sqlite3.connect(sys.argv[1])
db.executescript("""
    PRAGMA page_size=1024;
    PRAGMA journal_mode=DELETE;
    PRAGMA synchronous=FULL;
    PRAGMA cache_size=5;
    CREATE TABLE t(value INTEGER, data BLOB);
""")
db.executemany("INSERT INTO t VALUES (1, zeroblob(800))", [()] * 128)
db.commit()
db.execute("BEGIN IMMEDIATE")
db.execute("UPDATE t SET value=2")
# More pages than the cache can hold should have been written back already.
assert os.stat(sys.argv[1] + "-journal").st_size > 512
assert sqlite3.connect("file:" + sys.argv[1] + "?immutable=1", uri=True).execute("SELECT max(value) FROM t").fetchone()[0] == 2
os._exit(0)
PY
shasum -a 256 "$work"/root/* >"$work/before"
sysroot/bin/jam-run --root "$work/root" build/sqlite/sqlite.corevm sqlite -batch -list -noheader hot.db \
	'SELECT count(*),sum(value) FROM t; PRAGMA integrity_check;' >"$work/result" 2>"$work/log"
grep -qx '128|128' "$work/result"
grep -qx ok "$work/result"
shasum -a 256 -c "$work/before" >/dev/null
echo "ok      SQLite recovered an interrupted transaction without changing the host files"
