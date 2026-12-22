# Builds, tries and deploys a C program for JAM. A port is a directory with a Makefile that sets
# these variables and includes this file:
#
#   NAME, VERSION, LICENSE, AUTHOR   shown in the monitor
#   GIT, REV     where the program's source is, or
#   URL, SHA256  the same for a .tar.gz; without any of them, the port's own directory
#   PATCHES      files with changes that make it cheaper; only make PATCHED=1 uses them, and what it
#                builds is another program, NAME-patched
#   BUILD        the command that builds it there; $(TOOLS) tells a makefile to use our compiler, and
#                $(CMAKE) is cmake for JAM. For Rust it is $(CARGO), with BINARY = $(RUST_OUT)/PROGRAM
#   BINARY       the file that command makes
#   ROOT, ARGS   the directory with the files it sees, and its arguments
#   FLAGS        options for the compiler that suit this program: make tune finds them
#   VIDEO        WIDTHxHEIGHT@FPS of the picture sent out, to change what its window suggests
#   CODEC        0 to 14, best picture first: compresses the picture. More gas, less output
#   AUDIO        highest sound rate, if 24000 Hz is too expensive
#   HEAP         bytes that malloc can give: then it fails, before CoreVM ends a program that uses too much
#
#   make          builds build/NAME/NAME.corevm
#   make run      runs it here, without a network, and says what it costs
#   make video    the same, and records build/NAME/video.mp4
#   make profile  the same, and says which functions the gas goes to
#                 (SECONDS=20 and JAM_RUN="--refine-gas 5e9 --packages" change any of these three)
#                 JAM_PVM=/whole/path/to/library or its https address runs all of them on another PVM
#   make tune     says the gas and the frames in each package with every line of tuning.txt as FLAGS.
#                 The same program always spends the same gas: one run of each is enough to compare
#   make deploy   runs it on the local JAM network (bin/jam-net up)

$(if $(NAME),,$(error set NAME before including port.mk))
ifdef PATCHED
NAME := $(NAME)-patched
else
PATCHES :=
endif

TOP     := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
# make splits names on spaces, and clean would remove something else
$(foreach path,TOP CURDIR,$(if $(filter 1,$(words $($(path)))),,$(error the path $($(path)) has a space: move it to one without)))
$(if $(filter 1,$(words $(NAME))),,$(error NAME cannot have spaces))
BIN     := $(TOP)sysroot/bin
OUT     := $(TOP)build/$(NAME)
CACHE   := $(TOP)build/src/$(NAME)
ifneq ($(GIT)$(URL),)
SOURCE_ID := $(shell (printf '%s\n' "$(GIT)" "$(REV)" "$(URL)" "$(SHA256)"; $(if $(PATCHES),shasum -a 256 $(PATCHES),:)) | shasum -a 256 | cut -c1-24)
SRC     := $(CACHE)-$(SOURCE_ID)
FETCHED := $(SRC)/.ready
else
SRC     := $(CURDIR)
LOCAL   := $(shell find . -type f \( -name '*.[ch]' -o -name '*.cc' -o -name '*.cpp' -o -name '*.cxx' -o -name '*.hpp' -o -name '*.hxx' -o -name '*.inc' -o -name '*.[sS]' -o -name '*.mk' -o -name CMakeLists.txt \) | sort)
# Older make versions compare timestamps only to the nearest second.
LOCAL_ID := $(if $(LOCAL),$(shell shasum -a 256 $(LOCAL) | shasum -a 256 | cut -c1-24))
endif
PROGRAM := $(OUT)/$(NAME).corevm
TOOLS    = CC="jam-cc $(FLAGS)" CXX="jam-c++ $(FLAGS)" AR=jam-ar RANLIB=jam-ranlib
CMAKE    = cmake --toolchain $(TOP)sysroot/jam.cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXE_LINKER_FLAGS="$(FLAGS)"
CARGO    = $(TOP)bin/jam-cargo build --release --locked
RUST_OUT = target/riscv64-jam-linux-musl/release
STACK   ?= 1048576
SECONDS ?= 20
META     = --name "$(NAME)" --program-version "$(VERSION)" --license "$(LICENSE)" --author "$(AUTHOR)"
WITH     = $(if $(ROOT),--root $(ROOT)) $(if $(VIDEO),--env JAM_VIDEO=$(VIDEO)) $(if $(CODEC),--env JAM_CODEC=$(CODEC)) $(if $(AUDIO),--env JAM_AUDIO=$(AUDIO)) $(if $(HEAP),--env JAM_HEAP=$(HEAP))
RUN      = $(BIN)/jam-run $(WITH) --seconds $(SECONDS) $(JAM_RUN)

