// La bibliothèque en WebAssembly, pour le paquet npm (packages/revforge) : l'interface publique de revforge.h telle quelle,
// plus de quoi allouer les tampons et mesurer le tas. Distincte du module du site (wasm/exports.cpp), qui garde ses contraintes.
#include <malloc.h>

#include <cstdlib>

#include "revforge.h"

extern "C" {

/** Un tampon dans la mémoire du module, pour les échanges avec JavaScript (états, configurations, sons, JSON). */
void* revforge_wasm_alloc(size_t bytes) { return std::malloc(bytes); }
void revforge_wasm_free(void* pointer) { std::free(pointer); }

/** Ce que le tas occupe en ce moment (octets) : pour mesurer ce que coûte une voiture. */
size_t revforge_wasm_heap_used(void) {
    const struct mallinfo info = mallinfo();
    return static_cast<size_t>(info.uordblks);
}

}  // extern "C"
