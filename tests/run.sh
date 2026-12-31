#!/bin/bash
# tests/run.sh : checks src/sandbox.c (time limit, load, saving of tables) outside the game. Needs Zig or another C compiler (CC=gcc).
set -e; cd "$(dirname "$0")"; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
CC=${CC:-$(command -v zig >/dev/null && echo "zig cc" || echo "python3 -m ziglang cc")}
$CC -O1 -g -fsanitize=address,undefined -w -DLUA_USE_POSIX -o "$T/test" sandbox_test.c ../src/lua/*.c -lm 2>/dev/null || $CC -O1 -w -DLUA_USE_POSIX -o "$T/test" sandbox_test.c ../src/lua/*.c -lm
timeout 120 "$T/test"
$CC -O1 -w -DLUA_USE_POSIX -o "$T/weather" weather_test.c ../src/lua/*.c -lm; timeout 120 "$T/weather"      # src/weather.c with an imitation of the game
$CC -O1 -w -o "$T/calendar" calendar_test.c; "$T/calendar" | tail -1                                          # src/calendar.c
$CC -O1 -w -o "$T/lines" lines_test.c -lm; "$T/lines" | tail -1                                               # src/lines.c
$CC -O1 -g -fsanitize=address,undefined -w -DLUA_USE_POSIX -o "$T/kits" kits_test.c ../src/lua/*.c -lm 2>/dev/null || $CC -O1 -w -DLUA_USE_POSIX -o "$T/kits" kits_test.c ../src/lua/*.c -lm
ASAN_OPTIONS=detect_leaks=0 timeout 120 "$T/kits"                                                            # src/kits.c, src/ghosts.c with an imitation of the game
$CC -O1 -g -fsanitize=address,undefined -w -DLUA_USE_POSIX -o "$T/containers" containers_test.c ../src/lua/*.c -lm 2>/dev/null || $CC -O1 -w -DLUA_USE_POSIX -o "$T/containers" containers_test.c ../src/lua/*.c -lm
ASAN_OPTIONS=detect_leaks=0 timeout 120 "$T/containers"                                                      # src/containers.c with an imitation of the game
for l in lua5.4 lua; do if command -v $l > /dev/null; then $l settings_test.lua; $l docs_test.lua; break; fi; done          # settings window and weather of src/mods.lua; Lua in the docs
