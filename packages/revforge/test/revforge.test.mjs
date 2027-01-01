// Les essais du paquet, sous node : le module se charge sans import, deux voitures sonnent pareil, le rendu est
// déterministe, le mode découplé rend le son de la voiture, et les erreurs remontent. `npm run build` d'abord.
import assert from 'node:assert/strict';
import { test } from 'node:test';

import { DETAIL, DRIVER, Revforge, RevforgeError, START, compileRevforge, loadRevforge, supportsSimd } from '../index.js';

const RATE = 48000;
const BLOCK = 128;
const module = await compileRevforge();

function fnv(hash, samples) {
  const bits = new Uint32Array(samples.buffer, samples.byteOffset, samples.length);
  for (let i = 0; i < bits.length; i++) hash = BigInt.asUintN(64, (hash ^ BigInt(bits[i])) * 0x100000001b3n);
  return hash;
}

/** Le même geste pour toutes : clé, ralenti, plein gaz, lever de pied. */
function throttleAt(t) {
  return t < 0.8 ? 0 : t < 2 ? 1 : 0.15;
}

function drive(car, blocks, each) {
  car.setDriver('pedals');
  car.crank();
  car.releaseKey();
  let hash = 0xcbf29ce484222325n;
  for (let i = 0; i < blocks; i++) {
    car.setControls(throttleAt((i * BLOCK) / RATE));
    const [left, right] = car.process(BLOCK);
    hash = fnv(fnv(hash, left), right);
    each?.(i);
  }
  return hash;
}

test('le module se charge sans aucun import, et dit sa version', () => {
  assert.equal(WebAssembly.Module.imports(module).length, 0);
  const rf = new Revforge(module);
  assert.match(rf.version, /^\d+\.\d+\.\d+$/);
  const presets = rf.presets();
  assert.ok(presets.length > 10);
  assert.equal(presets[0].id, 'city_14');
});

test('deux voitures aux mêmes entrées sonnent pareil, au bit près', () => {
  const rf = new Revforge(module);
  const a = rf.createCar({ preset: 'hot_hatch_turbo', sampleRate: RATE });
  const b = rf.createCar({ preset: 'hot_hatch_turbo', sampleRate: RATE });
  for (const car of [a, b]) {
    car.setDriver(DRIVER.pedals);
    car.crank();
  }
  for (let i = 0; i < 600; i++) {
    for (const car of [a, b]) car.setControls(throttleAt((i * BLOCK) / RATE));
    const left = a.process(BLOCK)[0].slice();
    const other = b.process(BLOCK)[0];
    assert.deepEqual(left, other);
  }
  a.destroy();
  b.destroy();
});

test("le rendu est déterministe : le même d'une instance à l'autre, avec ou sans autres voitures", () => {
  const blocks = Math.round((2.5 * RATE) / BLOCK);
  const alone = drive(new Revforge(module).createCar({ preset: 'v8_supercharged', sampleRate: RATE }), blocks);
  const rf = new Revforge(module);
  const others = [rf.createCar({ preset: 'two_stroke_triple', sampleRate: RATE }), rf.createCar({ preset: 'w12_continental', sampleRate: RATE })];
  for (const other of others) {
    other.setDriver('pedals');
    other.crank();
  }
  const crowded = drive(rf.createCar({ preset: 'v8_supercharged', sampleRate: RATE }), blocks, () => {
    for (const other of others) other.process(BLOCK);
  });
  assert.equal(crowded, alone);
});

test('le module vectoriel et le module simple rendent le même son, au bit près', async () => {
  assert.ok(supportsSimd(), 'node lit les instructions vectorielles');
  const hashes = [];
  for (const file of ['revforge.wasm', 'revforge-simd.wasm']) {
    const lib = await loadRevforge(new URL(`../${file}`, import.meta.url)), ground = lib.createFlatTerrain(), car = lib.createVehicle({ preset: 'hot_hatch_turbo' });
    for (const detail of Object.keys(DETAIL)) {
      const sound = lib.createSound({ sampleRate: RATE });
      sound.setDetail(detail);
      sound.setListenerPose({ position: [-6, 1, 1.5], forward: [1, 0, 0], up: [0, 0, 1], seconds: 0 });
      let hash = 0xcbf29ce484222325n;
      for (let i = 0; i < 3 * 120; i++) {
        car.stepAlone(1 / 120, { steeringWheelRad: Math.sin(i / 60), throttle: i % 120 < 90 ? 1 : 0, brake: 0 }, ground);
        sound.pushVehicle(car);
        for (const channel of sound.renderAround(RATE / 120)) hash = fnv(hash, channel);
      }
      hashes.push(hash);
    }
  }
  assert.equal(new Set(hashes).size, 3);
  assert.deepEqual(hashes.slice(0, 3), hashes.slice(3));
});

