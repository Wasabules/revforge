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
