import { carArgs, configArgs, gearboxArgs, gearRatios, tuningArgs, type EngineConfig } from './config';
import { t } from './i18n.svelte';
import type { RoadNoise } from './roadNoise';

export const Mode = { Off: 0, Neutral: 1, Drive: 2, Lap: 3, Manual: 4 } as const;
export type ModeValue = (typeof Mode)[keyof typeof Mode];

/** Même ordre que `Listener` en C++. */
export const Listener = { Outside: 0, Cabin: 1, EngineBay: 2, Front: 3, Side: 4, Far: 5, Pipe: 6, Microphone: 7 } as const;
export type ListenerValue = (typeof Listener)[keyof typeof Listener];

export const KW_TO_HP = 1.35962;

/**
 * Le son se calcule à 48 kHz, quelle que soit la carte son : le navigateur rééchantillonne. Le simulateur n'est pas invariant en
 * fréquence d'échantillonnage (ses bruits filtrés gardent leur variance par échantillon : −6 dB à 192 kHz), et une interface à
 * 192 kHz lui demanderait quatre fois plus de calcul. Tout le monde entend donc le même moteur, celui de la CLI à `--rate 48000`.
 */
export const SIMULATION_RATE = 48000;

/** Ce que le son met au plus à partir : une enceinte sans fil qui se réveille prend quelques secondes. */
const AUDIO_START_MS = 8000;

/** Le son n'est pas parti : sans sortie audio, Firefox ne rend jamais la main (`resume` reste en attente, sans erreur). */
export class NoAudioOutput extends Error {}

/** Une étape du départ du son, ou `NoAudioOutput` si elle ne finit pas à temps. */
function audioStep<T>(step: Promise<T>): Promise<T> {
  let timer: ReturnType<typeof setTimeout> | undefined;
  const late = new Promise<never>((_, reject) => {
    timer = setTimeout(() => reject(new NoAudioOutput()), AUDIO_START_MS);
  });
  return Promise.race([step, late]).finally(() => clearTimeout(timer));
}

function audioContextAt(rate: number): AudioContext {
  try {
    return new AudioContext({ latencyHint: 'interactive', sampleRate: rate });
  } catch {
    // Un navigateur qui refuse cette fréquence garde la sienne.
    return new AudioContext({ latencyHint: 'interactive' });
  }
}

export interface Telemetry {
  rpm: number;
  speed: number;
  gear: number;
  throttle: number;
  load: number;
  boost: number;
  /** L'arbre, en part de sa vitesse nominale : 1 au point nominal d'un turbo moyen. */
  turbine: number;
  turboRelease: number;
  /** L'arbre du turbo (tr/min), calculé par le bilan de puissance : la vraie vitesse, pas une estimation. */
  turboRpm: number;
  /** Pressions, en bar au-dessus de l'atmosphère : avant le papillon, après lui, en sortie de compresseur, en entrée, avant la turbine. */
  turboCharge: number;
  turboPlenum: number;
  turboOutlet: number;
  turboInlet: number;
  turboExhaust: number;
  /** Soupape de décharge de la turbine (wastegate) et de l'admission (blow-off) : 0 fermée, 1 ouverte. */
  turboWastegate: number;
  turboBlowoff: number;
  /** Débit du compresseur (kg/s) : négatif quand l'air revient, au pompage. */
  turboFlow: number;
  /** Températures (°C) : sortie du compresseur, sortie de l'échangeur, entrée de la turbine. */
  turboOutC: number;
  turboCoolC: number;
  /** L'air à l'entrée de l'admission, à ce régime : ce que `intakeAirK` donne au couple. */
  intakeAirC: number;
  turboGasC: number;
  /** L'anti-lag travaille en ce moment (0 ou 1) : lu de la simulation, jamais déduit de la pédale. */
  antiLag: number;
  /** Chaleur libérée hors du travail du piston (kW), air envoyé au collecteur (kg/s), couple retiré (Nm). */
  antiLagHeatKw: number;
  antiLagAirFlow: number;
  antiLagLostNm: number;
  /**
   * La régulation de pression, en bar absolus : la pression que vise la wastegate (ressort) ou le calculateur (électronique,
   * selon le rapport), et celle qui règne avant le papillon. Le rapport cyclique de l'électrovanne, 0 à 1 ; −1 sans électrovanne.
   */
  boostTargetBar: number;
  boostChargeBar: number;
  boostDuty: number;
  /** Le compresseur mécanique : l'arbre (tr/min), ce qu'il prend au vilebrequin (kW), la part du débit rendue à l'entrée. Les pressions et températures sont les mêmes champs que pour un turbo. */
  chargerRpm: number;
  chargerKw: number;
  chargerSpill: number;
  torque: number;
  power: number;
  clutch: number;
  /** Arbre primaire, derrière le disque (tr/min). */
  clutchInputRpm: number;
  /** Puissance dissipée par le glissement (kW), et couple transmis (Nm). */
  clutchSlipKw: number;
  clutchTorque: number;
  wheelRpm: number;
  slip: number;
  pops: number;
  cut: number;
  shifting: number;
  cranking: number;
  stalled: number;
  lugging: number;
  /** Le trajet du pilote automatique : l'étape (position dans `LEG_KINDS`), la vitesse visée, la pente, et la voiture à bout de forces. */
  legKind: number;
  legTarget: number;
  gradePct: number;
  underpowered: number;
  /** Niveau estimé à la position d'écoute, pondéré A, constante de temps « fast ». Ne dépend pas du volume. */
  levelDbA: number;
  /** Où est la tête, en mètres : au sol et au centre de la voiture, x vers l'avant, y vers la gauche. */
  listenerX: number;
  listenerY: number;
  listenerZ: number;
  peak: number;
  /** Arbre de sortie de boîte, avant le pont (tr/min). */
  outputRpm: number;
  meshed: number;
  /** Étape du passage : 0 aucune, 1 débrayage, 2 sortie, 3 course, 4 synchronisation, 5 engagement, 6 rembrayage, 7 relais. */
  shiftStep: number;
  /** Écart de vitesses sous le baladeur qui force (rad/s). */
  grinding: number;
  overload: number;
  boxWear: number;
  boxBroken: number;
  /** Le rapport visé par le passage en cours : 0 aucun ou point mort, -1 marche arrière. */
  boxPending: number;
  /** Écart de vitesses sur le cône pendant la synchronisation (rad/s). */
  boxConeSlip: number;
  /** Force du dernier choc de claquement, et position des quatre roues folles du modèle dans leur jeu (-1 à 1). */
  boxRattle: number;
  boxLoose0: number;
  boxLoose1: number;
  boxLoose2: number;
  boxLoose3: number;
  /** Une CVT : le rapport de ses poulies (0 sur une autre boîte), le rapport simulé (0 en D), le serrage (bar), la glissade de la courroie (m/s). */
  cvtRatio: number;
  cvtStep: number;
  cvtClampBar: number;
  cvtSlipMs: number;
  /** Un variateur à galets : la course de ses flasques (mm), et la vitesse de la poulie menée, avant l'embrayage (tr/min). */
  rollerTravel: number;
  secondaryRpm: number;
  /** Consommation estimée : débit instantané (L/h), et L/100 km en roulant (0 à l'arrêt : la valeur n'a pas de sens). */
  fuelLph: number;
  fuelLper100km: number;
  /** Depuis la remise à zéro : litres brûlés, moyenne (L/100 km), distance (km), CO₂ moyen (g/km). */
  fuelTripL: number;
  fuelAvgLper100km: number;
  tripKm: number;
  co2GPerKm: number;
  /** Huile brûlée, ordre de grandeur : débit (g/h), total (mL), moyenne (mL/1000 km). */
  oilGph: number;
  oilTripMl: number;
  oilMlPer1000km: number;
  /** Électrique, à la batterie : instantané et moyenne (kWh/100 km), total (kWh, net de la récupération). */
  energyKwhPer100km: number;
  energyAvgKwhPer100km: number;
  energyTripKwh: number;
  /**
   * Les températures du moteur (°C) : eau, huile, métal ; le calorstat (0 à 1) et le ventilateur (0 ou 1) ; la viscosité de
   * l'huile (mPa·s). Le réseau tourne toujours ; il n'agit qu'après un départ à froid, et alors : frottements en plus (Nm),
   * ralenti visé en plus (tr/min), carburant en plus (part), et les frottements du moteur chaud à ce régime (Nm).
   */
  coolantC: number;
  oilC: number;
  metalC: number;
  thermostat: number;
  fan: number;
  oilViscosity: number;
  coldFrictionNm: number;
  coldIdleRpm: number;
  coldEnrichment: number;
  warmFrictionNm: number;
  /** Le cliquetis, quand la combustion n'est plus celle d'origine : avance appliquée et limite (° avant le PMH), avance retirée par le capteur (°), part des cycles qui cliquettent (0-1). Tout à 0 sinon. */
  sparkAdvance: number;
  knockLimit: number;
  knockRetard: number;
  knockShare: number;
  /**
   * Le calculateur, lu de la simulation : l'avance face à la carte d'origine (°, positif plus tôt), le λ demandé (0 sans
   * objet), la part des explosions qui ont lieu (0 à 1), le rupteur, le launch control, le passage à fond (0 ou 1), et la
   * part du couple que retire l'antipatinage (0 à 1).
   */
  ecuAdvance: number;
  ecuLambda: number;
  ecuFired: number;
  ecuLimiter: number;
  ecuLaunch: number;
  ecuFlat: number;
  ecuTraction: number;
  /** Le filtre à particules : remplissage (0 après une régénération, 1 à la suivante), contre-pression (kPa), régénération (0 ou 1), température (°C). */
  dpfLoad: number;
  dpfKpa: number;
  dpfRegen: number;
  dpfC: number;
  /** Part de gaz d'échappement recirculés dans la charge, en ce moment. */
  egrShare: number;
  /** La distribution variable : le second profil est en prise (0 ou 1), et l'avance du déphaseur d'admission (degrés de vilebrequin). */
  camHigh: number;
  camPhaser: number;
  /**
   * Deux turbos, twincharger, aubes (twin_turbo.cpp). Le second arbre (tr/min), sa pression avant turbine (bar relatifs), sa
   * soupape, son débit (kg/s), son gaz (°C) ; l'ouverture des aubes de chacun (0 fermées, 1 grandes ouvertes) ; l'étape d'un
   * séquentiel (0 le primaire seul, 1 le secondaire lancé à part, 2 les deux), sa vanne d'échappement (0 à 1) et son clapet
   * d'admission ouvert (0 ou 1) ; l'embrayage du compresseur d'un twincharger (0 ou 1), son volet (1 ouvert) et la pression
   * entre les deux étages. Tout à zéro sur un turbo simple.
   */
  turbo2Rpm: number;
  turbo2Exhaust: number;
  turbo2Wastegate: number;
  turbo2Flow: number;
  turbo2GasC: number;
  turboVane: number;
  turbo2Vane: number;
  twinStage: number;
  twinValve: number;
  twinOnline: number;
  chargerClutch: number;
  chargerFlap: number;
  chargerInterstage: number;
  /** L'air de charge : au collecteur, après l'échangeur, l'eau et le protoxyde (°C) ; la boucle d'un air-eau (°C) ; l'eau injectée (g/s). */
  chargeC: number;
  chargeWaterC: number;
  waterGps: number;
  /** La bouteille de protoxyde : pression relative (bar), ce qu'il en reste (kg), ce qui en sort (g/s, 0 fermé). */
  nitrousBar: number;
  nitrousKg: number;
  nitrousFlow: number;
  /**
   * Le démarrage (cold_start.hpp) : la tension de la batterie (V : à vide, sous le démarreur, ou celle de l'alternateur moteur
   * tournant ; 0 sur l'électrique), le courant du démarreur (A), le démarrage raté (1), le préchauffage restant (s).
   */
  batteryV: number;
  starterA: number;
  startFailed: number;
  preheat: number;
  /**
   * La batterie, pour les jauges moteur coupé (`rf_battery_state`) : sa charge (0 à 1), l'acide appauvri dans ses plaques (A·s)
   * et sa température (°C), nœud du réseau thermique qui suit l'arrêt avec son inertie.
   */
  batteryCharge: number;
  batteryDrawnAs: number;
  batteryC: number;
}

