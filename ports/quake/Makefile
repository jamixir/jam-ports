# Quake (1996), through quakegeneric and its SDL2 front-end, unchanged. It has no sound: the engine
# comes with snd_null only.
NAME    = quake
VERSION = 1.09
LICENSE = GPL-2.0-or-later
AUTHOR  = id Software, quakegeneric contributors
GIT     = https://github.com/erysdren/quakegeneric.git
REV     = 13052102577c629650cf07a46151a4b6e1b19c3c
PATCHES = screen.patch
# Its makefile asks for -m32; jam-cc puts its own target after it, so the program is still 64-bit.
# R_RenderView stops if its stack is more than 10,000 bytes away from R_Init's, and inlining puts the
# renderer's stack arrays in its frame: r_main.c is built first, without inlining.
QUAKE_CC = CC="jam-cc $(FLAGS) -O2 -flto -w"
BUILD   = make -C source $(QUAKE_CC) CFLAGS=-fno-inline r_main.o && make -C source $(QUAKE_CC) quakegeneric
BINARY  = source/quakegeneric
ROOT    = data

include ../../port.mk

# The shareware episode, as id Software lets it be given away. QUAKE_ID1=DIR takes DIR/pak0.pak instead
QUAKE_ID1 ?=
PAK0_SHA256 = 35a9c55e5e5a284a159ad2a62e0e8def23d829561fe2f54eb402dbc0a9a946af
.PHONY: data
data:
	@mkdir -p $@/id1
	@if ! echo "$(PAK0_SHA256)  $@/id1/pak0.pak" | shasum -a 256 -c --status 2>/dev/null; then \
		if [ -n "$(QUAKE_ID1)" ]; then cp "$(QUAKE_ID1)/pak0.pak" $@/id1/pak0.pak; else \
		$(TOP)bin/jam-download https://www.libsdl.org/projects/quake/data/quakesw-1.0.6.tar.gz \
			d173e9f828b932a8160d4c65927281d0c28131cd922f0bf0d69e92a35185b499 $(TOP)build/quake/quakesw-1.0.6.tar.gz && \
		tar -xzf $(TOP)build/quake/quakesw-1.0.6.tar.gz -C $@ id1/pak0.pak; fi; \
		echo "$(PAK0_SHA256)  $@/id1/pak0.pak" | shasum -a 256 -c --status || \
			{ echo "$@/id1/pak0.pak is not the shareware pak0.pak of Quake 1.06" >&2; exit 1; }; \
	fi
