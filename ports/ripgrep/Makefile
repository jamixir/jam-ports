# ripgrep: searches text in files. Rust, with its own threads and no change.
NAME    = ripgrep
VERSION = 16.0.0
LICENSE = MIT OR Unlicense
AUTHOR  = Andrew Gallant
GIT     = https://github.com/BurntSushi/ripgrep
REV     = 669cb4c755db20b26c3af3d923c042ae224c7496
BUILD   = $(CARGO)
BINARY  = $(RUST_OUT)/rg
ROOT    = files
ARGS    = --no-config --line-number --heading jam

include ../../port.mk