/**
 * Ce que montrent les jauges quand le son ne le dit pas, calculé par le C++ : l'eau, l'huile, la batterie (°C) et sa tension à
 * vide (V). Avant le premier démarrage, l'état au départ (`Spec.start*`) ; moteur coupé, `Engine.restingThermal`.
 */
export interface RestingState {
  coolantC: number;
  oilC: number;
  batteryC: number;
  batteryV: number;
}

export const IDLE_TELEMETRY: Telemetry = {
  rpm: 0, speed: 0, gear: 0, throttle: 0, load: 0, boost: 0, turbine: 0, turboRelease: 0, turboRpm: 0, turboCharge: 0, turboPlenum: 0, turboOutlet: 0, turboInlet: 0, turboExhaust: 0, turboWastegate: 0, turboBlowoff: 0, turboFlow: 0, turboOutC: 20, turboCoolC: 20, intakeAirC: 20, turboGasC: 20, antiLag: 0, antiLagHeatKw: 0, antiLagAirFlow: 0, antiLagLostNm: 0, boostTargetBar: 0, boostChargeBar: 0, boostDuty: -1, chargerRpm: 0, chargerKw: 0, chargerSpill: 0, torque: 0, power: 0, clutch: 0, clutchInputRpm: 0, clutchSlipKw: 0, clutchTorque: 0, wheelRpm: 0, slip: 0, pops: 0, cut: 0, shifting: 0, cranking: 0, stalled: 0, lugging: 0, legKind: 0, legTarget: 0, gradePct: 0, underpowered: 0, levelDbA: 0, listenerX: 0, listenerY: 0, listenerZ: 0, peak: 0, outputRpm: 0, meshed: 0, shiftStep: 0, grinding: 0, overload: 0, boxWear: 0, boxBroken: 0, boxPending: 0, boxConeSlip: 0, boxRattle: 0, boxLoose0: 0, boxLoose1: 0, boxLoose2: 0, boxLoose3: 0, cvtRatio: 0, cvtStep: 0, cvtClampBar: 0, cvtSlipMs: 0, rollerTravel: 0, secondaryRpm: 0, fuelLph: 0, fuelLper100km: 0, fuelTripL: 0, fuelAvgLper100km: 0, tripKm: 0, co2GPerKm: 0, oilGph: 0, oilTripMl: 0, oilMlPer1000km: 0, energyKwhPer100km: 0, energyAvgKwhPer100km: 0, energyTripKwh: 0,
  coolantC: 20, oilC: 20, metalC: 20, thermostat: 0, fan: 0, oilViscosity: 0, coldFrictionNm: 0, coldIdleRpm: 0, coldEnrichment: 0, warmFrictionNm: 0,
  sparkAdvance: 0, knockLimit: 0, knockRetard: 0, knockShare: 0,
  ecuAdvance: 0, ecuLambda: 0, ecuFired: 1, ecuLimiter: 0, ecuLaunch: 0, ecuFlat: 0, ecuTraction: 0,
  dpfLoad: 0, dpfKpa: 0, dpfRegen: 0, dpfC: 0, egrShare: 0,
  camHigh: 0, camPhaser: 0,
  turbo2Rpm: 0, turbo2Exhaust: 0, turbo2Wastegate: 0, turbo2Flow: 0, turbo2GasC: 20, turboVane: 0, turbo2Vane: 0, twinStage: 0, twinValve: 0, twinOnline: 0, chargerClutch: 0, chargerFlap: 0, chargerInterstage: 0,
  chargeC: 20, chargeWaterC: 20, waterGps: 0, nitrousBar: 0, nitrousKg: 0, nitrousFlow: 0,
  batteryV: 0, starterA: 0, startFailed: 0, preheat: 0, batteryCharge: 1, batteryDrawnAs: 0, batteryC: 20,
};

export interface CurvePoint {
  rpm: number;
  torque: number;
  hp: number;
}

/** Une vitesse de la boîte montée. */
export interface BoxGear {
  gear: number;
  driver: number;
  driven: number;
  ratio: number;
  overall: number;
  /** Rapport de conduite total : plus il est grand, plus l'engrènement est doux. */
  contact: number;
  /** Vitesse au régime maximal (km/h). */
  topKmh: number;
  /** Fréquence d'engrènement à 3000 tr/min. */
  meshHz: number;
  /** Prise directe : pas de denture chargée dans la boîte. */
  direct: boolean;
}