test('le mode découplé, une physique sans son et un son à part, rend le son de la voiture au bit près', () => {
  // Deux instances, comme la page et l'AudioWorklet : seuls des octets passent de l'une à l'autre.
  const page = new Revforge(module);
  const worklet = new Revforge(module);
  const physics = page.createCar({ preset: 'hot_hatch_na' });
  const sound = worklet.createSound({ sampleRate: RATE });
  const coupled = new Revforge(module).createCar({ preset: 'hot_hatch_na', sampleRate: RATE });
  for (const car of [physics, coupled]) {
    car.setDriver('pedals');
    car.crank();
  }
  let generation = -1;
  for (let i = 0; i < 500; i++) {
    const pedal = throttleAt((i * BLOCK) / RATE);
    physics.setControls(pedal);
    coupled.setControls(pedal);
    physics.step(BLOCK / RATE);
    if (physics.generation !== generation) {
      sound.pushSetup(physics.soundSetup());
      generation = physics.generation;
    }
    sound.pushFrame(physics.soundFrame());
    const heard = sound.render(BLOCK)[0].slice();
    assert.deepEqual(heard, coupled.process(BLOCK)[0]);
  }
});

test('le son seul, piloté par un régime venu d’ailleurs', () => {
  const sound = new Revforge(module).createSound({ preset: 'city_14', sampleRate: RATE });
  let energy = 0;
  for (let i = 0; i < 400; i++) {
    const t = (i * BLOCK) / RATE;
    sound.setInput({ time: t, rpm: 900 + 1500 * t, throttle: 0.5, load: 0.5, gear: 2, clutch: 1, speedMs: 4 * t });
    for (const x of sound.render(BLOCK)[0]) energy += x * x;
  }
  assert.ok(Math.sqrt(energy / (400 * BLOCK)) > 0.005);
  assert.ok(sound.levelDbA > 40);
});

test('les détonations se comptent au rendu, avec leur force', () => {
  const car = new Revforge(module).createCar({ preset: 'v10_open', sampleRate: RATE });
  car.setDriver('pedals');
  car.crank();
  assert.deepEqual(car.pops, { count: 0, force: 0 });
  for (let i = 0; i < Math.ceil((9 * RATE) / BLOCK); i++) {
    const t = (i * BLOCK) / RATE;
    car.setControls(t > 2 && t % 3 < 1.8 ? 1 : 0);
    car.process(BLOCK);
  }
  assert.ok(car.pops.count >= 2, `${car.pops.count} détonations`);
  assert.ok(car.pops.force > 0.1 && car.pops.force <= 1);
});

test("les erreurs remontent avec leur code et leur place dans le JSON ; l'état se lit d'un coup", async () => {
  const rf = await loadRevforge(module);
  assert.throws(() => rf.createCar({ preset: 'no_such_car' }), (e) => e instanceof RevforgeError && e.code === 2);
  assert.throws(
    () => rf.createCar({ json: '{\n "id": "x",\n "aspiration": "steam"\n}' }),
    (e) => e instanceof RevforgeError && e.code === 15 && e.line === 3 && /steam/.test(e.message),
  );
  const car = rf.createCar({ preset: 'city_14', sampleRate: RATE });
  car.setConditions({ ambientC: -10, start: START.cold });
  car.setDriver('pedals');
  car.crank();
  car.releaseKey();
  for (let i = 0; i < 1000; i++) car.process(BLOCK);
  const state = car.state();
  assert.equal(state.version, 2);
  assert.ok(state.rpm > 500, `régime ${state.rpm}`);
  assert.ok(state.running);
  assert.ok(state.coolantC < 30, `eau ${state.coolantC} °C`);
  const sources = car.renderSources(BLOCK);
  assert.equal(sources.length, 10);
  assert.ok(sources[0].some((x) => x !== 0));
  const [, , around] = car.renderAround(BLOCK);
  assert.ok(around.some((x) => x !== 0));
});

test('le détail du calcul : complet, rien ne change ; réduit ou lointain, le même niveau pour bien moins cher', () => {
  const play = (detail) => {
    const sound = new Revforge(module).createSound({ preset: 'hot_hatch_turbo', sampleRate: RATE });
    if (detail !== undefined) sound.setDetail(detail);
    let hash = 0xcbf29ce484222325n, energy = 0;
    for (let i = 0; i < 750; i++) {
      const t = (i * BLOCK) / RATE;
      sound.setInput({ time: t, rpm: 3000, throttle: 0.6, load: 0.6, boost: 0.5, gear: 3, clutch: 1, speedMs: 20 });
      const [left, right] = sound.render(BLOCK);
      hash = fnv(fnv(hash, left), right);
      if (i >= 375) for (const x of left) energy += x * x;
    }
    return { hash, db: 10 * Math.log10(energy / (375 * BLOCK)) };
  };
  const full = play();
  assert.equal(play('full').hash, full.hash);
  for (const detail of ['reduced', 'distant', DETAIL.distant]) {
    const less = play(detail);
    assert.notEqual(less.hash, full.hash);
    assert.ok(Math.abs(less.db - full.db) < 1.5, `${detail} : ${less.db.toFixed(1)} dB au lieu de ${full.db.toFixed(1)}`);
  }
  const sound = new Revforge(module).createSound({ preset: 'city_14', sampleRate: RATE });
  assert.throws(() => sound.setDetail('blurry'), RangeError);
  assert.throws(() => sound.setDetail(3), RangeError);
});
