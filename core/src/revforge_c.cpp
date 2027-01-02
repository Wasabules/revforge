// L'interface C publique (revforge.h) : des poignées sur `Car`, `EngineSound`, `Vehicle` et les sols du châssis de référence, sans
// état global.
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
#include "revforge/chassis.hpp"
#include "revforge/mailbox.hpp"
#include "revforge/memo.hpp"
#include "revforge/preset_reader.hpp"
#include "revforge/presets.hpp"
#include "revforge/proving_ground.hpp"
#include "revforge/steering_assist.hpp"
#include "revforge/two_stroke.hpp"
#include "revforge/vehicle.hpp"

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

// Les décalages que lisent packages/revforge (index.js, worklet.js, index.d.ts) et tools/check_library.mjs : à changer ensemble.
static_assert(sizeof(revforge_car_state) == 120 && offsetof(revforge_car_state, time_s) == 8 && offsetof(revforge_car_state, rpm) == 16 &&
              offsetof(revforge_car_state, gear) == 32 && offsetof(revforge_car_state, level_dba) == 100 && offsetof(revforge_car_state, flags) == 104 &&
              offsetof(revforge_car_state, car_speed_ms) == 108 && offsetof(revforge_car_state, selector) == 112);
// Les roues d'un hôte.
static_assert(sizeof(revforge_host_wheel) == 56 && sizeof(revforge_wheels_step) == 280 && offsetof(revforge_wheels_step, dt) == 8 &&
              offsetof(revforge_wheels_step, throttle) == 40 && offsetof(revforge_wheels_step, wheels) == 56);
static_assert(sizeof(revforge_wheel_torque) == 40 && sizeof(revforge_wheel_torques) == 184 && offsetof(revforge_wheel_torques, wheels) == 24);
// Le véhicule.
static_assert(sizeof(revforge_body_state) == 104 && offsetof(revforge_body_state, orientation) == 24 && offsetof(revforge_body_state, velocity) == 56 &&
              offsetof(revforge_body_state, angular_velocity) == 80);
static_assert(sizeof(revforge_vehicle_mount) == 368 && offsetof(revforge_vehicle_mount, sprung_mass_kg) == 16 && offsetof(revforge_vehicle_mount, attachment) == 56 &&
              offsetof(revforge_vehicle_mount, ray_length_m) == 176 && offsetof(revforge_vehicle_mount, axle_x_m) == 200 &&
              offsetof(revforge_vehicle_mount, max_steer_rad) == 280 && offsetof(revforge_vehicle_mount, acoustic_offset) == 296 &&
              offsetof(revforge_vehicle_mount, body_length_m) == 320 && offsetof(revforge_vehicle_mount, seat) == 344);
static_assert(sizeof(revforge_ground_contact) == 96 && offsetof(revforge_ground_contact, point) == 16 && offsetof(revforge_ground_contact, grip) == 88);
static_assert(sizeof(revforge_vehicle_controls) == 40 && offsetof(revforge_vehicle_controls, flags) == 32);
static_assert(sizeof(revforge_vehicle_input) == 592 && offsetof(revforge_vehicle_input, body) == 16 && offsetof(revforge_vehicle_input, gravity) == 120 &&
              offsetof(revforge_vehicle_input, controls) == 168 && offsetof(revforge_vehicle_input, ground) == 208);
static_assert(sizeof(revforge_wheel_state) == 264 && offsetof(revforge_wheel_state, spin_angle) == 72 && offsetof(revforge_wheel_state, load_n) == 136 &&
              offsetof(revforge_wheel_state, peak_force_x) == 160 && offsetof(revforge_wheel_state, travel_m) == 192 &&
              offsetof(revforge_wheel_state, brake_pressure) == 240 && offsetof(revforge_wheel_state, contact) == 248);
static_assert(sizeof(revforge_rider_state) == 88 && offsetof(revforge_vehicle_output, rider) == 1280 && offsetof(revforge_rider_state, flags) == 80);
static_assert(sizeof(revforge_vehicle_output) == 1368 && offsetof(revforge_vehicle_output, force) == 16 && offsetof(revforge_vehicle_output, body) == 64 &&
              offsetof(revforge_vehicle_output, acceleration) == 168 && offsetof(revforge_vehicle_output, steering_wheel_rad) == 216 &&
              offsetof(revforge_vehicle_output, wheels) == 224);
static_assert(sizeof(revforge_sound_input) == 48 && offsetof(revforge_sound_input, time_s) == 8 && offsetof(revforge_sound_input, gear) == 32 &&
              offsetof(revforge_sound_input, wheel_slip_ms) == 44);
static_assert(sizeof(revforge_listener_pose) == 56 && offsetof(revforge_listener_pose, forward) == 16 && offsetof(revforge_listener_pose, seconds) == 40 && offsetof(revforge_listener_pose, time) == 48);
static_assert(sizeof(revforge_error) == 268 && offsetof(revforge_error, message) == 12);

// Les pistes sèches : une par `Source`, dans le même ordre (engine_config.hpp).
static_assert(REVFORGE_SOURCES == kSources && REVFORGE_SOURCE_ROAD == static_cast<int>(Source::Road) &&
              REVFORGE_SOURCE_WHEEL_FRONT_LEFT == static_cast<int>(Source::WheelFrontLeft) && REVFORGE_SOURCE_WHEEL_REAR_RIGHT == static_cast<int>(Source::WheelRearRight));
static_assert(REVFORGE_MIX_PARTS == kMixParts && REVFORGE_MIX_EXHAUST == static_cast<int>(MixPart::Exhaust) && REVFORGE_MIX_TURBO == static_cast<int>(MixPart::Turbo) &&
              REVFORGE_MIX_TRANSMISSION == static_cast<int>(MixPart::Transmission) && REVFORGE_MIX_WIND == static_cast<int>(MixPart::Wind));
// Les énumérations que recopient les constantes de revforge.h, et packages/revforge après elles.
static_assert(REVFORGE_WHEELS == kWheels && REVFORGE_WHEEL_FRONT_LEFT == kFrontLeft && REVFORGE_WHEEL_FRONT_RIGHT == kFrontRight &&
              REVFORGE_WHEEL_REAR_LEFT == kRearLeft && REVFORGE_WHEEL_REAR_RIGHT == kRearRight);
static_assert(REVFORGE_DRIVER_EXTERNAL_WHEELS == static_cast<int>(Driver::ExternalWheels));
static_assert(REVFORGE_SELECTOR_DRIVE == static_cast<int>(Selector::Drive) && REVFORGE_SELECTOR_NEUTRAL == static_cast<int>(Selector::Neutral) &&
              REVFORGE_SELECTOR_REVERSE == static_cast<int>(Selector::Reverse));
static_assert(REVFORGE_WHEEL_LINK_TYRE == static_cast<int>(WheelLink::Tyre) && REVFORGE_WHEEL_LINK_TORQUE == static_cast<int>(WheelLink::Torque));
static_assert(REVFORGE_GROUNDS == kGrounds && REVFORGE_GROUND_ASPHALT == static_cast<int>(Ground::Asphalt) &&
              REVFORGE_GROUND_RUMBLE_STRIP == static_cast<int>(Ground::RumbleStrip) && REVFORGE_GROUND_KERB == static_cast<int>(Ground::Kerb) &&
              REVFORGE_GROUND_GRASS == static_cast<int>(Ground::Grass) && REVFORGE_GROUND_GRAVEL == static_cast<int>(Ground::Gravel) &&
              REVFORGE_GROUND_GRAVEL_TRAP == static_cast<int>(Ground::GravelTrap) && REVFORGE_GROUND_SMOOTH_FLOOR == static_cast<int>(Ground::SmoothFloor));
