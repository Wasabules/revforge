// La bibliothèque en WebAssembly doit rendre le même son que le natif, et que le site, au bit près.
// Usage : node tools/check_library.mjs build-wasm/revforge-lib.wasm build/revforge-minimal [build-wasm/revforge.wasm]
//  - natif : le scénario de examples/cpp/minimal.cpp, rejoué ici, comparé à l'empreinte qu'écrit le programme ;
//  - natif encore : les essais du véhicule et des roues d'un hôte (tools/library_trials.cpp, `revforge-trials` à côté de
//    `revforge-minimal`), rejoués ici par l'interface C, comparés son et états ;
//  - site : la même voiture configurée comme le fait le site (rf_*), aux mêmes gestes, comparée à la voiture de la bibliothèque.
import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';

// La ligne de commande en WebAssembly (cible revforge_render_wasm), lancée par ce même script sous le WASI de node : sa sortie revient
// par un processus fils.
if (process.argv[2] === '--wasi') {
  const { WASI } = await import('node:wasi');
  const [path, ...args] = process.argv.slice(3);
  const wasi = new WASI({ version: 'preview1', args: ['revforge-render', ...args], env: {}, returnOnExit: true });
  const cli = new WebAssembly.Instance(new WebAssembly.Module(readFileSync(path)), { ...wasi.getImportObject(), env: { emscripten_notify_memory_growth() {} } });
  process.exit(wasi.start(cli));
}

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

// ── Natif : tools/library_trials.cpp, rejoué ici par l'interface C ──
// Les mêmes opérations, dans le même ordre : sommes, produits, divisions et racines carrées rendent les mêmes bits en JavaScript.

const RATE = 48000;
const ASPHALT = 0, KERB = 2, GRASS = 3, GRAVEL = 4, RUMBLE = 1;

/** FNV-1a sur 32 bits, sur des octets. */
function fnvBytes(hash, bytes) {
  for (let i = 0; i < bytes.length; i++) hash = Math.imul(hash ^ bytes[i], 16777619) >>> 0;
  return hash;
}

function ramp(t, t0, t1, v0, v1) {
  if (t <= t0) return v0;
  if (t >= t1) return v1;
  return v0 + (v1 - v0) * (t - t0) / (t1 - t0);
}

function weave(t, start, amplitude) {
  if (t < start) return 0.0;
  if (t < start + 1.0) return ramp(t, start, start + 1.0, 0.0, amplitude);
  if (t < start + 2.0) return ramp(t, start + 1.0, start + 2.0, amplitude, -amplitude);
  return ramp(t, start + 2.0, start + 3.0, -amplitude, 0.0);
}

const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
function rotate(q, v) {
  const u = [q[1], q[2], q[3]];
  const c = cross(u, v);
  const t = [c[0] + v[0] * q[0], c[1] + v[1] * q[0], c[2] + v[2] * q[0]];
  const d = cross(u, t);
  return [v[0] + d[0] * 2.0, v[1] + d[1] * 2.0, v[2] + d[2] * 2.0];
}
const unrotate = (q, v) => rotate([q[0], -q[1], -q[2], -q[3]], v);

/** Un bloc de la mémoire du module, remis à zéro. */
function block(rf, bytes) {
  const pointer = rf.revforge_wasm_alloc(bytes);
  new Uint8Array(rf.memory.buffer, pointer, bytes).fill(0);
  return { pointer, view: () => new DataView(rf.memory.buffer, pointer, bytes), bytes: (n = bytes) => new Uint8Array(rf.memory.buffer, pointer, n) };
}

function cText(rf, text) {
  const bytes = new TextEncoder().encode(`${text}\0`);
  const pointer = rf.revforge_wasm_alloc(bytes.length);
  new Uint8Array(rf.memory.buffer, pointer, bytes.length).set(bytes);
  return pointer;
}

function trialTerrain(rf) {
  const nx = 40, ny = 80;
  const terrain = rf.revforge_terrain_create_heights(nx, ny, 0.1, 58.0, -4.0, ASPHALT, 0);
  const heights = block(rf, 8 * nx * ny);
  const view = heights.view();
  for (let iy = 0; iy < ny; iy++) {
    for (let ix = 0; ix < nx; ix++) {
      const x = 58.0 + 0.1 * ix;
      const u = (x - 60.0) / 0.6;
      const w = 1.0 - u * u;
      view.setFloat64(8 * (iy * nx + ix), u > -1.0 && u < 1.0 ? 0.09 * w * w : 0.0, true);
    }
  }
  rf.revforge_terrain_set_heights(terrain, heights.pointer, nx * ny);
  rf.revforge_terrain_add_patch(terrain, 5.0, 15.0, -3.0, -0.2, KERB);
  rf.revforge_terrain_add_patch(terrain, 22.0, 34.0, -4.0, 4.0, GRAVEL);
  rf.revforge_terrain_add_patch(terrain, 38.0, 48.0, 0.3, 4.0, GRASS);
  rf.revforge_terrain_add_patch(terrain, 70.0, 80.0, -4.0, 4.0, RUMBLE);
  return terrain;
}

