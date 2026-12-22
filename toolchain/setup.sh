#!/bin/bash
# Builds the guest toolchain into ./sysroot: compiler, linker, libc and the JAM drivers. LLVM and wasm2c are unpacked
# into toolchain/llvm and toolchain/wabt.
# Usage: toolchain/setup.sh [step...]   (default: every step, skipping what is already there)
# Steps: llvm sources tools wrappers malloc libc drivers cxx sdl2 mixer wasm
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
case "$root" in *[[:space:]]*) echo "The path $root has a space: move jam-ports to one without" >&2; exit 1 ;; esac
tc="$root/toolchain"
sysroot="$root/sysroot"
downloads="$tc/downloads"
llvm="${JAM_LLVM:-$tc/llvm}"
log="$root/build/log"
jobs="$(getconf _NPROCESSORS_ONLN)"
. "$tc/versions.env"

mkdir -p "$sysroot/bin" "$sysroot/lib" "$sysroot/pvm" "$sysroot/include" "$downloads" "$log"
export PATH="$llvm/bin:$PATH"
unset CFLAGS CXXFLAGS CPPFLAGS LDFLAGS CPATH C_INCLUDE_PATH CPLUS_INCLUDE_PATH  # they are for programs of this machine

guest_cflags="--target=riscv64-unknown-none-elf -march=rv64emac_zbb_xtheadcondmov -mabi=lp64e -fpic -fPIE -mrelax"
# A long double is a double, as on a Mac and on Windows. With 16 bytes, clang finds one among the arguments
# of printf only if the stack is aligned to 16, and this ABI aligns it to 8.
short_long_double="-Xclang -mlong-double-64"

say() { printf '\033[1m==> %s\033[0m\n' "$*"; }

# Runs a command quietly; its output goes to build/log/<name>.log and is shown only if it fails.
quiet() {
	local name="$1"; shift
	if ! "$@" >"$log/$name.log" 2>&1; then
		tail -40 "$log/$name.log" >&2
		printf 'FAILED: %s (full log: %s)\n' "$name" "$log/$name.log" >&2
		exit 1
	fi
}

# Only the tools a guest build needs are unpacked: the full LLVM release takes 7.7 GB.
step_llvm() {
	if [ -x "$llvm/bin/clang" ] && [ -x "$llvm/bin/ld.lld" ] && [ -x "$llvm/bin/llvm-objcopy" ]; then check_lld; return; fi
	local platform asset sum_var sum
	platform="$(uname -s)_$(uname -m)"
	case "$platform" in
	Darwin_arm64) asset="LLVM-$LLVM_VERSION-macOS-ARM64.tar.xz" ;;
	Linux_x86_64) asset="LLVM-$LLVM_VERSION-Linux-X64.tar.xz" ;;
	*) echo "No prebuilt LLVM for $platform: install clang and lld 20 and set JAM_LLVM" >&2; exit 1 ;;
	esac
	local archive="$downloads/llvm-$LLVM_VERSION.tar.xz"
	say "LLVM $LLVM_VERSION"
	sum_var="LLVM_SHA256_$platform"; sum="${!sum_var}"
	"$root/bin/jam-download" "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM_VERSION/$asset" "$sum" "$archive"
	mkdir -p "$llvm"
	local members=() tool
	for tool in clang clang-20 clang++ lld ld.lld llvm-ar llvm-ranlib llvm-nm llvm-objcopy llvm-objdump llvm-readelf llvm-readobj; do
		members+=("*/bin/$tool")
	done
	members+=('*/lib/clang/20/include/*')
	if tar --version | grep -q 'GNU tar'; then
		tar -xJf "$archive" -C "$llvm" --strip-components=1 --wildcards "${members[@]}"
	else
		tar -xJf "$archive" -C "$llvm" --strip-components=1 "${members[@]/#/--include=}"
	fi
	check_lld
}