/** La boîte telle qu'elle est construite : tout découle des réglages, rien n'est saisi à la main. */
export interface BoxSpec {
  kind: number;
  gears: BoxGear[];
  finalDrive: number;
  finalPinion: number;
  finalRing: number;
  inputDriver: number;
  inputDriven: number;
  reverseOverall: number;
  limit: number;
  moduleMm: number;
  helix: number;
  center: number;
  inertia: number;
  efficiency: number;
  /** Boîte longitudinale : une paire en prise constante et un arbre intermédiaire. */
  threeShafts: boolean;
  /** Pont à couple conique. */
  hypoid: boolean;
  /** Largeur de denture (mm), dents de la couronne d'engagement, rayon du cône de synchro (mm). */
  faceMm: number;
  dogTeeth: number;
  coneRadiusMm: number;
  /** Marche arrière, en denture droite : pignon, intermédiaire, roue. */
  reverseTeeth: [number, number, number];
  /** Le variateur d'une CVT, `null` sur une autre boîte. */
  cvt: CvtBox | null;
  /** Celui d'un scooter, `null` sur une autre boîte. */
  roller: RollerBox | null;
}

/** Un variateur : ses rapports extrêmes, et ses cotes (mm). */
export interface CvtBox {
  low: number;
  high: number;
  centerMm: number;
  beltMm: number;
  elementMm: number;
  elements: number;
}

/** Un variateur à galets : ses rapports extrêmes, ses cotes (mm), ses galets (g), et les régimes (tr/min) où l'embrayage prend et où le moteur se cale. */
export interface RollerBox {
  low: number;
  high: number;
  centerMm: number;
  beltMm: number;
  widthMm: number;
  cogs: number;
  rollers: number;
  rollerG: number;
  stockRollerG: number;
  travelMm: number;
  clutchInRpm: number;
  stockClutchInRpm: number;
  springN: number;
  heldRpm: number;
}

/** La fiche du variateur à galets, dans l'ordre de `rf_roller_spec`. */
export function rollerBox(read: (which: number) => number): RollerBox {
  return {
    low: read(0), high: read(1), centerMm: read(2), beltMm: read(3), widthMm: read(4), cogs: read(5), rollers: read(6), rollerG: read(7), stockRollerG: read(8),
    travelMm: read(9), clutchInRpm: read(10), stockClutchInRpm: read(11), springN: read(12), heldRpm: read(13),
  };
}

/** Ce qu'affiche le levier : N, R, le rapport engagé, et D sur une CVT tant qu'elle ne simule pas de rapports. */
export function gearLabel(t: Pick<Telemetry, 'gear' | 'cvtRatio' | 'cvtStep'>): string {
  if (t.gear === 0) return 'N';
  if (t.gear < 0) return 'R';
  return t.cvtRatio > 0 && t.cvtStep === 0 ? 'D' : String(t.gear);
}

export const EMPTY_BOX: BoxSpec = { kind: 0, gears: [], finalDrive: 0, finalPinion: 0, finalRing: 0, inputDriver: 0, inputDriven: 0, reverseOverall: 0, limit: 0, moduleMm: 0, helix: 0, center: 0, inertia: 0, efficiency: 0, threeShafts: false, hypoid: false, faceMm: 0, dogTeeth: 0, coneRadiusMm: 0, reverseTeeth: [0, 0, 0], cvt: null, roller: null };

/** Fiche technique, calculée par le moteur C++ pour ce réglage. */
export interface Spec {
  idle: number;
  redline: number;
  peakTorque: number;
  peakTorqueRpm: number;
  peakHp: number;
  peakHpRpm: number;
  gears: number;
  ratios: number[];
  /** Le turbo monté : diamètre de la roue (mm), inertie de l'arbre (kg·m²). Sur un biturbo, ceux de l'un des deux. */
  turboWheelMm: number;
  turboInertia: number;
  /** Le nombre d'arbres de turbo (0, 1 ou 2), et le régime où s'ouvre l'embrayage du compresseur d'un twincharger (0 sans). */
  turboUnits: number;
  chargerOffRpm: number;
  /** À la puissance maximale : la perte du filtre (kPa) et la température de l'air admis (°C). */
  intakeDropKpa: number;
  intakeAirC: number;
  /** Le compresseur monté : rapport d'entraînement, volume engendré (L par tour), diamètre de la roue (mm). */
  chargerRatio: number;
  chargerVolume: number;
  chargerWheelMm: number;
  zeroTo100: number;
  topSpeed: number;
  starter: { direct: boolean; kw: number; ring: number; pinion: number; helix: number };
  /** Le carburateur, s'il y en a un : corps, col du venturi, perte de charge à la puissance maximale. */
  carb: { throats: number; throatMm: number; dropKpa: number };
  /** La combustion : le taux réel, son rendement face au taux d'origine, la plus petite marge au cliquetis à pleine charge (°, négative s'il cliquette) et son régime, le capteur. */
  combustion: { ratio: number; efficiency: number; marginDeg: number; marginRpm: number; sensor: boolean };
  /**
   * La carte du calculateur, à pleine charge et au régime de la puissance maximale : l'avance demandée (° avant le point
   * mort haut), le couple face à la carte d'origine, et le gaz à la sortie des cylindres, réglé et d'origine (°C).
   */
  ecu: { rpm: number; sparkDeg: number; fullShare: number; exhaustC: number; stockExhaustC: number };
  /**
   * La distribution (`rf_valve_sheet`) : régime d'affolement (0 sans soupapes), masse ramenée à la soupape (g), ressort posé et à
   * pleine levée (N), fréquence propre de la chaîne (Hz), rapport du culbuteur.
   */
  valves: { floatRpm: number; massG: number; seatN: number; openN: number; naturalHz: number; ratio: number };
  /** Le kit de protoxyde : le régime à partir duquel il s'ouvre, pied au plancher (0 sans kit). */
  nitrousRpm: number;
  curve: CurvePoint[];
  box: BoxSpec;
  /**
   * L'injection, calculée (0 là où elle n'a pas de sens) : refroidissement de la charge d'une injection directe (K) et remplissage
   * gagné (part), pression d'injection à pleine charge (bar), couple gagné à 1500 tr/min par la rampe commune (part), claquement
   * au ralenti face à la pompe mécanique (dB), recirculation la plus forte (part), contre-pression du filtre propre et plein (kPa).
   */
  injection: { coolingK: number; fillGain: number; railBar: number; lowEnd: number; knockDb: number; egr: number; dpfCleanKpa: number; dpfFullKpa: number };
  /** La came, telle que le C++ la calcule (voir `rf_cam_spec`) : calage à 1 mm du profil de base et du second, croisement, fermeture de l'admission après le point mort bas, compression effective, régime de bascule, et le ralenti qu'elle donne. */
  cam: CamSpec;
  /**
   * L'eau et l'huile au départ (°C), selon le temps d'arrêt choisi, à l'air du jour : calculées par le réseau thermique
   * (`rf_start_thermal`). Ce que montrent les jauges avant le premier démarrage. NaN tant que rien n'est calculé.
   */
  startCoolantC: number;
  startOilC: number;
  /** La batterie au départ, du même réseau : sa température (°C) et sa tension à vide, pleine et reposée (V). */
  startBatteryC: number;
  startBatteryV: number;
}

export interface CamSpec {
  ivo: number;
  ivc: number;
  evo: number;
  evc: number;
  liftMm: number;
  overlap: number;
  ivcAbdc: number;
  effectiveRatio: number;
  switchRpm: number;
  idleKpa: number;
  idleResidual: number;
  idleCov: number;
  seatDeg: number;
  high: { ivo: number; ivc: number; evo: number; evc: number };
  /** La détente effective, son rapport à la compression effective (1 sur un cycle d'Otto), et la levée de l'admission. */
  atkinson: number;
  expansionRatio: number;
  intakeLiftMm: number;
}

export const EMPTY_CAM: CamSpec = { ivo: 0, ivc: 0, evo: 0, evc: 0, liftMm: 0, overlap: 0, ivcAbdc: 0, effectiveRatio: 0, switchRpm: 0, idleKpa: 0, idleResidual: 0, idleCov: 0, seatDeg: 0, high: { ivo: 0, ivc: 0, evo: 0, evc: 0 }, atkinson: 1, expansionRatio: 0, intakeLiftMm: 0 };

