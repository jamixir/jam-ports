# Tyrian (1995), through its open-source engine OpenTyrian, unchanged.
NAME    = tyrian
VERSION = 2.1
LICENSE = GPL-2.0-or-later
AUTHOR  = The OpenTyrian Development Team
GIT     = https://github.com/opentyrian/opentyrian.git
REV     = 26e40a2012903812f16aae5dd6af2be50b96b5cb
PATCHES = screen.patch
# Highest frames per package in the 24-second local sweep (patched with AUDIO=12000).
ifdef PATCHED
FLAGS   = -Wl,-mllvm,-inline-threshold=500
else
FLAGS   = -Wl,-mllvm,-unroll-allow-partial,-mllvm,-unroll-threshold=300,-mllvm,-unroll-partial-threshold=300
endif
BUILD   = make $(TOOLS) CFLAGS="-O2 -flto -w"
BINARY  = opentyrian
ROOT    = data
ARGS    = --data=/

include ../../port.mk

# Tyrian 2.1 itself is freeware; its programs for DOS are left out
.PHONY: data
data:
	$(TOP)bin/jam-download https://camanis.net/tyrian/tyrian21.zip \
		7790d09a2a3addcd33c66ef063d5900eb81cc9c342f4807eb8356364dd1d9277 $(TOP)build/tyrian/tyrian21.zip
	mkdir -p $@
	unzip -joq $(TOP)build/tyrian/tyrian21.zip -d $@ -x '*.exe' '*.ovl' '*.ico' '*.box' '*.ini' '*.int' '*.diz' '*.tfp'
	cp files/* $@
