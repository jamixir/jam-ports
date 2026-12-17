# LevelDB, unchanged, going through its own test of the C interface. It is the example of a library in C++
# that is built with CMake, writes files and has a thread.
NAME    = leveldb
VERSION = 1.23
LICENSE = BSD-3-Clause
AUTHOR  = The LevelDB Authors
URL     = https://github.com/google/leveldb/archive/refs/tags/1.23.tar.gz
SHA256  = 9a37f8a6174f09bd622bc723b55881dc541cd50747cbd08831c2a82d620f6d76
BUILD   = $(CMAKE) -B build -DLEVELDB_BUILD_TESTS=OFF -DLEVELDB_BUILD_BENCHMARKS=OFF && \
          cmake --build build --target leveldb && \
          jam-cc -O2 -w -Iinclude -c db/c_test.c && jam-c++ c_test.o build/libleveldb.a -o c_test
BINARY  = c_test

include ../../port.mk
