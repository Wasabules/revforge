// Les types de Revforge pour JavaScript (index.js). Ils recopient revforge.h : à changer ensemble.

export declare const DRIVER: Readonly<{ off: 0; neutral: 1; pedals: 2; autopilot: 3; externalWheels: 8 }>;
export declare const SHIFT_MODE: Readonly<{ normal: 0; eco: 1; sport: 2; track: 3; paddles: 4 }>;
export declare const SCENARIO: Readonly<{ city: 0; stop_and_go: 1; country: 2; motorway: 3; mountain: 4; drag: 5; track: 6; hill_start: 7; towing: 8 }>;
export declare const START: Readonly<{ warm: 0; cold: 1; half_hour: 2; two_hours: 3 }>;
export declare const LISTENER: Readonly<{ outside: 0; cabin: 1; bay: 2; front: 3; side: 4; far: 5; pipe: 6; mic: 7 }>;
export declare const SOURCES: readonly ['exhaustA', 'exhaustB', 'intake', 'bay', 'underfloor', 'road', 'wheelFrontLeft', 'wheelFrontRight', 'wheelRearLeft', 'wheelRearRight'];
export declare const STATE_FLAGS: Readonly<{
  running: 0x1; cranking: 0x2; stalled: 0x4; cut: 0x8; shifting: 0x10; electric: 0x20; boxBroken: 0x40; startFailed: 0x80; lugging: 0x100;
  wheels: 0x200; reversing: 0x400;
}>;
export declare const WHEELS: readonly ['frontLeft', 'frontRight', 'rearLeft', 'rearRight'];
export declare const WHEEL_LINK: Readonly<{ tyre: 0; torque: 1 }>;
export declare const SELECTOR: Readonly<{ drive: 0; neutral: 1; reverse: 2 }>;
export declare const GROUND: Readonly<{ asphalt: 0; rumbleStrip: 1; kerb: 2; grass: 3; gravel: 4; gravelTrap: 5; smoothFloor: 6 }>;
export declare const GROUNDS: readonly ['asphalt', 'rumbleStrip', 'kerb', 'grass', 'gravel', 'gravelTrap', 'smoothFloor'];
export declare const BODY: Readonly<{ car: -1; city: 0; compact: 1; coupe: 2; supercar: 3; van: 4; retro: 5; motorcycle: 6; formula: 7; scooter: 8; sedan: 9 }>;
export declare const TYRE: Readonly<{ body: -1; touring: 0; summer: 1; sport: 2; semislick: 3; drag: 4; slick: 5 }>;
export declare const AID: Readonly<{ abs: 0x1; traction: 0x2; stability: 0x4; all: 0x7 }>;
export declare const ABI_VERSION: 5;

export type DriverName = keyof typeof DRIVER;
export type ShiftModeName = keyof typeof SHIFT_MODE;
export type ScenarioName = keyof typeof SCENARIO;
export type StartName = keyof typeof START;
export type ListenerName = keyof typeof LISTENER;
export type SourceName = (typeof SOURCES)[number];
/** Les familles de sons d'un mélange, par cause ; chacune à 1 par défaut : le son du modèle, au bit près. */
export declare const MIX: { readonly exhaust: 0; readonly intake: 1; readonly turbo: 2; readonly engine: 3; readonly transmission: 4; readonly tyres: 5; readonly wind: 6 };
export type MixName = keyof typeof MIX;
export declare const DETAIL: { readonly full: 0; readonly reduced: 1; readonly distant: 2 };
export type DetailName = keyof typeof DETAIL;
/** Le gain de chaque famille (0 à 4) ; une absente garde le sien. */
export type Mix = Partial<Record<MixName, number>>;
export type Vec3 = [number, number, number];
/** Un quaternion w, x, y, z : de la caisse vers le monde. */
export type Quat = [number, number, number, number];
export type WheelLinkName = keyof typeof WHEEL_LINK;
export type SelectorName = keyof typeof SELECTOR;
export type GroundName = keyof typeof GROUND;
export type BodyName = keyof typeof BODY;
export type TyreName = keyof typeof TYRE;
export type WasmSource = string | URL | ArrayBuffer | Uint8Array | WebAssembly.Module | undefined;

