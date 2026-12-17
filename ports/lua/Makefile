# The Lua interpreter, unchanged: any Lua script runs on JAM.
NAME    = lua
VERSION = 5.4.9
LICENSE = MIT
AUTHOR  = Lua.org, PUC-Rio
GIT     = https://github.com/lua/lua
REV     = 312b9efaa1061c2c4cad08554dbc1351c3270eef
BUILD   = make $(TOOLS) AR="jam-ar rc" CFLAGS="-O2 -flto" MYLDFLAGS= MYLIBS= lua
BINARY  = lua
ROOT    = files
ARGS    = demo.lua

include ../../port.mk
