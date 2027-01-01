import presetData from '../../../presets/presets.json';
import { presetText, t } from './i18n.svelte';
import { boreLimits, DISPLACEMENT_LIMITS, displacementLimits, STROKE_LIMITS, engineStroke } from './stroke';
import { isRotary, ROTOR_COUNTS } from './rotary';
import { builtLayout, VR_CYLINDERS, W_CYLINDERS } from './architecture';
import { isTwoStroke, TWO_STROKE_MAX_CYLINDERS } from './twoStroke';

export { isRotary } from './rotary';
export { isTwoStroke } from './twoStroke';

export type Layout = 'inline' | 'v' | 'cross_plane' | 'boxer' | 'rotary' | 'vr' | 'w';
export type Exhaust = 'stock' | 'sport' | 'straight' | 'no_muffler' | 'no_resonator' | 'quiet' | 'expansion' | 'short' | 'valved';
export type Routing = 'single' | 'dual' | 'h' | 'x';
export type Placement = 'front' | 'mid' | 'rear';
export type Tyre = 'touring' | 'summer' | 'sport' | 'semislick' | 'drag' | 'slick';
export type Insulation = 'stripped' | 'light' | 'standard' | 'comfort' | 'luxury';
export type Aspiration = 'natural' | 'turbo' | 'supercharger';
export type Fuel = 'petrol' | 'diesel';
export type Pops = 'off' | 'light' | 'strong';
export type Release = 'dump_valve' | 'flutter';
export type TurboSize = 'small' | 'medium' | 'large';
export type SuperchargerKind = 'roots' | 'twin_screw' | 'centrifugal';
export type AntiLag = 'off' | 'retard' | 'air' | 'cut';
export type Camshaft = 'dohc' | 'sohc' | 'ohv';
export type AirFilter = 'stock' | 'panel' | 'cone' | 'stacks';
export type FuelSystem = 'injection' | 'single' | 'multi' | 'direct';
// Les réglages du socle moteur : mêmes valeurs que les énumérations C++, dans le même ordre.
/** Le temps d'arrêt avant le départ : `cold` est la nuit dehors, tout à l'air ; les arrêts intermédiaires sont en fin. */
export type StartTemp = 'warm' | 'cold' | 'half_hour' | 'two_hours';
export type FuelGrade = 'ron95' | 'ron98' | 'race102' | 'e85' | 'methanol';
export type RevLimiter = 'stock' | 'soft' | 'ignition_cut';
export type TractionControl = 'off' | 'sport' | 'full';
export type DieselInjection = 'mechanical' | 'common_rail';
export type ValveTiming = 'fixed' | 'phased' | 'two_step' | 'phased_two_step';
export type ValveSprings = 'stock' | 'stiff' | 'pneumatic';
export type TurboLayout = 'single' | 'twin_parallel' | 'twin_sequential' | 'twincharger';
export type BoostControl = 'spring' | 'electronic' | 'by_gear';
export type Intercooler = 'air_to_air' | 'air_to_water' | 'none';
export type EngineCycle = 'four_stroke' | 'two_stroke';
export type Prechamber = 'none' | 'passive' | 'active';
/** Le collecteur d'échappement. */
export type Headers = 'stock' | 'equal' | 'long' | 'cast' | 'cast_center';
export type OilGrade = '5w30' | '0w20' | '10w40' | '15w40' | '20w50' | 'sae30';
export type Body = 'city' | 'compact' | 'coupe' | 'supercar' | 'van' | 'retro' | 'motorcycle' | 'formula' | 'scooter' | 'sedan';
export type Drive = 'front' | 'rear' | 'all';
export type BoxKind = 'synchro' | 'dog' | 'sequential' | 'dual_clutch' | 'converter' | 'cvt' | 'rollers';
export type BoxFamily = 'matched' | 'short' | 'close' | 'long' | 'custom';
export type BoxTeeth = 'helical' | 'spur';
export type BoxFlywheel = 'single' | 'dual_mass';

export interface EngineConfig {
  cylinders: number;
  layout: Layout;
  displacementCc: number;
  boreMm: number;
  redlineRpm: number;
  exhaust: Exhaust;
  aspiration: Aspiration;
  fuel: Fuel;
  /** Conservé pour le format du lien de partage : le régime vient maintenant de la physique. */
  multiplier: number;
  pops: Pops;
  turboRelease: Release;
  /** Pression maximale du turbo, au-dessus de l'atmosphère (bar). */
  boostBar: number;
  /** Taille du turbo : un petit se réveille tôt et s'essouffle en haut, un gros tarde et tient jusqu'au rupteur. */
  turboSize: TurboSize;
  /** Le compresseur mécanique, sur `aspiration: 'supercharger'`. */
  superchargerKind: SuperchargerKind;
  /** L'anti-lag, sur un turbo. */
  antiLag: AntiLag;
  /** Longueur du tube entre les cylindres et la turbine (mm). */
  turboPipeMm: number;
  camshaft: Camshaft;
  airFilter: AirFilter;
  /** L'alimentation : injection, un carburateur sur une pipe commune, un corps par cylindre, injection directe. Sans effet sur un diesel. */
  fuelSystem: FuelSystem;
  // ── Les réglages du socle moteur, dans l'ordre de `TUNING_FIELDS` et de `rf_set_tuning`. 0 marqué « d'origine » : le moteur garde ce qu'il a. ──
  /** Air ambiant (°C). */
  ambientC: number;
  /** Altitude (m). */
  altitudeM: number;
  startTemp: StartTemp;
  /** Taux de compression géométrique ; 0 : d'origine. */
  compressionRatio: number;
  fuelGrade: FuelGrade;
  /** Décalage de la carte d'avance (°). */
  ignitionOffsetDeg: number;
  /** Richesse à pleine charge ; 0 : carte d'origine. */
  fullLoadLambda: number;
  revLimiter: RevLimiter;
  /** Régime tenu par le launch control (tr/min) ; 0 : sans. */
  launchRpm: number;
  flatShift: boolean;
  tractionControl: TractionControl;
  dieselInjection: DieselInjection;
  egr: boolean;
  particulateFilter: boolean;
  /** Durée de came (°) ; 0 : d'origine. */
  camDurationDeg: number;
  /** Levée de came (mm) ; 0 : d'origine. */
  camLiftMm: number;
  /** Angle entre cames (°) ; 0 : d'origine. */
  lobeSeparationDeg: number;
  valveTiming: ValveTiming;
  valveSprings: ValveSprings;
  turboLayout: TurboLayout;
  variableGeometry: boolean;
  boostControl: BoostControl;
  intercooler: Intercooler;
  waterInjection: boolean;
  /** Puissance du kit de protoxyde d'azote (kW) ; 0 : sans. */
  nitrousKw: number;
  cycle: EngineCycle;
  /** L'huile du carter : elle ne change que le moteur froid, au démarreur et pendant la mise en température. */
  oilGrade: OilGrade;
  /** La wastegate d'un turbo à l'air libre, par son propre tube, au lieu de revenir dans la ligne. */
  openWastegate: boolean;
  /** Un V à 90° sur manetons communs : des allumages inégaux (`oddFire`). */
  sharedPins: boolean;
  /** Le collecteur : de série, à tubes égaux, longs et égaux, ou une fonte, sortie au bout ou au milieu. */
  headers: Headers;
  /** Une turbine à double entrée : chaque moitié reçoit un cylindre sur deux, dans l'ordre d'allumage. */
  twinScroll: boolean;
  /** Le volume du silencieux arrière (%), face à celui de cette ligne ; sans effet sur une ligne qui n'en a pas. */
  mufflerPercent: number;
  /** Un deux ou un quatre cylindres en ligne à manetons croisés, à 90° (`crossInline`) : des allumages inégaux. */
  crossPins: boolean;
  /** Le ralenti (tr/min) ; 0 : celui de la cylindrée. */
  idleRpm: number;
  /** Ce qui tourne avec le vilebrequin (%), face à un moteur de voiture de cette cylindrée. */
  flywheelPercent: number;
  /** Le moteur électrique sur l'arbre d'un turbo simple (kW) ; 0 : sans. */
  electricTurboKw: number;
  /** La fermeture de l'admission, décalée de tant de degrés : plus tard (cycle d'Atkinson) ou plus tôt (Miller) ; 0, celle de la came. */
  intakeClosingDeg: number;
  /** Un deux-temps aspire par des clapets, au lieu d'une lumière que découvre la jupe du piston. */
  reedValves: boolean;
  /** La préchambre : l'étincelle y allume un petit volume, qui lance des jets de flamme dans la chambre. Elle tient un mélange plus pauvre. */
  prechamber: Prechamber;
  /** Le λ à charge partielle ; 0 : sans mélange pauvre. */
  leanLambda: number;
  /** Le débit de carburant permis (kg/h) ; 0 : sans limite. */
  fuelFlowKgH: number;
  /** Le régime à partir duquel ce débit est permis en entier (tr/min) ; 0 : à tout régime. */
  fuelFlowRpm: number;
  electric: boolean;
  body: Body;
  massKg: number;
  rimInch: number;
  drive: Drive;
  boxKind: BoxKind;
  /** 0 : selon la carrosserie. */
  boxGears: number;
  boxFamily: BoxFamily;
  /** Famille sur mesure : le rapport de chaque vitesse, séparés par des virgules. */
  boxRatios: string;
  /** 0 : le pont est choisi pour atteindre la vitesse de pointe. */
  boxFinal: number;
  boxTeeth: BoxTeeth;
  /** Angle d'hélice (degrés), module (mm), couple admissible (Nm) : 0 laisse le constructeur décider. */
  boxHelix: number;
  boxModule: number;
  boxLimit: number;
  boxFlywheel: BoxFlywheel;
  /** Un variateur à galets : la masse d'un galet (g), le régime où l'embrayage prend, le ressort de la poulie menée (%) ; 0, d'origine. */
  boxRollerG: number;
  boxClutchIn: number;
  boxContraSpring: number;
  /** Le chemin des gaz : une ligne, ou deux, reliées ou non. */
  routing: Routing;
  /** Où est monté le moteur. */
  placement: Placement;
  /** L'insonorisation de la caisse. */
  insulation: Insulation;
  /** Ses pneus : ce que la route laisse passer du moteur. */
  tyre: Tyre;
  /** L'air d'une carrosserie retravaillée (m²) : Cx × surface, −Cz × surface ; 0 : ceux de la carrosserie. */
  dragArea: number;
  downforceArea: number;
}