/** Une erreur de la bibliothèque : `code` (revforge_status), position dans un JSON. */
export declare class RevforgeError extends Error {
  code: number;
  line: number;
  column: number;
}

/** Une voiture au format de presets/presets.json : un objet, ou son texte. */
export type CarJson = string | Record<string, unknown>;

export interface CarOptions {
  preset?: string;
  json?: CarJson;
  /** Celle du son ; 0 (par défaut) : la physique seule. */
  sampleRate?: number;
}

export interface SoundOptions {
  preset?: string;
  json?: CarJson;
  sampleRate?: number;
}

/** L'écoute d'un jeu, dans le repère de la voiture (m ; x avant, y gauche, z haut). */
export interface ListenerPose {
  position: Vec3;
  /** Le regard ; absent ou nul : la tête regarde la voiture. */
  forward?: Vec3;
  /** Le haut de la tête ; absent : z. */
  up?: Vec3;
  /** La durée de l'image, pour la vraie vitesse (et le Doppler) ; 0 : un saut de caméra, fondu de 30 ms. */
  seconds?: number;
  /**
   * La date de cette place (s, au-dessus de zéro) : l'instant de ce que montre l'image, sur une horloge qui avance à la vitesse du temps
   * (`performance.now() / 1000` si rien d'autre). Le son suit alors le trajet à sa propre horloge : la note du Doppler ne tremble pas quand les images
   * ou le fil du son sont irréguliers. `seconds` ne dit plus que s'il y a un saut (0). Absente : sans date.
   */
  time?: number;
}

/** revforge_car_state. */
export interface CarState {
  version: number;
  time: number;
  rpm: number;
  idleRpm: number;
  redlineRpm: number;
  speedMs: number;
  gear: number;
  gears: number;
  throttle: number;
  load: number;
  boostBar: number;
  torqueNm: number;
  powerKw: number;
  clutch: number;
  clutchSlipKw: number;
  wheelRpm: number;
  wheelSlipMs: number;
  turboRpm: number;
  coolantC: number;
  oilC: number;
  batteryV: number;
  starterA: number;
  fuelLph: number;
  levelDbA: number;
  flags: number;
  running: boolean;
  cranking: boolean;
  stalled: boolean;
  /** Version 2 : la vitesse signée de la caisse (négative en marche arrière), et le levier (`SELECTOR`). */
  carSpeedMs: number;
  selector: number;
}

/** Ce que l'hôte donne d'une roue, à chacun de ses pas (revforge_host_wheel). */
export interface HostWheel {
  loadN: number;
  /** La vitesse du point de contact le long de la roue (m/s, positive en avant). */
  contactMs: number;
  /** L'adhérence du revêtement, en part du sec (1). */
  surfaceGrip?: number;
  lateralMs?: number;
  /** `torque` : le couple que le sol oppose à la roue (N·m, positif : il retient la marche avant), sa pente, sa borne. */
  reactionNm?: number;
  reactionNmPerRad?: number;
  reactionMaxNm?: number;
}

/** Un pas de l'hôte (revforge_wheels_step). */
export interface WheelsStep {
  dt: number;
  bodyMassKg?: number;
  bodySpeedMs?: number;
  bodyGravityMs2?: number;
  throttle?: number;
  brake?: number;
  handbrake?: number;
  ignitionOff?: boolean;
  wheels: HostWheel[];
}

/** Ce que rend un pas de l'hôte (revforge_wheel_torques). */
export interface WheelTorques {
  /** La force longitudinale moyenne des pneus sur la caisse (N), gravité exclue : à appliquer. */
  bodyForceN: number;
  bodySpeedMs: number;
  wheels: { forceN: number; omega: number; slipRatio: number; driveNm: number; brakeNm: number }[];
}

/** Un solide, au centre de gravité de la caisse suspendue (monde, z vers le haut). */
export interface BodyState {
  position: Vec3;
  orientation: Quat;
  velocity?: Vec3;
  angularVelocity?: Vec3;
}

