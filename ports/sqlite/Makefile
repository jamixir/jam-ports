# The SQLite shell, unchanged. The database is a file that only exists in the program's memory.
# Without -flto, which makes it do sums with the address of a function: jam-link cannot express that.
NAME    = sqlite
VERSION = 3.55.0
LICENSE = blessing
AUTHOR  = D. Richard Hipp and others
URL     = https://sqlite.org/2026/sqlite-autoconf-3550000.tar.gz
SHA256  = 1d9c4569215c99f8e8e1c4a8aa405a89105de45bb1ce010a6bfba9dfa74049e8
BUILD   = make -f Makefile.fallback $(TOOLS) CFLAGS="-O2 -I." LIBS= sqlite3
BINARY  = sqlite3
ROOT    = files
ARGS    = planets.db ".read demo.sql"

include ../../port.mk
