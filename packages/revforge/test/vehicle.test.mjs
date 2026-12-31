// Les essais du véhicule et des roues d'un hôte, sous node : le châssis de référence roule sur une carte de hauteurs et sent ses
// revêtements, un hôte le porte, son son passe en octets d'une instance à l'autre au bit près, un pas n'alloue rien, et les roues d'un
// hôte font avancer une voiture. `npm run build` d'abord.
import assert from 'node:assert/strict';
import { test } from 'node:test';

import { AID, GROUND, GROUNDS, Revforge, RevforgeError, SELECTOR, STATE_FLAGS, compileRevforge } from '../index.js';

const RATE = 48000;
const module = await compileRevforge();

/** Une piste : une bosse de 8 cm en x = 40, un vibreur à droite de 10 à 20 m, de l'herbe à gauche de 25 à 35 m. */
function track(rf) {
  const nx = 30, ny = 60, cell = 0.1, ox = 38.5, oy = -3;
  const heights = new Float64Array(nx * ny);
  for (let iy = 0; iy < ny; iy++) {
    for (let ix = 0; ix < nx; ix++) {
      const u = (ox + cell * ix - 40) / 0.6;
      heights[iy * nx + ix] = Math.abs(u) < 1 ? 0.08 * (1 - u * u) ** 2 : 0;
    }
  }
  const terrain = rf.createHeightTerrain({ nx, ny, cellM: cell, originX: ox, originY: oy, surface: 'asphalt', heights });
  terrain.addPatch(10, 20, -3, -0.2, 'kerb');
  terrain.addPatch(25, 35, 0.3, 3, GROUND.grass);
  return terrain;
}

function yawOf(q) {
  const [w, x, y, z] = q;
  return Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z));
}

test('le châssis de référence roule seul sur une carte de hauteurs : il avance, tourne, sent le vibreur, l’herbe et la bosse', () => {
  const rf = new Revforge(module);
  const terrain = track(rf);
  assert.equal(GROUNDS[terrain.surfaceAt(15, -1)], 'kerb');
  assert.equal(GROUNDS[terrain.surfaceAt(30, 1)], 'grass');
  assert.ok(Math.abs(terrain.height(40, 0) - 0.08) < 1e-9);
  const hit = terrain.probe([40, 0, 1], [0, 0, -1], 2);
  assert.ok(hit.hit && Math.abs(hit.point[2] - 0.08) < 1e-6, `rayon ${JSON.stringify(hit)}`);

  const car = rf.createVehicle({ preset: 'city_14' });
  const { mount } = car;
  assert.ok(mount.sprungMassKg > 800 && mount.sprungMassKg < mount.massKg, `masse suspendue ${mount.sprungMassKg}`);
  assert.equal(mount.attachment.length, 4);
  assert.ok(mount.rayLengthM > 0.3 && mount.rideHeightM > 0.3);
  car.place({ position: [0, 0, mount.rideHeightM], orientation: [1, 0, 0, 0] });
  const seen = new Set();
  let bump = 0;
  let out;
  for (let i = 0; i < 120 * 6; i++) {
    car.stepAlone(1 / 120, { throttle: 0.6, steeringWheelRad: 0 }, terrain);
    out = car.output(out);
    for (const w of out.wheels) {
      seen.add(GROUNDS[w.surface]);
      bump = Math.max(bump, w.travelM);
    }
  }
  assert.ok(out.body.velocity[0] > 10, `vitesse ${out.body.velocity[0]}`);
  assert.ok(seen.has('kerb') && seen.has('asphalt'), [...seen].join());
  assert.ok(bump > 0.03, `débattement ${bump}`);
  const state = car.carState();
  assert.ok(state.gear >= 1 && state.rpm > 1000, `rapport ${state.gear}, ${state.rpm} tr/min`);
  assert.ok(state.flags & STATE_FLAGS.wheels);
  // Il tourne : le volant à gauche, le cap aussi.
  const before = yawOf(out.body.orientation);
  for (let i = 0; i < 120 * 2; i++) car.stepAlone(1 / 120, { throttle: 0.3, steeringWheelRad: car.assistSteering(1, 1 / 120) }, terrain);
  out = car.output(out);
  assert.ok(yawOf(out.body.orientation) - before > 0.3, `cap ${before} → ${yawOf(out.body.orientation)}`);
  assert.ok(out.acceleration[1] !== 0 && out.wheels[0].steer > 0);
  assert.ok(out.wheels.every((w) => w.peakForceY > 0 && w.loadN > 0));
});