/** Ce qu'il faut au montage (revforge_vehicle_mount). */
export interface VehicleMount {
  body: number;
  tyre: number;
  gears: number;
  sprungMassKg: number;
  /** Roulis, tangage, lacet (kg·m²), repère de la caisse. */
  inertia: Vec3;
  massKg: number;
  /** Le point d'attache de chaque roue, repère de la caisse : d'où partent les rayons, le long de `suspensionAxis`, sur `rayLengthM`. */
  attachment: Vec3[];
  suspensionAxis: Vec3;
  rayLengthM: number;
  rideHeightM: number;
  wheelbaseM: number;
  /** Avant, arrière. */
  axleXM: [number, number];
  halfTrackM: [number, number];
  tyreRadiusM: [number, number];
  bumpTravelM: [number, number];
  reboundTravelM: [number, number];
  maxSteerRad: number;
  steeringRatio: number;
  /** Repère de la caisse → repère de la voiture du son (au sol, au milieu de la longueur) : à ajouter. */
  acousticOffset: Vec3;
  bodyLengthM: number;
  bodyWidthM: number;
  bodyHeightM: number;
  /** La tête du conducteur, repère de la voiture du son. */
  seat: Vec3;
}

/** Le pilote d'une moto (revforge_rider_state) : angles en radians, décalages en mètres, positifs à gauche. */
export interface RiderState {
  lean: number;
  leanTarget: number;
  /** La plus grande inclinaison qu'il se permet : l'adhérence du moment, le repose-pied. */
  leanLimit: number;
  /** Positive, la roue avant levée. */
  pitch: number;
  barAngle: number;
  barNm: number;
  /** Où est son buste : en travers, et vers l'avant ; couché sur le réservoir, de 0 à 1. */
  lateralM: number;
  forwardM: number;
  tuck: number;
  /** Un pied à terre : +1 le gauche, −1 le droit. */
  foot: number;
  /** Il est tombé : `place` remet la moto debout. */
  fallen: boolean;
  wheelieHeld: boolean;
  stoppieHeld: boolean;
}

export interface VehicleControls {
  /** L'angle du volant (rad), positif à gauche ; sur une moto, l'inclinaison demandée (rad). */
  steeringWheelRad?: number;
  throttle?: number;
  brake?: number;
  handbrake?: number;
  ignitionOff?: boolean;
}

/** Le sol sous une roue (revforge_ground_contact) : ce que rend `Terrain.probe`, ou le rayon d'un moteur physique. */
export interface GroundContact {
  hit: boolean;
  surface?: GroundName | number;
  distanceM?: number;
  point?: Vec3;
  normal?: Vec3;
  velocity?: Vec3;
  grip?: number;
}

/** Un pas de l'hôte (revforge_vehicle_input). */
export interface VehicleInput {
  dt: number;
  body: BodyState;
  /** Nulle ou absente : (0, 0, −9,81). */
  gravity?: Vec3;
  wind?: Vec3;
  controls?: VehicleControls;
  ground: GroundContact[];
}

/** Une roue (revforge_wheel_state). */
export interface WheelState {
  force: Vec3;
  point: Vec3;
  center: Vec3;
  spinAngle: number;
  omega: number;
  steer: number;
  camber: number;
  slipRatio: number;
  slipAngle: number;
  slipSpeedX: number;
  slipSpeedY: number;
  loadN: number;
  tyreForceX: number;
  tyreForceY: number;
  peakForceX: number;
  peakForceY: number;
  alignNm: number;
  gripUsed: number;
  travelM: number;
  travelMs: number;
  bumpStopN: number;
  reliefM: number;
  driveNm: number;
  brakeNm: number;
  brakePressure: number;
  contact: boolean;
  surface: number;
  absActive: boolean;
}

