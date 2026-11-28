// Revforge pour JavaScript : la voiture et le son de son moteur, dans le WebAssembly de la bibliothèque (revforge.h).
// Une instance du module (`loadRevforge`) porte plusieurs voitures et plusieurs sons. La physique tourne dans le fil du jeu
// (`Car`) ; le son dans un AudioWorklet (`createRevforgeNode`), soit avec toute la voiture (comme le site), soit seul, nourri
// par la physique de la page à sa cadence (mode découplé, sans SharedArrayBuffer).

/** Les constantes de revforge.h. */
export const DRIVER = Object.freeze({ off: 0, neutral: 1, pedals: 2, autopilot: 3 });
export const SHIFT_MODE = Object.freeze({ normal: 0, eco: 1, sport: 2, track: 3, paddles: 4 });
export const SCENARIO = Object.freeze({ city: 0, stop_and_go: 1, country: 2, motorway: 3, mountain: 4, drag: 5, track: 6, hill_start: 7, towing: 8 });
export const START = Object.freeze({ warm: 0, cold: 1, half_hour: 2, two_hours: 3 });
export const LISTENER = Object.freeze({ outside: 0, cabin: 1, bay: 2, front: 3, side: 4, far: 5, pipe: 6 });
export const SOURCES = Object.freeze(['exhaustA', 'exhaustB', 'intake', 'bay', 'underfloor', 'road', 'wheelFrontLeft', 'wheelFrontRight', 'wheelRearLeft', 'wheelRearRight']);
export const STATE_FLAGS = Object.freeze({
  running: 0x1, cranking: 0x2, stalled: 0x4, cut: 0x8, shifting: 0x10, electric: 0x20, boxBroken: 0x40, startFailed: 0x80, lugging: 0x100,
});
export const ABI_VERSION = 2;

const STATUS = ['ok', 'argument', 'not_found', 'version', 'state', 'memory'];
const MAX_FRAMES = 8192;
const ERROR_BYTES = 268;
// revforge_car_state, revforge_sound_input, revforge_listener_pose : décalages de revforge.h (vérifiés en C++ par static_assert).
const STATE_BYTES = 112;
const INPUT_BYTES = 48;
const POSE_BYTES = 44;

/** Une erreur de la bibliothèque : `code` (revforge_status), `line` et `column` dans un JSON. */
export class RevforgeError extends Error {
  constructor(code, message, line = 0, column = 0) {
    super(message || `revforge: ${code}`);
    this.name = 'RevforgeError';
    this.code = code;
    this.line = line;
    this.column = column;
  }
}

/**
 * Charge le module : `source` est une URL, des octets (ArrayBuffer, Uint8Array), un `WebAssembly.Module`, ou rien (le
 * fichier revforge.wasm à côté de ce script). Rend un `Revforge` : une instance, sa mémoire, ses voitures et ses sons.
 */
export async function loadRevforge(source) {
  const module = await compileRevforge(source);
  return new Revforge(module);
}

/** Compile le module sans l'instancier : à donner à `new Revforge(module)` ou à `createRevforgeNode`. */
export async function compileRevforge(source) {
  if (source instanceof WebAssembly.Module) return source;
  return WebAssembly.compile(await wasmBytes(source));
}

/** Les octets du module : de quoi les passer à un AudioWorklet. */
export async function wasmBytes(source) {
  if (source instanceof ArrayBuffer) return source;
  if (ArrayBuffer.isView(source)) return source.buffer.slice(source.byteOffset, source.byteOffset + source.byteLength);
  const url = source ?? new URL('./revforge.wasm', import.meta.url);
  if (typeof process !== 'undefined' && process.versions?.node && String(url).startsWith('file:')) {
    const { readFile } = await import('node:fs/promises');
    const bytes = await readFile(new URL(url));
    return bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength);
  }
  const response = await fetch(url);
  if (!response.ok) throw new Error(`revforge: ${url} (${response.status})`);
  return response.arrayBuffer();
}

/** Une instance du module : sa mémoire est fixe (16 Mo), de quoi porter une quinzaine de voitures avec son. */
export class Revforge {
  constructor(module) {
    const { exports } = new WebAssembly.Instance(module, {});
    exports._initialize?.();
    this.module = module;
    this.rf = exports;
    if (exports.revforge_abi_version() !== ABI_VERSION) throw new RevforgeError(3, `revforge: ABI ${exports.revforge_abi_version()}, expected ${ABI_VERSION}`);
    this.error = exports.revforge_wasm_alloc(ERROR_BYTES);
    this.scratch = exports.revforge_wasm_alloc(Math.max(STATE_BYTES, INPUT_BYTES, POSE_BYTES));
  }

