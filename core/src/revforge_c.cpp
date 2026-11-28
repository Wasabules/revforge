// L'interface C publique (revforge.h) : des poignées sur `Car` et `EngineSound`, sans état global.
#include "revforge.h"

#include <atomic>
#include <cstddef>
#include <cstring>
#include <memory>
#include <new>
#include <string_view>
#include <type_traits>

#include "revforge/atmosphere.hpp"
#include "revforge/c_bridge.hpp"
#include "revforge/mailbox.hpp"
#include "revforge/memo.hpp"
#include "revforge/preset_reader.hpp"
#include "revforge/presets.hpp"
#include "revforge/two_stroke.hpp"

using namespace revforge;

namespace {

constexpr std::uint32_t kFrameMagic = 0x46534652u;  // « RFSF » : un état du son
constexpr std::uint32_t kSetupMagic = 0x53534652u;  // « RFSS » : une configuration du son
constexpr int kRenderSlice = 128;
constexpr double kPi = 3.141592653589793;

/** L'en-tête des octets échangés : de quoi refuser ceux d'une autre version ou d'une autre sorte. */
struct BlobHeader {
    std::uint32_t magic = 0;
    std::uint32_t abi = REVFORGE_ABI_VERSION;
    std::uint32_t bytes = 0;
    std::uint32_t reserved = 0;
};

/** Un état du son, daté du temps de la physique. */
struct SoundFrame {
    SoundDrive drive;
    double time = 0.0;
};

/** Ce que le son doit savoir d'une voiture : son profil et sa boîte. */
struct SoundSetup {
    EngineProfile profile;
    GearboxSpec box;
    std::uint32_t generation = 0;
    bool hasBox = false;
};

// Les décalages que lisent packages/revforge (index.js, worklet.js, index.d.ts) : à changer ensemble.
static_assert(sizeof(revforge_car_state) == 112 && offsetof(revforge_car_state, time_s) == 8 && offsetof(revforge_car_state, rpm) == 16 &&
              offsetof(revforge_car_state, gear) == 32 && offsetof(revforge_car_state, level_dba) == 100 && offsetof(revforge_car_state, flags) == 104);
static_assert(sizeof(revforge_sound_input) == 48 && offsetof(revforge_sound_input, time_s) == 8 && offsetof(revforge_sound_input, gear) == 32 &&
              offsetof(revforge_sound_input, wheel_slip_ms) == 44);
static_assert(sizeof(revforge_listener_pose) == 44 && offsetof(revforge_listener_pose, forward) == 16 && offsetof(revforge_listener_pose, seconds) == 40);
static_assert(sizeof(revforge_error) == 268 && offsetof(revforge_error, message) == 12);

// Les pistes sèches : une par `Source`, dans le même ordre (engine_config.hpp).
static_assert(REVFORGE_SOURCES == kSources && REVFORGE_SOURCE_ROAD == static_cast<int>(Source::Road) &&
              REVFORGE_SOURCE_WHEEL_FRONT_LEFT == static_cast<int>(Source::WheelFrontLeft) && REVFORGE_SOURCE_WHEEL_REAR_RIGHT == static_cast<int>(Source::WheelRearRight));

static_assert(std::is_trivially_copyable_v<SoundFrame>, "un état passe en octets");
static_assert(std::is_trivially_copyable_v<SoundSetup>, "une configuration passe en octets");

/** Une commande d'écoute : une position toute prête, ou une pose de jeu. */
struct ListenerCommand {
    int kind = 0;  // 1 : toute prête, 2 : pose
    int preset = 0;
    ListenerPose pose;
};

/** Ce qu'il faut pour traduire l'état d'un moteur venu d'ailleurs (`revforge_sound_set_input`) : fixé à la création. */
struct InputTables {
    static constexpr int kTorquePoints = 41;
    GearboxSpec box;
    double radiusM = 0.3;
    int firings = 4;
    double topRpm = 7000.0;
    double torqueNm[kTorquePoints] = {};
    bool electric = false;

