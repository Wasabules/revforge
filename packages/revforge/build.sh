#!/usr/bin/env bash
# Construit le WebAssembly de la bibliothèque et le place dans le paquet : revforge.wasm, et revforge-simd.wasm pour qui a les instructions vectorielles.
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
emsdk="${EMSDK:-$HOME/emsdk}"
if ! command -v emcmake >/dev/null 2>&1; then
    # shellcheck disable=SC1091
    source "$emsdk/emsdk_env.sh" >/dev/null 2>&1
fi
emcmake cmake -S "$root" -B "$root/build-wasm" -G Ninja -DREVFORGE_LIBRARY_MEMORY_MB="${REVFORGE_LIBRARY_MEMORY_MB:-24}" >/dev/null
cmake --build "$root/build-wasm" --target revforge_lib_wasm revforge_lib_simd_wasm
cp "$root/build-wasm/revforge-lib.wasm" "$here/revforge.wasm"
cp "$root/build-wasm/revforge-lib-simd.wasm" "$here/revforge-simd.wasm"
for f in revforge.wasm revforge-simd.wasm; do echo "packages/revforge/$f : $(wc -c < "$here/$f") octets"; done
