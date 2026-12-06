#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
output="${1:-work/web-dist}"
compiler="${EMXX:-em++}"
if ! command -v "$compiler" >/dev/null 2>&1; then
    echo "Install Emscripten 4.0.23 and source emsdk_env.sh before building Tessel Web." >&2
    exit 1
fi

mkdir -p "$output"
"$compiler" src/web/engine_bridge.cpp -std=c++20 -O3 -fno-exceptions --no-entry \
    -sSTANDALONE_WASM -sALLOW_MEMORY_GROWTH=1 -sMALLOC=emmalloc \
    -sEXPORTED_FUNCTIONS=_tessel_init,_tessel_set,_tessel_pattern,_tessel_note,_tessel_panic,_tessel_audition,_tessel_step,_tessel_played_slice,_tessel_render,_tessel_sample_prepare,_tessel_sample_channel,_tessel_sample_commit,_tessel_slice_map,_tessel_slice_point \
    -o "$output/tessel-engine.wasm"
chmod 644 "$output/tessel-engine.wasm"

for file in src/web/*.html src/web/*.css src/web/*.mjs; do
    if [[ -f "$file" ]]; then cp "$file" "$output/"; fi
done
cp assets/tessel.png "$output/tessel.png"
cp LICENSE "$output/LICENSE"
