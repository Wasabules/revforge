// Interface C du moteur pour WebAssembly : la voiture courante du site, pilotée depuis l'AudioWorklet. Elle passe par
// l'interface publique (revforge.h) ; la télémétrie et la fiche lisent la voiture C++ derrière sa poignée (`carOf`).
#include <new>

#include "revforge/atmosphere.hpp"
#include "revforge/cam.hpp"
#include "revforge.h"
#include "revforge/c_bridge.hpp"
#include "revforge/carburetor.hpp"
#include "revforge/combustion.hpp"
#include "revforge/cvt.hpp"
#include "revforge/roller_variator.hpp"
#include "revforge/driving_model.hpp"
#include "revforge/engine_sound.hpp"
#include "revforge/injection.hpp"
#include "revforge/particulate_filter.hpp"
#include "revforge/powertrain.hpp"
#include "revforge/sound_sheet.hpp"
#include "revforge/valve_float.hpp"
#include "revforge/two_stroke.hpp"
#include "../core/src/exhaust_line.hpp"

using namespace revforge;

namespace {

constexpr int kMaxFrames = 8192;

enum Mode { kOff = 0, kNeutral = 1, kDrive = 2, kLap = 3, kManual = 4 };

// La voiture courante du site, sa poignée, et des raccourcis vers ce qu'elle contient : leurs adresses ne changent pas tant
// qu'elle vit.
revforge_car* g_handle = nullptr;
revforge_sound* g_voice = nullptr;
Car* g_car = nullptr;
DrivingModel* g_model = nullptr;
EngineSound* g_sound = nullptr;
float g_buffer[kMaxFrames];
float g_bufferRight[kMaxFrames];
float g_sampleRate = 48000.0f;

void applyPowertrain() { g_car->applyPowertrain(); }

CarAcoustics carNow() { return g_car->powertrain().profile().car; }

}  // namespace