/** La voiture vue de dessus, en mètres (voir `Telemetry.listenerX`), pour la placer sur le plan. */
export interface CarPlan {
  length: number;
  width: number;
  height: number;
  seat: { x: number; y: number };
  seatZ: number;
  engineX: number;
  engineZ: number;
  /** Échappement A et B, admission, compartiment, plancher, route : dans l'ordre de `Source` en C++. */
  sources: { x: number; y: number; z: number }[];
}

/** Ce que ce réglage donnerait à un sonomètre : des estimations, mesurées en jouant le son. */
export interface SoundSheet {
  standstill: number;
  outsideFull: number;
  cabinIdle: number;
  cabinFull: number;
  /** Ce que retient la ligne par rapport à un tube droit (dB), bande par bande. */
  lineLoss: { hz: number; db: number }[];
}

export const EMPTY_SPEC: Spec = { idle: 0, redline: 7000, peakTorque: 0, peakTorqueRpm: 0, peakHp: 0, peakHpRpm: 0, gears: 0, ratios: [], turboWheelMm: 0, turboInertia: 0, turboUnits: 0, chargerOffRpm: 0, intakeDropKpa: 0, intakeAirC: 20, chargerRatio: 0, chargerVolume: 0, chargerWheelMm: 0, zeroTo100: 0, topSpeed: 0, starter: { direct: false, kw: 0, ring: 0, pinion: 0, helix: 0 }, carb: { throats: 0, throatMm: 0, dropKpa: 0 }, nitrousRpm: 0, combustion: { ratio: 0, efficiency: 1, marginDeg: 0, marginRpm: 0, sensor: false }, ecu: { rpm: 0, sparkDeg: 0, fullShare: 1, exhaustC: 0, stockExhaustC: 0 }, curve: [], box: EMPTY_BOX, injection: { coolingK: 0, fillGain: 0, railBar: 0, lowEnd: 0, knockDb: 0, egr: 0, dpfCleanKpa: 0, dpfFullKpa: 0 }, cam: EMPTY_CAM, valves: { floatRpm: 0, massG: 0, seatN: 0, openN: 0, naturalHz: 0, ratio: 0 }, startCoolantC: Number.NaN, startOilC: Number.NaN, startBatteryC: Number.NaN, startBatteryV: Number.NaN };

interface RfExports {
  memory: WebAssembly.Memory;
  _initialize?: () => void;
  rf_init(rate: number): void;
  rf_buffer(): number;
  rf_buffer_right(): number;
  rf_antilag_active(): number;
  rf_antilag_heat_kw(): number;
  rf_antilag_air_flow(): number;
  rf_antilag_lost_nm(): number;
  rf_boost_target(): number;
  rf_boost_charge(): number;
  rf_boost_duty(): number;
  /** L'air de charge (télémétrie : charge_air.cpp) ; le régime d'activation du kit, pour la fiche (0 sans kit). */
  rf_charge_c(): number;
  rf_charge_water_c(): number;
  rf_water_gps(): number;
  rf_nitrous_bar(): number;
  rf_nitrous_kg(): number;
  rf_nitrous_flow(): number;
  rf_nitrous_refill(): void;
  rf_nitrous_activation_rpm(): number;
  /** Le démarrage : la clé relâchée, la batterie (V), le démarreur (A), le démarrage raté, le préchauffage restant (s). */
  rf_release_key(): void;
  rf_battery_v(): number;
  rf_starter_a(): number;
  rf_start_failed(): number;
  rf_preheat(): number;
  /** La batterie : 0 sa charge, 1 l'acide appauvri (A·s), 2 sa température (°C) ; et sa tension à vide après un repos. */
  rf_battery_state(which: number): number;
  rf_rest_battery_v(charge: number, drawnAs: number, celsius: number, seconds: number): number;
  rf_render(frames: number): void;
  rf_render_stereo(frames: number): void;
  rf_set_listener(listener: number): void;
  rf_set_listener_position(x: number, y: number, z: number): void;
  rf_car_length(): number;
  rf_car_width(): number;
  rf_car_height(): number;
  rf_seat_x(): number;
  rf_seat_y(): number;
  rf_seat_z(): number;
  rf_engine_x(): number;
  rf_engine_z(): number;
  rf_source_x(source: number): number;
  rf_source_y(source: number): number;
  rf_source_z(source: number): number;
  rf_sheet_level(item: number): number;
  rf_sheet_line_loss(fromHz: number, toHz: number): number;
  rf_set_config(...args: number[]): void;
  /** Les réglages du socle moteur : posés, pas appliqués. Juste avant rf_set_config ou rf_set_electric. */
  rf_set_tuning(...args: number[]): void;
  rf_intake_air_c(rpm: number): number;
  rf_intake_drop_kpa(rpm: number): number;
  rf_turbo_wheel_mm(): number;
  rf_turbo_inertia(): number;
  rf_supercharger_ratio(): number;
  rf_supercharger_volume(): number;
  rf_supercharger_wheel_mm(): number;
  rf_set_electric(): void;
  rf_set_car(...args: number[]): void;
  rf_set_mode(mode: number): void;
  rf_set_shift_mode(mode: number): void;
  rf_set_scenario(scenario: number): void;
  rf_scenario_seconds(): number;
  rf_crank(): void;
  rf_set_controls(pedal: number, brake: number, clutch: number): void;
  rf_set_volume(volume: number): void;
  rf_set_road_noise(wind: number, tyres: number): void;
  rf_torque_at(rpm: number): number;
  rf_power_at(rpm: number): number;
  rf_peak_torque(): number;
  rf_peak_torque_rpm(): number;
  rf_peak_power(): number;
  rf_peak_power_rpm(): number;
  rf_idle_rpm(): number;
  rf_redline(): number;
  rf_gears(): number;
  rf_overall_ratio(gear: number): number;
  rf_zero_to_100(): number;
  rf_top_speed(): number;
  rf_starter_direct(): number;
  rf_starter_kw(): number;
  rf_carb_throats(): number;
  rf_carb_throat_mm(): number;
  rf_carb_drop_kpa(): number;
  rf_compression_ratio(): number;
  rf_compression_efficiency(): number;
  rf_knock_sensor(): number;
  rf_knock_margin_deg(): number;
  rf_knock_margin_rpm(): number;
  rf_spark_advance(): number;
  rf_knock_limit(): number;
  rf_knock_retard(): number;
  rf_knock_share(): number;
  rf_injection_figure(item: number): number;
  rf_dpf_kpa_at(full: number): number;
  rf_dpf_load(): number;
  rf_dpf_kpa(): number;
  rf_dpf_regen(): number;
  rf_dpf_c(): number;
  rf_egr_share(): number;
  rf_cam_spec(which: number): number;
  rf_cam_high(): number;
  rf_cam_phaser(): number;
  rf_valve_sheet(item: number): number;
  rf_turbo_units(): number;
  rf_turbo2_rpm(): number;
  rf_turbo2_exhaust(): number;
  rf_turbo2_wastegate(): number;
  rf_turbo2_flow(): number;
  rf_turbo2_gas_c(): number;
  rf_turbo_vane(): number;
  rf_turbo2_vane(): number;
  rf_twin_stage(): number;
  rf_twin_valve(): number;
  rf_twin_online(): number;
  rf_charger_clutch(): number;
  rf_charger_flap(): number;
  rf_charger_interstage(): number;
  rf_charger_off_rpm(): number;
  rf_starter_ring(): number;
  rf_starter_pinion(): number;
  rf_starter_helix(): number;
  rf_set_gearbox(...args: number[]): void;
  rf_set_gear_ratio(gear: number, ratio: number): void;
  rf_reverse_ratio(): number;
  rf_box_ratio(gear: number): number;
  rf_box_driver(gear: number): number;
  rf_box_driven(gear: number): number;
  rf_box_contact(gear: number): number;
  rf_box_mesh_hz(gear: number, inputRpm: number): number;
  rf_box_final(): number;
  rf_box_final_pinion(): number;
  rf_box_final_ring(): number;
  rf_box_input_driver(): number;
  rf_box_input_driven(): number;
  rf_box_direct(): number;
  rf_box_kind(): number;
  rf_box_limit(): number;
  rf_box_module(): number;
  rf_box_helix(): number;
  rf_box_center(): number;
  rf_box_inertia(): number;
  rf_box_efficiency(): number;
  rf_box_three_shafts(): number;
  rf_box_hypoid(): number;
  rf_box_face(): number;
  rf_box_dog_teeth(): number;
  rf_box_cone_radius(): number;
  rf_box_reverse_teeth(which: number): number;
  rf_cvt_ratio(): number;
  rf_cvt_step(): number;
  rf_cvt_clamp_bar(): number;
  rf_cvt_slip_ms(): number;
  rf_cvt_spec(which: number): number;
  rf_cvt_radius(which: number, ratio: number): number;
  rf_roller_travel(): number;
  rf_secondary_rpm(): number;
  rf_roller_spec(which: number): number;
  rf_roller_radius(which: number, ratio: number): number;
  rf_wheel_radius(): number;
  rf_clutch_input_rpm(): number;
  rf_clutch_slip_kw(): number;
  rf_clutch_torque(): number;
  rf_line_impulse(): number;
  rf_line_impulse_length(): number;
  rf_fuel_lph(): number;
  rf_fuel_l_per_100km(): number;
  rf_fuel_trip_l(): number;
  rf_fuel_avg_l_per_100km(): number;
  rf_trip_km(): number;
  rf_co2_g_per_km(): number;
  rf_oil_gph(): number;
  rf_oil_trip_ml(): number;
  rf_oil_ml_per_1000km(): number;
  rf_energy_kwh_per_100km(): number;
  rf_energy_avg_kwh_per_100km(): number;
  rf_energy_trip_kwh(): number;
  rf_reset_trip(): void;
  /** Les températures du moteur (°C), le calorstat (0 à 1), le ventilateur, la viscosité de l'huile (mPa·s). */
  rf_coolant_c(): number;
  rf_oil_c(): number;
  rf_metal_c(): number;
  rf_thermostat(): number;
  rf_fan(): number;
  rf_oil_viscosity(): number;
  /** Ce que le moteur froid change : frottements en plus (Nm), ralenti visé en plus (tr/min), carburant en plus (part). */
  rf_cold_friction_nm(): number;
  rf_cold_idle_rpm(): number;
  rf_cold_enrichment(): number;
  rf_warm_friction_nm(rpm: number): number;
  /** Le calculateur : ce qu'il fait en ce moment, et sa carte pour la fiche. */
  rf_ecu_advance(): number;
  rf_ecu_lambda(): number;
  rf_ecu_fired(): number;
  rf_ecu_limiter(): number;
  rf_ecu_launch(): number;
  rf_ecu_flat(): number;
  rf_ecu_traction(): number;
  rf_ecu_full_share(): number;
  rf_ecu_spark_deg(rpm: number, load: number): number;
  rf_ecu_exhaust_c(rpm: number, stockMap: number): number;
  /**
   * Le moteur à l'arrêt (thermal.cpp) : l'état au départ choisi (0 l'eau, 1 l'huile, 2 le métal) ; le temps où le son est resté
   * suspendu, que le worklet rattrape ; et ce que deviennent ces températures, moteur coupé, au bout de tant de secondes.
   */
  rf_start_thermal(which: number): number;
  rf_soak(seconds: number): void;
  rf_rest_thermal(coolantC: number, oilC: number, metalC: number, batteryC: number, seconds: number, which: number): number;
}