/** Les familles de la galerie des préréglages, dans l'ordre où elle les montre. */
export const PRESET_CATEGORIES = ['everyday', 'hot', 'coupe', 'supercar', 'classic', 'two_wheels', 'race'] as const;
export type PresetCategory = (typeof PRESET_CATEGORIES)[number];

export interface Preset {
  id: string;
  name: string;
  description: string;
  /** Une voiture connue dont il s'inspire : une référence pour s'y retrouver, jamais une promesse de lui ressembler en tout. Absente s'il n'en cite pas. */
  inspiredBy?: string;
  category: PresetCategory;
  config: EngineConfig;
}

export const LAYOUTS: { value: Layout; label: string }[] = [
  { value: 'inline', get label() { return t('layout.inline'); } },
  { value: 'v', get label() { return t('layout.v'); } },
  { value: 'cross_plane', get label() { return t('layout.cross_plane'); } },
  { value: 'boxer', get label() { return t('layout.boxer'); } },
  { value: 'rotary', get label() { return t('layout.rotary'); } },
  { value: 'vr', get label() { return t('layout.vr'); } },
  { value: 'w', get label() { return t('layout.w'); } },
];
export const EXHAUSTS: { value: Exhaust; label: string; pops: string }[] = [
  { value: 'stock', get label() { return t('exhaust.stock'); }, get pops() { return t('exhaust.stock.pops'); } },
  { value: 'sport', get label() { return t('exhaust.sport'); }, get pops() { return t('exhaust.sport.pops'); } },
  { value: 'straight', get label() { return t('exhaust.straight'); }, get pops() { return t('exhaust.straight.pops'); } },
  { value: 'no_muffler', get label() { return t('exhaust.no_muffler'); }, get pops() { return t('exhaust.no_muffler.pops'); } },
  { value: 'no_resonator', get label() { return t('exhaust.no_resonator'); }, get pops() { return t('exhaust.no_resonator.pops'); } },
  { value: 'quiet', get label() { return t('exhaust.quiet'); }, get pops() { return t('exhaust.quiet.pops'); } },
  { value: 'expansion', get label() { return t('exhaust.expansion'); }, get pops() { return t('exhaust.expansion.pops'); } },
  { value: 'short', get label() { return t('exhaust.short'); }, get pops() { return t('exhaust.short.pops'); } },
  { value: 'valved', get label() { return t('exhaust.valved'); }, get pops() { return t('exhaust.valved.pops'); } },
];
export { EXHAUST_LINES, hasMuffler, lengthensMuffler, type LinePart } from './exhaustLines';
export const ROUTINGS: { value: Routing; label: string }[] = [
  { value: 'single', get label() { return t('routing.single'); } },
  { value: 'dual', get label() { return t('routing.dual'); } },
  { value: 'h', get label() { return t('routing.h'); } },
  { value: 'x', get label() { return t('routing.x'); } },
];
export const PLACEMENTS: { value: Placement; label: string }[] = [
  { value: 'front', get label() { return t('placement.front'); } },
  { value: 'mid', get label() { return t('placement.mid'); } },
  { value: 'rear', get label() { return t('placement.rear'); } },
];
/** Position = `TyreGrade` en C++. */
export const TYRES: { value: Tyre; label: string; help: string }[] = [
  { value: 'touring', get label() { return t('tyre.touring'); }, get help() { return t('tyre.touring.help'); } },
  { value: 'summer', get label() { return t('tyre.summer'); }, get help() { return t('tyre.summer.help'); } },
  { value: 'sport', get label() { return t('tyre.sport'); }, get help() { return t('tyre.sport.help'); } },
  { value: 'semislick', get label() { return t('tyre.semislick'); }, get help() { return t('tyre.semislick.help'); } },
  { value: 'drag', get label() { return t('tyre.drag'); }, get help() { return t('tyre.drag.help'); } },
  { value: 'slick', get label() { return t('tyre.slick'); }, get help() { return t('tyre.slick.help'); } },
];

