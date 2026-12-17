#!/bin/sh
# Compiles one SDL2 source file; toolchain/setup.sh calls it for each of them.
name="$(echo "${1#"$SDL2_SOURCE"/src/}" | tr / _)"
here="$(cd "$(dirname "$0")" && pwd)"
# SDL_jam.c wraps these two and takes their names
case "$name" in
render_software_SDL_render_sw.c) set -- "$1" -DSW_RenderDriver=SDL_SW_RenderDriver ;;
audio_SDL_audio.c) set -- "$1" -DSDL_OpenAudioDevice=SDL_core_OpenAudioDevice ;;
esac
exec "$here/../../sysroot/bin/jam-cc" -flto -O2 -w -DDYNAPI_NEEDS_DLOPEN -I"$here" \
	-I"$here/../../sysroot/include/SDL2" -I"$SDL2_SOURCE/src" -c "$@" -o "$SDL2_OBJECTS/$(basename "$name" .c).o"