/** Le moteur finit de tourner sur son élan avant qu'on suspende l'audio. */
const RUNDOWN_BEFORE_SUSPEND_MS = 2200;
const CURVE_POINTS = 56;

/** Les deux calculs que fait le worker (`calcWorker.ts`). */
type CalcKind = 'sprint' | 'sheet';
/** Les bandes d'octave de la fiche acoustique. */
const SHEET_BANDS = [125, 250, 500, 1000, 2000, 4000];

/**
 * Le moteur : un exemplaire dans l'AudioWorklet pour le son, un autre ici pour les calculs, et un troisième dans un worker pour
 * ce qui est trop long pour ce thread : le 0 à 100 km/h de la fiche (`sprint`) et sa fiche acoustique (`soundSheet`).
 */
export class Engine {
  analyser: AnalyserNode | null = null;
  private context: AudioContext | null = null;
  private node: AudioWorkletNode | null = null;
  private bytes: ArrayBuffer | null = null;
  private local: RfExports | null = null;
  private calc: Worker | null = null;
  private calcBroken = false;
  /** Un calcul à la fois dans le worker ; pour chacun des deux, seul le dernier demandé attend son tour. */
  private calcRunning: { kind: CalcKind; config: EngineConfig; resolve: (values: number[] | null) => void } | null = null;
  private calcNext: Partial<Record<CalcKind, { config: EngineConfig; resolve: (values: number[] | null) => void }>> = {};
  private suspendTimer: ReturnType<typeof setTimeout> | undefined;
  // Les choix de conduite faits avant le démarrage : le worklet n'existe pas encore, il les reçoit au démarrage.
  private driving = { manual: false, assisted: true, shiftMode: 0, scenario: 0 };
  private roadNoise: RoadNoise = { wind: true, tyres: true };
  /** Le dernier message de chaque partie du réglage reçu par le worklet, qui le garde jusqu'au suivant (`setConfig`). */
  private sentParts: Record<'car' | 'gearbox' | 'engine', string> = { car: '', gearbox: '', engine: '' };
  /** La dernière télémétrie reçue : les températures du moteur au moment où le son se suspend. */
  private latest: Telemetry | null = null;
  /**
   * Le moteur coupé, son suspendu : ses températures à cet instant et l'instant lui-même (`performance.now()`). Le modèle
   * n'avance plus ; les jauges lisent ce que le réseau en ferait (`rf_rest_thermal`), et le worklet rattrape ce temps en
   * reprenant (`rf_soak`). Effacé quand l'état au départ, l'air ou le moteur changent : le worklet repart alors de l'état choisi.
   */
  private rest: { coolantC: number; oilC: number; metalC: number; batteryC: number; charge: number; drawnAs: number; since: number } | null = null;
  /** Ce qui, changé, remet le réseau du worklet à l'état choisi (`DrivingModel::configureThermal`), et combien de fois. */
  private thermalKey = '';
  private thermalResets = 0;
  /** Le compte des remises à l'état choisi au dernier arrêt du moteur ; -1 tant qu'il tourne ou n'a jamais tourné. */
  private stoppedAfter = -1;
  /** Les jauges, moteur coupé : recalculées au plus une fois par demi-seconde. */
  private restShown: ({ at: number } & RestingState) | null = null;

  constructor(private onTelemetry: (t: Telemetry) => void, private onError: (message: string) => void) {}

  async load(): Promise<void> {
    const response = await fetch(`${import.meta.env.BASE_URL}revforge.wasm`);
    if (!response.ok) throw new Error(t('error.wasm', { status: response.status }));
    this.bytes = await response.arrayBuffer();
    const { instance } = await WebAssembly.instantiate(this.bytes, {});
    this.local = instance.exports as unknown as RfExports;
    this.local._initialize?.();
    this.local.rf_init(44100);
  }

  get ready(): boolean {
    return this.local !== null;
  }

  /** À appeler depuis un geste de l'utilisateur : les navigateurs l'imposent pour le son. */
  async start(config: EngineConfig, mode: ModeValue, volume: number): Promise<void> {
    clearTimeout(this.suspendTimer);
    const fresh = !this.context;
    if (!this.context) {
      const context = audioContextAt(SIMULATION_RATE);
      await context.audioWorklet.addModule(`${import.meta.env.BASE_URL}worklet.js`);
      const node = new AudioWorkletNode(context, 'revforge', {
        numberOfInputs: 0,
        numberOfOutputs: 1,
        outputChannelCount: [2],
        processorOptions: { wasm: this.bytes },
      });
      const analyser = context.createAnalyser();
      analyser.fftSize = 4096;
      analyser.smoothingTimeConstant = 0.72;
      node.connect(analyser);
      analyser.connect(context.destination);
      await audioStep(new Promise<void>((resolve, reject) => {
        node.port.onmessage = ({ data }) => {
          if (data.type === 'ready') {
            node.port.onmessage = ({ data: message }) => this.onMessage(message);
            resolve();
          } else if (data.type === 'error') {
            reject(new Error(data.message));
          }
        };
      })).catch((error) => {
        void context.close();
        throw error;
      });
      this.context = context;
      this.node = node;
      this.analyser = analyser;
    }
    try {
      await audioStep(this.context.resume());
    } catch (error) {
      // Un contexte qui n'a jamais joué ne jouera pas plus au prochain essai : il repart d'un neuf.
      if (fresh) {
        void this.context.close();
        this.context = this.node = this.analyser = null;
      }
      throw error;
    }
    // Le moteur est resté coupé, son suspendu : le réseau rattrape ce temps avant tout le reste, puis on redémarre de là.
    if (this.rest) this.send({ type: 'soak', seconds: (performance.now() - this.rest.since) / 1000 });
    this.rest = null;
    this.restShown = null;
    this.stoppedAfter = -1;
    this.setConfig(config);
    this.setVolume(volume);
    this.setRoadNoise(this.roadNoise);
    this.send({ type: 'transmission', manual: this.driving.manual });
    this.send({ type: 'assist', assisted: this.driving.assisted });
    this.send({ type: 'shiftMode', mode: this.driving.shiftMode });
    this.send({ type: 'scenario', scenario: this.driving.scenario });
    this.setMode(mode);
    // Un clic : la clé tournée puis lâchée ; le calculateur tient le démarreur jusqu'à la prise, 10 s au plus.
    this.send({ type: 'crank' });
    this.send({ type: 'releaseKey' });
  }