export const INSULATIONS: { value: Insulation; label: string; help: string }[] = [
  { value: 'stripped', get label() { return t('insulation.stripped'); }, get help() { return t('insulation.stripped.help'); } },
  { value: 'light', get label() { return t('insulation.light'); }, get help() { return t('insulation.light.help'); } },
  { value: 'standard', get label() { return t('insulation.standard'); }, get help() { return t('insulation.standard.help'); } },
  { value: 'comfort', get label() { return t('insulation.comfort'); }, get help() { return t('insulation.comfort.help'); } },
  { value: 'luxury', get label() { return t('insulation.luxury'); }, get help() { return t('insulation.luxury.help'); } },
];
export const ASPIRATIONS: { value: Aspiration; label: string }[] = [
  { value: 'natural', get label() { return t('aspiration.natural'); } },
  { value: 'turbo', get label() { return t('aspiration.turbo'); } },
  { value: 'supercharger', get label() { return t('aspiration.supercharger'); } },
];
export const FUELS: { value: Fuel; label: string }[] = [
  { value: 'petrol', get label() { return t('fuel.petrol'); } },
  { value: 'diesel', get label() { return t('fuel.diesel'); } },
];
export const POPS: { value: Pops; label: string }[] = [
  { value: 'off', get label() { return t('pops.off'); } },
  { value: 'light', get label() { return t('pops.light'); } },
  { value: 'strong', get label() { return t('pops.strong'); } },
];
export const RELEASES: { value: Release; label: string }[] = [
  { value: 'dump_valve', get label() { return t('release.dump_valve'); } },
  { value: 'flutter', get label() { return t('release.flutter'); } },
];
/** La position donne la valeur envoyée au C++ : `TurboSize`. */
export const TURBO_SIZES: { value: TurboSize; label: string; help: string }[] = [
  { value: 'small', get label() { return t('turboSize.small'); }, get help() { return t('turboSize.small.help'); } },
  { value: 'medium', get label() { return t('turboSize.medium'); }, get help() { return t('turboSize.medium.help'); } },
  { value: 'large', get label() { return t('turboSize.large'); }, get help() { return t('turboSize.large.help'); } },
];
export { TURBO_SCALE } from './exhaustLines';
/** La position donne la valeur envoyée au C++ : `SuperchargerKind`. */
export const SUPERCHARGER_KINDS: { value: SuperchargerKind; label: string; help: string }[] = [
  { value: 'roots', get label() { return t('supercharger.roots'); }, get help() { return t('supercharger.roots.help'); } },
  { value: 'twin_screw', get label() { return t('supercharger.twin_screw'); }, get help() { return t('supercharger.twin_screw.help'); } },
  { value: 'centrifugal', get label() { return t('supercharger.centrifugal'); }, get help() { return t('supercharger.centrifugal.help'); } },
];
/** La position donne la valeur envoyée au C++ : `AntiLag`. */
export const ANTI_LAGS: { value: AntiLag; label: string; help: string }[] = [
  { value: 'off', get label() { return t('antiLag.off'); }, get help() { return t('antiLag.off.help'); } },
  { value: 'retard', get label() { return t('antiLag.retard'); }, get help() { return t('antiLag.retard.help'); } },
  { value: 'air', get label() { return t('antiLag.air'); }, get help() { return t('antiLag.air.help'); } },
  { value: 'cut', get label() { return t('antiLag.cut'); }, get help() { return t('antiLag.cut.help'); } },
];
/** La position donne la valeur envoyée au C++ : `Camshaft`. */
export const CAMSHAFTS: { value: Camshaft; label: string; help: string }[] = [
  { value: 'dohc', get label() { return t('camshaft.dohc'); }, get help() { return t('camshaft.dohc.help'); } },
  { value: 'sohc', get label() { return t('camshaft.sohc'); }, get help() { return t('camshaft.sohc.help'); } },
  { value: 'ohv', get label() { return t('camshaft.ohv'); }, get help() { return t('camshaft.ohv.help'); } },
];
/** La position donne la valeur envoyée au C++ : `AirFilter`. */
export const AIR_FILTERS: { value: AirFilter; label: string; help: string }[] = [
  { value: 'stock', get label() { return t('airFilter.stock'); }, get help() { return t('airFilter.stock.help'); } },
  { value: 'panel', get label() { return t('airFilter.panel'); }, get help() { return t('airFilter.panel.help'); } },
  { value: 'cone', get label() { return t('airFilter.cone'); }, get help() { return t('airFilter.cone.help'); } },
  { value: 'stacks', get label() { return t('airFilter.stacks'); }, get help() { return t('airFilter.stacks.help'); } },
];
/** La position donne la valeur envoyée au C++ : `FuelSystem`. */
export const FUEL_SYSTEMS: { value: FuelSystem; label: string; help: string }[] = [
  { value: 'injection', get label() { return t('fuelSystem.injection'); }, get help() { return t('fuelSystem.injection.help'); } },
  { value: 'single', get label() { return t('fuelSystem.single'); }, get help() { return t('fuelSystem.single.help'); } },
  { value: 'multi', get label() { return t('fuelSystem.multi'); }, get help() { return t('fuelSystem.multi.help'); } },
  { value: 'direct', get label() { return t('fuelSystem.direct'); }, get help() { return t('fuelSystem.direct.help'); } },
];
// ── Les réglages du socle moteur. La position dans chaque tableau donne la valeur envoyée au C++. ──
/** La position est la valeur de `StartTemp` en C++ : les arrêts intermédiaires sont venus en fin. `parkedHours` range l'affichage. */
export const START_TEMPS: { value: StartTemp; label: string; help: string; parkedHours: number }[] = [
  { value: 'warm', get label() { return t('startTemp.warm'); }, get help() { return t('startTemp.warm.help'); }, parkedHours: 0 },
  { value: 'cold', get label() { return t('startTemp.cold'); }, get help() { return t('startTemp.cold.help'); }, parkedHours: 12 },
  { value: 'half_hour', get label() { return t('startTemp.half_hour'); }, get help() { return t('startTemp.half_hour.help'); }, parkedHours: 0.5 },
  { value: 'two_hours', get label() { return t('startTemp.two_hours'); }, get help() { return t('startTemp.two_hours.help'); }, parkedHours: 2 },
];
export const FUEL_GRADES: { value: FuelGrade; label: string; help: string }[] = [
  { value: 'ron95', get label() { return t('fuelGrade.ron95'); }, get help() { return t('fuelGrade.ron95.help'); } },
  { value: 'ron98', get label() { return t('fuelGrade.ron98'); }, get help() { return t('fuelGrade.ron98.help'); } },
  { value: 'race102', get label() { return t('fuelGrade.race102'); }, get help() { return t('fuelGrade.race102.help'); } },
  { value: 'e85', get label() { return t('fuelGrade.e85'); }, get help() { return t('fuelGrade.e85.help'); } },
  { value: 'methanol', get label() { return t('fuelGrade.methanol'); }, get help() { return t('fuelGrade.methanol.help'); } },
];
export const REV_LIMITERS: { value: RevLimiter; label: string; help: string }[] = [
  { value: 'stock', get label() { return t('revLimiter.stock'); }, get help() { return t('revLimiter.stock.help'); } },
  { value: 'soft', get label() { return t('revLimiter.soft'); }, get help() { return t('revLimiter.soft.help'); } },
  { value: 'ignition_cut', get label() { return t('revLimiter.ignition_cut'); }, get help() { return t('revLimiter.ignition_cut.help'); } },
];
export const TRACTION_CONTROLS: { value: TractionControl; label: string; help: string }[] = [
  { value: 'off', get label() { return t('tractionControl.off'); }, get help() { return t('tractionControl.off.help'); } },
  { value: 'sport', get label() { return t('tractionControl.sport'); }, get help() { return t('tractionControl.sport.help'); } },
  { value: 'full', get label() { return t('tractionControl.full'); }, get help() { return t('tractionControl.full.help'); } },
];
export const DIESEL_INJECTIONS: { value: DieselInjection; label: string; help: string }[] = [
  { value: 'mechanical', get label() { return t('dieselInjection.mechanical'); }, get help() { return t('dieselInjection.mechanical.help'); } },
  { value: 'common_rail', get label() { return t('dieselInjection.common_rail'); }, get help() { return t('dieselInjection.common_rail.help'); } },
];
export const VALVE_TIMINGS: { value: ValveTiming; label: string; help: string }[] = [
  { value: 'fixed', get label() { return t('valveTiming.fixed'); }, get help() { return t('valveTiming.fixed.help'); } },
  { value: 'phased', get label() { return t('valveTiming.phased'); }, get help() { return t('valveTiming.phased.help'); } },
  { value: 'two_step', get label() { return t('valveTiming.two_step'); }, get help() { return t('valveTiming.two_step.help'); } },
  { value: 'phased_two_step', get label() { return t('valveTiming.phased_two_step'); }, get help() { return t('valveTiming.phased_two_step.help'); } },
];
export const VALVE_SPRINGS: { value: ValveSprings; label: string; help: string }[] = [
  { value: 'stock', get label() { return t('valveSprings.stock'); }, get help() { return t('valveSprings.stock.help'); } },
  { value: 'stiff', get label() { return t('valveSprings.stiff'); }, get help() { return t('valveSprings.stiff.help'); } },
  { value: 'pneumatic', get label() { return t('valveSprings.pneumatic'); }, get help() { return t('valveSprings.pneumatic.help'); } },
];
export const TURBO_LAYOUTS: { value: TurboLayout; label: string; help: string }[] = [
  { value: 'single', get label() { return t('turboLayout.single'); }, get help() { return t('turboLayout.single.help'); } },
  { value: 'twin_parallel', get label() { return t('turboLayout.twin_parallel'); }, get help() { return t('turboLayout.twin_parallel.help'); } },
  { value: 'twin_sequential', get label() { return t('turboLayout.twin_sequential'); }, get help() { return t('turboLayout.twin_sequential.help'); } },
  { value: 'twincharger', get label() { return t('turboLayout.twincharger'); }, get help() { return t('turboLayout.twincharger.help'); } },
];
export const BOOST_CONTROLS: { value: BoostControl; label: string; help: string }[] = [
  { value: 'spring', get label() { return t('boostControl.spring'); }, get help() { return t('boostControl.spring.help'); } },
  { value: 'electronic', get label() { return t('boostControl.electronic'); }, get help() { return t('boostControl.electronic.help'); } },
  { value: 'by_gear', get label() { return t('boostControl.by_gear'); }, get help() { return t('boostControl.by_gear.help'); } },
];
export const PRECHAMBERS: { value: Prechamber; label: string; help: string }[] = [
  { value: 'none', get label() { return t('prechamber.none'); }, get help() { return t('prechamber.none.help'); } },
  { value: 'passive', get label() { return t('prechamber.passive'); }, get help() { return t('prechamber.passive.help'); } },
  { value: 'active', get label() { return t('prechamber.active'); }, get help() { return t('prechamber.active.help'); } },
];
export const INTERCOOLERS: { value: Intercooler; label: string; help: string }[] = [
  { value: 'air_to_air', get label() { return t('intercooler.air_to_air'); }, get help() { return t('intercooler.air_to_air.help'); } },
  { value: 'air_to_water', get label() { return t('intercooler.air_to_water'); }, get help() { return t('intercooler.air_to_water.help'); } },
  { value: 'none', get label() { return t('intercooler.none'); }, get help() { return t('intercooler.none.help'); } },
];
export const ENGINE_CYCLES: { value: EngineCycle; label: string; help: string }[] = [
  { value: 'four_stroke', get label() { return t('cycle.four_stroke'); }, get help() { return t('cycle.four_stroke.help'); } },
  { value: 'two_stroke', get label() { return t('cycle.two_stroke'); }, get help() { return t('cycle.two_stroke.help'); } },
];
/** L'huile, selon l'époque du moteur (SAE J300) : la position est la valeur de `OilGrade` en C++. */
export const OIL_GRADES: { value: OilGrade; label: string; help: string }[] = [
  { value: '5w30', label: '5W-30', get help() { return t('oil.5w30.help'); } },
  { value: '0w20', label: '0W-20', get help() { return t('oil.0w20.help'); } },
  { value: '10w40', label: '10W-40', get help() { return t('oil.10w40.help'); } },
  { value: '15w40', label: '15W-40', get help() { return t('oil.15w40.help'); } },
  { value: '20w50', label: '20W-50', get help() { return t('oil.20w50.help'); } },
  { value: 'sae30', label: 'SAE 30', get help() { return t('oil.sae30.help'); } },
];
/** Le collecteur d'échappement : la position est la valeur de `Headers` en C++. */
export const HEADERS: { value: Headers; label: string; help: string }[] = [
  { value: 'stock', get label() { return t('headers.stock'); }, get help() { return t('headers.stock.help'); } },
  { value: 'equal', get label() { return t('headers.equal'); }, get help() { return t('headers.equal.help'); } },
  { value: 'long', get label() { return t('headers.long'); }, get help() { return t('headers.long.help'); } },
  { value: 'cast', get label() { return t('headers.cast'); }, get help() { return t('headers.cast.help'); } },
  { value: 'cast_center', get label() { return t('headers.cast_center'); }, get help() { return t('headers.cast_center.help'); } },
];
/** Un réglage tout ou rien, dans une rangée de boutons : `Choices` ne prend pas de booléen. */
export const ON_OFF: { value: 'off' | 'on'; label: string }[] = [
  { value: 'off', get label() { return t('toggle.off'); } },
  { value: 'on', get label() { return t('toggle.on'); } },
];
/** Choisir une carrosserie règle aussi une masse, des jantes et une transmission plausibles, et parfois une isolation. */
export const BODIES: { value: Body; label: string; massKg: number; rimInch: number; drive: Drive; placement: Placement; insulation?: Insulation; tyre?: Tyre; open?: boolean }[] = [
  { value: 'city', get label() { return t('body.city'); }, massKg: 1100, rimInch: 15, drive: 'front', placement: 'front' },
  { value: 'compact', get label() { return t('body.compact'); }, massKg: 1350, rimInch: 18, drive: 'front', placement: 'front' },
  { value: 'coupe', get label() { return t('body.coupe'); }, massKg: 1600, rimInch: 19, drive: 'rear', placement: 'front' },
  { value: 'supercar', get label() { return t('body.supercar'); }, massKg: 1500, rimInch: 20, drive: 'all', placement: 'mid' },
  { value: 'van', get label() { return t('body.van'); }, massKg: 1950, rimInch: 16, drive: 'front', placement: 'front' },
  { value: 'retro', get label() { return t('body.retro'); }, massKg: 1100, rimInch: 14, drive: 'rear', placement: 'front', insulation: 'light' },
  // À ciel ouvert (`OpenBody` en C++) : ni habitacle ni capot, et une seule place pour le moteur. La masse de la moto compte son pilote.
  { value: 'motorcycle', get label() { return t('body.motorcycle'); }, massKg: 275, rimInch: 17, drive: 'rear', placement: 'mid', insulation: 'light', tyre: 'sport', open: true },
  { value: 'formula', get label() { return t('body.formula'); }, massKg: 800, rimInch: 18, drive: 'rear', placement: 'mid', insulation: 'light', tyre: 'slick', open: true },
  // 75 kg de scooter et 75 kg de pilote.
  { value: 'scooter', get label() { return t('body.scooter'); }, massKg: 150, rimInch: 10, drive: 'rear', placement: 'mid', insulation: 'light', open: true },
  { value: 'sedan', get label() { return t('body.sedan'); }, massKg: 1300, rimInch: 15, drive: 'front', placement: 'front' },
];
/** Une moto, un scooter ou une monoplace : la tête est dehors, l'isolation et la place du moteur ne se choisissent pas. */
export const isOpenBody = (c: Pick<EngineConfig, 'body'>): boolean => BODIES.find((item) => item.value === c.body)?.open === true;
export const DRIVES: { value: Drive; label: string }[] = [
  { value: 'front', get label() { return t('drive.front'); } },
  { value: 'rear', get label() { return t('drive.rear'); } },
  { value: 'all', get label() { return t('drive.all'); } },
];
/** La position donne la valeur envoyée au C++ : `GearboxKind`. */
export const BOX_KINDS: { value: BoxKind; label: string; help: string }[] = [
  { value: 'synchro', get label() { return t('boxKind.synchro'); }, get help() { return t('boxKind.synchro.help'); } },
  { value: 'dog', get label() { return t('boxKind.dog'); }, get help() { return t('boxKind.dog.help'); } },
  { value: 'sequential', get label() { return t('boxKind.sequential'); }, get help() { return t('boxKind.sequential.help'); } },
  { value: 'dual_clutch', get label() { return t('boxKind.dual_clutch'); }, get help() { return t('boxKind.dual_clutch.help'); } },
  { value: 'converter', get label() { return t('boxKind.converter'); }, get help() { return t('boxKind.converter.help'); } },
  { value: 'cvt', get label() { return t('boxKind.cvt'); }, get help() { return t('boxKind.cvt.help'); } },
  { value: 'rollers', get label() { return t('boxKind.rollers'); }, get help() { return t('boxKind.rollers.help'); } },
];
export const BOX_FAMILIES: { value: BoxFamily; label: string; help: string }[] = [
  { value: 'matched', get label() { return t('boxFamily.matched'); }, get help() { return t('boxFamily.matched.help'); } },
  { value: 'short', get label() { return t('boxFamily.short'); }, get help() { return t('boxFamily.short.help'); } },
  { value: 'close', get label() { return t('boxFamily.close'); }, get help() { return t('boxFamily.close.help'); } },
  { value: 'long', get label() { return t('boxFamily.long'); }, get help() { return t('boxFamily.long.help'); } },
  { value: 'custom', get label() { return t('boxFamily.custom'); }, get help() { return t('boxFamily.custom.help'); } },
];
export const BOX_TEETH: { value: BoxTeeth; label: string }[] = [
  { value: 'helical', get label() { return t('boxTeeth.helical'); } },
  { value: 'spur', get label() { return t('boxTeeth.spur'); } },
];
export const BOX_FLYWHEELS: { value: BoxFlywheel; label: string }[] = [
  { value: 'single', get label() { return t('boxFlywheel.single'); } },
  { value: 'dual_mass', get label() { return t('boxFlywheel.dual_mass'); } },
];
export type ShiftModeId = 'normal' | 'eco' | 'sport' | 'track' | 'paddles';
/** Dans l'ordre de `ShiftMode` en C++ : la position est la valeur envoyée. Choix de conduite, hors du lien de partage. */
export const SHIFT_MODES: { value: ShiftModeId; label: string; help: string }[] = [
  { value: 'normal', get label() { return t('shiftMode.normal'); }, get help() { return t('shiftMode.normal.help'); } },
  { value: 'eco', get label() { return t('shiftMode.eco'); }, get help() { return t('shiftMode.eco.help'); } },
  { value: 'sport', get label() { return t('shiftMode.sport'); }, get help() { return t('shiftMode.sport.help'); } },
  { value: 'track', get label() { return t('shiftMode.track'); }, get help() { return t('shiftMode.track.help'); } },
  { value: 'paddles', get label() { return t('shiftMode.paddles'); }, get help() { return t('shiftMode.paddles.help'); } },
];
export type DriveScenarioId = 'city' | 'stop_go' | 'country' | 'motorway' | 'mountain' | 'drag' | 'track' | 'hill_start' | 'towing';
/** Dans l'ordre de `DriveScenario` en C++ : la position est la valeur envoyée. Choix de conduite, hors du lien de partage. */
export const DRIVE_SCENARIOS: { value: DriveScenarioId; label: string; help: string }[] = [
  { value: 'city', get label() { return t('scenario.city'); }, get help() { return t('scenario.city.help'); } },
  { value: 'stop_go', get label() { return t('scenario.stop_go'); }, get help() { return t('scenario.stop_go.help'); } },
  { value: 'country', get label() { return t('scenario.country'); }, get help() { return t('scenario.country.help'); } },
  { value: 'motorway', get label() { return t('scenario.motorway'); }, get help() { return t('scenario.motorway.help'); } },
  { value: 'mountain', get label() { return t('scenario.mountain'); }, get help() { return t('scenario.mountain.help'); } },
  { value: 'drag', get label() { return t('scenario.drag'); }, get help() { return t('scenario.drag.help'); } },
  { value: 'track', get label() { return t('scenario.track'); }, get help() { return t('scenario.track.help'); } },
  { value: 'hill_start', get label() { return t('scenario.hill_start'); }, get help() { return t('scenario.hill_start.help'); } },
  { value: 'towing', get label() { return t('scenario.towing'); }, get help() { return t('scenario.towing.help'); } },
];
/** Dans l'ordre de `LegKind` en C++ : ce que renvoie la télémétrie. */
export const LEG_KINDS = ['stopped', 'pullAway', 'cityPace', 'trafficLight', 'expressway', 'cruise', 'overtake', 'stopping', 'queue', 'straight', 'bend', 'climb', 'hairpin', 'summit', 'descent', 'launch', 'heavyBraking', 'corner', 'flatOut', 'hillStart', 'slipRoad', 'exit'] as const;
/** De vraies boîtes, d'après leurs fiches : à monter telles quelles, même sur le mauvais moteur. */
export const BOX_MODELS: { id: string; label: string; note: string; settings: Partial<EngineConfig> }[] = [
  { id: 'psa_ma', get label() { return t('boxModel.psa_ma'); }, get note() { return t('boxModel.psa_ma.note'); },
    settings: { boxKind: 'synchro', boxGears: 5, boxFamily: 'custom', boxRatios: '3.417,1.81,1.276,0.975,0.767', boxFinal: 3.94, boxTeeth: 'helical', boxHelix: 0, boxModule: 0, boxLimit: 170, boxFlywheel: 'single' } },
  { id: 'honda_s2000', get label() { return t('boxModel.honda_s2000'); }, get note() { return t('boxModel.honda_s2000.note'); },
    settings: { boxKind: 'synchro', boxGears: 6, boxFamily: 'custom', boxRatios: '3.133,2.045,1.481,1.161,0.971,0.811', boxFinal: 4.76, boxTeeth: 'helical', boxHelix: 0, boxModule: 0, boxLimit: 300, boxFlywheel: 'single' } },
  { id: 'porsche_pdk', get label() { return t('boxModel.porsche_pdk'); }, get note() { return t('boxModel.porsche_pdk.note'); },
    settings: { boxKind: 'dual_clutch', boxGears: 7, boxFamily: 'custom', boxRatios: '3.75,2.38,1.72,1.34,1.11,0.96,0.84', boxFinal: 3.97, boxTeeth: 'helical', boxHelix: 0, boxModule: 0, boxLimit: 650, boxFlywheel: 'dual_mass' } },
  { id: 'zf_8', get label() { return t('boxModel.zf_8'); }, get note() { return t('boxModel.zf_8.note'); },
    settings: { boxKind: 'converter', boxGears: 8, boxFamily: 'custom', boxRatios: '4.71,3.14,2.11,1.67,1.29,1,0.84,0.67', boxFinal: 3.15, boxTeeth: 'helical', boxHelix: 0, boxModule: 0, boxLimit: 800, boxFlywheel: 'dual_mass' } },
  { id: 'jatco_cvt8', get label() { return t('boxModel.jatco_cvt8'); }, get note() { return t('boxModel.jatco_cvt8.note'); },
    settings: { boxKind: 'cvt', boxGears: 7, boxFamily: 'custom', boxRatios: '2.65,0.379', boxFinal: 4.83, boxTeeth: 'helical', boxHelix: 0, boxModule: 0, boxLimit: 550, boxFlywheel: 'single' } },
  { id: 'scooter_50', get label() { return t('boxModel.scooter_50'); }, get note() { return t('boxModel.scooter_50.note'); },
    settings: { boxKind: 'rollers', boxGears: 0, boxFamily: 'custom', boxRatios: '2.493,0.789', boxFinal: 11.93, boxTeeth: 'helical', boxHelix: 0, boxModule: 0, boxLimit: 0, boxFlywheel: 'single', boxRollerG: 0, boxClutchIn: 0, boxContraSpring: 0 } },
  { id: 'quaife_vag', get label() { return t('boxModel.quaife_vag'); }, get note() { return t('boxModel.quaife_vag.note'); },
    settings: { boxKind: 'sequential', boxGears: 5, boxFamily: 'custom', boxRatios: '2.538,1.611,1.263,1,0.87', boxFinal: 3.526, boxTeeth: 'spur', boxHelix: 0, boxModule: 0, boxLimit: 450, boxFlywheel: 'single' } },
  { id: 'hewland_ftr', get label() { return t('boxModel.hewland_ftr'); }, get note() { return t('boxModel.hewland_ftr.note'); },
    settings: { boxKind: 'sequential', boxGears: 6, boxFamily: 'custom', boxRatios: '2.75,2,1.625,1.333,1.13,1', boxFinal: 3.444, boxTeeth: 'spur', boxHelix: 0, boxModule: 0, boxLimit: 325, boxFlywheel: 'single' } },
];
/** 14 et 16 : seulement en V et en W (`coherentConfig`). */
export const CYLINDERS = [1, 2, 3, 4, 5, 6, 8, 10, 12, 14, 16];
export { ROTOR_COUNTS } from './rotary';
export const LIMITS = {
  displacementCc: DISPLACEMENT_LIMITS,
  boreMm: { min: 36, max: 110, step: 1 },
  /** La plage complète : `strokeRange` la resserre pour que la cylindrée reste dans ses limites. */
  strokeMm: STROKE_LIMITS,
  /** Jusqu'à 20 000 : un V10 de Formule 1 des années 2000 en prenait 19 000. */
  redlineRpm: { min: 3000, max: 20000, step: 100 },
  boostBar: { min: 0.3, max: 3.6, step: 0.1 },
  turboPipeMm: { min: 150, max: 3000, step: 50 },
  /** Depuis 100 kg : un scooter et un pilote léger. */
  massKg: { min: 100, max: 3000, step: 25 },
  rimInch: { min: 14, max: 22, step: 1 },
  dragArea: { min: 0.2, max: 2, step: 0.01 },
  downforceArea: { min: 0.05, max: 5, step: 0.05 },
  scooterRimInch: { min: 10, max: 14, step: 1 },
  boxGears: { min: 2, max: 8, step: 1 },
  boxRatio: { min: 0.4, max: 6, step: 0.01 },
  boxFinal: { min: 1.5, max: 7, step: 0.01 },
  /** Les rapports extrêmes d'une CVT, ceux qu'accepte `fitVariator` (gearbox.cpp). */
  cvtLow: { min: 1, max: 3.2, step: 0.01 },
  cvtHigh: { min: 0.31, max: 1, step: 0.01 },
  /** Un variateur à galets : ses rapports (`fitRollers`), sa réduction jusqu'à la roue, ce que passe sa courroie (Nm), et ses trois réglages. */
  rollerHigh: { min: 0.5, max: 1, step: 0.01 },
  rollerFinal: { min: 3, max: 16, step: 0.01 },
  rollerLimit: { min: 3, max: 400, step: 0.5 },
  boxRollerG: { min: 2, max: 60, step: 0.1 },
  boxClutchIn: { min: 1500, max: 9000, step: 50 },
  boxContraSpring: { min: 50, max: 250, step: 5 },
  boxHelix: { min: 5, max: 40, step: 1 },
  boxModule: { min: 1.25, max: 5, step: 0.05 },
  boxLimit: { min: 100, max: 1200, step: 10 },
  // Les réglages du socle moteur. Ceux qui acceptent 0 (« d'origine » ou « sans ») le disent dans `TUNING_FIELDS`.
  ambientC: { min: -30, max: 50, step: 1 },
  altitudeM: { min: 0, max: 4500, step: 100 },
  compressionRatio: { min: 4, max: 24, step: 0.1 },
  ignitionOffsetDeg: { min: -10, max: 10, step: 1 },
  /** Le plus pauvre dépend de l'allumage : `leanLimit`. */
  fullLoadLambda: { min: 0.7, max: 2.3, step: 0.01 },
  leanLambda: { min: 1.05, max: 2.3, step: 0.01 },
  fuelFlowKgH: { min: 5, max: 300, step: 1 },
  fuelFlowRpm: { min: 1000, max: 19000, step: 100 },
  launchRpm: { min: 2000, max: 12000, step: 100 },
  /** `kMufflerLeastPercent` et `kMufflerMostPercent` en C++. */
  mufflerPercent: { min: 30, max: 200, step: 5 },
  /** `kIdleLeastRpm`, `kIdleMostRpm`, `kFlywheelLeastPercent` et `kFlywheelMostPercent` en C++. */
  idleRpm: { min: 500, max: 5000, step: 50 },
  flywheelPercent: { min: 15, max: 200, step: 5 },
  electricTurboKw: { min: 0, max: 100, step: 5 },
  /** `kIntakeClosingEarliestDeg` et `kIntakeClosingLatestDeg` en C++. */
  intakeClosingDeg: { min: -110, max: 80, step: 5 },
  camDurationDeg: { min: 180, max: 320, step: 2 },
  camLiftMm: { min: 5, max: 16, step: 0.1 },
  lobeSeparationDeg: { min: 100, max: 120, step: 1 },
  nitrousKw: { min: 0, max: 150, step: 5 },
};