function mountOf(rf, vehicle) {
  const mount = block(rf, 368);
  mount.view().setUint32(0, 368, true);
  rf.revforge_vehicle_get_mount(vehicle, mount.pointer);
  const v = mount.view();
  const d = (offset) => v.getFloat64(offset, true);
  return {
    sprung: d(16), inertia: [d(24), d(32), d(40)],
    attachment: [0, 1, 2, 3].map((w) => [d(56 + 24 * w), d(64 + 24 * w), d(72 + 24 * w)]),
    axis: [d(152), d(160), d(168)], ray: d(176), ride: d(184), acoustic: [d(296), d(304), d(312)],
  };
}

function soundBuffers(rf, frames) {
  return { left: rf.revforge_wasm_alloc(4 * frames), right: rf.revforge_wasm_alloc(4 * frames), frames };
}
function hashSound(rf, hash, buffers) {
  return fnv(hash, new Float32Array(rf.memory.buffer, buffers.left, buffers.frames), new Float32Array(rf.memory.buffer, buffers.right, buffers.frames));
}

function aloneTrial(preset, body, tyre, aids, listener, seconds, steer = 1.2, shift = 0, detail = false) {
  const bytes = shift !== 0 ? 1368 : 1280;
  const rf = instance(library);
  const id = cText(rf, preset);
  const vehicle = rf.revforge_vehicle_create(id, body, tyre, 0);
  const terrain = trialTerrain(rf);
  const sound = rf.revforge_sound_create(0, RATE, 0);
  rf.revforge_sound_set_listener(sound, listener);
  rf.revforge_vehicle_set_aids(vehicle, aids);
  const mount = mountOf(rf, vehicle);
  const start = block(rf, 104);
  start.view().setFloat64(0, -20.0, true);
  start.view().setFloat64(16, mount.ride, true);
  start.view().setFloat64(24, 1.0, true);
  rf.revforge_vehicle_place(vehicle, start.pointer);
  const hz = 120;
  const buffers = soundBuffers(rf, RATE / hz);
  const controls = block(rf, 40);
  const out = block(rf, bytes);
  const car = block(rf, 120);
  let heard = 2166136261, states = 2166136261;
  const steps = Math.trunc(seconds * hz);
  for (let i = 0; i < steps; i++) {
    const t = i / hz;
    const c = controls.view();
    c.setFloat64(0, weave(t, 3.0, steer), true);
    if (shift !== 0) rf.revforge_vehicle_set_rider_shift(vehicle, t < 2.5 ? shift : 0);
    c.setFloat64(8, t < 7.0 ? ramp(t, 0.5, 1.0, 0.0, 1.0) : 0.0, true);
    c.setFloat64(16, t >= 7.5 ? 0.9 : 0.0, true);
    rf.revforge_vehicle_step_alone(vehicle, 1.0 / hz, controls.pointer, terrain);
    rf.revforge_sound_push_vehicle(sound, vehicle);
    if (detail && (i === 120 || i === 360 || i === 540)) rf.revforge_sound_set_detail(sound, { 120: 2, 360: 0, 540: 1 }[i]);
    rf.revforge_sound_render(sound, buffers.left, buffers.right, buffers.frames);
    heard = hashSound(rf, heard, buffers);
    out.view().setUint32(0, bytes, true);
    rf.revforge_vehicle_get_output(vehicle, out.pointer);
    car.view().setUint32(0, 120, true);
    rf.revforge_vehicle_get_car_state(vehicle, car.pointer);
    states = fnvBytes(states, out.bytes());
    states = fnvBytes(states, car.bytes(116));
  }
  return [heard, states, `x=${out.view().getFloat64(64, true).toFixed(3)} v=${out.view().getFloat64(120, true).toFixed(3)}`];
}

