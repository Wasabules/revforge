// La bibliothèque : plusieurs voitures sans état partagé, l'état du son en une valeur, l'interface C, l'écoute d'un jeu.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "doctest.h"
#include "revforge.h"
#include "revforge/c_bridge.hpp"
#include "revforge/chassis_bench.hpp"
#include "revforge/mailbox.hpp"
#include "revforge/memo.hpp"
#include "revforge/presets.hpp"

extern std::atomic<long> g_allocations;

using namespace revforge;

namespace {

constexpr int kRate = 44100;
constexpr int kBlock = 256;

std::uint64_t fnv(std::uint64_t state, const float* samples, int count) {
    for (int i = 0; i < count; ++i) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &samples[i], sizeof bits);
        state = (state ^ bits) * 0x100000001b3ull;
    }
    return state;
}

/** Le même trajet pour toutes : clé, ralenti, plein gaz, lever de pied. Les pédales au temps `t` (s). */
float throttleAt(double t) { return t < 0.8 ? 0.0f : (t < 2.0 ? 1.0f : 0.15f); }

/** Une voiture de l'interface C, conduite pour un bloc : le même geste pour toutes. */
struct Driven {
    revforge_car* car = nullptr;
    std::uint64_t hash = 0xcbf29ce484222325ull;
    std::vector<float> left = std::vector<float>(kBlock);
    std::vector<float> right = std::vector<float>(kBlock);
    int blocks = 0;

    /** `boostBar` : une autre pression de suralimentation que celle du préréglage (0 : la sienne). */
    explicit Driven(const char* preset, float boostBar = 0.0f) {
        car = revforge_car_create(preset, kRate, nullptr);
        REQUIRE(car != nullptr);
        if (boostBar > 0.0f) {
            revforge::carOf(car).powertrain().engine.boostBar = boostBar;
            revforge::carOf(car).applyPowertrain();
        }
        revforge_car_set_driver(car, REVFORGE_DRIVER_PEDALS);
        revforge_car_crank(car);
        revforge_car_release_key(car);
    }
    Driven(const Driven&) = delete;
    Driven& operator=(const Driven&) = delete;
    ~Driven() { revforge_car_destroy(car); }

    void block() {
        const double t = static_cast<double>(blocks) * kBlock / kRate;
        revforge_car_set_controls(car, throttleAt(t), 0.0f, 0.0f);
        revforge_car_process(car, left.data(), right.data(), kBlock);
        hash = fnv(fnv(hash, left.data(), kBlock), right.data(), kBlock);
        ++blocks;
    }
};

constexpr int kSeconds = 3;
constexpr int kBlocks = kSeconds * kRate / kBlock;

/** Seule au monde : l'empreinte de référence. */
std::uint64_t alone(const char* preset, float boostBar = 0.0f) {
    Driven car(preset, boostBar);
    for (int i = 0; i < kBlocks; ++i) car.block();
    return car.hash;
}

}  // namespace

TEST_CASE("deux voitures aux mêmes entrées sonnent pareil, au bit près, rendues l'une après l'autre") {
    Driven a("city_14");
    Driven b("city_14");
    for (int i = 0; i < kBlocks; ++i) {
        a.block();
        b.block();
        REQUIRE(std::memcmp(a.left.data(), b.left.data(), sizeof(float) * kBlock) == 0);
        REQUIRE(std::memcmp(a.right.data(), b.right.data(), sizeof(float) * kBlock) == 0);
    }
    CHECK(a.hash == b.hash);
}

TEST_CASE("le son d'une voiture ne dépend ni des autres voitures ni de l'ordre des rendus") {
    // Des moteurs qui gardent des calculs coûteux : compresseur et échangeur, cycle du deux-temps, came, cliquetis.
    const std::uint64_t charger = alone("v8_supercharged");
    const std::uint64_t twoStroke = alone("two_stroke_triple");
    SUBCASE("créées avant, rendues avant et après") {
        Driven other("two_stroke_triple");
        Driven third("carb_twin_cam");
        Driven car("v8_supercharged");
        for (int i = 0; i < kBlocks; ++i) {
            other.block();
            car.block();
            third.block();
        }
        CHECK(car.hash == charger);
        CHECK(other.hash == twoStroke);
    }
    SUBCASE("une autre voiture la remplace à mi-chemin") {
        Driven car("v8_supercharged");
        std::vector<std::unique_ptr<Driven>> others;
        for (int i = 0; i < kBlocks; ++i) {
            if (i == kBlocks / 3) others.push_back(std::make_unique<Driven>("w12_continental"));
            if (i == kBlocks / 2) others.push_back(std::make_unique<Driven>("two_stroke_triple"));
            if (i == 2 * kBlocks / 3) others.clear();
            for (auto& o : others) o->block();
            car.block();
        }
        CHECK(car.hash == charger);
    }
    SUBCASE("deux compresseurs de pressions différentes, qui se dimensionnent chacun") {
        const std::uint64_t softer = alone("v8_supercharged", 0.45f);
        Driven a("v8_supercharged", 0.45f);
        Driven b("v8_supercharged");
        for (int i = 0; i < kBlocks; ++i) {
            b.block();
            a.block();
        }
        CHECK(a.hash == softer);
        CHECK(b.hash == charger);
        CHECK(softer != charger);
    }
    SUBCASE("cinq moteurs différents à la fois : plus que n'en gardaient les mémos partagés") {
        Driven a("hot_hatch_turbo");
        Driven b("v12");
        Driven c("diesel_four");
        Driven d("v8_supercharged");
        Driven e("vr6_golf");
        for (int i = 0; i < kBlocks; ++i) {
            e.block();
            d.block();
            c.block();
            b.block();
            a.block();
        }
        CHECK(d.hash == charger);
    }
}

TEST_CASE("une voiture a l'empreinte qu'elle a dans un processus neuf, quoi qu'aient fait les voitures d'avant") {
    // Les empreintes d'un processus neuf, où rien d'autre n'a tourné : un état partagé entre voitures (un mémo global dont la clé
    // oublie un réglage, par exemple) les ferait dépendre de ce qui a tourné avant, ici ou dans les tests précédents. Comme les
    // empreintes `golden_*` : un changement voulu du son les change, et se reprend ici.
    CHECK(alone("v8_supercharged") == 0xf527973c945b607full);
    CHECK(alone("v8_supercharged", 0.45f) == 0xce863fc6e22fabf3ull);
}