/** La réduction après un variateur à galets n'est pas celle d'un pont de voiture, ni sa courroie un pignon. */
export const finalLimits = (kind: string) => (kind === 'rollers' ? LIMITS.rollerFinal : LIMITS.boxFinal);
export const torqueLimits = (kind: string) => (kind === 'rollers' ? LIMITS.rollerLimit : LIMITS.boxLimit);
export const rimLimits = (body: Body) => (body === 'scooter' ? LIMITS.scooterRimInch : LIMITS.rimInch);

/** Le régime d'un launch control monté d'un geste : 4000 tr/min, moins sur un moteur qui ne monte pas assez haut pour s'y tenir. */
export const launchRpmFor = (config: EngineConfig): number =>
  Math.max(LIMITS.launchRpm.min, Math.min(4000, Math.round((config.redlineRpm * 0.6) / 100) * 100));

/** Le λ au-delà duquel les cycles deviennent trop irréguliers : recopie de `leanLimitLambda` (lean_burn.cpp). Un rotatif n'a pas de préchambre. */
export const leanLimit = (c: Pick<EngineConfig, 'layout' | 'prechamber'>): number => (isRotary(c) || c.prechamber === 'none' ? 1.4 : c.prechamber === 'passive' ? 1.5 : 2.3);
/** Un calculateur dose ce moteur : ni carburateur, ni diesel, ni deux-temps (`mixtureMapOf`). */
export const leanCapable = (c: Pick<EngineConfig, 'layout' | 'fuel' | 'cycle' | 'fuelSystem'>): boolean =>
  (isRotary(c) || c.fuel === 'petrol') && !isTwoStroke(c) && c.fuelSystem !== 'single' && c.fuelSystem !== 'multi';