  get version() {
    const v = this.rf.revforge_version();
    return `${v >> 16}.${(v >> 8) & 255}.${v & 255}`;
  }

  /** Les préréglages compilés : `{ id, name, description }`. */
  presets() {
    const out = [];
    for (let i = 0; i < this.rf.revforge_preset_count(); i++) {
      out.push({ id: this.string(this.rf.revforge_preset_id(i)), name: this.string(this.rf.revforge_preset_name(i)), description: this.string(this.rf.revforge_preset_description(i)) });
    }
    return out;
  }

  /** Une voiture : `{ preset }` ou `{ json }` (texte ou objet au format de presets/presets.json), `sampleRate` 0 sans son. */
  createCar(options = {}) {
    return new Car(this, options);
  }

  /** Un son sans voiture : `{ preset }` ou `{ json }` pour `setInput`, ou rien pour `pushSetup`/`pushFrame`. */
  createSound(options = {}) {
    return new Sound(this, options);
  }

  /** Le gain des pascals à la sortie numérique pour ce niveau entendu (dB(A)) : celui que le son applique lui-même. */
  toneGain(heardDbA) {
    return this.rf.revforge_tone_gain(heardDbA);
  }

  // ── Le passage de JavaScript à la mémoire du module ──

  get memory() {
    return this.rf.memory.buffer;
  }

  string(pointer) {
    if (!pointer) return null;
    const bytes = new Uint8Array(this.memory, pointer);
    let end = 0;
    while (bytes[end] !== 0) end++;
    return new TextDecoder().decode(bytes.subarray(0, end));
  }

  /** Un texte C (UTF-8, fini par un zéro) dans le module : à libérer par `free`. */
  cString(text) {
    const bytes = new TextEncoder().encode(`${text}\0`);
    const pointer = this.rf.revforge_wasm_alloc(bytes.length);
    new Uint8Array(this.memory, pointer, bytes.length).set(bytes);
    return { pointer, length: bytes.length - 1 };
  }

  free(pointer) {
    if (pointer) this.rf.revforge_wasm_free(pointer);
  }

  /** L'erreur que la dernière création a laissée. */
  lastError() {
    const view = new DataView(this.memory, this.error, ERROR_BYTES);
    const code = view.getInt32(0, true);
    return new RevforgeError(code, this.string(this.error + 12) || STATUS[code] || `revforge: ${code}`, view.getInt32(4, true), view.getInt32(8, true));
  }

  /** Crée par préréglage ou par JSON, avec `create(idPointer)` ou `createJson(textPointer, length)`. */
  make(options, create, createJson) {
    let handle;
    if (options.json !== undefined) {
      const text = typeof options.json === 'string' ? options.json : JSON.stringify(options.json);
      const { pointer, length } = this.cString(text);
      handle = createJson(pointer, length);
      this.free(pointer);
    } else if (options.preset) {
      const { pointer } = this.cString(options.preset);
      handle = create(pointer);
      this.free(pointer);
    } else {
      handle = create(0);
    }
    if (!handle) throw this.lastError();
    return handle;
  }
}

/** Deux tampons de son dans le module, et leurs vues : réutilisés d'un rendu à l'autre. */
class Buffers {
  constructor(revforge, channels) {
    this.revforge = revforge;
    this.pointers = Array.from({ length: channels }, () => revforge.rf.revforge_wasm_alloc(MAX_FRAMES * 4));
  }
  views(frames) {
    return this.pointers.map((pointer) => new Float32Array(this.revforge.memory, pointer, frames));
  }
  free() {
    for (const pointer of this.pointers) this.revforge.free(pointer);
    this.pointers = [];
  }
}

function checkFrames(frames) {
  if (!Number.isInteger(frames) || frames <= 0 || frames > MAX_FRAMES) throw new RangeError(`revforge: frames must be 1 to ${MAX_FRAMES}`);
}

