#!/usr/bin/env bash
# Construit le WebAssembly de la bibliothèque (cible revforge_lib_wasm) et le place dans le paquet, sous le nom revforge.wasm.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
emsdk="${EMSDK:-$HOME/emsdk}"
if ! command -v emcmake >/dev/null 2>&1; then
    # shellcheck disable=SC1091
    source "$emsdk/emsdk_env.sh" >/dev/null 2>&1
fi
emcmake cmake -S "$root" -B "$root/build-wasm" -G Ninja -DREVFORGE_LIBRARY_MEMORY_MB="${REVFORGE_LIBRARY_MEMORY_MB:-16}" >/dev/null
cmake --build "$root/build-wasm" --target revforge_lib_wasm
cp "$root/build-wasm/revforge-lib.wasm" "$here/revforge.wasm"
echo "packages/revforge/revforge.wasm : $(wc -c < "$here/revforge.wasm") octets"
