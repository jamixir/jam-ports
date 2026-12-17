# Zork I (1980), a text adventure. Frotz runs it, in its version for plain terminals, unchanged.
# make run plays it here; on the network, type in the monitor.
NAME    = zork
VERSION = 2.55
LICENSE = GPL-2.0-or-later
AUTHOR  = Infocom; David Griffith and others (Frotz)
GIT     = https://gitlab.com/DavidGriffith/frotz.git
REV     = acf205585a9472d27c07c0fe62da4b8bc89d1ec7
BUILD   = make dumb UNAME_S=Linux $(TOOLS)
BINARY  = dfrotz
ROOT    = data
ARGS    = zork1.z3

include ../../port.mk

# The game itself: Microsoft released it under the MIT licence
.PHONY: data
data:
	$(TOP)bin/jam-download https://raw.githubusercontent.com/historicalsource/zork1/97b7b3d68c075dd9af7da499c3e9690ada3471fd/COMPILED/zork1.z3 \
		37084966477dff679282de42974b2077156b1bd68fad92a65d4ea94d8eb64d79 $@/zork1.z3
