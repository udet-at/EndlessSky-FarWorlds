#!/bin/bash
# Builds the storybot. Usage: tests/build.sh <endless-sky 0.11.4 source folder> [output folder]
# Needs the usual Endless Sky build dependencies. The engine is built with its debug settings (address and
# undefined-behaviour sanitizers) in <endless-sky>/build-bot, which takes a while the first time.
set -e
ES=$(realpath "${1:?Usage: build.sh <endless-sky folder> [output folder]}"); OUT=$(realpath "${2:-.}"); HERE=$(realpath "$(dirname "$0")")
cmake -S "$ES" -B "$ES/build-bot" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS_DEBUG="-O1 -g1" -DES_USE_VCPKG=OFF
ninja -C "$ES/build-bot" source/EndlessSkyLib
g++ -std=c++20 -O1 -g1 -fno-access-control "-I$ES/source" $(sdl2-config --cflags) -c "$HERE/storybot.cpp" -o "$OUT/storybot.o"
LIBS=$(sed -n '/^build endless-sky: /,/^$/p' "$ES/build-bot/build.ninja" | grep LINK_LIBRARIES | sed 's/.*= //; s#[^ ]*libSDL2main.a##')
g++ -fsanitize=address,undefined -o "$OUT/storybot" "$OUT/storybot.o" $(find "$ES/build-bot/source/CMakeFiles/EndlessSkyLib.dir" -name "*.o") $LIBS
