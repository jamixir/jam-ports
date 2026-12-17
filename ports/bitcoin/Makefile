# Mako's chain, mempool and database inside one CoreVM guest.
NAME    = bitcoin
VERSION = 41ef104
AUTHOR  = Christopher Jeffrey
LICENSE = MIT
URL     = https://codeload.github.com/chjj/mako/tar.gz/41ef1040cf7872cfdfa506ab305dc8ce7c458ac1
SHA256  = 8e50dc69ac957c9ed22f4756f102d74f075894fd5308f73534d05f51fb23a11a
INPUTS := $(shell shasum -a 256 build.sh offline.patch main.c | shasum -a 256 | cut -c1-24)
BUILD   = bash "$(CURDIR)/build.sh" "$(TOP)" "$(CURDIR)" $(INPUTS)
BINARY  = bitcoin-node

include ../../port.mk

.PHONY: vectors
vectors: $(FETCHED)
	@sed -n '2,12p' "$(SRC)/test/data/chain_vectors_main.h" | cut -d '"' -f2