all: $(PROGRAM)

# Switching back to an older checkout or a previous set of flags must also relink.
export JAM_BUILD_INPUTS := $(SRC) $(LOCAL_ID) $(BUILD) $(BINARY) $(STACK) $(META)
$(OUT)/$(NAME).elf: FORCE Makefile $(TOP)port.mk $(LOCAL) $(FETCHED) $(wildcard $(TOP)sysroot/lib/*.a)
	@mkdir -p $(@D)
	@set -e; printf '%s\n' "$$JAM_BUILD_INPUTS" >$@.inputs.new; \
	if [ -f $@ ] && [ -z "$(filter-out FORCE,$?)" ] && cmp -s $@.inputs.new $@.inputs; then exit 0; fi; \
	(cd $(SRC) && rm -f $(BINARY) && \
		unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH MAKEFLAGS MAKEOVERRIDES MFLAGS AUDIO VIDEO CODEC HEAP FLAGS OUT JAM_BUILD_INPUTS && \
		export PATH="$(BIN):$$PATH" && $(BUILD)); \
	cp $(SRC)/$(BINARY) $@; mv $@.inputs.new $@.inputs

# The ELF may have changed within the same timestamp tick as the last link.
# Compare the actual bytes and link options for each output, including debug builds.
$(OUT)/$(NAME).debug.corevm: LINK_DEBUG = -g
$(PROGRAM) $(OUT)/$(NAME).debug.corevm: $(OUT)/$(NAME).elf $(BIN)/jam-link FORCE
	@set -e; { shasum -a 256 "$<" "$(BIN)/jam-link"; printf '%s\n' "$$JAM_BUILD_INPUTS"; } >"$@.inputs.new"; \
	if [ -f "$@" ] && cmp -s "$@.inputs.new" "$@.inputs"; then exit 0; fi; \
	$(BIN)/jam-link $(LINK_DEBUG) "$<" --stack $(STACK) $(META) -o "$@.new"; \
	mv "$@.new" "$@"; mv "$@.inputs.new" "$@.inputs"

ifneq ($(FETCHED),)
$(FETCHED): | $(PATCHES)
	$(TOP)bin/jam-fetch "$(SRC)" "$(CACHE)" "$(GIT)" "$(REV)" "$(URL)" "$(SHA256)" $(abspath $(PATCHES))
endif

run: $(PROGRAM) $(ROOT)
	$(RUN) $(PROGRAM) $(NAME) $(ARGS)

video: $(PROGRAM) $(ROOT)
	$(RUN) --out $(OUT) $(PROGRAM) $(NAME) $(ARGS)

profile: $(OUT)/$(NAME).debug.corevm $(ROOT)
	$(RUN) --profile $< $(NAME) $(ARGS)

# These options are for the linker: it is what compiles a program built with -flto
tune: $(PROGRAM) $(ROOT)
	@ok=0; failed=0; while IFS= read -r flags; do \
		out=$(OUT)/tune/$$(echo "$$flags" | cksum | cut -d' ' -f1); \
		mkdir -p "$$out" || exit 1; \
		if ! $(MAKE) OUT="$$out" FLAGS="$$flags" run >"$$out/log" 2>&1 </dev/null; then \
			echo "FAILED $$flags (see $$out/log)" >&2; failed=1; continue; \
		fi; \
		frames=$$(sed -n 's/.*: \([0-9.]*\) frames each.*/\1/p' "$$out/log"); \
		if [ -z "$$frames" ]; then echo "tune needs a video program with package limits (see $$out/log)" >&2; exit 1; fi; \
		gas=$$(sed -n 's/^gas  *\([0-9,]*\) .*/\1/p' "$$out/log"); \
		echo "$$frames frames/package  $$gas gas  $$flags"; ok=1; \
	done <$(TOP)tuning.txt; \
	if [ "$$ok" = 0 ]; then echo "No successful tuning runs" >&2; exit 1; fi; exit $$failed

deploy: $(PROGRAM) $(ROOT)
	$(TOP)bin/jam-net deploy $(PROGRAM) $(WITH) -- $(NAME) $(ARGS)

clean:
	$(if $(filter 1,$(words $(OUT))),,$(error the path $(OUT) has a space))rm -rf "$(OUT)" $(if $(FETCHED),"$(SRC)")

FORCE:
.PHONY: FORCE all run video profile tune deploy clean