static_assert(REVFORGE_BODY_CITY == static_cast<int>(Body::City) && REVFORGE_BODY_COMPACT == static_cast<int>(Body::Compact) &&
              REVFORGE_BODY_COUPE == static_cast<int>(Body::Coupe) && REVFORGE_BODY_SUPERCAR == static_cast<int>(Body::Supercar) &&
              REVFORGE_BODY_VAN == static_cast<int>(Body::Van) && REVFORGE_BODY_RETRO == static_cast<int>(Body::Retro) &&
              REVFORGE_BODY_MOTORCYCLE == static_cast<int>(Body::Motorcycle) && REVFORGE_BODY_FORMULA == static_cast<int>(Body::Formula) &&
              REVFORGE_BODY_SCOOTER == static_cast<int>(Body::Scooter) && REVFORGE_BODY_SEDAN == static_cast<int>(Body::Sedan));
static_assert(REVFORGE_TYRE_TOURING == static_cast<int>(TyreGrade::Touring) && REVFORGE_TYRE_SUMMER == static_cast<int>(TyreGrade::Summer) &&
              REVFORGE_TYRE_SPORT == static_cast<int>(TyreGrade::Sport) && REVFORGE_TYRE_SEMISLICK == static_cast<int>(TyreGrade::SemiSlick) &&
              REVFORGE_TYRE_DRAG == static_cast<int>(TyreGrade::Drag) && REVFORGE_TYRE_SLICK == static_cast<int>(TyreGrade::Slick));

static_assert(std::is_trivially_copyable_v<SoundFrame>, "un état passe en octets");
static_assert(std::is_trivially_copyable_v<SoundSetup>, "une configuration passe en octets");
// Les octets du mode découplé (712 et 2168 avec leur en-tête, en natif comme en WebAssembly) : un état du son porte aussi les quatre
// roues des sons du châssis (`SoundDrive::chassis`). Changer `SoundDrive`, `ChassisWheel`, `EngineProfile` ou `GearboxSpec` change ces
// tailles, donc les octets échangés : incrémenter REVFORGE_ABI_VERSION, puis mettre ces nombres à jour (et docs/integration.md).
static_assert(sizeof(SoundFrame) == 696 && sizeof(SoundSetup) == 2152, "les octets du mode découplé ont changé : REVFORGE_ABI_VERSION");

/** Une commande d'écoute : une position toute prête, ou une pose de jeu. */
struct ListenerCommand {
    int kind = 0;  // 1 : toute prête, 2 : pose
    int preset = 0;
    std::uint32_t order = 0;  // l'ordre où le jeu les a données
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

/** Une voiture d'un fichier JSON, avec ce que seule la brique véhicule lit (pneus et aides). */
int32_t carFileOfJson(const char* json, std::size_t length, CarFile& out, revforge_error* error) {
    if (json == nullptr) return fail(error, REVFORGE_ERROR_ARGUMENT, "no JSON text");
    const ReadResult read = readCar(std::string_view(json, length), out);
    if (!read.ok()) return fail(error, statusOf(read.error), read.message, read.line, read.column);
    coherentTwoStroke(out.powertrain.engine);
    return REVFORGE_OK;
}

double unitOf(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }

// ── Du C au C++ et retour, pour le véhicule ──

Vec3 vec3Of(const double v[3]) { return {v[0], v[1], v[2]}; }
void copy3(const Vec3& v, double out[3]) {
    out[0] = v.x;
    out[1] = v.y;
    out[2] = v.z;
}

RigidState rigidOf(const revforge_body_state& b) {
    RigidState r;
    r.position = vec3Of(b.position);
    const double* q = b.orientation;
    // Un quaternion nul (une structure remise à zéro) : la caisse droite.
    r.orientation = q[0] == 0.0 && q[1] == 0.0 && q[2] == 0.0 && q[3] == 0.0 ? Quat{} : Quat{q[0], q[1], q[2], q[3]};
    r.velocity = vec3Of(b.velocity);
    r.angularVelocity = vec3Of(b.angular_velocity);
    return r;
}

revforge_body_state bodyOf(const RigidState& r) {
    revforge_body_state b{};
    copy3(r.position, b.position);
    b.orientation[0] = r.orientation.w;
    b.orientation[1] = r.orientation.x;
    b.orientation[2] = r.orientation.y;
    b.orientation[3] = r.orientation.z;
    copy3(r.velocity, b.velocity);
    copy3(r.angularVelocity, b.angular_velocity);
    return b;
}

VehicleControls controlsOf(const revforge_vehicle_controls* c) {
    VehicleControls v;
    if (c == nullptr) return v;
    v.steeringWheelRad = c->steering_wheel_rad;
    v.throttle = unitOf(c->throttle);
    v.brake = unitOf(c->brake);
    v.handbrake = unitOf(c->handbrake);
    v.ignitionOff = (c->flags & REVFORGE_CONTROL_IGNITION_OFF) != 0;
    return v;
}

GroundContact contactOf(const revforge_ground_contact& c) {
    GroundContact g;
    g.hit = c.hit != 0;
    g.distanceM = c.distance_m;
    g.point = vec3Of(c.point);
    const Vec3 n = vec3Of(c.normal);
    g.normal = n.x == 0.0 && n.y == 0.0 && n.z == 0.0 ? Vec3{0.0, 0.0, 1.0} : n;
    g.velocity = vec3Of(c.velocity);
    g.surface = c.surface >= 0 && c.surface < kGrounds ? static_cast<Ground>(c.surface) : Ground::Asphalt;
    g.grip = c.grip > 0.0 ? c.grip : 1.0;
    return g;
}

revforge_ground_contact contactOut(const GroundContact& g) {
    revforge_ground_contact c{};
    c.hit = g.hit ? 1 : 0;
    c.surface = static_cast<int32_t>(g.surface);
    c.distance_m = g.distanceM;
    copy3(g.point, c.point);
    copy3(g.normal, c.normal);
    copy3(g.velocity, c.velocity);
    c.grip = g.grip;
    return c;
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

/**
 * L'état d'un modèle de conduite, lu d'un coup : une voiture (`revforge_car_get_state`) ou un véhicule. `off` : le contact est coupé par
 * le conducteur. Seulement ce que l'appelant connaît : une structure plus ancienne, plus courte, reste juste.
 */
int32_t writeCarState(const DrivingModel& m, const Powertrain& p, double time, float level, bool off, revforge_car_state& state) {
    revforge_car_state s{};
    s.size = state.size;
    s.version = REVFORGE_CAR_STATE_VERSION;
    s.time_s = time;
    s.rpm = static_cast<float>(off && p.electric ? 0.0 : m.rpm());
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
    s.level_dba = level;
    std::uint32_t flags = 0;
    const bool turning = m.rpm() >= 0.5 * m.idleRpm();
    if (!p.electric && !off && !m.stalled() && !m.cranking() && turning) flags |= REVFORGE_STATE_RUNNING;
    if (m.cranking()) flags |= REVFORGE_STATE_CRANKING;
    if (m.stalled()) flags |= REVFORGE_STATE_STALLED;
    if (m.cut()) flags |= REVFORGE_STATE_CUT;
    if (m.shifting()) flags |= REVFORGE_STATE_SHIFTING;
    if (p.electric) flags |= REVFORGE_STATE_ELECTRIC;
    if (m.broken()) flags |= REVFORGE_STATE_BOX_BROKEN;
    if (m.startFailed()) flags |= REVFORGE_STATE_START_FAILED;
    if (m.lugging()) flags |= REVFORGE_STATE_LUGGING;
    if (m.wheelsAttached()) flags |= REVFORGE_STATE_WHEELS;
    if (m.reversing()) flags |= REVFORGE_STATE_REVERSING;
    s.flags = flags;
    // Version 2 : la vitesse signée de la caisse, et le levier.
    s.car_speed_ms = static_cast<float>(m.wheelsAttached() ? m.carSpeedMs() : m.speedKmh() / 3.6);
    s.selector = static_cast<int32_t>(m.selector());
    const std::size_t bytes = state.size < sizeof s ? state.size : sizeof s;
    std::memcpy(&state, &s, bytes);
    state.size = static_cast<uint32_t>(bytes);
    return REVFORGE_OK;
}

ListenerPose poseOf(const revforge_listener_pose& p) {
    ListenerPose pose;
    pose.at = {p.position[0], p.position[1], p.position[2]};
    pose.forward = {p.forward[0], p.forward[1], p.forward[2]};
    pose.up = {p.up[0], p.up[1], p.up[2]};
    pose.seconds = p.seconds;
    // Le champ ajouté ensuite : un appelant plus ancien ne le donne pas.
    if (p.size >= offsetof(revforge_listener_pose, time) + sizeof p.time && std::isfinite(p.time)) pose.time = p.time;
    return pose;
}

}  // namespace

/**
 * Un son : le sien (`revforge_sound_create`), nourri depuis un autre fil par des boîtes aux lettres, ou celui d'une voiture
 * (`revforge_car_sound`), qui vit dans son fil et reçoit tout tout de suite.
 */
struct revforge_sound {
    explicit revforge_sound(int rate) : sampleRate(static_cast<float>(rate)), owned(std::make_unique<EngineSound>(rate)), sound(owned.get()) { owned->reachFar(); }
    revforge_sound(Car& parent) : sampleRate(parent.sampleRate()), sound(&parent.sound()), car(&parent) {}

