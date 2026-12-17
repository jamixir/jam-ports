# A Game Boy: the Peanut-GB emulator with its own SDL2 front-end, unchanged.
NAME    = gameboy
VERSION = 1.0
LICENSE = MIT
AUTHOR  = Mahyar Koshkouei
GIT     = https://github.com/deltabeard/Peanut-GB.git
REV     = d0bcca771c83a2638c93a9ae61f3d51f226dc905
BUILD   = make -C examples/sdl2 $(TOOLS) OPT="-O2 -flto -DAUDIO_SAMPLE_RATE=16384"
BINARY  = examples/sdl2/peanut-sdl
FLAGS   = -Wl,-mllvm,-unroll-allow-partial,-mllvm,-unroll-threshold=3000,-mllvm,-unroll-partial-threshold=600
ROOT    = data
ARGS    = tobu.gb

include ../../port.mk

# Tobu Tobu Girl, by Tangram Games: code MIT, graphics and music CC BY 4.0
.PHONY: data
data:
	$(TOP)bin/jam-download https://raw.githubusercontent.com/gbdev/database/d345ef2a03a97ede6977c7130e7055e065afa87d/entries/tobutobugirl/tobu.gb \
		5d3871cae77db2287807e8914fd21f76203e73aa3fec20955489d45cb4571d8f $@/tobu.gb
	cp files/* $@