    double torqueAt(double rpm) const {
        const double at = rpm <= 0.0 ? 0.0 : rpm / topRpm * (kTorquePoints - 1);
        const int low = at >= kTorquePoints - 1 ? kTorquePoints - 2 : static_cast<int>(at);
        const double share = at - low > 1.0 ? 1.0 : at - low;
        return torqueNm[low] + (torqueNm[low + 1] - torqueNm[low]) * share;
    }
};

void clearError(revforge_error* error) {
    if (error == nullptr) return;
    error->code = REVFORGE_OK;
    error->line = 0;
    error->column = 0;
    error->message[0] = '\0';
}

int32_t fail(revforge_error* error, int32_t code, const char* message, int line = 0, int column = 0) {
    if (error != nullptr) {
        error->code = code;
        error->line = line;
        error->column = column;
        std::size_t n = 0;
        for (; message[n] != '\0' && n + 1 < sizeof(error->message); ++n) error->message[n] = message[n];
        error->message[n] = '\0';
    }
    return code;
}

/**
 * Ce qui alloue (créer, configurer) : avec les exceptions (en natif), un manque de mémoire devient une erreur rendue ; sans
 * elles (WebAssembly), il arrête tout. Rien ne sort jamais de l'interface C par une exception.
 */
template <typename R, typename F>
R guarded(revforge_error* error, R onFailure, F&& body) {
#if defined(__cpp_exceptions)
    try {
        return body();
    } catch (...) {
        fail(error, REVFORGE_ERROR_MEMORY, "out of memory");
        return onFailure;
    }
#else
    (void)error;
    (void)onFailure;
    return body();
#endif
}

int32_t statusOf(ReadError error) { return error == ReadError::None ? REVFORGE_OK : 10 + static_cast<int32_t>(error); }

const Preset* presetAt(int32_t index) {
    std::size_t count = 0;
    const Preset* all = presets(count);
    return index >= 0 && static_cast<std::size_t>(index) < count ? &all[index] : nullptr;
}

/** Une configuration lue : un préréglage compilé, ou un fichier JSON. Ce qui n'existe pas pour un deux-temps y revient. */
int32_t powertrainOfPreset(const char* id, Powertrain& out, revforge_error* error) {
    if (id == nullptr) return fail(error, REVFORGE_ERROR_ARGUMENT, "no preset id");
    const Preset* preset = findPreset(id);
    if (preset == nullptr) return fail(error, REVFORGE_ERROR_NOT_FOUND, "unknown preset id");
    out = preset->powertrain();
    return REVFORGE_OK;
}

int32_t powertrainOfJson(const char* json, std::size_t length, Powertrain& out, revforge_error* error) {
    if (json == nullptr) return fail(error, REVFORGE_ERROR_ARGUMENT, "no JSON text");
    CarFile file;
    const ReadResult read = readCar(std::string_view(json, length), file);
    if (!read.ok()) return fail(error, statusOf(read.error), read.message, read.line, read.column);
    coherentTwoStroke(file.powertrain.engine);
    out = file.powertrain;
    return REVFORGE_OK;
}

template <typename T>
std::size_t writeBlob(std::uint32_t magic, const T& payload, void* out, std::size_t capacity) {
    const std::size_t bytes = sizeof(BlobHeader) + sizeof(T);
    if (out == nullptr || capacity < bytes) return 0;
    BlobHeader header;
    header.magic = magic;
    header.bytes = static_cast<std::uint32_t>(sizeof(T));
    std::memcpy(out, &header, sizeof header);
    std::memcpy(static_cast<unsigned char*>(out) + sizeof header, &payload, sizeof(T));
    return bytes;
}

template <typename T>
bool readBlob(std::uint32_t magic, const void* in, std::size_t size, T& payload) {
    if (in == nullptr || size != sizeof(BlobHeader) + sizeof(T)) return false;
    BlobHeader header;
    std::memcpy(&header, in, sizeof header);
    if (header.magic != magic || header.abi != REVFORGE_ABI_VERSION || header.bytes != sizeof(T)) return false;
    std::memcpy(&payload, static_cast<const unsigned char*>(in) + sizeof header, sizeof(T));
    return true;
}

SoundSetup setupOf(const Car& car) {
    SoundSetup setup;
    setup.profile = car.profile();
    setup.box = car.model().box();
    setup.hasBox = true;
    setup.generation = car.generation();
    return setup;
}

ListenerPose poseOf(const revforge_listener_pose& p) {
    ListenerPose pose;
    pose.at = {p.position[0], p.position[1], p.position[2]};
    pose.forward = {p.forward[0], p.forward[1], p.forward[2]};
    pose.up = {p.up[0], p.up[1], p.up[2]};
    pose.seconds = p.seconds;
    return pose;
}

}  // namespace

/**
 * Un son : le sien (`revforge_sound_create`), nourri depuis un autre fil par des boîtes aux lettres, ou celui d'une voiture
 * (`revforge_car_sound`), qui vit dans son fil et reçoit tout tout de suite.
 */