test('le son du véhicule passe en octets d’une instance à l’autre, au bit près, châssis compris', () => {
  // La page : le véhicule et ses octets ; le worklet : un son nourri d'octets ; le témoin : un son nourri dans le même module.
  const page = new Revforge(module);
  const worklet = new Revforge(module);
  const witness = new Revforge(module);
  const terrains = [track(page), track(witness)];
  const cars = [page.createVehicle({ preset: 'hot_hatch_turbo' }), witness.createVehicle({ preset: 'hot_hatch_turbo' })];
  const heard = worklet.createSound({ sampleRate: RATE });
  const reference = witness.createSound({ sampleRate: RATE });
  for (const car of cars) car.place({ position: [-10, -1.2, car.mount.rideHeightM], orientation: [1, 0, 0, 0] });
  let generation = -1;
  let energy = 0;
  for (let i = 0; i < 120 * 5; i++) {
    for (const [k, car] of cars.entries()) car.stepAlone(1 / 120, { throttle: 1, steeringWheelRad: 0 }, terrains[k]);
    if (cars[0].generation !== generation) {
      heard.pushSetup(cars[0].soundSetup());
      generation = cars[0].generation;
    }
    heard.pushFrame(cars[0].soundFrame());
    reference.pushVehicle(cars[1]);
    const left = heard.render(400)[0].slice();
    assert.deepEqual(left, reference.render(400)[0]);
    for (const x of left) energy += x * x;
  }
  assert.ok(Math.sqrt(energy / (600 * 400)) > 0.005);
  // Un autre véhicule sous la même poignée : la configuration repart, et le son la suit.
  cars[0].configure({ preset: 'city_14', body: 'van' });
  assert.equal(cars[0].mount.body, 4);
  assert.notEqual(cars[0].generation, generation);
});

test('une moto : son pilote l’incline à la demande, la cabre quand il se tire en arrière, et se lit dans la sortie', () => {
  const rf = new Revforge(module);
  const terrain = rf.createFlatTerrain({ surface: 'asphalt' });
  assert.equal(rf.createVehicle({ preset: 'city_14' }).output().rider, null, 'une voiture n’a pas de pilote');
  const ride = (speed, seconds, keys) => {
    const bike = rf.createVehicle({ preset: 'bike_four' });
    bike.place({ position: [0, 0, bike.mount.rideHeightM], orientation: [1, 0, 0, 0], velocity: [speed, 0, 0] });
    let out, high = 0;
    for (let i = 0; i < 120 * seconds; i++) {
      const k = keys(i / 120);
      bike.setRiderShift(k.shift ?? 0);
      bike.stepAlone(1 / 120, { throttle: k.throttle ?? 0, brake: k.brake ?? 0, steeringWheelRad: bike.assistKeys(k.key ?? 0, 1 / 120) }, terrain);
      out = bike.output(out);
      high = Math.max(high, out.rider.pitch);
    }
    assert.equal(out.rider.fallen, false);
    return { ...out.rider, high, y: out.body.position[1] };
  };
  const left = ride(25, 2, () => ({ key: 1, throttle: 0.3 }));
  assert.ok(left.lean > 0.6 && left.lean < left.leanLimit + 0.05 && left.y > 2, `à gauche : ${left.lean} rad, ${left.y} m`);
  assert.ok(left.lateralM > 0.05, 'il décale son buste du côté du virage');
  const wheelie = ride(12, 2.5, () => ({ throttle: 1, shift: 1 })).high;
  assert.ok(wheelie > 0.35, `le poids en arrière, elle cabre : ${wheelie} rad`);
  assert.ok(ride(12, 2.5, () => ({ throttle: 1 })).high < 0.25, 'sans cela, l’aide garde la roue près du sol');
  assert.notEqual(ride(3, 3, () => ({ brake: 0.5 })).foot, 0, 'arrêtée, un pied à terre');
});

test('sous un hôte : un solide à 60 Hz, ses rayons sur le sol, la force et le couple rendus', () => {
  const rf = new Revforge(module);
  const terrain = rf.createFlatTerrain({ surface: 'asphalt' });
  const car = rf.createVehicle({ preset: 'city_14', tyre: 'summer' });
  const m = car.mount;
  assert.equal(m.tyre, 1);
  const body = { position: [0, 0, m.rideHeightM], orientation: [1, 0, 0, 0], velocity: [0, 0, 0], angularVelocity: [0, 0, 0] };
  car.place(body);
  const dt = 1 / 60;
  let out;
  for (let i = 0; i < 60 * 4; i++) {
    // Les rayons de l'hôte : caisse droite ici, à plat.
    const ground = m.attachment.map((a) => terrain.probe([body.position[0] + a[0], body.position[1] + a[1], body.position[2] + a[2]], [0, 0, -1], m.rayLengthM));
    out = car.step({ dt, body, controls: { throttle: 0.8 }, ground }, out);
    for (let k = 0; k < 3; k++) body.velocity[k] += (out.force[k] / m.sprungMassKg + (k === 2 ? -9.81 : 0)) * dt;
    for (let k = 0; k < 3; k++) body.position[k] += body.velocity[k] * dt;
  }
  assert.ok(body.velocity[0] > 8, `vitesse ${body.velocity[0]}`);
  assert.ok(Math.abs(body.position[2] - m.rideHeightM) < 0.05, `hauteur ${body.position[2]}`);
  assert.ok(out.wheels.every((w) => w.contact));
});