# The lld of the Linux release does not start without libxml2.so.2, and new distributions only have later versions. It
# needs the library only to join manifests of Windows programs, so one with the same names and nothing inside will do.
check_lld() {
	local error name
	if error=$("$llvm/bin/ld.lld" --version 2>&1 >/dev/null); then return; fi
	case "$error" in *libxml2.so.2*) ;; *) echo "$error" >&2; exit 1 ;; esac
	mkdir -p "$llvm/lib" "$root/build"
	{
		echo '#include <stdlib.h>'
		for name in xmlFreeDoc xmlSetGenericErrorFunc xmlReadMemory xmlDocGetRootElement xmlNewDoc xmlDocSetRootElement \
			xmlDocDumpFormatMemoryEnc xmlUnlinkNode xmlFreeNode xmlAddChild xmlNewProp xmlNewNs xmlStrdup xmlCopyNamespace xmlFreeNs; do
			echo "void $name(void) { abort(); }"
		done
		echo 'void (*xmlFree)(void *) = free;'
	} >"$root/build/no-libxml2.c"
	printf '%s\n' 'LIBXML2_2.4.30 { global: *; };' 'LIBXML2_2.6.0 { global: xmlReadMemory; } LIBXML2_2.4.30;' >"$root/build/no-libxml2.map"
	cc -shared -fPIC -w "$root/build/no-libxml2.c" -Wl,-soname,libxml2.so.2 -Wl,--version-script="$root/build/no-libxml2.map" \
		-o "$llvm/lib/libxml2.so.2"
	"$llvm/bin/ld.lld" --version >/dev/null
}

step_sources() {
	if [ ! -d "$tc/polkaports/.git" ]; then
		say "guest SDK sources"
		git clone --quiet "$POLKAPORTS_URL" "$tc/polkaports"
	fi
	git -C "$tc/polkaports" -c advice.detachedHead=false checkout --quiet --force "$POLKAPORTS_REV"
	git -C "$tc/polkaports" apply "$tc/patches/musl.patch"
	if [ ! -d "$tc/picoalloc/.git" ]; then
		git init --quiet "$tc/picoalloc"
	fi
	if ! git -C "$tc/picoalloc" cat-file -e "$PICOALLOC_REV^{commit}" 2>/dev/null; then
		git -C "$tc/picoalloc" fetch --quiet --depth=1 "$PICOALLOC_URL" "$PICOALLOC_REV"
	fi
	git -C "$tc/picoalloc" -c advice.detachedHead=false checkout --quiet --force "$PICOALLOC_REV"
	git -C "$tc/picoalloc" apply "$tc/patches/picoalloc.patch"
}

# polkatool only tells cargo about the guest target; jam-link links and jam-run runs programs.
step_tools() {
	if ! "$sysroot/bin/polkatool" --version 2>/dev/null | grep -q "$POLKATOOL_VERSION"; then
		say "polkatool $POLKATOOL_VERSION"
		quiet polkatool cargo install --locked --force --root "$sysroot" "polkatool@$POLKATOOL_VERSION"
	fi
	step_pvm
	say "jam-link and jam-run"
	cd "$root/tools"
	quiet tools cargo build --release --locked
	cp target/release/jam-link target/release/jam-run "$sysroot/bin/"
	cd "$root"
	if [ -n "${JAM_PVM:-}" ] || ls "$sysroot"/pvm/libjamixir_pvm.* >/dev/null 2>&1; then "$sysroot/bin/jam-run" --check-pvm; fi
}

# The PVM of a Jamixir node: a binary library with the C interface of JIP-9. With JAM_PVM, the path or address
# of another PVM with the same interface, it is not needed.
step_pvm() {
	local platform name version_var sum_var sum library=libjamixir_pvm.so
	[ -z "${JAM_PVM:-}" ] || return 0
	platform="$(uname -s)_$(uname -m)"
	version_var="PVM_VERSION_$platform" sum_var="PVM_SHA256_$platform"
	sum="${!sum_var:-}"
	if [ -z "$sum" ]; then
		echo "There is no PVM library for $platform yet. Programs will build, but to run them here set JAM_PVM to a PVM" \
			"with the interface of JIP-9 (docs/guide.md, section 9)" >&2
		return
	fi
	name="jamixir-pvm-${!version_var}-$platform"
	say "PVM ${!version_var}"
	"$root/bin/jam-download" "$PVM_URL/jamixir-pvm-${!version_var}/$name.tar.gz" "$sum" "$downloads/$name.tar.gz"
	case "$platform" in Darwin_*) library=libjamixir_pvm.dylib ;; esac
	tar -xzf "$downloads/$name.tar.gz" -C "$sysroot/pvm" --strip-components=1 "$name/$library"
}