struct revforge_sound {
    explicit revforge_sound(int rate) : sampleRate(static_cast<float>(rate)), owned(std::make_unique<EngineSound>(rate)), sound(owned.get()) {}
    revforge_sound(Car& parent) : sampleRate(parent.sampleRate()), sound(&parent.sound()), car(&parent) {}

    float sampleRate;
    std::unique_ptr<EngineSound> owned;
    EngineSound* sound;
    Car* car = nullptr;
    std::atomic<float> level{0.0f};

    // Du fil du jeu vers le fil audio.
    Mailbox<SoundFrame> frames;
    Mailbox<SoundSetup> setups;
    Mailbox<ListenerCommand> listener;
    std::atomic<std::uint32_t> cuts{0};

    // Au fil du jeu.
    bool pushedSetup = false;
    std::uint32_t pushedGeneration = 0;
    bool knowsCar = false;
    CarAcoustics acoustics;
    std::unique_ptr<InputTables> input;
    int lastGear = 0;
    double clicks = 0.0;

    // Au fil audio.
    std::uint32_t cutsSeen = 0;
    SoundDriveFollower follower;
    SoundSetup incoming;
    GearboxSpec box;
    bool hasBox = false;

    void publishSetup(const SoundSetup& setup) {
        setups.write(setup);
        acoustics = setup.profile.car;
        knowsCar = true;
        pushedSetup = true;
        pushedGeneration = setup.generation;
    }

    /** Fil audio : ce que le fil du jeu a déposé depuis le dernier rendu. */
    void drain() {
        if (setups.read(incoming)) {
            sound->setProfile(incoming.profile);
            box = incoming.box;
            hasBox = incoming.hasBox;
        }
        // Le compte des sauts d'abord : la commande qui l'accompagne a été déposée avant lui.
        const std::uint32_t seen = cuts.load(std::memory_order_acquire);
        const bool cut = seen != cutsSeen;
        cutsSeen = seen;
        ListenerCommand command;
        if (listener.read(command)) {
            if (command.kind == 1) {
                sound->setListener(static_cast<Listener>(command.preset));
            } else if (command.kind == 2) {
                if (cut) command.pose.seconds = 0.0f;
                sound->setListenerPose(command.pose);
            }
        }
        SoundFrame frame;
        if (frames.read(frame)) follower.push(frame.drive, frame.time);
    }

    void follow(int n) {
        if (follower.empty()) return;
        sound->apply(follower.advance(static_cast<double>(n) / static_cast<double>(sampleRate)), hasBox ? &box : nullptr);
    }
};

struct revforge_car {
    revforge_car(const Powertrain* powertrain, int rate) : car(rate) {
        if (powertrain != nullptr) car.setPowertrain(*powertrain);
        if (car.hasSound()) view = std::make_unique<revforge_sound>(car);
    }

    Car car;
    std::unique_ptr<revforge_sound> view;
};

namespace revforge {

/** Pour le site (wasm/exports.cpp) et le C++ : la voiture derrière une poignée. */
Car& carOf(revforge_car* car) { return car->car; }

}  // namespace revforge