    float sampleRate;
    std::unique_ptr<EngineSound> owned;
    EngineSound* sound;
    Car* car = nullptr;
    std::atomic<float> level{0.0f};
    std::atomic<std::uint32_t> pops{0};
    std::atomic<float> popForce{0.0f};

    /** Ce qu'on lit de partout, après chaque rendu. La force avant le compte : qui voit le nouveau compte lit sa force. */
    void publish(const revforge::EngineSound& from) {
        level.store(from.levelDbA(), std::memory_order_relaxed);
        popForce.store(from.lastPopForce(), std::memory_order_relaxed);
        pops.store(from.pops(), std::memory_order_release);
    }

    // Du fil du jeu vers le fil audio.
    Mailbox<SoundFrame> frames;
    Mailbox<SoundSetup> setups;
    Mailbox<ListenerCommand> listener;
    std::atomic<std::uint32_t> cuts{0};
    // Les places datées : toutes comptent, pas seulement la dernière. Un anneau à un écrivain et un lecteur.
    static constexpr std::uint32_t kPlaces = 32;
    std::array<ListenerCommand, kPlaces> places;
    std::atomic<std::uint32_t> placesIn{0}, placesOut{0};

    // Au fil du jeu.
    std::uint32_t listenerOrder = 0;
    bool missedCut = false;
    bool pushedSetup = false;
    std::uint32_t pushedGeneration = 0;
    // La voiture ou le véhicule dont vient la configuration envoyée : une autre poignée renvoie la sienne, même génération.
    const void* pushedSource = nullptr;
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
        bool waiting = listener.read(command);
        const auto listen = [&] {
            waiting = false;
            if (command.kind == 1) {
                sound->setListener(static_cast<Listener>(command.preset));
            } else if (command.kind == 2) {
                if (cut) command.pose.seconds = 0.0f;
                sound->setListenerPose(command.pose);
            }
        };
        const std::uint32_t last = placesIn.load(std::memory_order_acquire);
        for (std::uint32_t at = placesOut.load(std::memory_order_relaxed); at != last; ++at) {
            const ListenerCommand& place = places[at % kPlaces];
            // Dans l'ordre où le jeu les a donnés.
            if (waiting && static_cast<std::int32_t>(place.order - command.order) > 0) listen();
            sound->setListenerPose(place.pose);
        }
        placesOut.store(last, std::memory_order_release);
        if (waiting) listen();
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

/**
 * Un véhicule (vehicle.hpp) : la brique, ses aides de manette, sa configuration du son, et ce que l'interface garde d'une configuration à
 * l'autre (boîte, levier). Son mémo est le sien.
 */
struct revforge_vehicle {
    std::unique_ptr<Memo> memo = std::make_unique<Memo>();
    Powertrain powertrain;
    TyreGrade grade = TyreGrade::Touring;
    std::unique_ptr<Vehicle> vehicle;
    EngineProfile profile;
    SteeringAssist assist;
    // Réutilisée d'un pas à l'autre : un pas n'alloue rien.
    VehicleInput input;
    double time = 0.0;
    double steeringWheel = 0.0;
    std::uint32_t generation = 0;
    std::uint32_t aids = REVFORGE_AIDS_ALL;
    bool manual = false;
    bool clutchAssist = true;
    bool clutchFoot = false;
    ShiftMode shiftMode = ShiftMode::Normal;
    Selector selector = Selector::Drive;
    double counterEngageMs = 0.0;

    /** La voiture : sa carrosserie (`REVFORGE_BODY_CAR` : la sienne) et ses pneus (`REVFORGE_TYRE_BODY` : ceux du fichier, ou de la carrosserie). */
    void build(const Powertrain& given, const CarFile::Vehicle& file, int32_t body, int32_t tyre) {
        powertrain = given;
        if (body >= 0) powertrain.car.body = static_cast<Body>(body);
        powertrain.engine.memo.memo = memo.get();
        grade = tyre >= 0 ? static_cast<TyreGrade>(tyre) : (file.hasTyre ? file.tyre : powertrain.car.tyre != TyreGrade::Touring ? powertrain.car.tyre : chassisChoiceOf(powertrain.car.body).grade);
        profile = powertrain.profile();
        vehicle = std::make_unique<Vehicle>(powertrain, chassisSpecOf(powertrain, grade), memo.get());
        applyAids();
        ++generation;
    }