# What a program's own build needs: make CC=jam-cc, cmake --toolchain sysroot/jam.cmake, sdl2-config...
step_wrappers() {
	local sdk="$tc/polkaports/sdk" bin="$sysroot/bin" name
	for name in clang clang++; do
		# Every program links the JAM drivers: libc sends its system calls to them, and their
		# floating point has to come before that of the builtins.
		sed 's/^-Wl,-lclang_rt/-Wl,-ljam\
&/' "$sdk/$name.cfg" >"$sysroot/$name.cfg"
		printf '%s\n' "-idirafter \"$("$llvm/bin/clang" -print-resource-dir)/include\"" >>"$sysroot/$name.cfg"
		# The builtins come from the SDK: LLVM's release build would look for its own copy.
		# The PVM has a trap but no breakpoint instruction, no register for thread-local variables,
		# and loads and stores that do not need to be aligned.
		# __jam__ is for the few lines that a program does in another way here.
		printf '%s\n' --rtlib=libgcc --unwindlib=none -D__builtin_debugtrap=__builtin_trap -mno-strict-align -femulated-tls -D__jam__ \
			$short_long_double -Wl,-z,norelro '-Wl,-T,<CFGDIR>/lib/constructors.ld' >>"$sysroot/$name.cfg"
	done
	printf '%s\n' -fexceptions -fignore-exceptions >>"$sysroot/clang++.cfg"
	cp "$tc/constructors.ld" "$sysroot/lib/"
	# The machine is said again at the end: some builds, such as those of Rust's packages, choose another one
	local machine='--target=riscv64-unknown-none-elf -march=rv64emac_zbb_xtheadcondmov -mabi=lp64e'
	wrapper jam-cc "exec \"\$llvm/clang\" --config=\"\$here/clang.cfg\" \"\$@\" $machine"
	wrapper jam-c++ "exec \"\$llvm/clang++\" --config=\"\$here/\${JAM_CXX_CONFIG:-clang++.cfg}\" \"\$@\" $machine"
	for name in ar ranlib nm objcopy objdump; do wrapper "jam-$name" "exec \"\$llvm/llvm-$name\" \"\$@\""; done
	wrapper sdl2-config 'for option; do case "$option" in
	--cflags) printf "%s " "-I$here/include/SDL2" ;;
	--libs | --static-libs) printf "%s " -lSDL2 ;;
	--version) printf "%s " SDL2_VERSION_HERE ;;
	--prefix) printf "%s " "$here" ;;
	esac; done; echo'
	sed -i.old "s/SDL2_VERSION_HERE/$SDL2_VERSION/" "$bin/sdl2-config" && rm "$bin/sdl2-config.old"
	# pkg-config knows about SDL2 and SDL2_mixer, and nothing else
	wrapper pkg-config 'flags=""; found=""; mixer=""
for option; do case "$option" in
	--exists | --atleast-version=* | --print-errors | --short-errors | --silence-errors) ;;
	--version) echo 2.0; exit 0 ;;
	--modversion) flags="$flags --version" ;;
	--cflags*) flags="$flags --cflags" ;;
	--libs | --libs-only-l | --static) flags="$flags --libs" ;;
	--libs-only-*) ;;
	-*) ;;
	sdl2 | "sdl2 "*) found=1 ;;
	SDL2_mixer | "SDL2_mixer "*) found=1; mixer=1 ;;
	*) [ "$found" ] && case "$option" in [0-9\<\>=]*) continue ;; esac; exit 1 ;;