TEST_CASE("les mémos ne changent rien : vidés en route, le son reste le même au bit près") {
    for (const char* id : {"v8_supercharged", "two_stroke_triple", "carb_twin_cam"}) {
        CAPTURE(id);
        Powertrain p = findPreset(id)->powertrain();
        // Une came pointue et une compression qui cliquette : leurs tables passent aussi par le mémo.
        if (std::string(id) == "carb_twin_cam") {
            p.engine.camDurationDeg = 290;
            p.engine.compressionRatio = 12.0f;
        }
        std::uint64_t hashes[2] = {0, 0};
        for (int run = 0; run < 2; ++run) {
            Memo memo;
            DrivingModel model(p, &memo);
            EngineSound sound(kRate);
            Powertrain linked = p;
            linked.engine.memo.memo = &memo;
            sound.setProfile(linked.profile());
            model.crank();
            std::vector<float> out(kBlock);
            std::uint64_t hash = 0xcbf29ce484222325ull;
            for (int i = 0; i < kBlocks; ++i) {
                const double t = static_cast<double>(i) * kBlock / kRate;
                if (run == 1 && i % 40 == 0) memo.clear();
                model.stepNeutral(static_cast<double>(kBlock) / kRate, throttleAt(t));
                sound.apply(model.soundDrive(), &model.box());
                sound.render(out.data(), kBlock);
                hash = fnv(hash, out.data(), kBlock);
            }
            hashes[run] = hash;
        }
        CHECK(hashes[0] == hashes[1]);
    }
}

TEST_CASE("l'état du son passe en une seule valeur : apply vaut les appels un à un") {
    const Powertrain p = findPreset("hot_hatch_turbo")->powertrain();
    std::uint64_t hashes[2] = {0, 0};
    for (int way = 0; way < 2; ++way) {
        DrivingModel model(p);
        EngineSound sound(kRate);
        sound.setProfile(p.profile());
        model.crank();
        std::vector<float> out(kBlock);
        std::uint64_t hash = 0xcbf29ce484222325ull;
        for (int i = 0; i < kBlocks; ++i) {
            model.stepPedal(static_cast<double>(kBlock) / kRate, throttleAt(static_cast<double>(i) * kBlock / kRate), 0.0);
            if (way == 0) {
                sound.apply(model.soundDrive(), &model.box());
            } else {
                // L'ancienne suite d'appels, celle que remplace `apply`.
                sound.setTargetRpm(static_cast<float>(model.rpm()));
                sound.setDrive(static_cast<float>(model.load()), static_cast<float>(model.boost()), model.cut(), model.cranking(), static_cast<float>(model.throttle()));
                sound.setTurbo(model.turboDrive());
                if (model.twinTurbo() && model.twin().spec().units == 2) sound.setTurboB(model.turboDriveB());
                sound.setSupercharger(model.superchargerDrive());
                sound.setEcu(model.ecuDrive());
                sound.setCharge(static_cast<float>(model.chargeFill()));
                sound.setStarter(model.starterPowered(), model.starterMeshed(), static_cast<float>(model.starterLoad()), static_cast<float>(model.starterSupply()));
                sound.setStart(model.startDrive());
                sound.setRoad(static_cast<float>(model.speedKmh() / 3.6), static_cast<float>(model.wheelSlip()));
                sound.setGearbox(model.box(), model.gearboxDrive());
                sound.setKnock(model.knockDrive());
                sound.setCam(model.camDrive());
            }
            sound.render(out.data(), kBlock);
            hash = fnv(hash, out.data(), kBlock);
        }
        hashes[way] = hash;
    }
    CHECK(hashes[0] == hashes[1]);
}

TEST_CASE("la boîte aux lettres passe le dernier état complet d'un fil à l'autre, sans verrou") {
    struct Letter {
        std::uint64_t sequence = 0;
        std::uint64_t copies[32] = {};
    };
    Mailbox<Letter> box;
    constexpr std::uint64_t kLetters = 200000;
    std::atomic<bool> done{false};
    std::thread writer([&] {
        Letter letter;
        for (std::uint64_t n = 1; n <= kLetters; ++n) {
            letter.sequence = n;
            for (auto& c : letter.copies) c = n;
            box.write(letter);
        }
        done.store(true);
    });
    std::uint64_t last = 0;
    long reads = 0;
    bool torn = false;
    bool backwards = false;
    Letter got;
    while (!done.load() || box.fresh()) {
        if (!box.read(got)) continue;
        ++reads;
        for (auto c : got.copies) torn = torn || c != got.sequence;
        backwards = backwards || got.sequence <= last;
        last = got.sequence;
    }
    writer.join();
    CHECK_FALSE(torn);
    CHECK_FALSE(backwards);
    CHECK(last == kLetters);
    CHECK(reads > 0);
}

TEST_CASE("le son suit la physique en ligne droite, et un état reçu à chaque bloc est rejoint exactement") {
    SoundDrive a, b;
    a.rpm = 1000.0f;
    b.rpm = 3000.0f;
    a.gearbox.impacts = 1.0;
    b.gearbox.impacts = 5.0;
    b.cut = true;
    CHECK(blendSoundDrive(a, b, 0.5f).rpm == doctest::Approx(2000.0f));
    // Ce qui se cumule et ce qui bascule prennent l'état visé.
    CHECK(blendSoundDrive(a, b, 0.5f).gearbox.impacts == 5.0);
    CHECK(blendSoundDrive(a, b, 0.5f).cut);
    SoundDriveFollower follower;
    follower.push(a, 0.0);
    follower.push(b, 0.1);
    CHECK(follower.advance(0.05).rpm == doctest::Approx(2000.0f));
    CHECK(follower.advance(0.05).rpm == 3000.0f);
    CHECK(follower.advance(0.05).rpm == 3000.0f);
}