const DEFAULTS: EngineConfig = {
  cylinders: 4,
  layout: 'inline',
  displacementCc: 2000,
  boreMm: 84,
  redlineRpm: 6800,
  exhaust: 'stock',
  aspiration: 'natural',
  fuel: 'petrol',
  multiplier: 0,
  pops: 'off',
  turboRelease: 'dump_valve',
  boostBar: 1,
  turboSize: 'medium',
  superchargerKind: 'roots',
  antiLag: 'off',
  turboPipeMm: 400,
  camshaft: 'dohc',
  airFilter: 'stock',
  fuelSystem: 'injection',
  ambientC: 20,
  altitudeM: 0,
  // Le site part d'une voiture garée dehors depuis la nuit : tout à l'air ambiant. Le C++, la CLI et gen_presets.py gardent
  // `warm`, la référence de banc des empreintes et des tests (CLAUDE.md, « valeurs par défaut d'un moteur »).
  startTemp: 'cold',
  compressionRatio: 0,
  fuelGrade: 'ron95',
  ignitionOffsetDeg: 0,
  fullLoadLambda: 0,
  revLimiter: 'stock',
  launchRpm: 0,
  flatShift: false,
  tractionControl: 'off',
  dieselInjection: 'mechanical',
  egr: false,
  particulateFilter: false,
  camDurationDeg: 0,
  camLiftMm: 0,
  lobeSeparationDeg: 0,
  valveTiming: 'fixed',
  valveSprings: 'stock',
  turboLayout: 'single',
  variableGeometry: false,
  boostControl: 'spring',
  intercooler: 'air_to_air',
  waterInjection: false,
  nitrousKw: 0,
  cycle: 'four_stroke',
  oilGrade: '5w30',
  openWastegate: false,
  sharedPins: false,
  headers: 'stock',
  twinScroll: false,
  mufflerPercent: 100,
  crossPins: false,
  idleRpm: 0,
  flywheelPercent: 100,
  electricTurboKw: 0,
  intakeClosingDeg: 0,
  reedValves: false,
  prechamber: 'none',
  leanLambda: 0,
  fuelFlowKgH: 0,
  fuelFlowRpm: 0,
  electric: false,
  body: 'city',
  massKg: 1100,
  rimInch: 15,
  drive: 'front',
  boxKind: 'synchro',
  boxGears: 0,
  boxFamily: 'matched',
  boxRatios: '',
  boxFinal: 0,
  boxTeeth: 'helical',
  boxHelix: 0,
  boxModule: 0,
  boxLimit: 0,
  boxFlywheel: 'single',
  boxRollerG: 0,
  boxClutchIn: 0,
  boxContraSpring: 0,
  routing: 'single',
  placement: 'front',
  insulation: 'standard',
  tyre: 'touring',
  dragArea: 0,
  downforceArea: 0,
};