  stop(): void {
    this.setMode(Mode.Off);
    clearTimeout(this.suspendTimer);
    const resets = this.thermalResets;
    this.stoppedAfter = resets;
    this.suspendTimer = setTimeout(() => {
      // Le modèle s'arrête avec le son : ses températures sont celles de la dernière télémétrie, et le temps commence à compter.
      // Sauf si l'état au départ a changé depuis l'arrêt : le moteur est alors celui qu'on vient de choisir.
      const last = this.latest;
      if (last && this.context && resets === this.thermalResets) {
        this.rest = { coolantC: last.coolantC, oilC: last.oilC, metalC: last.metalC, batteryC: last.batteryC, charge: last.batteryCharge, drawnAs: last.batteryDrawnAs, since: performance.now() };
      }
      this.restShown = null;
      void this.context?.suspend();
    }, RUNDOWN_BEFORE_SUSPEND_MS);
  }

  /**
   * L'eau, l'huile et la batterie d'un moteur coupé dont le son est suspendu, au moment `now` : le même réseau, avec les
   * capacités et la convection de ce réglage, et la même batterie, dont l'acide revient dans les plaques, calculés par
   * l'exemplaire de la page. `null` tant que le son n'a pas été suspendu, ou si l'état au départ a changé depuis : le moteur est
   * alors celui qu'on a choisi.
   */
  restingThermal(now: number): RestingState | null {
    const rest = this.rest;
    const rf = this.local;
    // Le temps que le moteur finisse de tourner, le son n'est pas encore suspendu : le modèle avance, la télémétrie le dit.
    const last = this.latest;
    if (!rest && this.stoppedAfter === this.thermalResets && last) return { coolantC: last.coolantC, oilC: last.oilC, batteryC: last.batteryC, batteryV: last.batteryV };
    if (!rest || !rf) return null;
    if (this.restShown && Math.abs(now - this.restShown.at) < 500) return this.restShown;
    const seconds = Math.max(now - rest.since, 0) / 1000;
    const part = (which: number) => rf.rf_rest_thermal(rest.coolantC, rest.oilC, rest.metalC, rest.batteryC, seconds, which);
    const batteryC = part(3);
    this.restShown = { at: now, coolantC: part(0), oilC: part(1), batteryC, batteryV: rf.rf_rest_battery_v(rest.charge, rest.drawnAs, batteryC, seconds) };
    return this.restShown;
  }

  private onMessage(message: { type: string; message?: string } & Partial<Telemetry>): void {
    if (message.type === 'telemetry') {
      this.latest = message as Telemetry;
      this.onTelemetry(message as Telemetry);
    } else if (message.type === 'error') this.onError(message.message ?? t('error.engine'));
  }

  private send(command: Record<string, unknown>): void {
    this.node?.port.postMessage(command);
  }

  /**
   * Chacun des trois messages reconstruit tout le modèle de conduite sur le thread du son (`applyPowertrain`) : 0,8 ms sur la
   * citadine, 8,6 ms sur un turbo, 28 ms quand le calculateur régule la pression, pour 2,7 ms par bloc de 128 échantillons à
   * 48 kHz. Seul part ce qui a changé depuis le dernier envoi : le worklet garde le reste tel quel.
   */
  setConfig(config: EngineConfig): void {
    // Un autre état au départ, un autre air, ou un électrique : le worklet remet son réseau à l'état choisi, rien à rattraper.
    const key = `${config.electric ? 1 : 0}|${config.startTemp}|${config.ambientC}`;
    if (key !== this.thermalKey) {
      this.thermalKey = key;
      this.thermalResets++;
      this.rest = null;
      this.restShown = null;
    }
    if (!this.node) return;
    this.sendChanged('car', { type: 'car', args: carArgs(config) });
    this.sendChanged('gearbox', { type: 'gearbox', args: gearboxArgs(config), ratios: gearRatios(config) });
    // Les réglages du socle voyagent avec le moteur : un seul changement, jamais un moteur à moitié réglé.
    if (config.electric) this.sendChanged('engine', { type: 'electric', tuning: tuningArgs(config) });
    else this.sendChanged('engine', { type: 'config', args: configArgs(config), tuning: tuningArgs(config) });
  }

  private sendChanged(part: 'car' | 'gearbox' | 'engine', command: Record<string, unknown>): void {
    const key = JSON.stringify(command);
    if (key === this.sentParts[part]) return;
    this.sentParts[part] = key;
    this.send(command);
  }

  setMode(mode: ModeValue): void {
    this.send({ type: 'mode', mode });
  }

  setControls(pedal: number, brake: number, clutch: number): void {
    this.send({ type: 'controls', pedal, brake, clutch });
  }

  setManual(manual: boolean): void {
    this.driving.manual = manual;
    this.send({ type: 'transmission', manual });
  }

  /** Comment l'automatique choisit ses rapports : position dans `SHIFT_MODES`. */
  setShiftMode(mode: number): void {
    this.driving.shiftMode = mode;
    this.send({ type: 'shiftMode', mode });
  }

  /** Le trajet du pilote automatique : position dans `DRIVE_SCENARIOS`. Il change en roulant. */
  setScenario(scenario: number): void {
    this.driving.scenario = scenario;
    this.send({ type: 'scenario', scenario });
  }

  /** Assisté : passer un rapport actionne aussi l'embrayage. Au pied : sans débrayer, ça gratte. */
  setClutchAssist(assisted: boolean): void {
    this.driving.assisted = assisted;
    this.send({ type: 'assist', assisted });
  }

  /** La boîte a cédé : on la remplace. */
  repairGearbox(): void {
    this.send({ type: 'repair' });
  }

  /** Remet à zéro les totaux du trajet : litres, huile, énergie, distance. */
  resetTrip(): void {
    this.send({ type: 'resetTrip' });
  }

  /** Remplit la bouteille de protoxyde. */
  refillNitrous(): void {
    this.send({ type: 'refillNitrous' });
  }

  /**
   * Tourne la clé et la tient : le démarreur lance le moteur. Relâchée (`releaseKey`) avant qu'il ait pris, le calculateur tient
   * encore le démarreur dix secondes au plus, comme un démarrage par bouton, puis renonce : le démarrage est raté.
   */
  crank(): void {
    this.send({ type: 'crank' });
  }

  /** Relâche la clé. */
  releaseKey(): void {
    this.send({ type: 'releaseKey' });
  }

  shift(direction: 1 | -1): void {
    this.send({ type: 'shift', direction });
  }

  setListener(listener: ListenerValue): void {
    this.send({ type: 'listener', listener });
  }

  /** Une position libre, dans le repère de la voiture : la tête s'y rend en glissant. */
  setListenerPosition(x: number, y: number, z: number): void {
    this.send({ type: 'listenerAt', x, y, z });
  }

  setWindows(open: boolean): void {
    this.send({ type: 'windows', open });
  }

  setVolume(volume: number): void {
    this.send({ type: 'volume', volume });
  }

  /** Avec ou sans le vent, avec ou sans le roulement des pneus. Le WAV exporté suit le même choix. */
  setRoadNoise({ wind, tyres }: RoadNoise): void {
    this.roadNoise = { wind, tyres };
    this.send({ type: 'roadNoise', wind, tyres });
  }

  /** Niveau de sortie (RMS) lu à la sortie du graphe audio. */
  level(): number {
    if (!this.analyser) return 0;
    const samples = new Float32Array(this.analyser.fftSize);
    this.analyser.getFloatTimeDomainData(samples);
    return Math.sqrt(samples.reduce((sum, s) => sum + s * s, 0) / samples.length);
  }