TEST_CASE("le mode découplé, nourri à chaque tranche de 128 échantillons, rend le son de la voiture au bit près, en direct ou en octets") {
    // Le son rejoint chaque état en ligne droite par tranches de 128 : un état par tranche, et il n'y a rien à rejoindre. C'est
    // le bloc d'un AudioWorklet. Avec des blocs plus longs, le son passe par les états intermédiaires : c'est voulu.
    constexpr int kBlock = 128;
    constexpr int kBlocks = kSeconds * kRate / kBlock;
    revforge_car* coupled = revforge_car_create("hot_hatch_turbo", kRate, nullptr);
    revforge_car* physics = revforge_car_create("hot_hatch_turbo", 0, nullptr);
    revforge_car* physicsBytes = revforge_car_create("hot_hatch_turbo", 0, nullptr);
    revforge_sound* sound = revforge_sound_create(nullptr, kRate, nullptr);
    revforge_sound* soundBytes = revforge_sound_create(nullptr, kRate, nullptr);
    REQUIRE((coupled && physics && physicsBytes && sound && soundBytes));
    CHECK(revforge_car_sound(physics) == nullptr);
    std::vector<unsigned char> frame(revforge_sound_frame_bytes());
    std::vector<unsigned char> setup(revforge_sound_setup_bytes());
    for (revforge_car* car : {coupled, physics, physicsBytes}) {
        revforge_car_set_driver(car, REVFORGE_DRIVER_PEDALS);
        revforge_car_crank(car);
        revforge_car_release_key(car);
    }
    std::vector<float> l0(kBlock), r0(kBlock), l1(kBlock), r1(kBlock), l2(kBlock), r2(kBlock);
    std::uint32_t sentGeneration = 0;
    bool same = true, sameBytes = true;
    for (int i = 0; i < kBlocks; ++i) {
        const float pedal = throttleAt(static_cast<double>(i) * kBlock / kRate);
        for (revforge_car* car : {coupled, physics, physicsBytes}) revforge_car_set_controls(car, pedal, 0.0f, 0.0f);
        revforge_car_process(coupled, l0.data(), r0.data(), kBlock);
        // Le fil du jeu : la physique avance, puis passe son état au son.
        revforge_car_step(physics, static_cast<double>(kBlock) / kRate);
        CHECK(revforge_sound_push_car(sound, physics) == REVFORGE_OK);
        revforge_car_step(physicsBytes, static_cast<double>(kBlock) / kRate);
        if (i == 0 || revforge_car_generation(physicsBytes) != sentGeneration) {
            REQUIRE(revforge_car_sound_setup(physicsBytes, setup.data(), setup.size()) == setup.size());
            REQUIRE(revforge_sound_push_setup(soundBytes, setup.data(), setup.size()) == REVFORGE_OK);
            sentGeneration = revforge_car_generation(physicsBytes);
        }
        REQUIRE(revforge_car_sound_frame(physicsBytes, frame.data(), frame.size()) == frame.size());
        REQUIRE(revforge_sound_push_frame(soundBytes, frame.data(), frame.size()) == REVFORGE_OK);
        // Le fil audio.
        revforge_sound_render(sound, l1.data(), r1.data(), kBlock);
        revforge_sound_render(soundBytes, l2.data(), r2.data(), kBlock);
        same = same && std::memcmp(l0.data(), l1.data(), sizeof(float) * kBlock) == 0 && std::memcmp(r0.data(), r1.data(), sizeof(float) * kBlock) == 0;
        sameBytes = sameBytes && std::memcmp(l0.data(), l2.data(), sizeof(float) * kBlock) == 0 && std::memcmp(r0.data(), r2.data(), sizeof(float) * kBlock) == 0;
    }
    CHECK(same);
    CHECK(sameBytes);
    // Des octets d'une autre sorte sont refusés.
    CHECK(revforge_sound_push_frame(soundBytes, setup.data(), setup.size()) == REVFORGE_ERROR_VERSION);
    frame[4] ^= 0xFF;
    CHECK(revforge_sound_push_frame(soundBytes, frame.data(), frame.size()) == REVFORGE_ERROR_VERSION);
    for (revforge_car* car : {coupled, physics, physicsBytes}) revforge_car_destroy(car);
    revforge_sound_destroy(sound);
    revforge_sound_destroy(soundBytes);
}

TEST_CASE("le rendu du son découplé n'alloue rien") {
    revforge_car* physics = revforge_car_create("city_14", 0, nullptr);
    revforge_sound* sound = revforge_sound_create(nullptr, kRate, nullptr);
    revforge_car_set_driver(physics, REVFORGE_DRIVER_PEDALS);
    revforge_car_crank(physics);
    std::vector<float> l(kBlock), r(kBlock);
    for (int i = 0; i < 40; ++i) {
        revforge_car_step(physics, static_cast<double>(kBlock) / kRate);
        revforge_sound_push_car(sound, physics);
        revforge_sound_render(sound, l.data(), r.data(), kBlock);
    }
    long allocations = 0;
    for (int i = 0; i < 40; ++i) {
        revforge_car_set_controls(physics, i % 10 < 5 ? 1.0f : 0.0f, 0.0f, 0.0f);
        revforge_car_step(physics, static_cast<double>(kBlock) / kRate);
        revforge_sound_push_car(sound, physics);
        const long before = g_allocations.load();
        revforge_sound_render(sound, l.data(), r.data(), kBlock);
        allocations += g_allocations.load() - before;
    }
    CHECK(allocations == 0);
    revforge_sound_destroy(sound);
    revforge_car_destroy(physics);
}