extern "C" {

// ── Versions et erreurs ──

uint32_t revforge_version(void) { return REVFORGE_VERSION; }
uint32_t revforge_abi_version(void) { return REVFORGE_ABI_VERSION; }
const char* revforge_version_string(void) { return "0.1.0"; }

const char* revforge_status_name(int32_t status) {
    switch (status) {
        case REVFORGE_OK: return "ok";
        case REVFORGE_ERROR_ARGUMENT: return "argument";
        case REVFORGE_ERROR_NOT_FOUND: return "not_found";
        case REVFORGE_ERROR_VERSION: return "version";
        case REVFORGE_ERROR_STATE: return "state";
        case REVFORGE_ERROR_MEMORY: return "memory";
        default: break;
    }
    if (status > 10 && status <= 18) {
        static const char* const kJson[] = {"json_syntax", "json_not_an_object", "json_missing_field", "json_wrong_type",
                                            "json_unknown_value", "json_not_an_integer", "json_out_of_range", "json_empty"};
        return kJson[status - 11];
    }
    return "unknown";
}

// ── Préréglages ──

int32_t revforge_preset_count(void) {
    std::size_t count = 0;
    presets(count);
    return static_cast<int32_t>(count);
}
const char* revforge_preset_id(int32_t index) { return presetAt(index) != nullptr ? presetAt(index)->id : nullptr; }
const char* revforge_preset_name(int32_t index) { return presetAt(index) != nullptr ? presetAt(index)->name : nullptr; }
const char* revforge_preset_description(int32_t index) { return presetAt(index) != nullptr ? presetAt(index)->description : nullptr; }

// ── La voiture ──

static revforge_car* createCar(const Powertrain* powertrain, int32_t rate, revforge_error* error) {
    if (rate < 0 || rate > 384000) {
        fail(error, REVFORGE_ERROR_ARGUMENT, "sample rate out of range (0 to 384000)");
        return nullptr;
    }
    revforge_car* car = new (std::nothrow) revforge_car(powertrain, rate);
    if (car == nullptr) fail(error, REVFORGE_ERROR_MEMORY, "out of memory");
    return car;
}

revforge_car* revforge_car_create(const char* preset_id, int32_t sample_rate, revforge_error* error) {
    clearError(error);
    return guarded(error, static_cast<revforge_car*>(nullptr), [&]() -> revforge_car* {
        if (preset_id == nullptr) return createCar(nullptr, sample_rate, error);
        Powertrain powertrain;
        if (powertrainOfPreset(preset_id, powertrain, error) != REVFORGE_OK) return nullptr;
        return createCar(&powertrain, sample_rate, error);
    });
}

revforge_car* revforge_car_create_json(const char* json, size_t length, int32_t sample_rate, revforge_error* error) {
    clearError(error);
    return guarded(error, static_cast<revforge_car*>(nullptr), [&]() -> revforge_car* {
        Powertrain powertrain;
        if (powertrainOfJson(json, length, powertrain, error) != REVFORGE_OK) return nullptr;
        return createCar(&powertrain, sample_rate, error);
    });
}

void revforge_car_destroy(revforge_car* car) { delete car; }

int32_t revforge_car_configure(revforge_car* car, const char* preset_id, revforge_error* error) {
    clearError(error);
    if (car == nullptr) return fail(error, REVFORGE_ERROR_ARGUMENT, "no car");
    return guarded(error, static_cast<int32_t>(REVFORGE_ERROR_MEMORY), [&]() -> int32_t {
        Powertrain powertrain;
        const int32_t status = powertrainOfPreset(preset_id, powertrain, error);
        if (status != REVFORGE_OK) return status;
        powertrain.car.windowsOpen = car->car.powertrain().car.windowsOpen;
        car->car.setPowertrain(powertrain);
        return REVFORGE_OK;
    });
}

int32_t revforge_car_configure_json(revforge_car* car, const char* json, size_t length, revforge_error* error) {
    clearError(error);
    if (car == nullptr) return fail(error, REVFORGE_ERROR_ARGUMENT, "no car");
    return guarded(error, static_cast<int32_t>(REVFORGE_ERROR_MEMORY), [&]() -> int32_t {
        Powertrain powertrain;
        const int32_t status = powertrainOfJson(json, length, powertrain, error);
        if (status != REVFORGE_OK) return status;
        car->car.setPowertrain(powertrain);
        return REVFORGE_OK;
    });
}

int32_t revforge_car_set_conditions(revforge_car* car, float ambient_c, int32_t altitude_m, int32_t start) {
    if (car == nullptr || start < REVFORGE_START_WARM || start > REVFORGE_START_TWO_HOURS || ambient_c < -60.0f || ambient_c > 60.0f ||
        altitude_m < -500 || altitude_m > 6000) {
        return REVFORGE_ERROR_ARGUMENT;
    }
    EngineConfig& e = car->car.powertrain().engine;
    e.ambientC = ambient_c;
    e.altitudeM = altitude_m;
    e.startTemp = static_cast<StartTemp>(start);
    car->car.applyPowertrain();
    return REVFORGE_OK;
}

uint32_t revforge_car_generation(const revforge_car* car) { return car != nullptr ? car->car.generation() : 0u; }

void revforge_car_set_driver(revforge_car* car, int32_t driver) {
    if (car != nullptr && driver >= REVFORGE_DRIVER_OFF && driver <= REVFORGE_DRIVER_AUTOPILOT) car->car.setDriver(static_cast<Driver>(driver));
}

void revforge_car_set_controls(revforge_car* car, float throttle, float brake, float clutch) {
    if (car == nullptr) return;
    const auto unit = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
    car->car.setControls(unit(throttle), unit(brake), unit(clutch));
}

void revforge_car_set_transmission(revforge_car* car, int32_t transmission) {
    if (car != nullptr) car->car.setManual(transmission == REVFORGE_TRANSMISSION_MANUAL);
}

void revforge_car_shift(revforge_car* car, int32_t direction) {
    if (car != nullptr && direction != 0) car->car.shift(direction > 0 ? 1 : -1);
}

void revforge_car_set_shift_mode(revforge_car* car, int32_t mode) {
    if (car != nullptr && mode >= 0 && mode < kShiftModes) car->car.setShiftMode(static_cast<ShiftMode>(mode));
}

void revforge_car_set_scenario(revforge_car* car, int32_t scenario) {
    if (car != nullptr && scenario >= 0 && scenario < kDriveScenarios) car->car.setScenario(static_cast<DriveScenario>(scenario));
}

void revforge_car_set_clutch_assist(revforge_car* car, int32_t assisted) {
    if (car != nullptr) car->car.setClutchAssist(assisted != 0);
}

void revforge_car_crank(revforge_car* car) {
    if (car != nullptr) car->car.crank();
}

void revforge_car_release_key(revforge_car* car) {
    if (car != nullptr) car->car.releaseKey();
}

void revforge_car_repair_gearbox(revforge_car* car) {
    if (car != nullptr) car->car.repairGearbox();
}

void revforge_car_step(revforge_car* car, double dt) {
    if (car != nullptr && dt > 0.0) car->car.step(dt);
}

int32_t revforge_car_get_state(const revforge_car* car, revforge_car_state* state) {
    if (car == nullptr || state == nullptr || state->size < 2 * sizeof(uint32_t)) return REVFORGE_ERROR_ARGUMENT;
    const Car& c = car->car;
    const DrivingModel& m = c.model();
    const Powertrain& p = c.powertrain();
    revforge_car_state s{};
    s.size = state->size;
    s.version = REVFORGE_CAR_STATE_VERSION;
    s.time_s = c.time();
    s.rpm = static_cast<float>(c.driver() == Driver::Off && p.electric ? 0.0 : m.rpm());
    s.idle_rpm = static_cast<float>(m.idleRpm());
    s.redline_rpm = static_cast<float>(m.redlineRpm());
    s.speed_ms = static_cast<float>(m.speedKmh() / 3.6);
    s.gear = m.gear();
    s.gears = m.gears();
    s.throttle = static_cast<float>(m.throttle());
    s.load = static_cast<float>(m.load());
    const double ambientPa = ambientAirOf(p.engine).pressurePa;
    if (!p.electric && m.supercharged()) s.boost_bar = static_cast<float>((m.supercharger().state().chargePa - ambientPa) / 1e5);
    else if (!p.electric && (m.twinTurbo() || p.engine.aspiration == Aspiration::Turbo)) s.boost_bar = static_cast<float>((m.turboState().chargePa - ambientPa) / 1e5);
    s.torque_nm = static_cast<float>(m.torqueNm());
    s.power_kw = static_cast<float>(m.powerKw());
    s.clutch = static_cast<float>(m.clutch());
    s.clutch_slip_kw = static_cast<float>(m.clutchSlipKw());
    s.wheel_rpm = static_cast<float>(m.wheelRpm());
    s.wheel_slip_ms = static_cast<float>(m.wheelSlip());
    if (!p.electric && (m.twinTurbo() || p.engine.aspiration == Aspiration::Turbo)) s.turbo_rpm = static_cast<float>(m.turboState().shaftOmega * 60.0 / (2.0 * kPi));
    s.coolant_c = static_cast<float>(m.thermal().coolantC());
    s.oil_c = static_cast<float>(m.thermal().oilC());
    s.battery_v = p.electric ? 0.0f : static_cast<float>(m.batteryVolts());
    s.starter_a = static_cast<float>(m.starterAmps());
    s.fuel_lph = static_cast<float>(m.consumption().fuelLph());
    s.level_dba = c.hasSound() ? c.sound().levelDbA() : 0.0f;
    std::uint32_t flags = 0;
    const bool turning = m.rpm() >= 0.5 * m.idleRpm();
    if (!p.electric && c.driver() != Driver::Off && !m.stalled() && !m.cranking() && turning) flags |= REVFORGE_STATE_RUNNING;
    if (m.cranking()) flags |= REVFORGE_STATE_CRANKING;
    if (m.stalled()) flags |= REVFORGE_STATE_STALLED;
    if (m.cut()) flags |= REVFORGE_STATE_CUT;
    if (m.shifting()) flags |= REVFORGE_STATE_SHIFTING;
    if (p.electric) flags |= REVFORGE_STATE_ELECTRIC;
    if (m.broken()) flags |= REVFORGE_STATE_BOX_BROKEN;
    if (m.startFailed()) flags |= REVFORGE_STATE_START_FAILED;
    if (m.lugging()) flags |= REVFORGE_STATE_LUGGING;
    s.flags = flags;
    // Seulement ce que l'appelant connaît : une structure plus ancienne, plus courte, reste juste.
    const std::size_t bytes = state->size < sizeof s ? state->size : sizeof s;
    std::memcpy(state, &s, bytes);
    state->size = static_cast<uint32_t>(bytes);
    return REVFORGE_OK;
}

void revforge_car_process(revforge_car* car, float* left, float* right, int32_t frames) {
    if (car == nullptr || left == nullptr || frames <= 0 || !car->car.hasSound()) return;
    car->car.process(left, right, frames);
    car->view->level.store(car->car.sound().levelDbA(), std::memory_order_relaxed);
}

void revforge_car_render(revforge_car* car, float* left, float* right, int32_t frames) {
    if (car == nullptr || left == nullptr || frames <= 0 || !car->car.hasSound()) return;
    car->car.render(left, right, frames);
    car->view->level.store(car->car.sound().levelDbA(), std::memory_order_relaxed);
}

revforge_sound* revforge_car_sound(revforge_car* car) { return car != nullptr ? car->view.get() : nullptr; }

size_t revforge_sound_frame_bytes(void) { return sizeof(BlobHeader) + sizeof(SoundFrame); }
size_t revforge_sound_setup_bytes(void) { return sizeof(BlobHeader) + sizeof(SoundSetup); }

size_t revforge_car_sound_frame(const revforge_car* car, void* out, size_t capacity) {
    if (car == nullptr) return 0;
    SoundFrame frame;
    frame.drive = car->car.soundDrive();
    frame.time = car->car.time();
    return writeBlob(kFrameMagic, frame, out, capacity);
}

size_t revforge_car_sound_setup(const revforge_car* car, void* out, size_t capacity) {
    if (car == nullptr || out == nullptr || capacity < revforge_sound_setup_bytes()) return 0;
    // La configuration pèse quelques kilo-octets : sur le tas plutôt que sur la pile, que le WebAssembly a petite.
    const std::unique_ptr<SoundSetup> setup = std::make_unique<SoundSetup>(setupOf(car->car));
    return writeBlob(kSetupMagic, *setup, out, capacity);
}

// ── Le son seul ──

static revforge_sound* createSound(const Powertrain* powertrain, int32_t rate, revforge_error* error) {
    if (rate < 8000 || rate > 384000) {
        fail(error, REVFORGE_ERROR_ARGUMENT, "sample rate out of range (8000 to 384000)");
        return nullptr;
    }
    revforge_sound* sound = new (std::nothrow) revforge_sound(rate);
    if (sound == nullptr) {
        fail(error, REVFORGE_ERROR_MEMORY, "out of memory");
        return nullptr;
    }
    if (powertrain == nullptr) return sound;
    // La configuration et les tables de `revforge_sound_set_input`, calculées ici, dans le fil qui crée.
    Memo memo;
    Powertrain p = *powertrain;
    p.engine.memo.memo = &memo;
    const std::unique_ptr<SoundSetup> setup = std::make_unique<SoundSetup>();
    setup->profile = p.profile();
    const Gearing gearing = gearingOf(p);
    setup->box = gearing.box;
    setup->hasBox = true;
    sound->publishSetup(*setup);
    sound->input = std::make_unique<InputTables>();
    InputTables& t = *sound->input;
    t.box = gearing.box;
    t.radiusM = wheelRadiusM(p.car);
    t.firings = p.electric ? 1 : p.engine.firingsPerTwoTurns();
    t.electric = p.electric;
    t.topRpm = 1.05 * static_cast<double>(setup->profile.redlineRpm > 0.0f ? setup->profile.redlineRpm : 7000.0f);
    for (int i = 0; i < InputTables::kTorquePoints; ++i) t.torqueNm[i] = torqueCurveNm(p, t.topRpm * i / (InputTables::kTorquePoints - 1));
    return sound;
}

revforge_sound* revforge_sound_create(const char* preset_id, int32_t sample_rate, revforge_error* error) {
    clearError(error);
    return guarded(error, static_cast<revforge_sound*>(nullptr), [&]() -> revforge_sound* {
        if (preset_id == nullptr) return createSound(nullptr, sample_rate, error);
        Powertrain powertrain;
        if (powertrainOfPreset(preset_id, powertrain, error) != REVFORGE_OK) return nullptr;
        return createSound(&powertrain, sample_rate, error);
    });
}

revforge_sound* revforge_sound_create_json(const char* json, size_t length, int32_t sample_rate, revforge_error* error) {
    clearError(error);
    return guarded(error, static_cast<revforge_sound*>(nullptr), [&]() -> revforge_sound* {
        Powertrain powertrain;
        if (powertrainOfJson(json, length, powertrain, error) != REVFORGE_OK) return nullptr;
        return createSound(&powertrain, sample_rate, error);
    });
}

void revforge_sound_destroy(revforge_sound* sound) {
    // Le son d'une voiture meurt avec elle.
    if (sound != nullptr && sound->car == nullptr) delete sound;
}

int32_t revforge_sound_push_car(revforge_sound* sound, const revforge_car* car) {
    if (sound == nullptr || car == nullptr) return REVFORGE_ERROR_ARGUMENT;
    if (sound->car != nullptr) return REVFORGE_ERROR_STATE;
    if (!sound->pushedSetup || sound->pushedGeneration != car->car.generation()) {
        const std::unique_ptr<SoundSetup> setup = std::make_unique<SoundSetup>(setupOf(car->car));
        sound->publishSetup(*setup);
    }
    SoundFrame frame;
    frame.drive = car->car.soundDrive();
    frame.time = car->car.time();
    sound->frames.write(frame);
    return REVFORGE_OK;
}

int32_t revforge_sound_push_frame(revforge_sound* sound, const void* bytes, size_t size) {
    if (sound == nullptr || bytes == nullptr) return REVFORGE_ERROR_ARGUMENT;
    if (sound->car != nullptr) return REVFORGE_ERROR_STATE;
    SoundFrame frame;
    if (!readBlob(kFrameMagic, bytes, size, frame)) return REVFORGE_ERROR_VERSION;
    sound->frames.write(frame);
    return REVFORGE_OK;
}

int32_t revforge_sound_push_setup(revforge_sound* sound, const void* bytes, size_t size) {
    if (sound == nullptr || bytes == nullptr) return REVFORGE_ERROR_ARGUMENT;
    if (sound->car != nullptr) return REVFORGE_ERROR_STATE;
    const std::unique_ptr<SoundSetup> setup = std::make_unique<SoundSetup>();
    if (!readBlob(kSetupMagic, bytes, size, *setup)) return REVFORGE_ERROR_VERSION;
    sound->publishSetup(*setup);
    return REVFORGE_OK;
}

int32_t revforge_sound_set_input(revforge_sound* sound, const revforge_sound_input* in) {
    if (sound == nullptr || in == nullptr || in->size < sizeof(revforge_sound_input)) return REVFORGE_ERROR_ARGUMENT;
    if (sound->car != nullptr || !sound->input) return REVFORGE_ERROR_STATE;
    const InputTables& t = *sound->input;
    const auto unit = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
    const bool cut = (in->flags & REVFORGE_INPUT_CUT) != 0;
    const bool cranking = (in->flags & REVFORGE_INPUT_CRANKING) != 0;
    const float rpm = in->rpm > 0.0f ? in->rpm : 0.0f;
    SoundFrame frame;
    SoundDrive& d = frame.drive;
    d.rpm = rpm;
    d.hasDrive = true;
    d.load = unit(in->load);
    d.boost = unit(in->boost);
    d.cut = cut;
    d.cranking = cranking;
    d.throttle = in->throttle < 0.0f ? -1.0f : unit(in->throttle);
    d.starterPowered = cranking;
    d.starterMeshed = cranking;
    d.roadSpeedMs = in->speed_ms;
    d.roadSlipMs = in->wheel_slip_ms;
    // La boîte : ses arbres d'après le régime, la vitesse et le rapport ; son couple d'après la charge.
    const int gears = t.box.gears;
    if (in->gear >= -1 && in->gear <= gears) {
        d.hasGearbox = true;
        GearboxDrive& g = d.gearbox;
        const double engineOmega = rpm * 2.0 * kPi / 60.0;
        const double clutch = unit(in->clutch);
        const double ratio = in->gear > 0 ? t.box.boxRatio[static_cast<std::size_t>(in->gear - 1)] : (in->gear < 0 ? t.box.reverseRatio : 0.0);
        const double final = t.box.finalDrive > 0.0 ? t.box.finalDrive : 1.0;
        const double output = (in->speed_ms + in->wheel_slip_ms) / t.radiusM * final;
        g.outputOmega = static_cast<float>(output);
        g.inputOmega = static_cast<float>(t.electric ? engineOmega : (ratio > 0.0 ? output * ratio : engineOmega * clutch));
        const double full = t.torqueAt(rpm);
        const double drive = cut || d.load <= 0.0f ? -0.15 * full : static_cast<double>(d.load) * full;
        g.torqueNm = static_cast<float>(in->gear != 0 ? drive * clutch : 0.0);
        g.firings = t.firings;
        g.gear = in->gear;
        g.running = rpm > 300.0f && !cut && !cranking && !t.electric;
        g.pedal = static_cast<float>(1.0 - clutch);
        if (in->gear != sound->lastGear) sound->clicks += 1.0;
        sound->lastGear = in->gear;
        g.selectorClicks = sound->clicks;
    }
    frame.time = in->time_s;
    sound->frames.write(frame);
    return REVFORGE_OK;
}

void revforge_sound_set_volume(revforge_sound* sound, float volume) {
    if (sound != nullptr) sound->sound->setVolume(volume < 0.0f ? 0.0f : volume);
}

void revforge_sound_set_listener(revforge_sound* sound, int32_t listener) {
    if (sound == nullptr || listener < REVFORGE_LISTENER_OUTSIDE || listener > REVFORGE_LISTENER_PIPE) return;
    if (sound->car != nullptr) {
        sound->sound->setListener(static_cast<Listener>(listener));
        return;
    }
    ListenerCommand command;
    command.kind = 1;
    command.preset = listener;
    sound->listener.write(command);
}

void revforge_sound_set_listener_pose(revforge_sound* sound, const revforge_listener_pose* pose) {
    if (sound == nullptr || pose == nullptr || pose->size < sizeof(revforge_listener_pose)) return;
    const ListenerPose converted = poseOf(*pose);
    if (sound->car != nullptr) {
        sound->sound->setListenerPose(converted);
        return;
    }
    ListenerCommand command;
    command.kind = 2;
    command.pose = converted;
    sound->listener.write(command);
    // Un saut ne doit pas se perdre si une autre pose le suit avant le rendu.
    if (converted.seconds <= 0.0f) sound->cuts.fetch_add(1, std::memory_order_acq_rel);
}

void revforge_sound_render(revforge_sound* sound, float* left, float* right, int32_t frames) {
    if (sound == nullptr || left == nullptr || frames <= 0) return;
    if (sound->car != nullptr) {
        sound->car->render(left, right, frames);
        sound->level.store(sound->sound->levelDbA(), std::memory_order_relaxed);
        return;
    }
    sound->drain();
    for (int done = 0; done < frames;) {
        const int n = frames - done < kRenderSlice ? frames - done : kRenderSlice;
        sound->follow(n);
        if (right != nullptr) sound->sound->renderStereo(left + done, right + done, n);
        else sound->sound->render(left + done, n);
        done += n;
    }
    sound->level.store(sound->sound->levelDbA(), std::memory_order_relaxed);
}

void revforge_sound_render_sources(revforge_sound* sound, float* const* sources, int32_t frames) {
    if (sound == nullptr || sources == nullptr || frames <= 0) return;
    if (sound->car != nullptr) {
        sound->car->renderSources(sources, frames);
        return;
    }
    sound->drain();
    float* slice[REVFORGE_SOURCES];
    for (int done = 0; done < frames;) {
        const int n = frames - done < kRenderSlice ? frames - done : kRenderSlice;
        sound->follow(n);
        for (int k = 0; k < REVFORGE_SOURCES; ++k) slice[k] = sources[k] != nullptr ? sources[k] + done : nullptr;
        sound->sound->renderSources(slice, n);
        done += n;
    }
}

int32_t revforge_sound_source_position(const revforge_sound* sound, int32_t source, float out_xyz[3]) {
    if (sound == nullptr || out_xyz == nullptr || source < 0 || source >= REVFORGE_SOURCES) return REVFORGE_ERROR_ARGUMENT;
    const CarAcoustics* car = nullptr;
    if (sound->car != nullptr) car = &sound->car->profile().car;
    else if (sound->knowsCar) car = &sound->acoustics;
    if (car == nullptr) return REVFORGE_ERROR_STATE;
    const Point3& at = car->sources[static_cast<std::size_t>(source)].at;
    out_xyz[0] = at.x;
    out_xyz[1] = at.y;
    out_xyz[2] = at.z;
    return REVFORGE_OK;
}

float revforge_sound_level_dba(const revforge_sound* sound) { return sound != nullptr ? sound->level.load(std::memory_order_relaxed) : 0.0f; }

float revforge_tone_gain(float heard_dba) { return toneGainOf(heard_dba); }

}  // extern "C"
