// Ce que coûte une voiture dans le WebAssembly de la bibliothèque : 30 s de pilote automatique (le trajet `City`, comme
// `revforge-render --scenario lap`), par blocs de 128 échantillons à 44,1 kHz, en mono et en stéréo, physique comprise ; puis
// la mémoire du tas par voiture, avec et sans son.
// Usage : node tools/bench_library.mjs build-wasm/revforge-lib.wasm [secondes]
import { readFileSync } from 'node:fs';

const [wasmPath, secondsArg] = process.argv.slice(2);
const seconds = Number(secondsArg ?? 30);
const module = new WebAssembly.Module(readFileSync(wasmPath));
const RATE = 44100;
const BLOCK = 128;
const DRIVER_AUTOPILOT = 3;

function instance() {
  const { exports: rf } = new WebAssembly.Instance(module, {});
  rf._initialize?.();
  return rf;
}

function cstring(rf, text) {
  const bytes = new TextEncoder().encode(`${text}\0`);
  const pointer = rf.revforge_wasm_alloc(bytes.length);
  new Uint8Array(rf.memory.buffer, pointer, bytes.length).set(bytes);
  return pointer;
}

function drive(rf, preset, stereo) {
  const id = cstring(rf, preset);
  const car = rf.revforge_car_create(id, RATE, 0);
  rf.revforge_wasm_free(id);
  rf.revforge_car_set_driver(car, DRIVER_AUTOPILOT);
  const left = rf.revforge_wasm_alloc(BLOCK * 4);
  const right = stereo ? rf.revforge_wasm_alloc(BLOCK * 4) : 0;
  const blocks = Math.round((seconds * RATE) / BLOCK);
  const start = process.hrtime.bigint();
  for (let i = 0; i < blocks; i++) rf.revforge_car_process(car, left, right, BLOCK);
  const elapsed = Number(process.hrtime.bigint() - start) / 1e9;
  rf.revforge_car_destroy(car);
  rf.revforge_wasm_free(left);
  if (right) rf.revforge_wasm_free(right);
  return elapsed;
}

console.log(`${seconds} s de son, pilote automatique, blocs de ${BLOCK} à ${RATE} Hz`);
for (const preset of ['city_14', 'v8_cross_plane']) {
  for (const stereo of [false, true]) {
    const rf = instance();
    const elapsed = drive(rf, preset, stereo);
    console.log(`${preset.padEnd(16)} ${stereo ? 'stéréo' : 'mono  '}  ${elapsed.toFixed(2)} s  (${((elapsed / seconds) * 100).toFixed(1)} % d'un cœur)`);
  }
}

console.log('\nTas par voiture (une voiture vivante, après 3 s de conduite) :');
for (const [preset, rate] of [['city_14', RATE], ['v8_cross_plane', RATE], ['w16_hypercar', 48000], ['city_14', 0], ['v8_supercharged', 0]]) {
  const rf = instance();
  const before = rf.revforge_wasm_heap_used();
  const id = cstring(rf, preset);
  const car = rf.revforge_car_create(id, rate, 0);
  rf.revforge_car_set_driver(car, DRIVER_AUTOPILOT);
  const left = rf.revforge_wasm_alloc(BLOCK * 8);
  for (let i = 0; i < Math.round((3 * (rate || RATE)) / BLOCK); i++) {
    if (rate) rf.revforge_car_process(car, left, left + BLOCK * 4, BLOCK);
    else rf.revforge_car_step(car, BLOCK / RATE);
  }
  const used = rf.revforge_wasm_heap_used() - before;
  console.log(`${preset.padEnd(16)} ${rate ? `son à ${rate} Hz` : 'sans son      '}  ${(used / 1048576).toFixed(2)} Mo`);
}
console.log(`\nMémoire du module : ${instance().memory.buffer.byteLength / 1048576} Mo, fixe (pile et données statiques comprises).`);

// ── La brique véhicule : le châssis de référence à 120 Hz sur une carte de hauteurs, comme la piste d'essai, et ce que coûte son son
// dans un autre module (le worklet de la piste) : stéréo à 48 kHz, nourri des états du véhicule en octets.
console.log(`\nLe véhicule, ${seconds} s : physique à 120 Hz (châssis de référence), son découplé stéréo à 48 kHz`);
for (const preset of ['hot_hatch_turbo', 'v8_cross_plane']) {
  const page = instance();
  const worklet = instance();
  const vehicle = page.revforge_vehicle_create(cstring(page, preset), -1, -1, 0);
  const terrain = page.revforge_terrain_create_heights(40, 80, 0.1, 58, -4, 0, 0);
  page.revforge_terrain_add_patch(terrain, 5, 15, -3, 0, 2);
  const controls = page.revforge_wasm_alloc(40);
  const view = new DataView(page.memory.buffer, controls, 40);
  for (let k = 0; k < 40; k += 4) view.setUint32(k, 0, true);
  const sound = worklet.revforge_sound_create(0, 48000, 0);
  const frameBytes = page.revforge_sound_frame_bytes(), setupBytes = page.revforge_sound_setup_bytes();
  const pageFrame = page.revforge_wasm_alloc(frameBytes), pageSetup = page.revforge_wasm_alloc(setupBytes);
  const workletFrame = worklet.revforge_wasm_alloc(frameBytes), workletSetup = worklet.revforge_wasm_alloc(setupBytes);
  page.revforge_vehicle_sound_setup(vehicle, pageSetup, setupBytes);
  new Uint8Array(worklet.memory.buffer, workletSetup, setupBytes).set(new Uint8Array(page.memory.buffer, pageSetup, setupBytes));
  worklet.revforge_sound_push_setup(sound, workletSetup, setupBytes);
  const left = worklet.revforge_wasm_alloc(400 * 4), right = worklet.revforge_wasm_alloc(400 * 4);
  let physics = 0n, audio = 0n;
  const steps = seconds * 120;
  for (let i = 0; i < steps; i++) {
    const t = i / 120;
    view.setFloat64(0, t % 8 < 4 ? 0.8 : -0.8, true);
    view.setFloat64(8, t % 10 < 7 ? 1 : 0, true);
    view.setFloat64(16, t % 10 < 7 ? 0 : 0.6, true);
    const a = process.hrtime.bigint();
    page.revforge_vehicle_step_alone(vehicle, 1 / 120, controls, terrain);
    page.revforge_vehicle_sound_frame(vehicle, pageFrame, frameBytes);
    const b = process.hrtime.bigint();
    new Uint8Array(worklet.memory.buffer, workletFrame, frameBytes).set(new Uint8Array(page.memory.buffer, pageFrame, frameBytes));
    worklet.revforge_sound_push_frame(sound, workletFrame, frameBytes);
    worklet.revforge_sound_render(sound, left, right, 400);
    const c = process.hrtime.bigint();
    physics += b - a;
    audio += c - b;
  }
  const physicsS = Number(physics) / 1e9, audioS = Number(audio) / 1e9;
  console.log(`${preset.padEnd(16)} physique ${((physicsS / (seconds * 60)) * 1000).toFixed(3)} ms par image de 60 Hz · son ${((audioS / seconds) * 100).toFixed(1)} % d'un cœur`);
}
