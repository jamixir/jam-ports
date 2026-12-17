# DOOM (1993), through doomgeneric and its SDL2 front-end, unchanged.
NAME    = doom
VERSION = 1.10
LICENSE = GPL-2.0-or-later
AUTHOR  = id Software, doomgeneric contributors
GIT     = https://github.com/ozkl/doomgeneric.git
REV     = e257a09527062bfb986b6e5e0780839b6cbd5b71
PATCHES = screen.patch
# Highest frames per package in both 24-second local sweeps.
FLAGS   = -Wl,-mllvm,-unroll-runtime
# The original size of the picture: doomgeneric doubles it if nothing is said
BUILD   = make -C doomgeneric -f Makefile.sdl CC="jam-cc $(FLAGS) -O2 -flto -w -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200"
BINARY  = doomgeneric/doomgeneric
ROOT    = data
ARGS    = -iwad doom1.wad

include ../../port.mk

# The shareware episode comes in the CoreVM release: JAM_TOOLS says where that is, here or in config.env
JAM_TOOLS ?= $(shell [ ! -f $(TOP)config.env ] || (. $(TOP)config.env; echo $$JAM_TOOLS))
.PHONY: data
data:
	@[ -d "$(JAM_TOOLS)/doom-data" ] || { echo "DOOM needs its data: set JAM_TOOLS to the CoreVM release (README.md, Examples)" >&2; exit 1; }
	mkdir -p $@
	cp "$(JAM_TOOLS)"/doom-data/* $@
