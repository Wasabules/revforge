// Les types de Revforge pour JavaScript (index.js). Ils recopient revforge.h : à changer ensemble.

export declare const DRIVER: Readonly<{ off: 0; neutral: 1; pedals: 2; autopilot: 3 }>;
export declare const SHIFT_MODE: Readonly<{ normal: 0; eco: 1; sport: 2; track: 3; paddles: 4 }>;
export declare const SCENARIO: Readonly<{ city: 0; stop_and_go: 1; country: 2; motorway: 3; mountain: 4; drag: 5; track: 6; hill_start: 7; towing: 8 }>;
export declare const START: Readonly<{ warm: 0; cold: 1; half_hour: 2; two_hours: 3 }>;
export declare const LISTENER: Readonly<{ outside: 0; cabin: 1; bay: 2; front: 3; side: 4; far: 5; pipe: 6 }>;
export declare const SOURCES: readonly ['exhaustA', 'exhaustB', 'intake', 'bay', 'underfloor', 'road', 'wheelFrontLeft', 'wheelFrontRight', 'wheelRearLeft', 'wheelRearRight'];
export declare const STATE_FLAGS: Readonly<{
  running: 0x1; cranking: 0x2; stalled: 0x4; cut: 0x8; shifting: 0x10; electric: 0x20; boxBroken: 0x40; startFailed: 0x80; lugging: 0x100;
}>;
export declare const ABI_VERSION: 2;

export type DriverName = keyof typeof DRIVER;
export type ShiftModeName = keyof typeof SHIFT_MODE;
export type ScenarioName = keyof typeof SCENARIO;
export type StartName = keyof typeof START;
export type ListenerName = keyof typeof LISTENER;
export type SourceName = (typeof SOURCES)[number];
export type Vec3 = [number, number, number];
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
  toneGain(heardDbA: number): number;
}

declare abstract class Voice {
  setVolume(volume: number): void;
  setListener(listener: ListenerName | number): void;
  setListenerPose(pose: ListenerPose): void;
  readonly levelDbA: number;
  sourcePosition(source: SourceName | number): Vec3;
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
  crank(): void;
  releaseKey(): void;
  repairGearbox(): void;
  step(dt: number): void;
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
  setListener(listener: ListenerName | number): void;
  setListenerPose(pose: ListenerPose): void;
  /** Mode 'sound' : l'état de cette voiture (sans son, dans la page), à chaque pas de sa physique. */
  follow(car: Car): void;
  setInput(input: SoundInput): void;
}
