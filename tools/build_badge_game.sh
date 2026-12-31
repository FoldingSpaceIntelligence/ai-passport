#!/usr/bin/env bash
# Requires Zig 0.14.1 (or Python with ziglang==0.14.1).
set -eu
cd "$(dirname "$0")/.."
if command -v zig >/dev/null; then compiler=(zig); else compiler=(python3 -m ziglang); fi
"${compiler[@]}" cc -target wasm32-freestanding -Os -nostdlib -Wl,--no-entry -Wl,--export-memory \
  -Wl,--export=init -Wl,--export=reset -Wl,--export=key -Wl,--export=status -Wl,--export=paint -Wl,--export=cue -Wl,--export=sound -Wl,--export=samples \
  -Istudio/firmware studio/firmware/nil_game.c studio/firmware/nil_game_art.c studio/firmware/nil_game_sound.c studio/game_bridge.c -o studio/web/game.wasm