TEST_CASE("l'interface C : préréglages, fichiers JSON, erreurs et état versionné") {
    CHECK(revforge_abi_version() == REVFORGE_ABI_VERSION);
    CHECK(revforge_version() == REVFORGE_VERSION);
    REQUIRE(revforge_preset_count() > 10);
    CHECK(std::string(revforge_preset_id(0)) == "city_14");
    CHECK(revforge_preset_id(-1) == nullptr);
    CHECK(revforge_preset_id(revforge_preset_count()) == nullptr);

    revforge_error error;
    CHECK(revforge_car_create("no_such_car", kRate, &error) == nullptr);
    CHECK(error.code == REVFORGE_ERROR_NOT_FOUND);
    const std::string broken = "{\n  \"id\": \"x\",\n  \"cylinders\": 4,\n  \"layout\": \"triangle\"\n}";
    CHECK(revforge_car_create_json(broken.data(), broken.size(), kRate, &error) == nullptr);
    CHECK(error.code == REVFORGE_ERROR_JSON_UNKNOWN_VALUE);
    CHECK(error.line == 4);
    CHECK(std::string(revforge_status_name(error.code)) == "json_unknown_value");

    // Une voiture est un fichier : le même que le préréglage compilé, au bit près.
    const std::string file = R"({"id": "my_city", "name": "Mine", "description": "A city car.", "cylinders": 4, "layout": "inline",
        "displacementCc": 1360, "boreMm": 75, "redlineRpm": 6200, "exhaust": "stock", "body": "city", "massKg": 1100, "rimInch": 15,
        "drive": "front", "placement": "front", "insulation": "standard"})";
    revforge_car* fromFile = revforge_car_create_json(file.data(), file.size(), kRate, &error);
    REQUIRE(fromFile != nullptr);
    CHECK(error.code == REVFORGE_OK);
    revforge_car* fromPreset = revforge_car_create("city_14", kRate, nullptr);
    std::vector<float> a(kBlock), b(kBlock);
    bool same = true;
    for (revforge_car* car : {fromFile, fromPreset}) {
        revforge_car_set_driver(car, REVFORGE_DRIVER_PEDALS);
        revforge_car_crank(car);
    }
    for (int i = 0; i < 300; ++i) {
        revforge_car_process(fromFile, a.data(), nullptr, kBlock);
        revforge_car_process(fromPreset, b.data(), nullptr, kBlock);
        same = same && std::memcmp(a.data(), b.data(), sizeof(float) * kBlock) == 0;
    }
    CHECK(same);

    // L'état : la bibliothèque n'écrit que ce que l'appelant déclare.
    revforge_car_state state{};
    state.size = sizeof state;
    REQUIRE(revforge_car_get_state(fromPreset, &state) == REVFORGE_OK);
    CHECK(state.version == REVFORGE_CAR_STATE_VERSION);
    CHECK(state.rpm > 500.0f);
    CHECK((state.flags & REVFORGE_STATE_RUNNING) != 0);
    // Une citadine au ralenti, à 7,5 m.
    CHECK(state.level_dba > 30.0f);
    CHECK(state.level_dba < 55.0f);
    CHECK(state.time_s == doctest::Approx(300.0 * kBlock / kRate));
    struct Older {
        uint32_t size;
        uint32_t version;
        double time_s;
        float rpm;
        float guard;
    } older{};
    older.size = offsetof(Older, guard);
    older.guard = -7.0f;
    REQUIRE(revforge_car_get_state(fromPreset, reinterpret_cast<revforge_car_state*>(&older)) == REVFORGE_OK);
    CHECK(older.rpm == state.rpm);
    CHECK(older.guard == -7.0f);
    state.size = 4;
    CHECK(revforge_car_get_state(fromPreset, &state) == REVFORGE_ERROR_ARGUMENT);

    // Le son d'une voiture vit avec elle, et refuse qu'on le nourrisse d'ailleurs.
    revforge_sound* own = revforge_car_sound(fromPreset);
    REQUIRE(own != nullptr);
    CHECK(revforge_sound_push_car(own, fromFile) == REVFORGE_ERROR_STATE);
    revforge_sound_destroy(own);  // sans effet
    float at[3] = {0, 0, 0};
    CHECK(revforge_sound_source_position(own, REVFORGE_SOURCE_EXHAUST_A, at) == REVFORGE_OK);
    CHECK(at[0] < 0.0f);  // la sortie est à l'arrière
    revforge_car_destroy(fromFile);
    revforge_car_destroy(fromPreset);
}

TEST_CASE("l'interface C : les détonations se comptent de partout, avec la force de la dernière") {
    // Le V10 détone franchement au lever de pied : lancé, puis pied au plancher et levé tour à tour. Le compte ne vient que du rendu.
    revforge_car* car = revforge_car_create("v10_open", kRate, nullptr);
    REQUIRE(car != nullptr);
    revforge_sound* sound = revforge_car_sound(car);
    revforge_car_set_driver(car, REVFORGE_DRIVER_PEDALS);
    std::vector<float> left(kBlock), right(kBlock);
    float force = -1.0f;
    CHECK(revforge_sound_pops(sound, &force) == 0u);
    CHECK(force == 0.0f);
    CHECK(revforge_sound_pops(nullptr, &force) == 0u);
    std::uint32_t last = 0;
    int heard = 0;
    float low = 10.0f, high = 0.0f;
    revforge_car_crank(car);
    for (int i = 0; i < 14 * kRate / kBlock; ++i) {
        const double t = static_cast<double>(i) * kBlock / kRate;
        revforge_car_set_controls(car, t > 2.0 && std::fmod(t, 3.0) < 1.8 ? 1.0f : 0.0f, 0.0f, 0.0f);
        revforge_car_process(car, left.data(), right.data(), kBlock);
        const std::uint32_t now = revforge_sound_pops(sound, &force);
        CHECK(now >= last);
        if (now != last) {
            ++heard;
            low = std::min(low, force);
            high = std::max(high, force);
        }
        last = now;
    }
    MESSAGE("détonations : " << last << ", forces de " << low << " à " << high);
    CHECK(heard >= 3);
    CHECK(low > 0.1f);
    CHECK(high <= 1.0f);
    CHECK(revforge_sound_pops(sound, nullptr) == last);
    revforge_car_destroy(car);
}