/** Ce que rend un pas du véhicule (revforge_vehicle_output). */
export interface VehicleOutput {
  time: number;
  aidsActive: number;
  abs: boolean;
  traction: boolean;
  stability: boolean;
  /** À appliquer à la caisse, au centre de gravité suspendu (monde), gravité exclue. */
  force: Vec3;
  torque: Vec3;
  /** La copie en fin de pas ; pour le châssis de référence, la voiture elle-même. */
  body: Required<BodyState>;
  acceleration: Vec3;
  steeringTorqueNm: number;
  yawTarget: number;
  sideslip: number;
  steeringWheelRad: number;
  /** Sur une moto, les deux roues sont la première et la troisième (avant et arrière gauches) ; les autres les suivent, sans charge. */
  wheels: WheelState[];
  /** Le pilote d'une moto ; `null` sur une voiture. */
  rider: RiderState | null;
}

export interface Aids {
  abs: boolean;
  traction: boolean;
  stability: boolean;
}

export interface VehicleOptions {
  preset?: string;
  json?: CarJson;
  body?: BodyName | number;
  tyre?: TyreName | number;
}

export interface FlatTerrainOptions {
  /** La pente le long de x (%). */
  grade?: number;
  surface?: GroundName | number;
}

export interface HeightTerrainOptions {
  nx: number;
  ny: number;
  cellM: number;
  originX?: number;
  originY?: number;
  surface?: GroundName | number;
  /** Ligne par ligne : `heights[iy * nx + ix]` (m). */
  heights?: ArrayLike<number>;
}

/** revforge_sound_input : un moteur dont la physique est ailleurs. */
export interface SoundInput {
  /** Temps du jeu (s), croissant. */
  time: number;
  rpm: number;
  /** 0 à 1 ; négatif ou absent : inconnu. */
  throttle?: number;
  /** Remplissage, 0 à 1. */
  load?: number;
  /** Pression du turbo, 0 à 1 de celle de la configuration. */
  boost?: number;
  gear?: number;
  clutch?: number;
  speedMs?: number;
  wheelSlipMs?: number;
  cut?: boolean;
  cranking?: boolean;
}

export interface Conditions {
  ambientC?: number;
  altitudeM?: number;
  start?: StartName | number;
}

export interface PresetInfo {
  id: string;
  name: string;
  description: string;
}

/** Ce navigateur a les instructions vectorielles du WebAssembly : `revforge-simd.wasm` y rend le même son que `revforge.wasm`, pour un tiers de calcul en moins. */
export declare function supportsSimd(): boolean;
export declare function loadRevforge(source?: WasmSource): Promise<Revforge>;
export declare function compileRevforge(source?: WasmSource): Promise<WebAssembly.Module>;
export declare function wasmBytes(source?: string | URL | ArrayBuffer | Uint8Array): Promise<ArrayBuffer>;

/** Une instance du module : sa mémoire fixe porte plusieurs voitures. */
export declare class Revforge {
  constructor(module: WebAssembly.Module);
  readonly module: WebAssembly.Module;
  readonly version: string;
  presets(): PresetInfo[];
  createCar(options?: CarOptions): Car;
  createSound(options?: SoundOptions): Sound;
  createVehicle(options?: VehicleOptions): RevforgeVehicle;
  createFlatTerrain(options?: FlatTerrainOptions): Terrain;
  createHeightTerrain(options: HeightTerrainOptions): Terrain;
  toneGain(heardDbA: number): number;
}

declare abstract class Voice {
  setVolume(volume: number): void;
  setMix(mix: Mix): void;
  /** La part (0 à 1) de l'effet de la place d'écoute que garde la sortie ; 0 par défaut, 0,7 à 1 pour un jeu. */
  setPerspective(share: number): void;
  /** Le détail du calcul : `full`, le son de référence ; `reduced`, la moitié du coût, rien au-dessus de 11 kHz ; `distant`, sources regroupées en plus. En fondu. */
  setDetail(detail: DetailName | number): void;
  setListener(listener: ListenerName | number): void;
  setListenerPose(pose: ListenerPose): void;
  readonly levelDbA: number;
  /** Les détonations à l'échappement depuis le début, et la force de la dernière (0 à 1 à peu près). */
  readonly pops: { count: number; force: number };
  sourcePosition(source: SourceName | number): Vec3;
  /** `[left, right, around]` : les oreilles, et ce que la voiture envoie tout autour d'elle (pour la réverbération d'un tunnel). */
  renderAround(frames: number): Float32Array[];
  /** Les pistes sèches (Pa à 1 m), dans l'ordre de `SOURCES` : vues valables jusqu'au rendu suivant. */
  renderSources(frames: number): Float32Array[];
}