function writePose(revforge, pose) {
  const view = new DataView(revforge.memory, revforge.scratch, POSE_BYTES);
  const at = pose.position ?? [0, 0, 0];
  const forward = pose.forward ?? [0, 0, 0];
  const up = pose.up ?? [0, 0, 1];
  view.setUint32(0, POSE_BYTES, true);
  for (let i = 0; i < 3; i++) {
    view.setFloat32(4 + 4 * i, at[i] ?? 0, true);
    view.setFloat32(16 + 4 * i, forward[i] ?? 0, true);
    view.setFloat32(28 + 4 * i, up[i] ?? 0, true);
  }
  view.setFloat32(40, pose.seconds ?? 0, true);
  return revforge.scratch;
}

/** L'écoute, le volume et le niveau : communs à la voiture et au son. */
class Voice {
  /** 0 à 1 (0,7 par défaut). */
  setVolume(volume) {
    this.revforge.rf.revforge_sound_set_volume(this.voice, volume);
  }
  /** Une position toute prête : `LISTENER.outside`, `'cabin'`… */
  setListener(listener) {
    this.revforge.rf.revforge_sound_set_listener(this.voice, typeof listener === 'string' ? LISTENER[listener] : listener);
  }
  /**
   * L'écoute d'un jeu, dans le repère de la voiture (m ; x avant, y gauche, z haut) : `{ position, forward, up, seconds }`.
   * `seconds` : la durée de l'image, pour la vraie vitesse et le vrai Doppler ; 0, un saut de caméra en fondu.
   */
  setListenerPose(pose) {
    this.revforge.rf.revforge_sound_set_listener_pose(this.voice, writePose(this.revforge, pose));
  }
  /** Niveau estimé à l'écoute, dB(A), avant le volume. */
  get levelDbA() {
    return this.revforge.rf.revforge_sound_level_dba(this.voice);
  }
  /** Où est une source sur la voiture : `[x, y, z]` (m). */
  sourcePosition(source) {
    const index = typeof source === 'string' ? SOURCES.indexOf(source) : source;
    const status = this.revforge.rf.revforge_sound_source_position(this.voice, index, this.revforge.scratch);
    if (status !== 0) throw new RevforgeError(status, `revforge: source ${source}`);
    return Array.from(new Float32Array(this.revforge.memory, this.revforge.scratch, 3));
  }
  /** Les pistes sèches (Pa à 1 m), dans l'ordre de `SOURCES`. Les vues restent valables jusqu'au rendu suivant. */
  renderSources(frames) {
    checkFrames(frames);
    this.sources ??= new Buffers(this.revforge, SOURCES.length);
    const table = (this.sourceTable ??= this.revforge.rf.revforge_wasm_alloc(4 * SOURCES.length));
    new Uint32Array(this.revforge.memory, table, SOURCES.length).set(this.sources.pointers);
    this.revforge.rf.revforge_sound_render_sources(this.voice, table, frames);
    return this.sources.views(frames);
  }
}

/** Une voiture entière : sa physique, et son son si `sampleRate` n'est pas nul. Tous ses appels depuis un même fil. */
export class Car extends Voice {
  constructor(revforge, options = {}) {
    super();
    const rf = revforge.rf;
    this.revforge = revforge;
    this.sampleRate = options.sampleRate ?? 0;
    this.handle = revforge.make(
      options,
      (id) => rf.revforge_car_create(id, this.sampleRate, revforge.error),
      (text, length) => rf.revforge_car_create_json(text, length, this.sampleRate, revforge.error),
    );
    this.voice = rf.revforge_car_sound(this.handle);
    this.buffers = this.voice ? new Buffers(revforge, 2) : null;
    this.frameBytes = rf.revforge_sound_frame_bytes();
    this.setupBytes = rf.revforge_sound_setup_bytes();
  }

  /** Une autre voiture sous la même poignée, qui garde son état : `{ preset }` ou `{ json }`. */
  configure(options) {
    const rf = this.revforge.rf;
    let status;
    if (options.json !== undefined) {
      const text = typeof options.json === 'string' ? options.json : JSON.stringify(options.json);
      const { pointer, length } = this.revforge.cString(text);
      status = rf.revforge_car_configure_json(this.handle, pointer, length, this.revforge.error);
      this.revforge.free(pointer);
    } else {
      const { pointer } = this.revforge.cString(options.preset);
      status = rf.revforge_car_configure(this.handle, pointer, this.revforge.error);
      this.revforge.free(pointer);
    }
    if (status !== 0) throw this.revforge.lastError();
  }

