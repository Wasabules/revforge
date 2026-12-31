#pragma once

namespace revforge {

/**
 * Les calculs coûteux d'une voiture, gardés pour elle seule : tables de la came, carte du cliquetis, dimensionnement du
 * compresseur et de son échangeur, cycle du deux-temps. Chacun ne dépend que de la configuration qu'on lui passe : le
 * résultat est le même au bit près, gardé ou recalculé ; garder évite seulement de le refaire à chaque pas.
 *
 * Rien de cela n'est global : le mémo appartient à qui possède la configuration (`DrivingModel`, `Car`, la CLI, le site),
 * qui le relie à son `EngineConfig` (`MemoLink`). Une configuration sans mémo recalcule tout, à chaque appel : juste, mais
 * lent. Deux voitures ne partagent donc rien, et un mémo ne se partage pas entre deux fils.
 *
 * Chaque module range son propre mémo dans une case (`MemoSlot`), créée à la première demande et libérée avec le mémo.
 */
class Memo {
public:
    Memo() = default;
    ~Memo();
    Memo(const Memo&) = delete;
    Memo& operator=(const Memo&) = delete;

    /** Le mémo du module `T` (qui déclare `static constexpr int kSlot`), créé vide à la première demande. */
    template <typename T>
    T& get() {
        static_assert(T::kSlot >= 0 && T::kSlot < kSlots, "une case par module");
        void*& slot = slots_[T::kSlot];
        if (slot == nullptr) {
            slot = new T();
            release_[T::kSlot] = [](void* p) { delete static_cast<T*>(p); };
        }
        return *static_cast<T*>(slot);
    }

    /** Tout oublier : la prochaine demande recalcule. */
    void clear();

private:
    static constexpr int kSlots = 9;
    void* slots_[kSlots] = {};
    void (*release_[kSlots])(void*) = {};
};

/** Les cases des modules : une par fichier qui garde quelque chose. */
enum MemoSlot : int {
    kMemoCam = 0,          // cam.cpp : tables des cycles et ralentis
    kMemoCamStockIdle = 1, // cam.cpp : le ralenti d'une came d'origine
    kMemoAirCooler = 2,    // charge_air.cpp : conductance de l'air-air
    kMemoKnock = 3,        // combustion.cpp : cartes du cliquetis
    kMemoChargerHot = 4,   // powertrain.cpp : sortie du compresseur au nominal
    kMemoSizing = 5,       // supercharger.cpp : compresseurs dimensionnés
    kMemoTwoStroke = 6,    // two_stroke.cpp : tables du cycle à pleine charge
    kMemoWaterCooler = 7,  // charge_air.cpp : échangeur air-eau dimensionné
    kMemoFuelFlow = 8,     // lean_burn.cpp : ce que permet un débit de carburant limité
};

/**
 * Le lien d'une configuration vers son mémo. Il ne compte pas dans l'égalité : deux configurations égales le restent,
 * quel que soit leur mémo, et un mémo ne change aucun résultat.
 */
struct MemoLink {
    Memo* memo = nullptr;

    bool operator==(const MemoLink&) const { return true; }
};

}  // namespace revforge
