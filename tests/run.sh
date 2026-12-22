#!/bin/bash
# Plays every persona (or the ones named) with the seeds from..to-1, three at a time, and prints one line per run.
# Usage: tests/run.sh <endless-sky folder> <folder with storybot> <from> <to> [persona...]
# Transcripts go to <folder with storybot>/out. A line that starts with "!" is a problem.
set -e
ES=$(realpath "$1"); W=$(realpath "$2"); A=$3; B=$4; shift 4; HERE=$(realpath "$(dirname "$0")")
export ES W A B HERE SDL_VIDEODRIVER=dummy ASAN_OPTIONS=detect_leaks=0
mkdir -p "$W/out"
{ if [ $# -gt 0 ]; then printf '%s\n' "$@"; else grep -oP '(?<=^persona ")[^"]+' "$HERE/personas.txt"; fi; } | xargs -P "${JOBS:-3}" -I{} bash -c '
	mkdir -p "$W/config/{}/plugins" "$W/config/{}/saves"; ln -sfn "$(dirname "$HERE")" "$W/config/{}/plugins/farworlds"; cd "$W"
	./storybot --resources "$ES" --config "$W/config/{}" -- "$HERE/personas.txt" "$A" "$B" out "{}" > "out/{}.sum" 2>&1 || echo "    ! exit $?" >> "out/{}.sum"'
grep -hv "^loaded, 0\|Cannot reach target system" "$W"/out/*.sum
