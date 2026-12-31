#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "revforge/powertrain.hpp"
#include "revforge/tmeasy.hpp"

namespace revforge {

/**
 * Une voiture lue dans un fichier : le format de `presets/presets.json`, un objet par voiture. Mêmes champs, mêmes valeurs
 * d'énumérations et mêmes défauts que `scripts/gen_presets.py`, qui en tire la table compilée : un champ moteur ou boîte absent
 * prend le défaut du script ; `id`, `name`, `description` et la voiture (`body`, `massKg`, `rimInch`, `drive`, `placement`,
 * `insulation`) sont obligatoires, comme dans le script. Une clé inconnue est ignorée, quelle que soit sa valeur.
 */
struct CarFile {
    std::string id, name, description;
    Powertrain powertrain;
    /**
     * Ce que la brique véhicule lit (vehicle.hpp, `revforge_vehicle_create_json`) : les pneus (`tyre` : touring, summer, sport, semislick,
     * drag ; absent, ceux de la carrosserie ; donnés, ce sont aussi ceux de `CarConfig::tyre`) et, elle seule, les aides (`abs`, `tcs`
     * l'antipatinage par les freins, `esp` ; absentes, en marche), que ni `gen_presets.py` ni les préréglages compilés ne connaissent.
     */
    struct Vehicle {
        bool hasTyre = false;
        TyreGrade tyre = TyreGrade::Touring;
        bool abs = true;
        bool tcs = true;
        bool esp = true;
    } vehicle;
};

enum class ReadError {
    None = 0,
    Syntax,        // JSON mal formé, tronqué, ou du texte après la valeur
    NotAnObject,   // la racine n'est ni un objet ni un tableau d'objets, ou pas exactement une voiture pour `readCar`
    MissingField,  // un champ obligatoire manque
    WrongType,     // un nombre attendu et une chaîne trouvée, par exemple
    UnknownValue,  // une valeur d'énumération qui n'existe pas
    NotAnInteger,  // un nombre à virgule dans un champ entier
    OutOfRange,    // hors des bornes (cylindres, rapports…), nombre trop grand, ou imbrication trop profonde
    Empty,         // aucun texte
};

/** Le résultat d'une lecture : le code, la position (ligne et colonne à partir de 1), et un message en anglais qui les répète. */
struct ReadResult {
    ReadError error = ReadError::None;
    int line = 0;
    int column = 0;
    char message[256] = {};

    bool ok() const { return error == ReadError::None; }
};

/**
 * Une voiture : un objet. Un tableau n'est accepté que s'il contient exactement un objet. En cas d'erreur, `out` reste tel quel.
 * Sans exception ni RTTI, sans locale : utilisable dans le WebAssembly, mais pas dans le fil audio (il alloue).
 */
ReadResult readCar(std::string_view json, CarFile& out);

/** Plusieurs voitures : un tableau d'objets (comme `presets/presets.json`), ou un seul objet. En cas d'erreur, `out` reste tel quel. */
ReadResult readCars(std::string_view json, std::vector<CarFile>& out);

/** Le nom du code, pour un journal ou une interface : "syntax", "missing_field"… */
const char* readErrorName(ReadError error);

}  // namespace revforge
