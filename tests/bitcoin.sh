#!/bin/bash
# Real mainnet test vectors. No peer, wallet or host database.
set -euo pipefail
cd "$(dirname "$0")/.."
make -s -C ports/bitcoin all
mkdir -p build/tests
python3 - <<'PY'
from hashlib import sha256
from pathlib import Path
import subprocess as sp

program = 'build/bitcoin/bitcoin.corevm'
raw = sp.check_output(['make','-s','-C','ports/bitcoin','vectors'],text=True)
blocks = [bytes.fromhex(line) for line in raw.splitlines()]
assert len(blocks) == 11
digest = lambda data: sha256(sha256(data).digest()).digest()
tip = bytes.fromhex('000000000019d6689c085ae165831e934ff763ae46a2a6c172b3f1b60a8ce26f')[::-1]
hashes = []
for block in blocks:
    assert block[4:36] == tip and block[80] == 1
    assert digest(block[81:]) == block[36:68]
    tip = digest(block[:80])
    assert int.from_bytes(tip,'little') <= 0xffff << (8 * (0x1d - 3))
    hashes.append(tip[::-1].hex())
cmds = ['getblockcount','getbestblockhash','submitblock 01',
        'submitblock '+blocks[10].hex()+'00', 'submitblock '+blocks[10].hex(),
        'getblockcount','getbestblockhash','stop']
proc = sp.run(['sysroot/bin/jam-run',program,'bitcoin','--console'],check=True,
              text=True,input='\n'.join(cmds)+'\n',capture_output=True,timeout=60)
Path('build/tests/bitcoin.log').write_text(proc.stdout+proc.stderr)
lines = proc.stdout.splitlines()
for line in ['Rejected modified nonce: high-hash','Verified height 10: '+hashes[9],
             'Reopened chain database at height 10 and verified the unspent coinbase',
             '10',hashes[9],'rejected','rejected','accepted','11',hashes[10],'Bitcoin checks passed']:
    lines = lines[lines.index(line)+1:]
print('ok      Mako verified mainnet through height 11, including console submission and chain reopen')
PY