export declare class Car extends Voice {
  readonly sampleRate: number;
  readonly generation: number;
  configure(options: { preset?: string; json?: CarJson }): void;
  setConditions(conditions: Conditions): void;
  setDriver(driver: DriverName | number): void;
  setControls(throttle: number, brake?: number, clutch?: number): void;
  setManual(manual: boolean): void;
  shift(direction: number): void;
  setShiftMode(mode: ShiftModeName | number): void;
  setScenario(scenario: ScenarioName | number): void;
  setClutchAssist(assisted: boolean): void;
  /** L'embrayage tout au pied, en manuelle, départ compris : lâché trop vite, le moteur cale. */
  setClutchFoot(foot: boolean): void;
  /** Le levier d'une grille en H : droit à ce rapport ; 0 le point mort, −1 la marche arrière. */
  selectGear(gear: number): void;
  crank(): void;
  releaseKey(): void;
  repairGearbox(): void;
  step(dt: number): void;
  /** Les roues d'un hôte : `stepWheels` seul fait ensuite avancer la voiture. */
  setWheels(link?: WheelLinkName | number): void;
  setSelector(selector: SelectorName | number): void;
  stepWheels(step: WheelsStep, into?: WheelTorques): WheelTorques;
  wheelTorques(into?: WheelTorques): WheelTorques;
  state(): CarState;
  /** La physique avance de `frames` échantillons, puis le son les rend. */
  process(frames: number, stereo?: boolean): Float32Array[];
  /** Le son seul, sans avancer la physique. */
  render(frames: number, stereo?: boolean): Float32Array[];
  soundFrame(): Uint8Array;
  soundSetup(): Uint8Array;
  destroy(): void;
}

export declare class Sound extends Voice {
  readonly sampleRate: number;
  pushCar(car: Car): void;
  pushVehicle(vehicle: RevforgeVehicle): void;
  pushFrame(bytes: Uint8Array | ArrayBuffer): void;
  pushSetup(bytes: Uint8Array | ArrayBuffer): void;
  setInput(input: SoundInput): void;
  render(frames: number, stereo?: boolean): Float32Array[];
  destroy(): void;
}

export interface NodeOptions {
  /** 'car' : toute la voiture dans le worklet (le site) ; 'sound' : le son seul, nourri par `follow` ou `setInput`. */
  mode?: 'car' | 'sound';
  preset?: string;
  json?: CarJson;
  conditions?: Conditions;
  wasm?: string | URL | ArrayBuffer | Uint8Array;
  worklet?: string | URL;
  telemetryHz?: number;
  /** Une seconde sortie, un canal : ce que la voiture envoie tout autour d'elle (mode 'sound'), à donner à la réverbération d'un tunnel. */
  around?: boolean;
  /** Une fois par seconde, ce que coûte le rendu dans le worklet (`RevforgeNode.stats`). */
  measure?: boolean;
}

/** Le coût du son dans le worklet : millisecondes de calcul par seconde de son, part du temps réel, pire bloc. */
export interface RenderStats {
  msPerSecond: number;
  load: number;
  worstBlockMs: number;
  blockFrames: number;
}

