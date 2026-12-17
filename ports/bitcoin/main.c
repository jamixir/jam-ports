/* Mako in an offline JAM service. The console transports raw Bitcoin blocks. */
#include <stdio.h>
#include <sys/random.h>
#include <stdlib.h>
#include <string.h>
#include <node/node.h>
#include <node/chain.h>
#include <mako/block.h>
#include <mako/encoding.h>
#include <mako/coins.h>
#include <mako/network.h>
#include <mako/util.h>
#include "blocks.h"

/* Public deterministic seed for Mako's rolling filters only. Never use for keys. */
int __wrap_btc__sysrand(void *dst, size_t size) {
    return getrandom(dst, size, 0) == (ssize_t)size;
}

#define TIP "000000002c05cc2e78923c34df87fd108b22221ac6076c18f3ade378a4d915e9"

/* Make failure observable even to a builder that reports only the VM outcome. */
static void require(int ok, const char *what) {
    if (!ok) {
        fprintf(stderr, "Bitcoin check failed: %s\n", what);
        fflush(NULL);
        __builtin_trap();
    }
}

static btc_node_t *start(void) {
    btc_node_t *node = btc_node_create(btc_mainnet);
    btc_chain_set_threads(node->chain, 1);
    btc_chain_set_cache(node->chain, 1024 * 1024);
    require(btc_node_open(node, "/bitcoin", 0), "open chain");
    return node;
}

static void stop(btc_node_t *node) {
    btc_node_close(node);
    btc_node_destroy(node);
}

static int submit(btc_chain_t *chain, const char *hex, int corrupt) {
    size_t n = strlen(hex);
    if (!n || n % 2 || n > 2 * 65536) return 0;
    uint8_t *raw = malloc(n / 2);
    if (!raw) return 0;
    btc_block_t block;
    btc_block_init(&block);
    int ok = btc_base16_decode(raw, hex, n);
    if (ok && corrupt && n >= 160) raw[76] ^= 1; /* nonce */
    const uint8_t *cursor = raw;
    size_t left = n / 2;
    if (ok) ok = btc_block_read(&block, &cursor, &left) && left == 0;
    free(raw);
    if (ok) ok = btc_chain_add(chain, &block, BTC_BLOCK_DEFAULT_FLAGS, -1);
    btc_block_clear(&block);
    return ok;
}

static const char *tip(btc_chain_t *chain, char hash[65]) {
    btc_hash_export(hash, btc_chain_tip(chain)->hash);
    hash[64] = 0;
    return hash;
}

static void console(btc_chain_t *chain) {
    /* Leave room for validation and chain state in a small JAM guest. */
    char hash[65], line[2 * 65536 + 16];
    while (fgets(line, sizeof(line), stdin)) {
        if (!strchr(line, '\n') && !feof(stdin)) {
            int c;
            while ((c = getchar()) != '\n' && c != EOF) {}
            puts("rejected");
            fflush(stdout);
            continue;
        }
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "stop")) break;
        if (!strcmp(line, "getblockcount")) printf("%d\n", btc_chain_height(chain));
        else if (!strcmp(line, "getbestblockhash")) puts(tip(chain, hash));
        else if (!strncmp(line, "submitblock ", 12))
            puts(submit(chain, line + 12, 0) ? "accepted" : "rejected");
        else puts("getblockcount | getbestblockhash | submitblock HEX | stop");
        fflush(stdout);
    }
}

int main(int argc, char **argv) {
    char hash[65];
    puts("Mako Bitcoin mainnet | offline");
    btc_node_t *node = start();
    btc_chain_t *chain = node->chain;
    require(btc_chain_height(chain) == 0, "genesis");
    require(!submit(chain, chain_vectors_main[0], 1), "invalid proof accepted");
    require(!strcmp(btc_chain_error(chain)->reason, "high-hash"), "proof rejection");
    puts("Rejected modified nonce: high-hash");
    for (int i = 0; i < 10; ++i) {
        require(submit(chain, chain_vectors_main[i], 0), "submit block");
        require(btc_chain_height(chain) == i + 1, "chain height");
    }
    require(!strcmp(tip(chain, hash), TIP), "mainnet tip");
    printf("Verified height 10: %s\n", hash);
    stop(node);
    node = start();
    require(btc_chain_height(node->chain) == 10 && !strcmp(tip(node->chain, hash), TIP),
            "reopen tip");
    btc_block_t *last = btc_chain_get_block(node->chain, btc_chain_tip(node->chain));
    require(last && last->txs.length == 1, "read stored block");
    btc_coin_t *coin = btc_chain_coin(node->chain, last->txs.items[0]->hash, 0);
    require(coin && coin->height == 10 && coin->coinbase && !coin->spent &&
            coin->output.value == 5000000000LL, "unspent coinbase");
    btc_coin_destroy(coin);
    btc_block_destroy(last);
    puts("Reopened chain database at height 10 and verified the unspent coinbase");
    if (argc > 1 && !strcmp(argv[1], "--console")) console(node->chain);
    stop(node);
    puts("Bitcoin checks passed");
    return 0;
}
