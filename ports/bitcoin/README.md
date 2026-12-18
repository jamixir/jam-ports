# A Bitcoin node in CoreVM

This port runs [Mako](https://github.com/chjj/mako/tree/41ef1040cf7872cfdfa506ab305dc8ce7c458ac1)
inside a JAM guest. It uses Mako’s Bitcoin mainnet chain, consensus checks, mempool, block files and
LCDB database. The node runs offline. It gets blocks from a pinned test corpus and an optional console.
It does not connect to Bitcoin peers, serve HTTP RPC, create a wallet, mine or sync to the current tip.

## Run it

From the repository root with the [toolchain](../../README.md#install) installed, run

```sh
make -C ports/bitcoin run
tests/bitcoin.sh
tests/network.sh bitcoin
```

The last command starts six local validators. To watch the output yourself, start `bin/jam-net up`,
run `make -C ports/bitcoin deploy`, select the Bitcoin VM in the [monitor](http://127.0.0.1:4173),
then stop with `bin/jam-net down`. The batch guest traps on a failed check so the builder can
distinguish a failed assertion from a normal halt.

## What the guest checks

1. Open a mainnet node at genesis. Change one nonce bit in the first block and require a `high-hash` rejection.
2. Submit the first ten complete blocks with proof-of-work and block-body verification enabled.
   Check the height after each block and compare the final hash against
   `000000002c05cc2e78923c34df87fd108b22221ac6076c18f3ade378a4d915e9`.
3. Destroy and recreate the node within this VM. Read the stored block and check the unspent
   coinbase output at height 10, including its value of 5,000,000,000 satoshis.
4. In the console test, reject malformed data and a block with trailing bytes, then accept the real
   eleventh block. Python independently checks the header hashes, previous-block links, single-transaction
   Merkle roots and the proof-of-work target for this range.

For local console input, run `make -C ports/bitcoin run ARGS=--console`. On the network, set
[the input key](../../docs/guide.md#playing-live) before deploying with `ARGS=--console`. Enter `getblockcount`,
`getbestblockhash`, `submitblock HEX` or `stop`. One line carries one block of up to 64 KiB.
The console limits apply to this demonstration. Large modern blocks and an unrestricted chain do not fit
the guest budget. Guest files survive a database reopen inside the VM and disappear when the VM is discarded.

## Adaptations

The build verifies a pinned archive and compiles a separate copy of Mako’s node lifecycle with
`offline.patch`. It omits network and wallet callbacks. The chain validation code is unchanged.
The chain uses one thread and a 1 MiB cache. JAM supplies a deterministic seed for rolling filters.
**Never generate keys or handle funds with this port.** The tests use public historical blocks only.

Mako and the patch are MIT licensed. The pinned source includes its [licence](https://github.com/chjj/mako/blob/41ef1040cf7872cfdfa506ab305dc8ce7c458ac1/LICENSE).
