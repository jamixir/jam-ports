#!/bin/bash
set -euo pipefail
top=$1 port=$2
cmake -B build --toolchain "$top/sysroot/jam.cmake" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DCMAKE_BUILD_TYPE=Release -DMAKO_ASM=OFF -DMAKO_PORTABLE=ON -DMAKO_TESTS=OFF \
    -DMAKO_PTHREAD=OFF -DCMAKE_C_FLAGS="-ffunction-sections -fdata-sections"
cmake --build build --parallel 3 --target mako_node
# Leave the upstream tree intact, including the original node implementation.
patch -s -o - src/node/node.c <"$port/offline.patch" >build/offline.c
# Only ship blocks 1 through 10 from Mako's mainnet test corpus.
sed -n '1,11p' test/data/chain_vectors_main.h >build/blocks.h
echo '};' >>build/blocks.h
jam-cc -O2 -g -DBTC_HAVE_INT128 -DBTC_PORTABLE -Iinclude -Ideps/lcdb/include -Isrc/node -Ibuild \
    -ffunction-sections -fdata-sections build/offline.c "$port/main.c" -Wl,--gc-sections,--wrap=btc__sysrand \
    build/libnode.a build/libbase.a build/libio.a build/libmako.a build/deps/lcdb/liblcdb.a -o bitcoin-node