test('un pas du véhicule n’alloue rien dans le module', () => {
  const rf = new Revforge(module);
  const terrain = track(rf);
  const car = rf.createVehicle({ preset: 'v8_cross_plane', body: 'supercar' });
  car.place({ position: [0, 0, car.mount.rideHeightM], orientation: [1, 0, 0, 0] });
  let out = car.output();
  for (let i = 0; i < 10; i++) car.stepAlone(1 / 120, { throttle: 1 }, terrain);
  const before = rf.rf.revforge_wasm_heap_used();
  for (let i = 0; i < 600; i++) {
    car.stepAlone(1 / 120, { throttle: 1, steeringWheelRad: i > 300 ? 0.5 : 0 }, terrain);
    out = car.output(out);
    car.carState();
  }
  assert.equal(rf.rf.revforge_wasm_heap_used(), before);
});

test('les aides, les pneus du JSON, et les erreurs', () => {
  const rf = new Revforge(module);
  const car = rf.createVehicle({ preset: 'city_14' });
  assert.deepEqual(car.aids, { abs: true, traction: true, stability: true });
  car.aids = { abs: true, traction: false, stability: false };
  assert.deepEqual(car.aids, { abs: true, traction: false, stability: false });
  car.aids = AID.all;
  assert.equal(car.aids.stability, true);
  const json = { id: 'x', name: 'X', description: '', body: 'coupe', massKg: 1300, rimInch: 17, drive: 'rear', placement: 'front', insulation: 'standard', tyre: 'sport', esp: false };
  const coupe = rf.createVehicle({ json });
  assert.equal(coupe.mount.tyre, 2);
  assert.deepEqual(coupe.aids, { abs: true, traction: true, stability: false });
  assert.throws(() => rf.createVehicle({ json: { ...json, tyre: 'wet' } }), (e) => e instanceof RevforgeError && e.code === 15 && /wet/.test(e.message));
  assert.throws(() => rf.createVehicle({ preset: 'no_such_car' }), (e) => e instanceof RevforgeError && e.code === 2);
  assert.throws(() => rf.createHeightTerrain({ nx: 1, ny: 1, cellM: 0.1 }), (e) => e instanceof RevforgeError && e.code === 1);
});

test('les roues d’un hôte : une caisse à une dimension, les pneus de Revforge puis la marche arrière', () => {
  const rf = new Revforge(module);
  const car = rf.createCar({ preset: 'city_14', sampleRate: RATE });
  car.setWheels('tyre');
  car.crank();
  car.releaseKey();
  const mass = 1100;
  let speed = 0;
  let out;
  const drive = (seconds, throttle, brake = 0) => {
    for (let i = 0; i < seconds * 60; i++) {
      const wheels = [0, 1, 2, 3].map((w) => ({ loadN: mass * 9.81 * (w < 2 ? 0.3 : 0.2), contactMs: speed }));
      out = car.stepWheels({ dt: 1 / 60, bodyMassKg: mass, bodySpeedMs: speed, throttle, brake, wheels }, out);
      speed += (out.bodyForceN / mass) / 60;
      car.render(800);
    }
  };
  drive(5, 0.7);
  assert.ok(speed > 8, `vitesse ${speed}`);
  const state = car.state();
  assert.ok(state.flags & STATE_FLAGS.wheels);
  assert.ok(Math.abs(state.carSpeedMs - speed) < 0.5, `${state.carSpeedMs} face à ${speed}`);
  drive(5, 0, 1);
  assert.ok(Math.abs(speed) < 0.3, `arrêtée : ${speed}`);
  car.setSelector(SELECTOR.reverse);
  drive(3, 0.4);
  assert.ok(speed < -1, `en marche arrière : ${speed}`);
  assert.ok(car.state().flags & STATE_FLAGS.reversing);
  assert.equal(car.state().selector, SELECTOR.reverse);
});