    /** Une autre voiture, posée à l'arrêt là où était la caisse, dans son cap ; la boîte et les aides restent réglées. */
    void rebuild(const Powertrain& given, const CarFile::Vehicle& file, int32_t body, int32_t tyre) {
        const RigidState was = vehicle->output().end;
        const double ride = vehicle->rideHeightM();
        build(given, file, body, tyre);
        RigidState at;
        at.position = {was.position.x, was.position.y, was.position.z - ride + vehicle->rideHeightM()};
        at.orientation = quatFromAxisAngle({0.0, 0.0, 1.0}, headingOf(was.orientation));
        vehicle->place(at);
        DrivingModel& m = vehicle->model();
        m.setManual(manual);
        m.setClutchAssist(clutchAssist);
        m.setClutchFoot(clutchFoot);
        m.setShiftMode(shiftMode);
        m.setSelector(selector);
        m.setCounterEngage(counterEngageMs);
        assist.reset();
    }

    void applyAids() {
        VehicleAids a;
        a.abs = (aids & REVFORGE_AID_ABS) != 0;
        a.tractionBrakes = (aids & REVFORGE_AID_TRACTION) != 0;
        a.stability = (aids & REVFORGE_AID_STABILITY) != 0;
        vehicle->setAids(a);
    }

    SoundSetup setup() const {
        SoundSetup s;
        s.profile = profile;
        s.box = vehicle->model().box();
        s.hasBox = true;
        s.generation = generation;
        return s;
    }
};

/**
 * Un sol du châssis de référence : un plan (`FlatGround`) ou une carte de hauteurs (`HeightGround`), et des bandes d'autres revêtements
 * posées par-dessus, la dernière l'emportant.
 */
struct revforge_terrain final : public Terrain {
    static constexpr int kMaxPatches = 32;
    struct Patch {
        double x0, x1, y0, y1;
        Ground surface;
    };

    explicit revforge_terrain(Ground ground) : surface(ground) {}

    Ground surface;
    std::unique_ptr<FlatGround> flat;
    std::unique_ptr<HeightGround> map;
    int nx = 0;
    int ny = 0;
    std::array<Patch, kMaxPatches> patches{};
    int patchCount = 0;

    double heightAt(double x, double y) const { return flat ? flat->heightAt(x) : map->heightAt(x, y); }

    Ground surfaceAt(double x, double y) const {
        Ground g = surface;
        for (int i = 0; i < patchCount; ++i) {
            const Patch& p = patches[static_cast<std::size_t>(i)];
            if (x >= p.x0 && x <= p.x1 && y >= p.y0 && y <= p.y1) g = p.surface;
        }
        return g;
    }

