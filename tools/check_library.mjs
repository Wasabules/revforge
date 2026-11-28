// La bibliothèque en WebAssembly doit rendre le même son que le natif, et que le site, au bit près.
// Usage : node tools/check_library.mjs build-wasm/revforge-lib.wasm build/revforge-minimal [build-wasm/revforge.wasm]
//  - natif : le scénario de examples/cpp/minimal.cpp, rejoué ici, comparé à l'empreinte qu'écrit le programme ;
//  - site : la même voiture configurée comme le fait le site (rf_*), aux mêmes gestes, comparée à la voiture de la bibliothèque.
import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';

const [libraryPath, minimalPath, sitePath] = process.argv.slice(2);
const library = new WebAssembly.Module(readFileSync(libraryPath));
let failed = 0;

function check(label, got, expected) {
  const ok = got === expected;
  if (!ok) failed++;
  console.log(`${ok ? 'identique ' : 'DIFFÉRENT '} ${label}${ok ? '' : ` : ${got} au lieu de ${expected}`}`);
}

function instance(module) {
  const { exports } = new WebAssembly.Instance(module, {});
  exports._initialize?.();
  return exports;
}

/** L'empreinte du rendu 16 bits entrelacé, comme le natif. */
function fnv(hash, left, right) {
  for (let i = 0; i < left.length; i++) {
    for (const s of [left[i], right[i]]) {
      const v = Math.max(-32768, Math.min(32767, Math.trunc(Math.fround(s * Math.fround(32767)))));
      hash = Math.imul(hash ^ (v & 0xffff), 16777619) >>> 0;
    }
  }
  return hash;
}

function libraryCar(rf, preset, rate) {
  const bytes = new TextEncoder().encode(`${preset}\0`);
  const id = rf.revforge_wasm_alloc(bytes.length);
  new Uint8Array(rf.memory.buffer, id, bytes.length).set(bytes);
  const car = rf.revforge_car_create(id, rate, 0);
  rf.revforge_wasm_free(id);
  return car;
}

// ── Natif : examples/cpp/minimal.cpp ──
const throttleMinimal = (t) => (t < 2 ? 0 : t < 7 ? 1 : t < 8.5 ? 0 : 0.25);
for (const preset of ['hot_hatch_na', 'city_14', 'v8_supercharged', 'two_stroke_triple']) {
  const rf = instance(library);
  const rate = 48000;
  const car = libraryCar(rf, preset, rate);
  rf.revforge_car_set_driver(car, 2);
  rf.revforge_car_crank(car);
  rf.revforge_car_release_key(car);
  const left = rf.revforge_wasm_alloc(128 * 4);
  const right = rf.revforge_wasm_alloc(128 * 4);
  let hash = 2166136261;
  for (let i = 0; i < (12 * rate) / 128; i++) {
    rf.revforge_car_set_controls(car, throttleMinimal((i * 128) / rate), 0, 0);
    rf.revforge_car_process(car, left, right, 128);
    hash = fnv(hash, new Float32Array(rf.memory.buffer, left, 128), new Float32Array(rf.memory.buffer, right, 128));
  }
  const nativeOut = execFileSync(minimalPath, ['/dev/null', preset]).toString().trim().split('\n').pop();
  check(`natif, ${preset} (examples/cpp/minimal)`, hash.toString(16).padStart(8, '0'), nativeOut);
}

// ── Le site : la même voiture, configurée par rf_* comme le fait la page, puis les mêmes gestes ──
if (sitePath) {
  const site = new WebAssembly.Module(readFileSync(sitePath));
  // Les arguments de rf_set_car et rf_set_config pour city_14 et hot_hatch_turbo (mêmes positions que config.ts).
  const SITE = {
    city_14: (rf) => {
      rf.rf_set_car(0, 1100, 15, 0, 0, 2);
      rf.rf_set_config(4, 0, 1360, 75, 6200, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 400, 0, 0, 0);
    },
    hot_hatch_turbo: (rf) => {
      rf.rf_set_car(1, 1400, 18, 2, 0, 2);
      rf.rf_set_config(4, 0, 1984, 83, 6500, 1, 1, 0, 0, 1, 0, 1.3, 0, 1, 0, 0, 400, 0, 0, 0);
    },
  };
  const throttle = (t) => (t < 1.5 ? 0 : t < 6 ? 1 : t < 7 ? 0 : 0.3);
  for (const [preset, configure] of Object.entries(SITE)) {
    for (const start of [0, 1]) {
      const rate = 48000;
      const seconds = 10;
      // Le site : rf_init, la voiture, le moteur et ses réglages du socle, puis le volume, le mode Conduite, la clé.
      const s = instance(site);
      s.rf_init(rate);
      const tuning = [20, 0, start, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
      s.rf_set_tuning(...tuning);
      configure(s);
      s.rf_set_volume(0.7);
      s.rf_set_transmission(0);
      s.rf_set_clutch_assist(1);
      s.rf_set_mode(2);
      s.rf_crank();
      s.rf_release_key();
      let siteHash = 2166136261;
      for (let i = 0; i < (seconds * rate) / 128; i++) {
        s.rf_set_controls(throttle((i * 128) / rate), 0, 0);
        s.rf_render_stereo(128);
        siteHash = fnv(siteHash, new Float32Array(s.memory.buffer, s.rf_buffer(), 128), new Float32Array(s.memory.buffer, s.rf_buffer_right(), 128));
      }
      // La bibliothèque : le préréglage, l'état au départ, puis les mêmes gestes.
      const rf = instance(library);
      const car = libraryCar(rf, preset, rate);
      rf.revforge_car_set_conditions(car, 20, 0, start);
      rf.revforge_car_set_driver(car, 2);
      rf.revforge_car_crank(car);
      rf.revforge_car_release_key(car);
      const left = rf.revforge_wasm_alloc(128 * 4);
      const right = rf.revforge_wasm_alloc(128 * 4);
      let hash = 2166136261;
      for (let i = 0; i < (seconds * rate) / 128; i++) {
        rf.revforge_car_set_controls(car, throttle((i * 128) / rate), 0, 0);
        rf.revforge_car_process(car, left, right, 128);
        hash = fnv(hash, new Float32Array(rf.memory.buffer, left, 128), new Float32Array(rf.memory.buffer, right, 128));
      }
      check(`site, ${preset}, départ ${start ? 'froid' : 'chaud'}`, hash.toString(16).padStart(8, '0'), siteHash.toString(16).padStart(8, '0'));
    }
  }
}

if (failed) {
  console.log(`${failed} différence(s)`);
  process.exit(1);
}