function hostedTrial(preset, hz, seconds, dated = false) {
  const rf = instance(library);
  const vehicle = rf.revforge_vehicle_create(cText(rf, preset), -1, -1, 0);
  const terrain = trialTerrain(rf);
  const sound = rf.revforge_sound_create(0, RATE, 0);
  const mount = mountOf(rf, vehicle);
  const body = { position: [-20.0, 0.0, mount.ride], orientation: [1.0, 0.0, 0.0, 0.0], velocity: [0.0, 0.0, 0.0], angular: [0.0, 0.0, 0.0] };
  const bodyBlock = block(rf, 104);
  const writeBody = (view, at) => {
    const all = [...body.position, ...body.orientation, ...body.velocity, ...body.angular];
    all.forEach((x, k) => view.setFloat64(at + 8 * k, x, true));
  };
  writeBody(bodyBlock.view(), 0);
  rf.revforge_vehicle_place(vehicle, bodyBlock.pointer);
  const buffers = soundBuffers(rf, RATE / hz);
  const input = block(rf, 592);
  const out = block(rf, 1280);
  const car = block(rf, 120);
  const ray = block(rf, 48);
  const pose = block(rf, 56);
  let heard = 2166136261, states = 2166136261;
  const steps = Math.trunc(seconds * hz);
  const dt = 1.0 / hz;
  const q = body.orientation;
  for (let i = 0; i < steps; i++) {
    const t = i / hz;
    const v = input.view();
    v.setUint32(0, 592, true);
    v.setFloat64(8, dt, true);
    writeBody(v, 16);
    v.setFloat64(176, t < 6.0 ? ramp(t, 0.3, 0.8, 0.0, 1.0) : 0.0, true);
    v.setFloat64(184, t >= 6.5 ? 0.7 : 0.0, true);
    v.setFloat64(168, weave(t, 2.5, 0.9), true);
    const axis = rotate(q, mount.axis);
    for (let w = 0; w < 4; w++) {
      const a = rotate(q, mount.attachment[w]);
      const r = ray.view();
      r.setFloat64(0, body.position[0] + a[0], true);
      r.setFloat64(8, body.position[1] + a[1], true);
      r.setFloat64(16, body.position[2] + a[2], true);
      r.setFloat64(24, axis[0], true);
      r.setFloat64(32, axis[1], true);
      r.setFloat64(40, axis[2], true);
      rf.revforge_terrain_probe(terrain, ray.pointer, ray.pointer + 24, mount.ray, input.pointer + 208 + 96 * w);
    }
    rf.revforge_vehicle_step(vehicle, input.pointer);
    out.view().setUint32(0, 1280, true);
    rf.revforge_vehicle_get_output(vehicle, out.pointer);
    const o = out.view();
    const force = [o.getFloat64(16, true), o.getFloat64(24, true), o.getFloat64(32, true)];
    const torque = [o.getFloat64(40, true), o.getFloat64(48, true), o.getFloat64(56, true)];
    const m = mount.sprung;
    for (let k = 0; k < 3; k++) body.velocity[k] += (force[k] / m + (k === 2 ? -9.81 : 0.0)) * dt;
    const tb = unrotate(q, torque);
    let wb = unrotate(q, body.angular);
    const I = mount.inertia;
    const iw = [I[0] * wb[0], I[1] * wb[1], I[2] * wb[2]];
    const gyro = cross(wb, iw);
    wb = [wb[0] + dt * (tb[0] - gyro[0]) / I[0], wb[1] + dt * (tb[1] - gyro[1]) / I[1], wb[2] + dt * (tb[2] - gyro[2]) / I[2]];
    const w = rotate(q, wb);
    body.angular = [w[0], w[1], w[2]];
    for (let k = 0; k < 3; k++) body.position[k] += body.velocity[k] * dt;
    const h = 0.5 * dt;
    const dq = [h * (-w[0] * q[1] - w[1] * q[2] - w[2] * q[3]), h * (w[0] * q[0] + w[1] * q[3] - w[2] * q[2]), h * (-w[0] * q[3] + w[1] * q[0] + w[2] * q[1]),
      h * (w[0] * q[2] - w[1] * q[1] + w[2] * q[0])];
    for (let k = 0; k < 4; k++) q[k] += dq[k];
    const norm = Math.sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (let k = 0; k < 4; k++) q[k] /= norm;

    const rel = unrotate(q, [60.0 - body.position[0], -9.0 - body.position[1], 1.5 - body.position[2]]);
    const look = unrotate(q, [0.0, 1.0, 0.0]);
    const p = pose.view();
    p.setUint32(0, 56, true);
    for (let k = 0; k < 3; k++) {
      p.setFloat32(4 + 4 * k, rel[k] + mount.acoustic[k], true);
      p.setFloat32(16 + 4 * k, look[k], true);
    }
    p.setFloat32(28, 0, true);
    p.setFloat32(32, 0, true);
    p.setFloat32(36, 1.0, true);
    p.setFloat32(40, i === 0 ? 0.0 : dt, true);
    p.setFloat64(48, dated ? 1.0 + t : 0.0, true);
    rf.revforge_sound_set_listener_pose(sound, pose.pointer);
    rf.revforge_sound_push_vehicle(sound, vehicle);
    rf.revforge_sound_render(sound, buffers.left, buffers.right, buffers.frames);
    heard = hashSound(rf, heard, buffers);
    car.view().setUint32(0, 120, true);
    rf.revforge_vehicle_get_car_state(vehicle, car.pointer);
    states = fnvBytes(states, out.bytes());
    writeBody(bodyBlock.view(), 0);
    states = fnvBytes(states, bodyBlock.bytes());
    states = fnvBytes(states, car.bytes(116));
  }
  return [heard, states, `x=${body.position[0].toFixed(3)} y=${body.position[1].toFixed(3)} v=${body.velocity[0].toFixed(3)}`];
}