  /** L'air du jour et le moteur au départ : `{ ambientC, altitudeM, start }` (`START`). */
  setConditions({ ambientC = 20, altitudeM = 0, start = START.warm } = {}) {
    const status = this.revforge.rf.revforge_car_set_conditions(this.handle, ambientC, altitudeM, typeof start === 'string' ? START[start] : start);
    if (status !== 0) throw new RevforgeError(status, 'revforge: conditions out of range');
  }

  get generation() {
    return this.revforge.rf.revforge_car_generation(this.handle);
  }

  setDriver(driver) {
    this.revforge.rf.revforge_car_set_driver(this.handle, typeof driver === 'string' ? DRIVER[driver] : driver);
  }
  setControls(throttle, brake = 0, clutch = 0) {
    this.revforge.rf.revforge_car_set_controls(this.handle, throttle, brake, clutch);
  }
  setManual(manual) {
    this.revforge.rf.revforge_car_set_transmission(this.handle, manual ? 1 : 0);
  }
  shift(direction) {
    this.revforge.rf.revforge_car_shift(this.handle, direction);
  }
  setShiftMode(mode) {
    this.revforge.rf.revforge_car_set_shift_mode(this.handle, typeof mode === 'string' ? SHIFT_MODE[mode] : mode);
  }
  setScenario(scenario) {
    this.revforge.rf.revforge_car_set_scenario(this.handle, typeof scenario === 'string' ? SCENARIO[scenario] : scenario);
  }
  setClutchAssist(assisted) {
    this.revforge.rf.revforge_car_set_clutch_assist(this.handle, assisted ? 1 : 0);
  }
  /** Tourne la clé et la tient ; `releaseKey` la relâche. */
  crank() {
    this.revforge.rf.revforge_car_crank(this.handle);
  }
  releaseKey() {
    this.revforge.rf.revforge_car_release_key(this.handle);
  }
  repairGearbox() {
    this.revforge.rf.revforge_car_repair_gearbox(this.handle);
  }

  /** La physique avance de `dt` secondes (pas internes de 1 ms). */
  step(dt) {
    this.revforge.rf.revforge_car_step(this.handle, dt);
  }

  /** L'état à l'instant, lu d'un coup. */
  state() {
    const rf = this.revforge.rf;
    const view = new DataView(this.revforge.memory, this.revforge.scratch, STATE_BYTES);
    view.setUint32(0, STATE_BYTES, true);
    rf.revforge_car_get_state(this.handle, this.revforge.scratch);
    const f = (offset) => view.getFloat32(offset, true);
    const flags = view.getUint32(104, true);
    return {
      version: view.getUint32(4, true),
      time: view.getFloat64(8, true),
      rpm: f(16), idleRpm: f(20), redlineRpm: f(24), speedMs: f(28),
      gear: view.getInt32(32, true), gears: view.getInt32(36, true),
      throttle: f(40), load: f(44), boostBar: f(48), torqueNm: f(52), powerKw: f(56),
      clutch: f(60), clutchSlipKw: f(64), wheelRpm: f(68), wheelSlipMs: f(72), turboRpm: f(76),
      coolantC: f(80), oilC: f(84), batteryV: f(88), starterA: f(92), fuelLph: f(96), levelDbA: f(100),
      flags,
      running: (flags & STATE_FLAGS.running) !== 0,
      cranking: (flags & STATE_FLAGS.cranking) !== 0,
      stalled: (flags & STATE_FLAGS.stalled) !== 0,
    };
  }

  /** La physique avance de `frames` échantillons, puis le son les rend : `[left, right]` (vues, valables jusqu'au rendu suivant). */
  process(frames, stereo = true) {
    checkFrames(frames);
    if (!this.buffers) throw new RevforgeError(4, 'revforge: this car has no sound (sampleRate 0)');
    const [left, right] = this.buffers.pointers;
    this.revforge.rf.revforge_car_process(this.handle, left, stereo ? right : 0, frames);
    return this.buffers.views(frames);
  }

  /** Le son seul, sans avancer la physique : les états de `step` rejoints en ligne droite. */
  render(frames, stereo = true) {
    checkFrames(frames);
    if (!this.buffers) throw new RevforgeError(4, 'revforge: this car has no sound (sampleRate 0)');
    const [left, right] = this.buffers.pointers;
    this.revforge.rf.revforge_car_render(this.handle, left, stereo ? right : 0, frames);
    return this.buffers.views(frames);
  }

