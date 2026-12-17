# JavaScript: the QuickJS-ng engine, unchanged. bin/jam-js runs any script with it.
NAME    = javascript
VERSION = 0.18.0
LICENSE = MIT
AUTHOR  = Fabrice Bellard, Charlie Gordon and the QuickJS-ng contributors
GIT     = https://github.com/quickjs-ng/quickjs.git
REV     = d7215b0ad3fc2c562e8317fd9bca058fd4863804
BUILD   = $(CMAKE) -B build && cmake --build build --target qjs_exe -j8
BINARY  = build/qjs
ROOT    = files
SCRIPT  = demo.js
# _jam.js adds what small programs use of Node.js
ARGS    = --std _jam.js $(SCRIPT)
# A script that needs more than this ends with "out of memory". The engine lets it use 1 MB of stack.
STACK   = 1310720
HEAP    = 10485760

include ../../port.mk