TEST_CASE("le son seul, piloté par un régime et une charge venus d'ailleurs") {
    revforge_sound* a = revforge_sound_create("hot_hatch_turbo", kRate, nullptr);
    revforge_sound* b = revforge_sound_create("hot_hatch_turbo", kRate, nullptr);
    REQUIRE((a && b));
    std::vector<float> la(kBlock), ra(kBlock), lb(kBlock), rb(kBlock);
    bool same = true, finite = true;
    double energy = 0.0;
    for (int i = 0; i < kBlocks; ++i) {
        const double t = static_cast<double>(i) * kBlock / kRate;
        revforge_sound_input in{};
        in.size = sizeof in;
        in.time_s = t;
        in.rpm = static_cast<float>(900.0 + 4000.0 * (t / kSeconds));
        in.throttle = t > 0.5 ? 1.0f : 0.0f;
        in.load = in.throttle;
        in.boost = static_cast<float>(t / kSeconds);
        in.gear = 2;
        in.clutch = 1.0f;
        in.speed_ms = static_cast<float>(5.0 + 10.0 * t);
        for (revforge_sound* s : {a, b}) REQUIRE(revforge_sound_set_input(s, &in) == REVFORGE_OK);
        revforge_sound_render(a, la.data(), ra.data(), kBlock);
        revforge_sound_render(b, lb.data(), rb.data(), kBlock);
        same = same && std::memcmp(la.data(), lb.data(), sizeof(float) * kBlock) == 0;
        for (float x : la) {
            finite = finite && std::isfinite(x);
            energy += static_cast<double>(x) * x;
        }
    }
    CHECK(same);
    CHECK(finite);
    CHECK(std::sqrt(energy / (kBlocks * kBlock)) > 0.01);
    CHECK(revforge_sound_level_dba(a) > 50.0f);
    revforge_sound_destroy(a);
    revforge_sound_destroy(b);
}

namespace {

/** Une voiture au ralenti, et l'écoute d'un jeu. */
struct Listening {
    revforge_car* car = revforge_car_create("hot_hatch_na", kRate, nullptr);
    revforge_sound* sound = nullptr;
    std::vector<float> left, right;

    Listening() {
        REQUIRE(car != nullptr);
        sound = revforge_car_sound(car);
        revforge_car_set_driver(car, REVFORGE_DRIVER_PEDALS);
        revforge_car_crank(car);
        revforge_car_release_key(car);
        run(1.5);
    }
    Listening(const Listening&) = delete;
    Listening& operator=(const Listening&) = delete;
    ~Listening() { revforge_car_destroy(car); }

    void run(double seconds) {
        std::vector<float> l(kBlock), r(kBlock);
        for (int i = 0; i < static_cast<int>(seconds * kRate / kBlock); ++i) {
            revforge_car_process(car, l.data(), r.data(), kBlock);
            left.insert(left.end(), l.begin(), l.end());
            right.insert(right.end(), r.begin(), r.end());
        }
    }
    void pose(float x, float y, float z, float fx, float fy, float seconds) {
        revforge_listener_pose p{};
        p.size = sizeof p;
        p.position[0] = x;
        p.position[1] = y;
        p.position[2] = z;
        p.forward[0] = fx;
        p.forward[1] = fy;
        p.up[2] = 1.0f;
        p.seconds = seconds;
        revforge_sound_set_listener_pose(sound, &p);
    }
};

double energyOf(const std::vector<float>& x, std::size_t from, std::size_t to) {
    double sum = 0.0;
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(x[i]) * x[i];
    return sum;
}

/** Le plus grand saut d'un échantillon au suivant, sur [from, to). */
float largestStep(const std::vector<float>& x, std::size_t from, std::size_t to) {
    float top = 0.0f;
    for (std::size_t i = from + 1; i < to; ++i) top = std::max(top, std::fabs(x[i] - x[i - 1]));
    return top;
}

}  // namespace

TEST_CASE("l'écoute d'un jeu : la tête va à la vraie vitesse, sans le plafond de 15 m/s") {
    Listening scene;
    // Une caméra de bord de piste : la voiture passe à 200 km/h, à 4 m. Dans le repère de la voiture, c'est la caméra qui recule.
    const float speed = 200.0f / 3.6f;
    scene.pose(30.0f, -4.0f, 1.2f, 0.0f, 0.0f, 0.0f);
    scene.run(0.2);
    for (int frame = 0; frame < 60; ++frame) {
        const float x = 30.0f - speed * static_cast<float>(frame + 1) / 60.0f;
        scene.pose(x, -4.0f, 1.2f, 0.0f, 0.0f, 1.0f / 60.0f);
        scene.run(1.0 / 60.0);
    }
    revforge_car_state state{};
    state.size = sizeof state;
    revforge_car_get_state(scene.car, &state);
    // Au bout d'une seconde, la tête est là où la caméra l'a mise (à un bloc près), et non 15 m plus loin à peine.
    const float x = revforge::carOf(scene.car).sound().listenerX();
    CHECK(x == doctest::Approx(30.0f - speed).epsilon(0.03));
    bool finite = true;
    for (float s : scene.left) finite = finite && std::isfinite(s);
    CHECK(finite);
}

TEST_CASE("l'écoute d'un jeu : un saut de caméra se fait en fondu, sans clic") {
    Listening scene;
    scene.pose(-6.0f, 0.0f, 1.2f, 0.0f, 0.0f, 0.0f);
    scene.run(1.0);
    const std::size_t before = scene.left.size();
    // De derrière la voiture à l'habitacle, d'un coup.
    const Point3 seat = revforge::carOf(scene.car).profile().car.seat;
    scene.pose(seat.x, seat.y, seat.z, 1.0f, 0.0f, 0.0f);
    scene.run(0.5);
    const float usual = largestStep(scene.left, before - kRate / 2, before);
    const float atCut = largestStep(scene.left, before, before + kRate / 20);
    CAPTURE(usual);
    CAPTURE(atCut);
    // Le saut ne doit pas dépasser ce que le moteur fait de lui-même d'un échantillon au suivant, à un facteur près.
    CHECK(atCut < 2.0f * usual);
    CHECK(revforge::carOf(scene.car).sound().listenerX() == doctest::Approx(seat.x));
}