  /** L'état du son à l'instant, en octets (copie) : pour un son dans un autre module, un AudioWorklet par exemple. */
  soundFrame() {
    return this.copyOut(this.frameBytes, (pointer, size) => this.revforge.rf.revforge_car_sound_frame(this.handle, pointer, size));
  }

  /** La configuration du son, en octets (copie) : à renvoyer quand `generation` change. */
  soundSetup() {
    return this.copyOut(this.setupBytes, (pointer, size) => this.revforge.rf.revforge_car_sound_setup(this.handle, pointer, size));
  }

  copyOut(size, write) {
    const pointer = this.revforge.rf.revforge_wasm_alloc(size);
    const written = write(pointer, size);
    const out = new Uint8Array(this.revforge.memory, pointer, written).slice();
    this.revforge.free(pointer);
    return out;
  }

  destroy() {
    this.buffers?.free();
    this.sources?.free();
    this.revforge.free(this.sourceTable);
    this.revforge.rf.revforge_car_destroy(this.handle);
    this.handle = 0;
  }
}

/** Un son sans voiture. `render*` depuis le fil audio ; le reste depuis un seul autre fil (en JavaScript, le même). */
export class Sound extends Voice {
  constructor(revforge, options = {}) {
    super();
    const rf = revforge.rf;
    this.revforge = revforge;
    this.sampleRate = options.sampleRate ?? 48000;
    this.voice = revforge.make(
      options,
      (id) => rf.revforge_sound_create(id, this.sampleRate, revforge.error),
      (text, length) => rf.revforge_sound_create_json(text, length, this.sampleRate, revforge.error),
    );
    this.buffers = new Buffers(revforge, 2);
  }

  /** L'état d'une voiture du même module. */
  pushCar(car) {
    const status = this.revforge.rf.revforge_sound_push_car(this.voice, car.handle);
    if (status !== 0) throw new RevforgeError(status, 'revforge: push_car');
  }

  /** Les octets de `Car.soundFrame()` et `Car.soundSetup()`, venus d'un autre module. */
  pushFrame(bytes) {
    this.push(bytes, this.revforge.rf.revforge_sound_push_frame);
  }
  pushSetup(bytes) {
    this.push(bytes, this.revforge.rf.revforge_sound_push_setup);
  }

  push(bytes, call) {
    const view = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes);
    const pointer = this.revforge.rf.revforge_wasm_alloc(view.length);
    new Uint8Array(this.revforge.memory, pointer, view.length).set(view);
    const status = call(this.voice, pointer, view.length);
    this.revforge.free(pointer);
    if (status !== 0) throw new RevforgeError(status, 'revforge: bytes from another version, or truncated');
  }

  /**
   * Pour un jeu qui a sa propre physique : `{ time, rpm, throttle, load, boost, gear, clutch, speedMs, wheelSlipMs, cut, cranking }`.
   * `time` (s, croissant) : le son rejoint chaque état sur l'écart au précédent.
   */
  setInput(input) {
    const view = new DataView(this.revforge.memory, this.revforge.scratch, INPUT_BYTES);
    view.setUint32(0, INPUT_BYTES, true);
    view.setUint32(4, (input.cut ? 1 : 0) | (input.cranking ? 2 : 0), true);
    view.setFloat64(8, input.time ?? 0, true);
    view.setFloat32(16, input.rpm ?? 0, true);
    view.setFloat32(20, input.throttle ?? -1, true);
    view.setFloat32(24, input.load ?? 0, true);
    view.setFloat32(28, input.boost ?? 0, true);
    view.setInt32(32, input.gear ?? 0, true);
    view.setFloat32(36, input.clutch ?? 1, true);
    view.setFloat32(40, input.speedMs ?? 0, true);
    view.setFloat32(44, input.wheelSlipMs ?? 0, true);
    const status = this.revforge.rf.revforge_sound_set_input(this.voice, this.revforge.scratch);
    if (status !== 0) throw new RevforgeError(status, 'revforge: set_input');
  }

  /** `frames` échantillons : `[left, right]` (vues, valables jusqu'au rendu suivant). */
  render(frames, stereo = true) {
    checkFrames(frames);
    const [left, right] = this.buffers.pointers;
    this.revforge.rf.revforge_sound_render(this.voice, left, stereo ? right : 0, frames);
    return this.buffers.views(frames);
  }

  destroy() {
    this.buffers.free();
    this.sources?.free();
    this.revforge.free(this.sourceTable);
    this.revforge.rf.revforge_sound_destroy(this.voice);
    this.voice = 0;
  }
}