function wheelsTrial(preset, link, massKg, frontShare, hz, seconds) {
  const rf = instance(library);
  const car = rf.revforge_car_create(cText(rf, preset), RATE, 0);
  rf.revforge_car_set_wheels(car, link);
  rf.revforge_car_crank(car);
  rf.revforge_car_release_key(car);
  const buffers = soundBuffers(rf, RATE / hz);
  const step = block(rf, 280);
  const out = block(rf, 184);
  const state = block(rf, 120);
  let heard = 2166136261, states = 2166136261;
  let speed = 0.0, accel = 0.0;
  const dt = 1.0 / hz, g = 9.81, radius = 0.31, mu = 1.0;
  const steps = Math.trunc(seconds * hz);
  for (let i = 0; i < steps; i++) {
    const t = i / hz;
    const s = step.view();
    s.setUint32(0, 280, true);
    s.setFloat64(8, dt, true);
    s.setFloat64(16, massKg, true);
    s.setFloat64(24, speed, true);
    s.setFloat32(40, t < 7.0 ? ramp(t, 1.0, 1.5, 0.0, 1.0) : 0.0, true);
    s.setFloat32(44, t >= 7.5 ? 1.0 : 0.0, true);
    const transfer = massKg * 0.55 / 2.6 * accel;
    for (let w = 0; w < 4; w++) {
      const at = 56 + 56 * w;
      const load = w < 2 ? 0.5 * (massKg * g * frontShare - transfer) : 0.5 * (massKg * g * (1.0 - frontShare) + transfer);
      s.setFloat64(at, load, true);
      s.setFloat64(at + 8, speed, true);
      s.setFloat64(at + 16, 1.0, true);
      if (link === 1) {
        const omega = i === 0 ? speed / radius : out.view().getFloat64(24 + 40 * w + 8, true);
        const ref = speed > 1.0 ? speed : (speed < -1.0 ? -speed : 1.0);
        const slip = (omega * radius - speed) / ref;
        const a = slip < 0.0 ? -slip : slip;
        const force = mu * load * slip / (a + 0.08);
        s.setFloat64(at + 32, force * radius, true);
        s.setFloat64(at + 40, mu * load * 0.08 / ((a + 0.08) * (a + 0.08)) * radius * radius / ref, true);
        s.setFloat64(at + 48, mu * load * radius, true);
      }
    }
    rf.revforge_car_step_wheels(car, step.pointer);
    out.view().setUint32(0, 184, true);
    rf.revforge_car_wheel_torques(car, out.pointer);
    const drag = 0.4 * speed * (speed < 0.0 ? -speed : speed);
    accel = (out.view().getFloat64(8, true) - drag) / massKg;
    speed += accel * dt;
    rf.revforge_car_render(car, buffers.left, buffers.right, buffers.frames);
    heard = hashSound(rf, heard, buffers);
    state.view().setUint32(0, 120, true);
    rf.revforge_car_get_state(car, state.pointer);
    states = fnvBytes(states, out.bytes());
    states = fnvBytes(states, state.bytes(116));
  }
  return [heard, states, `v=${speed.toFixed(3)}`];
}