TEST_CASE("l'écoute d'un jeu : tourner la tête échange les oreilles") {
    // Derrière la voiture, un peu à droite de l'axe : la sortie est plus près d'une oreille que de l'autre.
    double ratio[2] = {0.0, 0.0};
    for (int way = 0; way < 2; ++way) {
        Listening scene;
        scene.pose(-4.0f, -1.5f, 1.2f, way == 0 ? 1.0f : -1.0f, 0.0f, 0.0f);
        const std::size_t from = scene.left.size();
        scene.run(1.0);
        // Les aigus seuls : dans les graves, la tête ne fait pas d'ombre, et les deux oreilles entendent pareil.
        const auto sharp = [](const std::vector<float>& x) {
            std::vector<float> out(x.size());
            for (std::size_t i = 1; i < x.size(); ++i) out[i] = x[i] - x[i - 1];
            return out;
        };
        ratio[way] = energyOf(sharp(scene.left), from + kRate / 4, scene.left.size()) / energyOf(sharp(scene.right), from + kRate / 4, scene.right.size());
    }
    CAPTURE(ratio[0]);
    CAPTURE(ratio[1]);
    // Face à la voiture, elle est à gauche ; dos à elle, à droite.
    CHECK(ratio[0] > 1.6);
    CHECK(ratio[1] < 1.0 / 1.6);
}

TEST_CASE("les pistes sèches : chaque source en pascals à 1 m, avant tout trajet") {
    revforge_car* car = revforge_car_create("hot_hatch_na", kRate, nullptr);
    revforge_sound* sound = revforge_car_sound(car);
    revforge_car_set_driver(car, REVFORGE_DRIVER_PEDALS);
    revforge_car_crank(car);
    revforge_car_release_key(car);
    std::vector<std::vector<float>> tracks(REVFORGE_SOURCES, std::vector<float>(kBlock));
    float* pointers[REVFORGE_SOURCES];
    for (int k = 0; k < REVFORGE_SOURCES; ++k) pointers[k] = tracks[static_cast<std::size_t>(k)].data();
    std::vector<double> energy(REVFORGE_SOURCES, 0.0);
    const int blocks = 2 * kRate / kBlock;
    for (int i = 0; i < blocks; ++i) {
        revforge_car_set_controls(car, i > blocks / 2 ? 1.0f : 0.0f, 0.0f, 0.0f);
        revforge_car_step(car, static_cast<double>(kBlock) / kRate);
        revforge_sound_render_sources(sound, pointers, kBlock);
        for (int k = 0; k < REVFORGE_SOURCES; ++k) energy[static_cast<std::size_t>(k)] += energyOf(tracks[static_cast<std::size_t>(k)], 0, kBlock);
    }
    const auto rmsPa = [&](int k) { return std::sqrt(energy[static_cast<std::size_t>(k)] / (blocks * kBlock)); };
    CAPTURE(rmsPa(REVFORGE_SOURCE_EXHAUST_A));
    CAPTURE(rmsPa(REVFORGE_SOURCE_INTAKE));
    CAPTURE(rmsPa(REVFORGE_SOURCE_BAY));
    // Une sortie d'échappement à 1 m, entre ralenti et plein gaz : de l'ordre du pascal (90 à 120 dB).
    CHECK(rmsPa(REVFORGE_SOURCE_EXHAUST_A) > 0.3);
    CHECK(rmsPa(REVFORGE_SOURCE_EXHAUST_A) < 30.0);
    CHECK(rmsPa(REVFORGE_SOURCE_INTAKE) > 0.0);
    CHECK(rmsPa(REVFORGE_SOURCE_BAY) > 0.0);
    // Une seule sortie : la seconde se tait.
    CHECK(rmsPa(REVFORGE_SOURCE_EXHAUST_B) == 0.0);
    revforge_car_destroy(car);
}

namespace {

/** Le turbo plein gaz puis pied levé, en roulant, une roue dans un vibreur ; `gains`, le mélange. Les pistes sèches bout à bout. */
std::vector<float> mixedTracks(const std::array<float, REVFORGE_MIX_PARTS>& gains, bool chassis) {
    revforge_car* car = revforge_car_create("hot_hatch_turbo", kRate, nullptr);
    revforge_sound* sound = revforge_car_sound(car);
    for (int k = 0; k < REVFORGE_MIX_PARTS; ++k) revforge_sound_set_mix(sound, k, gains[static_cast<std::size_t>(k)]);
    revforge_car_set_driver(car, REVFORGE_DRIVER_PEDALS);
    revforge_car_crank(car);
    revforge_car_release_key(car);
    ChassisBench bench(ChassisBenchKind::Kerb, revforge::carOf(car).profile().car);
    std::vector<std::vector<float>> tracks(REVFORGE_SOURCES, std::vector<float>(kBlock));
    float* pointers[REVFORGE_SOURCES];
    for (int k = 0; k < REVFORGE_SOURCES; ++k) pointers[k] = tracks[static_cast<std::size_t>(k)].data();
    std::vector<float> all;
    const int blocks = 5 * kRate / kBlock;
    for (int i = 0; i < blocks; ++i) {
        const double t = static_cast<double>(i) * kBlock / kRate;
        revforge_car_set_controls(car, t < 0.8 ? 0.0f : (t < 4.0 ? 1.0f : 0.0f), 0.0f, 0.0f);
        revforge_car_step(car, static_cast<double>(kBlock) / kRate);
        if (chassis) {
            for (int k = 0; k < 6; ++k) bench.step();
            revforge::carOf(car).sound().setChassis(bench.drive());
        }
        revforge_sound_render_sources(sound, pointers, kBlock);
        // Le fondu du mélange est fini.
        if (t < 0.7) continue;
        for (const std::vector<float>& track : tracks) all.insert(all.end(), track.begin(), track.end());
    }
    revforge_car_destroy(car);
    return all;
}

double powerOf(const std::vector<float>& x) {
    double sum = 0.0;
    for (const float v : x) sum += static_cast<double>(v) * v;
    return sum / static_cast<double>(x.size());
}

}  // namespace