// ── Le son dans un AudioWorklet ──

/**
 * Le nœud audio : `mode` 'car' (toute la voiture dans le worklet, comme le site ; la page l'envoie en commandes) ou 'sound'
 * (le son seul ; la page garde sa physique et lui passe ses états, `follow`). `wasm` : URL, octets ou rien (revforge.wasm à
 * côté de ce script). Rend un `RevforgeNode`, déjà prêt, à connecter (`node.connect(context.destination)`).
 */
export async function createRevforgeNode(context, options = {}) {
  const bytes = await wasmBytes(options.wasm);
  await context.audioWorklet.addModule(options.worklet ?? new URL('./worklet.js', import.meta.url));
  const node = new AudioWorkletNode(context, 'revforge', {
    numberOfInputs: 0,
    numberOfOutputs: 1,
    outputChannelCount: [2],
    processorOptions: {
      wasm: bytes,
      mode: options.mode ?? 'car',
      preset: options.preset ?? null,
      json: options.json === undefined ? null : typeof options.json === 'string' ? options.json : JSON.stringify(options.json),
      conditions: options.conditions ?? null,
      telemetryHz: options.telemetryHz ?? 30,
    },
  });
  const wrapped = new RevforgeNode(node, options.mode ?? 'car');
  await wrapped.ready;
  return wrapped;
}

/** Le nœud et ses commandes : chaque méthode est un message au worklet. */
export class RevforgeNode {
  constructor(node, mode) {
    this.node = node;
    this.mode = mode;
    this.state = null;
    this.onstate = null;
    this.sentGeneration = -1;
    this.ready = new Promise((resolve, reject) => {
      node.port.onmessage = ({ data }) => {
        if (data.type === 'ready') resolve(this);
        else if (data.type === 'error') reject(new Error(data.message));
        else if (data.type === 'state') {
          this.state = data.state;
          this.onstate?.(data.state);
        }
      };
    });
  }

  connect(destination) {
    return this.node.connect(destination);
  }
  disconnect() {
    this.node.disconnect();
  }
  send(message, transfer) {
    this.node.port.postMessage(message, transfer ?? []);
  }

  // Mode 'car' : les commandes de la voiture.
  setDriver(driver) { this.send({ type: 'driver', driver: typeof driver === 'string' ? DRIVER[driver] : driver }); }
  setControls(throttle, brake = 0, clutch = 0) { this.send({ type: 'controls', throttle, brake, clutch }); }
  setManual(manual) { this.send({ type: 'manual', manual }); }
  shift(direction) { this.send({ type: 'shift', direction }); }
  setShiftMode(mode) { this.send({ type: 'shiftMode', mode: typeof mode === 'string' ? SHIFT_MODE[mode] : mode }); }
  crank() { this.send({ type: 'crank' }); }
  releaseKey() { this.send({ type: 'releaseKey' }); }
  configure(options) { this.send({ type: 'configure', preset: options.preset ?? null, json: options.json === undefined ? null : typeof options.json === 'string' ? options.json : JSON.stringify(options.json) }); }
  setConditions(conditions) { this.send({ type: 'conditions', conditions }); }

  // Les deux modes : l'écoute et le volume.
  setVolume(volume) { this.send({ type: 'volume', volume }); }
  setListener(listener) { this.send({ type: 'listener', listener: typeof listener === 'string' ? LISTENER[listener] : listener }); }
  setListenerPose(pose) { this.send({ type: 'pose', pose }); }

  // Mode 'sound' : les états de la physique de la page.
  /** À chaque pas de la physique : l'état de `car` (sans son, dans la page), et sa configuration si elle a changé. */
  follow(car) {
    if (car.generation !== this.sentGeneration) {
      const setup = car.soundSetup();
      this.send({ type: 'setup', bytes: setup.buffer }, [setup.buffer]);
      this.sentGeneration = car.generation;
    }
    const frame = car.soundFrame();
    this.send({ type: 'frame', bytes: frame.buffer }, [frame.buffer]);
  }
  /** Un son piloté par une physique qui n'est pas celle de Revforge (`Sound.setInput`). */
  setInput(input) { this.send({ type: 'input', input }); }
}