extern "C" {

void rf_init(int sampleRate) {
    g_sampleRate = static_cast<float>(sampleRate);
    revforge_car_destroy(g_handle);
    // La voiture par défaut, pas encore configurée : le site pose ensuite ses réglages.
    g_handle = revforge_car_create(nullptr, sampleRate, nullptr);
    g_voice = revforge_car_sound(g_handle);
    g_car = &carOf(g_handle);
    g_model = &g_car->model();
    g_sound = &g_car->sound();
}

float* rf_buffer() { return g_buffer; }
float* rf_buffer_right() { return g_bufferRight; }

void rf_set_config(int cylinders, int layout, int displacementCc, int boreMm, int redlineRpm, int exhaust, int aspiration, int fuel,
                   float multiplier, int pops, int release, float boostBar, int routing, int turboSize,
                   int superchargerKind, int antiLag, int turboPipeMm, int camshaft, int airFilter, int fuelSystem) {
    // Les réglages du socle, posés par rf_set_tuning, restent : tous les autres champs sont écrits ici.
    EngineConfig c = g_car->powertrain().engine;
    c.cylinders = cylinders;
    c.layout = static_cast<Layout>(layout);
    c.displacementCc = displacementCc;
    c.boreMm = boreMm;
    c.redlineRpm = redlineRpm;
    c.exhaust = static_cast<Exhaust>(exhaust);
    c.aspiration = static_cast<Aspiration>(aspiration);
    c.fuel = static_cast<Fuel>(fuel);
    c.revMultiplier = multiplier;
    c.pops = static_cast<PopLevel>(pops);
    c.turboRelease = static_cast<TurboRelease>(release);
    c.boostBar = boostBar;
    c.routing = static_cast<ExhaustRouting>(routing);
    c.turboSize = static_cast<TurboSize>(turboSize);
    c.superchargerKind = static_cast<SuperchargerKind>(superchargerKind);
    c.antiLag = static_cast<AntiLag>(antiLag);
    c.turboPipeMm = turboPipeMm;
    c.camshaft = static_cast<Camshaft>(camshaft);
    c.airFilter = static_cast<AirFilter>(airFilter);
    c.fuelSystem = static_cast<FuelSystem>(fuelSystem);
    // Le site y veille déjà (`coherentConfig`) : un deux-temps ne garde que ce qui existe pour lui.
    coherentTwoStroke(c);
    g_car->powertrain().engine = c;
    g_car->powertrain().electric = false;
    applyPowertrain();
}

/**
 * Les réglages du socle moteur, dans l'ordre d'`EngineConfig` et de `tuningArgs` (config.ts). Ne reconstruit rien : à
 * appeler juste avant rf_set_config ou rf_set_electric, qui les appliquent, comme rf_set_gear_ratio avant rf_set_gearbox.
 * Un seul changement de moteur, donc, et jamais un moteur à moitié réglé entre deux appels.
 */
void rf_set_tuning(float ambientC, int altitudeM, int startTemp, float compressionRatio, int fuelGrade, int ignitionOffsetDeg,
                   float fullLoadLambda, int revLimiter, int launchRpm, int flatShift, int tractionControl, int dieselInjection, int egr,
                   int particulateFilter, int camDurationDeg, float camLiftMm, int lobeSeparationDeg, int valveTiming, int valveSprings,
                   int turboLayout, int variableGeometry, int boostControl, int intercooler, int waterInjection, int nitrousKw, int cycle,
                   int oilGrade, int openWastegate, int sharedPins, int headers, int twinScroll, int mufflerPercent,
                   int crossPins, int idleRpm, int flywheelPercent, int electricTurboKw, int intakeClosingDeg, int reedValves,
                   int prechamber, float leanLambda, int fuelFlowKgH, int fuelFlowRpm) {
    EngineConfig& c = g_car->powertrain().engine;
    c.ambientC = ambientC;
    c.altitudeM = altitudeM;
    c.startTemp = static_cast<StartTemp>(startTemp);
    c.compressionRatio = compressionRatio;
    c.fuelGrade = static_cast<FuelGrade>(fuelGrade);
    c.ignitionOffsetDeg = ignitionOffsetDeg;
    c.fullLoadLambda = fullLoadLambda;
    c.revLimiter = static_cast<RevLimiter>(revLimiter);
    c.launchRpm = launchRpm;
    c.flatShift = flatShift != 0;
    c.tractionControl = static_cast<TractionControl>(tractionControl);
    c.dieselInjection = static_cast<DieselInjection>(dieselInjection);
    c.egr = egr != 0;
    c.particulateFilter = particulateFilter != 0;
    c.camDurationDeg = camDurationDeg;
    c.camLiftMm = camLiftMm;
    c.lobeSeparationDeg = lobeSeparationDeg;
    c.valveTiming = static_cast<ValveTiming>(valveTiming);
    c.valveSprings = static_cast<ValveSprings>(valveSprings);
    c.turboLayout = static_cast<TurboLayout>(turboLayout);
    c.variableGeometry = variableGeometry != 0;
    c.boostControl = static_cast<BoostControl>(boostControl);
    c.intercooler = static_cast<Intercooler>(intercooler);
    c.waterInjection = waterInjection != 0;
    c.nitrousKw = nitrousKw;
    c.cycle = static_cast<EngineCycle>(cycle);
    c.oilGrade = static_cast<OilGrade>(oilGrade);
    c.openWastegate = openWastegate != 0;
    c.sharedPins = sharedPins != 0;
    c.headers = static_cast<Headers>(headers);
    c.twinScroll = twinScroll != 0;
    c.mufflerPercent = mufflerPercent;
    c.crossPins = crossPins != 0;
    c.idleRpm = idleRpm;
    c.flywheelPercent = flywheelPercent;
    c.electricTurboKw = electricTurboKw;
    c.intakeClosingDeg = intakeClosingDeg;
    c.reedValves = reedValves != 0;
    c.prechamber = static_cast<Prechamber>(prechamber);
    c.leanLambda = leanLambda;
    c.fuelFlowKgH = fuelFlowKgH;
    c.fuelFlowRpm = fuelFlowRpm;
}

void rf_set_electric() {
    g_car->powertrain().electric = true;
    applyPowertrain();
}

/**
 * La boîte comme pièce : le type, le nombre de rapports, la famille, le pont, la denture, la taille. Puis le variateur à galets d'un scooter, 0 pour
 * d'origine : la masse d'un galet (g), le régime où l'embrayage prend, le ressort de la poulie menée (% de celui d'origine).
 */
void rf_set_gearbox(int kind, int gears, int family, float finalDrive, int teeth, float helixDeg, float moduleMm, float limitNm, int flywheel, float rollerG,
                    float clutchInRpm, float contraSpring) {
    g_car->powertrain().gearbox.kind = static_cast<GearboxKind>(kind);
    g_car->powertrain().gearbox.gears = gears;
    g_car->powertrain().gearbox.family = static_cast<GearFamily>(family);
    g_car->powertrain().gearbox.finalDrive = finalDrive;
    g_car->powertrain().gearbox.form = static_cast<ToothForm>(teeth);
    g_car->powertrain().gearbox.helixDeg = helixDeg;
    g_car->powertrain().gearbox.moduleMm = moduleMm;
    g_car->powertrain().gearbox.limitNm = limitNm;
    g_car->powertrain().gearbox.flywheel = static_cast<Flywheel>(flywheel);
    g_car->powertrain().gearbox.rollerG = rollerG;
    g_car->powertrain().gearbox.clutchInRpm = clutchInRpm;
    g_car->powertrain().gearbox.contraSpring = contraSpring;
    applyPowertrain();
}

/** Famille sur mesure : le rapport de chaque vitesse. À appeler avant rf_set_gearbox. */
void rf_set_gear_ratio(int gear, float ratio) {
    if (gear >= 1 && gear <= kMaxGears) g_car->powertrain().gearbox.ratios[static_cast<std::size_t>(gear - 1)] = ratio;
}

void rf_set_car(int body, int massKg, int rimInch, int drive, int placement, int insulation, int tyre, float dragArea, float downforceArea) {
    const bool windows = g_car->powertrain().car.windowsOpen;
    g_car->powertrain().car = CarConfig{static_cast<Body>(body), massKg, rimInch, static_cast<Drive>(drive), static_cast<EnginePlacement>(placement), static_cast<Insulation>(insulation), windows};
    CarConfig& car = g_car->powertrain().car;
    car.tyre = static_cast<TyreGrade>(tyre);
    // Un argument omis arrive en NaN : l'air de la carrosserie.
    car.dragArea = dragArea > 0.0f ? dragArea : 0.0f;
    car.downforceArea = downforceArea > 0.0f ? downforceArea : 0.0f;
    applyPowertrain();
}

void rf_set_windows(int open) {
    g_car->powertrain().car.windowsOpen = open != 0;
    applyPowertrain();
}

/** Changer de mode repart d'une voiture à l'arrêt, sauf entre point mort et conduite (`Car::setDriver`). */
void rf_set_mode(int mode) { g_car->setDriver(static_cast<Driver>(mode)); }

void rf_set_controls(float pedal, float brake, float clutch) { revforge_car_set_controls(g_handle, pedal, brake, clutch); }

void rf_set_transmission(int manual) { revforge_car_set_transmission(g_handle, manual != 0 ? REVFORGE_TRANSMISSION_MANUAL : REVFORGE_TRANSMISSION_AUTOMATIC); }

void rf_shift(int direction) { g_car->shift(direction); }

/** Comment l'automatique choisit ses rapports : position dans `ShiftMode`. Reste valable d'un mode de conduite à l'autre. */
void rf_set_shift_mode(int mode) {
    if (mode < 0 || mode >= kShiftModes) return;
    g_car->setShiftMode(static_cast<ShiftMode>(mode));
}

/** Le trajet du pilote automatique : position dans `DriveScenario`. Il change en roulant, sans repartir de zéro. */
void rf_set_scenario(int scenario) {
    if (scenario < 0 || scenario >= kDriveScenarios) return;
    g_car->setScenario(static_cast<DriveScenario>(scenario));
}

void rf_set_clutch_assist(int assisted) { revforge_car_set_clutch_assist(g_handle, assisted); }

void rf_repair_gearbox() { revforge_car_repair_gearbox(g_handle); }

void rf_crank() { revforge_car_crank(g_handle); }

/** La clé relâchée : sans moteur qui a pris, le calculateur tient encore le démarreur un temps, puis renonce. */
void rf_release_key() { revforge_car_release_key(g_handle); }

void rf_set_listener(int listener) { revforge_sound_set_listener(g_voice, listener); }

void rf_set_listener_position(float x, float y, float z) { g_sound->setListenerPosition(x, y, z); }

void rf_set_manual_rpm(float rpm) { g_car->setExternalRpm(rpm); }

void rf_set_volume(float volume) { g_sound->setVolume(volume); }

/** Entendre ou non le vent et le roulement des pneus : un choix d'écoute, qui ne change rien à la conduite. */
void rf_set_road_noise(int wind, int tyres) { g_sound->setRoadNoise(wind != 0, tyres != 0); }

/** Un seul canal dans rf_buffer : un micro au centre de la tête. Le modèle de conduite avance d'autant, et le son reçoit son état. */
void rf_render(int frames) {
    if (frames > kMaxFrames) frames = kMaxFrames;
    revforge_car_process(g_handle, g_buffer, nullptr, frames);
}

/** Les deux oreilles, dans rf_buffer et rf_buffer_right. */
void rf_render_stereo(int frames) {
    if (frames > kMaxFrames) frames = kMaxFrames;
    revforge_car_process(g_handle, g_buffer, g_bufferRight, frames);
}

float rf_rpm() { return g_sound->targetRpm(); }
float rf_speed() { return static_cast<float>(g_model->speedKmh()); }
int rf_gear() { return g_model->gear(); }
float rf_throttle() { return static_cast<float>(g_model->throttle()); }
float rf_load() { return g_sound->load(); }
float rf_boost() { return static_cast<float>(g_model->boost()); }
float rf_turbine() { return g_sound->turbine(); }
float rf_turbo_release() { return g_sound->turboRelease(); }
/** L'arbre et les pressions, en unités physiques : tr/min, bar au-dessus de l'atmosphère, °C, kg/s. */
float rf_turbo_rpm() { return static_cast<float>(g_model->turboState().shaftOmega * 60.0 / (2.0 * 3.141592653589793)); }
// Comme un manomètre de suralimentation : au-dessus de l'atmosphère du jour (101 325 Pa à 0 m, voir atmosphere.hpp).
static float gaugeBar(double pascals) { return static_cast<float>((pascals - ambientAirOf(g_car->powertrain().engine).pressurePa) / 1e5); }
// Le chemin de l'air est le même avec un compresseur : mêmes jauges, lues là où il est.
float rf_turbo_charge() { return gaugeBar(g_model->supercharged() ? g_model->supercharger().state().chargePa : g_model->turboState().chargePa); }
float rf_turbo_plenum() { return gaugeBar(g_model->supercharged() ? g_model->supercharger().state().plenumPa : g_model->turboState().plenumPa); }
float rf_turbo_outlet() { return gaugeBar(g_model->supercharged() ? g_model->supercharger().state().outletPa : g_model->turboState().outletPa); }
float rf_turbo_inlet() { return gaugeBar(g_model->supercharged() ? g_model->supercharger().state().inletPa : g_model->turboState().inletPa); }
float rf_turbo_exhaust() { return gaugeBar(g_model->turboState().turbineInPa); }
float rf_turbo_wastegate() { return static_cast<float>(g_model->turboState().wastegate); }
float rf_turbo_blowoff() { return static_cast<float>(g_model->turboState().blowOff); }
float rf_turbo_flow() { return static_cast<float>(g_model->supercharged() ? g_model->supercharger().state().engineFlow : g_model->turboState().compressorFlow); }
float rf_turbo_out_c() { return static_cast<float>((g_model->supercharged() ? g_model->supercharger().state().compressorOutK : g_model->turboState().compressorOutK) - 273.15); }
float rf_turbo_cool_c() { return static_cast<float>((g_model->supercharged() ? g_model->supercharger().state().coolerOutK : g_model->turboState().coolerOutK) - 273.15); }
float rf_turbo_gas_c() { return static_cast<float>(g_model->turboState().turbineInK - 273.15); }
int rf_antilag_active() { return g_model->antiLagActive() ? 1 : 0; }
float rf_antilag_heat_kw() { return static_cast<float>(g_model->turbo().antiLag().collectorHeatW / 1000.0); }
float rf_antilag_air_flow() { return static_cast<float>(g_model->turbo().antiLag().airFlow); }
float rf_antilag_lost_nm() { return static_cast<float>(g_model->antiLagLostNm()); }
/**
 * La régulation de pression, en bar absolus : la pression demandée et celle qui règne avant le papillon. Le rapport cyclique
 * de l'électrovanne, de 0 à 1 ; −1 sur une wastegate à ressort, qui n'en a pas. Sans turbo : l'air ambiant, et −1.
 */
float rf_boost_target() { return static_cast<float>(g_model->boostTargetPa() / 1e5); }
float rf_boost_charge() { return static_cast<float>((g_model->supercharged() ? g_model->supercharger().state().chargePa : g_model->turbo().state().chargePa) / 1e5); }
float rf_boost_duty() { return static_cast<float>(g_model->boostDuty()); }
/** Ce que le moteur a choisi : diamètre de la roue (mm), inertie de l'arbre (kg·m²). */
float rf_intake_air_c(float rpm) { return static_cast<float>(intakeAirK(g_car->powertrain(), static_cast<double>(rpm)) - 273.15); }
float rf_intake_drop_kpa(float rpm) { return static_cast<float>(intakeDropPa(g_car->powertrain(), static_cast<double>(rpm)) / 1000.0); }
static TurboSpec turboNow() { return usesTwinTurbo(g_car->powertrain().engine) && !g_car->powertrain().electric ? twinTurboSpecOf(g_car->powertrain()).unit[0] : turboSpecOf(g_car->powertrain()); }
float rf_turbo_wheel_mm() { return static_cast<float>(turboNow().wheelDiameterM * 1000.0); }
float rf_turbo_inertia() { return static_cast<float>(turboNow().inertia); }
/** Le compresseur mécanique : tr/min de l'arbre, kW pris au vilebrequin, part du débit rendue à l'entrée. */
static bool twincharged() { return g_model->twinTurbo() && g_model->twin().hasCharger(); }
float rf_supercharger_rpm() { return static_cast<float>((twincharged() ? g_model->twin().state().rotorOmega : g_model->supercharger().state().rotorOmega) * 60.0 / (2.0 * 3.141592653589793)); }
float rf_supercharger_kw() { return static_cast<float>(twincharged() ? g_model->twin().state().chargerNm * g_model->rpm() * 2.0 * 3.141592653589793 / 60.0 / 1000.0 : g_model->supercharger().state().shaftW / 1000.0); }
float rf_supercharger_spill() {
    if (!twincharged()) return static_cast<float>(g_model->supercharger().state().spillShare);
    const TwinTurboState& w = g_model->twin().state();
    return static_cast<float>(w.chargerFlow > 1e-6 && w.flapFlow > 0.0 ? std::min(w.flapFlow / w.chargerFlow, 1.0) : 0.0);
}
/** Ce que le moteur a choisi : rapport d'entraînement, volume engendré (L par tour), diamètre de la roue (mm). */
static SuperchargerSpec chargerNow() {
    const EngineConfig& e = g_car->powertrain().engine;
    return !g_car->powertrain().electric && usesTwinTurbo(e) && e.turboLayout == TurboLayout::Twincharger ? twinTurboSpecOf(g_car->powertrain()).charger : superchargerSpecOf(g_car->powertrain());
}
float rf_supercharger_ratio() { return static_cast<float>(chargerNow().driveRatio); }
float rf_supercharger_volume() { const SuperchargerSpec spec = chargerNow(); return spec.kind == SuperchargerKind::Centrifugal ? 0.0f : static_cast<float>(spec.rotorVolumeM3 * 1000.0); }
float rf_supercharger_wheel_mm() { const SuperchargerSpec spec = chargerNow(); return spec.kind == SuperchargerKind::Centrifugal ? static_cast<float>(spec.wheelDiameterM * 1000.0) : 0.0f; }
/**
 * Deux turbos, twincharger, aubes (twin_turbo.cpp) : le second arbre, l'étape du séquentiel et ses vannes, l'embrayage et le
 * volet du compresseur, l'ouverture des aubes (0 fermées, 1 grandes ouvertes). Tout à zéro sur un turbo simple.
 */
static bool twinNow() { return g_model->twinTurbo(); }
int rf_turbo_units() { return twinNow() ? g_model->twin().spec().units : (!g_car->powertrain().electric && g_car->powertrain().engine.aspiration == Aspiration::Turbo ? 1 : 0); }
float rf_turbo2_rpm() { return twinNow() ? static_cast<float>(g_model->turboStateB().shaftOmega * 60.0 / (2.0 * 3.141592653589793)) : 0.0f; }
float rf_turbo2_exhaust() { return twinNow() && g_model->twin().spec().units == 2 ? gaugeBar(g_model->turboStateB().turbineInPa) : 0.0f; }
float rf_turbo2_wastegate() { return twinNow() ? static_cast<float>(g_model->turboStateB().wastegate) : 0.0f; }
float rf_turbo2_flow() { return twinNow() ? static_cast<float>(g_model->turboStateB().compressorFlow) : 0.0f; }
float rf_turbo2_gas_c() { return twinNow() && g_model->twin().spec().units == 2 ? static_cast<float>(g_model->turboStateB().turbineInK - 273.15) : 20.0f; }
static float vaneOpening(int unit) {
    if (!twinNow() || !g_model->twin().spec().variableGeometry) return 0.0f;
    const TwinTurboSpec& spec = g_model->twin().spec();
    return static_cast<float>((g_model->twin().state().vane[static_cast<std::size_t>(unit)] - spec.vaneMin) / (spec.vaneMax - spec.vaneMin));
}
float rf_turbo_vane() { return vaneOpening(0); }
float rf_turbo2_vane() { return vaneOpening(1); }
int rf_twin_stage() { return twinNow() ? g_model->twin().state().stage : 0; }
float rf_twin_valve() { return twinNow() ? static_cast<float>(g_model->twin().state().exhaustValve) : 0.0f; }
int rf_twin_online() { return twinNow() && g_model->twin().state().secondaryOnline ? 1 : 0; }
int rf_charger_clutch() { return twincharged() && g_model->twin().state().clutch ? 1 : 0; }
float rf_charger_flap() { return twincharged() ? static_cast<float>(g_model->twin().state().flap) : 0.0f; }
float rf_charger_interstage() { return twincharged() ? gaugeBar(g_model->twin().state().interstagePa) : 0.0f; }
float rf_charger_off_rpm() { const EngineConfig& e = g_car->powertrain().engine; return !g_car->powertrain().electric && usesTwinTurbo(e) && e.turboLayout == TurboLayout::Twincharger ? static_cast<float>(twinTurboSpecOf(g_car->powertrain()).clutchOffRpm) : 0.0f; }
float rf_torque() { return static_cast<float>(g_model->torqueNm()); }
float rf_power() { return static_cast<float>(g_model->powerKw()); }
float rf_clutch() { return static_cast<float>(g_model->clutch()); }
float rf_wheel_rpm() { return static_cast<float>(g_model->wheelRpm()); }
float rf_slip() { return static_cast<float>(g_model->wheelSlip()); }
int rf_pops() { return static_cast<int>(g_sound->pops()); }
int rf_cut() { return g_model->cut() ? 1 : 0; }
int rf_shifting() { return g_model->shifting() ? 1 : 0; }
int rf_cranking() { return g_model->cranking() ? 1 : 0; }
/** La batterie (V) et le démarreur (A), le démarrage raté, le préchauffage en cours (s) : voir cold_start.hpp. */
float rf_battery_v() { return g_car->powertrain().electric ? 0.0f : static_cast<float>(g_model->batteryVolts()); }
float rf_starter_a() { return static_cast<float>(g_model->starterAmps()); }
int rf_start_failed() { return g_model->startFailed() ? 1 : 0; }
float rf_preheat() { return static_cast<float>(g_model->preheatLeft()); }
int rf_stalled() { return g_model->stalled() ? 1 : 0; }
int rf_lugging() { return g_model->lugging() ? 1 : 0; }
int rf_leg_kind() { return static_cast<int>(g_model->legKind()); }
float rf_leg_target() { return static_cast<float>(g_model->legTarget()); }
float rf_grade_pct() { return static_cast<float>(g_model->roadGradePct()); }
int rf_underpowered() { return g_model->underpowered() ? 1 : 0; }
float rf_scenario_seconds() { return static_cast<float>(scenarioOf(g_car->scenario()).loopSec); }
float rf_level_dba() { return g_sound->levelDbA(); }
float rf_listener_x() { return g_sound->listenerX(); }
float rf_listener_y() { return g_sound->listenerY(); }
float rf_listener_z() { return g_sound->listenerZ(); }
float rf_input_rpm() { return static_cast<float>(g_model->inputRpm()); }
float rf_output_rpm() { return static_cast<float>(g_model->outputRpm()); }
int rf_meshed() { return g_model->meshed() ? 1 : 0; }
int rf_shift_step() { return g_model->shiftStep(); }
float rf_grinding() { return static_cast<float>(g_model->grinding()); }
float rf_overload() { return static_cast<float>(g_model->overload()); }
float rf_box_wear() { return static_cast<float>(g_model->wear()); }
int rf_box_broken() { return g_model->broken() ? 1 : 0; }
int rf_box_pending() { return g_model->pendingGear(); }
float rf_box_cone_slip() { return static_cast<float>(g_model->coneSlip()); }
float rf_box_rattle() { return g_sound->gearboxStrike(); }
float rf_box_loose(int index) { return g_sound->gearboxLoose(index); }

// ── La CVT : voir « La CVT » dans docs/modele.md. Des zéros sur une autre boîte ──

/** Le rapport du variateur, poulie primaire sur secondaire ; le rapport simulé (0 : la boîte est en D) ; le serrage ; la glissade de la courroie. */
float rf_cvt_ratio() { return static_cast<float>(g_model->variatorRatio()); }
int rf_cvt_step() { return g_model->simulatedGear(); }
float rf_cvt_clamp_bar() { return g_model->gearboxDrive().clampBar; }
float rf_cvt_slip_ms() { return static_cast<float>(g_model->beltSlipMs()); }
/** La fiche : 0 rapport le plus court, 1 le plus long, 2 entraxe (mm), 3 longueur de la courroie (mm), 4 épaisseur d'un élément (mm), 5 nombre d'éléments. */
float rf_cvt_spec(int which) {
    const CvtSpec& cvt = g_model->box().cvt;
    if (!cvt.fitted) return 0.0f;
    switch (which) {
        case 0: return static_cast<float>(cvt.low);
        case 1: return static_cast<float>(cvt.high);
        case 2: return static_cast<float>(cvt.centerMm);
        case 3: return static_cast<float>(cvt.beltMm);
        case 4: return static_cast<float>(cvt.elementMm);
        case 5: return static_cast<float>(cvt.elements);
        default: return 0.0f;
    }
}
/** Le rayon où court la courroie à ce rapport (mm) : 0 la poulie primaire, 1 la secondaire. */
float rf_cvt_radius(int which, float ratio) {
    const CvtSpec& cvt = g_model->box().cvt;
    if (!cvt.fitted || ratio <= 0.0f) return 0.0f;
    const CvtRadii radii = cvtRadii(cvt, static_cast<double>(ratio));
    return static_cast<float>((which == 0 ? radii.primary : radii.secondary) * 1000.0);
}

// ── Le variateur à galets : voir « Le variateur à galets » dans docs/modele.md. Son rapport et sa glissade sont ceux de `rf_cvt_ratio` et de
//    `rf_cvt_slip_ms`. Des zéros sur une autre boîte ──

/** La course des flasques menants (mm), que poussent les galets ; la vitesse de la poulie menée et de ses masselottes (tr/min). */
float rf_roller_travel() { return static_cast<float>(g_model->rollerTravelM() * 1000.0); }
float rf_secondary_rpm() { return g_model->box().roller.fitted ? static_cast<float>(g_model->secondaryRpm()) : 0.0f; }
/**
 * La fiche : 0 rapport le plus court, 1 le plus long, 2 entraxe (mm), 3 longueur et 4 largeur de la courroie (mm), 5 nombre de crans, 6 nombre de galets,
 * 7 masse d'un galet et 8 celle d'origine (g), 9 course des flasques (mm), 10 régime où l'embrayage prend et 11 celui d'origine, 12 poussée du ressort au
 * rapport le plus court (N), 13 régime que tient le moteur pleins gaz au rapport 1.
 */
float rf_roller_spec(int which) {
    const RollerSpec& v = g_model->box().roller;
    if (!v.fitted) return 0.0f;
    switch (which) {
        case 0: return static_cast<float>(v.low);
        case 1: return static_cast<float>(v.high);
        case 2: return static_cast<float>(v.centerMm);
        case 3: return static_cast<float>(v.beltMm);
        case 4: return static_cast<float>(v.beltWidthMm);
        case 5: return static_cast<float>(v.cogs);
        case 6: return static_cast<float>(v.rollers);
        case 7: return static_cast<float>(v.rollerG);
        case 8: return static_cast<float>(v.stockRollerG);
        case 9: return static_cast<float>(v.travelM * 1000.0);
        case 10: return static_cast<float>(v.clutchInRpm);
        case 11: return static_cast<float>(v.stockClutchInRpm);
        case 12: return static_cast<float>(v.springN);
        case 13: return static_cast<float>(rollerHeldRpm(g_car->powertrain(), 1.0));
        default: return 0.0f;
    }
}
/** Le rayon où court la courroie à ce rapport (mm) : 0 la poulie menante, 1 la menée. */
float rf_roller_radius(int which, float ratio) {
    const RollerSpec& v = g_model->box().roller;
    if (!v.fitted || ratio <= 0.0f) return 0.0f;
    const CvtRadii radii = rollerRadii(v, static_cast<double>(ratio));
    return static_cast<float>((which == 0 ? radii.primary : radii.secondary) * 1000.0);
}

// ── Consommation estimée : voir docs/modele.md ──

float rf_fuel_lph() { return static_cast<float>(g_model->consumption().fuelLph()); }
float rf_fuel_l_per_100km() { return static_cast<float>(g_model->consumption().fuelLper100km()); }
float rf_fuel_trip_l() { return static_cast<float>(g_model->consumption().fuelTripL()); }
float rf_fuel_avg_l_per_100km() { return static_cast<float>(g_model->consumption().fuelAvgLper100km()); }
float rf_trip_km() { return static_cast<float>(g_model->consumption().tripKm()); }
float rf_co2_g_per_km() { return static_cast<float>(g_model->consumption().co2GPerKm()); }
float rf_oil_gph() { return static_cast<float>(g_model->consumption().oilGph()); }
float rf_oil_trip_ml() { return static_cast<float>(g_model->consumption().oilTripMl()); }
float rf_oil_ml_per_1000km() { return static_cast<float>(g_model->consumption().oilMlPer1000km()); }
float rf_energy_kwh_per_100km() { return static_cast<float>(g_model->consumption().energyKwhPer100km()); }
float rf_energy_avg_kwh_per_100km() { return static_cast<float>(g_model->consumption().energyAvgKwhPer100km()); }
float rf_energy_trip_kwh() { return static_cast<float>(g_model->consumption().energyTripKwh()); }
void rf_reset_trip() { g_model->resetTrip(); }

// ── L'embrayage, pour l'affichage ──

float rf_clutch_input_rpm() { return static_cast<float>(g_model->inputRpm()); }
float rf_clutch_slip_kw() { return static_cast<float>(g_model->clutchSlipKw()); }
float rf_clutch_torque() { return static_cast<float>(g_model->clutchTorqueNm()); }

// ── La ligne d'échappement, pour l'affichage : le même calcul que celui qui filtre le son ──

/** Réponse impulsionnelle de la ligne de ce réglage. Allouée au premier appel, jamais par le worklet. */
const float* rf_line_impulse() {
    if (g_car->powertrain().electric) return nullptr;
    static ExhaustLine* line = nullptr;
    if (!line) line = new ExhaustLine(g_sampleRate);
    return line->compute(g_car->powertrain().profile()).data();
}
int rf_line_impulse_length() { return ExhaustLine::kImpulseLength; }

// ── Fiche technique, sans rien jouer ──

float rf_torque_at(float rpm) { return static_cast<float>(torqueCurveNm(g_car->powertrain(), rpm)); }
float rf_power_at(float rpm) {
    return static_cast<float>(torqueCurveNm(g_car->powertrain(), rpm) * rpm * 2.0 * 3.141592653589793 / 60.0 / 1000.0);
}
float rf_peak_torque() { return static_cast<float>(powerSummary(g_car->powertrain()).peakTorqueNm); }
float rf_peak_torque_rpm() { return static_cast<float>(powerSummary(g_car->powertrain()).peakTorqueRpm); }
float rf_peak_power() { return static_cast<float>(powerSummary(g_car->powertrain()).peakPowerKw); }
float rf_peak_power_rpm() { return static_cast<float>(powerSummary(g_car->powertrain()).peakPowerRpm); }
float rf_idle_rpm() { return static_cast<float>(idleRpmOf(g_car->powertrain())); }
float rf_redline() { return static_cast<float>(redlineRpmOf(g_car->powertrain())); }
int rf_starter_direct() { return g_car->powertrain().profile().starter.kind == StarterKind::Direct ? 1 : 0; }
float rf_starter_kw() { return g_car->powertrain().profile().starter.powerKw; }
int rf_starter_ring() { return g_car->powertrain().profile().starter.ringTeeth; }
int rf_starter_pinion() { return g_car->powertrain().profile().starter.pinionTeeth; }
float rf_starter_helix() { return g_car->powertrain().profile().starter.helixDeg; }
// Le carburateur, pour la fiche : 0 corps sur une injection, un diesel ou un moteur électrique.
int rf_carb_throats() { return g_car->powertrain().electric ? 0 : carburetorSpecOf(g_car->powertrain().engine).throats; }
float rf_carb_throat_mm() { return g_car->powertrain().electric ? 0.0f : static_cast<float>(carburetorSpecOf(g_car->powertrain().engine).throatM * 1000.0); }
/** Ce que le venturi et la pipe prennent à la puissance maximale (kPa). */
float rf_carb_drop_kpa() {
    if (g_car->powertrain().electric) return 0.0f;
    const CarburetorSpec carb = carburetorSpecOf(g_car->powertrain().engine);
    if (carb.kind == FuelSystem::Injection) return 0.0f;
    Powertrain injected = g_car->powertrain();
    injected.engine.fuelSystem = FuelSystem::Injection;
    const double rpm = powerSummary(g_car->powertrain()).peakPowerRpm;
    return static_cast<float>(carburetorDropPa(carb, g_car->powertrain().engine.sweptCcPerTwoTurns() * 1e-6, rpm, 0.9 * breathingOf(injected, rpm)) / 1000.0);
}
// ── La combustion, pour la fiche : le taux réel, ce qu'il rend, et la marge au cliquetis à pleine charge ──
float rf_compression_ratio() { return g_car->powertrain().electric ? 0.0f : compressionRatioOf(g_car->powertrain().engine); }
float rf_compression_efficiency() { return g_car->powertrain().electric ? 1.0f : static_cast<float>(compressionEfficiencyShare(g_car->powertrain().engine)); }
/** La carte de cliquetis de la fiche, même sur un moteur d'origine : construite une fois par réglage, sur le fil de la page seulement. */
static const KnockMap& specKnock() {
    static KnockMap map;
    static Powertrain built;
    static bool ready = false;
    if (!ready || !(built.engine == g_car->powertrain().engine) || built.electric != g_car->powertrain().electric || placementOf(built.car) != placementOf(g_car->powertrain().car)) {
        // La carte que lit le modèle : l'air du jour, la came, l'injection directe et l'avance du calculateur (combustion.cpp).
        map.build(g_car->powertrain(), knockInputsOf(g_car->powertrain()));
        built = g_car->powertrain();
        ready = true;
    }
    return map;
}
int rf_knock_sensor() { return specKnock().valid() && specKnock().sensor() ? 1 : 0; }
/** La plus petite marge de la carte d'origine sous la limite de cliquetis, à pleine charge (degrés, négative s'il cliquette), et son régime. */
static float knockMargin(bool wantRpm) {
    if (g_car->powertrain().electric || g_car->powertrain().engine.burnsDiesel()) return 0.0f;
    const KnockMap& map = specKnock();
    const double idle = idleRpmOf(g_car->powertrain());
    const double redline = redlineRpmOf(g_car->powertrain());
    double worst = 1e9, at = idle;
    for (double rpm = idle; rpm <= redline; rpm += 100.0) {
        const KnockPoint point = map.at(rpm, 1.0);
        const double margin = point.limitDeg - (point.stockDeg + map.advanceOffsetDeg());
        if (margin < worst) {
            worst = margin;
            at = rpm;
        }
    }
    return static_cast<float>(wantRpm ? at : worst);
}
float rf_knock_margin_deg() { return knockMargin(false); }
float rf_knock_margin_rpm() { return knockMargin(true); }
// ── Le cliquetis, en roulant : l'avance appliquée, la limite, ce que le capteur retire, la part des cycles qui cliquettent ──
float rf_spark_advance() { return static_cast<float>(g_model->sparkAdvanceDeg()); }
float rf_knock_limit() { return static_cast<float>(g_model->knockLimitDeg()); }
float rf_knock_retard() { return static_cast<float>(g_model->knockRetardDeg()); }
float rf_knock_share() { return static_cast<float>(g_model->knockShare()); }
int rf_gears() { return g_model->gearing().gears; }
float rf_overall_ratio(int gear) {
    const Gearing& g = g_model->gearing();
    return gear >= 1 && gear <= g.gears ? static_cast<float>(g.overall[static_cast<std::size_t>(gear - 1)]) : 0.0f;
}
float rf_reverse_ratio() { return static_cast<float>(g_model->gearing().reverseOverall); }
float rf_box_ratio(int gear) {
    const Gearing& g = g_model->gearing();
    return gear >= 1 && gear <= g.gears ? static_cast<float>(g.box.boxRatio[static_cast<std::size_t>(gear - 1)]) : 0.0f;
}
int rf_box_driver(int gear) {
    const Gearing& g = g_model->gearing();
    return gear >= 1 && gear <= g.gears ? g.box.pairs[static_cast<std::size_t>(gear - 1)].driver : 0;
}
int rf_box_driven(int gear) {
    const Gearing& g = g_model->gearing();
    return gear >= 1 && gear <= g.gears ? g.box.pairs[static_cast<std::size_t>(gear - 1)].driven : 0;
}
float rf_box_contact(int gear) {
    const Gearing& g = g_model->gearing();
    if (gear < 1 || gear > g.gears) return 0.0f;
    const GearPair& pair = g.box.pairs[static_cast<std::size_t>(gear - 1)];
    return pair.profile + pair.overlap;
}
float rf_box_mesh_hz(int gear, float inputRpm) { return static_cast<float>(g_model->box().meshHz(gear, inputRpm)); }
float rf_box_final() { return static_cast<float>(g_model->box().finalDrive); }
int rf_box_final_pinion() { return g_model->box().finalPair.driver; }
int rf_box_final_ring() { return g_model->box().finalPair.driven; }
int rf_box_input_driver() { return g_model->box().inputPair.driver; }
int rf_box_input_driven() { return g_model->box().inputPair.driven; }
int rf_box_direct() { return g_model->box().directGear; }
int rf_box_kind() { return static_cast<int>(g_model->box().kind); }
float rf_box_limit() { return static_cast<float>(g_model->box().limitNm); }
float rf_box_module() { return static_cast<float>(g_model->box().moduleMm); }
float rf_box_helix() { return static_cast<float>(g_model->box().helixDeg); }
float rf_box_center() { return static_cast<float>(g_model->box().centerMm); }
float rf_box_inertia() { return static_cast<float>(g_model->box().inputInertia); }
float rf_box_efficiency() { return static_cast<float>(g_model->box().meshEfficiency); }
int rf_box_three_shafts() { return g_model->box().threeShafts ? 1 : 0; }
int rf_box_hypoid() { return g_model->box().hypoid ? 1 : 0; }
float rf_box_face() { return static_cast<float>(g_model->box().faceMm); }
int rf_box_dog_teeth() { return g_model->box().dogTeeth; }
float rf_box_cone_radius() { return static_cast<float>(g_model->box().coneRadiusM * 1000.0); }
/** Marche arrière, en dents : 0 le pignon, 1 l'intermédiaire, 2 la roue. */
int rf_box_reverse_teeth(int which) {
    const GearboxSpec& box = g_model->box();
    return which == 0 ? box.reverseIn.driver : which == 1 ? box.reverseIn.driven : box.reverseOut.driven;
}
float rf_wheel_radius() { return static_cast<float>(wheelRadiusM(g_car->powertrain().car)); }
float rf_zero_to_100() { return static_cast<float>(measurePerformance(g_car->powertrain()).zeroTo100S); }
float rf_top_speed() { return static_cast<float>(topSpeedKmh(g_car->powertrain())); }

// ── La voiture vue de dessus et sa fiche acoustique, sans rien jouer ──

float rf_car_length() { return carNow().lengthM; }
float rf_car_width() { return carNow().widthM; }
float rf_car_height() { return carNow().heightM; }
float rf_seat_x() { return carNow().seat.x; }
float rf_seat_y() { return carNow().seat.y; }
float rf_seat_z() { return carNow().seat.z; }
float rf_engine_x() { return carNow().engine.x; }
float rf_engine_z() { return carNow().engine.z; }
float rf_source_x(int source) { return carNow().sources[static_cast<std::size_t>(source)].at.x; }
float rf_source_y(int source) { return carNow().sources[static_cast<std::size_t>(source)].at.y; }
float rf_source_z(int source) { return carNow().sources[static_cast<std::size_t>(source)].at.z; }
int rf_placement() { return static_cast<int>(placementOf(g_car->powertrain().car)); }


float rf_sheet_level(int item) { return soundSheet(g_car->powertrain()).level(item); }
float rf_sheet_line_loss(float fromHz, float toHz) { return lineLossDb(g_car->powertrain(), fromHz, toHz); }

// ── Les températures du moteur, pour les jauges : le réseau tourne toujours, il n'agit qu'après un départ à froid ──

/** Un moteur électrique n'a ni eau ni huile : l'air ambiant. */
static float thermalReading(double celsius) { return static_cast<float>(g_car->powertrain().electric ? static_cast<double>(g_car->powertrain().engine.ambientC) : celsius); }
float rf_coolant_c() { return thermalReading(g_model->thermal().coolantC()); }
float rf_oil_c() { return thermalReading(g_model->thermal().oilC()); }
float rf_metal_c() { return thermalReading(g_model->thermal().metalC()); }
/** Levée du calorstat (0 à 1), ventilateur en marche (0 ou 1). */
float rf_thermostat() { return g_car->powertrain().electric ? 0.0f : static_cast<float>(g_model->thermal().thermostat()); }
int rf_fan() { return !g_car->powertrain().electric && g_model->thermal().fan() ? 1 : 0; }
/** Viscosité de l'huile à sa température (mPa·s), loi de Vogel. */
float rf_oil_viscosity() { return g_car->powertrain().electric ? 0.0f : static_cast<float>(oilViscosityPaS(g_model->thermal().oilC()) * 1000.0); }
/** Ce que le moteur froid change en ce moment : frottements en plus (Nm), ralenti visé en plus (tr/min), carburant en plus (part). */
float rf_cold_friction_nm() { return static_cast<float>(g_model->coldFrictionNm()); }
float rf_cold_idle_rpm() { return static_cast<float>(g_model->coldIdleRpm()); }
float rf_cold_enrichment() { return static_cast<float>(g_model->coldEnrichment()); }
/** Les frottements du moteur chaud à ce régime (Nm) : pour lire les frottements en plus en pourcentage. */
float rf_warm_friction_nm(float rpm) { return static_cast<float>(frictionTorqueNm(g_car->powertrain(), static_cast<double>(rpm))); }

// ── Le calculateur : ce qu'il fait en ce moment, et sa carte pour la fiche (ecu.hpp) ──

/** L'avance face à la carte d'origine (°, positif : plus tôt), et le λ demandé (0 : sans objet). */
float rf_ecu_advance() { return static_cast<float>(g_model->ecuAdvanceDeg()); }
float rf_ecu_lambda() { return static_cast<float>(g_model->ecuLambda()); }
/** Part des explosions qui ont lieu, de 0 à 1. */
float rf_ecu_fired() { return static_cast<float>(g_model->ecuFiredShare()); }
int rf_ecu_limiter() { return g_model->limiterActive() ? 1 : 0; }
int rf_ecu_launch() { return g_model->launchHolding() ? 1 : 0; }
int rf_ecu_flat() { return g_model->flatShifting() ? 1 : 0; }
/** Part du couple que retire l'antipatinage, de 0 à 1. */
float rf_ecu_traction() { return static_cast<float>(g_model->ecuAction().traction); }
/** La fiche : le couple de pleine charge face à la carte d'origine, l'avance demandée, le gaz à la sortie des cylindres (°C). */
float rf_ecu_full_share() {
    if (g_car->powertrain().electric) return 1.0f;
    const double share = ecuFullLoadShare(g_car->powertrain().engine);
    // Intégration : sur un quatre-temps à étincelle, la part de l'avance vient de la carte du cliquetis, au régime de la fiche.
    const KnockMapRef map = ecuAdvanceInKnockMap(g_car->powertrain().engine) ? knockMapOf(g_car->powertrain()) : KnockMapRef{};
    return static_cast<float>(map ? share * map->steadyTorqueShare(powerSummary(g_car->powertrain()).peakPowerRpm) : share);
}
/**
 * L'avance demandée pour la fiche : la carte d'origine de ce moteur, celle que la combustion calcule (meilleur couple, ou sa limite de
 * cliquetis moins sa marge), plus le décalage du calculateur. Un diesel et un deux-temps gardent celle du calculateur.
 */
float rf_ecu_spark_deg(float rpm, float load) {
    const EngineConfig& e = g_car->powertrain().engine;
    if (g_car->powertrain().electric) return 0.0f;
    if (e.burnsDiesel() || e.twoStroke()) return static_cast<float>(demandedAdvanceDeg(e, rpm, load));
    const KnockMapRef cached = knockMapOf(g_car->powertrain());
    KnockMap built;
    if (!cached) built.build(g_car->powertrain(), knockInputsOf(g_car->powertrain()));
    const KnockMap& map = cached ? *cached : built;
    return static_cast<float>(map.at(rpm, load).stockDeg + static_cast<double>(e.ignitionOffsetDeg));
}
float rf_ecu_exhaust_c(float rpm, int stockMap) {
    return g_car->powertrain().electric ? 0.0f : static_cast<float>(fullLoadExhaustK(g_car->powertrain().engine, rpm, stockMap != 0) - 273.15);
}

// ── L'injection, pour la fiche : 0 là où elle n'a pas de sens (voir `injectionSummary`) ──

/**
 * 0 : refroidissement de la charge d'une injection directe (K) ; 1 : remplissage gagné (part) ; 2 : pression d'injection à
 * pleine charge (bar) ; 3 : couple gagné à 1500 tr/min par la rampe commune (part) ; 4 : claquement au ralenti face à la pompe
 * mécanique (dB) ; 5 : part de gaz recirculés la plus forte.
 */
float rf_injection_figure(int item) {
    if (g_car->powertrain().electric) return 0.0f;
    const InjectionSummary s = injectionSummary(g_car->powertrain().engine);
    const double figures[6] = {s.coolingK, s.fillGainShare, s.railBar, s.lowEndTorqueShare, s.knockDb, s.egrShare};
    return item >= 0 && item < 6 ? static_cast<float>(figures[item]) : 0.0f;
}
/** Contre-pression du filtre à particules à la puissance maximale (kPa) : `full` 0 propre, 1 plein. 0 sans filtre. */
float rf_dpf_kpa_at(int full) {
    if (g_car->powertrain().electric || !particulateFiltered(g_car->powertrain().engine)) return 0.0f;
    const ParticulateFilterSpec spec = particulateFilterSpecOf(g_car->powertrain().engine);
    const double rpm = powerSummary(g_car->powertrain()).peakPowerRpm;
    const ExhaustState gas = exhaustStateOf(g_car->powertrain(), rpm, 1.0, steadyBoost(g_car->powertrain(), rpm));
    return static_cast<float>(filterBackPressurePa(spec, full != 0 ? spec.startGPerL * spec.volumeL : 0.0, gas.kgS, gas.kelvin) / 1000.0);
}

// ── Le filtre à particules et la recirculation, en marche ──

/** Le remplissage du filtre, de la fin de la dernière régénération (0) à la demande de la suivante (1). 0 sans filtre. */
float rf_dpf_load() { return g_model->filtered() ? static_cast<float>(g_model->particulateFilter().loadShare()) : 0.0f; }
float rf_dpf_kpa() { return g_model->filtered() ? static_cast<float>(g_model->particulateFilter().backPressurePa() / 1000.0) : 0.0f; }
int rf_dpf_regen() { return g_model->filtered() && g_model->particulateFilter().regenerating() ? 1 : 0; }
float rf_dpf_c() { return g_model->filtered() ? static_cast<float>(g_model->particulateFilter().temperatureK() - 273.15) : 0.0f; }
float rf_egr_share() { return static_cast<float>(g_model->egrShare()); }

// ── La came : sa fiche, calculée, et ce que fait la distribution variable en ce moment ──

/**
 * 0 à 3 : ouverture et fermeture de l'admission, puis de l'échappement (degrés du cycle de 720°, à 1 mm, profil de base) ;
 * 4 : levée (mm) ; 5 : croisement (°) ; 6 : fermeture de l'admission après le point mort bas (°) ; 7 : compression effective ;
 * 8 : régime de bascule (0 : sans) ; 9, 10, 11 : au ralenti, pression au collecteur (kPa), gaz résiduels, COV (parts) ;
 * 12 : durée siège à siège (°) ; 13 à 16 : ouvertures et fermetures du second profil. 0 sans soupapes.
 */
float rf_cam_spec(int which) {
    if (g_car->powertrain().electric || !camHasValves(g_car->powertrain().engine)) return 0.0f;
    const EngineConfig& e = g_car->powertrain().engine;
    const CamProfile cam = camProfileOf(e);
    const CamProfile high = highCamProfileOf(e);
    switch (which) {
        case 0: return static_cast<float>(cam.ivoDeg);
        case 1: return static_cast<float>(cam.ivcDeg);
        case 2: return static_cast<float>(cam.evoDeg);
        case 3: return static_cast<float>(cam.evcDeg);
        case 4: return static_cast<float>(cam.liftMm);
        case 5: return static_cast<float>(valveOverlapDeg(cam));
        case 6: return static_cast<float>(intakeClosingAbdcDeg(cam));
        case 7: return static_cast<float>(effectiveCompressionRatio(e.compressionRatio > 0.0f ? e.compressionRatio : g_car->powertrain().profile().starter.compressionRatio, intakeClosingAbdcDeg(cam)));
        case 8: return static_cast<float>(camSwitchRpm(e));
        case 9: return static_cast<float>(camIdle(e).manifoldKpa);
        case 10: return static_cast<float>(camIdle(e).residual);
        case 11: return static_cast<float>(camIdle(e).cov);
        case 12: return static_cast<float>(2.0 * cam.halfSpanDeg);
        case 13: return static_cast<float>(high.ivoDeg);
        case 14: return static_cast<float>(high.ivcDeg);
        case 15: return static_cast<float>(high.evoDeg);
        case 16: return static_cast<float>(high.evcDeg);
        case 17: return static_cast<float>(atkinsonRatio(compressionRatioOf(e), cam));
        case 18: return static_cast<float>(effectiveExpansionRatio(compressionRatioOf(e), cam));
        case 19: return static_cast<float>(cam.intakeLiftMm);
        default: return 0.0f;
    }
}
int rf_cam_high() { return g_model->camDrive().high ? 1 : 0; }
float rf_cam_phaser() { return g_model->camDrive().phaserDeg; }

/**
 * La distribution de ce réglage (voir « Les culbuteurs et l'affolement ») : 0 régime d'affolement (tr/min, 0 sans soupapes),
 * 1 masse ramenée à la soupape (g), 2 et 3 ressort posé et à pleine levée (N), 4 fréquence propre de la chaîne (Hz),
 * 5 rapport du culbuteur.
 */
float rf_valve_sheet(int item) {
    const EngineConfig& e = g_car->powertrain().engine;
    if (g_car->powertrain().electric || !hasValves(e)) return 0.0f;
    if (item == 0) return static_cast<float>(valveFloatRpm(e));
    const ValvetrainParts parts = valvetrainPartsOf(e);
    const ValveSpring spring = valveSpringOf(e);
    switch (item) {
        case 1: return static_cast<float>(parts.effectiveKg * 1000.0);
        case 2: return static_cast<float>(spring.preloadN);
        case 3: return static_cast<float>(spring.forceN(camLobeOf(e).liftMm));
        case 4: return static_cast<float>(parts.naturalHz);
        case 5: return static_cast<float>(parts.ratio);
        default: return 0.0f;
    }
}

// ── L'air de charge : échangeur, eau, protoxyde (charge_air.cpp) ──

/** La charge au collecteur, après l'échangeur, l'eau et le protoxyde (°C) : ce que lira le cliquetis. */
float rf_charge_c() { return static_cast<float>(g_model->manifoldCharge().temperatureK - 273.15); }
/** La boucle d'un échangeur air-eau (°C) ; l'air ambiant sans elle. */
float rf_charge_water_c() { return static_cast<float>(g_model->chargeAir().waterLoopK() - 273.15); }
/** L'eau injectée (g/s). */
float rf_water_gps() { return g_model->chargeAirEngine() ? static_cast<float>(g_model->chargeAir().waterGps()) : 0.0f; }
/** La bouteille de protoxyde : pression relative (bar), ce qu'il en reste (kg), ce qui en sort (g/s). */
float rf_nitrous_bar() { return g_model->chargeAirEngine() ? static_cast<float>((g_model->chargeAir().bottle().pressurePa - 101325.0) / 1e5) : 0.0f; }
float rf_nitrous_kg() { return g_model->chargeAirEngine() ? static_cast<float>(g_model->chargeAir().bottle().massKg) : 0.0f; }
float rf_nitrous_flow() { return g_model->chargeAirEngine() ? static_cast<float>(g_model->chargeAir().nitrousKgS() * 1000.0) : 0.0f; }
void rf_nitrous_refill() { g_model->refillNitrous(); }
/** Le régime à partir duquel le kit s'ouvre, pied au plancher : pour la fiche. 0 sans kit. */
float rf_nitrous_activation_rpm() {
    const ChargeAirSetup setup = chargeAirSetupOf(g_car->powertrain());
    return setup.nitrous.ratedKw > 0.0 ? static_cast<float>(setup.nitrous.activationRpm) : 0.0f;
}

// ── Le moteur à l'arrêt : l'état au départ, et le refroidissement moteur coupé (thermal.cpp) ──

static float thermalPart(const ThermalNetwork& net, int which) {
    return thermalReading(which == 0 ? net.coolantC() : (which == 1 ? net.oilC() : (which == 3 ? net.batteryC() : net.metalC())));
}
/** Le moteur tel qu'on l'a choisi au départ (`startTemp`, à l'air du jour) : 0 l'eau, 1 l'huile, 2 le métal, 3 la batterie (°C). */
float rf_start_thermal(int which) { return thermalPart(g_model->startThermal(), which); }
/**
 * Le son est resté suspendu tant de secondes, moteur coupé : le réseau refroidit d'autant, comme s'il avait avancé pas à pas.
 * Le worklet l'appelle en reprenant, avant de relancer le démarreur.
 */
void rf_soak(float seconds) { g_model->soakThermal(static_cast<double>(seconds)); }
/**
 * Un moteur coupé, parti de ces températures (eau, huile, métal, batterie, en °C), au bout de `seconds` : 0 l'eau, 1 l'huile,
 * 2 le métal, 3 la batterie. Les mêmes capacités et la même convection que le modèle de ce réglage ; rien ne change dans le
 * modèle. Les jauges le lisent pendant que le son est suspendu.
 */
float rf_rest_thermal(float coolantC, float oilC, float metalC, float batteryC, float seconds, int which) {
    ThermalNetwork net = g_model->thermal();
    net.place(static_cast<double>(coolantC), static_cast<double>(oilC), static_cast<double>(metalC), static_cast<double>(batteryC));
    net.soak(static_cast<double>(seconds), static_cast<double>(g_car->powertrain().engine.ambientC));
    return thermalPart(net, which);
}

/** La batterie, pour la télémétrie : 0 sa charge (0 à 1), 1 l'acide appauvri dans les plaques (A·s), 2 sa température (°C). */
float rf_battery_state(int which) {
    if (g_car->powertrain().electric) return 0.0f;
    const BatteryState& b = g_model->start().battery();
    if (which == 0) return static_cast<float>(b.charge);
    if (which == 1) return static_cast<float>(b.drawnAs);
    return thermalReading(g_model->thermal().batteryC());
}

/**
 * La tension à vide (V) d'une batterie de ce réglage, de cette charge, de cet acide appauvri et de cette température, au bout
 * de `seconds` de repos : l'acide revient dans les plaques (`StartModel::rest`). Ce que montre la jauge, son suspendu ; avec
 * une batterie pleine et reposée, avant le premier démarrage.
 */
float rf_rest_battery_v(float charge, float drawnAs, float celsius, float seconds) {
    if (g_car->powertrain().electric) return 0.0f;
    BatteryState state;
    state.charge = static_cast<double>(charge);
    state.drawnAs = static_cast<double>(drawnAs);
    state.celsius = static_cast<double>(celsius);
    StartModel rest = g_model->start();
    rest.restoreBattery(state);
    rest.rest(static_cast<double>(seconds));
    return static_cast<float>(rest.batteryVolts());
}

}  // extern "C"