const trialsPath = minimalPath ? join(dirname(minimalPath), 'revforge-trials') : null;
if (trialsPath && existsSync(trialsPath)) {
  const native = new Map();
  for (const line of execFileSync(trialsPath).toString().trim().split('\n')) {
    const [name, sound, states] = line.split(' ');
    native.set(name, { sound, states, line });
  }
  const TRIALS = {
    alone_city_cabin: () => aloneTrial('city_14', -1, -1, 7, 1, 10.0),
    alone_supercar_noaids: () => aloneTrial('v8_cross_plane', 3, 2, 0, 0, 9.0),
    alone_bike_wheelie: () => aloneTrial('bike_four', -1, -1, 7, 0, 9.0, 0.5, 1.0),
    alone_hatch_detail: () => aloneTrial('hot_hatch_turbo', -1, -1, 7, 0, 6.5, 1.2, 0, true),
    host60_hot_hatch: () => hostedTrial('hot_hatch_turbo', 60, 9.0),
    host60_dated: () => hostedTrial('hot_hatch_turbo', 60, 5.0, true),
    wheels_tyre_city: () => wheelsTrial('city_14', 0, 1100.0, 0.61, 60, 10.0),
    wheels_torque_hot_hatch: () => wheelsTrial('hot_hatch_turbo', 1, 1400.0, 0.6, 120, 10.0),
  };
  for (const [name, run] of Object.entries(TRIALS)) {
    const expected = native.get(name);
    if (!expected) {
      check(`essai ${name} : absent du natif`, 'absent', 'présent');
      continue;
    }
    const [sound, states, summary] = run();
    const hex = (h) => h.toString(16).padStart(8, '0');
    check(`essai ${name}, son (${summary})`, hex(sound), expected.sound);
    check(`essai ${name}, états`, hex(states), expected.states);
  }
} else {
  console.log(`(essais du véhicule sautés : ${trialsPath ?? 'revforge-trials'} introuvable)`);
}

// ── Les empreintes golden_vehicle_* et golden_host_* : la ligne de commande compilée en WebAssembly, face au natif et à CMakeLists.txt ──
// Le même code que le natif, du pilote d'essai au son : son empreinte doit être celle que tient ctest, et ses mesures (distance de
// freinage, accélération tenue, 0 à 100…) les mêmes que celles du natif, au caractère près, hors le coût mesuré.
const cliWasm = join(dirname(libraryPath), 'revforge-render.wasm');
const cliNative = minimalPath ? join(dirname(minimalPath), 'revforge-render') : null;
// node 22 plante (SIGSEGV, dans V8) en exécutant cette ligne de commande sous WASI ; node 24, celui de la CI, la fait tourner. Emscripten
// en fournit un : ~/emsdk/node/24.*/bin/node.
const nodeMajor = Number(process.versions.node.split('.')[0]);
if (existsSync(cliWasm) && cliNative && existsSync(cliNative) && nodeMajor < 24) {
  check(`empreintes du véhicule sous WASI : node ${process.versions.node} plante, node 24 ou plus est requis (~/emsdk/node/24.*/bin/node)`, 'node < 24', 'node >= 24');
} else if (existsSync(cliWasm) && cliNative && existsSync(cliNative)) {
  const cmake = readFileSync(new URL('../CMakeLists.txt', import.meta.url), 'utf8');
  const goldens = [...cmake.matchAll(/^\s*golden\(((?:vehicle|host)_\w+) ([0-9a-f]{8}) (.+)\)\s*$/gm)];
  const measured = (text) => text.split('\n').filter((line) => line && !line.startsWith('Cost:')).join('\n');
  for (const [, name, hash, argText] of goldens) {
    const args = ['--out', '-', ...argText.trim().split(/\s+/)];
    const wasm = execFileSync(process.execPath, ['--no-warnings', new URL(import.meta.url).pathname, '--wasi', cliWasm, ...args]).toString();
    const native = execFileSync(cliNative, args).toString();
    const got = wasm.trim().split('\n').filter((line) => /^[0-9a-f]{8}$/.test(line)).pop() ?? '(rien)';
    check(`golden_${name}, son (WebAssembly face à CMakeLists.txt)`, got, hash);
    check(`golden_${name}, mesures (WebAssembly face au natif)`, measured(wasm), measured(native));
  }
} else {
  console.log(`(empreintes du véhicule sautées : ${cliWasm} ou la ligne de commande native introuvable)`);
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
      // Dans l'ordre de `rf_set_tuning`, tout au défaut sauf le départ : l'air du jour en tête, la taille du silencieux (100 %), les manetons, le ralenti,
      // la masse en rotation (100 %), puis ce qui est venu après, à zéro.
      const tuning = [20, 0, start, ...Array(28).fill(0), 100, 0, 0, 100, ...Array(7).fill(0)];
      if (tuning.length !== s.rf_set_tuning.length) throw new Error(`rf_set_tuning attend ${s.rf_set_tuning.length} réglages, pas ${tuning.length}`);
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