/** L'état au départ du site, une nuit dehors : le résumé ne dit que ce qui en diffère. */
export const SITE_START_TEMP: StartTemp = DEFAULTS.startTemp;

export const PRESETS: Preset[] = (presetData as Record<string, unknown>[]).map((entry) => {
  const { id, name, description, inspiredBy, category, ...config } = entry;
  return {
    id: id as string,
    inspiredBy: inspiredBy as string | undefined,
    category: category as PresetCategory,
    // L'anglais vient du fichier, le français du dictionnaire : relus à chaque affichage, ils suivent la langue.
    get name() { return presetText(id as string, 'name', name as string); },
    get description() { return presetText(id as string, 'description', description as string); },
    // Les rapports s'écrivent comme le lien les relit (« 1 », pas « 1.0 ») : au rechargement de la page, le préréglage se reconnaît.
    config: { ...DEFAULTS, ...(config as Partial<EngineConfig>), boxRatios: String(config.boxRatios ?? '').split(',').filter(Boolean).map(Number).join(',') },
  };
});

export const CUSTOM_ID = 'custom';

export function sameConfig(a: EngineConfig, b: EngineConfig): boolean {
  const sameCar = a.body === b.body && a.massKg === b.massKg && a.rimInch === b.rimInch && a.drive === b.drive && a.placement === b.placement && a.insulation === b.insulation && a.tyre === b.tyre && a.dragArea === b.dragArea && a.downforceArea === b.downforceArea;
  if (a.electric || b.electric) return a.electric === b.electric && sameCar;
  return (Object.keys(DEFAULTS) as (keyof EngineConfig)[]).every((key) => a[key] === b[key]);
}

export function findPreset(config: EngineConfig): Preset | undefined {
  return PRESETS.find((preset) => sameConfig(preset.config, config));
}

export function cylinderCc(c: EngineConfig): number {
  return c.displacementCc / c.cylinders;
}

/** Déduite de la cylindrée d'un cylindre et de son alésage. */
export function strokeMm(c: EngineConfig): number {
  return engineStroke(c);
}

const clamp = (value: number, min: number, max: number) => Math.min(max, Math.max(min, value));
/** Le nombre le plus proche dans une liste, le plus grand à égalité. */
const nearest = (list: number[], value: number) => list.reduce((best, item) => (Math.abs(item - value) <= Math.abs(best - value) ? item : best), list[0]);

/**
 * Un rotatif n'a que 2, 3 ou 4 rotors et ne brûle que de l'essence ; un VR a 5 ou 6 cylindres, un W 8, 12 ou 16, et au-delà de
 * 12 seuls un V et un W existent. Un deux-temps balayé par son carter n'a ni diesel ni suralimentation, ni vilebrequin à plat
 * croisé, ni VR, ni W, et au plus 6 cylindres (`coherentTwoStroke` en C++). Tout ce qui change d'architecture ou lit un lien passe
 * par ici. La disposition choisie reste quand elle existe, le nombre de cylindres va au plus proche qui existe.
 */
export function coherentConfig(given: EngineConfig): EngineConfig {
  // Le moteur d'une moto ou d'une monoplace a une seule place, et la roue avant n'y est pas motrice (`placementOf` en C++).
  const c = isOpenBody(given) && (given.placement !== 'mid' || given.drive !== 'rear') ? { ...given, placement: 'mid' as const, drive: 'rear' as const } : given;
  if (c.electric) return c;
  const engine = ignitable(sized(coherentEngine(c)));
  // Deux turbos, un twincharger ou des aubes : l'anti-lag et le tube déporté ne sont modélisés que sur un turbo simple (C++ : `antiLagEngine_`).
  if (!usesTwinTurbo(engine) || (engine.antiLag === DEFAULTS.antiLag && engine.turboPipeMm === DEFAULTS.turboPipeMm)) return engine;
  return { ...engine, antiLag: DEFAULTS.antiLag, turboPipeMm: DEFAULTS.turboPipeMm };
}

/** Deux turbos, un twincharger ou des aubes : un autre modèle tient les arbres (recopie d'`usesTwinTurbo`, twin_turbo.hpp). */
export function usesTwinTurbo(c: Pick<EngineConfig, 'aspiration' | 'turboLayout' | 'variableGeometry'>): boolean {
  return c.aspiration === 'turbo' && (c.turboLayout !== 'single' || c.variableGeometry);
}

/** Un mélange que l'allumage n'enflamme plus revient à sa limite, comme en C++. */
function ignitable(c: EngineConfig): EngineConfig {
  const limit = leanLimit(c);
  if (c.fullLoadLambda <= limit && c.leanLambda <= limit) return c;
  return { ...c, fullLoadLambda: Math.min(c.fullLoadLambda, limit), leanLambda: Math.min(c.leanLambda, limit) };
}

/** Un moteur à plusieurs cylindres n'a pas les dimensions d'un 50, ni l'inverse. */
function sized(c: EngineConfig): EngineConfig {
  const cc = displacementLimits(c.cylinders);
  const bore = boreLimits(c.cylinders);
  const displacementCc = clamp(c.displacementCc, cc.min, cc.max);
  const boreMm = clamp(c.boreMm, bore.min, bore.max);
  return displacementCc === c.displacementCc && boreMm === c.boreMm ? c : { ...c, displacementCc, boreMm };
}

function coherentEngine(c: EngineConfig): EngineConfig {
  if (isTwoStroke(c)) {
    const cylinders = Math.min(c.cylinders, TWO_STROKE_MAX_CYLINDERS);
    const layout = cylinders === 1 ? 'inline' : c.layout === 'cross_plane' || c.layout === 'vr' || c.layout === 'w' ? 'v' : c.layout;
    if (cylinders === c.cylinders && layout === c.layout && c.fuel === 'petrol' && c.aspiration === 'natural') return c;
    return { ...c, cylinders, layout, fuel: 'petrol', aspiration: 'natural' };
  }
  if (!isRotary(c)) {
    const counts = c.layout === 'vr' ? VR_CYLINDERS : c.layout === 'w' ? W_CYLINDERS : c.layout === 'v' ? CYLINDERS : CYLINDERS.filter((n) => n <= 12);
    const cylinders = counts.includes(c.cylinders) ? c.cylinders : nearest(counts, c.cylinders);
    // Un seul cylindre n'a ni V ni plat : il est « en ligne ».
    const layout = cylinders === 1 ? 'inline' : c.layout;
    return cylinders === c.cylinders && layout === c.layout ? c : { ...c, cylinders, layout };
  }
  const cylinders = ROTOR_COUNTS.includes(c.cylinders) ? c.cylinders : 2;
  if (cylinders === c.cylinders && c.fuel === 'petrol') return c;
  return { ...c, cylinders, fuel: 'petrol' };
}

/** Les dispositions qui existent à ce nombre de cylindres : quand on le choisit, une disposition qui n'y existe pas devient un V. */
export function layoutForCylinders(layout: Layout, cylinders: number): Layout {
  if (layout === 'rotary') return layout;
  return cylinders === 1 ? 'inline' : builtLayout(layout, cylinders);
}

/**
 * Changer de nombre de cylindres. D'un monocylindre à plusieurs, ou l'inverse, chaque cylindre garde sa taille, autant que les limites le permettent ;
 * entre deux moteurs à plusieurs cylindres, la cylindrée reste, comme depuis toujours.
 */
export function withCylinders(c: Pick<EngineConfig, 'layout' | 'cylinders' | 'displacementCc' | 'boreMm'>, cylinders: number): Partial<EngineConfig> {
  const layout = layoutForCylinders(c.layout, cylinders);
  const change: Partial<EngineConfig> = layout === c.layout ? { cylinders } : { cylinders, layout };
  if (cylinders === c.cylinders || (cylinders !== 1 && c.cylinders !== 1)) return change;
  const cc = displacementLimits(cylinders);
  const bore = boreLimits(cylinders);
  return {
    ...change,
    displacementCc: clamp(Math.round(((c.displacementCc / c.cylinders) * cylinders) / cc.step) * cc.step, cc.min, cc.max),
    boreMm: clamp(c.boreMm, bore.min, bore.max),
  };
}

const index = (list: { value: string }[], value: string) => list.findIndex((item) => item.value === value);

/** Arguments de rf_set_config, dans l'ordre du C. */
export function configArgs(c: EngineConfig): number[] {
  return [
    c.cylinders,
    index(LAYOUTS, c.layout),
    c.displacementCc,
    c.boreMm,
    c.redlineRpm,
    index(EXHAUSTS, c.exhaust),
    index(ASPIRATIONS, c.aspiration),
    index(FUELS, c.fuel),
    c.multiplier,
    index(POPS, c.pops),
    index(RELEASES, c.turboRelease),
    c.boostBar,
    index(ROUTINGS, c.routing),
    index(TURBO_SIZES, c.turboSize),
    index(SUPERCHARGER_KINDS, c.superchargerKind),
    index(ANTI_LAGS, c.antiLag),
    c.turboPipeMm,
    index(CAMSHAFTS, c.camshaft),
    index(AIR_FILTERS, c.airFilter),
    index(FUEL_SYSTEMS, c.fuelSystem),
  ];
}

