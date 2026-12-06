#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."
output="${1:-work/web-dist}"
scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT

"${CXX:-c++}" -std=c++20 -O2 -Isrc tests/web/bridge_checks.cpp src/web/engine_bridge.cpp -o "$scratch/bridge"
"$scratch/bridge"
for file in src/web/*.mjs; do node --check "$file"; done
node tests/web/wasm_checks.mjs "$output"