/** La brique véhicule : le jeu garde la caisse suspendue ; `stepAlone` fait rouler le châssis de référence sur un `Terrain`. */
export declare class RevforgeVehicle {
  readonly handle: number;
  readonly mount: VehicleMount;
  readonly generation: number;
  aids: Aids;
  configure(options: VehicleOptions): void;
  setSteeringAssist(enabled: boolean): void;
  /** L'angle de volant (rad) pour une position de stick de −1 à 1, une fois par pas de `dt` secondes. */
  assistSteering(input: number, dt: number): number;
  /** Le même pour des touches (−1 droite, 0, 1 gauche) : brève, elle corrige ; tenue, elle tourne de plus en plus, jusqu'à la limite. */
  assistKeys(key: number, dt: number): number;
  /** Le poids du pilote d'une moto, de −1 (sur l'avant) à 1 (en arrière : elle cabre) ; 0 au défaut. */
  setRiderShift(shift: number): void;
  place(body: BodyState): void;
  step(input: VehicleInput, into?: VehicleOutput): VehicleOutput;
  stepAlone(dt: number, controls: VehicleControls, terrain: Terrain): void;
  output(into?: VehicleOutput): VehicleOutput;
  outputBytes(): Uint8Array;
  carState(): CarState;
  crank(): void;
  releaseKey(): void;
  setManual(manual: boolean): void;
  shift(direction: number): void;
  setSelector(selector: SelectorName | number): void;
  /** Jusqu'à quelle vitesse (m/s) la boîte accepte un rapport contre la marche ; 0,7 par défaut. */
  setCounterEngage(metresPerSecond: number): void;
  setClutch(pedal: number): void;
  setClutchAssist(assisted: boolean): void;
  /** L'embrayage tout au pied, en manuelle, départ compris : lâché trop vite, le moteur cale. */
  setClutchFoot(foot: boolean): void;
  /** Le levier d'une grille en H : droit à ce rapport ; 0 le point mort, −1 la marche arrière. */
  selectGear(gear: number): void;
  setShiftMode(mode: ShiftModeName | number): void;
  soundFrame(): Uint8Array;
  soundSetup(): Uint8Array;
  destroy(): void;
}

/** Un sol du châssis de référence : un plan ou une carte de hauteurs, avec des bandes d'autres revêtements. */
export declare class Terrain {
  readonly handle: number;
  setHeights(heights: ArrayLike<number>): void;
  addPatch(x0: number, x1: number, y0: number, y1: number, surface: GroundName | number): void;
  height(x: number, y: number): number;
  surfaceAt(x: number, y: number): number;
  probe(origin: Vec3, direction: Vec3, reach: number): Required<GroundContact>;
  destroy(): void;
}

export declare function createRevforgeNode(context: BaseAudioContext, options?: NodeOptions): Promise<RevforgeNode>;

export declare class RevforgeNode {
  readonly node: AudioWorkletNode;
  readonly mode: 'car' | 'sound';
  /** Le dernier état reçu du worklet (mode 'car'). */
  state: Partial<CarState> | null;
  onstate: ((state: Partial<CarState>) => void) | null;
  readonly ready: Promise<RevforgeNode>;
  connect(destination: AudioNode): AudioNode;
  disconnect(): void;
  setDriver(driver: DriverName | number): void;
  setControls(throttle: number, brake?: number, clutch?: number): void;
  setManual(manual: boolean): void;
  shift(direction: number): void;
  setShiftMode(mode: ShiftModeName | number): void;
  crank(): void;
  releaseKey(): void;
  configure(options: { preset?: string; json?: CarJson }): void;
  setConditions(conditions: Conditions): void;
  setVolume(volume: number): void;
  setMix(mix: Mix): void;
  setPerspective(share: number): void;
  /** Le détail du calcul : `full`, le son de référence ; `reduced`, la moitié du coût, rien au-dessus de 11 kHz ; `distant`, sources regroupées en plus. En fondu. */
  setDetail(detail: DetailName | number): void;
  setListener(listener: ListenerName | number): void;
  setListenerPose(pose: ListenerPose): void;
  /** Le dernier coût du rendu reçu (`measure`). */
  stats: RenderStats | null;
  onstats: ((stats: RenderStats) => void) | null;
  /** Une détonation vient de partir dans le son : sa force (0 à 1 à peu près), et leur nombre depuis le début. De quoi faire jaillir une flamme. */
  onpop: ((force: number, count: number) => void) | null;
  /** Mode 'sound' : l'état de cette voiture ou de ce véhicule (sans son, dans la page), à chaque pas de sa physique. */
  follow(car: Car | RevforgeVehicle): void;
  setInput(input: SoundInput): void;
}