  private applyLocal(config: EngineConfig): RfExports | null {
    const rf = this.local;
    if (!rf) return null;
    rf.rf_set_car(...carArgs(config));
    gearRatios(config).forEach((ratio, i) => rf.rf_set_gear_ratio(i + 1, ratio));
    rf.rf_set_gearbox(...gearboxArgs(config));
    rf.rf_set_tuning(...tuningArgs(config));
    if (config.electric) rf.rf_set_electric();
    else rf.rf_set_config(...configArgs(config));
    return rf;
  }

  private boxSpec(rf: RfExports, gears: number, redline: number): BoxSpec {
    const radius = rf.rf_wheel_radius();
    const direct = rf.rf_box_direct();
    return {
      kind: rf.rf_box_kind(),
      gears: Array.from({ length: gears }, (_, i) => {
        const gear = i + 1;
        const overall = rf.rf_overall_ratio(gear);
        return {
          gear,
          driver: rf.rf_box_driver(gear),
          driven: rf.rf_box_driven(gear),
          ratio: rf.rf_box_ratio(gear),
          overall,
          contact: rf.rf_box_contact(gear),
          topKmh: ((redline * 2 * Math.PI) / 60) * (radius / Math.max(overall, 0.01)) * 3.6,
          meshHz: rf.rf_box_mesh_hz(gear, 3000),
          direct: gear === direct,
        };
      }),
      finalDrive: rf.rf_box_final(),
      finalPinion: rf.rf_box_final_pinion(),
      finalRing: rf.rf_box_final_ring(),
      inputDriver: rf.rf_box_input_driver(),
      inputDriven: rf.rf_box_input_driven(),
      reverseOverall: rf.rf_reverse_ratio(),
      limit: rf.rf_box_limit(),
      moduleMm: rf.rf_box_module(),
      helix: rf.rf_box_helix(),
      center: rf.rf_box_center(),
      inertia: rf.rf_box_inertia(),
      efficiency: rf.rf_box_efficiency(),
      threeShafts: rf.rf_box_three_shafts() !== 0,
      hypoid: rf.rf_box_hypoid() !== 0,
      faceMm: rf.rf_box_face(),
      dogTeeth: rf.rf_box_dog_teeth(),
      coneRadiusMm: rf.rf_box_cone_radius(),
      reverseTeeth: [rf.rf_box_reverse_teeth(0), rf.rf_box_reverse_teeth(1), rf.rf_box_reverse_teeth(2)],
      cvt: rf.rf_cvt_spec(0) > 0
        ? { low: rf.rf_cvt_spec(0), high: rf.rf_cvt_spec(1), centerMm: rf.rf_cvt_spec(2), beltMm: rf.rf_cvt_spec(3), elementMm: rf.rf_cvt_spec(4), elements: rf.rf_cvt_spec(5) }
        : null,
      roller: rf.rf_roller_spec(0) > 0 ? rollerBox((which) => rf.rf_roller_spec(which)) : null,
    };
  }

  /**
   * Le 0 à 100 km/h de la fiche pour ce réglage, conduit par le worker : de 0,1 à 0,6 s de calcul, que la page n'attend pas.
   * Une demande remplacée avant d'être partie rend `null`.
   */
  async sprint(config: EngineConfig): Promise<number | null> {
    const values = await this.offload('sprint', config);
    return values ? values[0] : null;
  }

  private offload(kind: CalcKind, config: EngineConfig): Promise<number[] | null> {
    return new Promise((resolve) => {
      this.calcNext[kind]?.resolve(null);
      this.calcNext[kind] = { config, resolve };
      this.flushCalc();
    });
  }

  /** Ce que le worker calcule, ici : sans worker, ou s'il n'a pas pu se charger. */
  private calcHere(kind: CalcKind, config: EngineConfig): number[] {
    const rf = this.applyLocal(config);
    if (!rf) return kind === 'sprint' ? [0] : [];
    if (kind === 'sprint') return [rf.rf_zero_to_100()];
    return [...[0, 1, 2, 3].map((item) => rf.rf_sheet_level(item)), ...SHEET_BANDS.map((hz) => rf.rf_sheet_line_loss(hz / Math.SQRT2, hz * Math.SQRT2))];
  }

  private flushCalc(): void {
    if (this.calcRunning) return;
    const kind = (['sprint', 'sheet'] as const).find((k) => this.calcNext[k]);
    if (!kind) return;
    const next = this.calcNext[kind]!;
    delete this.calcNext[kind];
    const worker = this.calcWorker();
    if (!worker) {
      next.resolve(this.calcHere(kind, next.config));
      this.flushCalc();
      return;
    }
    this.calcRunning = { kind, ...next };
    const config = next.config;
    worker.postMessage({
      type: kind,
      car: carArgs(config),
      ratios: gearRatios(config),
      gearbox: gearboxArgs(config),
      tuning: tuningArgs(config),
      config: configArgs(config),
      electric: Boolean(config.electric),
      bands: SHEET_BANDS,
    });
  }

  private calcWorker(): Worker | null {
    if (this.calc || this.calcBroken || !this.bytes || typeof Worker === 'undefined') return this.calc;
    try {
      const worker = new Worker(new URL('./calcWorker.ts', import.meta.url), { type: 'module' });
      worker.onmessage = ({ data }: MessageEvent<{ values: number[] }>) => {
        const running = this.calcRunning;
        this.calcRunning = null;
        running?.resolve(data.values);
        this.flushCalc();
      };
      // Un worker qui ne se charge pas : ce qui attendait se calcule ici, et tout ce qui suit aussi.
      worker.onerror = () => {
        this.calcBroken = true;
        this.calc = null;
        const running = this.calcRunning;
        this.calcRunning = null;
        running?.resolve(this.calcHere(running.kind, running.config));
        this.flushCalc();
      };
      worker.postMessage({ type: 'load', bytes: this.bytes.slice(0) });
      this.calc = worker;
    } catch {
      this.calcBroken = true;
    }
    return this.calc;
  }

  /** La carte du calculateur, au régime de la puissance maximale et à pleine charge : tout vient du C++. */
  private ecuSpec(rf: RfExports): Spec['ecu'] {
    const rpm = rf.rf_peak_power_rpm();
    return { rpm, sparkDeg: rf.rf_ecu_spark_deg(rpm, 1), fullShare: rf.rf_ecu_full_share(), exhaustC: rf.rf_ecu_exhaust_c(rpm, 0), stockExhaustC: rf.rf_ecu_exhaust_c(rpm, 1) };
  }