esac; done
[ "$found" ] || exit 1
case "$mixer$flags" in 1*--libs*) printf "%s " -lSDL2_mixer ;; esac
[ -z "$flags" ] || exec "$here/bin/sdl2-config" $flags'
	cp "$tc/cmake/jam.cmake" "$sysroot/"
	mkdir -p "$sysroot/lib/cmake/Platform" && cp "$tc"/cmake/Platform/* "$sysroot/lib/cmake/Platform/"
	cmake_package SDL2 "$SDL2_VERSION"
	cmake_package SDL2_mixer "$SDL2_MIXER_VERSION"
	# Some builds pass -lgcc and friends; there is nothing to link there.
	for name in gcc gcc_s gcc_eh unwind atomic; do
		[ -f "$sysroot/lib/lib$name.a" ] || llvm-ar rc "$sysroot/lib/lib$name.a"
	done
}

cmake_package() {
	local package="$sysroot/lib/cmake/$1"
	mkdir -p "$package"
	cp "$tc/cmake/$1Config.cmake" "$package/"
	cat >"$package/$1ConfigVersion.cmake" <<CMAKE
set(PACKAGE_VERSION $2)
if(NOT PACKAGE_FIND_VERSION VERSION_GREATER $2)
	set(PACKAGE_VERSION_COMPATIBLE TRUE)
endif()
CMAKE
}

wrapper() {
	cat >"$sysroot/bin/$1" <<WRAPPER
#!/bin/sh
here="\$(cd "\$(dirname "\$0")/.." && pwd)"
llvm="\${JAM_LLVM:-$llvm}/bin"
$2
WRAPPER
	chmod +x "$sysroot/bin/$1"
}

step_malloc() {
	if [ "$tc/picoalloc/libpicoalloc_native.a" -nt "$tc/patches/picoalloc.patch" ] &&
		[ "$(cat "$tc/picoalloc/.built" 2>/dev/null)" = "$PICOALLOC_REV" ]; then return; fi
	say "malloc (picoalloc $PICOALLOC_TAG)"
	cd "$tc/picoalloc"
	RUSTC_BOOTSTRAP=1 RUSTFLAGS="-C debuginfo=0" quiet picoalloc cargo build --locked \
		-Zbuild-std=core,alloc --package picoalloc_native --release \
		--target="$("$sysroot/bin/polkatool" get-target-json-path)" --features corevm
	cp target/riscv64emac-unknown-none-polkavm/release/libpicoalloc_native.a .
	echo "$PICOALLOC_REV" >.built
	cd "$root"
}

# musl; the patch sends every system call through jam_syscall (drivers/jam) before it reaches the host.
step_libc() {
	local musl="$tc/polkaports/libs/musl"
	if [ "$sysroot/lib/libc.a" -nt "$tc/patches/musl.patch" ] && [ "$sysroot/lib/libc.a" -nt "$tc/picoalloc/libpicoalloc_native.a" ] &&
		[ "$(cat "$sysroot/lib/.libc-built" 2>/dev/null)" = "$POLKAPORTS_REV" ]; then return; fi
	say "libc (musl)"
	mkdir -p "$musl/src/malloc/mallocng"
	cd "$musl"
	cp arch/arm/bits/float.h arch/riscv64/bits/float.h  # for a short long double
	CFLAGS="$guest_cflags $short_long_double -O3 -g0" CC="$llvm/bin/clang" AR="$llvm/bin/llvm-ar" RANLIB="$llvm/bin/llvm-ranlib" \
		LIBCC="$musl/libclang_rt.builtins-riscv64.a" LDFLAGS="-Wl,--emit-relocs -Wl,--no-relax" \
		quiet musl-configure ./configure --prefix="$sysroot" --target=riscv64 --disable-wrapper --disable-shared
	quiet musl-clean make clean
	quiet musl-build make -j"$jobs"
	quiet musl-install make install
	cp arch/riscv64/polkavm_guest.h "$tc/polkaports/sdk/corevm_guest.h" "$sysroot/include/"
	cp libclang_rt.builtins-riscv64.a "$sysroot/lib/"
	# musl is built without malloc; picoalloc provides it
	local objects="$root/build/picoalloc"
	rm -rf "$objects" && mkdir -p "$objects" && cd "$objects"
	llvm-ar x "$tc/picoalloc/libpicoalloc_native.a"
	llvm-ar r "$sysroot/lib/libc.a" picoalloc*.o 2>/dev/null
	echo "$POLKAPORTS_REV" >"$sysroot/lib/.libc-built"
	cd "$root"
}

step_drivers() {
	say "JAM drivers"
	local objects="$root/build/jam" file
	rm -rf "$objects" && mkdir -p "$objects"
	for file in "$root"/drivers/jam/*.c; do
		"$sysroot/bin/jam-cc" -O2 -Wall -Wextra -Wno-unused-parameter -c "$file" -o "$objects/$(basename "$file" .c).o"
	done
	rm -f "$sysroot/lib/libjam.a"
	llvm-ar rc "$sysroot/lib/libjam.a" "$objects"/*.o
	cp "$root/drivers/jam/jam.h" "$sysroot/include/"
}

# WebAssembly: wasm2c of WABT turns a program into C. Its runtime and drivers/wasm, the WASI that programs use,
# become libwasm.a; bin/jam-wasm adds the program's own C.
step_wasm() {
	local platform asset sum_var objects file
	platform="$(uname -s)_$(uname -m)"
	case "$platform" in
	Darwin_arm64) asset=macos-arm64 ;;
	Linux_x86_64) asset=linux-x64 ;;
	*) echo "There is no wasm2c release for $platform: bin/jam-wasm and bin/jam-go will not work" >&2; return ;;
	esac
	sum_var="WABT_SHA256_$platform"
	unpack "https://github.com/WebAssembly/wabt/releases/download/$WABT_VERSION/wabt-$WABT_VERSION-$asset.tar.gz" \
		"${!sum_var}" "$tc/wabt"
	say "WebAssembly runtime (wasm2c $WABT_VERSION)"
	objects="$root/build/wasm-runtime"
	rm -rf "$objects" && mkdir -p "$objects" "$sysroot/include/wasm"
	cp "$tc/wabt/include/"*.h "$tc/wabt/share/wabt/wasm2c/"*.h "$tc/wabt/share/wabt/wasm2c/"*.inc "$root/drivers/wasm/"*.h \
		"$sysroot/include/wasm/"
	for file in "$tc/wabt/share/wabt/wasm2c/wasm-rt-impl.c" "$tc/wabt/share/wabt/wasm2c/wasm-rt-mem-impl.c" \
		"$root/drivers/wasm/wasi.c"; do
		"$sysroot/bin/jam-cc" -O2 -I"$sysroot/include/wasm" -include jam-wasm.h -c "$file" -o "$objects/$(basename "$file" .c).o"
	done
	rm -f "$sysroot/lib/libwasm.a"
	llvm-ar rc "$sysroot/lib/libwasm.a" "$objects"/*.o
	cp "$root/drivers/wasm/main.c" "$sysroot/include/wasm/"
}

# Downloads a .tar.gz, checks it and unpacks it into a new directory
unpack() {
	local url="$1" sum="$2" directory="$3" archive="$downloads/${1##*/}"
	if [ "$(cat "$directory/.sha256" 2>/dev/null)" = "$sum" ]; then return; fi
	"$root/bin/jam-download" "$url" "$sum" "$archive"
	local stage
	stage=$(mktemp -d "$directory.part.XXXXXX")
	tar -xzf "$archive" -C "$stage" --strip-components=1
	echo "$sum" >"$stage/.sha256"
	if [ -d "$directory" ]; then mv "$directory" "$stage.previous"; fi
	mv "$stage" "$directory"
}