TEST_CASE("ce que la voiture envoie tout autour : le même devant et derrière, à l'heure du trajet, sans rien changer aux oreilles") {
    struct Heard {
        std::vector<float> left, right, around;
    };
    // Plein gaz à 5000 tr/min, la caméra à `x` mètres devant (ou derrière) ; la perspective entière laisse à la sortie le même gain partout.
    const auto listen = [](float x, bool around) {
        revforge_sound* sound = revforge_sound_create("v8_cross_plane", kRate, nullptr);
        revforge_sound_set_perspective(sound, 1.0f);
        revforge_listener_pose pose{};
        pose.size = sizeof(pose);
        pose.position[0] = x;
        pose.position[2] = 1.2f;
        pose.forward[0] = x > 0.0f ? -1.0f : 1.0f;
        revforge_sound_set_listener_pose(sound, &pose);
        Heard h;
        std::vector<float> l(kBlock), r(kBlock), a(kBlock);
        long allocations = 0;
        const int blocks = 2 * kRate / kBlock;
        for (int i = 0; i < blocks; ++i) {
            revforge_sound_input in{};
            in.size = sizeof(in);
            in.time_s = static_cast<double>((i + 1) * kBlock) / kRate;
            in.rpm = 5000.0f;
            in.throttle = in.load = 1.0f;
            in.gear = 3;
            in.clutch = 1.0f;
            revforge_sound_set_input(sound, &in);
            const long before = g_allocations.load();
            if (around) revforge_sound_render_around(sound, l.data(), r.data(), a.data(), kBlock);
            else revforge_sound_render(sound, l.data(), r.data(), kBlock);
            if (i > 20) allocations += g_allocations.load() - before;
            h.left.insert(h.left.end(), l.begin(), l.end());
            h.right.insert(h.right.end(), r.begin(), r.end());
            h.around.insert(h.around.end(), a.begin(), a.end());
        }
        CHECK(allocations == 0);
        revforge_sound_destroy(sound);
        return h;
    };
    const Heard front = listen(6.0f, true), plain = listen(6.0f, false), rear = listen(-6.0f, true), far = listen(16.0f, true);
    CHECK(front.left == plain.left);
    CHECK(front.right == plain.right);
    // La caisse cache l'échappement à qui est devant ; les parois, elles, reçoivent tout.
    const std::size_t from = kRate, to = 2 * kRate - kBlock;
    const auto db = [&](const std::vector<float>& a, const std::vector<float>& b) { return 10.0 * std::log10(energyOf(a, from, to) / energyOf(b, from, to)); };
    CAPTURE(db(rear.left, front.left));
    CAPTURE(db(rear.around, front.around));
    CHECK(db(rear.left, front.left) > 4.0);
    // À la marge de la sortie près (`kOutputRmsMax`), qui baisse un peu la voiture entendue de derrière, pleins gaz.
    CHECK(std::abs(db(rear.around, front.around)) < 2.0);
    // Dix mètres de plus : le même signal, 29 ms plus tard.
    const int late = static_cast<int>(std::lround(10.0 / 343.0 * kRate));
    double best = -1.0;
    int lag = 0;
    for (int d = late - 300; d <= late + 300; ++d) {
        double sum = 0.0;
        for (std::size_t i = from; i < from + 8000; ++i) sum += static_cast<double>(front.around[i - static_cast<std::size_t>(d)]) * static_cast<double>(far.around[i]);
        if (sum > best) {
            best = sum;
            lag = d;
        }
    }
    CHECK(std::abs(lag - late) <= 25);
}

TEST_CASE("le mélange : chaque famille se règle seule, et leur somme refait le son du modèle") {
    for (const bool chassis : {false, true}) {
        CAPTURE(chassis);
        std::array<float, REVFORGE_MIX_PARTS> ones;
        ones.fill(1.0f);
        const std::vector<float> whole = mixedTracks(ones, chassis);
        std::vector<double> sum(whole.size(), 0.0);
        for (int k = 0; k < REVFORGE_MIX_PARTS; ++k) {
            CAPTURE(k);
            std::array<float, REVFORGE_MIX_PARTS> only{};
            only[static_cast<std::size_t>(k)] = 1.0f;
            const std::vector<float> part = mixedTracks(only, chassis);
            // Aucune famille n'est muette sur cette voiture : un réglage qui ne ferait rien serait un curseur de trop.
            CHECK(powerOf(part) > 1e-9);
            for (std::size_t i = 0; i < part.size(); ++i) sum[i] += part[i];
        }
        double error = 0.0;
        for (std::size_t i = 0; i < whole.size(); ++i) error += (sum[i] - whole[i]) * (sum[i] - whole[i]);
        // Un bruit oublié par toutes les familles, ou compté deux fois, se verrait ici.
        CHECK(error / static_cast<double>(whole.size()) < 1e-8 * powerOf(whole));
        std::array<float, REVFORGE_MIX_PARTS> none{};
        CHECK(powerOf(mixedTracks(none, chassis)) == 0.0);
    }
}

TEST_CASE("le mélange : un gain change en fondu, sans clic, et une valeur qui n'a pas de sens s'ignore") {
    revforge_car* car = revforge_car_create("city_14", kRate, nullptr);
    revforge_car* same = revforge_car_create("city_14", kRate, nullptr);
    std::vector<float> a(kBlock), b(kBlock);
    for (revforge_car* c : {car, same}) {
        revforge_car_set_driver(c, REVFORGE_DRIVER_PEDALS);
        revforge_car_crank(c);
        revforge_car_release_key(c);
    }
    float last = 0.0f, step = 0.0f, usual = 0.0f;
    bool identical = true;
    for (int i = 0; i < 3 * kRate / kBlock; ++i) {
        if (i == 50) {
            revforge_sound_set_mix(revforge_car_sound(car), REVFORGE_MIX_ENGINE, -1.0f);
            revforge_sound_set_mix(revforge_car_sound(car), REVFORGE_MIX_ENGINE, std::nanf(""));
            revforge_sound_set_mix(revforge_car_sound(car), REVFORGE_MIX_PARTS, 0.0f);
            revforge_sound_set_mix(revforge_car_sound(car), -1, 0.0f);
        }
        if (i == 2 * kRate / kBlock) {
            CHECK(identical);
            for (int k = 0; k < REVFORGE_MIX_PARTS; ++k) revforge_sound_set_mix(revforge_car_sound(car), k, 0.0f);
        }
        revforge_car_process(car, a.data(), nullptr, kBlock);
        revforge_car_process(same, b.data(), nullptr, kBlock);
        const bool muted = i >= 2 * kRate / kBlock;
        if (!muted) identical = identical && std::memcmp(a.data(), b.data(), sizeof(float) * kBlock) == 0;
        for (const float v : a) {
            (muted ? step : usual) = std::max(muted ? step : usual, std::fabs(v - last));
            last = v;
        }
    }
    CHECK(step <= usual);
    double left = 0.0;
    for (const float v : a) left = std::max(left, static_cast<double>(std::fabs(v)));
    CHECK(left < 1e-4);
    revforge_car_destroy(car);
    revforge_car_destroy(same);
}