  /**
   * Puissance, couple et performances de ce réglage : les mêmes calculs que ceux qui font rouler la voiture. Sans le 0 à 100
   * (`zeroTo100` vaut NaN), que `sprint` calcule à part.
   */
  spec(config: EngineConfig): Spec {
    const rf = this.applyLocal(config);
    if (!rf) return EMPTY_SPEC;
    const redline = rf.rf_redline();
    const idle = rf.rf_idle_rpm();
    const low = Math.max(idle, 500);
    const curve: CurvePoint[] = Array.from({ length: CURVE_POINTS }, (_, i) => {
      const rpm = low + ((redline - low) * i) / (CURVE_POINTS - 1);
      return { rpm, torque: rf.rf_torque_at(rpm), hp: rf.rf_power_at(rpm) * KW_TO_HP };
    });
    const gears = rf.rf_gears();
    return {
      idle,
      redline,
      peakTorque: rf.rf_peak_torque(),
      peakTorqueRpm: rf.rf_peak_torque_rpm(),
      peakHp: rf.rf_peak_power() * KW_TO_HP,
      peakHpRpm: rf.rf_peak_power_rpm(),
      gears,
      ratios: Array.from({ length: gears }, (_, i) => rf.rf_overall_ratio(i + 1)),
      turboWheelMm: rf.rf_turbo_wheel_mm(),
      turboInertia: rf.rf_turbo_inertia(),
      turboUnits: rf.rf_turbo_units(),
      chargerOffRpm: rf.rf_charger_off_rpm(),
      intakeDropKpa: rf.rf_intake_drop_kpa(rf.rf_peak_power_rpm()),
      intakeAirC: rf.rf_intake_air_c(rf.rf_peak_power_rpm()),
      chargerRatio: rf.rf_supercharger_ratio(),
      chargerVolume: rf.rf_supercharger_volume(),
      chargerWheelMm: rf.rf_supercharger_wheel_mm(),
      zeroTo100: Number.NaN,
      topSpeed: rf.rf_top_speed(),
      starter: { direct: rf.rf_starter_direct() === 1, kw: rf.rf_starter_kw(), ring: rf.rf_starter_ring(), pinion: rf.rf_starter_pinion(), helix: rf.rf_starter_helix() },
      carb: { throats: rf.rf_carb_throats(), throatMm: rf.rf_carb_throat_mm(), dropKpa: rf.rf_carb_drop_kpa() },
      combustion: {
        ratio: rf.rf_compression_ratio(),
        efficiency: rf.rf_compression_efficiency(),
        marginDeg: rf.rf_knock_margin_deg(),
        marginRpm: rf.rf_knock_margin_rpm(),
        sensor: rf.rf_knock_sensor() === 1,
      },
      ecu: this.ecuSpec(rf),
      cam: {
        ivo: rf.rf_cam_spec(0), ivc: rf.rf_cam_spec(1), evo: rf.rf_cam_spec(2), evc: rf.rf_cam_spec(3), liftMm: rf.rf_cam_spec(4), overlap: rf.rf_cam_spec(5),
        ivcAbdc: rf.rf_cam_spec(6), effectiveRatio: rf.rf_cam_spec(7), switchRpm: rf.rf_cam_spec(8), idleKpa: rf.rf_cam_spec(9), idleResidual: rf.rf_cam_spec(10),
        idleCov: rf.rf_cam_spec(11), seatDeg: rf.rf_cam_spec(12), high: { ivo: rf.rf_cam_spec(13), ivc: rf.rf_cam_spec(14), evo: rf.rf_cam_spec(15), evc: rf.rf_cam_spec(16) },
        atkinson: rf.rf_cam_spec(17), expansionRatio: rf.rf_cam_spec(18), intakeLiftMm: rf.rf_cam_spec(19),
      },
      valves: { floatRpm: rf.rf_valve_sheet(0), massG: rf.rf_valve_sheet(1), seatN: rf.rf_valve_sheet(2), openN: rf.rf_valve_sheet(3), naturalHz: rf.rf_valve_sheet(4), ratio: rf.rf_valve_sheet(5) },
      nitrousRpm: rf.rf_nitrous_activation_rpm(),
      curve,
      box: this.boxSpec(rf, gears, redline),
      injection: {
        coolingK: rf.rf_injection_figure(0),
        fillGain: rf.rf_injection_figure(1),
        railBar: rf.rf_injection_figure(2),
        lowEnd: rf.rf_injection_figure(3),
        knockDb: rf.rf_injection_figure(4),
        egr: rf.rf_injection_figure(5),
        dpfCleanKpa: rf.rf_dpf_kpa_at(0),
        dpfFullKpa: rf.rf_dpf_kpa_at(1),
      },
      startCoolantC: rf.rf_start_thermal(0),
      startOilC: rf.rf_start_thermal(1),
      startBatteryC: rf.rf_start_thermal(3),
      // Une batterie pleine et reposée, à sa température au départ : sa tension à vide.
      startBatteryV: rf.rf_rest_battery_v(1, 0, rf.rf_start_thermal(3), 0),
    };
  }

  /** Réponse impulsionnelle de la ligne de ce réglage, à 44,1 kHz : la même que celle qui filtre le son. */
  lineImpulse(config: EngineConfig): Float32Array | null {
    const rf = this.applyLocal(config);
    if (!rf || config.electric) return null;
    const pointer = rf.rf_line_impulse();
    if (!pointer) return null;
    return new Float32Array(rf.memory.buffer, pointer, rf.rf_line_impulse_length()).slice();
  }

  /** La voiture vue de dessus, pour ce réglage. */
  plan(config: EngineConfig): CarPlan | null {
    const rf = this.applyLocal(config);
    if (!rf) return null;
    return {
      length: rf.rf_car_length(),
      width: rf.rf_car_width(),
      height: rf.rf_car_height(),
      seat: { x: rf.rf_seat_x(), y: rf.rf_seat_y() },
      seatZ: rf.rf_seat_z(),
      engineX: rf.rf_engine_x(),
      engineZ: rf.rf_engine_z(),
      sources: Array.from({ length: 6 }, (_, i) => ({ x: rf.rf_source_x(i), y: rf.rf_source_y(i), z: rf.rf_source_z(i) })),
    };
  }

  /**
   * Les niveaux de ce réglage, mesurés en jouant le son : près d'une seconde de calcul, dans le worker. Une demande remplacée
   * avant d'être partie rend `null`.
   */
  async soundSheet(config: EngineConfig): Promise<SoundSheet | null> {
    const values = await this.offload('sheet', config);
    if (!values) return null;
    return {
      standstill: values[0],
      outsideFull: values[1],
      cabinIdle: values[2],
      cabinFull: values[3],
      lineLoss: SHEET_BANDS.map((hz, i) => ({ hz, db: values[4 + i] })),
    };
  }

  /** Rend le moteur en WAV 16 bits et en stéréo, plus vite que le temps réel, depuis cette position d'écoute. */
  renderWav(config: EngineConfig, scenario: 'lap' | 'blips', place?: { x: number; y: number; z: number } | ListenerValue): Blob {
    const rf = this.local;
    if (!rf) throw new Error(t('error.notLoaded'));
    const rate = 44100;
    const tick = rate / 20;
    rf.rf_init(rate);
    this.applyLocal(config);
    rf.rf_set_shift_mode(this.driving.shiftMode);
    rf.rf_set_scenario(this.driving.scenario);
    // Le trajet d'origine se rend sur une minute, comme toujours ; un autre, sur une boucle.
    const seconds = scenario === 'lap' ? (this.driving.scenario === 0 ? 60 : Math.round(rf.rf_scenario_seconds())) : 14;
    rf.rf_set_volume(0.7);
    rf.rf_set_road_noise(this.roadNoise.wind ? 1 : 0, this.roadNoise.tyres ? 1 : 0);
    if (typeof place === 'number') rf.rf_set_listener(place);
    else if (place) rf.rf_set_listener_position(place.x, place.y, place.z);
    rf.rf_set_mode(scenario === 'lap' ? Mode.Lap : Mode.Neutral);
    // Le fichier de coups de gaz s'ouvre sur le démarreur.
    if (scenario === 'blips') rf.rf_crank();

    const pcm = new Int16Array(rate * seconds * 2);
    const frameCount = rate * seconds;
    let step = 0;
    for (let done = 0; done < frameCount; done += tick) {
      if (scenario === 'blips') {
        const inBlip = ((step - 20) % 80 + 80) % 80;
        rf.rf_set_controls(step >= 20 && inBlip < 24 ? 1 : 0, 0, 0);
      }
      const frames = Math.min(tick, frameCount - done);
      rf.rf_render_stereo(frames);
      const left = new Float32Array(rf.memory.buffer, rf.rf_buffer(), frames);
      const right = new Float32Array(rf.memory.buffer, rf.rf_buffer_right(), frames);
      for (let i = 0; i < frames; i++) {
        pcm[(done + i) * 2] = Math.max(-32768, Math.min(32767, Math.trunc(left[i] * 32767)));
        pcm[(done + i) * 2 + 1] = Math.max(-32768, Math.min(32767, Math.trunc(right[i] * 32767)));
      }
      step++;
    }
    rf.rf_set_mode(Mode.Off);
    return wavBlob(pcm, rate);
  }
}

function wavBlob(pcm: Int16Array, rate: number): Blob {
  const header = new DataView(new ArrayBuffer(44));
  const text = (at: number, value: string) => [...value].forEach((c, i) => header.setUint8(at + i, c.charCodeAt(0)));
  text(0, 'RIFF');
  header.setUint32(4, 36 + pcm.byteLength, true);
  text(8, 'WAVEfmt ');
  header.setUint32(16, 16, true);
  header.setUint16(20, 1, true);
  header.setUint16(22, 2, true);
  header.setUint32(24, rate, true);
  header.setUint32(28, rate * 4, true);
  header.setUint16(32, 4, true);
  header.setUint16(34, 16, true);
  text(36, 'data');
  header.setUint32(40, pcm.byteLength, true);
  return new Blob([header, pcm as BlobPart], { type: 'audio/wav' });
}
