#include "doctest.h"

#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "revforge/preset_reader.hpp"
#include "revforge/presets.hpp"

using namespace revforge;

#ifndef REVFORGE_PRESETS_JSON
#error "REVFORGE_PRESETS_JSON : le chemin de presets/presets.json, défini par CMake"
#endif

namespace {

std::string fileText(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

/** Les champs obligatoires, et rien d'autre : tout le reste prend les défauts du script. */
std::string minimalCar(const std::string& extra = "") {
    return "{\n"
           "  \"id\": \"mine\",\n"
           "  \"name\": \"Mine\",\n"
           "  \"description\": \"A car of my own.\",\n"
           "  \"body\": \"compact\",\n"
           "  \"massKg\": 1250,\n"
           "  \"rimInch\": 17,\n"
           "  \"drive\": \"front\",\n"
           "  \"placement\": \"front\",\n"
           "  \"insulation\": \"standard\"" +
           extra + "\n}\n";
}

ReadResult readOne(const std::string& json) {
    CarFile car;
    return readCar(json, car);
}

}  // namespace

TEST_CASE("les préréglages lus à l'exécution sont exactement ceux de la table compilée") {
    const std::string json = fileText(REVFORGE_PRESETS_JSON);
    REQUIRE_FALSE(json.empty());
    std::vector<CarFile> cars;
    const ReadResult result = readCars(json, cars);
    INFO(result.message);
    REQUIRE(result.ok());
    std::size_t count = 0;
    const Preset* table = presets(count);
    REQUIRE(cars.size() == count);
    for (std::size_t i = 0; i < count; ++i) {
        const Preset& compiled = table[i];
        const CarFile& read = cars[i];
        CAPTURE(compiled.id);
        CHECK(read.id == compiled.id);
        CHECK(read.name == compiled.name);
        CHECK(read.description == compiled.description);
        CHECK(read.powertrain.engine == compiled.config);
        CHECK(read.powertrain.electric == compiled.electric);
        CHECK(read.powertrain.car == compiled.car);
        CHECK(read.powertrain.gearbox == compiled.gearbox);
    }
}

TEST_CASE("une voiture est un fichier : un objet seul, les défauts du script pour le reste") {
    CarFile car;
    const ReadResult result = readCar(minimalCar(), car);
    INFO(result.message);
    REQUIRE(result.ok());
    CHECK(car.id == "mine");
    CHECK(car.name == "Mine");
    CHECK(car.description == "A car of my own.");
    // Les défauts du script sont ceux d'EngineConfig et de GearboxConfig (CLAUDE.md : ils restent synchronisés).
    CHECK(car.powertrain.engine == EngineConfig{});
    CHECK(car.powertrain.gearbox == GearboxConfig{});
    CHECK_FALSE(car.powertrain.electric);
    const CarConfig expected{Body::Compact, 1250, 17, Drive::Front, EnginePlacement::Front, Insulation::Standard, false};
    CHECK(car.powertrain.car == expected);

    // Le même objet, par la lecture de plusieurs voitures ; et un tableau d'une seule voiture pour `readCar`.
    std::vector<CarFile> cars;
    REQUIRE(readCars(minimalCar(), cars).ok());
    REQUIRE(cars.size() == 1);
    CHECK(cars[0].powertrain.car == expected);
    CarFile single;
    CHECK(readCar("[" + minimalCar() + "]", single).ok());
    CHECK(single.id == "mine");
    const ReadResult two = readCar("[" + minimalCar() + "," + minimalCar() + "]", single);
    CHECK(two.error == ReadError::NotAnObject);
    CHECK(std::strstr(two.message, "found 2") != nullptr);
}

TEST_CASE("un fichier règle le moteur, la boîte et l'électrique comme le script") {
    CarFile car;
    const ReadResult result = readCar(minimalCar(",\n  \"cylinders\": 6, \"layout\": \"vr\", \"aspiration\": \"turbo\", \"boostBar\": 1.2,\n"
                                                  "  \"compressionRatio\": 5.35, \"ambientC\": -20, \"flatShift\": true, \"egr\": 1,\n"
                                                  "  \"fuelSystem\": \"single\", \"antiLag\": \"air\", \"intercooler\": \"air_to_water\", \"oilGrade\": \"20w50\", \"openWastegate\": true, \"sharedPins\": true, \"headers\": \"cast_center\", \"twinScroll\": true, \"mufflerPercent\": 140, \"tyre\": \"drag\",\n"
                                                  "  \"boxKind\": \"dual_clutch\", \"boxGears\": 7, \"boxFamily\": \"custom\",\n"
                                                  "  \"boxRatios\": \"3.18, 2.24,1.68,,1.29\", \"boxFinal\": 3.68, \"boxFlywheel\": \"dual_mass\",\n"
                                                  "  \"revMultiplier\": 3.5, \"futureField\": {\"nested\": [1, 2, {\"deep\": null}]}"),
                                       car);
    INFO(result.message);
    REQUIRE(result.ok());
    const EngineConfig& e = car.powertrain.engine;
    CHECK(e.cylinders == 6);
    CHECK(e.layout == Layout::Vr);
    CHECK(e.aspiration == Aspiration::Turbo);
    // Le float du littéral que le compilateur lit dans la table : `1.2f`, `5.35f`.
    CHECK(e.boostBar == 1.2f);
    CHECK(e.compressionRatio == 5.35f);
    CHECK(e.ambientC == -20.0f);
    CHECK(e.flatShift);
    CHECK(e.egr);
    CHECK(e.fuelSystem == FuelSystem::Carburetor);
    CHECK(e.antiLag == AntiLag::AirInjection);
    CHECK(e.intercooler == Intercooler::AirToWater);
    CHECK(e.oilGrade == OilGrade::Sae20W50);
    CHECK(e.openWastegate);
    CHECK(e.sharedPins);
    CHECK(e.headers == Headers::CastCenter);
    CHECK(e.twinScroll);
    CHECK(e.mufflerPercent == 140);
    CHECK(car.powertrain.car.tyre == TyreGrade::Drag);
    // Le script l'écrit toujours à 0 : il ne se lit pas.
    CHECK(e.revMultiplier == 0.0f);
    const GearboxConfig& g = car.powertrain.gearbox;
    CHECK(g.kind == GearboxKind::DualClutch);
    CHECK(g.gears == 7);
    CHECK(g.family == GearFamily::Custom);
    // Comme le script : morceaux vides ignorés, espaces tolérés.
    CHECK(g.ratios[0] == 3.18f);
    CHECK(g.ratios[1] == 2.24f);
    CHECK(g.ratios[2] == 1.68f);
    CHECK(g.ratios[3] == 1.29f);
    CHECK(g.ratios[4] == 0.0f);
    CHECK(g.finalDrive == 3.68f);
    CHECK(g.flywheel == Flywheel::DualMass);

    // Les rapports en tableau de nombres, et l'électrique.
    REQUIRE(readCar(minimalCar(",\n  \"boxRatios\": [4.17, 2.34, 1.52e0], \"electric\": true"), car).ok());
    CHECK(car.powertrain.gearbox.ratios[0] == 4.17f);
    CHECK(car.powertrain.gearbox.ratios[2] == 1.52f);
    CHECK(car.powertrain.electric);
}

TEST_CASE("un fichier règle les différentiels comme le script, libres et à 50:50 s'ils manquent") {
    CarFile plain;
    REQUIRE(readCar(minimalCar(""), plain).ok());
    CHECK(plain.powertrain.car.frontDiff == Differential::Open);
    CHECK(plain.powertrain.car.rearDiff == Differential::Open);
    CHECK(plain.powertrain.car.centerDiff == Differential::Open);
    CHECK(plain.powertrain.car.centerFrontShare == 0.5f);

    CarFile car;
    const ReadResult result = readCar(
        minimalCar(",\n  \"frontDiff\": \"torsen\", \"rearDiff\": \"clutch\", \"centerDiff\": \"viscous\", \"centerSplit\": 0.4"), car);
    INFO(result.message);
    REQUIRE(result.ok());
    CHECK(car.powertrain.car.frontDiff == Differential::Torsen);
    CHECK(car.powertrain.car.rearDiff == Differential::ClutchPack);
    CHECK(car.powertrain.car.centerDiff == Differential::Viscous);
    CHECK(car.powertrain.car.centerFrontShare == 0.4f);

    CarFile wrong;
    CHECK_FALSE(readCar(minimalCar(",\n  \"rearDiff\": \"limited\""), wrong).ok());
}

TEST_CASE("un nombre décimal donne le float correctement arrondi, comme un littéral") {
    const auto boost = [](const std::string& text) {
        CarFile car;
        const ReadResult result = readCar(minimalCar(",\n  \"boostBar\": " + text), car);
        REQUIRE(result.ok());
        return car.powertrain.engine.boostBar;
    };
    CHECK(boost("0.7") == 0.7f);
    CHECK(boost("1.8") == 1.8f);
    CHECK(boost("1e-3") == 1e-3f);
    CHECK(boost("0.001") == 0.001f);
    CHECK(boost("-2.5E+2") == -250.0f);
    CHECK(boost("0.10000000") == 0.1f);
    CHECK(boost("123456.7") == 123456.7f);
    // Plus de sept chiffres significatifs : par le double, toujours le float le plus proche pour ces valeurs.
    CHECK(boost("12345678.9") == 12345678.9f);
    CHECK(boost("3.14159265358979") == 3.14159265358979f);
    CHECK(boost("0.1000000000000000055511151231257827") == 0.1f);
    CHECK(boost("1e30") == 1e30f);
    // Un entier écrit avec une virgule nulle reste un entier ; « 4.0 » cylindres, c'est 4.
    CarFile car;
    REQUIRE(readCar(minimalCar(",\n  \"cylinders\": 4.0, \"boreMm\": 8.6e1"), car).ok());
    CHECK(car.powertrain.engine.cylinders == 4);
    CHECK(car.powertrain.engine.boreMm == 86);
}

TEST_CASE("les chaînes gardent leurs échappements, \\u et paires de substitution comprises") {
    CarFile car;
    const std::string json = "{\"id\": \"a\\\"b\\\\c\\/d\", \"name\": \"Caf\\u00e9 \\ud83d\\ude97\", \"description\": \"x\\ty\\nz\","
                             " \"body\": \"city\", \"massKg\": 900, \"rimInch\": 14, \"drive\": \"front\", \"placement\": \"front\", \"insulation\": \"light\"}";
    const ReadResult result = readCar(json, car);
    INFO(result.message);
    REQUIRE(result.ok());
    CHECK(car.id == "a\"b\\c/d");
    CHECK(car.name == "Caf\xC3\xA9 \xF0\x9F\x9A\x97");
    CHECK(car.description == "x\ty\nz");
}

TEST_CASE("les erreurs disent leur code, leur ligne et leur colonne") {
    SUBCASE("rien à lire") {
        CHECK(readOne("").error == ReadError::Empty);
        CHECK(readOne(" \n\t ").error == ReadError::Empty);
    }
    SUBCASE("JSON tronqué") {
        const ReadResult r = readOne("{\n  \"id\": \"x\",\n  \"name\": ");
        CHECK(r.error == ReadError::Syntax);
        CHECK(r.line == 3);
        CHECK(std::strstr(r.message, "unexpected end of input") != nullptr);
    }
    SUBCASE("virgule de trop, texte après la valeur") {
        const ReadResult comma = readOne("{\"id\": \"x\",}");
        CHECK(comma.error == ReadError::Syntax);
        CHECK(comma.line == 1);
        CHECK(comma.column == 12);
        const ReadResult after = readOne(minimalCar() + "x");
        CHECK(after.error == ReadError::Syntax);
        // L'accolade fermante est en ligne 11 ; le « x » suit le saut de ligne final.
        CHECK(after.line == 12);
        CHECK(after.column == 1);
    }
    SUBCASE("valeur d'énumération inconnue") {
        const ReadResult r = readOne(minimalCar(",\n  \"aspiration\": \"turbo2\""));
        CHECK(r.error == ReadError::UnknownValue);
        CHECK(r.line == 11);
        CHECK(r.column == 17);
        CHECK(std::string(r.message) == "line 11, column 17: unknown value \"turbo2\" for \"aspiration\" (expected natural, turbo, supercharger)");
    }
    SUBCASE("champ obligatoire absent") {
        // Sans carrosserie : le script s'arrêterait sur p['body'].
        const ReadResult r = readOne("\n\n  {\"id\": \"x\", \"name\": \"X\", \"description\": \"\", \"massKg\": 1000, \"rimInch\": 15,"
                                     " \"drive\": \"front\", \"placement\": \"front\", \"insulation\": \"light\"}");
        CHECK(r.error == ReadError::MissingField);
        CHECK(r.line == 3);
        CHECK(r.column == 3);
        CHECK(std::strstr(r.message, "missing field \"body\"") != nullptr);
    }
    SUBCASE("entier à virgule") {
        const ReadResult r = readOne(minimalCar(",\n  \"cylinders\": 4.5"));
        CHECK(r.error == ReadError::NotAnInteger);
        CHECK(r.line == 11);
        const ReadResult mass = readOne(minimalCar(",\n  \"massKg\": 1250.5"));
        CHECK(mass.error == ReadError::NotAnInteger);
    }
    SUBCASE("mauvais type") {
        const ReadResult r = readOne(minimalCar(",\n  \"cylinders\": \"4\""));
        CHECK(r.error == ReadError::WrongType);
        CHECK(r.line == 11);
        CHECK(std::strstr(r.message, "found a string") != nullptr);
        CHECK(readOne(minimalCar(",\n  \"egr\": 2")).error == ReadError::WrongType);
        CHECK(readOne(minimalCar(",\n  \"boxRatios\": \"3.3,x\"")).error == ReadError::WrongType);
        CHECK(readOne(minimalCar(",\n  \"layout\": null")).error == ReadError::WrongType);
    }
    SUBCASE("hors des bornes : un fichier ne fait pas déborder un tableau") {
        const ReadResult many = readOne(minimalCar(",\n  \"cylinders\": 17"));
        CHECK(many.error == ReadError::OutOfRange);
        CHECK(many.line == 11);
        CHECK(std::strstr(many.message, "expected 1 to 16") != nullptr);
        CHECK(readOne(minimalCar(",\n  \"cylinders\": 0")).error == ReadError::OutOfRange);
        CHECK(readOne(minimalCar(",\n  \"boxGears\": 9")).error == ReadError::OutOfRange);
        CHECK(readOne(minimalCar(",\n  \"boxRatios\": \"1,2,3,4,5,6,7,8,9\"")).error == ReadError::OutOfRange);
        CHECK(readOne(minimalCar(",\n  \"boxRatios\": [1,2,3,4,5,6,7,8,9]")).error == ReadError::OutOfRange);
        CHECK(readOne(minimalCar(",\n  \"boreMm\": -84")).error == ReadError::OutOfRange);
        CHECK(readOne(minimalCar(",\n  \"redlineRpm\": 99999999999")).error == ReadError::OutOfRange);
        CHECK(readOne(minimalCar(",\n  \"boostBar\": 1e400")).error == ReadError::OutOfRange);
        CHECK(readOne(minimalCar(",\n  \"cylinders\": 16")).ok());
        CHECK(readOne(minimalCar(",\n  \"boxGears\": 8")).ok());
    }
    SUBCASE("imbrication trop profonde, même dans une clé ignorée") {
        const std::string deep = std::string(100, '[') + std::string(100, ']');
        const ReadResult r = readOne(minimalCar(",\n  \"unknown\": " + deep));
        CHECK(r.error == ReadError::OutOfRange);
        CHECK(r.line == 11);
        CHECK(std::strstr(r.message, "nesting") != nullptr);
        // 60 niveaux passent.
        CHECK(readOne(minimalCar(",\n  \"unknown\": " + std::string(60, '[') + std::string(60, ']'))).ok());
    }
    SUBCASE("ni objet ni tableau d'objets") {
        CHECK(readOne("42").error == ReadError::NotAnObject);
        CHECK(readOne("[1]").error == ReadError::NotAnObject);
        std::vector<CarFile> cars;
        CHECK(readCars("\"car\"", cars).error == ReadError::NotAnObject);
        CHECK(readCars("@", cars).error == ReadError::Syntax);
    }
    SUBCASE("une erreur laisse la sortie telle quelle") {
        CarFile car;
        car.id = "kept";
        CHECK_FALSE(readCar(minimalCar(",\n  \"cylinders\": 99"), car).ok());
        CHECK(car.id == "kept");
        std::vector<CarFile> cars(3);
        CHECK_FALSE(readCars("[" + minimalCar() + ", 1]", cars).ok());
        CHECK(cars.size() == 3);
    }
}

TEST_CASE("chaque code d'erreur a un nom") {
    CHECK(std::string(readErrorName(ReadError::None)) == "none");
    CHECK(std::string(readErrorName(ReadError::Syntax)) == "syntax");
    CHECK(std::string(readErrorName(ReadError::MissingField)) == "missing_field");
    CHECK(std::string(readErrorName(ReadError::OutOfRange)) == "out_of_range");
}