// ── Les réglages du socle moteur : une seule table pour `rf_set_tuning` et le lien de partage ──

type TuningKey = 'ambientC' | 'altitudeM' | 'startTemp' | 'compressionRatio' | 'fuelGrade' | 'ignitionOffsetDeg' | 'fullLoadLambda' | 'revLimiter' | 'launchRpm' | 'flatShift' | 'tractionControl' | 'dieselInjection' | 'egr' | 'particulateFilter' | 'camDurationDeg' | 'camLiftMm' | 'lobeSeparationDeg' | 'valveTiming' | 'valveSprings' | 'turboLayout' | 'variableGeometry' | 'boostControl' | 'intercooler' | 'waterInjection' | 'nitrousKw' | 'cycle' | 'oilGrade' | 'openWastegate' | 'sharedPins' | 'headers' | 'twinScroll' | 'mufflerPercent' | 'crossPins' | 'idleRpm' | 'flywheelPercent' | 'electricTurboKw' | 'intakeClosingDeg' | 'reedValves' | 'prechamber' | 'leanLambda' | 'fuelFlowKgH' | 'fuelFlowRpm';
interface TuningField {
  key: TuningKey;
  /** Son nom dans le lien de partage. Ne change jamais : les liens déjà partagés en dépendent. */
  code: string;
  /** Une énumération : la position dans le tableau est la valeur envoyée au C++. */
  list?: { value: string }[];
  /** Un nombre : bornes du curseur, et du lien qui le relit. */
  limits?: { min: number; max: number; step: number };
  /** 0 veut dire « d'origine » ou « sans », même hors des bornes. */
  zero?: boolean;
}

/** Dans l'ordre des arguments de `rf_set_tuning` (wasm/exports.cpp) et des champs ajoutés à la fin d'`EngineConfig`. */
export const TUNING_FIELDS: readonly TuningField[] = [
  { key: 'ambientC', code: 'amb', limits: LIMITS.ambientC },
  { key: 'altitudeM', code: 'alt', limits: LIMITS.altitudeM },
  { key: 'startTemp', code: 'start', list: START_TEMPS },
  { key: 'compressionRatio', code: 'cr', limits: LIMITS.compressionRatio, zero: true },
  { key: 'fuelGrade', code: 'grade', list: FUEL_GRADES },
  { key: 'ignitionOffsetDeg', code: 'adv', limits: LIMITS.ignitionOffsetDeg },
  { key: 'fullLoadLambda', code: 'lambda', limits: LIMITS.fullLoadLambda, zero: true },
  { key: 'revLimiter', code: 'lim', list: REV_LIMITERS },
  { key: 'launchRpm', code: 'launch', limits: LIMITS.launchRpm, zero: true },
  { key: 'flatShift', code: 'flat' },
  { key: 'tractionControl', code: 'tc', list: TRACTION_CONTROLS },
  { key: 'dieselInjection', code: 'dinj', list: DIESEL_INJECTIONS },
  { key: 'egr', code: 'egr' },
  { key: 'particulateFilter', code: 'dpf' },
  { key: 'camDurationDeg', code: 'dur', limits: LIMITS.camDurationDeg, zero: true },
  { key: 'camLiftMm', code: 'lift', limits: LIMITS.camLiftMm, zero: true },
  { key: 'lobeSeparationDeg', code: 'lsa', limits: LIMITS.lobeSeparationDeg, zero: true },
  { key: 'valveTiming', code: 'vvt', list: VALVE_TIMINGS },
  { key: 'valveSprings', code: 'springs', list: VALVE_SPRINGS },
  { key: 'turboLayout', code: 'turbos', list: TURBO_LAYOUTS },
  { key: 'variableGeometry', code: 'vgt' },
  { key: 'boostControl', code: 'bc', list: BOOST_CONTROLS },
  { key: 'intercooler', code: 'ic', list: INTERCOOLERS },
  { key: 'waterInjection', code: 'water' },
  { key: 'nitrousKw', code: 'nos', limits: LIMITS.nitrousKw },
  { key: 'cycle', code: 'cycle', list: ENGINE_CYCLES },
  { key: 'oilGrade', code: 'oil', list: OIL_GRADES },
  { key: 'openWastegate', code: 'dump' },
  { key: 'sharedPins', code: 'pins' },
  { key: 'headers', code: 'hdr', list: HEADERS },
  { key: 'twinScroll', code: 'scroll' },
  { key: 'mufflerPercent', code: 'muf', limits: LIMITS.mufflerPercent },
  { key: 'crossPins', code: 'cross' },
  { key: 'idleRpm', code: 'idle', limits: LIMITS.idleRpm, zero: true },
  { key: 'flywheelPercent', code: 'fly', limits: LIMITS.flywheelPercent },
  { key: 'electricTurboKw', code: 'eturbo', limits: LIMITS.electricTurboKw },
  { key: 'intakeClosingDeg', code: 'ivc', limits: LIMITS.intakeClosingDeg },
  { key: 'reedValves', code: 'reed' },
  { key: 'prechamber', code: 'pre', list: PRECHAMBERS },
  { key: 'leanLambda', code: 'lean', limits: LIMITS.leanLambda, zero: true },
  { key: 'fuelFlowKgH', code: 'flow', limits: LIMITS.fuelFlowKgH, zero: true },
  { key: 'fuelFlowRpm', code: 'flowrpm', limits: LIMITS.fuelFlowRpm, zero: true },
];

/** Arguments de rf_set_tuning, dans l'ordre du C : à envoyer juste avant rf_set_config ou rf_set_electric, qui les appliquent. */
export function tuningArgs(c: EngineConfig): number[] {
  return TUNING_FIELDS.map((field) => {
    const value = c[field.key];
    if (field.list) return index(field.list, value as string);
    if (typeof value === 'boolean') return value ? 1 : 0;
    return value as number;
  });
}

/** Arguments de rf_set_car, dans l'ordre du C. */
export function carArgs(c: EngineConfig): number[] {
  return [index(BODIES, c.body), c.massKg, c.rimInch, index(DRIVES, c.drive), index(PLACEMENTS, c.placement), index(INSULATIONS, c.insulation), index(TYRES, c.tyre), c.dragArea, c.downforceArea];
}

/** Arguments de rf_set_gearbox, dans l'ordre du C. */
export function gearboxArgs(c: EngineConfig): number[] {
  return [
    index(BOX_KINDS, c.boxKind),
    c.boxGears,
    index(BOX_FAMILIES, c.boxFamily),
    c.boxFinal,
    index(BOX_TEETH, c.boxTeeth),
    c.boxHelix,
    c.boxModule,
    c.boxLimit,
    index(BOX_FLYWHEELS, c.boxFlywheel),
    c.boxRollerG,
    c.boxClutchIn,
    c.boxContraSpring,
  ];
}

/** Le rapport de chaque vitesse demandé, en famille sur mesure. */
export function gearRatios(c: EngineConfig): number[] {
  return c.boxRatios ? c.boxRatios.split(',').map(Number).filter(Number.isFinite) : [];
}

// ── Lien de partage : le moteur tient dans l'adresse ──

// Les champs ajoutés suivent après un « _ » : la pression, avant eux, peut contenir un point. Toujours à la fin, pour que les anciens liens restent valides.
function encodeCar(c: EngineConfig): string {
  const shaped = c.dragArea !== 0 || c.downforceArea !== 0;
  return `${c.body}.${c.massKg}.${c.rimInch}.${c.drive}.${c.boostBar}_${c.placement}_${c.insulation}_${c.routing}_${c.turboSize}_${c.superchargerKind}_${c.antiLag}_${c.turboPipeMm}_${c.camshaft}_${c.airFilter}_${c.fuelSystem}${shaped ? `_${c.tyre}_${c.dragArea}_${c.downforceArea}` : c.tyre === DEFAULTS.tyre ? '' : `_${c.tyre}`}`;
}

export function encodeConfig(c: EngineConfig): string {
  // Les réglages du socle, s'il y en a, viennent après la boîte : un groupe vide la remplace si elle est celle par défaut.
  const tuning = encodeTuning(c);
  if (c.electric) return `electric~${encodeCar(c)}${tuning ? `~~${tuning}` : ''}`;
  const box = encodeBox(c);
  return [c.cylinders, c.layout, c.displacementCc, c.boreMm, c.redlineRpm, c.exhaust, c.aspiration, c.fuel, c.multiplier, c.pops, c.turboRelease].join('.') + `~${encodeCar(c)}${tuning ? `${box || '~'}~${tuning}` : box}`;
}

/**
 * Les réglages du socle, après un troisième `~` : seulement ceux qui diffèrent du défaut, en `code=valeur` séparés par des
 * virgules (`amb=35,grade=e85,flat=1`). Rien du tout si tous sont au défaut : le lien d'un moteur d'avant ne change pas.
 * Un code inconnu ou une valeur hors liste est ignoré : le lien reste lisible si un réglage s'ajoute ou disparaît.
 */
function encodeTuning(c: EngineConfig): string {
  return TUNING_FIELDS.filter((field) => c[field.key] !== DEFAULTS[field.key])
    .map((field) => {
      const value = c[field.key];
      return `${field.code}=${typeof value === 'boolean' ? (value ? 1 : 0) : value}`;
    })
    .join(',');
}