    GroundContact probe(const Vec3& origin, const Vec3& direction, double reach) const override {
        GroundContact g = flat ? flat->probe(origin, direction, reach) : map->probe(origin, direction, reach);
        if (g.hit) g.surface = surfaceAt(g.point.x, g.point.y);
        return g;
    }
};

namespace revforge {

/** Pour le site (wasm/exports.cpp) et le C++ : la voiture derrière une poignée. */
Car& carOf(revforge_car* car) { return car->car; }

}  // namespace revforge

extern "C" {

// ── Versions et erreurs ──

uint32_t revforge_version(void) { return REVFORGE_VERSION; }
uint32_t revforge_abi_version(void) { return REVFORGE_ABI_VERSION; }
const char* revforge_version_string(void) { return "0.2.0"; }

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

void revforge_car_select_gear(revforge_car* car, int32_t gear) {
    if (car != nullptr) car->car.selectGear(gear);
}

void revforge_car_set_clutch_foot(revforge_car* car, int32_t foot) {
    if (car != nullptr) car->car.setClutchFoot(foot != 0);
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
    return writeCarState(c.model(), c.powertrain(), c.time(), c.hasSound() ? c.sound().levelDbA() : 0.0f, c.driver() == Driver::Off, *state);
}

void revforge_car_process(revforge_car* car, float* left, float* right, int32_t frames) {
    if (car == nullptr || left == nullptr || frames <= 0 || !car->car.hasSound()) return;
    car->car.process(left, right, frames);
    car->view->publish(car->car.sound());
}

void revforge_car_render(revforge_car* car, float* left, float* right, int32_t frames) {
    if (car == nullptr || left == nullptr || frames <= 0 || !car->car.hasSound()) return;
    car->car.render(left, right, frames);
    car->view->publish(car->car.sound());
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
    if (!sound->pushedSetup || sound->pushedGeneration != car->car.generation() || sound->pushedSource != car) {
        const std::unique_ptr<SoundSetup> setup = std::make_unique<SoundSetup>(setupOf(car->car));
        sound->publishSetup(*setup);
        sound->pushedSource = car;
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
    sound->pushedSource = nullptr;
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

void revforge_sound_set_mix(revforge_sound* sound, int32_t part, float gain) {
    if (sound != nullptr && part >= 0 && part < REVFORGE_MIX_PARTS) sound->sound->setMix(static_cast<MixPart>(part), gain);
}

void revforge_sound_set_perspective(revforge_sound* sound, float share) {
    if (sound != nullptr) sound->sound->setPerspective(share);
}

void revforge_sound_set_detail(revforge_sound* sound, int32_t detail) {
    if (sound != nullptr && detail >= 0 && detail < REVFORGE_DETAILS) sound->sound->setDetail(static_cast<revforge::Detail>(detail));
}

void revforge_sound_set_listener(revforge_sound* sound, int32_t listener) {
    if (sound == nullptr || listener < REVFORGE_LISTENER_OUTSIDE || listener > REVFORGE_LISTENER_MIC) return;
    if (sound->car != nullptr) {
        sound->sound->setListener(static_cast<Listener>(listener));
        return;
    }
    ListenerCommand command;
    command.kind = 1;
    command.preset = listener;
    command.order = ++sound->listenerOrder;
    sound->listener.write(command);
}

void revforge_sound_set_listener_pose(revforge_sound* sound, const revforge_listener_pose* pose) {
    if (sound == nullptr || pose == nullptr || pose->size < offsetof(revforge_listener_pose, seconds) + sizeof(float)) return;
    const ListenerPose converted = poseOf(*pose);
    if (sound->car != nullptr) {
        sound->sound->setListenerPose(converted);
        return;
    }
    ListenerCommand command;
    command.kind = 2;
    command.pose = converted;
    command.order = ++sound->listenerOrder;
    if (converted.time > 0.0) {
        const std::uint32_t at = sound->placesIn.load(std::memory_order_relaxed);
        if (at - sound->placesOut.load(std::memory_order_acquire) >= revforge_sound::kPlaces) {
            // Personne ne rend (un son en pause) : les places en trop se perdent, pas le saut qu'elles portaient.
            sound->missedCut = true;
            return;
        }
        if (sound->missedCut) command.pose.seconds = 0.0f;
        sound->missedCut = false;
        sound->places[at % revforge_sound::kPlaces] = command;
        sound->placesIn.store(at + 1, std::memory_order_release);
        return;
    }
    sound->listener.write(command);
    // Un saut ne doit pas se perdre si une autre pose le suit avant le rendu.
    if (converted.seconds <= 0.0f) sound->cuts.fetch_add(1, std::memory_order_acq_rel);
}

static void renderSound(revforge_sound* sound, float* left, float* right, float* around, int32_t frames) {
    if (sound == nullptr || left == nullptr || frames <= 0) return;
    if (sound->car != nullptr) {
        sound->car->render(left, right, frames, around);
        sound->publish(*sound->sound);
        return;
    }
    sound->drain();
    for (int done = 0; done < frames;) {
        const int n = frames - done < kRenderSlice ? frames - done : kRenderSlice;
        sound->follow(n);
        if (right != nullptr) sound->sound->renderStereo(left + done, right + done, n, around != nullptr ? around + done : nullptr);
        else sound->sound->render(left + done, n);
        done += n;
    }
    sound->publish(*sound->sound);
}

void revforge_sound_render(revforge_sound* sound, float* left, float* right, int32_t frames) { renderSound(sound, left, right, nullptr, frames); }

void revforge_sound_render_around(revforge_sound* sound, float* left, float* right, float* around, int32_t frames) {
    if (right != nullptr && around != nullptr) renderSound(sound, left, right, around, frames);
}

void revforge_sound_render_sources(revforge_sound* sound, float* const* sources, int32_t frames) {
    if (sound == nullptr || sources == nullptr || frames <= 0) return;
    if (sound->car != nullptr) {
        sound->car->renderSources(sources, frames);
        sound->publish(*sound->sound);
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
    sound->publish(*sound->sound);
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

uint32_t revforge_sound_pops(const revforge_sound* sound, float* force) {
    const std::uint32_t count = sound != nullptr ? sound->pops.load(std::memory_order_acquire) : 0;
    if (force != nullptr) *force = sound != nullptr ? sound->popForce.load(std::memory_order_relaxed) : 0.0f;
    return count;
}

float revforge_tone_gain(float heard_dba) { return toneGainOf(heard_dba); }

// ── Les roues d'un hôte (étape 2) ──

int32_t revforge_car_set_wheels(revforge_car* car, int32_t link) {
    if (car == nullptr || (link != REVFORGE_WHEEL_LINK_TYRE && link != REVFORGE_WHEEL_LINK_TORQUE)) return REVFORGE_ERROR_ARGUMENT;
    car->car.setWheelLink(static_cast<WheelLink>(link));
    car->car.setDriver(Driver::ExternalWheels);
    return REVFORGE_OK;
}

int32_t revforge_car_step_wheels(revforge_car* car, const revforge_wheels_step* step) {
    if (car == nullptr || step == nullptr || step->size < sizeof(revforge_wheels_step) || !(step->dt > 0.0)) return REVFORGE_ERROR_ARGUMENT;
    if (car->car.driver() != Driver::ExternalWheels) return REVFORGE_ERROR_STATE;
    WheelControls controls;
    controls.pedal = unitOf(step->throttle);
    controls.brake = unitOf(step->brake);
    controls.handbrake = unitOf(step->handbrake);
    controls.ignitionOff = (step->flags & REVFORGE_CONTROL_IGNITION_OFF) != 0;
    HostBody body;
    body.massKg = step->body_mass_kg;
    body.speedMs = step->body_speed_ms;
    body.gravityMs2 = step->body_gravity_ms2;
    std::array<WheelInput, kWheels> wheels{};
    for (int i = 0; i < kWheels; ++i) {
        const revforge_host_wheel& in = step->wheels[i];
        WheelInput& w = wheels[static_cast<std::size_t>(i)];
        w.loadN = in.load_n;
        w.contactMs = in.contact_ms;
        w.surfaceGrip = in.surface_grip;
        w.lateralMs = in.lateral_ms;
        w.reactionNm = in.reaction_nm;
        w.reactionNmPerRad = in.reaction_nm_per_rad;
        w.reactionMaxNm = in.reaction_max_nm;
    }
    car->car.stepWheels(step->dt, controls, body, wheels);
    return REVFORGE_OK;
}

int32_t revforge_car_wheel_torques(const revforge_car* car, revforge_wheel_torques* out) {
    if (car == nullptr || out == nullptr || out->size < 2 * sizeof(uint32_t)) return REVFORGE_ERROR_ARGUMENT;
    const DrivingModel& m = car->car.model();
    revforge_wheel_torques t{};
    t.size = out->size;
    t.body_force_n = m.bodyOutput().forceN;
    t.body_speed_ms = m.bodyOutput().speedMs;
    for (int i = 0; i < kWheels; ++i) {
        const WheelOutput& w = m.wheelOutputs()[static_cast<std::size_t>(i)];
        revforge_wheel_torque& o = t.wheels[i];
        o.force_n = w.forceN;
        o.omega = w.omega;
        o.slip_ratio = w.slipRatio;
        o.drive_nm = w.driveNm;
        o.brake_nm = w.brakeNm;
    }
    const std::size_t bytes = out->size < sizeof t ? out->size : sizeof t;
    std::memcpy(out, &t, bytes);
    out->size = static_cast<uint32_t>(bytes);
    return REVFORGE_OK;
}

void revforge_car_set_selector(revforge_car* car, int32_t selector) {
    if (car != nullptr && selector >= REVFORGE_SELECTOR_DRIVE && selector <= REVFORGE_SELECTOR_REVERSE) car->car.setSelector(static_cast<Selector>(selector));
}

// ── Le véhicule (étape 3) ──

/** Une moto pèse 200 kg et n'entraîne qu'une roue, par une chaîne : rien de ce qu'un préréglage dit d'une voiture (masse, roues motrices, pont) ne lui va. */
static bool vehicleBody(const Powertrain& powertrain, int32_t body) {
    return body == REVFORGE_BODY_CAR || bodySpec(powertrain.car.body).open.twoWheels == bodySpec(static_cast<Body>(body)).open.twoWheels;
}
constexpr const char* kNoChassis = "a motorcycle body needs a motorcycle preset, and a motorcycle preset needs a motorcycle body";

static revforge_vehicle* createVehicle(const Powertrain& powertrain, const CarFile::Vehicle& file, int32_t body, int32_t tyre, revforge_error* error) {
    if (body < REVFORGE_BODY_CAR || body > REVFORGE_BODY_SEDAN || tyre < REVFORGE_TYRE_BODY || tyre > REVFORGE_TYRE_SLICK) {
        fail(error, REVFORGE_ERROR_ARGUMENT, "body or tyre out of range");
        return nullptr;
    }
    if (!vehicleBody(powertrain, body)) {
        fail(error, REVFORGE_ERROR_ARGUMENT, kNoChassis);
        return nullptr;
    }
    revforge_vehicle* vehicle = new (std::nothrow) revforge_vehicle();
    if (vehicle == nullptr) {
        fail(error, REVFORGE_ERROR_MEMORY, "out of memory");
        return nullptr;
    }
    vehicle->aids = (file.abs ? REVFORGE_AID_ABS : 0u) | (file.tcs ? REVFORGE_AID_TRACTION : 0u) | (file.esp ? REVFORGE_AID_STABILITY : 0u);
    vehicle->build(powertrain, file, body, tyre);
    return vehicle;
}

revforge_vehicle* revforge_vehicle_create(const char* preset_id, int32_t body, int32_t tyre, revforge_error* error) {
    clearError(error);
    return guarded(error, static_cast<revforge_vehicle*>(nullptr), [&]() -> revforge_vehicle* {
        Powertrain powertrain;
        if (preset_id != nullptr && powertrainOfPreset(preset_id, powertrain, error) != REVFORGE_OK) return nullptr;
        return createVehicle(powertrain, CarFile::Vehicle{}, body, tyre, error);
    });
}

revforge_vehicle* revforge_vehicle_create_json(const char* json, size_t length, int32_t body, int32_t tyre, revforge_error* error) {
    clearError(error);
    return guarded(error, static_cast<revforge_vehicle*>(nullptr), [&]() -> revforge_vehicle* {
        CarFile file;
        if (carFileOfJson(json, length, file, error) != REVFORGE_OK) return nullptr;
        return createVehicle(file.powertrain, file.vehicle, body, tyre, error);
    });
}

int32_t revforge_vehicle_configure(revforge_vehicle* vehicle, const char* preset_id, int32_t body, int32_t tyre, revforge_error* error) {
    clearError(error);
    if (vehicle == nullptr) return fail(error, REVFORGE_ERROR_ARGUMENT, "no vehicle");
    if (body < REVFORGE_BODY_CAR || body > REVFORGE_BODY_SEDAN || tyre < REVFORGE_TYRE_BODY || tyre > REVFORGE_TYRE_SLICK) {
        return fail(error, REVFORGE_ERROR_ARGUMENT, "body or tyre out of range");
    }
    return guarded(error, static_cast<int32_t>(REVFORGE_ERROR_MEMORY), [&]() -> int32_t {
        Powertrain powertrain;
        if (preset_id != nullptr) {
            const int32_t status = powertrainOfPreset(preset_id, powertrain, error);
            if (status != REVFORGE_OK) return status;
        }
        if (!vehicleBody(powertrain, body)) return fail(error, REVFORGE_ERROR_ARGUMENT, kNoChassis);
        vehicle->rebuild(powertrain, CarFile::Vehicle{}, body, tyre);
        return REVFORGE_OK;
    });
}

int32_t revforge_vehicle_configure_json(revforge_vehicle* vehicle, const char* json, size_t length, int32_t body, int32_t tyre, revforge_error* error) {
    clearError(error);
    if (vehicle == nullptr) return fail(error, REVFORGE_ERROR_ARGUMENT, "no vehicle");
    if (body < REVFORGE_BODY_CAR || body > REVFORGE_BODY_SEDAN || tyre < REVFORGE_TYRE_BODY || tyre > REVFORGE_TYRE_SLICK) {
        return fail(error, REVFORGE_ERROR_ARGUMENT, "body or tyre out of range");
    }
    return guarded(error, static_cast<int32_t>(REVFORGE_ERROR_MEMORY), [&]() -> int32_t {
        CarFile file;
        const int32_t status = carFileOfJson(json, length, file, error);
        if (status != REVFORGE_OK) return status;
        if (!vehicleBody(file.powertrain, body)) return fail(error, REVFORGE_ERROR_ARGUMENT, kNoChassis);
        vehicle->rebuild(file.powertrain, file.vehicle, body, tyre);
        return REVFORGE_OK;
    });
}

void revforge_vehicle_destroy(revforge_vehicle* vehicle) { delete vehicle; }

uint32_t revforge_vehicle_generation(const revforge_vehicle* vehicle) { return vehicle != nullptr ? vehicle->generation : 0u; }

int32_t revforge_vehicle_get_mount(const revforge_vehicle* vehicle, revforge_vehicle_mount* mount) {
    if (vehicle == nullptr || mount == nullptr || mount->size < sizeof(uint32_t)) return REVFORGE_ERROR_ARGUMENT;
    const Vehicle& v = *vehicle->vehicle;
    const ChassisSpec& c = v.spec();
    const BodySpec& body = bodySpec(c.body);
    revforge_vehicle_mount m{};
    m.size = mount->size;
    m.body = static_cast<int32_t>(c.body);
    m.tyre = static_cast<int32_t>(vehicle->grade);
    m.gears = v.model().gears();
    m.sprung_mass_kg = v.sprungMassKg();
    copy3(v.sprungInertia(), m.inertia);
    m.mass_kg = c.massKg;
    for (int i = 0; i < kWheels; ++i) copy3(v.attachment(i), m.attachment[i]);
    copy3(v.suspensionAxis(), m.suspension_axis);
    m.ray_length_m = v.rayLength();
    m.ride_height_m = v.rideHeightM();
    m.wheelbase_m = c.wheelbaseM;
    for (int k = 0; k < 2; ++k) {
        const AxleSpec& a = k == 0 ? c.front : c.rear;
        m.axle_x_m[k] = a.xM;
        m.half_track_m[k] = a.halfTrackM;
        m.tyre_radius_m[k] = a.tyre.radiusM;
        m.bump_travel_m[k] = a.bumpTravelM;
        m.rebound_travel_m[k] = a.reboundTravelM;
    }
    m.max_steer_rad = c.steering.maxRoadAngle;
    m.steering_ratio = c.steering.ratio;
    // Le repère du son (carAcousticsOf) : au sol, au milieu de la longueur ; l'essieu arrière à `rearAxleM` de l'arrière (vehicle.cpp).
    m.acoustic_offset[0] = -0.5 * static_cast<double>(body.lengthM) + static_cast<double>(body.rearAxleM) - c.rear.xM;
    m.acoustic_offset[1] = 0.0;
    m.acoustic_offset[2] = c.sprungCgHeightM;
    m.body_length_m = body.lengthM;
    m.body_width_m = body.widthM;
    m.body_height_m = body.heightM;
    const Point3& seat = vehicle->profile.car.seat;
    m.seat[0] = seat.x;
    m.seat[1] = seat.y;
    m.seat[2] = seat.z;
    const std::size_t bytes = mount->size < sizeof m ? mount->size : sizeof m;
    std::memcpy(mount, &m, bytes);
    mount->size = static_cast<uint32_t>(bytes);
    return REVFORGE_OK;
}

void revforge_vehicle_set_aids(revforge_vehicle* vehicle, uint32_t aids) {
    if (vehicle == nullptr) return;
    vehicle->aids = aids & REVFORGE_AIDS_ALL;
    vehicle->applyAids();
}

uint32_t revforge_vehicle_aids(const revforge_vehicle* vehicle) { return vehicle != nullptr ? vehicle->aids : 0u; }

void revforge_vehicle_set_steering_assist(revforge_vehicle* vehicle, int32_t enabled) {
    if (vehicle == nullptr) return;
    SteeringAssistSpec spec = vehicle->assist.spec();
    spec.enabled = enabled != 0;
    vehicle->assist.setSpec(spec);
}

double revforge_vehicle_assist_steering(revforge_vehicle* vehicle, double input, double dt) {
    if (vehicle == nullptr || !(dt >= 0.0)) return 0.0;
    return vehicle->assist.apply(input, dt, *vehicle->vehicle);
}

double revforge_vehicle_assist_keys(revforge_vehicle* vehicle, double key, double dt) {
    if (vehicle == nullptr || !(dt >= 0.0)) return 0.0;
    return vehicle->assist.applyKeys(key, dt, *vehicle->vehicle);
}

void revforge_vehicle_set_rider_shift(revforge_vehicle* vehicle, double shift) {
    if (vehicle != nullptr && std::isfinite(shift)) vehicle->vehicle->setRiderShift(shift);
}

int32_t revforge_vehicle_place(revforge_vehicle* vehicle, const revforge_body_state* body) {
    if (vehicle == nullptr || body == nullptr) return REVFORGE_ERROR_ARGUMENT;
    vehicle->vehicle->place(rigidOf(*body));
    vehicle->assist.reset();
    return REVFORGE_OK;
}

int32_t revforge_vehicle_step(revforge_vehicle* vehicle, const revforge_vehicle_input* input) {
    if (vehicle == nullptr || input == nullptr || input->size < sizeof(revforge_vehicle_input) || !(input->dt > 0.0)) return REVFORGE_ERROR_ARGUMENT;
    VehicleInput& in = vehicle->input;
    in.dt = input->dt;
    in.body = rigidOf(input->body);
    const Vec3 gravity = vec3Of(input->gravity);
    in.gravity = gravity.x == 0.0 && gravity.y == 0.0 && gravity.z == 0.0 ? Vec3{0.0, 0.0, -9.81} : gravity;
    in.wind = vec3Of(input->wind);
    in.controls = controlsOf(&input->controls);
    for (int i = 0; i < kWheels; ++i) in.ground[static_cast<std::size_t>(i)] = contactOf(input->ground[i]);
    vehicle->vehicle->step(in);
    vehicle->time += input->dt;
    vehicle->steeringWheel = in.controls.steeringWheelRad;
    return REVFORGE_OK;
}

int32_t revforge_vehicle_step_alone(revforge_vehicle* vehicle, double dt, const revforge_vehicle_controls* controls, const revforge_terrain* terrain) {
    if (vehicle == nullptr || terrain == nullptr || !(dt > 0.0)) return REVFORGE_ERROR_ARGUMENT;
    const VehicleControls c = controlsOf(controls);
    vehicle->vehicle->stepAlone(dt, c, *terrain);
    vehicle->time += dt;
    vehicle->steeringWheel = c.steeringWheelRad;
    return REVFORGE_OK;
}

int32_t revforge_vehicle_get_output(const revforge_vehicle* vehicle, revforge_vehicle_output* output) {
    if (vehicle == nullptr || output == nullptr || output->size < sizeof(uint32_t)) return REVFORGE_ERROR_ARGUMENT;
    const Vehicle& v = *vehicle->vehicle;
    const VehicleOutput& out = v.output();
    revforge_vehicle_output o{};
    o.size = output->size;
    o.aids_active = (out.absActive ? REVFORGE_AID_ABS : 0u) | (out.tractionActive ? REVFORGE_AID_TRACTION : 0u) | (out.stabilityActive ? REVFORGE_AID_STABILITY : 0u);
    o.time_s = vehicle->time;
    copy3(out.forceN, o.force);
    copy3(out.torqueNm, o.torque);
    o.body = bodyOf(out.end);
    copy3(v.acceleration(), o.acceleration);
    o.steering_torque_nm = out.steeringTorqueNm;
    o.yaw_target = out.yawTarget;
    o.sideslip = out.sideslip;
    o.steering_wheel_rad = vehicle->steeringWheel;
    for (int i = 0; i < kWheels; ++i) {
        const WheelState& w = out.wheels[static_cast<std::size_t>(i)];
        revforge_wheel_state& s = o.wheels[i];
        copy3(w.forceN, s.force);
        copy3(w.pointM, s.point);
        copy3(w.centerBody, s.center);
        s.spin_angle = w.spinAngle;
        s.omega = w.omega;
        s.steer = w.steer;
        s.camber = w.camber;
        s.slip_ratio = w.slipRatio;
        s.slip_angle = w.slipAngle;
        s.slip_speed_x = w.slipSpeedX;
        s.slip_speed_y = w.slipSpeedY;
        s.load_n = w.loadN;
        s.tyre_force_x = w.tyreForceX;
        s.tyre_force_y = w.tyreForceY;
        s.peak_force_x = w.peakForceX;
        s.peak_force_y = w.peakForceY;
        s.align_nm = w.alignNm;
        s.grip_used = w.gripUsed;
        s.travel_m = w.travelM;
        s.travel_ms = w.travelMs;
        s.bump_stop_n = w.bumpStopN;
        s.relief_m = w.reliefM;
        s.drive_nm = w.driveNm;
        s.brake_nm = w.brakeNm;
        s.brake_pressure = w.brakePressure;
        s.contact = w.contact ? 1 : 0;
        s.surface = static_cast<int32_t>(w.surface);
        s.abs_active = w.absActive ? 1 : 0;
    }
    if (v.twoWheels()) {
        const RiderState& r = v.rider();
        o.rider = {r.lean, r.leanTarget, v.leanLimit(), r.pitch, r.steer, r.barNm, r.lateralM, r.forwardM, r.tuck, r.foot,
                   (r.fallen ? REVFORGE_RIDER_FALLEN : REVFORGE_RIDER_ABOARD) | (r.wheelieHeld ? REVFORGE_RIDER_WHEELIE : 0u) | (r.stoppieHeld ? REVFORGE_RIDER_STOPPIE : 0u), 0u};
    }
    const std::size_t bytes = output->size < sizeof o ? output->size : sizeof o;
    std::memcpy(output, &o, bytes);
    output->size = static_cast<uint32_t>(bytes);
    return REVFORGE_OK;
}

int32_t revforge_vehicle_get_car_state(const revforge_vehicle* vehicle, revforge_car_state* state) {
    if (vehicle == nullptr || state == nullptr || state->size < 2 * sizeof(uint32_t)) return REVFORGE_ERROR_ARGUMENT;
    return writeCarState(vehicle->vehicle->model(), vehicle->powertrain, vehicle->time, 0.0f, false, *state);
}

void revforge_vehicle_crank(revforge_vehicle* vehicle) {
    if (vehicle != nullptr) vehicle->vehicle->model().crank();
}

void revforge_vehicle_release_key(revforge_vehicle* vehicle) {
    if (vehicle != nullptr) vehicle->vehicle->model().releaseKey();
}

void revforge_vehicle_set_transmission(revforge_vehicle* vehicle, int32_t transmission) {
    if (vehicle == nullptr) return;
    vehicle->manual = transmission == REVFORGE_TRANSMISSION_MANUAL;
    vehicle->vehicle->model().setManual(vehicle->manual);
}

void revforge_vehicle_shift(revforge_vehicle* vehicle, int32_t direction) {
    if (vehicle != nullptr && direction != 0) vehicle->vehicle->model().requestShift(direction > 0 ? 1 : -1);
}

void revforge_vehicle_select_gear(revforge_vehicle* vehicle, int32_t gear) {
    if (vehicle != nullptr) vehicle->vehicle->model().requestGear(gear);
}

void revforge_vehicle_set_selector(revforge_vehicle* vehicle, int32_t selector) {
    if (vehicle == nullptr || selector < REVFORGE_SELECTOR_DRIVE || selector > REVFORGE_SELECTOR_REVERSE) return;
    vehicle->selector = static_cast<Selector>(selector);
    vehicle->vehicle->model().setSelector(vehicle->selector);
}

void revforge_vehicle_set_counter_engage(revforge_vehicle* vehicle, float metres_per_second) {
    if (vehicle == nullptr || !std::isfinite(metres_per_second)) return;
    vehicle->counterEngageMs = static_cast<double>(metres_per_second);
    vehicle->vehicle->model().setCounterEngage(vehicle->counterEngageMs);
}

void revforge_vehicle_set_clutch(revforge_vehicle* vehicle, float pedal) {
    if (vehicle != nullptr) vehicle->vehicle->model().setClutchPedal(unitOf(pedal));
}

void revforge_vehicle_set_clutch_assist(revforge_vehicle* vehicle, int32_t assisted) {
    if (vehicle == nullptr) return;
    vehicle->clutchAssist = assisted != 0;
    vehicle->vehicle->model().setClutchAssist(vehicle->clutchAssist);
}

void revforge_vehicle_set_clutch_foot(revforge_vehicle* vehicle, int32_t foot) {
    if (vehicle == nullptr) return;
    vehicle->clutchFoot = foot != 0;
    vehicle->vehicle->model().setClutchFoot(vehicle->clutchFoot);
}

void revforge_vehicle_set_shift_mode(revforge_vehicle* vehicle, int32_t mode) {
    if (vehicle == nullptr || mode < 0 || mode >= kShiftModes) return;
    vehicle->shiftMode = static_cast<ShiftMode>(mode);
    vehicle->vehicle->model().setShiftMode(vehicle->shiftMode);
}

size_t revforge_vehicle_sound_frame(const revforge_vehicle* vehicle, void* out, size_t capacity) {
    if (vehicle == nullptr) return 0;
    SoundFrame frame;
    frame.drive = vehicle->vehicle->soundDrive();
    frame.time = vehicle->time;
    return writeBlob(kFrameMagic, frame, out, capacity);
}

size_t revforge_vehicle_sound_setup(const revforge_vehicle* vehicle, void* out, size_t capacity) {
    if (vehicle == nullptr || out == nullptr || capacity < revforge_sound_setup_bytes()) return 0;
    const std::unique_ptr<SoundSetup> setup = std::make_unique<SoundSetup>(vehicle->setup());
    return writeBlob(kSetupMagic, *setup, out, capacity);
}

int32_t revforge_sound_push_vehicle(revforge_sound* sound, const revforge_vehicle* vehicle) {
    if (sound == nullptr || vehicle == nullptr) return REVFORGE_ERROR_ARGUMENT;
    if (sound->car != nullptr) return REVFORGE_ERROR_STATE;
    if (!sound->pushedSetup || sound->pushedGeneration != vehicle->generation || sound->pushedSource != vehicle) {
        const std::unique_ptr<SoundSetup> setup = std::make_unique<SoundSetup>(vehicle->setup());
        sound->publishSetup(*setup);
        sound->pushedSource = vehicle;
    }
    SoundFrame frame;
    frame.drive = vehicle->vehicle->soundDrive();
    frame.time = vehicle->time;
    sound->frames.write(frame);
    return REVFORGE_OK;
}

// ── Les sols du châssis de référence ──

static revforge_terrain* createTerrain(revforge_terrain* terrain, revforge_error* error) {
    if (terrain == nullptr) fail(error, REVFORGE_ERROR_MEMORY, "out of memory");
    return terrain;
}

revforge_terrain* revforge_terrain_create_flat(double grade_percent, int32_t surface, revforge_error* error) {
    clearError(error);
    if (surface < 0 || surface >= REVFORGE_GROUNDS || !(grade_percent > -100.0 && grade_percent < 100.0)) {
        fail(error, REVFORGE_ERROR_ARGUMENT, "surface or grade out of range");
        return nullptr;
    }
    return guarded(error, static_cast<revforge_terrain*>(nullptr), [&]() -> revforge_terrain* {
        revforge_terrain* t = new (std::nothrow) revforge_terrain(static_cast<Ground>(surface));
        if (t != nullptr) t->flat = std::make_unique<FlatGround>(grade_percent, static_cast<Ground>(surface));
        return createTerrain(t, error);
    });
}

revforge_terrain* revforge_terrain_create_heights(int32_t nx, int32_t ny, double cell_m, double origin_x, double origin_y, int32_t surface, revforge_error* error) {
    clearError(error);
    // 4 millions de points au plus (32 Mo, 8 octets chacun) ; le module WebAssembly de la bibliothèque (16 Mo) en tient bien moins.
    if (surface < 0 || surface >= REVFORGE_GROUNDS || nx < 2 || ny < 2 || static_cast<int64_t>(nx) * ny > (1 << 22) || !(cell_m > 0.0)) {
        fail(error, REVFORGE_ERROR_ARGUMENT, "map size, cell or surface out of range");
        return nullptr;
    }
    return guarded(error, static_cast<revforge_terrain*>(nullptr), [&]() -> revforge_terrain* {
        revforge_terrain* t = new (std::nothrow) revforge_terrain(static_cast<Ground>(surface));
        if (t != nullptr) {
            t->map = std::make_unique<HeightGround>(nx, ny, cell_m, origin_x, origin_y, static_cast<Ground>(surface));
            t->nx = nx;
            t->ny = ny;
        }
        return createTerrain(t, error);
    });
}

int32_t revforge_terrain_set_heights(revforge_terrain* terrain, const double* heights, int32_t count) {
    if (terrain == nullptr || heights == nullptr) return REVFORGE_ERROR_ARGUMENT;
    if (!terrain->map) return REVFORGE_ERROR_STATE;
    if (count != terrain->nx * terrain->ny) return REVFORGE_ERROR_ARGUMENT;
    for (int iy = 0; iy < terrain->ny; ++iy) {
        for (int ix = 0; ix < terrain->nx; ++ix) terrain->map->setHeight(ix, iy, heights[iy * terrain->nx + ix]);
    }
    return REVFORGE_OK;
}

int32_t revforge_terrain_add_patch(revforge_terrain* terrain, double x0, double x1, double y0, double y1, int32_t surface) {
    if (terrain == nullptr || surface < 0 || surface >= REVFORGE_GROUNDS) return REVFORGE_ERROR_ARGUMENT;
    if (terrain->patchCount >= revforge_terrain::kMaxPatches) return REVFORGE_ERROR_STATE;
    terrain->patches[static_cast<std::size_t>(terrain->patchCount++)] = revforge_terrain::Patch{x0 < x1 ? x0 : x1, x0 < x1 ? x1 : x0, y0 < y1 ? y0 : y1, y0 < y1 ? y1 : y0, static_cast<Ground>(surface)};
    return REVFORGE_OK;
}

double revforge_terrain_height(const revforge_terrain* terrain, double x, double y) { return terrain != nullptr ? terrain->heightAt(x, y) : 0.0; }

int32_t revforge_terrain_surface(const revforge_terrain* terrain, double x, double y) {
    return terrain != nullptr ? static_cast<int32_t>(terrain->surfaceAt(x, y)) : REVFORGE_GROUND_ASPHALT;
}

int32_t revforge_terrain_probe(const revforge_terrain* terrain, const double origin[3], const double direction[3], double reach, revforge_ground_contact* out) {
    if (terrain == nullptr || origin == nullptr || direction == nullptr || out == nullptr) return REVFORGE_ERROR_ARGUMENT;
    const GroundContact g = terrain->probe(vec3Of(origin), vec3Of(direction), reach);
    *out = contactOut(g);
    return REVFORGE_OK;
}

void revforge_terrain_destroy(revforge_terrain* terrain) { delete terrain; }

}  // extern "C"