# SDL2 as released; drivers/sdl2 holds its configuration and the only driver, on top of the JAM ones.
step_sdl2() {
	local source="$tc/sdl2" objects="$root/build/sdl2"
	unpack "https://github.com/libsdl-org/SDL/releases/download/release-$SDL2_VERSION/SDL2-$SDL2_VERSION.tar.gz" \
		"$SDL2_SHA256" "$source"
	say "SDL2 $SDL2_VERSION"
	mkdir -p "$sysroot/include/SDL2" "$sysroot/lib/pkgconfig" && cp "$source"/include/*.h "$sysroot/include/SDL2/"
	cp "$root/drivers/sdl2/SDL_config.h" "$sysroot/include/SDL2/"
	rm -rf "$objects" && mkdir -p "$objects"
	local files=("$source"/src/*.c) dir
	for dir in atomic audio cpuinfo dynapi events file haptic joystick libm locale misc power render render/software \
		sensor stdlib thread thread/pthread timer timer/unix video video/yuv2rgb haptic/dummy joystick/dummy loadso/dummy \
		locale/dummy misc/dummy sensor/dummy; do
		files+=("$source/src/$dir"/*.c)
	done
	printf '%s\0' "${files[@]}" "$root/drivers/sdl2/SDL_jam.c" | SDL2_SOURCE="$source" SDL2_OBJECTS="$objects" \
		quiet sdl2 xargs -0 -P "$jobs" -n 1 "$root/drivers/sdl2/compile.sh"
	rm -f "$sysroot/lib/libSDL2.a"
	llvm-ar rc "$sysroot/lib/libSDL2.a" "$objects"/*.o
	ln -sf libSDL2.a "$sysroot/lib/libSDL2main.a"
}

# SDL2_mixer as released, with the decoders that come inside it: WAV, Ogg Vorbis, MP3 and FLAC.
step_mixer() {
	local source="$tc/sdl2_mixer" objects="$root/build/sdl2_mixer" name="SDL2_mixer-$SDL2_MIXER_VERSION"
	unpack "https://github.com/libsdl-org/SDL_mixer/releases/download/release-$SDL2_MIXER_VERSION/$name.tar.gz" \
		"$SDL2_MIXER_SHA256" "$source"
	say "SDL2_mixer $SDL2_MIXER_VERSION"
	cp "$source/include/SDL_mixer.h" "$sysroot/include/SDL2/"
	rm -rf "$objects" && mkdir -p "$objects"
	printf '%s\0' "$source"/src/*.c "$source"/src/codecs/*.c | (cd "$objects" && quiet mixer xargs -0 -P "$jobs" -n 1 \
		"$sysroot/bin/jam-cc" -flto -O2 -w -DMUSIC_WAV -DMUSIC_OGG -DOGG_USE_STB -DMUSIC_MP3_MINIMP3 -DMUSIC_FLAC_DRFLAC \
		-I"$sysroot/include/SDL2" -I"$source/src" -I"$source/src/codecs" -c)
	rm -f "$sysroot/lib/libSDL2_mixer.a"
	llvm-ar rcs "$sysroot/lib/libSDL2_mixer.a" "$objects"/*.o
}

# The C++ library as released
step_cxx() {
	local name="llvm-project-$LLVM_VERSION.src" source="$tc/cxx" directory members=()
	local archive="$downloads/$name.tar.xz"
	# CMake does not see that jam-cc has other options, so each set of them is another build
	local build="$root/build/cxx-$(cksum <"$sysroot/clang.cfg" | cut -d' ' -f1)"
	say "libc++ $LLVM_VERSION"
	if [ "$(cat "$source/.sha256" 2>/dev/null)" != "$LLVM_SOURCE_SHA256" ]; then
		"$root/bin/jam-download" "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM_VERSION/$name.tar.xz" "$LLVM_SOURCE_SHA256" "$archive"
		for directory in libcxx libcxxabi libunwind/include runtimes cmake llvm/cmake llvm/utils/llvm-lit libc; do
			members+=("$name/$directory")
		done
		local stage
		stage=$(mktemp -d "$source.part.XXXXXX")
		tar -xJf "$archive" -C "$stage" --strip-components=1 "${members[@]}"
		echo "$LLVM_SOURCE_SHA256" >"$stage/.sha256"
		if [ -d "$source" ]; then mv "$source" "$stage.previous"; fi
		mv "$stage" "$source"
	fi
	# The configuration of C and -nostdlib++, so that it does not see a libc++ that is already installed
	export JAM_CXX_CONFIG=clang.cfg
	quiet cxx-configure cmake -S "$source/runtimes" -B "$build" --toolchain "$sysroot/jam.cmake" \
		-DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$sysroot" \
		-DCMAKE_CXX_FLAGS="-D_GNU_SOURCE -I\"$source/libunwind/include\"" -DCMAKE_EXE_LINKER_FLAGS=-nostdlib++ \
		-DLLVM_ENABLE_RUNTIMES="libcxxabi;libcxx" \
		-DLLVM_INCLUDE_TESTS=OFF -DLIBCXX_INCLUDE_TESTS=OFF -DLIBCXX_INCLUDE_BENCHMARKS=OFF -DLIBCXXABI_INCLUDE_TESTS=OFF \
		-DLIBCXX_ENABLE_SHARED=OFF -DLIBCXXABI_ENABLE_SHARED=OFF \
		-DLIBCXX_ENABLE_EXCEPTIONS=OFF -DLIBCXXABI_ENABLE_EXCEPTIONS=OFF -DLIBCXXABI_USE_LLVM_UNWINDER=OFF \
		-DLIBCXX_HAS_MUSL_LIBC=ON -DLIBCXX_HAS_PTHREAD_API=ON -DLIBCXXABI_HAS_PTHREAD_API=ON \
		-DLIBCXX_ENABLE_TIME_ZONE_DATABASE=OFF
	quiet cxx-build cmake --build "$build" -j"$jobs" --target cxx cxxabi
	quiet cxx-install cmake --build "$build" --target install-cxx install-cxxabi
	unset JAM_CXX_CONFIG
	"$sysroot/bin/jam-c++" -std=c++20 -O2 -I"$source/libcxxabi/src" -c "$root/drivers/cxx/exceptions.cpp" -o "$build/exceptions.o"
	llvm-ar r "$sysroot/lib/libc++abi.a" "$build/exceptions.o"
}

if [ $# -eq 0 ]; then set -- llvm sources tools wrappers malloc libc drivers cxx sdl2 mixer wasm; fi
for step in "$@"; do "step_$step"; done
say "toolchain ready in $sysroot"