function decodeTuning(text: string | undefined): Partial<EngineConfig> {
  if (!text) return {};
  const read: Partial<Record<TuningKey, string | number | boolean>> = {};
  for (const pair of text.split(',')) {
    const [code, value = ''] = pair.split('=');
    const field = TUNING_FIELDS.find((item) => item.code === code);
    if (!field) continue;
    if (field.list) {
      if (field.list.some((item) => item.value === value)) read[field.key] = value;
    } else if (typeof DEFAULTS[field.key] === 'boolean') {
      if (value === '0' || value === '1') read[field.key] = value === '1';
    } else {
      const n = Number(value);
      if (value === '' || !Number.isFinite(n)) continue;
      read[field.key] = field.zero && n === 0 ? 0 : clamp(n, field.limits!.min, field.limits!.max);
    }
  }
  return read as Partial<EngineConfig>;
}

/** La boîte, après un second `~` : rien si elle est celle par défaut, et les anciens liens n'en ont pas. */
function encodeBox(c: EngineConfig): string {
  const parts = [c.boxKind, c.boxGears, c.boxFamily, c.boxFinal, c.boxTeeth, c.boxHelix, c.boxModule, c.boxLimit, c.boxFlywheel, c.boxRatios.replaceAll(',', '_')];
  // Les galets, l'embrayage et le ressort suivent, seulement s'ils ne sont pas d'origine : les liens d'avant ne changent pas.
  if (c.boxRollerG || c.boxClutchIn || c.boxContraSpring) parts.push(c.boxRollerG, c.boxClutchIn, c.boxContraSpring);
  const text = parts.join(',');
  const standard = [DEFAULTS.boxKind, DEFAULTS.boxGears, DEFAULTS.boxFamily, DEFAULTS.boxFinal, DEFAULTS.boxTeeth, DEFAULTS.boxHelix, DEFAULTS.boxModule, DEFAULTS.boxLimit, DEFAULTS.boxFlywheel, ''].join(',');
  return text === standard ? '' : `~${text}`;
}

function decodeBox(text: string | undefined): Partial<EngineConfig> {
  if (!text) return {};
  const [kind, gears, family, final, teeth, helix, moduleMm, limit, flywheel, ratios = '', rollerG = '', clutchIn = '', contraSpring = ''] = text.split(',');
  const pickFrom = <T extends string>(list: { value: T }[], value: string, fallback: T): T => list.find((item) => item.value === value)?.value ?? fallback;
  const numberOr = (value: string, low: number, high: number) => {
    const n = Number(value);
    return Number.isFinite(n) && n > 0 ? clamp(n, low, high) : 0;
  };
  return {
    boxKind: pickFrom(BOX_KINDS, kind, DEFAULTS.boxKind),
    boxGears: numberOr(gears, LIMITS.boxGears.min, LIMITS.boxGears.max),
    boxFamily: pickFrom(BOX_FAMILIES, family, DEFAULTS.boxFamily),
    boxFinal: numberOr(final, finalLimits(kind).min, finalLimits(kind).max),
    boxTeeth: pickFrom(BOX_TEETH, teeth, DEFAULTS.boxTeeth),
    boxHelix: numberOr(helix, LIMITS.boxHelix.min, LIMITS.boxHelix.max),
    boxModule: numberOr(moduleMm, LIMITS.boxModule.min, LIMITS.boxModule.max),
    boxLimit: numberOr(limit, torqueLimits(kind).min, torqueLimits(kind).max),
    boxRollerG: numberOr(rollerG, LIMITS.boxRollerG.min, LIMITS.boxRollerG.max),
    boxClutchIn: numberOr(clutchIn, LIMITS.boxClutchIn.min, LIMITS.boxClutchIn.max),
    boxContraSpring: numberOr(contraSpring, LIMITS.boxContraSpring.min, LIMITS.boxContraSpring.max),
    boxFlywheel: pickFrom(BOX_FLYWHEELS, flywheel, DEFAULTS.boxFlywheel),
    boxRatios: ratios
      .split('_')
      .map(Number)
      .filter((ratio) => Number.isFinite(ratio) && ratio > 0)
      .map((ratio) => clamp(ratio, LIMITS.boxRatio.min, LIMITS.boxRatio.max))
      .join(','),
  };
}

function decodeCar(text: string | undefined): Partial<EngineConfig> {
  // Les anciens liens n'ont pas de voiture : on garde celle par défaut.
  if (!text) return {};
  // « twin_screw » contient le séparateur : on le met à part le temps de couper. Le format du lien ne change pas.
  const [main, placement, insulation, routing, turboSize, chargerField, antiLag, turboPipe, camshaft, airFilter, fuelSystem, tyre, dragArea, downforceArea] = text.replace('_twin_screw', '_twin-screw').split('_');
  const superchargerKind = chargerField?.replace('-', '_');
  // La pression peut contenir un point : tout ce qui suit la transmission lui appartient.
  const [body, mass, rim, drive, ...pressure] = main.split('.');
  const bar = Number(pressure.join('.'));
  const chosenBody = BODIES.find((item) => item.value === body)?.value;
  const chosenDrive = DRIVES.find((item) => item.value === drive)?.value;
  if (!chosenBody || !chosenDrive || !Number.isFinite(Number(mass)) || !Number.isFinite(Number(rim))) return {};
  return {
    body: chosenBody,
    drive: chosenDrive,
    massKg: clamp(Number(mass), LIMITS.massKg.min, LIMITS.massKg.max),
    rimInch: clamp(Number(rim), rimLimits(chosenBody).min, rimLimits(chosenBody).max),
    ...(pressure.length && Number.isFinite(bar) ? { boostBar: clamp(bar, LIMITS.boostBar.min, LIMITS.boostBar.max) } : {}),
    // Les anciens liens n'ont rien de tout cela : la carrosserie dit où est le moteur, le reste garde sa valeur.
    placement: PLACEMENTS.find((item) => item.value === placement)?.value ?? BODIES.find((item) => item.value === body)!.placement,
    ...(INSULATIONS.some((item) => item.value === insulation) ? { insulation: insulation as Insulation } : {}),
    ...(ROUTINGS.some((item) => item.value === routing) ? { routing: routing as Routing } : {}),
    ...(TURBO_SIZES.some((item) => item.value === turboSize) ? { turboSize: turboSize as TurboSize } : {}),
    ...(SUPERCHARGER_KINDS.some((item) => item.value === superchargerKind) ? { superchargerKind: superchargerKind as SuperchargerKind } : {}),
    ...(ANTI_LAGS.some((item) => item.value === antiLag) ? { antiLag: antiLag as AntiLag } : {}),
    ...(turboPipe !== undefined && Number.isFinite(Number(turboPipe)) ? { turboPipeMm: clamp(Number(turboPipe), LIMITS.turboPipeMm.min, LIMITS.turboPipeMm.max) } : {}),
    ...(CAMSHAFTS.some((item) => item.value === camshaft) ? { camshaft: camshaft as Camshaft } : {}),
    ...(AIR_FILTERS.some((item) => item.value === airFilter) ? { airFilter: airFilter as AirFilter } : {}),
    ...(FUEL_SYSTEMS.some((item) => item.value === fuelSystem) ? { fuelSystem: fuelSystem as FuelSystem } : {}),
    ...(TYRES.some((item) => item.value === tyre) ? { tyre: tyre as Tyre } : {}),
    ...(Number(dragArea) > 0 ? { dragArea: clamp(Number(dragArea), LIMITS.dragArea.min, LIMITS.dragArea.max) } : {}),
    ...(Number(downforceArea) > 0 ? { downforceArea: clamp(Number(downforceArea), LIMITS.downforceArea.min, LIMITS.downforceArea.max) } : {}),
  };
}

export function decodeConfig(link: string): EngineConfig | null {
  const [text, carText, boxText, tuningText] = link.split('~');
  const car = { ...decodeCar(carText), ...decodeBox(boxText), ...decodeTuning(tuningText) };
  if (text === 'electric') return { ...DEFAULTS, electric: true, ...car };
  // Le multiplicateur peut contenir un point : on lit depuis les deux bouts.
  const parts = text.split('.');
  if (parts.length < 11) return null;
  const [cylinders, layout, cc, bore, redline, exhaust, aspiration, fuel] = parts;
  const pops = parts[parts.length - 2];
  const release = parts[parts.length - 1];
  const multiplier = Number(parts.slice(8, parts.length - 2).join('.'));
  const known = <T extends string>(list: { value: T }[], value: string): T | null =>
    list.find((item) => item.value === value)?.value ?? null;
  const parsed = {
    layout: known(LAYOUTS, layout),
    exhaust: known(EXHAUSTS, exhaust),
    aspiration: known(ASPIRATIONS, aspiration),
    fuel: known(FUELS, fuel),
    pops: known(POPS, pops),
    turboRelease: known(RELEASES, release),
  };
  if (Object.values(parsed).some((value) => value === null)) return null;
  if (!CYLINDERS.includes(Number(cylinders))) return null;
  const numbers = [Number(cc), Number(bore), Number(redline), multiplier];
  if (numbers.some((value) => !Number.isFinite(value))) return null;
  return coherentConfig({
    ...DEFAULTS,
    ...car,
    ...(parsed as Pick<EngineConfig, 'layout' | 'exhaust' | 'aspiration' | 'fuel' | 'pops' | 'turboRelease'>),
    cylinders: Number(cylinders),
    displacementCc: clamp(numbers[0], displacementLimits(Number(cylinders)).min, displacementLimits(Number(cylinders)).max),
    boreMm: clamp(numbers[1], boreLimits(Number(cylinders)).min, boreLimits(Number(cylinders)).max),
    redlineRpm: clamp(numbers[2], LIMITS.redlineRpm.min, LIMITS.redlineRpm.max),
    multiplier: 0,
  });
}