namespace {

/** Une compacte qui tient 3000 tr/min, écoutée d'une caméra : la sortie des trois dernières secondes, et le niveau à l'oreille (dB(A)). */
struct Heard {
    std::vector<float> out;
    double levelDbA = 0.0;
    double db() const { return 10.0 * std::log10(std::max(powerOf(out), 1e-20)); }
};
Heard heardFrom(std::array<float, 3> at, float perspective, std::array<float, REVFORGE_MIX_PARTS> gains = {1, 1, 1, 1, 1, 1, 1}, const char* id = "hot_hatch_turbo") {
    revforge_sound* sound = revforge_sound_create(id, kRate, nullptr);
    for (int k = 0; k < REVFORGE_MIX_PARTS; ++k) revforge_sound_set_mix(sound, k, gains[static_cast<std::size_t>(k)]);
    revforge_sound_set_perspective(sound, perspective);
    revforge_listener_pose pose{};
    pose.size = sizeof pose;
    for (int k = 0; k < 3; ++k) pose.position[k] = at[static_cast<std::size_t>(k)];
    revforge_sound_set_listener_pose(sound, &pose);
    std::vector<float> block(kBlock);
    Heard h;
    double energy = 0.0;
    int count = 0;
    const int blocks = 6 * kRate / kBlock;
    for (int i = 0; i < blocks; ++i) {
        revforge_sound_input in{};
        in.size = sizeof in;
        in.time_s = static_cast<double>(i) * kBlock / kRate;
        in.rpm = 3000.0f;
        in.throttle = 0.4f;
        in.load = 0.4f;
        in.gear = 4;
        in.clutch = 1.0f;
        in.speed_ms = 27.0f;
        revforge_sound_set_input(sound, &in);
        revforge_sound_render(sound, block.data(), nullptr, kBlock);
        if (i < blocks / 2) continue;
        h.out.insert(h.out.end(), block.begin(), block.end());
        energy += std::pow(10.0, revforge_sound_level_dba(sound) / 10.0);
        ++count;
    }
    h.levelDbA = 10.0 * std::log10(energy / count);
    revforge_sound_destroy(sound);
    return h;
}

constexpr std::array<float, 3> kChaseCamera{-6.2f, 0.0f, 2.3f}, kDrone{-15.0f, 0.0f, 9.0f}, kFarAway{-60.0f, 6.0f, 1.9f}, kBonnet{1.0f, 0.0f, 1.05f};

}  // namespace

TEST_CASE("la perspective : la distance d'une caméra s'entend en entier, là où la sortie la gommait") {
    const Heard chase = heardFrom(kChaseCamera, 0.0f), drone = heardFrom(kDrone, 0.0f), away = heardFrom(kFarAway, 0.0f);
    const Heard chase1 = heardFrom(kChaseCamera, 1.0f), drone1 = heardFrom(kDrone, 1.0f), away1 = heardFrom(kFarAway, 1.0f);
    MESSAGE("à l'oreille, dB(A) : poursuite " << chase.levelDbA << ", drone " << drone.levelDbA << ", à 60 m " << away.levelDbA);
    MESSAGE("à la sortie, sans : " << chase.db() << ", " << drone.db() << ", " << away.db() << " ; avec : " << chase1.db() << ", " << drone1.db() << ", " << away1.db());
    // Le niveau à l'oreille ne dépend pas du réglage : la perspective n'agit que sur la sortie.
    CHECK(chase1.levelDbA == doctest::Approx(chase.levelDbA).epsilon(1e-6));
    CHECK(chase.levelDbA - drone.levelDbA > 5.0);
    CHECK(chase.levelDbA - away.levelDbA > 8.0);
    CHECK(chase.db() - drone.db() < 3.0);
    CHECK(chase.db() - away.db() < 9.0);
    CHECK(chase1.db() - drone1.db() > 5.0);
    CHECK(chase1.db() - away1.db() > 15.0);
    // À la caméra de poursuite, le réglage garde le volume, à ce que chaque moteur a de plus ou de moins dans l'axe de sa sortie (`kNearDb`).
    CHECK(std::fabs(chase1.db() - chase.db()) < 6.0);
}

TEST_CASE("la perspective : baisser une famille ne remonte pas les autres") {
    const std::array<float, REVFORGE_MIX_PARTS> mute{0, 1, 1, 1, 1, 1, 1}, solo{1, 0, 0, 0, 0, 0, 0};
    for (const float share : {0.0f, 1.0f}) {
        CAPTURE(share);
        const Heard whole = heardFrom(kChaseCamera, share), without = heardFrom(kChaseCamera, share, mute), only = heardFrom(kChaseCamera, share, solo);
        double error = 0.0;
        for (std::size_t i = 0; i < whole.out.size(); ++i) {
            const double e = static_cast<double>(without.out[i]) + only.out[i] - whole.out[i];
            error += e * e;
        }
        error /= static_cast<double>(whole.out.size());
        MESSAGE("perspective " << share << " : écart à la somme, " << 10.0 * std::log10(error / powerOf(whole.out)) << " dB");
        // Au même gain, les deux parts refont le tout ; sans la perspective, chacune est remontée.
        if (share > 0.5f) CHECK(error < 1e-2 * powerOf(whole.out));
        else CHECK(error > 0.1 * powerOf(whole.out));
    }
}

TEST_CASE("la caméra d'un jeu, posée sur le capot, n'entend pas le moteur capot ouvert") {
    const std::array<float, REVFORGE_MIX_PARTS> engine{0, 0, 0, 1, 0, 0, 0};
    const Heard bonnet = heardFrom(kBonnet, 1.0f, engine), chase = heardFrom(kChaseCamera, 1.0f, engine);
    MESSAGE("le moteur seul : sur le capot " << bonnet.levelDbA << " dB(A), en poursuite " << chase.levelDbA);
    CHECK(bonnet.levelDbA > chase.levelDbA + 5.0);
    CHECK(bonnet.levelDbA < chase.levelDbA + 24.0);
}
