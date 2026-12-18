# Elixir: the AtomVM virtual machine, unchanged, with the standard library of Elixir.
# bin/jam-elixir runs any program with it.
NAME    = elixir
VERSION = 0.7.0-beta.0
LICENSE = Apache-2.0
AUTHOR  = The AtomVM contributors
GIT     = https://github.com/atomvm/AtomVM.git
REV     = 8d3e051bce9652ac1d9f52ef32b0a5f8b5fc0d65
# AtomVM builds only on the systems that it knows by name: linux.cmake says Linux, as the C library is musl.
# The PVM has one core, so the VM runs without threads. .debug_frame has relocations that jam-link does not take.
BUILD   = cmake --toolchain $(CURDIR)/linux.cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXE_LINKER_FLAGS="$(FLAGS)" \
          -DAVM_DISABLE_SMP=ON -DAVM_DISABLE_TASK_DRIVER=ON -DAVM_BUILD_RUNTIME_ONLY=ON \
          -DCMAKE_DISABLE_FIND_PACKAGE_Erlang=TRUE -DCMAKE_DISABLE_FIND_PACKAGE_Elixir=TRUE -DCMAKE_DISABLE_FIND_PACKAGE_Gleam=TRUE \
          && cmake --build build --target AtomVM -j8 \
          && $(TOP)toolchain/llvm/bin/llvm-objcopy --remove-section=.debug_frame build/src/AtomVM build/atomvm.elf
BINARY  = build/atomvm.elf
HEAP    = 10485760

include ../../port.mk
